#pragma once

#include "zxi_strip.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>

namespace zxi_strip::detail {

inline constexpr std::uint32_t max_dimension = 300000;
inline constexpr std::uint64_t max_stripe_bytes = std::uint64_t{1} << 30;

inline std::size_t multiply(std::size_t a, std::size_t b) {
    if (b && a > std::numeric_limits<std::size_t>::max() / b) {
        throw std::runtime_error("Image size exceeds address space");
    }
    return a * b;
}

inline void validate_layout(const Image& image) {
    if (!image.width || !image.height || image.width > max_dimension || image.height > max_dimension ||
        (image.channels != 3 && image.channels != 4) ||
        (image.depth != 8 && image.depth != 10 && image.depth != 16) ||
        image.alpha > 2 || (image.channels == 3 && image.alpha != 0)) {
        throw std::runtime_error("Invalid RGB(A) image layout");
    }
}

inline std::size_t pixel_bytes(const Image& image) {
    return image.channels * (image.depth == 8 ? 1u : 2u);
}

inline void check_stripe_bounds(const Image& image, std::uint32_t rows) {
    if (!rows || rows > image.height) {
        throw std::runtime_error("Invalid ZXI stripe row count");
    }
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(image.width) * static_cast<std::uint64_t>(rows) * pixel_bytes(image);
    if (bytes > max_stripe_bytes) {
        throw std::runtime_error("ZXI uncompressed stripe exceeds 1 GiB specification limit");
    }
}

inline std::size_t row_bytes(const Image& image) {
    return multiply(image.width, pixel_bytes(image));
}

inline Region check_region(const Image& image, Region region) {
    if (!region.x && !region.y && !region.width && !region.height) {
        return {0, 0, image.width, image.height};
    }
    if (!region.width || !region.height || region.x >= image.width || region.y >= image.height ||
        region.width > image.width - region.x || region.height > image.height - region.y) {
        throw std::runtime_error("Region exceeds image bounds");
    }
    return region;
}

inline void put_le(std::uint8_t* out, std::uint64_t value, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        out[i] = static_cast<std::uint8_t>(value >> (i * 8));
    }
}

inline std::uint64_t get_le(const std::uint8_t* in, unsigned count) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < count; ++i) {
        value |= static_cast<std::uint64_t>(in[i]) << (i * 8);
    }
    return value;
}

}
