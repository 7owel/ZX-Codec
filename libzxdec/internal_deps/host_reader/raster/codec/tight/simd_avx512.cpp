// SPDX-License-Identifier: Apache-2.0
#include "kernels.hpp"
#ifdef ZX_TIGHT_X86
#include <immintrin.h>
namespace w271::tight {
void avx512_row(int16_t* dst, const int16_t* a, const int16_t* b, int n, bool update, bool undo) {
    int x = 0;
    for (; x + 32 <= n; x += 32) {
        __m512i t = _mm512_add_epi16(_mm512_loadu_si512(a+x), _mm512_loadu_si512(b+x));
        t = update ? _mm512_srai_epi16(_mm512_add_epi16(t,_mm512_set1_epi16(2)),2) : _mm512_srai_epi16(t,1);
        const __m512i v = _mm512_loadu_si512(dst+x);
        _mm512_storeu_si512(dst+x, undo ? _mm512_sub_epi16(v,t) : _mm512_add_epi16(v,t));
    }
    scalar_row(dst+x, a+x, b+x, n-x, update, undo);
}
}
#define W271_AVX512_DOT
#define W271_MODEL_NS zxdec_v211_avx512_impl
#define W271_MODEL_FACTORY avx512_model
#include "model_backend.inc"
#endif
