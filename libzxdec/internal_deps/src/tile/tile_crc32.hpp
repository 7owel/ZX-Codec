// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace zx_tile_crc32 {
inline constexpr auto table = [] {
    std::array<std::array<uint32_t, 256>, 8> slices{};
    for (uint32_t i = 0; i < slices[0].size(); ++i) {
        uint32_t crc = i;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
        slices[0][i] = crc;
    }
    for (std::size_t slice = 1; slice < slices.size(); ++slice) {
        for (std::size_t i = 0; i < slices[slice].size(); ++i) {
            const uint32_t crc = slices[slice - 1][i];
            slices[slice][i] = (crc >> 8) ^ slices[0][crc & 255];
        }
    }
    return slices;
}();

inline uint32_t slice8(uint32_t state, const uint8_t* bytes, std::size_t size) {
    while (size >= 8) {
        uint64_t word = 0;
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(&word, bytes, sizeof word);
        } else {
            for (unsigned i = 0; i < 8; ++i) word |= uint64_t(bytes[i]) << (8 * i);
        }
        word ^= state;
        state = table[7][word & 255] ^ table[6][(word >> 8) & 255] ^
                table[5][(word >> 16) & 255] ^ table[4][(word >> 24) & 255] ^
                table[3][(word >> 32) & 255] ^ table[2][(word >> 40) & 255] ^
                table[1][(word >> 48) & 255] ^ table[0][word >> 56];
        bytes += 8;
        size -= 8;
    }
    for (std::size_t i = 0; i < size; ++i)
        state = (state >> 8) ^ table[0][(state ^ bytes[i]) & 255];
    return state;
}
}
