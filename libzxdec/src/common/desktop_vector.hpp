// SPDX-License-Identifier: Apache-2.0
#pragma once
#if defined(__AVX2__)
#  include <immintrin.h>
#else
// On baseline x86, stock SIMDe declares its own AVX aliases. Including
// immintrin.h first there would also declare the compiler's AVX types.
#  if defined(__AVX__) || defined(_M_X64) || defined(_M_IX86) || \
      (!defined(SIMDE_NO_VECTOR) && (defined(__x86_64__) || defined(__i386__)))
#    include <immintrin.h>
// Clang predefines macros even for disabled ISAs. In those configurations
// the portable translation unit uses SIMDe's native aliases instead.
#    if defined(__clang__) && !defined(__SSE4_1__)
#      undef _mm_round_ps
#    endif
#    if defined(__clang__) && !defined(__SSE3__)
#      undef _mm_loaddup_pd
#    endif
#    if defined(__clang__) && !defined(__SSSE3__)
#      undef _mm_alignr_epi8
#      undef _mm_alignr_pi8
#    endif
#  endif
#  ifndef SIMDE_ENABLE_NATIVE_ALIASES
#    define SIMDE_ENABLE_NATIVE_ALIASES
#  endif
#  include <simde/x86/avx2.h>
#endif
