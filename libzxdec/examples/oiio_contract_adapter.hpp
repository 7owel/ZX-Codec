// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxdec/zxdec.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace oiio_contract {

struct ImageSpec {
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
    int full_width = 0;
    int full_height = 0;
    int full_x = 0;
    int full_y = 0;
    int nchannels = 0;
    uint32_t sample_type = 0;            // Uniform sample type (or channel 0 type when mixed-precision)
    bool planar = false;                 // True for planar ZXF channel buffers; false for interleaved pixel buffers
    int subimages = 1;
    int miplevels = 1;
    std::vector<std::string> channelnames;
    std::vector<uint32_t> channelformats; // Per-channel ZXDEC_SAMPLE_* type (1:1 with channelnames)
    std::vector<size_t> channel_bytes;    // Per-channel bytes per sample (1, 2, or 4)
    std::vector<uint8_t> icc_profile;
    std::vector<uint8_t> exr_attributes;
    zxdec_display_metadata display_meta{};

    size_t pixel_bytes() const noexcept;
    size_t image_bytes(uint32_t w, uint32_t h) const;
    size_t plane_row_stride(size_t channel_index, uint32_t w) const;
    size_t plane_offset(size_t channel_index, uint32_t w, uint32_t h) const;
};

// Convert planar mixed-precision or homogeneous channel planes (such as ZXF output)
// into a tightly packed interleaved host pixel buffer matching ImageSpec::channel_bytes.
bool convert_planar_to_interleaved(const ImageSpec& spec, uint32_t w, uint32_t h,
                                   const void* planar_src, size_t src_bytes,
                                   void* interleaved_dst, size_t dst_bytes,
                                   std::string& err_out);

// Minimal OpenImageIO ImageInput contract adapter linking ONLY libzxdec.
class ZxImageInput {
public:
    ZxImageInput() = default;
    ~ZxImageInput();

    ZxImageInput(const ZxImageInput&) = delete;
    ZxImageInput& operator=(const ZxImageInput&) = delete;

    bool open(const std::string& filename, ImageSpec& newspec);
    bool open_memory(const uint8_t* data, size_t size, ImageSpec& newspec);
    bool seek_subimage(int subimage, int miplevel, ImageSpec& newspec);
    bool read_image(void* dst, size_t dst_bytes, uint32_t threads = 0);
    bool read_tile(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                   void* dst, size_t dst_bytes, uint32_t threads = 0);
    void close();

    const std::string& last_error() const noexcept { return error_; }
    zxdec_format format() const noexcept { return reader_ ? zxdec_get_format(reader_) : zxdec_format(ZXDEC_FORMAT_UNKNOWN); }

private:
    bool populate_spec(int subimage, int miplevel, ImageSpec& out);

    zxdec_reader* reader_ = nullptr;
    int subimage_ = 0;
    int miplevel_ = 0;
    ImageSpec spec_{};
    std::string error_;
};

} // namespace oiio_contract
