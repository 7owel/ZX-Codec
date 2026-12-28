// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace zxdec_internal {

// Count entire intersecting blocks, clipping only the last one at the image
// boundary. A narrow view can still require multiple full-width stripes.
constexpr uint64_t covered_extent(uint32_t first, uint32_t last, uint32_t block, uint32_t extent) noexcept {
    return std::min<uint64_t>((uint64_t(last) + 1) * block, extent) - uint64_t(first) * block;
}

// Avoid a worker launch for small decodes. Very compact tile packets also
// benefit, but only with a bounded expanded footprint: even a near-empty
// stream may reconstruct a large 16-bit layer. Compare by division so the
// full grid area times the sample size cannot overflow.
constexpr uint64_t small_decode_bytes = 64u * 1024u;
constexpr uint64_t compact_decode_bytes = 768u * 1024u;
constexpr uint64_t compact_packet_bytes = 4096u;

constexpr uint32_t read_workers(uint32_t limit, size_t hits, uint64_t covered_pixels,
                                size_t pixel_bytes, uint64_t packet_bytes = UINT64_MAX) noexcept {
    if (limit <= 1 || hits <= 1) return 1;
    const auto budget = packet_bytes <= compact_packet_bytes ? compact_decode_bytes : small_decode_bytes;
    if (covered_pixels <= budget / pixel_bytes) return 1;
    return static_cast<uint32_t>(std::min<size_t>(limit, hits));
}

} // namespace zxdec_internal
