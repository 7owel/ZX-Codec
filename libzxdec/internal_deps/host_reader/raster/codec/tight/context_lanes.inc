// SPDX-License-Identifier: Apache-2.0
// Sixteen independently causal column ranges share the same fit and tables.
// Each range owns one rANS state and the byte range that refills that state.
#include <memory>

namespace MODEL_NAMESPACE {

constexpr int kLanes = 16;
using V = Words;

struct Columns {
    int steps;
    std::array<int, kLanes> starts{}, widths{};

    explicit Columns(int width) : steps((width + kLanes - 1) / kLanes) {
        const int base = width / kLanes, remainder = width % kLanes;
        for (int lane = 0; lane < kLanes; ++lane) {
            starts[lane] = base * lane + std::min(lane, remainder);
            widths[lane] = base + (lane < remainder);
        }
    }
};

#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
void transpose8(const std::array<const int16_t*,8>& input, const std::array<int16_t*,8>& output) {
    __m128i rows[8], pairs[8], quartets[8];
    for (int i = 0; i < 8; ++i) rows[i] = _mm_loadu_si128(reinterpret_cast<const __m128i*>(input[i]));
    for (int i = 0; i < 8; i += 2) {
        pairs[i] = _mm_unpacklo_epi16(rows[i], rows[i+1]);
        pairs[i+1] = _mm_unpackhi_epi16(rows[i], rows[i+1]);
    }
    for (int i = 0; i < 8; i += 4) {
        quartets[i] = _mm_unpacklo_epi32(pairs[i], pairs[i+2]);
        quartets[i+1] = _mm_unpackhi_epi32(pairs[i], pairs[i+2]);
        quartets[i+2] = _mm_unpacklo_epi32(pairs[i+1], pairs[i+3]);
        quartets[i+3] = _mm_unpackhi_epi32(pairs[i+1], pairs[i+3]);
    }
    for (int i = 0; i < 4; ++i) {
        _mm_storeu_si128(reinterpret_cast<__m128i*>(output[2*i]), _mm_unpacklo_epi64(quartets[i], quartets[i+4]));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(output[2*i+1]), _mm_unpackhi_epi64(quartets[i], quartets[i+4]));
    }
}
#endif

void pack_row(const int16_t* source, int16_t* packed, const Columns& shape, int group,
              int source_width, bool padded) {
    int x = 0;
#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
    std::array<const int16_t*,8> input;
    std::array<int16_t*,8> output;
    for (; x + 8 <= shape.widths.back(); x += 8) {
        for (int lane = 0; lane < V::width; lane += 8) {
            for (int i = 0; i < 8; ++i) {
                input[i] = source + shape.starts[group+lane+i] + x;
                output[i] = packed + (x+i) * V::width + lane;
            }
            transpose8(input, output);
        }
    }
#endif
    if (padded) {
        for (int lane = 0; lane < V::width; ++lane) packed[lane-V::width] = source[shape.starts[group+lane]-1];
    }
    const int end = shape.steps + (padded ? 2 : 0);
    for (; x < end; ++x) {
        for (int lane = 0; lane < V::width; ++lane) {
            const int column = group + lane;
            const int i = shape.starts[column] + x;
            packed[x*V::width+lane] = padded ? source[std::min(i,source_width+1)] :
                                                x < shape.widths[column] ? source[i] : 0;
        }
    }
}

void unpack_row(const int16_t* packed, int16_t* output, const Columns& shape, int group) {
    int x = 0;
#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
    std::array<const int16_t*,8> input;
    std::array<int16_t*,8> destination;
    for (; x + 8 <= shape.widths.back(); x += 8) {
        for (int lane = 0; lane < V::width; lane += 8) {
            for (int i = 0; i < 8; ++i) {
                input[i] = packed + (x+i) * V::width + lane;
                destination[i] = output + shape.starts[group+lane+i] + x;
            }
            transpose8(input, destination);
        }
    }
#endif
    for (int lane = 0; lane < V::width; ++lane) {
        const int column = group+lane;
        auto* start = output + shape.starts[column];
        for (int i = x; i < shape.widths[column]; ++i) start[i] = packed[i*V::width+lane];
    }
}

