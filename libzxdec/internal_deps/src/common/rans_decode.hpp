// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <bit>

namespace zx_rans {

inline uint16_t load_u16_le(const uint8_t* p) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
        uint16_t v;
        std::memcpy(&v, p, 2);
        return v;
    } else {
        return uint16_t(uint32_t(p[0]) | (uint32_t(p[1]) << 8));
    }
}

inline uint32_t load_u32_le(const uint8_t* p) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return v;
    } else {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    }
}

inline uint64_t load_u64_le(const uint8_t* p) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
        uint64_t v;
        std::memcpy(&v, p, 8);
        return v;
    } else {
        uint64_t v = 0;
        for (unsigned i = 0; i < 8; ++i) v |= uint64_t(p[i]) << (8u * i);
        return v;
    }
}

// Family A: 16-bit Word-Refill 4-way Interleaved rANS decode primitives (Lower = 1u << 16)
inline constexpr uint32_t kWordLower = 1u << 16;

// Build ScaleBits=10 packed 32-bit decode LUT entry: code:8 | (rank:10 << 8) | (freq:14 << 18).
inline void build_lut_u32_s10(uint32_t* dst, uint32_t code, uint32_t freq) noexcept {
    const uint32_t hi = code | (freq << 18);
    for (uint32_t k = 0; k < freq; ++k) {
        dst[k] = hi | (k << 8);
    }
}

inline constexpr uint32_t step_lut_u32_s10(uint32_t entry, uint32_t state) noexcept {
    return (entry >> 18) * (state >> 10) + ((entry >> 8) & 1023u);
}

// Single 64-bit LE load branchless 4-lane 16-bit refill (caller guarantees end - p >= 8).
inline void refill4_u16_le(uint32_t& s0, uint32_t& s1, uint32_t& s2, uint32_t& s3,
                           const uint8_t*& p) noexcept {
    const uint64_t w64 = load_u64_le(p);
    const uint32_t m0 = uint32_t(s0 < kWordLower);
    const uint32_t m1 = uint32_t(s1 < kWordLower);
    const uint32_t m2 = uint32_t(s2 < kWordLower);
    const uint32_t m3 = uint32_t(s3 < kWordLower);
    const uint32_t sh1 = m0 << 4;
    const uint32_t sh2 = (m0 + m1) << 4;
    const uint32_t sh3 = (m0 + m1 + m2) << 4;
    s0 = m0 ? ((s0 << 16) | uint16_t(w64)) : s0;
    s1 = m1 ? ((s1 << 16) | uint16_t(w64 >> sh1)) : s1;
    s2 = m2 ? ((s2 << 16) | uint16_t(w64 >> sh2)) : s2;
    s3 = m3 ? ((s3 << 16) | uint16_t(w64 >> sh3)) : s3;
    p += size_t(m0 + m1 + m2 + m3) * 2u;
}

// Immediate-shift + cmov per-lane 16-bit LE refill (zero variable CL-shifts, caller guarantees end - p >= 2 per lane).
inline void refill_u16_lane_fast(uint32_t& state, const uint8_t*& p) noexcept {
    const uint32_t word = load_u16_le(p);
    const uint32_t take = uint32_t(state < kWordLower);
    state = take ? ((state << 16) | word) : state;
    p += size_t(take) << 1;
}

inline bool refill_u16_checked(uint32_t& state, const uint8_t*& p, const uint8_t* end) noexcept {
    if (state >= kWordLower) return true;
    if (end - p < 2) return false;
    state = (state << 16) | load_u16_le(p);
    p += 2;
    return true;
}

// Family B: 8-bit Byte-Refill 4-way Interleaved rANS decode primitives (Lower = 1u << 23, ScaleBits = 12)
inline constexpr uint32_t kByteScaleBits = 12;
inline constexpr uint32_t kByteScale = 1u << kByteScaleBits;
inline constexpr uint32_t kByteLower = 1u << 23;

// Build ScaleBits=12 packed 32-bit byte-rANS decode LUT entry: sym:8 | (rank:12 << 8) | ((freq - 1):12 << 20).
inline void build_byte_lut12(uint32_t* dst, uint32_t sym, uint32_t freq) noexcept {
    const uint32_t hi = sym | ((freq - 1u) << 20);
    for (uint32_t k = 0; k < freq; ++k) {
        dst[k] = hi | (k << 8);
    }
}

inline constexpr uint32_t step_byte_lut12(uint32_t entry, uint32_t state) noexcept {
    return ((entry >> 20) + 1u) * (state >> 12) + ((entry >> 8) & 4095u);
}

// Fast immediate-shift + cmov 0..2 byte refill (avoids variable CL-shifts; caller guarantees end - p >= 2 per lane).
inline uint32_t refill_u8_lane_fast(uint32_t v, const uint8_t*& p) noexcept {
    const uint32_t small = uint32_t(v < kByteLower);
    const uint32_t fed = (v << 8) | *p;
    p += small;
    v = small ? fed : v;
    if (v < kByteLower) v = (v << 8) | *p++;
    return v;
}

// 4-lane fast 0..2 byte refill (caller guarantees end - p >= 8).
inline void refill4_u8_fast(uint32_t& s0, uint32_t& s1, uint32_t& s2, uint32_t& s3,
                            const uint8_t*& p) noexcept {
    s0 = refill_u8_lane_fast(s0, p);
    s1 = refill_u8_lane_fast(s1, p);
    s2 = refill_u8_lane_fast(s2, p);
    s3 = refill_u8_lane_fast(s3, p);
}

inline bool refill_u8_checked(uint32_t& state, const uint8_t*& p, const uint8_t* end) noexcept {
    while (state < kByteLower) {
        if (p >= end) return false;
        state = (state << 8) | *p++;
    }
    return true;
}

} // namespace zx_rans
