// SPDX-License-Identifier: Apache-2.0
#pragma once
// Pure compile-time whitelist RAW predictor helpers for libzxdec (Apache-2.0).
// Excludes legacy mode 0 (Rice) decoding.

#include "entropy.hpp"

namespace rw {
struct Shape {
    uint32_t w, h, ch;
    bool bayer;
    std::array<Byte, 4> cfa;
    int black = 0;
    unsigned phase(unsigned x, unsigned y, unsigned c) const { return bayer ? ((y & 1) * 2 + (x & 1)) : c; }
};

struct CodeMap {
    uint16_t base = 0;
    Byte shift = 0;
    Words values;

    uint16_t inverse(unsigned v) const {
        if (values.empty()) {
            uint32_t raw = base + (v << shift);
            need(raw <= 65535, "invalid ADC index");
            return uint16_t(raw);
        }
        need(v < values.size(), "invalid sparse ADC index");
        return values[v];
    }
};
using Maps = std::array<CodeMap, 4>;

inline void restore_row(const Shape& s, const Maps& maps, unsigned x, unsigned y, unsigned w,
                        const uint16_t* src, uint16_t* dst) {
    unsigned xx = 0;
    if (s.bayer) {
        const auto& m0 = maps[s.phase(x, y, 0)], &m1 = maps[s.phase(x + 1, y, 0)];
        if (m0.values.empty() && m1.values.empty()) {
            auto pair = [](unsigned a, unsigned b) { return _mm256_set1_epi32(int(a | (b << 16))); };
            auto bases = pair(m0.base, m1.base), scale = pair(1u << m0.shift, 1u << m1.shift);
            auto limits = pair((65535u - m0.base) >> m0.shift, (65535u - m1.base) >> m1.shift);
            for (; xx + 16 <= w; xx += 16) {
                auto v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + xx));
                auto excess = _mm256_subs_epu16(v, limits);
                need(_mm256_testz_si256(excess, excess) != 0, "invalid ADC index");
                auto raw = _mm256_add_epi16(_mm256_mullo_epi16(v, scale), bases);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + xx), raw);
            }
        }
    }
    for (; xx < w; xx++)
        for (unsigned c = 0; c < s.ch; c++) {
            size_t i = size_t(xx) * s.ch + c;
            dst[i] = maps[s.phase(x + xx, y, c)].inverse(src[i]);
        }
}

inline int median_predict(int a, int b, int c) { return a + b - std::clamp(c, std::min(a, b), std::max(a, b)); }

inline Words z_read(const Shape& s, View in) {
    size_t stride = size_t(s.w) * s.ch * (s.bayer ? 2 : 1), n = sample_count(s.w, s.h, s.ch);
    auto bits = expand(in, 2 * n);
    Words a(n);
    size_t i = 0;
#if defined(__AVX2__)
    // Each component depends only on the same position one predictor
    // stride back. Never load across the initially unpredicted prefix.
    const auto one = _mm256_set1_epi16(1);
    for (size_t start = 0; start < n; start += stride) {
        const size_t end = std::min(n, start + stride);
        for (; i + 16 <= end; i += 16) {
            const auto lo = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(bits.data() + i)));
            const auto hi = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(bits.data() + n + i)));
            const auto z = _mm256_or_si256(lo, _mm256_slli_epi16(hi, 8));
            const auto sign = _mm256_sub_epi16(_mm256_setzero_si256(), _mm256_and_si256(z, one));
            auto v = _mm256_xor_si256(_mm256_srli_epi16(z, 1), sign);
            if (start) v = _mm256_add_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a.data() + i - stride)));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(a.data() + i), v);
        }
        for (; i < end; ++i)
            a[i] = uint16_t(unfold(bits[i] | (bits[n + i] << 8)) + (start ? a[i - stride] : 0));
    }
#else
    for (; i < n; ++i)
        a[i] = uint16_t(unfold(bits[i] | (bits[n + i] << 8)) + (i >= stride ? a[i - stride] : 0));
#endif
    return a;
}

template <class Entropy>
inline void model_read(const Shape& s, Words& a, bool green, bool context, Entropy& coder) {
    unsigned step = s.bayer ? 2 : 1;
    size_t row = size_t(s.w) * s.ch, n = a.size();
    std::vector<int> plane(n);
    Words errors(n);
    bool guide = green && s.bayer;
    for (int pass = 0; pass < (guide ? 2 : 1); pass++) {
        for (unsigned y = 0; y < s.h; y++) {
            unsigned first = 0, skip = 1;
            if (guide) {
                first = ((s.cfa[(y & 1) * 2] == 1) != (pass == 0));
                skip = 2;
            }
            for (unsigned x = first; x < s.w; x += skip)
                for (unsigned c = 0; c < s.ch; c++) {
                    unsigned ph = s.phase(x, y, c);
                    size_t i = size_t(y) * row + size_t(x) * s.ch + c;
                    size_t dx = size_t(step) * s.ch, dy = size_t(step) * row;
                    bool left = x >= step, above = y >= step;
                    int base = 0;
                    if (guide && pass == 1) {
                        int sum = 0, num = 0;
                        if (x) { sum += a[i - 1]; num++; }
                        if (x + 1 < s.w) { sum += a[i + 1]; num++; }
                        if (y) { sum += a[i - row]; num++; }
                        if (y + 1 < s.h) { sum += a[i + row]; num++; }
                        base = num ? (sum + num / 2) / num : 0;
                    }
                    int l = left ? plane[i - dx] : 0, u = above ? plane[i - dy] : l;
                    if (!left) l = u;
                    int ul = left && above ? plane[i - dy - dx] : u;
                    int p = median_predict(l, u, ul);
                    if (guide && pass == 0 && y) {
                        bool west = x > 0, east = x + 1 < s.w;
                        int nw = west ? a[i - row - 1] : 0, ne = east ? a[i - row + 1] : nw;
                        if (!west) nw = ne;
                        int gl = west && y >= 2 && x >= 2 ? std::abs(nw - int(a[i - 2 * row - 2])) : 0;
                        int gr = east && y >= 2 && x + 2 < s.w ? std::abs(ne - int(a[i - 2 * row + 2])) : 0;
                        int diagonal = gl > 2 * gr + 2 ? (nw + 3 * ne + 2) / 4 : gr > 2 * gl + 2 ? (3 * nw + ne + 2) / 4 : (nw + ne + 1) / 2;
                        p = above ? (3 * diagonal + p + 2) / 4 : diagonal;
                    }
                    int prediction = std::clamp(p + base, 0, 65535);
                    unsigned ctx = ph * 27;
                    if (context) {
                        int activity = (std::abs(l - ul) + std::abs(u - ul) +
                                        (left ? errors[i - dx] : 0) + (above ? errors[i - dy] : 0) + 2) / 4;
                        int grad = std::min(8, int(std::bit_width(unsigned(activity))));
                        int level = std::max(0, prediction - s.black);
                        int light = level < 32 ? 0 : level < 256 ? 1 : 2;
                        ctx += unsigned(light * 9 + grad);
                    }
                    unsigned v = coder.value(ctx);
                    a[i] = uint16_t(prediction + unfold(v));
                    errors[i] = uint16_t(std::min(65535, std::abs(int(a[i]) - prediction)));
                    plane[i] = int(a[i]) - base;
                }
        }
    }
}

inline Words compact_read(const Shape& s, View b, bool green, bool context) {
    Words a(sample_count(s.w, s.h, s.ch));
    RansReader e(b);
    model_read(s, a, green, context, e);
    e.end();
    return a;
}

} // namespace rw