struct CausalRows {
    int stride;
    std::vector<int16_t> detail, innovations;

    explicit CausalRows(int steps) : stride((steps + 1) * V::width), detail(3 * stride),
#ifdef ZX_CONTEXT_INNOVATION
                                    innovations(3 * stride) {}
#else
                                    innovations() {}
#endif

    int offset(int y) const { return (y + 3) % 3 * stride; }
};

class VectorPredictor {
    std::array<std::array<int,kLanes>,5> coefficients{};

    W272_HOT static int pair_weights(int16_t a, int16_t b) {
        return static_cast<int>((uint32_t(uint16_t(b)) << 16) | uint16_t(a));
    }

    W272_HOT V coefficient(int feature, V regime) const {
        return V::pick(coefficients[feature].data(),regime);
    }

public:
    explicit VectorPredictor(const RegimeWeights& weights) {
        for (int regime = 0; regime < kRegimes; ++regime) {
            const auto& w = weights[regime];
            coefficients[0][regime] = pair_weights(w[0],w[1]);
            coefficients[1][regime] = pair_weights(w[5],w[6]);
            coefficients[2][regime] = pair_weights(w[7],w[8]);
            coefficients[3][regime] = pair_weights(w[3],w[4]);
            coefficients[4][regime] = w[2];
        }
    }

    W272_HOT V predict(V west,V north,V far_west,V far_north,V curvature,
                       V along,V across,V guide,V other,V regime) const {
        auto result = V::splat(64) + V::dot_pair(west,north,coefficient(0,regime))
            + V::dot_pair(far_west,far_north,coefficient(1,regime))
            + V::dot_pair(along,across,coefficient(2,regime)) + curvature * coefficient(4,regime);
#ifdef ZX_CONTEXT_INNOVATION
        result = result + V::dot_pair(guide,other,coefficient(3,regime));
#else
        (void)guide;
        (void)other;
#endif
        return (result >> 7).max(V::splat(-4095)).min(V::splat(4095));
    }
};

W272_HOT V avg6(V sum) {
    // Above 1536 both context classifiers already saturate. On [0,1536]
    // 10923/65536 implements floor(n/6) with a single exact multiply/shift.
    return (sum.min(V::splat(1536)) * V::splat(10923)) >> 16;
}

class KnownRows {
    const Neighborhood& band;
    const Columns& columns;
    const int lane_group;
    const std::array<const int16_t*,4> planes;
    std::array<std::vector<int16_t>,4> signals;
    std::array<std::vector<int16_t>,4> low;
    std::array<int,4> low_tags{-3,-3,-3,-3};
    int row = 0;

    W272_HOT V coarse(int x, int dx, int dy) const {
        return V::from_i16(low[(row+dy+1)&3].data() + (x+dx+1)*V::width);
    }

public:
    KnownRows(const Neighborhood& source, const Columns& shape, int group)
        : band(source), columns(shape), lane_group(group),
          planes{source.guide, source.other, source.along, source.across} {
        for (size_t i = 0; i < planes.size(); ++i) {
            if (planes[i]) signals[i].resize(columns.steps * V::width);
        }
        if (!band.padded.empty()) {
            for (auto& line : low) line.resize((columns.steps+3)*V::width);
        }
    }

    void prepare(int y) {
        row = y;
        for (size_t i = 0; i < planes.size(); ++i) {
            if (planes[i]) pack_row(planes[i] + size_t(y) * band.width, signals[i].data(),
                                    columns, lane_group, band.width, false);
        }
        if (low[0].empty()) return;
        const int first = y - (band.direction == 1), last = y + 1 + (band.direction == 1);
        for (int from = first; from <= last; ++from) {
            const int slot = (from+1)&3;
            if (low_tags[slot] == from) continue;
            const auto* start = band.padded.data() + size_t(from+1)*band.stride + 1;
            pack_row(start,low[slot].data()+V::width,columns,lane_group,band.low_width,true);
            low_tags[slot] = from;
        }
    }

