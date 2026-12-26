// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../common/bit_ops.hpp"
#include <simde/x86/avx2.h>

#if defined(ZXV1_NATIVE_AVX2) && !defined(SIMDE_X86_AVX2_NATIVE)
#error Native ZXV1 build requires AVX2 intrinsics
#endif

using zx_vec128 = simde__m128i;
using zx_vec256 = simde__m256i;

