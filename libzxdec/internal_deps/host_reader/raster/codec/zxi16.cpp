// SPDX-License-Identifier: Apache-2.0
#include "zxi16.hpp"
#include "highdepth/highdepth.hpp"
#include "tight/tight.hpp"
#include "zx_simd_runtime.h"
#include "zstd.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <new>
#include <stdexcept>

#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(__AARCH64EB__) && !defined(ZX_WASM_SINGLE_THREAD)
#include <arm_neon.h>
#define ZX16_HOST_NEON 1
#endif

namespace zx16 {
namespace {

constexpr Byte extended_container = 2;
constexpr Byte literal = 0, zstd_residual = 2;

void require(bool valid, const char* error) {
    if (!valid) throw std::runtime_error(error);
}

inline uint16_t unfold16(Byte lo, Byte hi) noexcept {
    const unsigned f = unsigned(lo) | (unsigned(hi) << 8);
    return static_cast<uint16_t>((f >> 1) ^ (0u - (f & 1u)));
}

void from_residuals_scalar(const Byte* residuals, uint16_t* samples,
                           unsigned width, unsigned rows, unsigned channels) noexcept {
    const size_t count = size_t(width) * rows;
    if (channels == 1) {
        const Byte* low = residuals;
        const Byte* high = low + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width;
            const uint16_t* prev = y ? cur - width : nullptr;
            const Byte* lo = low + size_t(y) * width;
            const Byte* hi = high + size_t(y) * width;
            if (prev) {
                for (unsigned x = 0; x < width; ++x)
                    cur[x] = static_cast<uint16_t>(prev[x] + unfold16(lo[x], hi[x]));
            } else {
                for (unsigned x = 0; x < width; ++x)
                    cur[x] = unfold16(lo[x], hi[x]);
            }
        }
        return;
    }
    if (channels == 3) {
        const Byte* lo0 = residuals;               const Byte* hi0 = lo0 + count;
        const Byte* lo1 = residuals + 2 * count;   const Byte* hi1 = lo1 + count;
        const Byte* lo2 = residuals + 4 * count;   const Byte* hi2 = lo2 + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width * 3;
            const uint16_t* prev = y ? cur - size_t(width) * 3 : nullptr;
            const size_t off = size_t(y) * width;
            if (prev) {
                for (unsigned x = 0; x < width; ++x) {
                    const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                    cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                    cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                }
            } else {
                for (unsigned x = 0; x < width; ++x) {
                    const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = dr;
                    cur[px + 1] = dg;
                    cur[px + 2] = db;
                }
            }
        }
        return;
    }
    const Byte* lo0 = residuals;               const Byte* hi0 = lo0 + count;
    const Byte* lo1 = residuals + 2 * count;   const Byte* hi1 = lo1 + count;
    const Byte* lo2 = residuals + 4 * count;   const Byte* hi2 = lo2 + count;
    const Byte* lo3 = residuals + 6 * count;   const Byte* hi3 = lo3 + count;
    for (unsigned y = 0; y < rows; ++y) {
        uint16_t* cur = samples + size_t(y) * width * 4;
        const uint16_t* prev = y ? cur - size_t(width) * 4 : nullptr;
        const size_t off = size_t(y) * width;
        if (prev) {
            for (unsigned x = 0; x < width; ++x) {
                const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                cur[px + 3] = static_cast<uint16_t>(prev[px + 3] + da);
            }
        } else {
            for (unsigned x = 0; x < width; ++x) {
                const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = dr;
                cur[px + 1] = dg;
                cur[px + 2] = db;
                cur[px + 3] = da;
            }
        }
    }
}

#ifdef ZX16_HOST_NEON
inline uint16x8_t zz_dec_neon(uint16x8_t zz) noexcept {
    const auto one = vdupq_n_u16(1);
    const auto zero = vdupq_n_u16(0);
    return veorq_u16(vshrq_n_u16(zz, 1), vsubq_u16(zero, vandq_u16(zz, one)));
}

inline uint16x8_t merge_load_neon(const Byte* lo, const Byte* hi) noexcept {
    const auto l = vld1_u8(lo);
    const auto h = vld1_u8(hi);
    return vreinterpretq_u16_u8(vzip1q_u8(vcombine_u8(l, l), vcombine_u8(h, h)));
}

