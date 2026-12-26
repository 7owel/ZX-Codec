// SPDX-License-Identifier: Apache-2.0
#ifndef ZX_SIMD_RUNTIME_H
#define ZX_SIMD_RUNTIME_H
#include <stdint.h>
#ifdef __cplusplus
#include <atomic>
#endif
#include <stdlib.h>
#include <string.h>
#ifdef _MSC_VER
#include <intrin.h>
#endif

#if defined(_M_X64) || defined(__x86_64__)
# ifdef _MSC_VER
#  include <intrin.h>
# else
#  include <cpuid.h>
# endif
# define ZX_SIMD_X64 1
#endif

enum {
    ZX_SIMD_AVX2 = 1, ZX_SIMD_F16C = 2, ZX_SIMD_FMA = 4,
    ZX_SIMD_AVX512 = 8, ZX_SIMD_BMI2 = 16, ZX_SIMD_PCLMUL = 32
};

#if defined(ZX_SIMD_X64)
static inline void zx_simd_cpuid(unsigned leaf, unsigned regs[4]) {
#ifdef _MSC_VER
    int values[4];
    __cpuidex(values, (int)leaf, 0);
    memcpy(regs, values, sizeof(values));
#else
    __cpuid_count(leaf, 0, regs[0], regs[1], regs[2], regs[3]);
#endif
}
#endif

/* Hardware plus OS support for saving/restoring the vector registers. */
#ifdef ZX_SEPARATE_X86_FEATURES
#ifdef __cplusplus
extern "C"
#endif
unsigned zx_linux_detect_features(void);
static inline unsigned zx_simd_detect(void) { return zx_linux_detect_features(); }
#else
static inline unsigned zx_simd_detect(void) {
    unsigned features = 0;
#if defined(ZX_SIMD_X64)
    unsigned regs[4], leaf1, leaf7 = 0, max_leaf, xcr;
    zx_simd_cpuid(0, regs);
    max_leaf = regs[0];
    if (max_leaf < 1) return 0;
    zx_simd_cpuid(1, regs);
    leaf1 = regs[2];
    /* The CRC leaf uses legacy XMM instructions and has no AVX state dependency. */
    {
        const unsigned pclmul = (1u << 1) | (1u << 9) | (1u << 19);
        if ((leaf1 & pclmul) == pclmul) features |= ZX_SIMD_PCLMUL;
    }
    if (max_leaf >= 7) {
        zx_simd_cpuid(7, regs);
        leaf7 = regs[1];
    }
    if ((leaf1 & (3u << 27)) != (3u << 27)) return features;
#ifdef _MSC_VER
    xcr = (unsigned)_xgetbv(0);
#else
    unsigned high;
    __asm__("xgetbv" : "=a"(xcr), "=d"(high) : "c"(0));
#endif
    if ((xcr & 6u) != 6u) return features;
    if (leaf1 & (1u << 29)) features |= ZX_SIMD_F16C;
    if (leaf1 & (1u << 12)) features |= ZX_SIMD_FMA;
    if (leaf7 & (1u << 8)) features |= ZX_SIMD_BMI2;
    if (!(leaf7 & (1u << 5))) return features;
#if !defined(_MSC_VER)
    /* -mavx2 implies SSE3 through SSE4.2 in GCC and LLVM. Virtual machines
       can mask individual bits independently of the AVX2 bit. */
    if (!(leaf1 & (1u << 0)) || !(leaf1 & (1u << 20))) return features;
#endif
    /* Both toolchains may emit these instructions in the isolated kernels. */
    if (!(leaf1 & (1u << 9)) || !(leaf1 & (1u << 19)) ||
        !(leaf7 & (1u << 3)) || !(features & ZX_SIMD_BMI2) ||
        !(features & ZX_SIMD_FMA) || !(features & ZX_SIMD_F16C) || !(leaf1 & (1u << 23))) return features;
    zx_simd_cpuid(0x80000000u, regs);
    if (regs[0] < 0x80000001u) return features;
    zx_simd_cpuid(0x80000001u, regs);
    if (!(regs[2] & (1u << 5))) return features;
    features |= ZX_SIMD_AVX2;
    /* AVX512F, DQ, CD, BW and VL are all enabled in the wide kernel. */
    {
        const unsigned wide = (1u<<16)|(1u<<17)|(1u<<28)|(1u<<30)|(1u<<31);
        if ((xcr & 0xe6u) == 0xe6u && (leaf7 & wide) == wide)
            features |= ZX_SIMD_AVX512;
    }
#endif
    return features;
}
#endif

