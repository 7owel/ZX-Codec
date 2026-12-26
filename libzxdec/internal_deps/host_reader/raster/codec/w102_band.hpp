// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <span>

namespace zxw102 {
// W273 concatenates the self-delimiting Z8MP tiles from left to right.
void decode_band(std::span<const uint8_t> bytes, unsigned width, unsigned rows, std::span<uint8_t> pixels);
}


namespace zxw102 {
void decode_tile(std::span<const uint8_t>, unsigned, unsigned, std::span<uint8_t>);
}

namespace zxw102 {
void decode_roi(std::span<const uint8_t> bytes,unsigned width,unsigned height,
                unsigned x0,unsigned y0,unsigned x1,unsigned y1,uint8_t* dst,size_t stride);
void med_rows(uint8_t* band,unsigned stride,unsigned x_end,unsigned y_end);
void rgb_avx2(const uint8_t* green,const uint8_t* red_delta,const uint8_t* blue_delta,
              uint8_t* dst,unsigned count);
}