void from_residuals_neon(const Byte* residuals, uint16_t* samples,
                         unsigned width, unsigned rows, unsigned channels) noexcept {
    const size_t count = size_t(width) * rows;
    if (channels == 1) {
        const Byte* low = residuals;
        const Byte* high = low + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width;
            const uint16_t* prev = y ? cur - width : nullptr;
            const Byte* lo = low + size_t(y) * width;
            const Byte* hi = high + size_t(y) * width;
            unsigned x = 0;
            if (prev) {
                for (; x + 8 <= width; x += 8) {
                    const auto d = zz_dec_neon(merge_load_neon(lo + x, hi + x));
                    vst1q_u16(cur + x, vaddq_u16(vld1q_u16(prev + x), d));
                }
                for (; x < width; ++x)
                    cur[x] = static_cast<uint16_t>(prev[x] + unfold16(lo[x], hi[x]));
            } else {
                for (; x + 8 <= width; x += 8)
                    vst1q_u16(cur + x, zz_dec_neon(merge_load_neon(lo + x, hi + x)));
                for (; x < width; ++x)
                    cur[x] = unfold16(lo[x], hi[x]);
            }
        }
        return;
    }
    if (channels == 3) {
        const Byte* lo0 = residuals;             const Byte* hi0 = lo0 + count;
        const Byte* lo1 = residuals + 2 * count; const Byte* hi1 = lo1 + count;
        const Byte* lo2 = residuals + 4 * count; const Byte* hi2 = lo2 + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width * 3;
            const uint16_t* prev = y ? cur - size_t(width) * 3 : nullptr;
            const size_t off = size_t(y) * width;
            unsigned x = 0;
            if (prev) {
                for (; x + 8 <= width; x += 8) {
                    const auto p = vld3q_u16(prev + size_t(x) * 3);
                    const auto dg = zz_dec_neon(merge_load_neon(lo0 + off + x, hi0 + off + x));
                    const auto dr = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo1 + off + x, hi1 + off + x)));
                    const auto db = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo2 + off + x, hi2 + off + x)));
                    const uint16x8x3_t out = {{vaddq_u16(p.val[0], dr), vaddq_u16(p.val[1], dg), vaddq_u16(p.val[2], db)}};
                    vst3q_u16(cur + size_t(x) * 3, out);
                }
                for (; x < width; ++x) {
                    const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                    cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                    cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                }
            } else {
                for (; x + 8 <= width; x += 8) {
                    const auto dg = zz_dec_neon(merge_load_neon(lo0 + off + x, hi0 + off + x));
                    const auto dr = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo1 + off + x, hi1 + off + x)));
                    const auto db = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo2 + off + x, hi2 + off + x)));
                    const uint16x8x3_t out = {{dr, dg, db}};
                    vst3q_u16(cur + size_t(x) * 3, out);
                }
                for (; x < width; ++x) {
                    const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = dr;
                    cur[px + 1] = dg;
                    cur[px + 2] = db;
                }
            }
        }
        return;
    }
    const Byte* lo0 = residuals;             const Byte* hi0 = lo0 + count;
    const Byte* lo1 = residuals + 2 * count; const Byte* hi1 = lo1 + count;
    const Byte* lo2 = residuals + 4 * count; const Byte* hi2 = lo2 + count;
    const Byte* lo3 = residuals + 6 * count; const Byte* hi3 = lo3 + count;
    for (unsigned y = 0; y < rows; ++y) {
        uint16_t* cur = samples + size_t(y) * width * 4;
        const uint16_t* prev = y ? cur - size_t(width) * 4 : nullptr;
        const size_t off = size_t(y) * width;
        unsigned x = 0;
        if (prev) {
            for (; x + 8 <= width; x += 8) {
                const auto p = vld4q_u16(prev + size_t(x) * 4);
                const auto dg = zz_dec_neon(merge_load_neon(lo0 + off + x, hi0 + off + x));
                const auto dr = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo1 + off + x, hi1 + off + x)));
                const auto db = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo2 + off + x, hi2 + off + x)));
                const auto da = zz_dec_neon(merge_load_neon(lo3 + off + x, hi3 + off + x));
                const uint16x8x4_t out = {{vaddq_u16(p.val[0], dr), vaddq_u16(p.val[1], dg),
                                           vaddq_u16(p.val[2], db), vaddq_u16(p.val[3], da)}};
                vst4q_u16(cur + size_t(x) * 4, out);
            }
            for (; x < width; ++x) {
                const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                cur[px + 3] = static_cast<uint16_t>(prev[px + 3] + da);
            }
        } else {
            for (; x + 8 <= width; x += 8) {
                const auto dg = zz_dec_neon(merge_load_neon(lo0 + off + x, hi0 + off + x));
                const auto dr = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo1 + off + x, hi1 + off + x)));
                const auto db = vaddq_u16(dg, zz_dec_neon(merge_load_neon(lo2 + off + x, hi2 + off + x)));
                const auto da = zz_dec_neon(merge_load_neon(lo3 + off + x, hi3 + off + x));
                const uint16x8x4_t out = {{dr, dg, db, da}};
                vst4q_u16(cur + size_t(x) * 4, out);
            }
            for (; x < width; ++x) {
                const uint16_t dg = unfold16(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = dr;
                cur[px + 1] = dg;
                cur[px + 2] = db;
                cur[px + 3] = da;
            }
        }
    }
}
#endif

