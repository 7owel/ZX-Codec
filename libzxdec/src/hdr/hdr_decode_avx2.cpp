// SPDX-License-Identifier: Apache-2.0
#include "hdr_decode.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <immintrin.h>

namespace zxdec_hdr::avx2 {
namespace {

template <class T> inline T load_u(const uint8_t* p) noexcept {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}
template <class T> inline void store_u(uint8_t* p, T v) noexcept {
    std::memcpy(p, &v, sizeof(T));
}

template <class T> constexpr T kSign = T(1) << (sizeof(T) * 8 - 1);
template <class T> inline T key_of(T a) noexcept { return (a & kSign<T>) ? T(~a) : T(a ^ kSign<T>); }
template <class T> inline T unkey_of(T a) noexcept { return (a & kSign<T>) ? T(a ^ kSign<T>) : T(~a); }
template <class T> inline T unzig_of(T a) noexcept { return T((a >> 1) ^ (0u - (a & 1))); }

inline __m256i keys16(__m256i u) noexcept {
    return _mm256_xor_si256(u, _mm256_or_si256(_mm256_srai_epi16(u, 15), _mm256_set1_epi16(short(0x8000))));
}
inline __m256i unkeys16(__m256i k) noexcept {
    const __m256i mask = _mm256_or_si256(_mm256_cmpgt_epi16(k, _mm256_set1_epi16(-1)), _mm256_set1_epi16(short(0x8000)));
    return _mm256_xor_si256(k, mask);
}
inline __m256i keys32(__m256i u) noexcept {
    return _mm256_xor_si256(u, _mm256_or_si256(_mm256_srai_epi32(u, 31), _mm256_set1_epi32(INT32_MIN)));
}

template <int mode, bool floating>
void inverse16_impl(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                    int w, int h, uint32_t* prev_scratch) noexcept {
    const auto zero = _mm256_setzero_si256();
    const auto one = _mm256_set1_epi16(1);
    const auto last_word = _mm256_set1_epi16(0x0f0e);
    auto* previous = reinterpret_cast<uint8_t*>(prev_scratch);
    for (int y = 0; y < h; ++y) {
        size_t p = size_t(y) * w;
        auto carry = zero;
        int x = 0;
        for (; w - x >= 16; x += 16, p += 16) {
            const auto read_plane = [p](const PlaneInput& plane) {
                return plane.ptr ? _mm_loadu_si128(reinterpret_cast<const __m128i*>(plane.ptr + p))
                                 : _mm_set1_epi8(static_cast<char>(plane.fill));
            };
            const auto lo = read_plane(planes[0]);
            const auto hi = read_plane(planes[1]);
            auto value = _mm256_set_m128i(_mm_unpackhi_epi8(lo, hi), _mm_unpacklo_epi8(lo, hi));
            value = _mm256_xor_si256(_mm256_srli_epi16(value, 1),
                _mm256_sub_epi16(zero, _mm256_and_si256(value, one)));
            if constexpr (mode & 1) {
                value = _mm256_add_epi16(value, _mm256_slli_si256(value, 2));
                value = _mm256_add_epi16(value, _mm256_slli_si256(value, 4));
                value = _mm256_add_epi16(value, _mm256_slli_si256(value, 8));
                const auto lower = _mm256_permute2x128_si256(value, value, 0x08);
                value = _mm256_add_epi16(value, _mm256_shuffle_epi8(lower, last_word));
                value = _mm256_add_epi16(value, carry);
                const auto upper = _mm256_permute2x128_si256(value, value, 0x11);
                carry = _mm256_shuffle_epi8(upper, last_word);
            }
            if constexpr (mode & 2) {
                auto* up = previous + size_t(x) * 2;
                if (y) value = _mm256_add_epi16(value, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(up)));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(up), value);
            }
            if (root) {
                auto base = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(root + 2 * p));
                if constexpr (floating) base = keys16(base);
                value = _mm256_add_epi16(value, base);
            }
            if constexpr (floating) value = unkeys16(value);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + 2 * p), value);
        }
        uint16_t tail = uint16_t(_mm_extract_epi16(_mm256_castsi256_si128(carry), 0));
        for (; x < w; ++x, ++p) {
            auto value = unzig_of(uint16_t(planes[0].at(p) | (uint16_t(planes[1].at(p)) << 8)));
            if constexpr (mode & 1) value = (tail = uint16_t(tail + value));
            if constexpr (mode & 2) {
                auto* up = previous + size_t(x) * 2;
                if (y) value = uint16_t(value + load_u<uint16_t>(up));
                store_u(up, value);
            }
            if (root) {
                const auto base = load_u<uint16_t>(root + 2 * p);
                value = uint16_t(value + (floating ? key_of(base) : base));
            }
            store_u(dst + 2 * p, floating ? unkey_of(value) : value);
        }
    }
}

