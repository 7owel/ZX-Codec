/*
   LZ4 - Fast LZ compression algorithm
   Copyright (c) Yann Collet. All rights reserved.

   BSD 2-Clause License (http://www.opensource.org/licenses/bsd-license.php)

   Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions are
   met:

       * Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
       * Redistributions in binary form must reproduce the above
   copyright notice, this list of conditions and the following disclaimer
   in the documentation and/or other materials provided with the
   distribution.

   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
   "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
   LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
   A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
   OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
   SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
   LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
   DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
   THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
   (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
   OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

   You can contact the author at :
    - LZ4 homepage : http://www.lz4.org
    - LZ4 source repository : https://github.com/lz4/lz4
*/

/*-************************************
*  Tuning parameters
**************************************/
/*
 * LZ4_HEAPMODE :
 * Select how stateless compression functions like `LZ4_compress_default()`
 * allocate memory for their hash table,
 * in memory stack (0:default, fastest), or in memory heap (1:requires malloc()).
 */
#ifndef LZ4_HEAPMODE
#  define LZ4_HEAPMODE 0
#endif


/*-************************************
*  CPU Feature Detection
**************************************/
/* LZ4_FORCE_MEMORY_ACCESS
 * By default, access to unaligned memory is controlled by `memcpy()`, which is safe and portable.
 * Unfortunately, on some target/compiler combinations, the generated assembly is sub-optimal.
 * The below switch allow to select different access method for improved performance.
 * Method 0 (default) : use `memcpy()`. Safe and portable.
 * Method 1 : `__packed` statement. It depends on compiler extension (ie, not portable).
 *            This method is safe if your compiler supports it, and *generally* as fast or faster than `memcpy`.
 * Method 2 : direct access. This method is portable but violate C standard.
 *            It can generate buggy code on targets which assembly generation depends on alignment.
 *            But in some circumstances, it's the only known way to get the most performance (ie GCC + ARMv6)
 * See https://fastcompression.blogspot.fr/2015/08/accessing-unaligned-memory.html for details.
 * Prefer these methods in priority order (0 > 1 > 2)
 */
#ifndef LZ4_FORCE_MEMORY_ACCESS   /* can be defined externally */
#  if defined(__GNUC__) && \
  ( defined(__ARM_ARCH_6__) || defined(__ARM_ARCH_6J__) || defined(__ARM_ARCH_6K__) \
  || defined(__ARM_ARCH_6Z__) || defined(__ARM_ARCH_6ZK__) || defined(__ARM_ARCH_6T2__) \
  || (defined(__riscv) && defined(__riscv_zicclsm)) )
#    define LZ4_FORCE_MEMORY_ACCESS 2
#  elif (defined(__INTEL_COMPILER) && !defined(_WIN32)) || defined(__GNUC__) || defined(_MSC_VER)
#    define LZ4_FORCE_MEMORY_ACCESS 1
#  endif
#endif

/*
 * LZ4_FORCE_SW_BITCOUNT
 * Define this parameter if your target system or compiler does not support hardware bit count
 */
#if defined(_MSC_VER) && defined(_WIN32_WCE)   /* Visual Studio for WinCE doesn't support Hardware bit count */
#  undef  LZ4_FORCE_SW_BITCOUNT  /* avoid double def */
#  define LZ4_FORCE_SW_BITCOUNT
#endif



/*-************************************
*  Dependency
**************************************/
/*
 * LZ4_SRC_INCLUDED:
 * Amalgamation flag, whether lz4.c is included
 */
#ifndef LZ4_SRC_INCLUDED
#  define LZ4_SRC_INCLUDED 1
#endif

#ifndef LZ4_DISABLE_DEPRECATE_WARNINGS
#  define LZ4_DISABLE_DEPRECATE_WARNINGS /* due to LZ4_decompress_safe_withPrefix64k */
#endif

#ifndef LZ4_STATIC_LINKING_ONLY
#  define LZ4_STATIC_LINKING_ONLY
#endif
#ifdef LZ4LIB_VISIBILITY
#  define LZ4_CUSTOM_VISIBILITY   /* public functions may be static : see LZ4_SEPARATE_FUNCTION */
#endif
#include "lz4.h"
/* see also "memory routines" below */


/*-************************************
*  Compiler Options
**************************************/
#if defined(_MSC_VER) && (_MSC_VER >= 1400)  /* Visual Studio 2005+ */
#  include <intrin.h>               /* only present in VS2005+ */
#  pragma warning(disable : 4127)   /* disable: C4127: conditional expression is constant */
#  pragma warning(disable : 6237)   /* disable: C6237: conditional expression is always 0 */
#  pragma warning(disable : 6239)   /* disable: C6239: (<non-zero constant> && <expression>) always evaluates to the result of <expression> */
#  pragma warning(disable : 6240)   /* disable: C6240: (<expression> && <non-zero constant>) always evaluates to the result of <expression> */
#  pragma warning(disable : 6326)   /* disable: C6326: Potential comparison of a constant with another constant */
#endif  /* _MSC_VER */

#ifndef LZ4_FORCE_INLINE
#  if defined (_MSC_VER) && !defined (__clang__)    /* MSVC */
#    define LZ4_FORCE_INLINE static __forceinline
#  else
#    if defined (__cplusplus) || defined (__STDC_VERSION__) && __STDC_VERSION__ >= 199901L   /* C99 */
#      if defined (__GNUC__) || defined (__clang__)
#        define LZ4_FORCE_INLINE static inline __attribute__((always_inline))
#      else
#        define LZ4_FORCE_INLINE static inline
#      endif
#    else
#      define LZ4_FORCE_INLINE static
#    endif /* __STDC_VERSION__ */
#  endif  /* _MSC_VER */
#endif /* LZ4_FORCE_INLINE */

/* LZ4_FORCE_NOINLINE : keeps a rarely used function out of its callers' hot loops */
#ifndef LZ4_FORCE_NOINLINE
#  if defined(_MSC_VER)
#    define LZ4_FORCE_NOINLINE static __declspec(noinline)
#  elif defined(__GNUC__) || defined(__clang__)
#    define LZ4_FORCE_NOINLINE static __attribute__((noinline))
#  else
#    define LZ4_FORCE_NOINLINE static
#  endif
#endif

/* LZ4_SEPARATE_FUNCTION : not inlined, and compiled as if called from elsewhere :
 * interprocedural optimizations don't change its code (calling convention, arguments).
 * `used` would keep it even when its public caller is discarded : not with a custom LZ4LIB_VISIBILITY,
 * which may make public functions static (such as an import into the Linux kernel) */
#ifndef LZ4_SEPARATE_FUNCTION
#  if (defined(__GNUC__) || defined(__clang__)) && !defined(LZ4_CUSTOM_VISIBILITY)
#    define LZ4_SEPARATE_FUNCTION static __attribute__((noinline, used))
#  else
#    define LZ4_SEPARATE_FUNCTION LZ4_FORCE_NOINLINE
#  endif
#endif

/* LZ4_FORCE_O2 and LZ4_FORCE_INLINE
 * gcc on ppc64le generates an unrolled SIMDized loop for LZ4_wildCopy8,
 * together with a simple 8-byte copy loop as a fall-back path.
 * However, this optimization hurts the decompression speed by >30%,
 * because the execution does not go to the optimized loop
 * for typical compressible data, and all of the preamble checks
 * before going to the fall-back path become useless overhead.
 * This optimization happens only with the -O3 flag, and -O2 generates
 * a simple 8-byte copy loop.
 * With gcc on ppc64le, all of the LZ4_decompress_* and LZ4_wildCopy8
 * functions are annotated with __attribute__((optimize("O2"))),
 * and also LZ4_wildCopy8 is forcibly inlined, so that the O2 attribute
 * of LZ4_wildCopy8 does not affect the compression speed.
 */
#if defined(__PPC64__) && defined(__LITTLE_ENDIAN__) && defined(__GNUC__) && !defined(__clang__)
#  define LZ4_FORCE_O2  __attribute__((optimize("O2")))
#  undef LZ4_FORCE_INLINE
#  define LZ4_FORCE_INLINE  static __inline __attribute__((optimize("O2"),always_inline))
#else
#  define LZ4_FORCE_O2
#endif

