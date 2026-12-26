// SPDX-License-Identifier: Apache-2.0
#pragma once

// FFmpeg License Compatibility Note:
// libzxdec is licensed under the Apache License, Version 2.0, which is NOT
// compatible with FFmpeg's default LGPL-2.1 or GPL-2 build configurations.
// Upstream FFmpeg integrations linking libzxdec MUST configure FFmpeg with
// `--enable-version3` (selecting LGPL-3.0 or GPL-3.0).

#include "zxdec/zxdec.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ffmpeg_contract {

struct AVFrameBuffer {
    int64_t pts = 0;
    int64_t duration = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    std::string pix_fmt;
    std::vector<uint8_t> data;
};

// Minimal FFmpeg AVFormat + AVCodec contract adapter linking ONLY libzxdec.
class Zxv1DecoderContext {
public:
    Zxv1DecoderContext() = default;
    ~Zxv1DecoderContext();

    Zxv1DecoderContext(const Zxv1DecoderContext&) = delete;
    Zxv1DecoderContext& operator=(const Zxv1DecoderContext&) = delete;

    bool open_container_file(const std::string& utf8_path);
    bool open_container_memory(const uint8_t* data, size_t size);
    void close();

    uint64_t frame_count() const noexcept { return frame_count_; }
    const zxdec_video_info& stream_info() const noexcept { return video_; }
    size_t frame_bytes() const noexcept { return frame_bytes_; }
    const std::string& last_error() const noexcept { return error_; }
    zxdec_status last_status() const noexcept { return last_status_; }

    // Container frame decode (AVFormat demux + AVCodec decode).
    bool decode_container_frame(uint64_t frame_index, AVFrameBuffer& out, uint32_t plane_workers = 1);

    // Multi-core batch container decode (for NLE / timeline scrubbing).
    bool decode_container_batch(uint64_t start_frame, uint64_t count,
                                std::vector<uint8_t>& out_contiguous, uint32_t batch_workers = 4);

    // Stateless packet decode (pure FFmpeg AVCodec::decode path).
    static bool decode_stateless_packet(const zxdec_video_info& video,
                                        const uint8_t* packet, size_t packet_size,
                                        std::vector<uint8_t>& out, uint32_t plane_workers,
                                        std::string& err_out,
                                        zxdec_status* status_out = nullptr);

private:
    bool init_after_open();

    zxdec_reader* reader_ = nullptr;
    zxdec_video_info video_{};
    uint64_t frame_count_ = 0;
    size_t frame_bytes_ = 0;
    zxdec_status last_status_ = ZXDEC_OK;
    std::string error_;
};

} // namespace ffmpeg_contract
