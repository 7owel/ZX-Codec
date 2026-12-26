// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace w271::highdepth {

// A stripe contains interleaved, straight RGB or RGBA samples. Code values are
// unscaled at all depths. Stripes are independent, including at their first row.
std::vector<uint16_t> decode(std::span<const uint8_t> bytes, uint32_t width, uint32_t rows,
                             uint8_t channels, uint8_t depth);

}  // namespace w271::highdepth