#if (defined(__GNUC__) && (__GNUC__ >= 3)) || (defined(__INTEL_COMPILER) && (__INTEL_COMPILER >= 800)) || defined(__clang__)
#  define expect(expr,value)    (__builtin_expect ((expr),(value)) )
#else
#  define expect(expr,value)    (expr)
#endif

#ifndef likely
#define likely(expr)     expect((expr) != 0, 1)
#endif
#ifndef unlikely
#define unlikely(expr)   expect((expr) != 0, 0)
#endif

/* Should the alignment test prove unreliable, for some reason,
 * it can be disabled by setting LZ4_ALIGN_TEST to 0 */
#ifndef LZ4_ALIGN_TEST  /* can be externally provided */
# define LZ4_ALIGN_TEST 1
#endif


/*-************************************
*  Memory routines
**************************************/

/*! LZ4_STATIC_LINKING_ONLY_DISABLE_MEMORY_ALLOCATION :
 *  lz4 never allocates memory by itself : there is no default allocator (malloc(), calloc(), free()).
 *  Memory only comes from allocators given by the user :
 *  LZ4_malloc(), LZ4_calloc() and LZ4_free() with LZ4_USER_MEMORY_FUNCTIONS (below),
 *  or LZ4F_CustomMem for LZ4F_* functions.
 *  Without them, functions which would allocate fail, as on allocation failure :
 *  LZ4_createStream(), LZ4_createStreamDecode() and LZ4_createStreamHC() return NULL,
 *  and LZ4F_* functions creating a context without LZ4F_CustomMem return an error.
 *  Invoking them generates a deprecation warning (LZ4_NOALLOC_WARNING, LZ4F_NOALLOC_WARNING).
 *  Stateless compression functions keep their state on stack by default (LZ4_HEAPMODE, LZ4HC_HEAPMODE).
 *
 *  Note that this is a compile-time switch, which changes the behavior of public/stable LZ4 v1 API functions :
 *  we don't recommend using it to generate a library for distribution.
 */
#if defined(LZ4_USER_MEMORY_FUNCTIONS)
/* memory management functions can be customized by user project.
 * Below functions must exist somewhere in the Project
 * and be available at link time. */
void* LZ4_malloc(size_t s);
void* LZ4_calloc(size_t n, size_t s);
void  LZ4_free(void* p);
# define ALLOC(s)          LZ4_malloc(s)
# define ALLOC_AND_ZERO(s) LZ4_calloc(1,s)
# define FREEMEM(p)        LZ4_free(p)
#elif defined(LZ4_STATIC_LINKING_ONLY_DISABLE_MEMORY_ALLOCATION)
# define ALLOC(s)          NULL   /* no default allocator */
# define ALLOC_AND_ZERO(s) NULL
# define FREEMEM(p)        ((void)(p))
#else
# include <stdlib.h>   /* malloc, calloc, free */
# define ALLOC(s)          malloc(s)
# define ALLOC_AND_ZERO(s) calloc(1,s)
# define FREEMEM(p)        free(p)
#endif

#if ! LZ4_FREESTANDING
#  include <string.h>   /* memset, memcpy */
#endif
#if !defined(LZ4_memset)
#  define LZ4_memset(p,v,s) memset((p),(v),(s))
#endif
#define MEM_INIT(p,v,s)   LZ4_memset((p),(v),(s))


/*-************************************
*  Common Constants
**************************************/
#define MINMATCH 4

#define WILDCOPYLENGTH 8
#define LASTLITERALS   5   /* see ../doc/lz4_Block_format.md#parsing-restrictions */
#define MFLIMIT       12   /* see ../doc/lz4_Block_format.md#parsing-restrictions */
#define MATCH_SAFEGUARD_DISTANCE  ((2*WILDCOPYLENGTH) - MINMATCH)   /* ensure it's possible to write 2 x wildcopyLength without overflowing output buffer */
#define FASTLOOP_SAFE_DISTANCE 64
static const int LZ4_minLength = (MFLIMIT+1);

#define KB *(1 <<10)
#define MB *(1 <<20)
#define GB *(1U<<30)

#define LZ4_DISTANCE_ABSOLUTE_MAX 65535
#if (LZ4_DISTANCE_MAX > LZ4_DISTANCE_ABSOLUTE_MAX)   /* max supported by LZ4 format */
#  error "LZ4_DISTANCE_MAX is too big : must be <= 65535"
#endif

#define ML_BITS  4
#define ML_MASK  ((1U<<ML_BITS)-1)
#define RUN_BITS (8-ML_BITS)
#define RUN_MASK ((1U<<RUN_BITS)-1)


/*-************************************
*  Error detection
**************************************/
#if defined(LZ4_DEBUG) && (LZ4_DEBUG>=1)
#  include <assert.h>
#else
#  ifndef assert
#    define assert(condition) ((void)0)
#  endif
#endif

#define LZ4_STATIC_ASSERT(c)   { enum { LZ4_static_assert = 1/(int)(!!(c)) }; }   /* use after variable declarations */

#if defined(LZ4_DEBUG) && (LZ4_DEBUG>=2)
#  include <stdio.h>
   static int g_debuglog_enable = 1;
#  define DEBUGLOG(l, ...) {                          \
        if ((g_debuglog_enable) && (l<=LZ4_DEBUG)) {  \
            fprintf(stderr, __FILE__  " %i: ", __LINE__); \
            fprintf(stderr, __VA_ARGS__);             \
            fprintf(stderr, " \n");                   \
    }   }
#else
#  define DEBUGLOG(l, ...) {}    /* disabled */
#endif

static int LZ4_isAligned(const void* ptr, size_t alignment)
{
    return ((size_t)ptr & (alignment -1)) == 0;
}


/*-************************************
*  Types
**************************************/
#include <limits.h>
#if defined(__cplusplus) || (defined (__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L) /* C99 */)
# include <stdint.h>
  typedef unsigned char BYTE; /*uint8_t not necessarily blessed to alias arbitrary type*/
  typedef uint16_t      U16;
  typedef uint32_t      U32;
  typedef  int32_t      S32;
  typedef uint64_t      U64;
  typedef uintptr_t     uptrval;
#else
# if UINT_MAX != 4294967295UL
#   error "LZ4 code (when not C++ or C99) assumes that sizeof(int) == 4"
# endif
  typedef unsigned char       BYTE;
  typedef unsigned short      U16;
  typedef unsigned int        U32;
  typedef   signed int        S32;
  typedef unsigned long long  U64;
  typedef size_t              uptrval;   /* generally true, except OpenVMS-64 */
#endif

#if defined(__x86_64__)
  typedef U64    reg_t;   /* 64-bits in x32 mode */
#else
  typedef size_t reg_t;   /* 32-bits in x32 mode */
#endif

typedef enum {
    notLimited = 0,
    limitedOutput = 1,
    fillOutput = 2
} limitedOutput_directive;


/*-************************************
*  Reading and writing into memory
**************************************/

/**
 * LZ4 relies on memcpy with a constant size being inlined. In freestanding
 * environments, the compiler can't assume the implementation of memcpy() is
 * standard compliant, so it can't apply its specialized memcpy() inlining
 * logic. When possible, use __builtin_memcpy() to tell the compiler to analyze
 * memcpy() as if it were standard compliant, so it can inline it in freestanding
 * environments. This is needed when decompressing the Linux Kernel, for example.
 */
#if !defined(LZ4_memcpy)
#  if defined(__GNUC__) && (__GNUC__ >= 4)
#    define LZ4_memcpy(dst, src, size) __builtin_memcpy(dst, src, size)
#  else
#    define LZ4_memcpy(dst, src, size) memcpy(dst, src, size)
#  endif
#endif

#if !defined(LZ4_memmove)
#  if defined(__GNUC__) && (__GNUC__ >= 4)
#    define LZ4_memmove __builtin_memmove
#  else
#    define LZ4_memmove memmove
#  endif
#endif

static unsigned LZ4_isLittleEndian(void)
{
    const union { U32 u; BYTE c[4]; } one = { 1 };   /* don't use static : performance detrimental */
    return one.c[0];
}

