// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <bit>
#include <cstdint>
#include <limits>

#if defined(_MSC_VER) && defined(_M_X64) && defined(W272_NO_X86_SIMD)
#include <intrin.h>
#endif

namespace zx_bits {
#if defined(_MSC_VER) && defined(_M_X64) && defined(W272_NO_X86_SIMD)
// Avoid the MSVC STL's runtime LZCNT, TZCNT and POPCNT branches in the baseline.
template<class T> inline int countl_zero(T value) {
    unsigned long index{};
    const bool found = sizeof(T) <= 4 ? _BitScanReverse(&index, static_cast<unsigned long>(value))
                                     : _BitScanReverse64(&index, value);
    constexpr int width = std::numeric_limits<T>::digits;
    return found ? width - 1 - int(index) : width;
}

template<class T> inline int countr_zero(T value) {
    unsigned long index{};
    const bool found = sizeof(T) <= 4 ? _BitScanForward(&index, static_cast<unsigned long>(value))
                                     : _BitScanForward64(&index, value);
    return found ? int(index) : std::numeric_limits<T>::digits;
}

template<class T> inline int bit_width(T value) {
    return std::numeric_limits<T>::digits - countl_zero(value);
}

template<class T> constexpr int popcount(T value) {
    uint64_t bits = value;
    bits -= (bits >> 1) & UINT64_C(0x5555555555555555);
    bits = (bits & UINT64_C(0x3333333333333333)) + ((bits >> 2) & UINT64_C(0x3333333333333333));
    bits = (bits + (bits >> 4)) & UINT64_C(0x0f0f0f0f0f0f0f0f);
    return int((bits * UINT64_C(0x0101010101010101)) >> 56);
}
#else
using std::bit_width;
using std::countl_zero;
using std::countr_zero;
using std::popcount;
#endif

template<class T> constexpr T gcd(T a, T b) {
    while (b) {
        const T remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}
}
