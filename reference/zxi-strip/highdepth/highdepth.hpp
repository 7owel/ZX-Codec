#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace zxi_strip::highdepth {

// A stripe contains interleaved, straight RGB or RGBA samples. Code values are
// unscaled at all depths. Stripes are independent, including at their first row.
std::vector<uint8_t> encode(std::span<const uint16_t> pixels, uint32_t width, uint32_t rows,
                            uint8_t channels, uint8_t depth);
std::vector<uint16_t> decode(std::span<const uint8_t> bytes, uint32_t width, uint32_t rows,
                             uint8_t channels, uint8_t depth);

}  // namespace zxi_strip::highdepth
