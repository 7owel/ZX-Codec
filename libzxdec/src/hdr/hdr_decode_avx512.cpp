// SPDX-License-Identifier: Apache-2.0
#include "hdr_decode.hpp"

#include <cstdint>
#include <immintrin.h>

namespace zxdec_hdr::avx512 {
namespace {

using V = __m512i;

template <class T> inline V add_v(V a, V b) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_add_epi16(a, b);
    else return _mm512_add_epi32(a, b);
}
template <class T> inline V sub_v(V a, V b) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_sub_epi16(a, b);
    else return _mm512_sub_epi32(a, b);
}
template <class T> inline V splat_v(int value) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_set1_epi16(static_cast<short>(value));
    else return _mm512_set1_epi32(value);
}
template <class T, int Shift> inline V shl_v(V v) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_slli_epi16(v, Shift);
    else return _mm512_slli_epi32(v, Shift);
}
template <class T, int Shift> inline V shr_v(V v) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_srli_epi16(v, Shift);
    else return _mm512_srli_epi32(v, Shift);
}
template <class T> inline V sign_fill(V v) noexcept {
    if constexpr (sizeof(T) == 2) return _mm512_srai_epi16(v, 15);
    else return _mm512_srai_epi32(v, 31);
}
template <class T, bool Floating, bool Inverse = false> inline V map_word(V v) noexcept {
    if constexpr (!Floating) return v;
    else {
        const V sign = sizeof(T) == 2 ? splat_v<T>(INT16_MIN) : splat_v<T>(INT32_MIN);
        V fill = sign_fill<T>(v);
        if constexpr (Inverse) fill = _mm512_xor_si512(fill, _mm512_set1_epi32(-1));
        return _mm512_xor_si512(v, _mm512_or_si512(sign, fill));
    }
}
template <class T, bool Tail> inline V load_words(const uint8_t* ptr, uint32_t mask) noexcept {
    if constexpr (!Tail) return _mm512_loadu_si512(ptr);
    else if constexpr (sizeof(T) == 2) return _mm512_maskz_loadu_epi16(mask, ptr);
    else return _mm512_maskz_loadu_epi32(static_cast<__mmask16>(mask), ptr);
}
template <class T, bool Tail> inline void store_words(uint8_t* ptr, V v, uint32_t mask) noexcept {
    if constexpr (!Tail) _mm512_storeu_si512(ptr, v);
    else if constexpr (sizeof(T) == 2) _mm512_mask_storeu_epi16(ptr, mask, v);
    else _mm512_mask_storeu_epi32(ptr, static_cast<__mmask16>(mask), v);
}
template <class T, bool Present, bool Tail>
inline V plane_words(const PlaneInput& plane, size_t p, uint32_t mask) noexcept {
    if constexpr (!Present) {
        if (!plane.ptr) return splat_v<T>(plane.fill);
    }
    if constexpr (Tail) {
        const V bytes = _mm512_maskz_loadu_epi8(mask, plane.ptr + p);
        if constexpr (sizeof(T) == 2) return _mm512_cvtepu8_epi16(_mm512_castsi512_si256(bytes));
        else return _mm512_cvtepu8_epi32(_mm512_castsi512_si128(bytes));
    } else if constexpr (sizeof(T) == 2) {
        return _mm512_cvtepu8_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(plane.ptr + p)));
    } else {
        return _mm512_cvtepu8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(plane.ptr + p)));
    }
}

template <class T> inline V prefix_v(V v, V& carry) noexcept {
    if constexpr (sizeof(T) == 2) v = add_v<T>(v, _mm512_bslli_epi128(v, 2));
    v = add_v<T>(v, _mm512_bslli_epi128(v, 4));
    v = add_v<T>(v, _mm512_bslli_epi128(v, 8));
    V totals = v;
    if constexpr (sizeof(T) == 2) totals = _mm512_shufflehi_epi16(totals, 255);
    totals = _mm512_shuffle_epi32(totals, static_cast<_MM_PERM_ENUM>(255));
    V offsets = _mm512_maskz_shuffle_i32x4(0xfff0, totals, totals, _MM_SHUFFLE(2, 1, 0, 0));
    const V pairs = add_v<T>(totals, offsets);
    offsets = add_v<T>(offsets, _mm512_maskz_shuffle_i32x4(0xff00, pairs, pairs, _MM_SHUFFLE(1, 0, 0, 0)));
    const V scan = add_v<T>(v, offsets);
    const V result = add_v<T>(scan, carry);
    if constexpr (sizeof(T) == 2) carry = add_v<T>(carry, _mm512_permutexvar_epi16(splat_v<T>(31), scan));
    else carry = add_v<T>(carry, _mm512_permutexvar_epi32(splat_v<T>(15), scan));
    return result;
}

