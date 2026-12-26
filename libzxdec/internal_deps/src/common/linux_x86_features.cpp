// SPDX-License-Identifier: Apache-2.0
// The detector may execute XGETBV only after its CPUID checks. The two BMI2
// leaves are called only by the hardware-selected implementations.
#include "../../include/zx_simd_runtime.h"
#include <immintrin.h>

extern "C" unsigned zx_linux_detect_features(void) {
    return zx_simd_detect();
}

namespace zx_bmi2 {
__attribute__((target("bmi2")))
uint64_t linux_extract(uint64_t value, uint64_t mask) { return _pext_u64(value, mask); }

__attribute__((target("bmi2")))
uint64_t linux_deposit(uint64_t value, uint64_t mask) { return _pdep_u64(value, mask); }
}
