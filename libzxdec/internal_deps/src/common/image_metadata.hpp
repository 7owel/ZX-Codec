// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "../../include/zx_image_metadata.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <span>

namespace zx_display_metadata {
// The extension is stored immediately after the ICC bytes. Flags, bit depth,
// sign and a zero byte are followed by CICP and two little-endian binary64s.
inline constexpr size_t wire_size = 24;
inline constexpr uint32_t tile_flag = 8;
inline constexpr uint32_t raster_flag = 1;
using Wire = std::array<uint8_t,wire_size>;

inline bool valid(const zx_image_metadata& meta) {
    if (meta.flags & ~(ZX_IMAGE_CICP | ZX_IMAGE_WINDOW)) return false;
    if ((meta.flags & ZX_IMAGE_CICP) && meta.cicp[3] > 1) return false;
    if (meta.flags & ZX_IMAGE_WINDOW) {
        if ((meta.valid_bits != 0 && meta.valid_bits != 10 && meta.valid_bits != 12 && meta.valid_bits != 16) ||
            meta.is_signed > 1 || !(meta.window_width >= 1 && meta.window_width <= 131072) ||
            !(meta.window_center >= -65536 && meta.window_center <= 65536)) return false;
    }
    return true;
}

inline bool decode(std::span<const uint8_t> wire,zx_image_metadata& meta) {
    if (wire.size() != wire_size || !wire[0] || wire[3]) return false;
    const auto get = [&](size_t at) {
        uint64_t bits = 0;
        for (size_t i=0; i<8; ++i) bits |= uint64_t(wire[at+i]) << (8*i);
        return std::bit_cast<double>(bits);
    };
    zx_image_metadata candidate{};
    candidate.flags = wire[0];
    std::copy_n(wire.begin()+4,4,candidate.cicp);
    candidate.valid_bits = wire[1];
    candidate.is_signed = wire[2];
    candidate.window_width = get(8);
    candidate.window_center = get(16);
    if (!valid(candidate)) return false;
    // Disabled fields must have the canonical all-zero representation (including -0).
    if (!(candidate.flags & ZX_IMAGE_CICP) && std::any_of(wire.begin()+4,wire.begin()+8,[](auto v){return v!=0;}))return false;
    if (!(candidate.flags & ZX_IMAGE_WINDOW) && (wire[1] || wire[2] ||
        std::any_of(wire.begin()+8,wire.end(),[](auto v){return v!=0;})))return false;
    meta = candidate;
    return true;
}

inline double window_value(const zx_image_metadata& meta,uint16_t raw) {
    const unsigned bits = meta.valid_bits ? meta.valid_bits : 16;
    const int range = 1 << bits;
    int value = raw & (range-1);
    if (meta.is_signed && value >= range/2) value -= range;
    const double offset = value - (meta.window_center - 0.5);
    return meta.window_width == 1 ? double(offset > 0)
        : std::clamp(offset/(meta.window_width-1)+0.5,0.0,1.0);
}
}