template <class T, bool Floating, unsigned Mode, bool Present, bool HasRoot>
void decode_plane(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                  int w, int h, uint32_t* prev_scratch) noexcept {
    constexpr int lanes = 64 / sizeof(T);
    auto* previous = reinterpret_cast<uint8_t*>(prev_scratch);
    for (int y = 0; y < h; ++y) {
        const size_t row = size_t(y) * w;
        V carry = _mm512_setzero_si512();
        auto block = [&]<bool Tail>(int x, uint32_t mask) {
            const size_t p = row + x;
            V d = _mm512_or_si512(plane_words<T, Present, Tail>(planes[0], p, mask),
                                  shl_v<T, 8>(plane_words<T, Present, Tail>(planes[1], p, mask)));
            if constexpr (sizeof(T) == 4) {
                d = _mm512_or_si512(d, shl_v<T, 16>(plane_words<T, Present, Tail>(planes[2], p, mask)));
                d = _mm512_or_si512(d, shl_v<T, 24>(plane_words<T, Present, Tail>(planes[3], p, mask)));
            }
            V v = _mm512_xor_si512(shr_v<T, 1>(d),
                                   sub_v<T>(_mm512_setzero_si512(), _mm512_and_si512(d, splat_v<T>(1))));
            if constexpr (Mode & 1) v = prefix_v<T>(v, carry);
            if constexpr (Mode & 2) {
                auto* up = previous + size_t(x) * sizeof(T);
                if (y) v = add_v<T>(v, load_words<T, Tail>(up, mask));
                store_words<T, Tail>(up, v, mask);
            }
            if constexpr (HasRoot) v = add_v<T>(v, map_word<T, Floating>(load_words<T, Tail>(root + p * sizeof(T), mask)));
            store_words<T, Tail>(dst + p * sizeof(T), map_word<T, Floating, true>(v), mask);
        };
        int x = 0;
        for (; w - x >= lanes; x += lanes) block.template operator()<false>(x, ~0u);
        if (x < w) block.template operator()<true>(x, (1u << (w - x)) - 1u);
    }
}

template <class T, bool Floating, unsigned Mode>
void decode_mode(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                 int w, int h, uint32_t* previous) noexcept {
    bool present = planes[0].ptr && planes[1].ptr;
    if constexpr (sizeof(T) == 4) present = present && planes[2].ptr && planes[3].ptr;
    if (present) {
        if (root) decode_plane<T, Floating, Mode, true, true>(planes, dst, root, w, h, previous);
        else decode_plane<T, Floating, Mode, true, false>(planes, dst, root, w, h, previous);
    } else {
        if (root) decode_plane<T, Floating, Mode, false, true>(planes, dst, root, w, h, previous);
        else decode_plane<T, Floating, Mode, false, false>(planes, dst, root, w, h, previous);
    }
}

template <class T, bool Floating>
void dispatch_mode(unsigned mode, const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                   int w, int h, uint32_t* previous) noexcept {
    switch (mode) {
    case 0: return decode_mode<T, Floating, 0>(planes, dst, root, w, h, previous);
    case 1: return decode_mode<T, Floating, 1>(planes, dst, root, w, h, previous);
    case 2: return decode_mode<T, Floating, 2>(planes, dst, root, w, h, previous);
    default: return decode_mode<T, Floating, 3>(planes, dst, root, w, h, previous);
    }
}

} // namespace

void inverse(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
             uint8_t* dst, const uint8_t* root, int w, int h, uint32_t* prev_scratch) {
    if (width == 2) {
        if (floating) dispatch_mode<uint16_t, true>(mode, planes, dst, root, w, h, prev_scratch);
        else dispatch_mode<uint16_t, false>(mode, planes, dst, root, w, h, prev_scratch);
    } else {
        if (floating) dispatch_mode<uint32_t, true>(mode, planes, dst, root, w, h, prev_scratch);
        else dispatch_mode<uint32_t, false>(mode, planes, dst, root, w, h, prev_scratch);
    }
}

} // namespace zxdec_hdr::avx512
