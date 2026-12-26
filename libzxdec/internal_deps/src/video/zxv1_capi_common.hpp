// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "clip_decode.hpp"
#include "../../include/zxv1_capi.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>

#if !defined(_WIN32)
#define ZXV1_CAPI_INTERNAL __attribute__((visibility("hidden")))
#else
#define ZXV1_CAPI_INTERNAL
#endif

namespace zxv1::capi_detail {

ZXV1_CAPI_INTERNAL void set_last_error(const char* message) noexcept;

struct Failure {
    zxv1_status code;
    const char* message;
};

inline void check(bool ok, zxv1_status code, const char* message) {
    if (!ok) throw Failure{code, message};
}

inline void arg(bool ok, const char* message) {
    check(ok, ZXV1_INVALID_ARGUMENT, message);
}

inline zxv1_status error(zxv1_status code, const char* message) noexcept {
    set_last_error(message);
    return code;
}

template<class F>
zxv1_status protect(zxv1_status fallback, F f) noexcept {
    try {
        f();
        set_last_error("");
        return ZXV1_OK;
    } catch (const Failure& e) {
        return error(e.code, e.message);
    } catch (const std::bad_alloc&) {
        return error(ZXV1_OUT_OF_MEMORY, "allocation failed");
    } catch (const std::invalid_argument& e) {
        return error(ZXV1_INVALID_ARGUMENT, e.what());
    } catch (const std::domain_error& e) {
        return error(ZXV1_BAD_DATA, e.what());
    } catch (const std::filesystem::filesystem_error& e) {
        return error(ZXV1_IO_ERROR, e.what());
    } catch (const zxv1::UnsupportedError& e) {
        return error(ZXV1_UNSUPPORTED, e.what());
    } catch (const std::runtime_error& e) {
        return error(fallback, e.what());
    } catch (const std::exception& e) {
        return error(ZXV1_INTERNAL_ERROR, e.what());
    } catch (...) {
        return error(ZXV1_INTERNAL_ERROR, "unknown internal error");
    }
}

template<size_t N>
std::string token(const char (&s)[N]) {
    const auto end = std::find(s, s + N, '\0');
    arg(end != s + N, "unterminated metadata field");
    return std::string(s, end);
}

template<size_t N>
void copy_string(char (&dst)[N], const std::string& s) {
    std::memcpy(dst, s.c_str(), s.size() + 1);
}

inline constexpr auto tag_members = std::array{
    &zxv1_video::pix_fmt, &zxv1_video::color_range,
    &zxv1_video::color_primaries, &zxv1_video::color_transfer, &zxv1_video::color_space,
    &zxv1_video::chroma_location, &zxv1_video::alpha_mode};

inline clip::Metadata layout(const zxv1_video* v) {
    arg(v, "missing video description");
    clip::Metadata m{};
    m.width = v->width;
    m.height = v->height;
    m.time_num = v->time_num;
    m.time_den = v->time_den;
    for (size_t i = 0; i < tag_members.size(); ++i) m.tags[i] = token(v->*tag_members[i]);
    try {
        m.describe_layout();
    } catch (const std::runtime_error& e) {
        throw std::invalid_argument(e.what());
    }
    return m;
}

inline void check_raw(const clip::Metadata& m, const void* raw) {
    arg(raw && (m.bits == 8 || reinterpret_cast<uintptr_t>(raw) % alignof(uint16_t) == 0),
        "missing or misaligned pixel buffer");
}

inline std::filesystem::path utf8_path(const char* s) {
    arg(s && *s, "missing UTF-8 file path");
    return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(s)));
}

} // namespace zxv1::capi_detail