void from_residuals(std::span<const Byte> residuals, std::span<uint16_t> samples,
                    unsigned width, unsigned rows, unsigned channels) noexcept {
#ifdef ZXI_X86
    if (zx_simd_avx2()) {
        from_residuals_avx2(residuals.data(), samples.data(), width, rows, channels);
        return;
    }
#elif defined(ZX16_HOST_NEON)
    if (!zx_simd_force_scalar()) {
        from_residuals_neon(residuals.data(), samples.data(), width, rows, channels);
        return;
    }
#endif
    from_residuals_scalar(residuals.data(), samples.data(), width, rows, channels);
}

void decode_inner(std::span<const Byte> stripe, std::span<uint16_t> output,
                  unsigned width, unsigned rows, unsigned channels, Byte depth, Byte mode,
                  DecodeScratch* scratch) {
    const uint64_t expected_samples = uint64_t(width) * rows * channels;
    require(width && rows && (channels == 1 || channels == 3 || channels == 4) &&
            expected_samples == output.size(), "Invalid ZXI16 output buffer geometry.");
    require(!stripe.empty(), "Empty ZXI16 stripe.");
    if (stripe.front() == zstd_residual) {
        require(mode == extended_container, "Unsupported ZXI16 stripe method.");
        const auto frame = stripe.subspan(1);
        const auto size = output.size_bytes();
        require(ZSTD_getFrameContentSize(frame.data(), frame.size()) == size &&
                ZSTD_findFrameCompressedSize(frame.data(), frame.size()) == frame.size(),
                "Invalid ZXI16 Zstandard payload.");
        DecodeScratch local;
        auto& work = scratch ? *scratch : local;
        if (work.capacity < size) {
            work.storage.reset();
            work.capacity = 0;
            work.storage = std::make_unique_for_overwrite<Byte[]>(size);
            work.capacity = size;
        }
        if (!work.dctx) {
            auto* ctx = ZSTD_createDCtx();
            if (!ctx) throw std::bad_alloc();
            work.dctx.reset(ctx);
        }
        const auto dec = ZSTD_decompressDCtx(static_cast<ZSTD_DCtx*>(work.dctx.get()),
                                             work.storage.get(), size, frame.data(), frame.size());
        require(dec == size, "ZXI16 Zstandard decoding failed.");
        from_residuals({work.storage.get(), size}, output, width, rows, channels);
    } else if (stripe.front() == literal && depth == 16) {
        require(stripe.size() - 1 == output.size_bytes(), "Invalid ZXI16 literal stripe.");
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(output.data(), stripe.data() + 1, output.size_bytes());
        } else {
            for (size_t i = 0; i < output.size(); ++i)
                output[i] = uint16_t(stripe[1 + 2 * i] | (unsigned(stripe[2 + 2 * i]) << 8));
        }
    } else if (channels == 1) {
        require(false, "Invalid grayscale literal stripe.");
    } else {
        if (scratch) {
            scratch->storage.reset();
            scratch->capacity = 0;
        }
        const auto pixels = w271::highdepth::decode(stripe, width, rows, static_cast<uint8_t>(channels), depth);
        std::copy(pixels.begin(), pixels.end(), output.begin());
    }
}

}

void DecodeScratch::ZstdDeleter::operator()(void* p) const noexcept {
    if (p) ZSTD_freeDCtx(static_cast<ZSTD_DCtx*>(p));
}

void validate_geometry(unsigned width, unsigned height, unsigned channels) {
    require(width && height && width <= 300000 && height <= 300000 &&
            (channels == 1 || channels == 3 || channels == 4) && uint64_t(width)*height*channels*2 <= file_limit,
            "Unsupported ZXI16 stripe geometry.");
}

void decode_stripe(std::span<const Byte> stripe, std::span<uint16_t> output,
                   unsigned width, unsigned rows, unsigned channels, Byte mode,
                   DecodeScratch* scratch) {
    decode_inner(stripe, output, width, rows, channels, 16, mode, scratch);
}
}
