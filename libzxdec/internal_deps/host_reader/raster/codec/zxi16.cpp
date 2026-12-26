// SPDX-License-Identifier: Apache-2.0
#include "zxi16.hpp"
#include "highdepth/highdepth.hpp"
#include "tight/tight.hpp"
#include "zstd.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace zx16 {
namespace {

constexpr Byte extended_container = 2;
constexpr Byte literal = 0, zstd_residual = 2;
constexpr std::array<unsigned, 4> channel_order{1, 0, 2, 3};

void require(bool valid, const char* error) {
    if (!valid) throw std::runtime_error(error);
}

void from_residuals(std::span<const Byte> residuals, std::span<uint16_t> samples,
                    unsigned width, unsigned rows, unsigned channels) {
    const size_t count = size_t(width) * rows;
    std::vector<uint16_t> north(width);
    for (unsigned p = 0; p < channels; ++p) {
        const auto channel = channels == 1 ? 0 : channel_order[p];
        const bool diff = channels != 1 && (channel == 0 || channel == 2);
        const Byte* low = residuals.data() + 2 * count * p;
        const Byte* high = low + count;
        std::fill(north.begin(), north.end(), uint16_t{0});
        size_t i = 0;
        for (unsigned y = 0; y < rows; ++y) {
            for (unsigned x = 0; x < width; ++x, ++i) {
                const auto folded = unsigned(low[i]) | (unsigned(high[i]) << 8);
                const auto delta = (folded >> 1) ^ (0u - (folded & 1));
                const auto value = uint16_t(north[x] + delta);
                north[x] = value;
                auto* pixel = samples.data() + i * channels;
                pixel[channel] = uint16_t(value + (diff ? pixel[1] : 0));
            }
        }
    }
}

void decode_inner(std::span<const Byte> stripe, std::span<uint16_t> output,
                   unsigned width, unsigned rows, unsigned channels, Byte depth, Byte mode) {
    require(!stripe.empty(), "Empty ZXI16 stripe.");
    if (stripe.front() == zstd_residual) {
        require(mode == extended_container, "Unsupported ZXI16 stripe method.");
        const auto frame = stripe.subspan(1);
        const auto size = output.size_bytes();
        require(ZSTD_getFrameContentSize(frame.data(), frame.size()) == size &&
                ZSTD_findFrameCompressedSize(frame.data(), frame.size()) == frame.size(),
                "Invalid ZXI16 Zstandard payload.");
        Bytes residuals(size);
        require(ZSTD_decompress(residuals.data(), size, frame.data(), frame.size()) == size,
                "ZXI16 Zstandard decoding failed.");
        from_residuals(residuals, output, width, rows, channels);
    } else if (channels == 1) {
        require(stripe.front() == literal && stripe.size()-1 == output.size_bytes(),
                "Invalid grayscale literal stripe.");
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(output.data(),stripe.data()+1,output.size_bytes());
        } else {
            for (size_t i=0; i<output.size(); ++i)
                output[i] = uint16_t(stripe[1+2*i] | (unsigned(stripe[2+2*i])<<8));
        }
    } else {
        const auto pixels = w271::highdepth::decode(stripe, width, rows, static_cast<uint8_t>(channels), depth);
        std::copy(pixels.begin(), pixels.end(), output.begin());
    }
}

}

void validate_geometry(unsigned width, unsigned height, unsigned channels) {
    require(width && height && width <= 300000 && height <= 300000 &&
            (channels == 1 || channels == 3 || channels == 4) && uint64_t(width)*height*channels*2 <= file_limit,
            "Unsupported ZXI16 stripe geometry.");
}

void decode_stripe(std::span<const Byte> stripe, std::span<uint16_t> output,
                   unsigned width, unsigned rows, unsigned channels, Byte mode) {
    decode_inner(stripe, output, width, rows, channels, 16, mode);
}
}
