// SPDX-License-Identifier: Apache-2.0
#include "kernels.hpp"
#ifdef ZX_TIGHT_X86
#include <immintrin.h>
namespace w271::tight {
void avx2_row(int16_t* dst, const int16_t* a, const int16_t* b, int n, bool update, bool undo) {
    int x = 0;
    for (; x + 16 <= n; x += 16) {
        __m256i t = _mm256_add_epi16(_mm256_loadu_si256((const __m256i*)(a+x)), _mm256_loadu_si256((const __m256i*)(b+x)));
        t = update ? _mm256_srai_epi16(_mm256_add_epi16(t, _mm256_set1_epi16(2)),2) : _mm256_srai_epi16(t,1);
        const __m256i v = _mm256_loadu_si256((const __m256i*)(dst+x));
        _mm256_storeu_si256((__m256i*)(dst+x), undo ? _mm256_sub_epi16(v,t) : _mm256_add_epi16(v,t));
    }
    scalar_row(dst+x, a+x, b+x, n-x, update, undo);
}
}
#define W271_AVX2_DOT
#define W271_MODEL_NS zxdec_v211_avx2_impl
#define W271_MODEL_FACTORY avx2_model
#include "model_backend.inc"
#endif