    W272_HOT V signal(size_t plane, int x) const {
        return signals[plane].empty() ? V::splat(0) : V::from_i16(signals[plane].data() + x*V::width);
    }

    W272_HOT std::pair<V,V> model_and_prediction(int x, V west, V far_west, V north, V northwest,
                                        V northeast, V far_north, const VectorPredictor& predictor
#ifdef ZX_CONTEXT_INNOVATION
                                        , V innovation_sum
#endif
                                        ) const {
        const auto zero = V::splat(0);
        auto curvature = zero, horizontal = zero, vertical = zero;
        if (!low[0].empty()) {
            const auto anchor = coarse(x,0,0), right = coarse(x,1,0), down = coarse(x,0,1);
            horizontal = (anchor - right).abs();
            vertical = (anchor - down).abs();
            switch (band.direction) {
                case 0: curvature = (anchor + right - coarse(x,-1,0) - coarse(x,2,0)) >> 2; break;
                case 1: curvature = (anchor + down - coarse(x,0,-1) - coarse(x,0,2)) >> 2; break;
                default: curvature = (anchor + coarse(x,1,1) - right - down) >> 1; break;
            }
        }
#ifdef ZX_CONTEXT_INNOVATION
        const auto a = signal(0,x), b = signal(1,x);
#else
        // Coarse and luma bands do not receive the fine chroma references.
        const auto a = zero, b = zero;
#endif
        const auto c = signal(2,x), d = signal(3,x);
        const auto n = avg6(west.abs() + far_west.abs() + north.abs() + northwest.abs() + northeast.abs() + far_north.abs()
                            + V::splat(3)).bit_width().min(V::splat(kLocal - 1));
        const auto s = ((horizontal + vertical).bit_width() >> 1).min(V::splat(kCoarse - 1));
        const auto g = ((a.abs() + b.abs() + c.abs() + d.abs()).bit_width() >> 1).min(V::splat(kGuide - 1));
        auto model = (n * V::splat(kCoarse) + s) * V::splat(kGuide) + g;
#ifdef ZX_CONTEXT_INNOVATION
        const auto error = avg6(innovation_sum + V::splat(3));
        const auto reference = (V::splat(1).shl(n) >> 1) + V::splat(1);
        const auto kind = V::choose(error * V::splat(3) < reference * V::splat(2), zero,
                                    V::choose(error * V::splat(2) < reference * V::splat(3), V::splat(1), V::splat(2)));
        model = model * V::splat(3) + kind;
#endif
        const auto regime = V::choose(vertical < horizontal, V::splat(1), zero)
                          + V::choose(zero < west * north, V::splat(2), zero);
        return {model,predictor.predict(west,north,far_west,far_north,curvature,c,d,a,b,regime)};
    }
};

template<class Process, class EndRow>
void traverse(const Neighborhood& band, int height, const Columns& columns, const RegimeWeights& weights,
              int first_lane, const Process& process, const EndRow& end_row) {
    CausalRows rows(columns.steps);
    const auto lengths = V::load(columns.widths.data() + first_lane);
    const VectorPredictor predictor(weights);
    const auto zero = V::splat(0);
    KnownRows known(band,columns,first_lane);
    for (int y = 0; y < height; ++y) {
        known.prepare(y);
        auto* current = rows.detail.data() + rows.offset(y);
        const auto* above = rows.detail.data() + rows.offset(y - 1);
        const auto* far_above = y > 1 ? rows.detail.data() + rows.offset(y - 2) : above;
        auto west = zero, far_west = zero;
#ifdef ZX_CONTEXT_INNOVATION
        auto* error_row = rows.innovations.data() + rows.offset(y);
        const auto* error_above = rows.innovations.data() + rows.offset(y - 1);
        const auto* error_far = y > 1 ? rows.innovations.data() + rows.offset(y - 2) : error_above;
        auto error_west = zero, error_older = zero;
#endif
        for (int x = 0; x < columns.steps; ++x) {
            const auto active = V::splat(x) < lengths;
            if (!V::any(active)) break;
            const auto right_exists = V::splat(x + 1) < lengths;
            const int offset = x * V::width;
            const auto north = V::from_i16(above + offset);
            const auto northwest = x ? V::from_i16(above + offset - V::width) : zero;
            const auto northeast = V::choose(right_exists, V::from_i16(above + offset + V::width), north);
            const auto far_north = V::from_i16(far_above + offset);
#ifdef ZX_CONTEXT_INNOVATION
            const auto error_north = V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset));
            const auto error_nw = x ? V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset - V::width)) : error_north;
            const auto error_ne = V::choose(right_exists,
                V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset + V::width)), error_north);
            const auto error_nn = V::from_u16(reinterpret_cast<const uint16_t*>(error_far + offset));
            const auto innovation_sum = error_west + error_older + error_north + error_nw + error_ne + error_nn;
