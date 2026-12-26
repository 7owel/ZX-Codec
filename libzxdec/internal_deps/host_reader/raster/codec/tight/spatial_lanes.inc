// SPDX-License-Identifier: Apache-2.0
namespace W271_MODEL_NS {
using w271::tight::detail::Level;
using w271::tight::detail::Plane;
using w271::tight::detail::Weights;

#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
namespace {
using V = Words;

V value_pair(const int16_t* row, int x, bool odd = false) {
    const auto pair = V::load(reinterpret_cast<const int*>(row + x));
    return odd ? pair >> 16 : pair & V::splat(65535);
}

template<bool Odd>
void transfer_inverse(Plane& plane, Plane& band, int x, int y, V predicted) {
    auto* row = plane.row(y) + x - int(Odd);
    auto* residual = band.row(y / 2) + x / 2;
    const auto value = V::from_i16(residual) + predicted;
    if (V::any(V::either(value < V::splat(0), V::splat(255) < value))) {
        throw std::runtime_error("luma outside RGB8");
    }
    const auto old = V::load(reinterpret_cast<const int*>(row));
    const auto merged = Odd ? (old & V::splat(65535)) | (value << 16) : (old & V::splat(-65536)) | value;
    merged.store(reinterpret_cast<int*>(row));
}

void transfer_edge_inverse(Plane& plane, Plane& band, int x, int y, int predicted) {
    const auto value = band.at(x / 2, y / 2) + predicted;
    if (static_cast<unsigned>(value) > 255) throw std::runtime_error("luma outside RGB8");
    plane.at(x, y) = static_cast<int16_t>(value);
}

class LumaWeights {
    std::array<std::array<int,16>,4> coefficients{};

public:
    explicit LumaWeights(const Weights& weights) {
        for (int k = 0; k < 4; ++k) {
            for (int regime = 0; regime < 4; ++regime) coefficients[k][regime] = weights[4 * regime + k];
        }
    }

