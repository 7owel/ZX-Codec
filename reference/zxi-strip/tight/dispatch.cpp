#include "kernels.hpp"
#include <stdexcept>
#ifdef _MSC_VER
#ifdef ZX_TIGHT_X86
#include <intrin.h>
#endif
#endif
namespace zxi_strip::tight {
void scalar_row(int16_t* dst, const int16_t* a, const int16_t* b, int n, bool update, bool undo) {
    for (int x=0; x<n; ++x) {
        const int t=update ? (a[x]+b[x]+2)>>2 : (a[x]+b[x])>>1;
        dst[x]=int16_t(undo ? dst[x]-t : dst[x]+t);
    }
}
Simd resolve_simd(Simd requested) {
    bool avx2=false, avx512=false;
#ifdef ZX_TIGHT_X86
#ifdef _MSC_VER
    int cpu[4];
    __cpuid(cpu,0);
    if (cpu[0]>=7) {
        __cpuidex(cpu,1,0);
        if ((cpu[2] & (1<<27)) && (cpu[2] & (1<<28))) {
            const auto xcr=_xgetbv(0);
            __cpuidex(cpu,7,0);
            avx2=(xcr & 6)==6 && (cpu[1] & (1<<5));
            // MSVC's /arch:AVX512 also permits CD, DQ and VL instructions.
            constexpr unsigned emitted=(1u<<16)|(1u<<17)|(1u<<28)|(1u<<30)|(1u<<31);
            avx512=avx2 && (xcr & 0xe6)==0xe6 && (unsigned(cpu[1]) & emitted)==emitted;
        }
    }
#else
    __builtin_cpu_init();
    avx2=__builtin_cpu_supports("avx2");
    avx512=__builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512bw");
#endif
#endif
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
#define ZXI_STRIP_MODEL_NS scalar_impl
#define ZXI_STRIP_MODEL_FACTORY scalar_model
#include "model_backend.inc"