#if defined(__GNUC__) || defined(__INTEL_COMPILER)
#define LZ4_PACK( __Declaration__ ) __Declaration__ __attribute__((__packed__))
#elif defined(_MSC_VER)
#define LZ4_PACK( __Declaration__ ) __pragma( pack(push, 1) ) __Declaration__ __pragma( pack(pop))
#endif

#if defined(LZ4_FORCE_MEMORY_ACCESS) && (LZ4_FORCE_MEMORY_ACCESS==2)
/* lie to the compiler about data alignment; use with caution */

static U16 LZ4_read16(const void* memPtr) { return *(const U16*) memPtr; }
static U32 LZ4_read32(const void* memPtr) { return *(const U32*) memPtr; }
static reg_t LZ4_read_ARCH(const void* memPtr) { return *(const reg_t*) memPtr; }

static void LZ4_write16(void* memPtr, U16 value) { *(U16*)memPtr = value; }
static void LZ4_write32(void* memPtr, U32 value) { *(U32*)memPtr = value; }

#elif defined(LZ4_FORCE_MEMORY_ACCESS) && (LZ4_FORCE_MEMORY_ACCESS==1)

/* __pack instructions are safer, but compiler specific, hence potentially problematic for some compilers */
/* currently only defined for gcc and icc */
LZ4_PACK(typedef struct { U16 u16; }) LZ4_unalign16;
LZ4_PACK(typedef struct { U32 u32; }) LZ4_unalign32;
LZ4_PACK(typedef struct { reg_t uArch; }) LZ4_unalignST;

static U16 LZ4_read16(const void* ptr) { return ((const LZ4_unalign16*)ptr)->u16; }
static U32 LZ4_read32(const void* ptr) { return ((const LZ4_unalign32*)ptr)->u32; }
static reg_t LZ4_read_ARCH(const void* ptr) { return ((const LZ4_unalignST*)ptr)->uArch; }

static void LZ4_write16(void* memPtr, U16 value) { ((LZ4_unalign16*)memPtr)->u16 = value; }
static void LZ4_write32(void* memPtr, U32 value) { ((LZ4_unalign32*)memPtr)->u32 = value; }

#else  /* safe and portable access using memcpy() */

static U16 LZ4_read16(const void* memPtr)
{
    U16 val; LZ4_memcpy(&val, memPtr, sizeof(val)); return val;
}

static U32 LZ4_read32(const void* memPtr)
{
    U32 val; LZ4_memcpy(&val, memPtr, sizeof(val)); return val;
}

static reg_t LZ4_read_ARCH(const void* memPtr)
{
    reg_t val; LZ4_memcpy(&val, memPtr, sizeof(val)); return val;
}

static void LZ4_write16(void* memPtr, U16 value)
{
    LZ4_memcpy(memPtr, &value, sizeof(value));
}

static void LZ4_write32(void* memPtr, U32 value)
{
    LZ4_memcpy(memPtr, &value, sizeof(value));
}

#endif /* LZ4_FORCE_MEMORY_ACCESS */


static U16 LZ4_readLE16(const void* memPtr)
{
    if (LZ4_isLittleEndian()) {
        return LZ4_read16(memPtr);
    } else {
        const BYTE* p = (const BYTE*)memPtr;
        return (U16)((U16)p[0] | (p[1]<<8));
    }
}

#ifdef LZ4_STATIC_LINKING_ONLY_ENDIANNESS_INDEPENDENT_OUTPUT
static U32 LZ4_readLE32(const void* memPtr)
{
    if (LZ4_isLittleEndian()) {
        return LZ4_read32(memPtr);
    } else {
        const BYTE* p = (const BYTE*)memPtr;
        return (U32)p[0] | (p[1]<<8) | (p[2]<<16) | (p[3]<<24);
    }
}
#endif

static void LZ4_writeLE16(void* memPtr, U16 value)
{
    if (LZ4_isLittleEndian()) {
        LZ4_write16(memPtr, value);
    } else {
        BYTE* p = (BYTE*)memPtr;
        p[0] = (BYTE) value;
        p[1] = (BYTE)(value>>8);
    }
}

/* customized variant of memcpy, which can overwrite up to 8 bytes beyond dstEnd */
LZ4_FORCE_INLINE
void LZ4_wildCopy8(void* dstPtr, const void* srcPtr, void* dstEnd)
{
    BYTE* d = (BYTE*)dstPtr;
    const BYTE* s = (const BYTE*)srcPtr;
    BYTE* const e = (BYTE*)dstEnd;

    do { LZ4_memcpy(d,s,8); d+=8; s+=8; } while (d<e);
}

static const unsigned inc32table[8] = {0, 1, 2,  1,  0,  4, 4, 4};
static const int      dec64table[8] = {0, 0, 0, -1, -4,  1, 2, 3};


#ifndef LZ4_FAST_DEC_LOOP
#  if defined __i386__ || defined _M_IX86 || defined __x86_64__ || defined _M_X64
#    define LZ4_FAST_DEC_LOOP 1
#  elif defined(__aarch64__)
#    define LZ4_FAST_DEC_LOOP 1
#  elif defined(__PPC64__)
#    define LZ4_FAST_DEC_LOOP 1
#  elif defined(__riscv) && (__riscv_xlen == 64) && defined(__riscv_misaligned_fast)
#    define LZ4_FAST_DEC_LOOP 1   /* otherwise, unaligned memcpy() become byte copies, defeating the fast loop */
#  else
#    define LZ4_FAST_DEC_LOOP 0
#  endif
#endif

/* LZ4_memcpy_using_offset_base() :
 * copy a match of length >= MINMATCH (srcPtr + offset == dstPtr, overlap allowed),
 * can overwrite up to 12 bytes beyond dstEnd */
LZ4_FORCE_INLINE void
LZ4_memcpy_using_offset_base(BYTE* dstPtr, const BYTE* srcPtr, BYTE* dstEnd, const size_t offset)
{
    assert(srcPtr + offset == dstPtr);
    if (unlikely(offset < 8)) {
        LZ4_write32(dstPtr, 0);   /* silence an msan warning when offset==0 */
        dstPtr[0] = srcPtr[0];
        dstPtr[1] = srcPtr[1];
        dstPtr[2] = srcPtr[2];
        dstPtr[3] = srcPtr[3];
        srcPtr += inc32table[offset];
        LZ4_memcpy(dstPtr+4, srcPtr, 4);
        srcPtr -= dec64table[offset];
    } else {
        LZ4_memcpy(dstPtr, srcPtr, 8);
        srcPtr += 8;
    }
    dstPtr += 8;

    /* srcPtr is now at least 8 bytes behind dstPtr */
    LZ4_memcpy(dstPtr, srcPtr, 8);
    if (dstEnd > dstPtr + 8) { LZ4_wildCopy8(dstPtr + 8, srcPtr + 8, dstEnd); }
}


#if LZ4_FAST_DEC_LOOP

/* LZ4_wildCopy64 is faster on aarch64, x86-64 and ppc64, but not on 32-bit x86.
 * On wasm, it depends on the host cpu (faster on Apple silicon, slower on x86-64) :
 * it's not enabled by default, but can be, with LZ4_FAST_DEC_LOOP, from the build command */
#ifndef LZ4_WILDCOPY64
#  if defined(__aarch64__) || defined(__x86_64__) || defined(_M_X64) || defined(__PPC64__)
#    define LZ4_WILDCOPY64 1
#  else
#    define LZ4_WILDCOPY64 0
#  endif
#endif

#if LZ4_WILDCOPY64
/* customized variant of memcpy, which can overwrite up to 64 bytes beyond dstEnd */
LZ4_FORCE_INLINE void
LZ4_wildCopy64(void* dstPtr, const void* srcPtr, void* dstEnd)
{
    BYTE* d = (BYTE*)dstPtr;
    const BYTE* s = (const BYTE*)srcPtr;
    BYTE* const e = (BYTE*)dstEnd;

    do { LZ4_memcpy(d,s,64); d+=64; s+=64; } while (d<e);
}
#endif