#endif
            const auto [model, predicted] = known.model_and_prediction(x, west, far_west, north, northwest,
                                                                       northeast, far_north, predictor
#ifdef ZX_CONTEXT_INNOVATION
                                                                       , innovation_sum
#endif
                                                                       );
            const auto residual = process(known, y, x, active, model, predicted);
            const auto value = predicted + residual;
            if (V::any(V::both(active, V::either(value < V::splat(-32768), V::splat(32767) < value)))) {
                throw 8;
            }
            value.to_i16(current + offset);
            far_west = x ? west : value;
            west = value;
#ifdef ZX_CONTEXT_INNOVATION
            const auto error = residual.abs();
            error.to_i16(error_row + offset);
            error_older = x ? error_west : error;
            error_west = error;
#endif
        }
        end_row(y, current);
    }
}

RegimeWeights read_weights(const uint8_t*& cursor, const uint8_t* end) {
    RegimeWeights weights{};
    for (auto& row : weights) {
        for (int k = 0; k < kFeatures; ++k) {
            row[k] = static_cast<int16_t>(read(cursor, end, 2));
            if (std::abs(int(row[k])) > 256) throw 4;
        }
    }
    return weights;
}

std::vector<int32_t> read_lookup(const uint8_t*& cursor, const uint8_t* end) {
    // The active band owns its lookup table through the SIMD reconstruction.
    std::vector<int32_t> lookup(size_t(kModels) * kTotal);
    for (int model = 0; model < kModels; ++model) {
        const unsigned used = read(cursor, end, 1);
        auto* values = lookup.data() + size_t(model)*kTotal;
        if (!used) continue;
        unsigned start = 0, previous = 0;
        for (unsigned j = 0; j < used; ++j) {
            const unsigned key = read(cursor, end, 1);
            const unsigned gap = key == 255 ? read(cursor, end, 1) : key >> 3;
            const unsigned small = key == 255 ? read(cursor, end, 1) : key & 7;
            if (small > 7) throw 4;
            const unsigned token = previous + gap;
            unsigned freq = 1 + small;
            if (small == 7) {
                const auto a = read(cursor, end, 1);
                freq += (a & 127) + ((a & 128) ? read(cursor, end, 1) << 7 : 0);
            }
            if (token >= kSymbols || start + freq > kTotal) throw 4;
            const auto entry = int32_t(((token + 1) << 24) | ((freq - 1) << 12) | start);
            std::fill_n(values + start, freq, entry);
            start += freq;
            previous = token + 1;
        }
        if (start != kTotal) throw 5;
    }
    return lookup;
}

