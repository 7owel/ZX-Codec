// Each architecture translation unit compiles both conditional band models.
// Dispatch once per stripe, with direct fixed-ISA dot products in symbol loops.
#include <stdexcept>
#include <utility>
#include "profile.hpp"
#include "simd_words.hpp"
#if defined(_MSC_VER)
#define ZXI_STRIP_HOT __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define ZXI_STRIP_HOT inline __attribute__((always_inline))
#else
#define ZXI_STRIP_HOT inline
#endif
#include "spatial.hpp"
#include "spatial_lanes.inc"
#include "rgb_lanes.inc"
#define MODEL_NAMESPACE ZXI_STRIP_MODEL_NS::luma
#include "context.inc"
#undef MODEL_NAMESPACE
#define ZX_CONTEXT_INNOVATION
#define MODEL_NAMESPACE ZXI_STRIP_MODEL_NS::chroma
#include "context.inc"
#undef MODEL_NAMESPACE
#undef ZX_CONTEXT_INNOVATION
namespace zxi_strip::tight {
ModelOps ZXI_STRIP_MODEL_FACTORY() {
    return {
        [](const ModelBand& b) {
            if (b.chroma) {
                using namespace ZXI_STRIP_MODEL_NS::chroma;
                const Neighborhood source{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
                return b.lanes ? encode_lanes(source,b.h) : encode(source,b.h);
            }
            using namespace ZXI_STRIP_MODEL_NS::luma;
            const Neighborhood source{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
            return b.lanes ? encode_lanes(source,b.h) : encode(source,b.h);
        },
        [](const ModelBand& b,const uint8_t* bytes,size_t n,bool has_lookahead) {
            if (b.chroma) {
                using namespace ZXI_STRIP_MODEL_NS::chroma;
                const Neighborhood dest{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
                if (b.lanes) decode_lanes(dest,b.h,b.values,bytes,bytes+n,has_lookahead);
                else decode(dest,b.h,b.values,bytes,bytes+n);
            } else {
                using namespace ZXI_STRIP_MODEL_NS::luma;
                const Neighborhood dest{b.values,b.low,b.guide,b.other,b.along,b.across,b.w,b.lw,b.lh,b.direction};
                if (b.lanes) decode_lanes(dest,b.h,b.values,bytes,bytes+n,has_lookahead);
                else decode(dest,b.h,b.values,bytes,bytes+n);
            }
        },
        ZXI_STRIP_MODEL_NS::transform_luma,
        ZXI_STRIP_MODEL_NS::split_rgb,
        ZXI_STRIP_MODEL_NS::merge_rgb
    };
}
}
#undef ZXI_STRIP_HOT
