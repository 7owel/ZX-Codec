// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include "zxdec_internal.hpp"
#include "caller_state.hpp"
#include "zx_simd_runtime.h"

#include "raster/internal.hpp"
#include "raster/layers.hpp"
#include "zxil_v2.h"
#include "zxv1_capi.h"
#include "zxdec_video_mem.hpp"
#include "hdr_decode.hpp"
#include "raw_decode.hpp"
#include "volume_decode.hpp"
#include "public_profile.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <type_traits>
#ifndef _WIN32
#  include <cerrno>
#  include <fcntl.h>
#  include <unistd.h>
#endif
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

extern "C" {
int zxil_open_source(uint64_t length, void* context,
                     int (*read)(void*, uint64_t, void*, size_t), zxil_reader** out);
int zxil_get_edit_tree(zxil_reader* r, const void** data, size_t* n);
int zxil_crop_desktop(zxil_reader* r, uint32_t i, uint32_t l,
                      uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                      void* dst, size_t bytes, size_t stride, uint32_t threads,
                      int (*cancel)(void*), void* context);
}

namespace {

zx_state::ErrorBuffer<512, struct ZxdecErrors> g_last_error;

using zxdec_internal::StatusError;
using zxdec_internal::require;
using zxdec_internal::resolve_threads;
using zxdec_internal::mul_checked;
using zxdec_internal::add_checked;
using zxdec_internal::mul_add_checked;
using zxdec_internal::mul_checked_u64;
using zxdec_internal::checked_size_t;

template <class Fn>
zxdec_status guard(Fn&& fn) noexcept {
    g_last_error.set("");
    try {
        // Header and type checks can reject a request without constructing
        // an exception or allocating per-caller diagnostic storage.
        if constexpr (std::is_void_v<decltype(fn())>) {
            fn();
            return ZXDEC_OK;
        } else {
            return fn();
        }
    } catch (const StatusError& e) {
        g_last_error.set(e.what());
        return e.code;
    } catch (const zxi::Error& e) {
        g_last_error.set(e.what());
        switch (e.status) {
        case ZXI_INVALID_ARGUMENT: return ZXDEC_ERR_INVALID_ARGUMENT;
        case ZXI_UNSUPPORTED: return ZXDEC_ERR_UNSUPPORTED;
        case ZXI_CORRUPT: return ZXDEC_ERR_CORRUPT;
        case ZXI_IO_ERROR: return ZXDEC_ERR_IO;
        case ZXI_OUT_OF_MEMORY: return ZXDEC_ERR_OUT_OF_MEMORY;
        case ZXI_BUFFER_TOO_SMALL: return ZXDEC_ERR_BUFFER_TOO_SMALL;
        case ZXI_NOT_FOUND: return ZXDEC_ERR_NOT_FOUND;
        default: return ZXDEC_ERR_INTERNAL;
        }
    } catch (const std::bad_alloc&) {
        g_last_error.set("out of memory");
        return ZXDEC_ERR_OUT_OF_MEMORY;
    } catch (const zxv1::UnsupportedError& e) {
        g_last_error.set(e.what());
        return ZXDEC_ERR_UNSUPPORTED;
    } catch (const std::exception& e) {
        g_last_error.set(e.what());
        return ZXDEC_ERR_CORRUPT;
    } catch (...) {
        g_last_error.set("unknown internal decoder error");
        return ZXDEC_ERR_INTERNAL;
    }
}

zxdec_status map_zxv1_status(zxv1_status st) noexcept {
    switch (st) {
    case ZXV1_OK: return ZXDEC_OK;
    case ZXV1_INVALID_ARGUMENT: return ZXDEC_ERR_INVALID_ARGUMENT;
    case ZXV1_BAD_DATA: return ZXDEC_ERR_CORRUPT;
    case ZXV1_IO_ERROR: return ZXDEC_ERR_IO;
    case ZXV1_OUT_OF_MEMORY: return ZXDEC_ERR_OUT_OF_MEMORY;
    case ZXV1_BUFFER_TOO_SMALL: return ZXDEC_ERR_BUFFER_TOO_SMALL;
    case ZXV1_UNSUPPORTED: return ZXDEC_ERR_UNSUPPORTED;
    default: return ZXDEC_ERR_INTERNAL;
    }
}

void check_zxv1(zxv1_status st) {
    if (st != ZXV1_OK) throw StatusError(map_zxv1_status(st), zxv1_last_error());
}

// Preserve the decoder's status even if a diagnostic string cannot be allocated.
zxdec_status zxil_read_status(int result) noexcept {
    if (result == ZXIL_SUCCESS) return ZXDEC_OK;
    g_last_error.set(zxil_error());
    switch (result) {
    case ZXIL_READ_ERROR: return ZXDEC_ERR_IO;
    case ZXIL_OUT_OF_MEMORY: return ZXDEC_ERR_OUT_OF_MEMORY;
    case ZXIL_UNSUPPORTED_MODE: return ZXDEC_ERR_UNSUPPORTED;
    default: return ZXDEC_ERR_CORRUPT;
    }
}

void copy_str(char (&dst)[24], const std::string& src) noexcept {
    std::memset(dst, 0, sizeof(dst));
    const size_t n = std::min(src.size(), sizeof(dst) - 1);
    std::memcpy(dst, src.data(), n);
}

zxv1_video to_zxv1_video(const zxdec_video_info& in) noexcept {
    zxv1_video out{};
    out.width = in.width;
    out.height = in.height;
    out.time_num = in.time_num;
    out.time_den = in.time_den;
    std::memcpy(out.pix_fmt, in.pix_fmt, sizeof(out.pix_fmt));
    std::memcpy(out.color_range, in.color_range, sizeof(out.color_range));
    std::memcpy(out.color_primaries, in.color_primaries, sizeof(out.color_primaries));
    std::memcpy(out.color_transfer, in.color_transfer, sizeof(out.color_transfer));
    std::memcpy(out.color_space, in.color_space, sizeof(out.color_space));
    std::memcpy(out.chroma_location, in.chroma_location, sizeof(out.chroma_location));
    std::memcpy(out.alpha_mode, in.alpha_mode, sizeof(out.alpha_mode));
    return out;
}

zxdec_video_info from_zxv1_video(const zxv1_video& in) noexcept {
    zxdec_video_info out{};
    out.width = in.width;
    out.height = in.height;
    out.time_num = in.time_num;
    out.time_den = in.time_den;
    std::memcpy(out.pix_fmt, in.pix_fmt, sizeof(out.pix_fmt));
    std::memcpy(out.color_range, in.color_range, sizeof(out.color_range));
    std::memcpy(out.color_primaries, in.color_primaries, sizeof(out.color_primaries));
    std::memcpy(out.color_transfer, in.color_transfer, sizeof(out.color_transfer));
    std::memcpy(out.color_space, in.color_space, sizeof(out.color_space));
    std::memcpy(out.chroma_location, in.chroma_location, sizeof(out.chroma_location));
    std::memcpy(out.alpha_mode, in.alpha_mode, sizeof(out.alpha_mode));
    return out;
}

struct MemoryCallbackCtx {
    const uint8_t* data = nullptr;
    size_t size = 0;
};

int memory_read_cb(void* ctx, uint64_t offset, void* dst, size_t size) noexcept {
    auto* m = static_cast<const MemoryCallbackCtx*>(ctx);
    if (!m || offset > m->size || size > m->size - offset) return 1;
    if (size) std::memcpy(dst, m->data + static_cast<size_t>(offset), size);
    return 0;
}

struct UserCallbackCtx {
    uint64_t total_size = 0;
    zxdec_read_at_fn fn = nullptr;
    void* user = nullptr;
    mutable std::mutex mtx;
};

int user_read_cb(void* ctx, uint64_t offset, void* dst, size_t size) noexcept {
    auto* u = static_cast<UserCallbackCtx*>(ctx);
    if (!u || !u->fn || offset > u->total_size || size > u->total_size - offset) return 1;
    if (!size) return 0;
    std::lock_guard lock(u->mtx);
    return u->fn(u->user, offset, dst, size);
}

std::filesystem::path utf8_to_path(const char* utf8_path) {
    require(utf8_path && *utf8_path, ZXDEC_ERR_INVALID_ARGUMENT, "Empty UTF-8 file path");
    return zxi::path_from_utf8(utf8_path);
}

// The optional five-byte prefix precedes a full little-endian 32-bit tag.
// Probe on the stack before creating a path, stream, callback state or reader.
using FileProbe = std::array<uint8_t, 5 + 24>;

zxdec_status volume_type_status(const uint8_t* p, size_t n) noexcept {
    const size_t offset = (n >= 5 && std::memcmp(p, "ZXV3D", 5) == 0) ? 5u : 0u;
    if (n < offset + 24) return ZXDEC_ERR_CORRUPT;
    p += offset + 20;
    const auto tag = uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
                     (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    return zxdec_profile::zxv3d_tag_read_allowed(tag) ? ZXDEC_OK : ZXDEC_ERR_UNSUPPORTED;
}

size_t read_file_probe(const char* name, FileProbe& bytes) {
#ifdef _WIN32
    wchar_t wide[32768];
    require(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, wide, 32768) > 0,
            ZXDEC_ERR_INVALID_ARGUMENT, "Invalid UTF-8 file path");
    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(file != INVALID_HANDLE_VALUE, ZXDEC_ERR_IO, "Could not open input file");
    DWORD got = 0;
    const BOOL ok = ReadFile(file, bytes.data(), DWORD(bytes.size()), &got, nullptr);
    CloseHandle(file);
    require(ok != 0, ZXDEC_ERR_IO, "Could not read input file");
    return got;
#else
    const int fd = ::open(name, O_RDONLY | O_CLOEXEC);
    require(fd >= 0, ZXDEC_ERR_IO, "Could not open input file");
    size_t got = 0;
    while (got < bytes.size()) {
        const auto n = ::read(fd, bytes.data() + got, bytes.size() - got);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) {
            ::close(fd);
            throw StatusError(ZXDEC_ERR_IO, "Could not read input file");
        }
        if (!n) break;
        got += static_cast<size_t>(n);
    }
    ::close(fd);
    return got;
#endif
}

