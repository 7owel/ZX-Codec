// SPDX-License-Identifier: Apache-2.0
// Each architecture translation unit compiles both conditional band models.
// Dispatch once per stripe, with direct fixed-ISA dot products in symbol loops.
#include <stdexcept>
#include <utility>
#include "profile.hpp"
#include "simd_words.hpp"
#if defined(_MSC_VER)
#define W272_HOT __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define W272_HOT inline __attribute__((always_inline))
#else
#define W272_HOT inline
#endif
#include "spatial.hpp"
#include "spatial_lanes.inc"
#include "rgb_lanes.inc"
#define MODEL_NAMESPACE W271_MODEL_NS::luma
#include "context.inc"
#undef MODEL_NAMESPACE
#define ZX_CONTEXT_INNOVATION
#define MODEL_NAMESPACE W271_MODEL_NS::chroma
#include "context.inc"
#undef MODEL_NAMESPACE
#undef ZX_CONTEXT_INNOVATION
namespace w271::tight {
ModelOps W271_MODEL_FACTORY() {
    return {
        [](const ModelBand& b,const uint8_t* bytes,size_t n,bool has_lookahead) {
            if (b.chroma) {
                using namespace W271_MODEL_NS::chroma;
                const Neighborhood dest{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
                if (b.lanes) decode_lanes(dest,b.h,b.values,bytes,bytes+n,has_lookahead);
                else decode(dest,b.h,b.values,bytes,bytes+n);
            } else {
                using namespace W271_MODEL_NS::luma;
                const Neighborhood dest{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
                if (b.lanes) decode_lanes(dest,b.h,b.values,bytes,bytes+n,has_lookahead);
                else decode(dest,b.h,b.values,bytes,bytes+n);
            }
        },
        W271_MODEL_NS::transform_luma_inverse,
        W271_MODEL_NS::merge_rgb
    };
}
}
#undef W272_HOT
