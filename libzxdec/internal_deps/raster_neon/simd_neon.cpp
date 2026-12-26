// SPDX-License-Identifier: Apache-2.0
#include "kernels.hpp"
#ifdef ZX_TIGHT_NEON
#include <arm_neon.h>

namespace w271::tight {
void neon_row(int16_t* dst, const int16_t* a, const int16_t* b, int n, bool update, bool undo) {
    int x = 0;
    for (; n - x >= 8; x += 8) {
        // The halving add keeps the full sum before shifting, even at int16 limits.
        auto delta = vhaddq_s16(vld1q_s16(a+x), vld1q_s16(b+x));
        if (update) delta = vrshrq_n_s16(delta, 1);
        const auto value = vld1q_s16(dst+x);
        vst1q_s16(dst+x, undo ? vsubq_s16(value, delta) : vaddq_s16(value, delta));
    }
    scalar_row(dst+x, a+x, b+x, n-x, update, undo);
}
}

#define W271_NEON_DOT
#define W271_MODEL_NS neon_impl
#define W271_MODEL_FACTORY neon_model
#include "model_backend.inc"
#endif
