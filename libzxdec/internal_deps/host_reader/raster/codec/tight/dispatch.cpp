// SPDX-License-Identifier: Apache-2.0
#include "zx_simd_runtime.h"
#include "kernels.hpp"
#include <stdexcept>
#ifdef _MSC_VER
#ifdef ZX_TIGHT_X86
#include <intrin.h>
#endif
#endif
namespace w271::tight {
void scalar_row(int16_t* dst, const int16_t* a, const int16_t* b, int n, bool update, bool undo) {
    for (int x=0; x<n; ++x) {
        const int t=update ? (a[x]+b[x]+2)>>2 : (a[x]+b[x])>>1;
        dst[x]=int16_t(undo ? dst[x]-t : dst[x]+t);
    }
}
Simd resolve_simd(Simd requested) {
    const bool avx2=zx_simd_avx2();
    const bool avx512=zx_simd_avx512();
    if (requested==Simd::automatic) return avx512 ? Simd::avx512 : avx2 ? Simd::avx2 : Simd::scalar;
    if ((requested==Simd::avx512 && !avx512) || (requested==Simd::avx2 && !avx2))
        throw std::runtime_error("Requested SIMD unavailable");
    return requested;
}
LiftRow row_kernel(Simd simd) {
    const auto selected=resolve_simd(simd);
#ifdef ZX_TIGHT_X86
    if (selected==Simd::avx512) return avx512_row;
    if (selected==Simd::avx2) return avx2_row;
#endif
    return scalar_row;
}
ModelOps model_kernel(Simd simd) {
    const auto selected=resolve_simd(simd);
#ifdef ZX_TIGHT_X86
    if(selected==Simd::avx512) return avx512_model();
    if(selected==Simd::avx2) return avx2_model();
#endif
    return scalar_model();
}
}
#define W271_MODEL_NS zxdec_v211_scalar_impl
#define W271_MODEL_FACTORY scalar_model
#include "model_backend.inc"