bool is_mov_box_magic(const uint8_t* p, size_t n) noexcept {
    if (n < 8) return false;
    static constexpr const char* kBoxes[] = {"ftyp", "moov", "mdat", "free", "wide", "skip"};
    for (const char* tag : kBoxes) {
        if (std::memcmp(p + 4, tag, 4) == 0) return true;
    }
    return false;
}

} // namespace

struct zxdec_reader {
    zxdec_format format = ZXDEC_FORMAT_UNKNOWN;

    // Backing callback states that must outlive sub-readers
    std::unique_ptr<MemoryCallbackCtx> mem_ctx;
    std::unique_ptr<UserCallbackCtx> user_ctx;

    // Format 1: ZXI
    std::unique_ptr<zxi::Raster> zxi_raster;

    // Format 2: ZXIL v1 (zxi::Layers) OR ZXIL v2/v2.2 (zxil_reader*)
    std::unique_ptr<zxi::Layers> zxil_v1;
    zxil_reader* zxil_v2 = nullptr;

    // Format 3: ZXF2 (legacy ZXF1 explicitly returns ZXDEC_ERR_UNSUPPORTED)
    std::unique_ptr<zxdec_hdr::HdrReader> hdr;

    // Format 4: ZXV1 (file-backed OR memory/callback-backed)
    zxv1_reader* video_file = nullptr;
    std::unique_ptr<zxdec_video::MemoryClipReader> video_mem;

    // Format 5: ZXRAW
    std::unique_ptr<zxdec_raw::RawReader> raw;

    // Format 6: ZXV3D public kind 1..4
    std::unique_ptr<zxdec_vol::VolumeReader> volume;

    ~zxdec_reader() {
        if (zxil_v2) zxil_close(zxil_v2);
        if (video_file) zxv1_reader_close(video_file);
    }
};

struct zxdec_video_batch {
    uint32_t workers = 1;
    zxv1_batch* native = nullptr;
    ~zxdec_video_batch() {
        if (native) zxv1_batch_free(native);
    }
};

