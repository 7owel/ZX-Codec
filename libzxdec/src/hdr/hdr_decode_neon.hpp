// SPDX-License-Identifier: Apache-2.0
#pragma once

#if (defined(__aarch64__) || defined(_M_ARM64) || defined(__ARM_NEON))
#define ZXDEC_HDR_NEON 1
#include "hdr_decode.hpp"
#include <arm_neon.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace zxdec_hdr::neon {
namespace detail {

template <class T> inline T load_u(const uint8_t* p) noexcept {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}
template <class T> inline void store_u(uint8_t* p, T v) noexcept {
    std::memcpy(p, &v, sizeof(T));
}
template <class T> constexpr T kSign = T(1) << (sizeof(T) * 8 - 1);
template <class T> inline T key_of(T a) noexcept { return (a & kSign<T>) ? T(~a) : T(a ^ kSign<T>); }
template <class T> inline T unkey_of(T a) noexcept { return (a & kSign<T>) ? T(a ^ kSign<T>) : T(~a); }
template <class T> inline T unzig_of(T a) noexcept { return T((a >> 1) ^ (0u - (a & 1))); }

inline uint16x8_t load16(const uint8_t* p) noexcept { return vreinterpretq_u16_u8(vld1q_u8(p)); }
inline uint32x4_t load32(const uint8_t* p) noexcept { return vreinterpretq_u32_u8(vld1q_u8(p)); }

template <bool Inverse = false>
inline uint16x8_t map_float16(uint16x8_t v) noexcept {
    auto mask = vreinterpretq_u16_s16(vshrq_n_s16(vreinterpretq_s16_u16(v), 15));
    if constexpr (Inverse) mask = vmvnq_u16(mask);
    return veorq_u16(v, vorrq_u16(mask, vdupq_n_u16(0x8000)));
}

template <bool Inverse = false>
inline uint32x4_t map_float32(uint32x4_t v) noexcept {
    auto mask = vreinterpretq_u32_s32(vshrq_n_s32(vreinterpretq_s32_u32(v), 31));
    if constexpr (Inverse) mask = vmvnq_u32(mask);
    return veorq_u32(v, vorrq_u32(mask, vdupq_n_u32(0x80000000u)));
}

inline uint16x8_t prefix_words(uint16x8_t v) noexcept {
    const auto zero = vdupq_n_u16(0);
    v = vaddq_u16(v, vextq_u16(zero, v, 7));
    v = vaddq_u16(v, vextq_u16(zero, v, 6));
    return vaddq_u16(v, vextq_u16(zero, v, 4));
}

inline uint16x8_t load_plane(const PlaneInput& plane, size_t p) noexcept {
    return vmovl_u8(plane.ptr ? vld1_u8(plane.ptr + p) : vdup_n_u8(plane.fill));
}

inline uint8x8_t four_bytes(const PlaneInput& plane, size_t p) noexcept {
    return plane.ptr ? vreinterpret_u8_u64(vcreate_u64(load_u<uint32_t>(plane.ptr + p)))
                     : vdup_n_u8(plane.fill);
}

template <unsigned Mode, bool Floating, bool HasRoot>
void inverse16_impl(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                    int w, int h, uint32_t* prev_scratch) noexcept {
    auto* previous = reinterpret_cast<uint8_t*>(prev_scratch);
    for (int y = 0; y < h; ++y) {
        size_t p = size_t(y) * w;
        uint16_t carry = 0;
        int x = 0;
        for (; w - x >= 8; x += 8, p += 8) {
            const auto d = vorrq_u16(load_plane(planes[0], p), vshlq_n_u16(load_plane(planes[1], p), 8));
            auto v = veorq_u16(vshrq_n_u16(d, 1), vsubq_u16(vdupq_n_u16(0), vandq_u16(d, vdupq_n_u16(1))));
            if constexpr (Mode & 1) {
                v = vaddq_u16(prefix_words(v), vdupq_n_u16(carry));
                carry = vgetq_lane_u16(v, 7);
            }
            if constexpr (Mode & 2) {
                auto* up = previous + 2 * size_t(x);
                if (y) v = vaddq_u16(v, load16(up));
                vst1q_u8(up, vreinterpretq_u8_u16(v));
            }
            if constexpr (HasRoot) {
                auto base = load16(root + 2 * p);
                if constexpr (Floating) base = map_float16(base);
                v = vaddq_u16(v, base);
            }
            if constexpr (Floating) v = map_float16<true>(v);
            vst1q_u8(dst + 2 * p, vreinterpretq_u8_u16(v));
        }
        for (; x < w; ++x, ++p) {
            auto v = unzig_of(uint16_t(planes[0].at(p) | (uint16_t(planes[1].at(p)) << 8)));
            if constexpr (Mode & 1) v = (carry = uint16_t(carry + v));
            if constexpr (Mode & 2) {
                auto* up = previous + 2 * size_t(x);
                if (y) v = uint16_t(load_u<uint16_t>(up) + v);
                store_u(up, v);
            }
            if constexpr (HasRoot) {
                const auto base = load_u<uint16_t>(root + 2 * p);
                v = uint16_t(v + (Floating ? key_of(base) : base));
            }
            store_u(dst + 2 * p, Floating ? unkey_of(v) : v);
        }
    }
}

template <unsigned Mode, bool Floating, bool HasRoot>
void inverse32_impl(const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                    int w, int h, uint32_t* previous) noexcept {
    const auto zero = vdupq_n_u32(0);
    for (int y = 0; y < h; ++y) {
        size_t p = size_t(y) * w;
        uint32_t carry = 0;
        int x = 0;
        for (; w - x >= 4; x += 4, p += 4) {
            const auto lo = vzip_u8(four_bytes(planes[0], p), four_bytes(planes[1], p)).val[0];
            const auto hi = vzip_u8(four_bytes(planes[2], p), four_bytes(planes[3], p)).val[0];
            const auto pairs = vzip_u16(vreinterpret_u16_u8(lo), vreinterpret_u16_u8(hi));
            const auto d = vreinterpretq_u32_u16(vcombine_u16(pairs.val[0], pairs.val[1]));
            auto v = veorq_u32(vshrq_n_u32(d, 1), vsubq_u32(zero, vandq_u32(d, vdupq_n_u32(1))));
            if constexpr (Mode & 1) {
                v = vaddq_u32(v, vextq_u32(zero, v, 3));
                v = vaddq_u32(v, vextq_u32(zero, v, 2));
                v = vaddq_u32(v, vdupq_n_u32(carry));
                carry = vgetq_lane_u32(v, 3);
            }
            if constexpr (Mode & 2) {
                if (y) v = vaddq_u32(v, vld1q_u32(previous + x));
                vst1q_u32(previous + x, v);
            }
            if constexpr (HasRoot) {
                auto base = load32(root + 4 * p);
                if constexpr (Floating) base = map_float32(base);
                v = vaddq_u32(v, base);
            }
            if constexpr (Floating) v = map_float32<true>(v);
            vst1q_u8(dst + 4 * p, vreinterpretq_u8_u32(v));
        }
        for (; x < w; ++x, ++p) {
            uint32_t d = 0;
            for (unsigned b = 0; b < 4; ++b) d |= uint32_t(planes[b].at(p)) << (8 * b);
            auto v = unzig_of(d);
            if constexpr (Mode & 1) v = (carry = uint32_t(carry + v));
            if constexpr (Mode & 2) {
                if (y) v += previous[x];
                previous[x] = v;
            }
            if constexpr (HasRoot) {
                const auto base = load_u<uint32_t>(root + 4 * p);
                v = uint32_t(v + (Floating ? key_of(base) : base));
            }
            store_u(dst + 4 * p, Floating ? unkey_of(v) : v);
        }
    }
}

template <bool Floating, bool HasRoot>
inline void dispatch16(unsigned mode, const PlaneInput* planes, uint8_t* dst,
                       const uint8_t* root, int w, int h, uint32_t* prev) noexcept {
    switch (mode) {
    case 0: return inverse16_impl<0, Floating, HasRoot>(planes, dst, root, w, h, prev);
    case 1: return inverse16_impl<1, Floating, HasRoot>(planes, dst, root, w, h, prev);
    case 2: return inverse16_impl<2, Floating, HasRoot>(planes, dst, root, w, h, prev);
    default: return inverse16_impl<3, Floating, HasRoot>(planes, dst, root, w, h, prev);
    }
}

template <bool Floating, bool HasRoot>
inline void dispatch32(unsigned mode, const PlaneInput* planes, uint8_t* dst,
                       const uint8_t* root, int w, int h, uint32_t* prev) noexcept {
    switch (mode) {
    case 0: return inverse32_impl<0, Floating, HasRoot>(planes, dst, root, w, h, prev);
    case 1: return inverse32_impl<1, Floating, HasRoot>(planes, dst, root, w, h, prev);
    case 2: return inverse32_impl<2, Floating, HasRoot>(planes, dst, root, w, h, prev);
    default: return inverse32_impl<3, Floating, HasRoot>(planes, dst, root, w, h, prev);
    }
}

} // namespace detail

inline void inverse(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
                    uint8_t* dst, const uint8_t* root, int w, int h, uint32_t* prev) noexcept {
    if (width == 2) {
        if (floating) {
            if (root) detail::dispatch16<true, true>(mode, planes, dst, root, w, h, prev);
            else detail::dispatch16<true, false>(mode, planes, dst, root, w, h, prev);
        } else {
            if (root) detail::dispatch16<false, true>(mode, planes, dst, root, w, h, prev);
            else detail::dispatch16<false, false>(mode, planes, dst, root, w, h, prev);
        }
    } else {
        if (floating) {
            if (root) detail::dispatch32<true, true>(mode, planes, dst, root, w, h, prev);
            else detail::dispatch32<true, false>(mode, planes, dst, root, w, h, prev);
        } else {
            if (root) detail::dispatch32<false, true>(mode, planes, dst, root, w, h, prev);
            else detail::dispatch32<false, false>(mode, planes, dst, root, w, h, prev);
        }
    }
}

} // namespace zxdec_hdr::neon
#endif