static inline int zx_simd_compiled_avx2(void) {
#if defined(ZX_SIMD_X64) && defined(ZX_NATIVE_X86_AVX2)
    return 1;
#else
    return 0;
#endif
}

/* Read ZX_FORCE_SIMD before the first codec call. A request caps acceleration
   and can never enable an instruction the processor or OS does not support. */
enum { ZX_SIMD_FORCE_AUTO = 1, ZX_SIMD_FORCE_SCALAR, ZX_SIMD_FORCE_SSE2, ZX_SIMD_FORCE_AVX2 };

static inline unsigned zx_simd_read_force_mode(void) {
    const char* mode = getenv("ZX_FORCE_SIMD");
    if (!mode) return ZX_SIMD_FORCE_AUTO;
    if (!strcmp(mode, "baseline") || !strcmp(mode, "scalar")) return ZX_SIMD_FORCE_SCALAR;
    if (!strcmp(mode, "sse2")) return ZX_SIMD_FORCE_SSE2;
    if (!strcmp(mode, "avx2")) return ZX_SIMD_FORCE_AVX2;
    return ZX_SIMD_FORCE_AUTO;
}

static inline unsigned zx_simd_force_mode(void) {
#ifdef __cplusplus
    static std::atomic<unsigned> cached{0};
    unsigned mode = cached.load(std::memory_order_relaxed);
    if (!mode) {
        mode = zx_simd_read_force_mode();
        cached.store(mode, std::memory_order_relaxed);
    }
    return mode;
#elif defined(_MSC_VER)
    static long cached;
    long mode = _InterlockedCompareExchange(&cached, 0, 0);
    if (!mode) {
        mode = (long)zx_simd_read_force_mode();
        _InterlockedCompareExchange(&cached, mode, 0);
    }
    return (unsigned)mode;
#elif defined(__GNUC__) || defined(__clang__)
    static unsigned cached;
    unsigned mode = __atomic_load_n(&cached, __ATOMIC_RELAXED);
    if (!mode) {
        mode = zx_simd_read_force_mode();
        __atomic_store_n(&cached, mode, __ATOMIC_RELAXED);
    }
    return mode;
#else
    return zx_simd_read_force_mode();
#endif
}

static inline int zx_simd_force_scalar(void) { return zx_simd_force_mode() == ZX_SIMD_FORCE_SCALAR; }

static inline unsigned zx_simd_select(void) {
    if (!zx_simd_compiled_avx2()) return 0;
    const unsigned mode = zx_simd_force_mode();
    if (mode == ZX_SIMD_FORCE_SCALAR || mode == ZX_SIMD_FORCE_SSE2) return 0;
    unsigned caps = zx_simd_detect();
    if (mode == ZX_SIMD_FORCE_AVX2) caps &= ~ZX_SIMD_AVX512;
    return caps;
}

static inline unsigned zx_simd_selected(void) {
    /* A zero-initialized atomic sentinel avoids owning TLS or loader callbacks. */
#ifdef __cplusplus
    static std::atomic<unsigned> cached{0};
    unsigned stored = cached.load(std::memory_order_relaxed);
    if (!stored) {
        stored = zx_simd_select() + 1;
        cached.store(stored,std::memory_order_relaxed);
    }
    return stored - 1;
#else
    static long cached;
    long stored;
#if defined(_MSC_VER)
    stored = _InterlockedCompareExchange(&cached, 0, 0);
    if (!stored) {
        stored = (long)zx_simd_select() + 1;
        _InterlockedCompareExchange(&cached, stored, 0);
    }
#elif defined(__GNUC__) || defined(__clang__)
    stored = __atomic_load_n(&cached, __ATOMIC_RELAXED);
    if (!stored) {
        stored = (long)zx_simd_select() + 1;
        __atomic_store_n(&cached, stored, __ATOMIC_RELAXED);
    }
#else
    return zx_simd_select();
#endif
    return (unsigned)(stored - 1);
#endif
}
static inline int zx_simd_avx2(void) { return !!(zx_simd_selected() & ZX_SIMD_AVX2); }
static inline int zx_simd_avx512(void) { return !!(zx_simd_selected() & ZX_SIMD_AVX512); }
static inline int zx_simd_bmi2(void) { return !!(zx_simd_selected() & ZX_SIMD_BMI2); }
static inline int zx_simd_fma(void) { return !!(zx_simd_selected() & ZX_SIMD_FMA); }
static inline int zx_simd_f16c(void) { return !!(zx_simd_selected() & ZX_SIMD_F16C); }
static inline int zx_simd_pclmul(void) { return !!(zx_simd_selected() & ZX_SIMD_PCLMUL); }
#endif
