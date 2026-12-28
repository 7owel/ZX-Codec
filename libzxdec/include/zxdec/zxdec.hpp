// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxdec.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace zxdec {

class Error : public std::runtime_error {
public:
    Error(zxdec_status code, const char* msg)
        : std::runtime_error(msg && *msg ? msg : zxdec_status_string(code)), status_(code) {}
    zxdec_status status() const noexcept { return status_; }
private:
    zxdec_status status_;
};

inline void check(zxdec_status st) {
    if (st != ZXDEC_OK) throw Error(st, zxdec_last_error());
}

inline zxdec_format probe(std::span<const uint8_t> bytes) noexcept {
    return zxdec_probe_bytes(bytes.data(), bytes.size());
}

class Reader {
public:
    Reader() = default;
    explicit Reader(zxdec_reader* raw) noexcept : handle_(raw) {}

    static Reader open_file(const std::string& utf8_path) {
        zxdec_reader* raw = nullptr;
        check(zxdec_open_file(utf8_path.c_str(), &raw));
        return Reader(raw);
    }

    static Reader open_memory(std::span<const uint8_t> bytes) {
        zxdec_reader* raw = nullptr;
        check(zxdec_open_memory(bytes.data(), bytes.size(), &raw));
        return Reader(raw);
    }

    static Reader open_callbacks(uint64_t total_size, zxdec_read_at_fn fn, void* user_data) {
        zxdec_reader* raw = nullptr;
        check(zxdec_open_callbacks(total_size, fn, user_data, &raw));
        return Reader(raw);
    }

    zxdec_reader* get() const noexcept { return handle_.get(); }
    explicit operator bool() const noexcept { return bool(handle_); }
    zxdec_format format() const noexcept { return zxdec_get_format(handle_.get()); }

    zxdec_info info() const {
        zxdec_info out{};
        check(zxdec_get_info(handle_.get(), &out));
        return out;
    }

    std::span<const uint8_t> icc() const {
        const void* ptr = nullptr;
        size_t sz = 0;
        check(zxdec_get_icc(handle_.get(), &ptr, &sz));
        return {static_cast<const uint8_t*>(ptr), sz};
    }

    zxdec_display_metadata display_metadata() const {
        zxdec_display_metadata out{};
        check(zxdec_get_display_metadata(handle_.get(), &out));
        return out;
    }

    std::span<const uint8_t> exr_attributes() const {
        const void* ptr = nullptr;
        size_t sz = 0;
        check(zxdec_get_exr_attributes(handle_.get(), &ptr, &sz));
        return {static_cast<const uint8_t*>(ptr), sz};
    }

    std::span<const uint8_t> edit_tree() const {
        const void* ptr = nullptr;
        size_t sz = 0;
        check(zxdec_get_edit_tree(handle_.get(), &ptr, &sz));
        return {static_cast<const uint8_t*>(ptr), sz};
    }

    void read_image(std::span<uint8_t> dst, const zxdec_rect* region = nullptr,
                    size_t row_stride = 0, uint32_t threads = 0) const {
        check(zxdec_read_image(handle_.get(), region, dst.data(), dst.size(), row_stride, threads));
    }

    zxdec_layer_info layer_info(uint32_t layer_index) const {
        zxdec_layer_info out{};
        check(zxdec_get_layer_info(handle_.get(), layer_index, &out));
        return out;
    }

    std::pair<uint32_t, uint32_t> level_size(uint32_t layer_index, uint32_t level) const {
        uint32_t w = 0, h = 0;
        check(zxdec_get_level_size(handle_.get(), layer_index, level, &w, &h));
        return {w, h};
    }

    void read_layer(uint32_t layer_index, uint32_t level, std::span<uint8_t> dst,
                    const zxdec_rect* region = nullptr, size_t row_stride = 0,
                    uint32_t threads = 0) const {
        check(zxdec_read_layer(handle_.get(), layer_index, level, region,
                               dst.data(), dst.size(), row_stride, threads));
    }

    zxdec_hdr_channel hdr_channel(uint32_t channel_index) const {
        zxdec_hdr_channel out{};
        check(zxdec_hdr_get_channel(handle_.get(), channel_index, &out));
        return out;
    }

    void hdr_read_channels(std::span<const uint32_t> channels, std::span<uint8_t> dst,
                           const zxdec_rect* region = nullptr, uint32_t threads = 0) const {
        check(zxdec_hdr_read_channels(handle_.get(),
                                      channels.empty() ? nullptr : channels.data(),
                                      static_cast<uint32_t>(channels.size()),
                                      region, dst.data(), dst.size(), threads));
    }

    zxdec_raw_info raw_info() const {
        zxdec_raw_info out{};
        check(zxdec_raw_get_info(handle_.get(), &out));
        return out;
    }

