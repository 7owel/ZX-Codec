#pragma once
#include "tight.hpp"
#include <array>
#include <cstddef>

#if !defined(ZXI_STRIP_NO_X86_SIMD) && (defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86))
#define ZX_TIGHT_X86 1
#endif
namespace zxi_strip::tight {
namespace detail { struct Plane; struct Level; }
// For vertical lifting, add/subtract the rounded average of two adjacent rows.
using LiftRow = void (*)(int16_t*, const int16_t*, const int16_t*, int, bool, bool);
void scalar_row(int16_t*, const int16_t*, const int16_t*, int, bool update, bool undo);
#ifdef ZX_TIGHT_X86
void avx2_row(int16_t*, const int16_t*, const int16_t*, int, bool, bool);
void avx512_row(int16_t*, const int16_t*, const int16_t*, int, bool, bool);
#endif
LiftRow row_kernel(Simd);
struct ModelBand {
    int16_t* values;
    const int16_t *low, *guide, *other, *along, *across;
    int w,h,lw,lh,direction;
    bool chroma, lanes;
};
struct ModelOps {
    std::vector<uint8_t> (*encode)(const ModelBand&);
    void (*decode)(const ModelBand&,const uint8_t*,std::size_t,bool has_lookahead);
    void (*luma_transform)(detail::Plane&, detail::Level&, std::array<int16_t,16>&, bool inverse);
    void (*split_rgb)(const uint8_t*, std::size_t, int16_t*, int16_t*, int16_t*);
    void (*merge_rgb)(const int16_t*, const int16_t*, const int16_t*, std::size_t, uint8_t*);
};
ModelOps scalar_model();
#ifdef ZX_TIGHT_X86
ModelOps avx2_model();
ModelOps avx512_model();
#endif
ModelOps model_kernel(Simd);
}
