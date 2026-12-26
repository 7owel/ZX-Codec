// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

namespace zxv1::mov_contract {

// FourCC values (big-endian integer representation used by QuickTime / Resolve IOPlugin)
constexpr uint32_t fourcc_u32(char a, char b, char c, char d) noexcept {
    return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) |
           (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
}

inline constexpr uint32_t kFourCC_ZXV1 = fourcc_u32('z', 'x', 'v', '1');
inline constexpr uint32_t kFourCC_ZXVA = fourcc_u32('z', 'x', 'v', 'a');
inline constexpr uint32_t kCookieType_ZXVC = fourcc_u32('z', 'x', 'v', 'C');

// 16-byte self-describing packet prefix ("ZXR1") carried inside QuickTime .mov samples
// and between Resolve Encoder::DoProcess -> Container::write / Decoder::DoProcess.
// Backward-compatible with V038:
//   [0..3]  magic = "ZXR1"
//   [4..7]  width  (uint32 LE)
//   [8..11] height (uint32 LE)
//   [12]    layout_code (V038 wrote uint32 LE clrRGB=1 or clrRGBA=3, leaving [13..15]=0)
//   [13]    bits_per_component (0 => legacy 16-bit; otherwise 8, 10, 12, or 16)
//   [14]    flags:
//             bit 0   : full_range (1 = pc/full, 0 = tv/limited; legacy [13]==0 && layout in {1,3} => full_range=1)
//             bit 1..2: alpha_mode (0 = unknown/none, 1 = straight, 2 = premultiplied)
//             bit 3..5: matrix_code (0 = gbr/bt709, 1 = bt2020nc, 2 = smpte170m, 3 = bt470bg)
//   [15]    version_ext (0 for v1/v2 backward compatibility)
inline constexpr size_t kPacketHeaderBytes = 16;
inline constexpr std::array<uint8_t, 4> kPacketMagic{'Z', 'X', 'R', '1'};
inline constexpr std::array<uint8_t, 4> kCookieMagic{'Z', 'X', 'V', 'C'};

enum class LayoutCode : uint8_t {
    unknown  = 0,
    gbrp     = 1,   // matches IOPlugin::clrRGB  (1) in V038 LE byte 12
    gbrap    = 3,   // matches IOPlugin::clrRGBA (3) in V038 LE byte 12
    yuv420p  = 10,
    yuv422p  = 11,
    yuv444p  = 12,
    yuva444p = 13,
};

enum class AlphaMode : uint8_t {
    unknown_or_none = 0,
    straight        = 1,
    premultiplied   = 2,
};

enum class MatrixCode : uint8_t {
    gbr_or_bt709 = 0,
    bt2020nc     = 1,
    smpte170m    = 2,
    bt470bg      = 3,
};

struct PacketHeader {
    uint32_t width{};
    uint32_t height{};
    LayoutCode layout{LayoutCode::gbrp};
    uint8_t bits{16};
    bool full_range{true};
    AlphaMode alpha_mode{AlphaMode::unknown_or_none};
    MatrixCode matrix{MatrixCode::gbr_or_bt709};