    std::vector<uint16_t> raw_linearization_table() const {
        size_t count = 0;
        check(zxdec_raw_get_linearization_table(handle_.get(), nullptr, 0, &count));
        std::vector<uint16_t> table(count);
        if (count) check(zxdec_raw_get_linearization_table(handle_.get(), table.data(), count, &count));
        return table;
    }

    void raw_read_u16(std::span<uint16_t> dst, const zxdec_rect* region = nullptr,
                      uint32_t threads = 0) const {
        check(zxdec_raw_read_u16(handle_.get(), region, dst.data(), dst.size(), threads));
    }

    void raw_read_preview_rgb8(uint32_t mode, std::span<uint8_t> dst, uint32_t threads = 0) const {
        check(zxdec_raw_read_preview_rgb8(handle_.get(), mode, dst.data(), dst.size(), threads));
    }

    std::pair<zxdec_video_info, uint64_t> video_info() const {
        zxdec_video_info v{};
        uint64_t frames = 0;
        check(zxdec_video_get_info(handle_.get(), &v, &frames));
        return {v, frames};
    }

    zxdec_video_time video_frame_time(uint64_t frame_index) const {
        zxdec_video_time t{};
        check(zxdec_video_get_frame_time(handle_.get(), frame_index, &t));
        return t;
    }

    void video_read_frame(uint64_t frame_index, std::span<uint8_t> dst,
                          uint32_t plane_workers = 1) const {
        check(zxdec_video_read_frame(handle_.get(), frame_index, dst.data(), dst.size(), plane_workers));
    }

    zxdec_volume_info volume_info() const {
        zxdec_volume_info out{};
        check(zxdec_volume_get_info(handle_.get(), &out));
        return out;
    }

    void volume_read_rois(std::span<const zxdec_volume_roi> rois, std::span<uint16_t> dst,
                          uint32_t threads = 0) const {
        check(zxdec_volume_read_rois(handle_.get(), rois.data(), rois.size(),
                                     dst.data(), dst.size_bytes(), threads));
    }

    void volume_read_slice(zxdec_volume_axis axis, uint32_t slice_index,
                           std::span<uint16_t> dst, uint32_t threads = 0) const {
        check(zxdec_volume_read_slice(handle_.get(), axis, slice_index,
                                      dst.data(), dst.size_bytes(), threads));
    }

    void volume_read_full(std::span<uint16_t> dst, uint32_t threads = 0) const {
        check(zxdec_volume_read_full(handle_.get(), dst.data(), dst.size_bytes(), threads));
    }

    void volume_read_rois(std::span<const zxdec_volume_roi> rois, std::span<int16_t> dst,
                          uint32_t threads = 0) const {
        check(zxdec_volume_read_rois_typed(handle_.get(), rois.data(), rois.size(), ZXDEC_SAMPLE_I16,
                                           dst.data(), dst.size_bytes(), threads));
    }

    void volume_read_slice(zxdec_volume_axis axis, uint32_t slice_index,
                           std::span<int16_t> dst, uint32_t threads = 0) const {
        check(zxdec_volume_read_slice_typed(handle_.get(), axis, slice_index, ZXDEC_SAMPLE_I16,
                                            dst.data(), dst.size_bytes(), threads));
    }

    void volume_read_full(std::span<int16_t> dst, uint32_t threads = 0) const {
        check(zxdec_volume_read_full_typed(handle_.get(), ZXDEC_SAMPLE_I16,
                                           dst.data(), dst.size_bytes(), threads));
    }

private:
    struct Deleter {
        void operator()(zxdec_reader* p) const noexcept { zxdec_close(p); }
    };
    std::unique_ptr<zxdec_reader, Deleter> handle_;
};

class VideoBatch {
public:
    explicit VideoBatch(uint32_t workers = 0) {
        zxdec_video_batch* raw = nullptr;
        check(zxdec_video_batch_create(workers, &raw));
        handle_.reset(raw);
    }

    void read(std::span<const zxdec_video_batch_item> items, std::span<uint8_t> dst,
              size_t frame_stride = 0) const {
        check(zxdec_video_batch_read(handle_.get(), items.data(), items.size(),
                                     dst.data(), dst.size(), frame_stride));
    }

    zxdec_video_batch* get() const noexcept { return handle_.get(); }

private:
    struct Deleter {
        void operator()(zxdec_video_batch* p) const noexcept { zxdec_video_batch_destroy(p); }
    };
    std::unique_ptr<zxdec_video_batch, Deleter> handle_;
};

inline size_t video_frame_size(const zxdec_video_info& video) {
    size_t bytes = 0;
    check(zxdec_video_frame_size(&video, &bytes));
    return bytes;
}

inline void video_decode_packet(const zxdec_video_info& video, std::span<const uint8_t> packet,
                                std::span<uint8_t> dst, uint32_t plane_workers = 1) {
    check(zxdec_video_decode_packet(&video, packet.data(), packet.size(),
                                    dst.data(), dst.size(), plane_workers));
}

} // namespace zxdec