    V evaluate(V base, V regime, V a, V b, V c, V d) const {
        const auto delta = V::splat(128) + a * V::pick(coefficients[0].data(), regime)
            + b * V::pick(coefficients[1].data(), regime) + c * V::pick(coefficients[2].data(), regime)
            + d * V::pick(coefficients[3].data(), regime);
        return (base + (delta >> 8)).max(V::splat(0)).min(V::splat(255));
    }
};

V cross_lanes(V a, V b, V c, V d) {
    const auto f = (a - b).abs() + V::splat(1), s = (c - d).abs() + V::splat(1);
    // Inputs are RGB8 luma. The integer products are exactly representable in
    // float, and a nonzero remainder is at least 1/1024 from an integer.
    return V::div_positive((a + b) * s + (c + d) * f + f + s, (f + s) << 1);
}

void transform_luma_lanes_inverse(Plane& plane, Level& level, const Weights& weights) {
    using w271::tight::detail::diagonal_prediction;
    using w271::tight::detail::vertical_prediction;
    auto& h = level.bands[0];
    auto& v = level.bands[1];
    auto& d = level.bands[2];
    const int last_even_y = (plane.h - 1) & ~1;
    const int last_even_x = (plane.w - 1) & ~1;
    const int pairs = plane.w / 2;
    for (int y = 0; y < level.low.h; ++y) {
        auto edge = [&](int i) {
            const int sum = (h.w ? h.get(i-1,y) + h.get(i,y) : 0) + (v.h ? v.get(i,y-1) + v.get(i,y) : 0);
            transfer_edge_inverse(plane,level.low,2*i,2*y,-((sum+4)>>3));
        };
        edge(0);
        int i = 1;
        const auto* previous = v.h ? v.row(std::max(0,y-1)) : nullptr;
        const auto* current = v.h ? v.row(std::min(y, v.h-1)) : nullptr;
        for (; i + V::width <= pairs; i += V::width) {
            auto sum = V::from_i16(h.row(y) + i - 1) + V::from_i16(h.row(y) + i);
            if (previous) sum = sum + V::from_i16(previous + i) + V::from_i16(current + i);
            const auto predicted = V::splat(0) - ((sum + V::splat(4)) >> 3);
            transfer_inverse<false>(plane,level.low,2*i,2*y,predicted);
        }
        for (; i < level.low.w; ++i) edge(i);
    }

    const LumaWeights fitted(weights);

    for (int y = 0; y < plane.h; y += 2) {
        const auto* row = plane.row(y);
        int i = 0;
        for (; i + V::width < pairs; i += V::width) {
            const auto predicted = (value_pair(row, 2*i) + value_pair(row, 2*i+2)) >> 1;
            transfer_inverse<true>(plane,h,2*i+1,y,predicted);
        }
        for (; i < h.w; ++i) {
            const int predicted = (plane.get(2*i,y) + plane.get(std::min(2*i+2,last_even_x),y)) >> 1;
            transfer_edge_inverse(plane,h,2*i+1,y,predicted);
        }
    }

    for (int y = 1; y < plane.h; y += 2) {
        const auto* north = plane.row(y-1);
        const auto* south = plane.row(std::min(y+1,last_even_y));
        const auto* far_north = plane.row(std::max(0,y-3));
        const auto* far_south = plane.row(std::min(y+3,last_even_y));
        auto edge = [&](int i) {
            transfer_edge_inverse(plane,v,2*i,y,vertical_prediction(plane,2*i,y).value(weights));
        };
        edge(0);
        int i = 1;
        for (; i + V::width <= pairs; i += V::width) {
            const int x = 2*i;
            const auto n = value_pair(north,x), s = value_pair(south,x);
            const auto nw = value_pair(north,x-1), ne = value_pair(north,x,true);
            const auto sw = value_pair(south,x-1), se = value_pair(south,x,true);
            const auto axial = (n - s).abs(), forward = (nw - se).abs(), back = (ne - sw).abs();
            const auto forward_wins = V::except(forward < axial, back < forward);
            const auto regime = V::choose(forward_wins,V::splat(2),V::choose(back < axial,V::splat(3),V::splat(1)));
            const auto mid = (n + s) >> 1;
            const auto a = ((nw + se + V::splat(1)) >> 1) - mid;
            const auto b = ((ne + sw + V::splat(1)) >> 1) - mid;
            const auto c = (n + s - value_pair(far_north,x) - value_pair(far_south,x) + V::splat(2)) >> 2;
            const auto e = (nw + ne - (n << 1) - sw - se + (s << 1) + V::splat(2)) >> 2;
            transfer_inverse<false>(plane,v,x,y,fitted.evaluate(mid,regime,a,b,c,e));
        }
        for (; i < v.w; ++i) edge(i);
    }

    for (int y = 1; y < plane.h; y += 2) {
        if (!d.w) continue;
        const auto* row = plane.row(y);
        const auto* north = plane.row(y-1);
        const auto* south = plane.row(std::min(y+1,last_even_y));
        const auto* far_north = plane.row(std::max(0,y-3));
        const auto* far_south = plane.row(std::min(y+3,last_even_y));
        auto edge = [&](int i) {
            transfer_edge_inverse(plane,d,2*i+1,y,diagonal_prediction(plane,2*i+1,y).value(weights));
        };
        edge(0);
        int i = 1;
        for (; i + V::width + 2 <= pairs; i += V::width) {
            const int x = 2*i;
            const auto w = value_pair(row,x), e = value_pair(row,x+2);
            const auto n = value_pair(north,x,true), s = value_pair(south,x,true);
            const auto nw = value_pair(north,x), ne = value_pair(north,x+2);
            const auto sw = value_pair(south,x), se = value_pair(south,x+2);
            const auto axial = w + e + n + s, diagonal = nw + ne + sw + se;
            const auto base = cross_lanes(w,e,n,s);
            const auto a = ((axial + V::splat(2)) >> 2) - base;
            const auto b = (axial - diagonal + V::splat(2)) >> 2;
            const auto c = cross_lanes(nw,se,ne,sw) - ((diagonal + V::splat(2)) >> 2);
            const auto f = (axial - value_pair(row,x-2) - value_pair(row,x+4) - value_pair(far_north,x,true)
                                  - value_pair(far_south,x,true) + V::splat(2)) >> 2;
            transfer_inverse<true>(plane,d,x+1,y,fitted.evaluate(base,V::splat(0),a,b,c,f));
        }
        for (; i < d.w; ++i) edge(i);
    }
}
}
#endif

void transform_luma_inverse(Plane& plane, Level& level, const Weights& weights) {
#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
    transform_luma_lanes_inverse(plane,level,weights);
#else
    w271::tight::detail::luma_inverse(plane,level,weights);
#endif
}
}
