// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../include/zx_simd_runtime.h"
#include <cstdint>
#ifdef ZX_NATIVE_X86_AVX2
#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

namespace zx_bmi2 {
inline bool available() { return zx_simd_bmi2(); }

#if defined(ZX_SEPARATE_X86_FEATURES)
uint64_t linux_extract(uint64_t value, uint64_t mask);
uint64_t linux_deposit(uint64_t value, uint64_t mask);
static inline uint64_t extract(uint64_t value, uint64_t mask) { return linux_extract(value, mask); }
static inline uint64_t deposit(uint64_t value, uint64_t mask) { return linux_deposit(value, mask); }
#elif defined(ZX_NATIVE_X86_AVX2)
#if defined(__GNUC__) && !defined(_MSC_VER)
__attribute__((target("bmi2")))
#endif
inline uint64_t extract(uint64_t value, uint64_t mask) { return _pext_u64(value, mask); }

#if defined(__GNUC__) && !defined(_MSC_VER)
__attribute__((target("bmi2")))
#endif
inline uint64_t deposit(uint64_t value, uint64_t mask) { return _pdep_u64(value, mask); }
#else
inline uint64_t extract(uint64_t value, uint64_t mask) {
    uint64_t result = 0;
    for (uint64_t bit = 1; mask; bit <<= 1) {
        const auto lowest = mask & (0 - mask);
        if (value & lowest) result |= bit;
        mask &= mask - 1;
    }
    return result;
}
inline uint64_t deposit(uint64_t value, uint64_t mask) {
    uint64_t result = 0;
    for (uint64_t bit = 1; mask; bit <<= 1) {
        const auto lowest = mask & (0 - mask);
        if (value & bit) result |= lowest;
        mask &= mask - 1;
    }
    return result;
}
#endif
}