/* customized variant of memcpy, which can overwrite up to 32 bytes beyond dstEnd
 * this version copies two times 16 bytes (instead of one time 32 bytes)
 * because it must be compatible with offsets >= 16. */
LZ4_FORCE_INLINE void
LZ4_wildCopy32(void* dstPtr, const void* srcPtr, void* dstEnd)
{
    BYTE* d = (BYTE*)dstPtr;
    const BYTE* s = (const BYTE*)srcPtr;
    BYTE* const e = (BYTE*)dstEnd;

    do { LZ4_memcpy(d,s,16); LZ4_memcpy(d+16,s+16,16); d+=32; s+=32; } while (d<e);
}

/* customized variant of memcpy, which can overwrite up to 16 bytes beyond dstEnd,
 * for non-overlapping buffers */
LZ4_FORCE_INLINE void
LZ4_wildCopy16(void* dstPtr, const void* srcPtr, void* dstEnd)
{
    BYTE* d = (BYTE*)dstPtr;
    const BYTE* s = (const BYTE*)srcPtr;
    BYTE* const e = (BYTE*)dstEnd;

    do { LZ4_memcpy(d,s,16); d+=16; s+=16; } while (d<e);
}

/* LZ4_memcpy_using_offset()  presumes :
 * - dstEnd >= dstPtr + MINMATCH
 * - there is at least 12 bytes available to write after dstEnd */
LZ4_FORCE_INLINE void
LZ4_memcpy_using_offset(BYTE* dstPtr, const BYTE* srcPtr, BYTE* dstEnd, const size_t offset)
{
    BYTE v[8];

    assert(dstEnd >= dstPtr + MINMATCH);

    switch(offset) {
    case 1:
        MEM_INIT(v, *srcPtr, 8);
        break;
    case 2:
        LZ4_memcpy(v, srcPtr, 2);
        LZ4_memcpy(&v[2], srcPtr, 2);
#if defined(_MSC_VER) && (_MSC_VER <= 1937) /* MSVC 2022 ver 17.7 or earlier */
#  pragma warning(push)
#  pragma warning(disable : 6385) /* warning C6385: Reading invalid data from 'v'. */
#endif
        LZ4_memcpy(&v[4], v, 4);
#if defined(_MSC_VER) && (_MSC_VER <= 1937) /* MSVC 2022 ver 17.7 or earlier */
#  pragma warning(pop)
#endif
        break;
    case 4:
        LZ4_memcpy(v, srcPtr, 4);
        LZ4_memcpy(&v[4], srcPtr, 4);
        break;
    default:
        LZ4_memcpy_using_offset_base(dstPtr, srcPtr, dstEnd, offset);
        return;
    }

    LZ4_memcpy(dstPtr, v, 8);
    dstPtr += 8;
    while (dstPtr < dstEnd) {
        LZ4_memcpy(dstPtr, v, 8);
        dstPtr += 8;
    }
}
#endif


/*-************************************
*  Common functions
**************************************/
static unsigned LZ4_NbCommonBytes (reg_t val)
{
    assert(val != 0);
    if (LZ4_isLittleEndian()) {
        if (sizeof(val) == 8) {
#       if defined(_MSC_VER) && (_MSC_VER >= 1800) && (defined(_M_AMD64) && !defined(_M_ARM64EC)) && !defined(LZ4_FORCE_SW_BITCOUNT)
/*-*************************************************************************************************
* ARM64EC is a Microsoft-designed ARM64 ABI compatible with AMD64 applications on ARM64 Windows 11.
* The ARM64EC ABI does not support AVX/AVX2/AVX512 instructions, nor their relevant intrinsics
* including _tzcnt_u64. Therefore, we need to neuter the _tzcnt_u64 code path for ARM64EC.
****************************************************************************************************/
#         if defined(__clang__) && (__clang_major__ < 10)
            /* Avoid undefined clang-cl intrinsics issue.
             * See https://github.com/lz4/lz4/pull/1017 for details. */
            return (unsigned)__builtin_ia32_tzcnt_u64(val) >> 3;
#         else
            /* x64 CPUS without BMI support interpret `TZCNT` as `REP BSF` */
            return (unsigned)_tzcnt_u64(val) >> 3;
#         endif
#       elif defined(_MSC_VER) && defined(_WIN64) && !defined(LZ4_FORCE_SW_BITCOUNT)
            unsigned long r = 0;
            _BitScanForward64(&r, (U64)val);
            return (unsigned)r >> 3;
#       elif (defined(__clang__) || (defined(__GNUC__) && ((__GNUC__ > 3) || \
                            ((__GNUC__ == 3) && (__GNUC_MINOR__ >= 4))))) && \
                                        !defined(LZ4_FORCE_SW_BITCOUNT)
            return (unsigned)__builtin_ctzll((U64)val) >> 3;
#       else
            const U64 m = 0x0101010101010101ULL;
            val ^= val - 1;
            return (unsigned)(((U64)((val & (m - 1)) * m)) >> 56);
#       endif
        } else /* 32 bits */ {
#       if defined(_MSC_VER) && (_MSC_VER >= 1400) && !defined(LZ4_FORCE_SW_BITCOUNT)
            unsigned long r;
            _BitScanForward(&r, (U32)val);
            return (unsigned)r >> 3;
#       elif (defined(__clang__) || (defined(__GNUC__) && ((__GNUC__ > 3) || \
                            ((__GNUC__ == 3) && (__GNUC_MINOR__ >= 4))))) && \
                        !defined(__TINYC__) && !defined(LZ4_FORCE_SW_BITCOUNT)
            return (unsigned)__builtin_ctz((U32)val) >> 3;
#       else
            const U32 m = 0x01010101;
            return (unsigned)((((val - 1) ^ val) & (m - 1)) * m) >> 24;
#       endif
        }
    } else   /* Big Endian CPU */ {
        if (sizeof(val)==8) {
#       if (defined(__clang__) || (defined(__GNUC__) && ((__GNUC__ > 3) || \
                            ((__GNUC__ == 3) && (__GNUC_MINOR__ >= 4))))) && \
                        !defined(__TINYC__) && !defined(LZ4_FORCE_SW_BITCOUNT)
            return (unsigned)__builtin_clzll((U64)val) >> 3;
#       else
#if 1
            /* this method is probably faster,
             * but adds a 128 bytes lookup table */
            static const unsigned char ctz7_tab[128] = {
                7, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                5, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                6, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                5, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
                4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
            };
            U64 const mask = 0x0101010101010101ULL;
            U64 const t = (((val >> 8) - mask) | val) & mask;
            return ctz7_tab[(t * 0x0080402010080402ULL) >> 57];
#else
            /* this method doesn't consume memory space like the previous one,
             * but it contains several branches,
             * that may end up slowing execution */
            static const U32 by32 = sizeof(val)*4;  /* 32 on 64 bits (goal), 16 on 32 bits.
            Just to avoid some static analyzer complaining about shift by 32 on 32-bits target.
            Note that this code path is never triggered in 32-bits mode. */
            unsigned r;
            if (!(val>>by32)) { r=4; } else { r=0; val>>=by32; }
            if (!(val>>16)) { r+=2; val>>=8; } else { val>>=24; }
            r += (!val);
            return r;
#endif
#       endif
        } else /* 32 bits */ {
#       if (defined(__clang__) || (defined(__GNUC__) && ((__GNUC__ > 3) || \
                            ((__GNUC__ == 3) && (__GNUC_MINOR__ >= 4))))) && \
                                        !defined(LZ4_FORCE_SW_BITCOUNT)
            return (unsigned)__builtin_clz((U32)val) >> 3;
#       else
            val >>= 8;
            val = ((((val + 0x00FFFF00) | 0x00FFFFFF) + val) |
              (val + 0x00FF0000)) >> 24;
            return (unsigned)val ^ 3;
#       endif
        }
    }
}


