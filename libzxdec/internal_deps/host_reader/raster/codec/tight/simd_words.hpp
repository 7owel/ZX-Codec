// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>

// This header is private to each dispatch translation unit. The scalar,
// eight-lane and sixteen-lane implementations execute the same stripe syntax.
namespace {

#if defined(W271_AVX512_DOT)
struct Words {
    using Mask = __mmask16;
    static constexpr int width = 16;
    __m512i value;

    static Words splat(int n) { return {_mm512_set1_epi32(n)}; }
    static Words load(const int* p) { return {_mm512_loadu_si512(p)}; }
    static Words from_i16(const int16_t* p) {
        return {_mm512_cvtepi16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)))};
    }
    static Words from_u16(const uint16_t* p) {
        return {_mm512_cvtepu16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)))};
    }
    void store(int* p) const { _mm512_storeu_si512(p, value); }
    void to_i16(int16_t* p) const { _mm256_storeu_si256(reinterpret_cast<__m256i*>(p), _mm512_cvtepi32_epi16(value)); }
    Words operator+(Words rhs) const { return {_mm512_add_epi32(value, rhs.value)}; }
    Words operator-(Words rhs) const { return {_mm512_sub_epi32(value, rhs.value)}; }
    Words operator*(Words rhs) const { return {_mm512_mullo_epi32(value, rhs.value)}; }
    Words operator&(Words rhs) const { return {_mm512_and_si512(value, rhs.value)}; }
    Words operator|(Words rhs) const { return {_mm512_or_si512(value, rhs.value)}; }
    Words operator^(Words rhs) const { return {_mm512_xor_si512(value, rhs.value)}; }
    Words operator<<(int bits) const { return {_mm512_slli_epi32(value, bits)}; }
    Words operator>>(int bits) const { return {_mm512_srai_epi32(value, bits)}; }
    Words shl(Words bits) const { return {_mm512_sllv_epi32(value, bits.value)}; }
    Words shr(Words bits) const { return {_mm512_srlv_epi32(value, bits.value)}; }
    Words abs() const { return {_mm512_abs_epi32(value)}; }
    Words min(Words rhs) const { return {_mm512_min_epi32(value, rhs.value)}; }
    Words max(Words rhs) const { return {_mm512_max_epi32(value, rhs.value)}; }
    Mask operator<(Words rhs) const { return _mm512_cmplt_epi32_mask(value, rhs.value); }
    Mask operator==(Words rhs) const { return _mm512_cmpeq_epi32_mask(value, rhs.value); }
    static Mask both(Mask a, Mask b) { return a & b; }
    static Mask either(Mask a, Mask b) { return a | b; }
    static Mask except(Mask a, Mask b) { return a & ~b; }
    static bool any(Mask mask) { return mask != 0; }
    static Words choose(Mask mask, Words a, Words b) { return {_mm512_mask_blend_epi32(mask, b.value, a.value)}; }
    Words bit_width() const {
#if defined(_MSC_VER) || defined(__AVX512CD__)
        return {_mm512_sub_epi32(_mm512_set1_epi32(32),_mm512_lzcnt_epi32(value))};
#else
        const Words exponent{_mm512_castps_si512(_mm512_cvtepi32_ps(value))};
        return ((exponent >> 23) - splat(126)).max(splat(0));
#endif
    }
    static Words pick(const int* values, Words index) {
        return {_mm512_permutexvar_epi32(index.value, load(values).value)};
    }
    static Words dot_pair(Words a, Words b, Words weights) {
        const auto packed = _mm512_ternarylogic_epi32(a.value,_mm512_set1_epi32(65535),
                                                      _mm512_slli_epi32(b.value,16),0xea);
        return {_mm512_madd_epi16(packed,weights.value)};
    }
    static Words gather(const int32_t* data, Words index) {
        return {_mm512_i32gather_epi32(index.value, data, 4)};
    }
    static Words gather_bytes(const void* data, Words index, Mask mask) {
        return {_mm512_mask_i32gather_epi32(_mm512_setzero_si512(), mask, index.value, data, 1)};
    }
    static Words div_positive(Words numerator, Words denominator) {
        return {_mm512_cvttps_epi32(_mm512_div_ps(_mm512_cvtepi32_ps(numerator.value),
                                                 _mm512_cvtepi32_ps(denominator.value)))};
    }
};
#elif defined(W271_AVX2_DOT)
struct Words {
    using Mask = __m256i;
    static constexpr int width = 8;
    __m256i value;

