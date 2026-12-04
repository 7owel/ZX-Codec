#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace zxi_strip {

enum class Simd { automatic, scalar, avx2, avx512 };

struct Image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint8_t channels = 0;
    std::uint8_t depth = 0;
    // TIFF ExtraSamples value: 0 unspecified, 1 associated, 2 unassociated.
    std::uint8_t alpha = 0;
    std::vector<std::uint8_t> icc;
    // Interleaved RGB(A), using bytes at depth 8 and little-endian words otherwise.
    std::vector<std::uint8_t> pixels;
};

struct Region {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct Options {
    unsigned threads = 0;
    Simd simd = Simd::automatic;
    std::uint32_t strip_rows = 0; // Automatic. Set a positive value for fixed strip height.
};

struct ReadStats {
    std::uint64_t bytes = 0;
    std::uint32_t stripes = 0;
    std::uint32_t total_stripes = 0;
};

Simd resolved_simd(Simd requested = Simd::automatic);
void save(const std::filesystem::path& path, const Image& image, const Options& options = {});
Image open(const std::filesystem::path& path, const Options& options = {},
           Region region = {}, ReadStats* stats = nullptr);

}