#define STEPSIZE sizeof(reg_t)
LZ4_FORCE_INLINE
unsigned LZ4_count(const BYTE* pIn, const BYTE* pMatch, const BYTE* pInLimit)
{
    const BYTE* const pStart = pIn;

    if (likely(pIn < pInLimit-(STEPSIZE-1))) {
        reg_t const diff = LZ4_read_ARCH(pMatch) ^ LZ4_read_ARCH(pIn);
        if (!diff) {
            pIn+=STEPSIZE; pMatch+=STEPSIZE;
        } else {
            return LZ4_NbCommonBytes(diff);
    }   }

    /* no `continue` : gcc predicts it unlikely, and moves the loop body out of line (#2145) */
    while (likely(pIn < pInLimit-(STEPSIZE-1))) {
        reg_t const diff = LZ4_read_ARCH(pMatch) ^ LZ4_read_ARCH(pIn);
        if (diff) {
            pIn += LZ4_NbCommonBytes(diff);
            return (unsigned)(pIn - pStart);
        }
        pIn+=STEPSIZE; pMatch+=STEPSIZE;
    }

    if ((STEPSIZE==8) && (pIn<(pInLimit-3)) && (LZ4_read32(pMatch) == LZ4_read32(pIn))) { pIn+=4; pMatch+=4; }
    if ((pIn<(pInLimit-1)) && (LZ4_read16(pMatch) == LZ4_read16(pIn))) { pIn+=2; pMatch+=2; }
    if ((pIn<pInLimit) && (*pMatch == *pIn)) pIn++;
    return (unsigned)(pIn - pStart);
}


#ifndef LZ4_COMMONDEFS_ONLY
/*-************************************
*  Local Constants
**************************************/
static const int LZ4_64Klimit = ((64 KB) + (MFLIMIT-1));
static const U32 LZ4_skipTrigger = 6;  /* Increase this value ==> compression run slower on incompressible data */


/*-************************************
*  Local Structures and types
**************************************/
typedef enum { clearedTable = 0, byPtr, byU32, byU16 } tableType_t;

/**
 * This enum distinguishes several different modes of accessing previous
 * content in the stream.
 *
 * - noDict        : There is no preceding content.
 * - withPrefix64k : Table entries up to ctx->dictSize before the current blob
 *                   blob being compressed are valid and refer to the preceding
 *                   content (of length ctx->dictSize), which is available
 *                   contiguously preceding in memory the content currently
 *                   being compressed.
 * - usingExtDict  : Like withPrefix64k, but the preceding content is somewhere
 *                   else in memory, starting at ctx->dictionary with length
 *                   ctx->dictSize.
 * - usingDictCtx  : Everything concerning the preceding content is
 *                   in a separate context, pointed to by ctx->dictCtx.
 *                   ctx->dictionary, ctx->dictSize, and table entries
 *                   in the current context that refer to positions
 *                   preceding the beginning of the current compression are
 *                   ignored. Instead, ctx->dictCtx->dictionary and ctx->dictCtx
 *                   ->dictSize describe the location and size of the preceding
 *                   content, and matches are found by looking in the ctx
 *                   ->dictCtx->hashTable.
 */
typedef enum { noDict = 0, withPrefix64k, usingExtDict, usingDictCtx } dict_directive;
/* dictSmall : the table may contain entries before the history : they are rejected first.
 * clampedTable (withPrefix64k) : entries are raised within the history (LZ4_clampTable()) : every candidate is readable. */
typedef enum { noDictIssue = 0, dictSmall, clampedTable } dictIssue_directive;


/*-************************************
*  Local Utils
**************************************/
int LZ4_versionNumber (void) { return LZ4_VERSION_NUMBER; }
const char* LZ4_versionString(void) { return LZ4_VERSION_STRING; }

/* Forward declaration for obsolete internal dispatch target retained by LZ4_decompress_generic. */
int LZ4_decompress_safe_withPrefix64k(const char* source, char* dest, int compressedSize, int maxOutputSize);

typedef enum { decode_full_block = 0, partial_decode = 1 } earlyEnd_directive;
typedef enum { complete_input = 0, incomplete_input = 1 } inputEnd_directive;

#undef MIN
#define MIN(a,b)    ( (a) < (b) ? (a) : (b) )

/* Read the variable-length literal or match length.
 *
 * @ipPtr : pointer to input pointer, will be advanced
 * @ilimit : read is forbidden beyond this position (must be within input buffer)
**/
typedef size_t Rvl_t;
static const Rvl_t rvl_error = (Rvl_t)(-1);
LZ4_FORCE_INLINE Rvl_t
read_variable_length(const BYTE** ipPtr, const BYTE* ilimit)
{
    Rvl_t s, length = 0;
    assert(ipPtr != NULL);
    assert(*ipPtr !=  NULL);
    assert(ilimit != NULL);
    if (unlikely((*ipPtr) >= ilimit)) {    /* read limit reached */
        return rvl_error;
    }
    s = **ipPtr;
    (*ipPtr)++;
    length += s;
    if (likely(s != 255)) return length;
    do {
        if (unlikely((*ipPtr) >= ilimit)) {    /* read limit reached */
            return rvl_error;
        }
        s = **ipPtr;
        (*ipPtr)++;
        length += s;
        /* accumulator overflow detection (32-bit mode only) */
        if ((sizeof(length) < 8) && unlikely(length > ((Rvl_t)(-1)/2)) ) {
            return rvl_error;
        }
    } while (s == 255);

    return length;
}

/* LZ4_copyMatchExact() :
 * copy a match of length bytes from match to op (match < op, overlap allowed),
 * writing nothing beyond op+length. Invalid offset 0 (match == op) produces 0 bytes.
 * Not inlined : rarely used, its memcpy() calls would burden the decoder's hot loops.
 * @return : output position after the match */
LZ4_FORCE_NOINLINE BYTE*
LZ4_copyMatchExact(BYTE* op, const BYTE* match, size_t length)
{
    if (unlikely(match == op)) {   /* invalid offset 0 : clear the match segment, see doc/lz4_Block_format.md */
        MEM_INIT(op, 0, length);
        return op + length;
    }
    /* bytes from match to op repeat with period (op-match) :
     * copy all of them, so the distance doubles at each round.
     * Beyond 2 KB, keep the distance : larger copies of just written data are slower */
    while (length > (size_t)(op - match)) {
        size_t const available = (size_t)(op - match);
        LZ4_memcpy(op, match, available);
        op += available;
        length -= available;
        if (available >= 2048) match += available;
    }
    LZ4_memcpy(op, match, length);
    return op + length;
}

/* LZ4_copyExtDictMatch() :
 * copy a match starting `inDict` bytes before `dictEnd` (within the external dictionary),
 * possibly stretching into the current block at `lowPrefix`.
 * @return : output position after the match */
LZ4_FORCE_INLINE BYTE*
LZ4_copyExtDictMatch(BYTE* op, size_t inDict, size_t length,
                     const BYTE* lowPrefix, const BYTE* dictEnd)
{
    if (length <= inDict) {
        /* match fits entirely within external dictionary : just copy */
        LZ4_memmove(op, dictEnd - inDict, length);
        return op + length;
    } else {
        /* match stretches into both external dictionary and current block */
        LZ4_memcpy(op, dictEnd - inDict, inDict);
        return LZ4_copyMatchExact(op + inDict, lowPrefix, length - inDict);
    }
}

/*! LZ4_decompress_generic() :
 *  This generic decompression function covers all use cases.
 *  It shall be instantiated several times, using different sets of directives.
 *  Note that it is important for performance that this function really get inlined,
 *  in order to remove useless branches during compilation optimization.
 */
LZ4_FORCE_INLINE void LZ4_copy18(BYTE* dst, const BYTE* src)
{
    LZ4_memcpy(dst, src, 8);
    LZ4_memcpy(dst+8, src+8, 8);
    LZ4_memcpy(dst+16, src+16, 2);
}

static int LZ4_decompress_safe_partial_withPrefix64k(const char* source, char* dest, int compressedSize, int targetOutputSize, int dstCapacity);

