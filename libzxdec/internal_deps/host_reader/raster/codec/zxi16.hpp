// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace zx16 {

using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
inline constexpr std::array<Byte, 8> magic{'Z','X','I','2','7','S','\r','\n'};
inline constexpr size_t file_limit = size_t{1} << 30;
inline constexpr unsigned photoshop_white = 32768;

enum class Effort : std::uint8_t { fast, compact };

struct DecodeScratch {
    std::unique_ptr<Byte[]> storage;
    size_t capacity = 0;
    struct ZstdDeleter { void operator()(void*) const noexcept; };
    std::unique_ptr<void, ZstdDeleter> dctx;
};

void validate_geometry(unsigned width, unsigned height, unsigned channels);
void decode_stripe(std::span<const Byte>, std::span<uint16_t>, unsigned, unsigned,
                   unsigned, Byte, DecodeScratch* = nullptr);
#ifdef ZXI_X86
void from_residuals_avx2(const Byte* residuals, uint16_t* samples,
                         unsigned width, unsigned rows, unsigned channels);
#endif
}