    static Words splat(int n) { return {_mm256_set1_epi32(n)}; }
    static Words load(const int* p) { return {_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p))}; }
    static Words from_i16(const int16_t* p) {
        return {_mm256_cvtepi16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))};
    }
    static Words from_u16(const uint16_t* p) {
        return {_mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))};
    }
    void store(int* p) const { _mm256_storeu_si256(reinterpret_cast<__m256i*>(p), value); }
    void to_i16(int16_t* p) const {
        const auto v = _mm256_and_si256(value, _mm256_set1_epi32(65535));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(p),
                        _mm_packus_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1)));
    }
    Words operator+(Words rhs) const { return {_mm256_add_epi32(value, rhs.value)}; }
    Words operator-(Words rhs) const { return {_mm256_sub_epi32(value, rhs.value)}; }
    Words operator*(Words rhs) const { return {_mm256_mullo_epi32(value, rhs.value)}; }
    Words operator&(Words rhs) const { return {_mm256_and_si256(value, rhs.value)}; }
    Words operator|(Words rhs) const { return {_mm256_or_si256(value, rhs.value)}; }
    Words operator^(Words rhs) const { return {_mm256_xor_si256(value, rhs.value)}; }
    Words operator<<(int bits) const { return {_mm256_slli_epi32(value, bits)}; }
    Words operator>>(int bits) const { return {_mm256_srai_epi32(value, bits)}; }
    Words shl(Words bits) const { return {_mm256_sllv_epi32(value, bits.value)}; }
    Words shr(Words bits) const { return {_mm256_srlv_epi32(value, bits.value)}; }
    Words abs() const { return {_mm256_abs_epi32(value)}; }
    Words min(Words rhs) const { return {_mm256_min_epi32(value, rhs.value)}; }
    Words max(Words rhs) const { return {_mm256_max_epi32(value, rhs.value)}; }
    Mask operator<(Words rhs) const { return _mm256_cmpgt_epi32(rhs.value, value); }
    Mask operator==(Words rhs) const { return _mm256_cmpeq_epi32(value, rhs.value); }
    static Mask both(Mask a, Mask b) { return _mm256_and_si256(a, b); }
    static Mask either(Mask a, Mask b) { return _mm256_or_si256(a, b); }
    static Mask except(Mask a, Mask b) { return _mm256_andnot_si256(b, a); }
    static bool any(Mask mask) { return _mm256_movemask_ps(_mm256_castsi256_ps(mask)) != 0; }
    static Words choose(Mask mask, Words a, Words b) { return {_mm256_blendv_epi8(b.value, a.value, mask)}; }
    Words bit_width() const {
        const Words exponent{_mm256_castps_si256(_mm256_cvtepi32_ps(value))};
        return ((exponent >> 23) - splat(126)).max(splat(0));
    }
    static Words pick(const int* values, Words index) {
        return {_mm256_permutevar8x32_epi32(load(values).value, index.value)};
    }
    static Words dot_pair(Words a, Words b, Words weights) {
        const auto packed = _mm256_or_si256(_mm256_and_si256(a.value,_mm256_set1_epi32(65535)),
                                           _mm256_slli_epi32(b.value,16));
        return {_mm256_madd_epi16(packed,weights.value)};
    }
    static Words gather(const int32_t* data, Words index) { return {_mm256_i32gather_epi32(data, index.value, 4)}; }
    static Words gather_bytes(const void* data, Words index, Mask mask) {
        return {_mm256_mask_i32gather_epi32(_mm256_setzero_si256(), static_cast<const int*>(data), index.value, mask, 1)};
    }
    static Words div_positive(Words numerator, Words denominator) {
        return {_mm256_cvttps_epi32(_mm256_div_ps(_mm256_cvtepi32_ps(numerator.value),
                                                 _mm256_cvtepi32_ps(denominator.value)))};
    }
};
#else
struct Words {
    using Mask = bool;
    static constexpr int width = 1;
    int value;

    static Words splat(int n) { return {n}; }
    static Words load(const int* p) { return {*p}; }
    static Words from_i16(const int16_t* p) { return {*p}; }
    static Words from_u16(const uint16_t* p) { return {*p}; }
    void store(int* p) const { *p = value; }
    void to_i16(int16_t* p) const { *p = static_cast<int16_t>(value); }
    Words operator+(Words rhs) const { return {value + rhs.value}; }
    Words operator-(Words rhs) const { return {value - rhs.value}; }
    Words operator*(Words rhs) const { return {value * rhs.value}; }
    Words operator&(Words rhs) const { return {value & rhs.value}; }
    Words operator|(Words rhs) const { return {value | rhs.value}; }
    Words operator^(Words rhs) const { return {value ^ rhs.value}; }
    Words operator<<(int bits) const { return {static_cast<int>(static_cast<std::uint32_t>(value) << bits)}; }
    Words operator>>(int bits) const { return {value >> bits}; }
    Words shl(Words bits) const { return *this << bits.value; }
    Words shr(Words bits) const { return {static_cast<int>(static_cast<std::uint32_t>(value) >> bits.value)}; }
    Words abs() const { return {value < 0 ? -value : value}; }
    Words min(Words rhs) const { return {std::min(value, rhs.value)}; }
    Words max(Words rhs) const { return {std::max(value, rhs.value)}; }
    Mask operator<(Words rhs) const { return value < rhs.value; }
    Mask operator==(Words rhs) const { return value == rhs.value; }
    static Mask both(Mask a, Mask b) { return a && b; }
    static Mask either(Mask a, Mask b) { return a || b; }
    static Mask except(Mask a, Mask b) { return a && !b; }
    static bool any(Mask mask) { return mask; }
    static Words choose(Mask mask, Words a, Words b) { return mask ? a : b; }
    Words bit_width() const { return {static_cast<int>(std::bit_width(static_cast<unsigned>(value)))}; }
    static Words pick(const int* values, Words index) { return {values[index.value]}; }
    static Words dot_pair(Words a, Words b, Words weights) {
        return {a.value * static_cast<int16_t>(weights.value) + b.value * (weights.value >> 16)};
    }
    static Words gather(const int32_t* data, Words index) { return {data[index.value]}; }
    static Words gather_bytes(const void* data, Words index, Mask mask) {
        if (!mask) return {0};
        const auto* p = static_cast<const uint8_t*>(data) + index.value;
        const auto word = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
        return {static_cast<int>(word)};
    }
    static Words div_positive(Words numerator, Words denominator) { return {numerator.value / denominator.value}; }
};
#endif

}