W272_HOT void refill_lanes(V& state, V& offset, V limit, const uint8_t* bytes, V::Mask active) {
    const auto needed = V::both(active, state < V::splat(kLower));
    if (!V::any(needed)) return;
    const auto twice = V::both(needed, state < V::splat(kLower >> 8));
    const auto count = V::choose(twice, V::splat(2), V::choose(needed, V::splat(1), V::splat(0)));
    const auto end = offset + count;
    if (V::any(V::both(needed, limit < end))) throw 6;
    const auto raw = V::gather_bytes(bytes,offset,needed);
    const auto one = (state << 8) | (raw & V::splat(255));
    const auto two = (one << 8) | ((raw >> 8) & V::splat(255));
    state = V::choose(needed, V::choose(twice, two, one), state);
    offset = end;
}

void decode_lanes(const Neighborhood& band, int height, int16_t* output,
                  const uint8_t* cursor, const uint8_t* end, bool has_lookahead) {
    using namespace w271::tight::profile;
    const Columns columns(band.width);
    const auto weights = read_weights(cursor, end);
    const auto lookup = [&] {
        [[maybe_unused]] Scope timer(decode_tables);
        return read_lookup(cursor, end);
    }();
    std::array<int, kLanes> sizes{}, starts{}, limits{}, states{};
    for (int lane = 0; lane < kLanes; ++lane) {
        const unsigned size = read(cursor, end, 4), state = read(cursor, end, 4);
        if (size >= INT32_MAX || state < kLower || state >= (kLower << 8)) throw 6;
        sizes[lane] = static_cast<int>(size);
        states[lane] = static_cast<int>(state);
    }
    if (end - cursor >= INT32_MAX - 4) throw 6;
    const int length = static_cast<int>(end - cursor);
    int position = 0;
    for (int lane = 0; lane < kLanes; ++lane) {
        if (sizes[lane] > length - position) throw 6;
        starts[lane] = position;
        position += sizes[lane];
        limits[lane] = position;
    }
    if (position != length) throw 9;
    // The gather reads four bytes while the lane consumes at most two. Read
    // the band directly when the enclosing stripe provides three guard bytes.
    auto* stream = cursor;
    std::unique_ptr<uint8_t[]> guard;
    if (!has_lookahead) {
        guard = std::make_unique_for_overwrite<uint8_t[]>(size_t(length) + 3);
        std::copy(cursor,end,guard.get());
        std::fill_n(guard.get()+length,3,uint8_t{});
        stream = guard.get();
    }
    [[maybe_unused]] Scope timer(samples);
    for (int group = 0; group < kLanes; group += V::width) {
        auto state = V::load(states.data() + group), offset = V::load(starts.data() + group);
        const auto limit = V::load(limits.data() + group);
        traverse(band, height, columns, weights, group,
            [&](const KnownRows&, int, int, V::Mask active, V model, V) {
                const auto slot = state & V::splat(kTotal - 1);
                const auto entry = V::gather(lookup.data(), (model << kBits) + slot);
                if (V::any(V::both(active, entry == V::splat(0)))) throw 7;
                const auto token = (entry >> 24) - V::splat(1);
                const auto freq = ((entry >> 12) & V::splat(kTotal - 1)) + V::splat(1);
                const auto update = (state >> kBits) * freq + slot - (entry & V::splat(kTotal - 1));
                state = V::choose(active, update, state);
                refill_lanes(state,offset,limit,stream,active);
                const auto extra = V::both(active, V::splat(63) < token);
                auto value = token;
                if (V::any(extra)) {
                    const auto width = V::choose(extra, ((token - V::splat(64)) >> 2) + V::splat(4), V::splat(0));
                    const auto low = state & (V::splat(1).shl(width) - V::splat(1));
                    value = V::choose(extra, (V::splat(4) + (token & V::splat(3))).shl(width) | low, token);
                    state = state.shr(width);
                    refill_lanes(state,offset,limit,stream,extra);
                }
                return (value >> 1) ^ (V::splat(0) - (value & V::splat(1)));
            }, [&](int y, const int16_t* row) { unpack_row(row,output+size_t(y)*band.width,columns,group); });
        if (V::any(V::either(offset < limit, limit < offset)) ||
            V::any(V::either(state < V::splat(kLower), V::splat(kLower) < state))) throw 9;
    }
}

}
