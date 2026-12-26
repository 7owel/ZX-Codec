// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "bit_ops.hpp"
#include <bit>
#include <cstdint>
#include <limits>

namespace zx_half {
static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == 4);

inline float to_float(uint16_t value) {
    const uint32_t sign = uint32_t(value & 0x8000) << 16;
    const unsigned exponent = (value >> 10) & 31;
    const uint32_t fraction = value & 0x3ff;
    if (exponent == 31) {
        return std::bit_cast<float>(sign | 0x7f800000u | (fraction << 13) | (fraction ? 0x400000u : 0));
    }
    if (exponent) {
        return std::bit_cast<float>(sign | ((exponent + 112u) << 23) | (fraction << 13));
    }
    if (!fraction) return std::bit_cast<float>(sign);
    const unsigned shift = zx_bits::countl_zero(fraction) - 21;
    return std::bit_cast<float>(sign | ((113u - shift) << 23) | (((fraction << shift) & 0x3ff) << 13));
}

inline uint16_t from_float(float value) {
    const uint32_t bits = std::bit_cast<uint32_t>(value);
    const uint16_t sign = uint16_t((bits >> 16) & 0x8000);
    const int exponent = int((bits >> 23) & 255);
    const uint32_t fraction = bits & 0x7fffff;
    if (exponent == 255 && fraction) return 0x7e00;
    if (exponent > 142) return sign | 0x7c00;
    if (exponent < 102) return sign;

    const unsigned shift = exponent >= 113 ? 13u : unsigned(126 - exponent);
    const uint32_t significand = 0x800000 | fraction;
    const uint32_t retained = significand >> shift;
    const uint32_t midpoint = 1u << (shift - 1);
    const uint32_t rounded = (significand + midpoint - 1 + (retained & 1)) >> shift;
    const uint32_t offset = exponent >= 113 ? uint32_t(exponent - 113) << 10 : 0;
    return uint16_t(sign | (offset + rounded));
}
}
