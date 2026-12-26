// SPDX-License-Identifier: Apache-2.0
#pragma once
// Compile-time public decoding profile for libzxdec (Apache-2.0).
// Fixed compile-time whitelist of documented public formats and modes;
// no runtime environment overrides. Excludes non-public legacy grouped modes
// (ZXIL 20/21/22, ZXRAW 0/9/12), ZXIL v2.3 extensions (24..31, 37, 38, 40..44, 46..50),
// ZXRAW partial sub-rectangle crop, and non-public ZXV3D layouts (kind 0, 5..7).

namespace zxdec_profile {

inline constexpr bool zxil_mode_allowed(unsigned mode) noexcept {
    return mode <= 2u || (mode >= 8u && mode <= 11u) || mode == 16u ||
           (mode >= 32u && mode <= 36u) || mode == 45u;
}

inline constexpr bool read_allowed(unsigned mode) noexcept {
    return zxil_mode_allowed(mode);
}

inline constexpr char strict_read_error[] =
    "ZXIL tile mode is not supported in the libzxdec public whitelist";

inline constexpr bool raw_read_allowed() noexcept { return true; }

inline constexpr char raw_read_error[] =
    "ZXRAW decoding disabled";

inline constexpr bool raw_mode_read_allowed(unsigned mode) noexcept {
    return mode != 0u && mode != 9u && mode != 12u;
}

inline constexpr char raw_mode_error[] =
    "ZXRAW strip mode 0/9/12 is not supported in libzxdec";

inline constexpr bool raw_crop_allowed() noexcept { return false; }

inline constexpr char raw_crop_error[] =
    "ZXRAW partial sub-rectangle crop is not supported in libzxdec";

inline constexpr bool zxv3d_kind_read_allowed(unsigned kind) noexcept {
    return kind >= 1u && kind <= 4u;
}

} // namespace zxdec_profile