extern "C" {

uint32_t zxdec_abi_version(void) { return ZXDEC_ABI_VERSION; }

const char* zxdec_version_string(void) { return "libzxdec 2.2.2 (C11 ABI 1)"; }

uint32_t zxdec_simd_caps(void) {
    uint32_t caps = 0;
#if defined(__x86_64__) || defined(_M_X64)
    const unsigned hw = zx_simd_detect();
    if (hw & ZX_SIMD_AVX2) caps |= ZXDEC_SIMD_AVX2;
    if (hw & ZX_SIMD_F16C) caps |= ZXDEC_SIMD_F16C;
    if (hw & ZX_SIMD_FMA) caps |= ZXDEC_SIMD_FMA;
    if (hw & ZX_SIMD_AVX512) caps |= ZXDEC_SIMD_AVX512;
    if (hw & ZX_SIMD_BMI2) caps |= ZXDEC_SIMD_BMI2;
    if (hw & ZX_SIMD_PCLMUL) caps |= ZXDEC_SIMD_PCLMUL;
#endif
#if defined(__aarch64__) || defined(_M_ARM64) || defined(__ARM_NEON)
    caps |= ZXDEC_SIMD_NEON;
#endif
    return caps;
}

uint32_t zxdec_default_threads(void) { return resolve_threads(0u, 64u); }

const char* zxdec_status_string(zxdec_status status) {
    switch (status) {
    case ZXDEC_OK: return "ok";
    case ZXDEC_ERR_INVALID_ARGUMENT: return "invalid argument";
    case ZXDEC_ERR_UNSUPPORTED: return "unsupported format or feature";
    case ZXDEC_ERR_CORRUPT: return "corrupt or malformed bitstream";
    case ZXDEC_ERR_IO: return "I/O error";
    case ZXDEC_ERR_OUT_OF_MEMORY: return "out of memory";
    case ZXDEC_ERR_BUFFER_TOO_SMALL: return "output buffer too small";
    case ZXDEC_ERR_NOT_FOUND: return "requested item not found";
    case ZXDEC_ERR_INTERNAL: return "internal decoder error";
    default: return "unknown status";
    }
}

const char* zxdec_last_error(void) {
    const auto text = g_last_error.storage.try_lease();
    return text ? text->data() : "Error storage unavailable";
}

zxdec_format zxdec_probe_bytes(const void* data, size_t size) {
    if (!data || size < 4) return ZXDEC_FORMAT_UNKNOWN;
    const auto* p = static_cast<const uint8_t*>(data);
    if ((size >= 8 && std::memcmp(p, "ZXI27S\r\n", 8) == 0) || std::memcmp(p, "ZXTI", 4) == 0)
        return ZXDEC_FORMAT_ZXI;
    if (std::memcmp(p, "ZXIL", 4) == 0) return ZXDEC_FORMAT_ZXIL;
    if (std::memcmp(p, "ZXF1", 4) == 0 || std::memcmp(p, "ZXF2", 4) == 0) return ZXDEC_FORMAT_ZXF;
    if (std::memcmp(p, "ZXV1", 4) == 0) return ZXDEC_FORMAT_ZXV1;
    if (std::memcmp(p, "ZXRW", 4) == 0) return ZXDEC_FORMAT_ZXRAW;
    if (std::memcmp(p, "ZXD3", 4) == 0) return ZXDEC_FORMAT_ZXV3D;
    if (size >= 9 && std::memcmp(p, "ZXV3DZXD3", 9) == 0) return ZXDEC_FORMAT_ZXV3D;
    if (is_mov_box_magic(p, size)) return ZXDEC_FORMAT_ZXV1;
    return ZXDEC_FORMAT_UNKNOWN;
}

zxdec_status zxdec_open_file(const char* utf8_path, zxdec_reader** out) {
    if (out) *out = nullptr;
    return guard([&]() -> zxdec_status {
        require(utf8_path && *utf8_path && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing path or output pointer");
        FileProbe header{};
        const size_t got = read_file_probe(utf8_path, header);
        const zxdec_format fmt = zxdec_probe_bytes(header.data(), got);
        require(fmt != ZXDEC_FORMAT_UNKNOWN, ZXDEC_ERR_UNSUPPORTED, "Unrecognized ZX file signature");

        if (fmt == ZXDEC_FORMAT_ZXV3D) {
            const auto status = volume_type_status(header.data(), got);
            if (status != ZXDEC_OK) return status;
        }
        const auto path = utf8_to_path(utf8_path);
        auto r = std::make_unique<zxdec_reader>();
        r->format = fmt;
        switch (fmt) {
        case ZXDEC_FORMAT_ZXI:
            r->zxi_raster = std::make_unique<zxi::Raster>(zxi::file_source(utf8_path));
            break;
        case ZXDEC_FORMAT_ZXIL:
            if (const auto rc = zxil_open(utf8_path, &r->zxil_v2); rc != ZXIL_SUCCESS)
                return zxil_read_status(rc);
            break;
        case ZXDEC_FORMAT_ZXF:
            r->hdr = std::make_unique<zxdec_hdr::HdrReader>(path);
            break;
        case ZXDEC_FORMAT_ZXV1:
            check_zxv1(zxv1_reader_open(utf8_path, &r->video_file));
            break;
        case ZXDEC_FORMAT_ZXRAW:
            r->raw = zxdec_raw::open_file(path);
            break;
        case ZXDEC_FORMAT_ZXV3D:
            r->volume = std::make_unique<zxdec_vol::VolumeReader>(path);
            break;
        default:
            throw StatusError(ZXDEC_ERR_UNSUPPORTED, "Unsupported format");
        }
        *out = r.release();
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_open_memory(const void* data, size_t size, zxdec_reader** out) {
    if (out) *out = nullptr;
    return guard([&]() -> zxdec_status {
        require(data && size >= 4 && out, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid memory buffer or output pointer");
        const auto* bytes = static_cast<const uint8_t*>(data);
        const zxdec_format fmt = zxdec_probe_bytes(bytes, size);
        require(fmt != ZXDEC_FORMAT_UNKNOWN, ZXDEC_ERR_UNSUPPORTED, "Unrecognized ZX signature in memory");

        if (fmt == ZXDEC_FORMAT_ZXV3D) {
            const auto status = volume_type_status(bytes, size);
            if (status != ZXDEC_OK) return status;
        }
        auto r = std::make_unique<zxdec_reader>();
        r->format = fmt;
        switch (fmt) {
        case ZXDEC_FORMAT_ZXI:
            r->zxi_raster = std::make_unique<zxi::Raster>(zxi::memory_source(bytes, size));
            break;
        case ZXDEC_FORMAT_ZXIL: {
            require(size >= 6, ZXDEC_ERR_CORRUPT, "Truncated ZXIL header");
            const uint16_t major = static_cast<uint16_t>(bytes[4] | (uint16_t(bytes[5]) << 8));
            if (major == 1) {
                r->zxil_v1 = std::make_unique<zxi::Layers>(zxi::memory_source(bytes, size));
            } else {
                r->mem_ctx = std::make_unique<MemoryCallbackCtx>(MemoryCallbackCtx{bytes, size});
                const auto rc = zxil_open_source(size, r->mem_ctx.get(), &memory_read_cb, &r->zxil_v2);
                if (rc != ZXIL_SUCCESS) return zxil_read_status(rc);
            }
            break;
        }
        case ZXDEC_FORMAT_ZXF:
            r->hdr = std::make_unique<zxdec_hdr::HdrReader>(std::span<const uint8_t>(bytes, size));
            break;
        case ZXDEC_FORMAT_ZXV1:
            r->video_mem = std::make_unique<zxdec_video::MemoryClipReader>(std::span<const uint8_t>(bytes, size));
            break;
        case ZXDEC_FORMAT_ZXRAW:
            r->raw = zxdec_raw::open_memory(std::span<const uint8_t>(bytes, size));
            break;
        case ZXDEC_FORMAT_ZXV3D:
            r->volume = std::make_unique<zxdec_vol::VolumeReader>(std::span<const uint8_t>(bytes, size));
            break;
        default:
            throw StatusError(ZXDEC_ERR_UNSUPPORTED, "Unsupported format");
        }
        *out = r.release();
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_open_callbacks(uint64_t total_size, zxdec_read_at_fn read_at,
                                  void* user_data, zxdec_reader** out) {
    if (out) *out = nullptr;
    return guard([&]() -> zxdec_status {
        require(total_size >= 4 && read_at && out, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid callback stream arguments");
        FileProbe header{};
        const size_t probe_len = static_cast<size_t>(std::min<uint64_t>(16, total_size));
        require(read_at(user_data, 0, header.data(), probe_len) == 0, ZXDEC_ERR_IO, "Callback header read failed");

        const zxdec_format fmt = zxdec_probe_bytes(header.data(), probe_len);
        require(fmt != ZXDEC_FORMAT_UNKNOWN, ZXDEC_ERR_UNSUPPORTED, "Unrecognized ZX signature in callback stream");

        if (fmt == ZXDEC_FORMAT_ZXV3D) {
            const auto n = static_cast<size_t>(std::min<uint64_t>(header.size(), total_size));
            if (n > probe_len)
                require(read_at(user_data, probe_len, header.data() + probe_len, n - probe_len) == 0,
                        ZXDEC_ERR_IO, "Callback type read failed");
            const auto status = volume_type_status(header.data(), n);
            if (status != ZXDEC_OK) return status;
        }
        auto ctx = std::make_unique<UserCallbackCtx>();
        ctx->total_size = total_size;
        ctx->fn = read_at;
        ctx->user = user_data;

        auto r = std::make_unique<zxdec_reader>();
        r->format = fmt;
        r->user_ctx = std::move(ctx);
        UserCallbackCtx* uptr = r->user_ctx.get();

        auto cpp_read = [uptr](uint64_t at, std::span<uint8_t> dst) {
            if (user_read_cb(uptr, at, dst.data(), dst.size()) != 0)
                throw StatusError(ZXDEC_ERR_IO, "Callback read failed");
        };

        switch (fmt) {
        case ZXDEC_FORMAT_ZXI: {
            auto src = std::make_shared<zxi::Source>(total_size, cpp_read);
            r->zxi_raster = std::make_unique<zxi::Raster>(zxi::Slice{std::move(src), 0, total_size});
            break;
        }
        case ZXDEC_FORMAT_ZXIL: {
            require(total_size >= 6, ZXDEC_ERR_CORRUPT, "Truncated ZXIL header");
            const uint16_t major = static_cast<uint16_t>(header[4] | (uint16_t(header[5]) << 8));
            if (major == 1) {
                auto src = std::make_shared<zxi::Source>(total_size, cpp_read);
                r->zxil_v1 = std::make_unique<zxi::Layers>(zxi::Slice{std::move(src), 0, total_size});
            } else {
                const auto rc = zxil_open_source(total_size, uptr, &user_read_cb, &r->zxil_v2);
                if (rc != ZXIL_SUCCESS) return zxil_read_status(rc);
            }
            break;
        }
        case ZXDEC_FORMAT_ZXF:
            r->hdr = std::make_unique<zxdec_hdr::HdrReader>(total_size, cpp_read);
            break;
        case ZXDEC_FORMAT_ZXV1:
            r->video_mem = std::make_unique<zxdec_video::MemoryClipReader>(total_size, cpp_read);
            break;
        case ZXDEC_FORMAT_ZXRAW:
            r->raw = zxdec_raw::open_callbacks(total_size, cpp_read);
            break;
        case ZXDEC_FORMAT_ZXV3D:
            r->volume = std::make_unique<zxdec_vol::VolumeReader>(total_size, cpp_read);
            break;
        default:
            throw StatusError(ZXDEC_ERR_UNSUPPORTED, "Unsupported format");
        }
        *out = r.release();
        return ZXDEC_OK;
    });
}

void zxdec_close(zxdec_reader* reader) { delete reader; }

zxdec_format zxdec_get_format(const zxdec_reader* reader) {
    return reader ? reader->format : zxdec_format(ZXDEC_FORMAT_UNKNOWN);
}

zxdec_status zxdec_get_info(const zxdec_reader* reader, zxdec_info* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or info output");
        *out = {};
        out->format = reader->format;
        switch (reader->format) {
        case ZXDEC_FORMAT_ZXI: {
            const auto& i = reader->zxi_raster->info;
            out->format_version = 1;
            out->width = i.width;
            out->height = i.height;
            out->depth = 1;
            out->channels = i.channels;
            out->bit_depth = i.depth;
            out->sample_type = (i.depth == 8) ? ZXDEC_SAMPLE_U8 : ZXDEC_SAMPLE_U16;
            out->alpha_mode = i.alpha;
            out->display_width = i.width;
            out->display_height = i.height;
            out->icc_size = i.icc_size;
            break;
        }
        case ZXDEC_FORMAT_ZXIL: {
            if (reader->zxil_v1) {
                const auto& d = reader->zxil_v1->info;
                out->format_version = 1;
                out->width = d.width;
                out->height = d.height;
                out->depth = 1;
                out->channels = 4;
                out->bit_depth = d.depth;
                out->sample_type = (d.depth == 8) ? ZXDEC_SAMPLE_U8 : ZXDEC_SAMPLE_U16;
                out->layer_count = d.layer_count;
                out->has_preview = d.has_preview;
                out->display_width = d.width;
                out->display_height = d.height;
                out->icc_size = d.icc_size;
            } else {
                zxil_document d{};
                if (zxil_info(reader->zxil_v2, &d) != 0)
                    throw StatusError(ZXDEC_ERR_CORRUPT, zxil_error());
                out->format_version = d.version;
                out->width = d.width;
                out->height = d.height;
                out->depth = 1;
                out->layer_count = d.layer_count;
                out->has_preview = d.has_preview;
                out->tile_size = d.tile_size;
                out->display_width = d.width;
                out->display_height = d.height;
                if (d.layer_count > 0) {
                    zxil_layer l0{};
                    if (zxil_get_layer(reader->zxil_v2, 0, &l0) == 0) {
                        out->channels = l0.channels;
                        out->sample_type = l0.sample;
                        out->bit_depth = (l0.sample == ZXIL_U8) ? 8u : 16u;
                    }
                }
                const void* p = nullptr;
                size_t sz = 0;
                if (zxil_get_icc(reader->zxil_v2, &p, &sz) == 0) out->icc_size = sz;
                if (zxil_get_edit_tree(reader->zxil_v2, &p, &sz) == 0) out->edit_tree_size = sz;
            }
            break;
        }
        case ZXDEC_FORMAT_ZXF: {
            const auto& s = reader->hdr->spec();
            out->format_version = s.version;
            out->width = static_cast<uint32_t>(s.w);
            out->height = static_cast<uint32_t>(s.h);
            out->depth = 1;
            out->channels = static_cast<uint32_t>(s.names.size());
            const auto t0 = s.type(0);
            out->bit_depth = (t0 == ZXDEC_HDR_HALF) ? 16u : 32u;
            out->sample_type = (t0 == ZXDEC_HDR_HALF) ? ZXDEC_SAMPLE_F16 :
                               (t0 == ZXDEC_HDR_FLOAT) ? ZXDEC_SAMPLE_F32 : ZXDEC_SAMPLE_U32;
            out->data_x = s.x;
            out->data_y = s.y;
            out->display_x = s.fx;
            out->display_y = s.fy;
            out->display_width = static_cast<uint32_t>(s.fw);
            out->display_height = static_cast<uint32_t>(s.fh);
            out->exr_attributes_size = s.attrs.size();
            break;
        }
        case ZXDEC_FORMAT_ZXV1: {
            zxdec_video_info v{};
            uint64_t frames = 0;
            zxv1::clip::Metadata parsed_meta{};
            const zxv1::clip::Metadata* mptr = nullptr;
            if (reader->video_file) {
                zxv1_video zv{};
                check_zxv1(zxv1_reader_info(reader->video_file, &zv, &frames));
                v = from_zxv1_video(zv);
                parsed_meta.width = v.width;
                parsed_meta.height = v.height;
                parsed_meta.time_num = v.time_num;
                parsed_meta.time_den = v.time_den;
                auto zstr = [](const char (&buf)[24]) {
                    const char* end = static_cast<const char*>(std::memchr(buf, '\0', sizeof(buf)));
                    return std::string(buf, end ? static_cast<size_t>(end - buf) : sizeof(buf));
                };
                parsed_meta.tags[0] = zstr(v.pix_fmt);
                parsed_meta.tags[1] = zstr(v.color_range);
                parsed_meta.tags[2] = zstr(v.color_primaries);
                parsed_meta.tags[3] = zstr(v.color_transfer);
                parsed_meta.tags[4] = zstr(v.color_space);
                parsed_meta.tags[5] = zstr(v.chroma_location);
                parsed_meta.tags[6] = zstr(v.alpha_mode);
                parsed_meta.describe_layout();
                mptr = &parsed_meta;
            } else {
                const auto& m = reader->video_mem->meta;
                v.width = m.width;
                v.height = m.height;
                v.time_num = m.time_num;
                v.time_den = m.time_den;
                copy_str(v.alpha_mode, m.tags[6]);
                frames = reader->video_mem->count;
                mptr = &m;
            }
            out->format_version = 1;
            out->width = v.width;
            out->height = v.height;
            out->depth = 1;
            out->channels = static_cast<uint32_t>(mptr->planes.size());
            out->bit_depth = mptr->bits;
            out->sample_type = (mptr->bits <= 8u) ? ZXDEC_SAMPLE_U8 : ZXDEC_SAMPLE_U16;
            if (std::strcmp(v.alpha_mode, "premultiplied") == 0) out->alpha_mode = ZXDEC_ALPHA_ASSOCIATED;
            else if (std::strcmp(v.alpha_mode, "straight") == 0) out->alpha_mode = ZXDEC_ALPHA_STRAIGHT;
            else out->alpha_mode = ZXDEC_ALPHA_NONE;
            out->display_width = v.width;
            out->display_height = v.height;
            out->frame_count = frames;
            break;
        }
        case ZXDEC_FORMAT_ZXRAW: {
            const auto ri = reader->raw->info();
            out->format_version = ri.version;
            out->width = ri.width;
            out->height = ri.height;
            out->depth = 1;
            out->channels = ri.channels;
            out->bit_depth = ri.bit_depth;
            out->sample_type = ZXDEC_SAMPLE_U16;
            out->has_preview = ri.has_preview;
            out->display_width = ri.width;
            out->display_height = ri.height;
            break;
        }
        case ZXDEC_FORMAT_ZXV3D: {
            const auto vi = reader->volume->info();
            out->format_version = vi.kind;
            out->width = vi.width;
            out->height = vi.height;
            out->depth = vi.depth;
            out->channels = 1;
            out->bit_depth = 16;
            out->sample_type = reader->volume->sample_type();
            out->display_width = vi.width;
            out->display_height = vi.height;
            break;
        }
        default:
            throw StatusError(ZXDEC_ERR_UNSUPPORTED, "Unsupported format");
        }
    });
}

zxdec_status zxdec_get_icc(const zxdec_reader* reader, const void** data, size_t* size) {
    return guard([&] {
        require(reader && data && size, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or ICC outputs");
        *data = nullptr;
        *size = 0;
        if (reader->format == ZXDEC_FORMAT_ZXI) {
            *data = reader->zxi_raster->icc.empty() ? nullptr : reader->zxi_raster->icc.data();
            *size = reader->zxi_raster->icc.size();
        } else if (reader->format == ZXDEC_FORMAT_ZXIL) {
            if (reader->zxil_v1) {
                *data = reader->zxil_v1->icc.empty() ? nullptr : reader->zxil_v1->icc.data();
                *size = reader->zxil_v1->icc.size();
            } else {
                if (zxil_get_icc(reader->zxil_v2, data, size) != 0)
                    throw StatusError(ZXDEC_ERR_CORRUPT, zxil_error());
                if (*size == 0) *data = nullptr;
            }
        }
    });
}

zxdec_status zxdec_get_display_metadata(const zxdec_reader* reader, zxdec_display_metadata* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or display metadata output");
        *out = {};
        auto copy_meta = [&](const zx_image_metadata& m) {
            out->flags = m.flags;
            std::memcpy(out->cicp, m.cicp, 4);
            out->valid_bits = m.valid_bits;
            out->is_signed = m.is_signed;
            out->window_width = m.window_width;
            out->window_center = m.window_center;
        };
        if (reader->format == ZXDEC_FORMAT_ZXI) {
            copy_meta(reader->zxi_raster->display_metadata);
        } else if (reader->format == ZXDEC_FORMAT_ZXIL && reader->zxil_v2) {
            zx_image_metadata m{};
            if (zxil_get_display_metadata(reader->zxil_v2, &m) != 0)
                throw StatusError(ZXDEC_ERR_CORRUPT, zxil_error());
            copy_meta(m);
        } else if (reader->format == ZXDEC_FORMAT_ZXV3D) {
            out->is_signed = uint8_t(reader->volume->sample_type() == ZXDEC_SAMPLE_I16);
        }
    });
}

zxdec_status zxdec_get_exr_attributes(const zxdec_reader* reader, const void** data, size_t* size) {
    return guard([&] {
        require(reader && data && size, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or EXR attribute outputs");
        *data = nullptr;
        *size = 0;
        if (reader->format == ZXDEC_FORMAT_ZXF) {
            const auto& attrs = reader->hdr->spec().attrs;
            *data = attrs.empty() ? nullptr : attrs.data();
            *size = attrs.size();
        }
    });
}

zxdec_status zxdec_get_edit_tree(const zxdec_reader* reader, const void** data, size_t* size) {
    return guard([&] {
        require(reader && data && size, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or edit tree outputs");
        *data = nullptr;
        *size = 0;
        if (reader->format == ZXDEC_FORMAT_ZXIL && reader->zxil_v2) {
            if (zxil_get_edit_tree(reader->zxil_v2, data, size) != 0)
                throw StatusError(ZXDEC_ERR_CORRUPT, zxil_error());
            if (*size == 0) *data = nullptr;
        }
    });
}

zxdec_status zxdec_read_image(const zxdec_reader* reader, const zxdec_rect* region,
                              void* dst, size_t dst_bytes, size_t row_stride, uint32_t threads) {
    return guard([&] {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or destination buffer");
        if (reader->format == ZXDEC_FORMAT_ZXRAW) {
            reader->raw->read_rows(region, dst, dst_bytes, row_stride, resolve_threads(threads, 64u));
            return;
        }
        require(reader->format == ZXDEC_FORMAT_ZXI, ZXDEC_ERR_UNSUPPORTED,
                "zxdec_read_image requires a ZXI or ZXRAW reader");
        const auto& info = reader->zxi_raster->info;
        zxi_rect zr{};
        const zxi_rect* zr_ptr = nullptr;
        if (region) {
            zr = {region->x, region->y, region->width, region->height};
            zr_ptr = &zr;
        }
        const zxi_rect area = zxi::region_for(info.width, info.height, zr_ptr);
        const size_t pbytes = zxi::pixel_bytes(info.channels, info.depth);
        const auto dest = zxi::destination_for(dst, dst_bytes, row_stride, area.width, area.height, pbytes);
        const zxi_options opt{0u, threads, 0u};
        const auto s = zxi::settings(&opt);
        reader->zxi_raster->read(area, s, dest, nullptr);
    });
}

zxdec_status zxdec_get_layer_info(const zxdec_reader* reader, uint32_t layer_index,
                                  zxdec_layer_info* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or layer output");
        require(reader->format == ZXDEC_FORMAT_ZXIL, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXIL");
        *out = {};
        if (reader->zxil_v1) {
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXI_PREVIEW_INDEX : layer_index;
            const auto& l = reader->zxil_v1->layer(idx);
            out->x = static_cast<int32_t>(l.bounds.x);
            out->y = static_cast<int32_t>(l.bounds.y);
            out->width = l.bounds.width;
            out->height = l.bounds.height;
            out->channels = l.channels;
            out->sample_type = (reader->zxil_v1->info.depth == 8) ? ZXDEC_SAMPLE_U8 : ZXDEC_SAMPLE_U16;
            out->opacity = l.opacity;
            out->blend_mode = l.blend;
            out->visible = l.visible;
            out->level_count = 1;
            out->name = l.name.c_str();
            out->stored_x = static_cast<int32_t>(l.stored.x);
            out->stored_y = static_cast<int32_t>(l.stored.y);
            out->stored_width = l.stored.width;
            out->stored_height = l.stored.height;
        } else {
            zxil_layer l{};
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXIL_PREVIEW : layer_index;
            if (zxil_get_layer(reader->zxil_v2, idx, &l) != 0)
                throw StatusError(ZXDEC_ERR_NOT_FOUND, zxil_error());
            out->x = l.x; out->y = l.y;
            out->width = l.width; out->height = l.height;
            out->channels = l.channels;
            out->sample_type = l.sample;
            out->opacity = l.opacity;
            out->blend_mode = l.blend;
            out->visible = l.visible;
            out->level_count = l.levels;
            out->name = l.name;
            out->stored_x = l.stored_x; out->stored_y = l.stored_y;
            out->stored_width = l.stored_width; out->stored_height = l.stored_height;
        }
    });
}

zxdec_status zxdec_get_level_size(const zxdec_reader* reader, uint32_t layer_index,
                                  uint32_t level, uint32_t* width, uint32_t* height) {
    return guard([&] {
        require(reader && width && height, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or level size outputs");
        require(reader->format == ZXDEC_FORMAT_ZXIL, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXIL");
        if (reader->zxil_v1) {
            require(level == 0, ZXDEC_ERR_NOT_FOUND, "ZXIL v1 only has level 0");
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXI_PREVIEW_INDEX : layer_index;
            const auto& l = reader->zxil_v1->layer(idx);
            *width = l.bounds.width;
            *height = l.bounds.height;
        } else {
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXIL_PREVIEW : layer_index;
            if (zxil_level_size(reader->zxil_v2, idx, level, width, height) != 0)
                throw StatusError(ZXDEC_ERR_NOT_FOUND, zxil_error());
        }
    });
}

zxdec_status zxdec_read_layer(const zxdec_reader* reader, uint32_t layer_index, uint32_t level,
                              const zxdec_rect* region, void* dst, size_t dst_bytes,
                              size_t row_stride, uint32_t threads) {
    return guard([&]() -> zxdec_status {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or destination buffer");
        require(reader->format == ZXDEC_FORMAT_ZXIL, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXIL");
        const uint32_t workers = resolve_threads(threads, 64u);
        if (reader->zxil_v1) {
            require(level == 0, ZXDEC_ERR_NOT_FOUND, "ZXIL v1 only has level 0");
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXI_PREVIEW_INDEX : layer_index;
            zxi_rect zr{};
            const zxi_rect* zr_ptr = nullptr;
            if (region) { zr = {region->x, region->y, region->width, region->height}; zr_ptr = &zr; }
            const zxi_options opt{0u, workers, 0u};
            reader->zxil_v1->read_into(idx, zr_ptr, zxi::settings(&opt), dst, dst_bytes, row_stride, nullptr);
        } else {
            const uint32_t idx = (layer_index == ZXDEC_LAYER_PREVIEW) ? ZXIL_PREVIEW : layer_index;
            zxil_layer l{};
            if (zxil_get_layer(reader->zxil_v2, idx, &l) != 0)
                throw StatusError(ZXDEC_ERR_NOT_FOUND, zxil_error());
            uint32_t lw = 0, lh = 0;
            if (zxil_level_size(reader->zxil_v2, idx, level, &lw, &lh) != 0)
                throw StatusError(ZXDEC_ERR_NOT_FOUND, zxil_error());
            const uint32_t rx = region ? region->x : 0u;
            const uint32_t ry = region ? region->y : 0u;
            const uint32_t rw = region ? region->width : lw;
            const uint32_t rh = region ? region->height : lh;
            require(rw > 0u && rh > 0u && rx < lw && ry < lh && rw <= lw - rx && rh <= lh - ry,
                    ZXDEC_ERR_INVALID_ARGUMENT, "ZXIL region out of bounds");
            const size_t bpp = size_t(l.channels) * (l.sample == ZXIL_U8 ? 1u : 2u);
            const size_t tight_row = mul_checked(rw, bpp, "ZXIL row byte count overflow");
            const size_t eff_stride = row_stride ? row_stride : tight_row;
            require(eff_stride >= tight_row, ZXDEC_ERR_INVALID_ARGUMENT,
                    "ZXIL row_stride smaller than tight row width");
            const size_t need_bytes = mul_add_checked(size_t(rh) - 1u, eff_stride, tight_row,
                                                      "ZXIL output size overflow");
            require(dst_bytes >= need_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL, "ZXIL output buffer too small");
            const int rc = zxil_crop_desktop(reader->zxil_v2, idx, level, rx, ry, rw, rh,
                                             dst, dst_bytes, row_stride, workers, nullptr, nullptr);
            return zxil_read_status(rc);
        }
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_hdr_get_channel(const zxdec_reader* reader, uint32_t channel_index,
                                   zxdec_hdr_channel* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or channel output");
        require(reader->format == ZXDEC_FORMAT_ZXF, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXF");
        const auto& s = reader->hdr->spec();
        require(channel_index < s.names.size(), ZXDEC_ERR_NOT_FOUND, "ZXF channel index out of range");
        out->name = s.names[channel_index].c_str();
        out->type = s.type(channel_index);
        out->p_linear = s.linear[channel_index];
    });
}

zxdec_status zxdec_hdr_read_channels(const zxdec_reader* reader, const uint32_t* channel_indices,
                                     uint32_t channel_count, const zxdec_rect* region,
                                     void* dst, size_t dst_bytes, uint32_t threads) {
    return guard([&] {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or destination buffer");
        require(reader->format == ZXDEC_FORMAT_ZXF, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXF");
        require(!channel_count || channel_indices, ZXDEC_ERR_INVALID_ARGUMENT, "Missing channel index array");
        const auto& s = reader->hdr->spec();
        const uint32_t rx = region ? region->x : 0u;
        const uint32_t ry = region ? region->y : 0u;
        const uint32_t rw = region ? region->width : static_cast<uint32_t>(s.w);
        const uint32_t rh = region ? region->height : static_cast<uint32_t>(s.h);
        const uint32_t workers = resolve_threads(threads, 64u);
        std::span<const uint32_t> span = channel_count ? std::span<const uint32_t>(channel_indices, channel_count)
                                                       : std::span<const uint32_t>{};
        reader->hdr->read_channels(span, rx, ry, rw, rh, static_cast<uint8_t*>(dst), dst_bytes, workers);
    });
}

zxdec_status zxdec_hdr_read_planes_batch(const zxdec_hdr_plane_job* jobs, uint32_t job_count,
                                         uint32_t threads) {
    return guard([&] {
        if (!job_count) return;
        require(jobs != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing ZXF plane batch jobs");
        std::vector<zxdec_hdr::HdrReader::PlaneJob> internal;
        internal.reserve(job_count);
        for (uint32_t i = 0; i < job_count; ++i) {
            const auto& j = jobs[i];
            require(j.reader && j.reader->format == ZXDEC_FORMAT_ZXF &&
                    j.channels && j.channel_count && j.planes && j.plane_bytes,
                    ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXF plane batch job");
            internal.push_back({
                j.reader->hdr.get(),
                {j.channels, j.channel_count},
                j.x, j.y, j.width, j.height,
                j.planes, j.plane_bytes
            });
        }
        zxdec_hdr::HdrReader::read_planes_batch(internal, resolve_threads(threads, 64u));
    });
}

zxdec_status zxdec_raw_get_info(const zxdec_reader* reader, zxdec_raw_info* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or RAW info output");
        require(reader->format == ZXDEC_FORMAT_ZXRAW, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXRAW");
        *out = reader->raw->info();
    });
}

zxdec_status zxdec_raw_get_linearization_table(const zxdec_reader* reader, uint16_t* dst,
                                               size_t capacity, size_t* count) {
    return guard([&] {
        require(reader && count, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or count output");
        require(reader->format == ZXDEC_FORMAT_ZXRAW, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXRAW");
        const auto& lut = reader->raw->linearization_table();
        *count = lut.size();
        if (!dst && capacity == 0) return;
        require(dst && capacity >= lut.size(), ZXDEC_ERR_BUFFER_TOO_SMALL, "Linearization table buffer too small");
        if (!lut.empty()) std::memcpy(dst, lut.data(), lut.size() * sizeof(uint16_t));
    });
}

zxdec_status zxdec_raw_linearize_u16(const zxdec_reader* reader, uint16_t* samples,
                                     size_t element_count) {
    return guard([&] {
        require(reader && (!element_count || samples), ZXDEC_ERR_INVALID_ARGUMENT, "Invalid linearize arguments");
        require(reader->format == ZXDEC_FORMAT_ZXRAW, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXRAW");
        reader->raw->linearize_u16(samples, element_count);
    });
}

zxdec_status zxdec_raw_read_u16(const zxdec_reader* reader, const zxdec_rect* region,
                                uint16_t* dst, size_t element_count, uint32_t threads) {
    return guard([&] {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or RAW destination buffer");
        require(reader->format == ZXDEC_FORMAT_ZXRAW, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXRAW");
        const size_t bytes = std::min(element_count, SIZE_MAX / sizeof(uint16_t)) * sizeof(uint16_t);
        reader->raw->read_rows(region, dst, bytes, 0, resolve_threads(threads, 64u));
    });
}

zxdec_status zxdec_raw_read_preview_rgb8(const zxdec_reader* reader, uint32_t mode,
                                         uint8_t* dst, size_t dst_bytes, uint32_t threads) {
    return guard([&] {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or preview buffer");
        require(reader->format == ZXDEC_FORMAT_ZXRAW, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXRAW");
        reader->raw->read_preview_rgb8(mode, dst, dst_bytes, resolve_threads(threads, 64u));
    });
}

zxdec_status zxdec_video_frame_size(const zxdec_video_info* video, size_t* bytes) {
    return guard([&] {
        require(video && bytes, ZXDEC_ERR_INVALID_ARGUMENT, "Missing video descriptor or size output");
        const auto zv = to_zxv1_video(*video);
        check_zxv1(zxv1_frame_size(&zv, bytes));
    });
}

zxdec_status zxdec_video_decode_packet(const zxdec_video_info* video, const void* packet,
                                       size_t packet_size, void* dst, size_t dst_bytes,
                                       uint32_t plane_workers) {
    return guard([&] {
        require(video && packet && packet_size && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid video packet decode arguments");
        const auto zv = to_zxv1_video(*video);
        const uint32_t workers = std::clamp<uint32_t>(plane_workers ? plane_workers : 1u, 1u, 32u);
        check_zxv1(zxv1_decode_frame(&zv, packet, packet_size, dst, dst_bytes, workers));
    });
}

zxdec_status zxdec_video_get_info(const zxdec_reader* reader, zxdec_video_info* video,
                                  uint64_t* frame_count) {
    return guard([&] {
        require(reader && video && frame_count, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or video info outputs");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        if (reader->video_file) {
            zxv1_video zv{};
            check_zxv1(zxv1_reader_info(reader->video_file, &zv, frame_count));
            *video = from_zxv1_video(zv);
        } else {
            const auto& m = reader->video_mem->meta;
            *video = {};
            video->width = m.width; video->height = m.height;
            video->time_num = m.time_num; video->time_den = m.time_den;
            copy_str(video->pix_fmt, m.tags[0]);
            copy_str(video->color_range, m.tags[1]);
            copy_str(video->color_primaries, m.tags[2]);
            copy_str(video->color_transfer, m.tags[3]);
            copy_str(video->color_space, m.tags[4]);
            copy_str(video->chroma_location, m.tags[5]);
            copy_str(video->alpha_mode, m.tags[6]);
            *frame_count = reader->video_mem->count;
        }
    });
}

zxdec_status zxdec_video_get_frame_time(const zxdec_reader* reader, uint64_t frame_index,
                                        zxdec_video_time* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or time output");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        if (reader->video_file) {
            zxv1_time t{};
            check_zxv1(zxv1_reader_time(reader->video_file, frame_index, &t));
            *out = {t.pts, t.duration};
        } else {
            const auto e = reader->video_mem->entry(frame_index);
            *out = {e.time.pts, e.time.duration};
        }
    });
}

zxdec_status zxdec_video_get_mastering(const zxdec_reader* reader, zxdec_video_timecode* timecode,
                                       char reel_utf8[256], uint32_t* pcm_track_count) {
    return guard([&] {
        require(reader && timecode && reel_utf8 && pcm_track_count, ZXDEC_ERR_INVALID_ARGUMENT, "Missing mastering outputs");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        if (reader->video_file) {
            zxv1_timecode tc{};
            check_zxv1(zxv1_reader_master(reader->video_file, &tc, reel_utf8, pcm_track_count));
            *timecode = {tc.rate_num, tc.rate_den, tc.start_frame, tc.drop_frame};
        } else {
            const auto& m = reader->video_mem->mastering;
            *timecode = {m.tc.rate_num, m.tc.rate_den, m.tc.start_frame, m.tc.drop};
            std::memset(reel_utf8, 0, 256);
            const size_t n = std::min<size_t>(m.reel.size(), 255);
            std::memcpy(reel_utf8, m.reel.data(), n);
            *pcm_track_count = static_cast<uint32_t>(m.tracks.size());
        }
    });
}

zxdec_status zxdec_video_get_pcm_info(const zxdec_reader* reader, uint32_t track_index,
                                      zxdec_video_pcm_info* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or PCM info output");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        if (reader->video_file) {
            zxv1_pcm p{};
            check_zxv1(zxv1_reader_pcm_info(reader->video_file, track_index, &p));
            *out = {};
            out->rate = p.rate; out->channels = p.channels; out->bits = p.bits;
            out->start_sample = p.start_sample; out->samples = p.samples;
            std::memcpy(out->layout, p.layout, sizeof(out->layout));
        } else {
            require(track_index < reader->video_mem->mastering.tracks.size(), ZXDEC_ERR_NOT_FOUND, "PCM index out of range");
            const auto& t = reader->video_mem->mastering.tracks[track_index];
            *out = {};
            out->rate = t.rate; out->channels = t.channels; out->bits = t.bits;
            out->start_sample = t.start_sample; out->samples = t.samples;
            copy_str(out->layout, t.layout);
        }
    });
}

zxdec_status zxdec_video_read_pcm(const zxdec_reader* reader, uint32_t track_index,
                                  uint64_t first_sample, uint64_t sample_count,
                                  void* dst, size_t dst_bytes) {
    return guard([&] {
        require(reader, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        if (reader->video_file) {
            check_zxv1(zxv1_reader_pcm_read(reader->video_file, track_index, first_sample, sample_count, dst, dst_bytes));
        } else {
            require(track_index < reader->video_mem->mastering.tracks.size(), ZXDEC_ERR_NOT_FOUND, "PCM index out of range");
            const auto& t = reader->video_mem->mastering.tracks[track_index];
            require(first_sample <= t.samples && sample_count <= t.samples - first_sample,
                    ZXDEC_ERR_INVALID_ARGUMENT, "PCM sample range out of bounds");
            const size_t block_sz = static_cast<size_t>(t.block_bytes());
            const size_t need_bytes = checked_size_t(mul_checked_u64(sample_count, block_sz, "PCM read byte count overflow"));
            const size_t start_off = checked_size_t(mul_checked_u64(first_sample, block_sz, "PCM start offset overflow"));
            require(need_bytes <= dst_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL, "Insufficient PCM output capacity");
            if (need_bytes) {
                require(dst != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing PCM output buffer");
                reader->video_mem->read_pcm(track_index, start_off,
                                            {static_cast<uint8_t*>(dst), need_bytes});
            }
        }
    });
}

zxdec_status zxdec_video_read_frame(const zxdec_reader* reader, uint64_t frame_index,
                                    void* dst, size_t dst_bytes, uint32_t plane_workers) {
    return guard([&] {
        require(reader && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or destination buffer");
        require(reader->format == ZXDEC_FORMAT_ZXV1, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV1");
        const uint32_t workers = std::clamp<uint32_t>(plane_workers ? plane_workers : 1u, 1u, 32u);
        if (reader->video_file) {
            check_zxv1(zxv1_reader_decode(reader->video_file, frame_index, dst, dst_bytes, workers));
        } else {
            reader->video_mem->decode_frame(frame_index, dst, dst_bytes, workers);
        }
    });
}

zxdec_status zxdec_video_batch_create(uint32_t workers, zxdec_video_batch** out) {
    if (out) *out = nullptr;
    return guard([&] {
        require(out != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing batch output pointer");
        const uint32_t w = resolve_threads(workers, 32u);
        auto b = std::make_unique<zxdec_video_batch>();
        b->workers = w;
        check_zxv1(zxv1_batch_create(w, &b->native));
        *out = b.release();
    });
}

zxdec_status zxdec_video_batch_read(zxdec_video_batch* batch, const zxdec_video_batch_item* items,
                                    size_t item_count, void* dst, size_t dst_bytes,
                                    size_t frame_stride) {
    return guard([&] {
        require(batch != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing video batch");
        if (item_count == 0) return;
        require(items && dst, ZXDEC_ERR_INVALID_ARGUMENT, "Missing batch items or destination buffer");
        const zxdec_video::MemoryClipReader* memory_reader = nullptr;
        for (size_t i = 0; i < item_count; ++i) {
            require(items[i].reader && items[i].reader->format == ZXDEC_FORMAT_ZXV1,
                    ZXDEC_ERR_INVALID_ARGUMENT, "All batch items must be ZXV1 readers");
            if (!items[i].reader->video_file) memory_reader = items[i].reader->video_mem.get();
        }
        if (!memory_reader) {
            std::vector<zxv1_batch_item> native_items(item_count);
            for (size_t i = 0; i < item_count; ++i)
                native_items[i] = {items[i].reader->video_file, items[i].frame_index};
            check_zxv1(zxv1_read_frames_batch(batch->native, native_items.data(), item_count,
                                              dst, dst_bytes, frame_stride));
            return;
        }
        // Mixed or memory/callback readers: validate uniform geometry and run parallel frame decode.
        zxdec_video_info ref_v{};
        uint64_t ref_frames = 0;
        require(zxdec_video_get_info(items[0].reader, &ref_v, &ref_frames) == ZXDEC_OK,
                ZXDEC_ERR_CORRUPT, "Failed to query first video reader");
        size_t fbytes = 0;
        require(zxdec_video_frame_size(&ref_v, &fbytes) == ZXDEC_OK, ZXDEC_ERR_CORRUPT, "Invalid video geometry");
        const size_t stride = frame_stride ? frame_stride : fbytes;
        require(stride >= fbytes, ZXDEC_ERR_INVALID_ARGUMENT, "Batch frame stride smaller than frame bytes");
        // All items must share the same pixel format. Reject misalignment
        // before submitting any frame, including a file-first mixed batch.
        memory_reader->check_output_alignment(dst, item_count, stride);
        const size_t need_bytes = mul_add_checked(item_count - 1, stride, fbytes, "Batch output size overflow");
        require(dst_bytes >= need_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL, "Batch output buffer too small");
        for (size_t i = 0; i < item_count; ++i) {
            zxdec_video_info vi{};
            uint64_t cnt = 0;
            require(zxdec_video_get_info(items[i].reader, &vi, &cnt) == ZXDEC_OK, ZXDEC_ERR_CORRUPT, "Reader info failed");
            require(vi.width == ref_v.width && vi.height == ref_v.height &&
                    std::strcmp(vi.pix_fmt, ref_v.pix_fmt) == 0 && items[i].frame_index < cnt,
                    ZXDEC_ERR_INVALID_ARGUMENT, "Mismatched frame geometry or out-of-range index in batch");
        }
        const size_t n_workers = std::min<size_t>(batch->workers, item_count);
        std::atomic<size_t> next{0};
        std::atomic<bool> failed{false};
        std::mutex err_mtx;
        std::exception_ptr err;
        auto worker = [&] {
            try {
                while (!failed.load(std::memory_order_relaxed)) {
                    const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                    if (i >= item_count) break;
                    auto* out_ptr = static_cast<uint8_t*>(dst) + i * stride;
                    const auto* r = items[i].reader;
                    if (r->video_file) {
                        check_zxv1(zxv1_reader_decode(r->video_file, items[i].frame_index, out_ptr, fbytes, 1u));
                    } else {
                        r->video_mem->decode_frame(items[i].frame_index, out_ptr, fbytes, 1u);
                    }
                }
            } catch (...) {
                failed.store(true, std::memory_order_relaxed);
                std::lock_guard lock(err_mtx);
                if (!err) err = std::current_exception();
            }
        };
        {
            struct JoinGuard {
                std::vector<std::thread> threads;
                ~JoinGuard() noexcept {
                    for (auto& t : threads) {
                        if (t.joinable()) t.join();
                    }
                }
            } pool;
            pool.threads.reserve(n_workers - 1);
            try {
                for (size_t t = 1; t < n_workers; ++t) pool.threads.emplace_back(worker);
            } catch (...) {
                failed.store(true, std::memory_order_relaxed);
                throw;
            }
            worker();
        }
        if (err) std::rethrow_exception(err);
    });
}

void zxdec_video_batch_destroy(zxdec_video_batch* batch) { delete batch; }

zxdec_status zxdec_volume_get_info(const zxdec_reader* reader, zxdec_volume_info* out) {
    return guard([&] {
        require(reader && out, ZXDEC_ERR_INVALID_ARGUMENT, "Missing reader or volume info output");
        require(reader->format == ZXDEC_FORMAT_ZXV3D, ZXDEC_ERR_UNSUPPORTED, "Reader is not ZXV3D");
        *out = reader->volume->info();
    });
}

zxdec_status zxdec_volume_read_rois_typed(const zxdec_reader* reader, const zxdec_volume_roi* rois,
                                          size_t roi_count, uint32_t expected, void* dst,
                                          size_t dst_bytes, uint32_t threads) {
    return guard([&]() -> zxdec_status {
        require(reader, ZXDEC_ERR_INVALID_ARGUMENT, "Missing volume reader");
        if (!reader->volume || reader->volume->sample_type() != expected) return ZXDEC_ERR_UNSUPPORTED;
        require(rois && roi_count && roi_count <= 4096u && dst, ZXDEC_ERR_INVALID_ARGUMENT,
                "Invalid ZXV3D ROI arguments");
        reader->volume->read_rois({rois, roi_count}, dst, dst_bytes, threads);
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_volume_read_slice_typed(const zxdec_reader* reader, zxdec_volume_axis axis,
                                           uint32_t slice_index, uint32_t expected, void* dst,
                                           size_t dst_bytes, uint32_t threads) {
    return guard([&]() -> zxdec_status {
        require(reader, ZXDEC_ERR_INVALID_ARGUMENT, "Missing volume reader");
        if (!reader->volume || reader->volume->sample_type() != expected) return ZXDEC_ERR_UNSUPPORTED;
        require(dst, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXV3D slice arguments");
        reader->volume->read_slice(axis, slice_index, dst, dst_bytes, threads);
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_volume_read_full_typed(const zxdec_reader* reader, uint32_t expected,
                                          void* dst, size_t dst_bytes, uint32_t threads) {
    return guard([&]() -> zxdec_status {
        require(reader, ZXDEC_ERR_INVALID_ARGUMENT, "Missing volume reader");
        if (!reader->volume || reader->volume->sample_type() != expected) return ZXDEC_ERR_UNSUPPORTED;
        require(dst, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXV3D full-volume arguments");
        reader->volume->read_full(dst, dst_bytes, threads);
        return ZXDEC_OK;
    });
}

zxdec_status zxdec_volume_read_rois(const zxdec_reader* reader, const zxdec_volume_roi* rois,
                                    size_t roi_count, uint16_t* dst, size_t dst_bytes,
                                    uint32_t threads) {
    return zxdec_volume_read_rois_typed(reader, rois, roi_count, ZXDEC_SAMPLE_U16, dst, dst_bytes, threads);
}

zxdec_status zxdec_volume_read_slice(const zxdec_reader* reader, zxdec_volume_axis axis,
                                     uint32_t slice_index, uint16_t* dst, size_t dst_bytes,
                                     uint32_t threads) {
    return zxdec_volume_read_slice_typed(reader, axis, slice_index, ZXDEC_SAMPLE_U16, dst, dst_bytes, threads);
}

zxdec_status zxdec_volume_read_full(const zxdec_reader* reader, uint16_t* dst, size_t dst_bytes,
                                    uint32_t threads) {
    return zxdec_volume_read_full_typed(reader, ZXDEC_SAMPLE_U16, dst, dst_bytes, threads);
}

} // extern "C"