LZ4_FORCE_INLINE int
LZ4_decompress_generic(
                 const char* const src,
                 char* const dst,
                 int srcSize,
                 int outputSize,         /* dstCapacity, or MIN(targetOutputSize, dstCapacity) when partialDecoding */

                 earlyEnd_directive partialDecoding,  /* full, partial */
                 dict_directive dict,                 /* noDict, withPrefix64k, usingExtDict */
                 const BYTE* const lowPrefix,  /* always <= dst, == dst when no prefix */
                 const BYTE* const dictStart,  /* only if dict==usingExtDict */
                 const size_t dictSize,        /* note : = 0 if noDict */
                 inputEnd_directive incompleteInput,  /* incomplete_input : the block goes on beyond srcSize (see LZ4_decompress_incomplete()) */
                 const char** srcEndPtr        /* incomplete_input only : receives the end of the decoded sequences */
                 )
{
    if ((src == NULL) || (outputSize < 0)) { return -1; }

    DEBUGLOG(5, "LZ4_decompress_generic (srcSize:%i, dstSize:%i)", srcSize, outputSize);

    /* Special cases (checked before pointer arithmetic on src/dst) */
    if (unlikely(outputSize == 0)) {
        /* Empty output buffer */
        if (partialDecoding) return 0;
        if ((srcSize == 1) && ((*(const BYTE*)src >> ML_BITS) == 0)) return 0;   /* empty block : last token without literals (its matchlength bits are unused) */
        return (srcSize > 1) ? -2 : -1;   /* -2 : output buffer too small */
    }
    if (unlikely(srcSize <= 0)) { return -1; }
    assert(dst != NULL);
    assert((dict != usingExtDict) || (dictSize == 0) || (dictStart != NULL));

    {   const BYTE* ip = (const BYTE*) src;
        const BYTE* const iend = ip + srcSize;

        BYTE* op = (BYTE*) dst;
        BYTE* const oend = op + outputSize;

        const BYTE* const dictEnd = (dictStart == NULL) ? NULL : dictStart + dictSize;

        /* withPrefix64k : offset <= 65535 can't reach beyond the 64 KB prefix */
        const int checkOffset = (dict != withPrefix64k) && (dictSize < (int)(64 KB));

        /* Safe-loop limit pointers, initialized upon entering safe_decode / safe_match_copy
         * so they do not occupy registers across the fast loop. */
        const BYTE* shortiend;
        const BYTE* shortoend;
        const BYTE* iendRvlLit;
        const BYTE* iendRvlMatch;

        /* shared by both loops : the fast loop can hand over a decoded match (safe_match_copy) */
        const BYTE* match;
        size_t offset;
        size_t ml;   /* match length */

        /* incompleteInput : start of the current sequence, where decoding stops if it can't be completed */
        const BYTE* seqIp = NULL;
        BYTE* seqOp = NULL;

        assert(lowPrefix <= op);

    /* LZ4_FAST_DEC_LOOP:
     * designed for modern OoO performance cpus,
     * where copying reliably 32-bytes is preferable to an unpredictable branch.
     * note : fast loop may show a regression for some client arm chips. */
#if LZ4_FAST_DEC_LOOP
        /* Guard fast-loop entry so every end-minus-margin pointer stays in-bounds:
         * output >= FASTLOOP_SAFE_DISTANCE (64), input >= 18 (the loop breaks on ip > iend - 17 anyway).
         * Use bitwise | so the single branch edge does not hoist safe-loop expressions above the fast loop. */
        if ( (((oend - op) < FASTLOOP_SAFE_DISTANCE) | ((iend - ip) < 18))
          || ((dict == usingExtDict) && (dictEnd == NULL)) ) {
            DEBUGLOG(6, "move to safe decode loop");
            goto safe_decode;
        }
        /* Ring buffer restarting at its beginning : the oldest referenced history (max distance behind op)
         * lies in the external dictionary, ahead of op, always at the same distance.
         * Rings sized with the former LZ4_DECODER_RING_BUFFER_SIZE() (margin 14, up to v1.10.0)
         * still work, but leave as little as 16 bytes :
         * the fast loop's wide copies could overwrite it, the safe loop's can't. */
        if ( (dict==usingExtDict)
          && ( ((uptrval)lowPrefix < (64 KB))
            || ((uptrval)dictEnd - (uptrval)lowPrefix - LZ4_DISTANCE_ABSOLUTE_MAX < FASTLOOP_SAFE_DISTANCE) ) ) {
            DEBUGLOG(6, "history just ahead or low address : move to safe decode loop");
            goto safe_decode;
        }

        /* Fast loop : decode sequences as long as output < fastOend,
         * and input is not too close to iend.
         * It hands over to the safe loop either at a sequence start (break),
         * or once a match is fully decoded (goto safe_match_copy). */
        {   const BYTE* const fastOend =
                ((dict == usingExtDict) && (incompleteInput == complete_input)
                 && ((size_t)(oend - lowPrefix) > (64 KB) + FASTLOOP_SAFE_DISTANCE))
                ? (lowPrefix + (64 KB)) : (oend - FASTLOOP_SAFE_DISTANCE);
            /* Lower bound on valid match addresses in usingExtDict : 0 when dictSize >= 64 KB */
            const uptrval dictFloor = ((dict == usingExtDict) && (dictSize < (64 KB)))
                ? ((uptrval)lowPrefix - dictSize) : 0;
            (void)dictFloor;
        DEBUGLOG(6, "using fast decode loop");
        while (1) {
            unsigned token;
            size_t ll;   /* literal length */
            BYTE* cpy;
            /* Main fastloop assertion: We can always wildcopy FASTLOOP_SAFE_DISTANCE */
            assert(oend - op >= FASTLOOP_SAFE_DISTANCE);
            assert(ip < iend);
            seqIp = ip; seqOp = op;
            token = *ip++;
            ll = token >> ML_BITS;
            DEBUGLOG(7, "blockPos%6u: litLength token = %u", (unsigned)(op-(BYTE*)dst), (unsigned)ll);

            /* too close to input end : the safe loop restarts this sequence */
            if (ip > iend-(16 + 1/*max lit + offset + nextToken*/)) { ip--; break; }

            /* decode literal length */
            if (ll == RUN_MASK) {
                /* literal length >= RUN_MASK means >= RUN_MASK literal bytes follow the extension bytes,
                 * so extension bytes cannot reach the last RUN_MASK bytes of input */
                const BYTE* const tokenPos = ip-1;
                size_t const addl = read_variable_length(&ip, iend - RUN_MASK);
                if (addl == rvl_error) {
                    DEBUGLOG(6, "error reading long literal length");
                    goto _output_error;
                }
                ll += addl;

                /* copy literals, unless too close to the end for a wild copy :
                 * nothing is written yet, so the safe loop can restart this sequence.
                 * read_variable_length() bounds addl <= SIZE_MAX/2 on 32-bit (and << SIZE_MAX on 64-bit),
                 * so ll + 64 cannot overflow size_t. */
                LZ4_STATIC_ASSERT(MFLIMIT >= WILDCOPYLENGTH);
              #if LZ4_WILDCOPY64
                if ((ll + 64 > (size_t)(oend - op)) || (ll + 64 > (size_t)(iend - ip))) { ip = tokenPos; break; }
                cpy = op + ll;
                LZ4_wildCopy64(op, ip, cpy);
              #else
                if ((ll + 32 > (size_t)(oend - op)) || (ll + 32 > (size_t)(iend - ip))) { ip = tokenPos; break; }
                cpy = op + ll;
                LZ4_wildCopy32(op, ip, cpy);
              #endif
                ip += ll; op = cpy;
            } else {
                DEBUGLOG(7, "copy %u bytes in a 16-bytes stripe", (unsigned)ll);
                /* Literals can only be <= 14, but hope compilers optimize better when copy by a register size */
                LZ4_memcpy(op, ip, 16);
                ip += ll; op += ll;
            }

            /* get offset */
            offset = LZ4_readLE16(ip); ip+=2;
            DEBUGLOG(6, "blockPos%6u: offset = %u", (unsigned)(op-(BYTE*)dst), (unsigned)offset);
            match = op - offset;
            assert(match <= op);  /* overflow check */

            /* get matchlength */
            ml = token & ML_MASK;
            DEBUGLOG(7, "  match length token = %u (len==%u)", (unsigned)ml, (unsigned)ml+MINMATCH);

            if (ml == ML_MASK) {
                /* after match length extension bytes, at least 1 token + LASTLITERALS literals must remain */
                size_t const addl = read_variable_length(&ip, iend - (1 + LASTLITERALS));
                if (addl == rvl_error) {
                    DEBUGLOG(5, "error reading long match length");
                    goto _output_error;
                }
                ml += addl;
                DEBUGLOG(7, "  long match length == %u", (unsigned)ml + MINMATCH);
                if (unlikely(ml > (size_t)(-1) - (MINMATCH + MATCH_SAFEGUARD_DISTANCE))) { goto _output_error; }
                ml += MINMATCH;
                if ((op >= fastOend) || (ml >= (size_t)(fastOend - op))) {
                    DEBUGLOG(7, "moving to safe_match_copy (ml==%u)", (unsigned)ml);
                    goto safe_match_copy;
                }
            } else {
                ml += MINMATCH;
                /* ml <= 18 and oend - op >= 32, so op + ml stays within [dst, oend] */
                if (unlikely(op + ml >= fastOend)) {
                    DEBUGLOG(7, "moving to safe_match_copy (ml==%u)", (unsigned)ml);
                    goto safe_match_copy;
                }
            }

            /* match length from token only (<= 18), no overlap : copy 18 bytes */
            if ( ((token & ML_MASK) != ML_MASK) && (offset >= 8) ) {
                if ((dict == withPrefix64k) || ((dict == noDict) && (match >= lowPrefix))) {
                    assert(match >= lowPrefix);
                    assert(match <= op);
                    assert(op + 18 <= oend);
                    LZ4_copy18(op, match);
                    op += ml;
                    continue;
                }
                if (dict == usingExtDict) {
                    /* branchless select between prefix (match) and external dictionary (dictEnd - inDict) */
                    if (unlikely((uptrval)match < dictFloor)) goto _offset_error;
                    {   uptrval const inDict = (uptrval)lowPrefix - (uptrval)match;
                        if (likely((uptrval)(inDict - 1) >= 17)) {
                            const BYTE* const m = (match < lowPrefix) ? (dictEnd - inDict) : match;
                            assert(op + 18 <= oend);
                            LZ4_copy18(op, m);
                            op += ml;
                            continue;
                        }
                    }
                }
            }

            /* match ends far from oend : no end-of-block condition to check */
            assert(op + ml < oend - FASTLOOP_SAFE_DISTANCE);

            if ( (dict == usingExtDict) ? unlikely((uptrval)match < dictFloor)
                                        : (checkOffset && unlikely(match + dictSize < lowPrefix)) ) {
                DEBUGLOG(5, "Error : pos=%zi, offset=%zi => outside buffers", op-lowPrefix, op-match);
                goto _offset_error;
            }
            /* match starting within external dictionary */
            if ((dict==usingExtDict) && (match < lowPrefix)) {
                size_t const inDict = (size_t)(lowPrefix - match);
                assert(dictEnd != NULL);
                if (ml + 16 <= inDict) {
                    /* match within dictionary, followed by 16 more bytes of dictionary : wild copy */
                    LZ4_wildCopy16(op, dictEnd - inDict, op + ml);
                    op += ml;
                    continue;
                }
                op = LZ4_copyExtDictMatch(op, inDict, ml, lowPrefix, dictEnd);
                continue;
            }

            /* copy match within block */
            cpy = op + ml;

            assert((op <= oend) && (oend-op >= 64));
            if (unlikely(offset<16)) {
                LZ4_memcpy_using_offset(op, match, cpy, offset);
    #if LZ4_WILDCOPY64
            } else if (offset >= 64) {
                LZ4_wildCopy64(op, match, cpy);
    #endif
            } else {
                LZ4_wildCopy32(op, match, cpy);
            }

            op = cpy;   /* wildcopy correction */
        }   }
        goto safe_decode;
    safe_match_copy:
        /* Fast loop guaranteed srcSize >= 18 and outputSize >= 64, so all limits are in-bounds. */
        shortiend    = iend - 14 /*maxLL*/ - 2 /*offset*/;
        shortoend    = oend - 14 /*maxLL*/ - 18 /*maxML*/;
        iendRvlLit   = iend - RUN_MASK;
        iendRvlMatch = iend - (1 + LASTLITERALS);
        goto safe_match_copy_body;
    safe_decode:
#endif

        /* Safe loop : decode remaining sequences, without writing beyond oend nor reading beyond iend.
         * With LZ4_FAST_DEC_LOOP, that's the end of the block (or a block too small for the fast loop),
         * entered at a sequence start, or at safe_match_copy with a decoded match.
         * Without it, that's the whole block.
         * Clamp limit pointers in-bounds for small remaining buffers : when (oend - op) < 32 or
         * (iend - ip) < 16, shortiend == ip (entry) so (ip < shortiend) is always false after *ip++. */
        shortiend    = (((iend - ip) >= 14 + 2) && ((oend - op) >= 14 + 18))
                     ? (iend - 14 /*maxLL*/ - 2 /*offset*/) : ip;
        shortoend    = ((oend - op) >= 14 + 18)
                     ? (oend - 14 /*maxLL*/ - 18 /*maxML*/) : op;
        iendRvlLit   = ((size_t)(iend - ip) >= RUN_MASK) ? (iend - RUN_MASK) : ip;
        iendRvlMatch = ((iend - ip) >= 1 + LASTLITERALS) ? (iend - (1 + LASTLITERALS)) : ip;
        DEBUGLOG(6, "using safe decode loop");
        while (1) {
            unsigned token;
            size_t ll;   /* literal length */
            BYTE* cpy;
            assert(ip < iend);
            /* Once 64 KB have been decoded from lowPrefix, the external dictionary is unreachable :
             * hand off the remainder of the block to the faster withPrefix64k decoder. */
            if ( (dict == usingExtDict) && (incompleteInput == complete_input)
              && unlikely((size_t)(op - lowPrefix) >= (64 KB))
              && ((oend - op) >= FASTLOOP_SAFE_DISTANCE) ) {
                int const rem = partialDecoding
                    ? LZ4_decompress_safe_partial_withPrefix64k((const char*)ip, (char*)op, (int)(iend - ip), (int)(oend - op), (int)(oend - op))
                    : LZ4_decompress_safe_withPrefix64k((const char*)ip, (char*)op, (int)(iend - ip), (int)(oend - op));
                return (rem < 0) ? rem : (int)(op - (BYTE*)dst) + rem;
            }
            seqIp = ip; seqOp = op;
            token = *ip++;
            ll = token >> ML_BITS;
            DEBUGLOG(7, "blockPos%6u: litLength token = %u", (unsigned)(op-(BYTE*)dst), (unsigned)ll);

            /* A two-stage shortcut for the most common case:
             * 1) If the literal length is 0..14, and there is enough space,
             * enter the shortcut and copy 16 bytes on behalf of the literals.
             * 2) Further if the match length is 4..18, copy 18 bytes in a similar
             * manner; but we ensure that there's enough space in the output for
             * those 18 bytes earlier, upon entering the shortcut (in other words,
             * there is a combined check for both stages).
             */
            if ( (ll != RUN_MASK)
                /* strictly "less than" on input, to re-enter the loop with at least one byte */
              && likely((ip < shortiend) & (op <= shortoend)) ) {
                /* Copy the literals */
                LZ4_memcpy(op, ip, 16);
                op += ll; ip += ll;

                /* The second stage: prepare for match copying, decode full info.
                 * If it doesn't work out, the info won't be wasted. */
                offset = LZ4_readLE16(ip); ip += 2;
                match = op - offset;
                assert(match <= op); /* check overflow */
                ml = token & ML_MASK;
                DEBUGLOG(7, "blockPos%6u: matchLength token = %u (len=%u)", (unsigned)(op-(BYTE*)dst), (unsigned)ml, (unsigned)ml + 4);

                /* Do not deal with overlapping matches. */
                if ( (ml != ML_MASK)
                  && (offset >= 8)
                  && (dict==withPrefix64k || match >= lowPrefix) ) {
                    /* Copy the match. */
                    LZ4_copy18(op, match);
                    op += ml + MINMATCH;
                    /* Both stages worked, load the next token. */
                    continue;
                }
                /* The second stage didn't work out, but the info is ready for the match copy below. */
            } else {
                /* decode literal length */
                if (ll == RUN_MASK) {
                    /* literal length >= RUN_MASK means >= RUN_MASK literal bytes follow the extension bytes,
                     * so extension bytes cannot reach the last RUN_MASK bytes of input */
                    size_t const addl = read_variable_length(&ip, iendRvlLit);
                    if (addl == rvl_error) { goto _output_error; }
                    ll += addl;
                    if (unlikely(ll > (size_t)(-1) - MFLIMIT)) { goto _output_error; }
                }

                /* copy literals */
                LZ4_STATIC_ASSERT(MFLIMIT >= WILDCOPYLENGTH);
                if ((ll + MFLIMIT > (size_t)(oend - op)) || (ll + (2+1+LASTLITERALS) > (size_t)(iend - ip))) {
                    /* close to input or output end : these must be the last literals of the block,
                     * except with partialDecoding, which can also stop within them,
                     * and incompleteInput, which stops before them : the block goes on */
                    if (incompleteInput) goto _incomplete;
                    if (partialDecoding) {
                        /* stop at input end, or when output is full */
                        ll = MIN(ll, (size_t)(iend-ip));
                        ll = MIN(ll, (size_t)(oend-op));
                    } else if ((ll != (size_t)(iend-ip)) || (ll > (size_t)(oend-op))) {
                        /* last literals must end exactly at input end, within output */
                        DEBUGLOG(5, "invalid last literals : they end at iend%+lli and oend%+lli",
                                 (long long)ll - (long long)(iend-ip), (long long)ll - (long long)(oend-op));
                        if ((ll <= (size_t)(iend-ip)) && (ll + MFLIMIT > (size_t)(oend-op))) goto _dst_too_small;   /* output full, input left */
                        goto _output_error;
                    }
                    LZ4_memmove(op, ip, ll);  /* supports overlapping memory regions, for in-place decompression scenarios */
                    ip += ll;
                    op += ll;
                    /* end of block, unless partialDecoding can go on : output not full, input left for a match */
                    if (!partialDecoding || (op == oend) || ((size_t)(iend - ip) <= 2)) {
                        break;
                    }
                } else {
                    cpy = op + ll;
                    LZ4_wildCopy8(op, ip, cpy);   /* can overwrite up to 8 bytes beyond cpy */
                    ip += ll; op = cpy;
                }

                /* get offset */
                offset = LZ4_readLE16(ip); ip+=2;
                match = op - offset;

                /* get matchlength */
                ml = token & ML_MASK;
                DEBUGLOG(7, "blockPos%6u: matchLength token = %u", (unsigned)(op-(BYTE*)dst), (unsigned)ml);
            }

            /* literals copied, offset decoded, ml == match length token */
            if (ml == ML_MASK) {
                /* after match length extension bytes, at least 1 token + LASTLITERALS literals must remain */
                size_t const addl = read_variable_length(&ip, iendRvlMatch);
                if (addl == rvl_error) { goto _output_error; }
                ml += addl;
                if (unlikely(ml > (size_t)(-1) - (MINMATCH + MATCH_SAFEGUARD_DISTANCE))) goto _output_error;
            }
            ml += MINMATCH;

#if LZ4_FAST_DEC_LOOP
        safe_match_copy_body:
#endif
            /* literals copied, match fully decoded (ml includes MINMATCH), offset not validated yet */
            assert(op <= oend);
            if (dict == usingExtDict) {
                if (match < lowPrefix) {
                    size_t const inDict = (size_t)(lowPrefix - match);
                    if (checkOffset && unlikely(inDict > dictSize)) goto _offset_error;
                    if (unlikely(ml + LASTLITERALS > (size_t)(oend - op))) {
                        if (partialDecoding) ml = MIN(ml, (size_t)(oend-op));
                        else goto _dst_too_small;
                    }
                    assert(dictEnd != NULL);
                    op = LZ4_copyExtDictMatch(op, inDict, ml, lowPrefix, dictEnd);
                    continue;
                }
            } else if (checkOffset && unlikely(match < lowPrefix)) {
                goto _offset_error;   /* Error : offset outside buffers */
            }
            assert(match >= lowPrefix);

            /* close to block end : check LASTLITERALS and avoid wild copy */
            LZ4_STATIC_ASSERT(MATCH_SAFEGUARD_DISTANCE >= LASTLITERALS);
            if (unlikely(ml + MATCH_SAFEGUARD_DISTANCE > (size_t)(oend - op))) {
                if (ml + LASTLITERALS > (size_t)(oend - op)) {
                    if (partialDecoding) ml = MIN(ml, (size_t)(oend-op));   /* partialDecoding : may end anywhere */
                    else goto _dst_too_small;
                }
                op = LZ4_copyMatchExact(op, match, ml);
                if (op == oend) { break; }   /* partialDecoding : output buffer full */
                continue;
            }

            /* copy match within block */
            cpy = op + ml;
            LZ4_memcpy_using_offset_base(op, match, cpy, offset);
            op = cpy;   /* wildcopy correction */
        }

        /* end of decoding */
        assert(!incompleteInput);   /* never ends the block : stops before its last literals */
        DEBUGLOG(5, "decoded %i bytes", (int) (((char*)op)-dst));
        return (int) (((char*)op)-dst);     /* Nb of output bytes decoded */

    _incomplete:   /* incompleteInput : stop before the current sequence, which can't be decoded yet */
        DEBUGLOG(5, "incomplete input : decoded %i bytes", (int)(seqOp - (BYTE*)dst));
        *srcEndPtr = (const char*)seqIp;
        return (int)(seqOp - (BYTE*)dst);

        /* errors : see LZ4_decompress_safe() in lz4.h
         * incompleteInput : input ends within the current sequence, or output is full,
         * or the sequence is invalid (reported once the block is complete) : stop before it */
    _output_error:
        if (incompleteInput) goto _incomplete;
        return -1;
    _dst_too_small:
        if (incompleteInput) goto _incomplete;
        return -2;
    _offset_error:
        if (incompleteInput) goto _incomplete;
        return -3;
    }
}