    bool has_alpha() const noexcept {
        return layout == LayoutCode::gbrap || layout == LayoutCode::yuva444p;
    }
    bool is_yuv() const noexcept {
        return layout == LayoutCode::yuv420p || layout == LayoutCode::yuv422p ||
               layout == LayoutCode::yuv444p || layout == LayoutCode::yuva444p;
    }
    bool operator==(const PacketHeader&) const noexcept = default;
};

inline uint32_t get_u32_le(const uint8_t* src) noexcept {
    return uint32_t(src[0]) | (uint32_t(src[1]) << 8) |
           (uint32_t(src[2]) << 16) | (uint32_t(src[3]) << 24);
}

inline bool has_packet_header(std::span<const uint8_t> bytes) noexcept {
    return bytes.size() > kPacketHeaderBytes &&
           std::memcmp(bytes.data(), kPacketMagic.data(), 4) == 0;
}

inline bool parse_header_fields(std::span<const uint8_t> bytes, const std::array<uint8_t, 4>& expected_magic, PacketHeader& out) noexcept {
    if (bytes.size() < kPacketHeaderBytes || std::memcmp(bytes.data(), expected_magic.data(), 4) != 0)
        return false;
    out.width = get_u32_le(bytes.data() + 4);
    out.height = get_u32_le(bytes.data() + 8);
    const uint8_t raw_layout = bytes[12];
    switch (raw_layout) {
    case 1:  out.layout = LayoutCode::gbrp; break;
    case 3:  out.layout = LayoutCode::gbrap; break;
    case 10: out.layout = LayoutCode::yuv420p; break;
    case 11: out.layout = LayoutCode::yuv422p; break;
    case 12: out.layout = LayoutCode::yuv444p; break;
    case 13: out.layout = LayoutCode::yuva444p; break;
    default: return false;
    }
    if (out.width == 0 || out.height == 0 || out.width > 16384 || out.height > 16384) return false;
    if (bytes[13] == 0) {
        // Legacy V038 ZXR1 header: bytes[12..15] was uint32_t clrRGB(1) or clrRGBA(3), 16-bit full-range.
        if (bytes[14] != 0 || bytes[15] != 0) return false;
        out.bits = 16;
        out.full_range = true;
        out.alpha_mode = out.has_alpha() ? AlphaMode::straight : AlphaMode::unknown_or_none;
        out.matrix = MatrixCode::gbr_or_bt709;
        return true;
    }
    out.bits = bytes[13];
    if (out.bits != 8 && out.bits != 10 && out.bits != 12 && out.bits != 16) return false;
    const uint8_t flags = bytes[14];
    out.full_range = (flags & 1u) != 0;
    const uint8_t am = (flags >> 1) & 0x3u;
    if (am > 2u) return false;
    out.alpha_mode = static_cast<AlphaMode>(am);
    const uint8_t mc = (flags >> 3) & 0x7u;
    out.matrix = mc <= 3u ? static_cast<MatrixCode>(mc) : MatrixCode::gbr_or_bt709;
    return true;
}

inline bool parse_header(std::span<const uint8_t> bytes, PacketHeader& out) noexcept {
    return has_packet_header(bytes) && parse_header_fields(bytes, kPacketMagic, out);
}

// 16-byte stream-level cookie ("ZXVC") optionally stored in QuickTime stsd extension ('zxvC')
// and passed via pIOPropMagicCookie / pIOPropMagicCookieType.
inline bool parse_cookie(std::span<const uint8_t> bytes, PacketHeader& out) noexcept {
    return parse_header_fields(bytes, kCookieMagic, out);
}

inline std::string pix_fmt_name(LayoutCode layout, uint8_t bits) {
    std::string base;
    switch (layout) {
    case LayoutCode::gbrp:     base = "gbrp"; break;
    case LayoutCode::gbrap:    base = "gbrap"; break;
    case LayoutCode::yuv420p:  base = "yuv420p"; break;
    case LayoutCode::yuv422p:  base = "yuv422p"; break;
    case LayoutCode::yuv444p:  base = "yuv444p"; break;
    case LayoutCode::yuva444p: base = "yuva444p"; break;
    default: return {};
    }
    if (bits > 8) base += std::to_string(bits) + "le";
    return base;
}

inline LayoutCode layout_from_pix_fmt(std::string_view fmt, uint8_t& bits_out) noexcept {
    bits_out = 8;
    if (fmt.ends_with("10le")) { bits_out = 10; fmt.remove_suffix(4); }
    else if (fmt.ends_with("12le")) { bits_out = 12; fmt.remove_suffix(4); }
    else if (fmt.ends_with("16le")) { bits_out = 16; fmt.remove_suffix(4); }
    if (fmt == "gbrp") return LayoutCode::gbrp;
    if (fmt == "gbrap") return LayoutCode::gbrap;
    if (fmt == "yuv420p") return LayoutCode::yuv420p;
    if (fmt == "yuv422p") return LayoutCode::yuv422p;
    if (fmt == "yuv444p") return LayoutCode::yuv444p;
    if (fmt == "yuva444p") return LayoutCode::yuva444p;
    return LayoutCode::unknown;
}

} // namespace zxv1::mov_contract
