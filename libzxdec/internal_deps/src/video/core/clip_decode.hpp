// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_decode.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <istream>
#include <limits>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace zxv1::clip {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using zxv1::Plane;

constexpr std::array<uint8_t, 8> signature{'Z', 'X', 'V', '1', 'I', 'N', 'T', 0};
constexpr size_t header_bytes = 256;
constexpr size_t entry_bytes = 32;
constexpr size_t field_bytes = 24;
constexpr size_t field_offset = 56;
constexpr uint64_t max_offset = uint64_t{std::numeric_limits<std::streamoff>::max()};
constexpr uint64_t prefetch_bytes = uint64_t{256} << 20;
constexpr std::array fields{"pix_fmt", "color_range", "color_primaries", "color_transfer",
                            "color_space", "chroma_location", "alpha_mode"};

inline void require(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

template<class T>
T number(std::string_view value) {
    T result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    require(error == std::errc{} && end == value.data() + value.size(), "invalid integer");
    return result;
}

inline bool valid_token(std::string_view token) {
    return !token.empty() && token.size() < field_bytes &&
           std::all_of(token.begin(), token.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
           });
}

struct Metadata {
    uint32_t width{}, height{}, time_num{}, time_den{};
    std::array<std::string, fields.size()> tags;
    std::vector<Plane> planes;
    unsigned bits{};
    uint64_t frame_bytes{};

    void describe_layout() {
        require(width && height && width <= 16384 && height <= 16384, "invalid frame dimensions");
        require(time_num && time_den, "invalid time base");
        for (const auto& tag : tags) require(valid_token(tag), "invalid metadata token");
        auto format = std::string_view(tags[0]);
        bits = 8;
        if (format.ends_with("10le") || format.ends_with("12le") || format.ends_with("16le")) {
            bits = number<unsigned>(format.substr(format.size() - 4, 2));
            format.remove_suffix(4);
        }

        bool alpha = false;
        planes = {{width, height}};
        if (format == "gbrp" || format == "gbrap") {
            alpha = format == "gbrap";
            planes.insert(planes.end(), 2, Plane{width, height, true});
        } else if (format != "gray") {
            require(format.starts_with("yuv") && format.ends_with("p"), "unsupported pixel format");
            format.remove_prefix(3);
            format.remove_suffix(1);
            alpha = format.starts_with("a");
            if (alpha) format.remove_prefix(1);
            require(format == "420" || format == "422" || format == "444", "unsupported chroma sampling");
            const uint32_t chroma_width = format == "444" ? width : (width + 1) / 2;
            const uint32_t chroma_height = format == "420" ? (height + 1) / 2 : height;
            planes.insert(planes.end(), 2, Plane{chroma_width, chroma_height});
        }
        if (alpha) {
            require(tags[6] == "straight" || tags[6] == "premultiplied" || tags[6] == "unknown",
                    "alpha format requires straight, premultiplied or unknown alpha mode");
            planes.push_back({width, height});
        } else {
            require(tags[6] == "none" || tags[6] == "unknown", "alpha mode requires an alpha plane");
        }
        frame_bytes = 0;
        for (const auto plane : planes) frame_bytes += uint64_t{plane.width} * plane.height * (bits == 8 ? 1 : 2);
        require(frame_bytes <= (uint64_t{1} << 30), "frame exceeds 1 GiB");
    }
};

struct Time {
    int64_t pts{}, duration{};
};

struct Entry {
    uint64_t offset{}, size{};
    Time time;
};

inline void read_exact(std::istream& file, std::span<uint8_t> bytes) {
    require(bool(file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))),
            "could not read complete data");
}

template<class T>
T get(std::span<const uint8_t> data, size_t offset) {
    static_assert(std::is_unsigned_v<T>);
    T value = 0;
    if constexpr (std::endian::native == std::endian::little)
        std::memcpy(&value, data.data()+offset, sizeof(value));
    else
        for (size_t i = 0; i < sizeof(T); ++i) value |= T{data[offset + i]} << (8 * i);
    return value;
}

inline bool zeros(std::span<const uint8_t> data) {
    return std::all_of(data.begin(), data.end(), [](uint8_t x) { return x == 0; });
}

inline uint64_t payload_offset(uint64_t count) {
    require(count && count <= (max_offset - header_bytes) / entry_bytes, "invalid frame count");
    return header_bytes + entry_bytes * count;
}

}