/*===== Instantiate the API decoding functions. =====*/

LZ4_FORCE_O2
int LZ4_decompress_safe(const char* source, char* dest, int compressedSize, int maxDecompressedSize)
{
    return LZ4_decompress_generic(source, dest, compressedSize, maxDecompressedSize,
                                  decode_full_block, noDict,
                                  (BYTE*)dest, NULL, 0,
                                  complete_input, NULL);
}

LZ4_FORCE_O2
int LZ4_decompress_safe_partial(const char* src, char* dst, int compressedSize, int targetOutputSize, int dstCapacity)
{
    dstCapacity = MIN(targetOutputSize, dstCapacity);
    return LZ4_decompress_generic(src, dst, compressedSize, dstCapacity,
                                  partial_decode,
                                  noDict, (BYTE*)dst, NULL, 0,
                                  complete_input, NULL);
}

/*===== Instantiate a few more decoding cases, used more than once. =====*/

LZ4_FORCE_O2 /* Exported, an obsolete API function. */
int LZ4_decompress_safe_withPrefix64k(const char* source, char* dest, int compressedSize, int maxOutputSize)
{
    return LZ4_decompress_generic(source, dest, compressedSize, maxOutputSize,
                                  decode_full_block, withPrefix64k,
                                  (BYTE*)dest - LZ4_DISTANCE_ABSOLUTE_MAX, NULL, 0,
                                  complete_input, NULL);
}

LZ4_FORCE_O2
static int LZ4_decompress_safe_partial_withPrefix64k(const char* source, char* dest, int compressedSize, int targetOutputSize, int dstCapacity)
{
    dstCapacity = MIN(targetOutputSize, dstCapacity);
    return LZ4_decompress_generic(source, dest, compressedSize, dstCapacity,
                                  partial_decode, withPrefix64k,
                                  (BYTE*)dest - LZ4_DISTANCE_ABSOLUTE_MAX, NULL, 0,
                                  complete_input, NULL);
}


#endif /* LZ4_COMMONDEFS_ONLY */
