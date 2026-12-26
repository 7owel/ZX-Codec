// SPDX-License-Identifier: Apache-2.0
#pragma once
#if defined(__AVX2__)
#  include <immintrin.h>
#else
#  if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#    include <immintrin.h>
#  endif
#  ifndef SIMDE_ENABLE_NATIVE_ALIASES
#    define SIMDE_ENABLE_NATIVE_ALIASES
#  endif
#  include <simde/x86/avx2.h>
#endif