template <int mode, bool floating>
void inverse32_impl(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                    int w, int h, uint32_t* prev_scratch) noexcept {
    const auto zero = _mm256_setzero_si256();
    const auto one = _mm256_set1_epi32(1);
    const auto sign = _mm256_set1_epi32(INT32_MIN);
    for (int y = 0; y < h; ++y) {
        size_t p = size_t(y) * w;
        auto carry = zero;
        int x = 0;
        for (; w - x >= 8; x += 8, p += 8) {
            const auto read_plane = [p](const PlaneInput& plane) {
                return plane.ptr ? _mm_loadl_epi64(reinterpret_cast<const __m128i*>(plane.ptr + p))
                                 : _mm_set1_epi8(static_cast<char>(plane.fill));
            };
            const auto ab = _mm_unpacklo_epi8(read_plane(planes[0]), read_plane(planes[1]));
            const auto cd = _mm_unpacklo_epi8(read_plane(planes[2]), read_plane(planes[3]));
            auto value = _mm256_set_m128i(_mm_unpackhi_epi16(ab, cd), _mm_unpacklo_epi16(ab, cd));
            value = _mm256_xor_si256(_mm256_srli_epi32(value, 1),
                _mm256_sub_epi32(zero, _mm256_and_si256(value, one)));
            if constexpr (mode & 1) {
                value = _mm256_add_epi32(value, _mm256_slli_si256(value, 4));
                value = _mm256_add_epi32(value, _mm256_slli_si256(value, 8));
                const auto lower = _mm256_permute2x128_si256(value, value, 0x08);
                value = _mm256_add_epi32(value, _mm256_shuffle_epi32(lower, 255));
                value = _mm256_add_epi32(value, carry);
                carry = _mm256_permutevar8x32_epi32(value, _mm256_set1_epi32(7));
            }
            if constexpr (mode & 2) {
                auto* up = prev_scratch + x;
                if (y) value = _mm256_add_epi32(value, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(up)));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(up), value);
            }
            if (root) {
                auto base = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(root + 4 * p));
                if constexpr (floating) base = keys32(base);
                value = _mm256_add_epi32(value, base);
            }
            if constexpr (floating) {
                const auto mask = _mm256_or_si256(sign, _mm256_cmpgt_epi32(value, _mm256_set1_epi32(-1)));
                value = _mm256_xor_si256(value, mask);
            }
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + 4 * p), value);
        }
        uint32_t tail = uint32_t(_mm256_extract_epi32(carry, 0));
        for (; x < w; ++x, ++p) {
            uint32_t d = 0;
            for (unsigned b = 0; b < 4; ++b) d |= uint32_t(planes[b].at(p)) << (8 * b);
            auto value = unzig_of(d);
            if constexpr (mode & 1) value = (tail = uint32_t(tail + value));
            if constexpr (mode & 2) {
                if (y) value += prev_scratch[x];
                prev_scratch[x] = value;
            }
            if (root) {
                const auto base = load_u<uint32_t>(root + 4 * p);
                value = uint32_t(value + (floating ? key_of(base) : base));
            }
            store_u(dst + 4 * p, floating ? unkey_of(value) : value);
        }
    }
}

} // namespace

void inverse(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
             uint8_t* dst, const uint8_t* root, int w, int h, uint32_t* prev_scratch) {
    if (width == 2) {
        if (floating) {
            switch (mode) {
            case 0: return inverse16_impl<0, true>(planes, dst, root, w, h, prev_scratch);
            case 1: return inverse16_impl<1, true>(planes, dst, root, w, h, prev_scratch);
            case 2: return inverse16_impl<2, true>(planes, dst, root, w, h, prev_scratch);
            default: return inverse16_impl<3, true>(planes, dst, root, w, h, prev_scratch);
            }
        } else {
            switch (mode) {
            case 0: return inverse16_impl<0, false>(planes, dst, root, w, h, prev_scratch);
            case 1: return inverse16_impl<1, false>(planes, dst, root, w, h, prev_scratch);
            case 2: return inverse16_impl<2, false>(planes, dst, root, w, h, prev_scratch);
            default: return inverse16_impl<3, false>(planes, dst, root, w, h, prev_scratch);
            }
        }
    } else {
        if (floating) {
            switch (mode) {
            case 0: return inverse32_impl<0, true>(planes, dst, root, w, h, prev_scratch);
            case 1: return inverse32_impl<1, true>(planes, dst, root, w, h, prev_scratch);
            case 2: return inverse32_impl<2, true>(planes, dst, root, w, h, prev_scratch);
            default: return inverse32_impl<3, true>(planes, dst, root, w, h, prev_scratch);
            }
        } else {
            switch (mode) {
            case 0: return inverse32_impl<0, false>(planes, dst, root, w, h, prev_scratch);
            case 1: return inverse32_impl<1, false>(planes, dst, root, w, h, prev_scratch);
            case 2: return inverse32_impl<2, false>(planes, dst, root, w, h, prev_scratch);
            default: return inverse32_impl<3, false>(planes, dst, root, w, h, prev_scratch);
            }
        }
    }
}

} // namespace zxdec_hdr::avx2
