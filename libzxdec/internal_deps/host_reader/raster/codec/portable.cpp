// SPDX-License-Identifier: Apache-2.0
#include "zxi8.hpp"
#include "w102_band.hpp"

#include <cstdlib>

#ifndef ZXI_X86
// Scalar code is selected before any of these AVX2-only entry points.
namespace zx8 {
void context_avx2(const Byte*, unsigned, unsigned, Byte*) { std::abort(); }
void unpack_avx2(const Byte*, Byte*, unsigned, unsigned, unsigned) { std::abort(); }
}
namespace zxw102 {
void med_rows(uint8_t*, unsigned, unsigned, unsigned) { std::abort(); }
void rgb_avx2(const uint8_t*, const uint8_t*, const uint8_t*, uint8_t*, unsigned) { std::abort(); }
}
#endif
