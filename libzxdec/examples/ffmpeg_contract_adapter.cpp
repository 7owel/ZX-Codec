// SPDX-License-Identifier: Apache-2.0
// FFmpeg integration notice: Apache-2.0 is incompatible with FFmpeg's default
// LGPL-2.1/GPL-2 license mode; configure upstream FFmpeg with `--enable-version3`.
#include "ffmpeg_contract_adapter.hpp"

#include <cstring>
#include <limits>
#include <memory>
#include <new>

namespace ffmpeg_contract {

namespace {

struct BatchDeleter {
    void operator()(zxdec_video_batch* b) const noexcept {
        if (b) zxdec_video_batch_destroy(b);
    }
};
using BatchPtr = std::unique_ptr<zxdec_video_batch, BatchDeleter>;

bool mul_size_checked(uint64_t a, size_t b, size_t& out) noexcept {
    constexpr uint64_t max_sz = static_cast<uint64_t>(std::numeric_limits<size_t>::max());
    if (a > max_sz) return false;
    const size_t sa = static_cast<size_t>(a);
    if (sa != 0 && b > std::numeric_limits<size_t>::max() / sa) return false;
    out = sa * b;
    return true;
}

} // namespace

Zxv1DecoderContext::~Zxv1DecoderContext() { close(); }

void Zxv1DecoderContext::close() {
    if (reader_) {
        zxdec_close(reader_);
        reader_ = nullptr;
    }
    video_ = {};
    frame_count_ = 0;
    frame_bytes_ = 0;
    last_status_ = ZXDEC_OK;
    error_.clear();
}

bool Zxv1DecoderContext::init_after_open() {
    if (zxdec_get_format(reader_) != ZXDEC_FORMAT_ZXV1) {
        close();
        last_status_ = ZXDEC_ERR_UNSUPPORTED;
        error_ = "Input is not a ZXV1 container";
        return false;
    }
    zxdec_status st = zxdec_video_get_info(reader_, &video_, &frame_count_);
    if (st == ZXDEC_OK) st = zxdec_video_frame_size(&video_, &frame_bytes_);
    if (st != ZXDEC_OK) {
        const std::string err = zxdec_last_error();
        close();
        last_status_ = st;
        error_ = err;
        return false;
    }
    last_status_ = ZXDEC_OK;
    error_.clear();
    return true;
}

bool Zxv1DecoderContext::open_container_file(const std::string& utf8_path) {
    close();
    const zxdec_status st = zxdec_open_file(utf8_path.c_str(), &reader_);
    if (st != ZXDEC_OK) {
        last_status_ = st;
        error_ = zxdec_last_error();
        return false;
    }
    return init_after_open();
}

bool Zxv1DecoderContext::open_container_memory(const uint8_t* data, size_t size) {
    close();
    const zxdec_status st = zxdec_open_memory(data, size, &reader_);
    if (st != ZXDEC_OK) {
        last_status_ = st;
        error_ = zxdec_last_error();
        return false;
    }
    return init_after_open();
}

bool Zxv1DecoderContext::decode_container_frame(uint64_t frame_index, AVFrameBuffer& out,
                                                uint32_t plane_workers) {
    if (!reader_) {
        last_status_ = ZXDEC_ERR_INVALID_ARGUMENT;
        error_ = "Context not open";
        return false;
    }
    zxdec_video_time t{};
    const zxdec_status st_time = zxdec_video_get_frame_time(reader_, frame_index, &t);
    if (st_time != ZXDEC_OK) {
        last_status_ = st_time;
        error_ = zxdec_last_error();
        return false;
    }
    out.pts = t.pts;
    out.duration = t.duration;
    out.width = video_.width;
    out.height = video_.height;
    out.pix_fmt = video_.pix_fmt;
    out.data.resize(frame_bytes_);
    last_status_ = zxdec_video_read_frame(reader_, frame_index, out.data.data(), out.data.size(), plane_workers);
    if (last_status_ != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    error_.clear();
    return true;
}

bool Zxv1DecoderContext::decode_container_batch(uint64_t start_frame, uint64_t count,
                                                std::vector<uint8_t>& out_contiguous,
                                                uint32_t batch_workers) {
    if (!reader_) {
        last_status_ = ZXDEC_ERR_INVALID_ARGUMENT;
        error_ = "Context not open";
        return false;
    }
    if (start_frame > frame_count_ || count > frame_count_ - start_frame) {
        last_status_ = ZXDEC_ERR_INVALID_ARGUMENT;
        error_ = "Requested batch frame range exceeds container frame_count";
        return false;
    }
    if (count == 0) {
        out_contiguous.clear();
        last_status_ = ZXDEC_OK;
        error_.clear();
        return true;
    }
    size_t total_bytes = 0;
    if (!mul_size_checked(count, frame_bytes_, total_bytes)) {
        last_status_ = ZXDEC_ERR_INVALID_ARGUMENT;
        error_ = "Batch output byte size overflow";
        return false;
    }
    const size_t n_items = static_cast<size_t>(count);

    zxdec_video_batch* raw_batch = nullptr;
    const zxdec_status st_create = zxdec_video_batch_create(batch_workers, &raw_batch);
    if (st_create != ZXDEC_OK) {
        last_status_ = st_create;
        error_ = zxdec_last_error();
        return false;
    }
    BatchPtr batch(raw_batch);

    try {
        std::vector<zxdec_video_batch_item> items(n_items);
        for (size_t i = 0; i < n_items; ++i) {
            items[i] = {reader_, start_frame + static_cast<uint64_t>(i)};
        }
        out_contiguous.resize(total_bytes);
        const zxdec_status st = zxdec_video_batch_read(
            batch.get(), items.data(), items.size(), out_contiguous.data(), out_contiguous.size(), frame_bytes_);
        last_status_ = st;
        if (st != ZXDEC_OK) {
            error_ = zxdec_last_error();
            return false;
        }
        error_.clear();
        return true;
    } catch (const std::bad_alloc&) {
        last_status_ = ZXDEC_ERR_OUT_OF_MEMORY;
        error_ = "Out of memory allocating batch output buffer";
        return false;
    }
}

bool Zxv1DecoderContext::decode_stateless_packet(const zxdec_video_info& video,
                                                 const uint8_t* packet, size_t packet_size,
                                                 std::vector<uint8_t>& out, uint32_t plane_workers,
                                                 std::string& err_out,
                                                 zxdec_status* status_out) {
    size_t need = 0;
    const zxdec_status st_sz = zxdec_video_frame_size(&video, &need);
    if (st_sz != ZXDEC_OK) {
        if (status_out) *status_out = st_sz;
        err_out = zxdec_last_error();
        return false;
    }
    out.resize(need);
    const zxdec_status st = zxdec_video_decode_packet(&video, packet, packet_size, out.data(), out.size(), plane_workers);
    if (status_out) *status_out = st;
    if (st != ZXDEC_OK) {
        err_out = zxdec_last_error();
        return false;
    }
    err_out.clear();
    return true;
}

} // namespace ffmpeg_contract
