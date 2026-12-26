// SPDX-License-Identifier: Apache-2.0
#include "oiio_contract_adapter.hpp"

#include <cstring>
#include <limits>
#include <stdexcept>

namespace oiio_contract {

namespace {

size_t bytes_for_sample_type(uint32_t st) noexcept {
    switch (st) {
    case ZXDEC_SAMPLE_U8: return 1u;
    case ZXDEC_SAMPLE_U16:
    case ZXDEC_SAMPLE_F16: return 2u;
    case ZXDEC_SAMPLE_F32:
    case ZXDEC_SAMPLE_U32: return 4u;
    default: return 0u;
    }
}

uint32_t sample_type_for_hdr_channel(uint32_t hdr_type) noexcept {
    switch (hdr_type) {
    case ZXDEC_HDR_HALF: return ZXDEC_SAMPLE_F16;
    case ZXDEC_HDR_FLOAT: return ZXDEC_SAMPLE_F32;
    default: return ZXDEC_SAMPLE_U32;
    }
}

size_t checked_mul(size_t a, size_t b) {
    if (a != 0 && b > std::numeric_limits<size_t>::max() / a) {
        throw std::overflow_error("Image buffer size overflow");
    }
    return a * b;
}

size_t checked_add(size_t a, size_t b) {
    if (b > std::numeric_limits<size_t>::max() - a) {
        throw std::overflow_error("Image buffer size overflow");
    }
    return a + b;
}

} // namespace

size_t ImageSpec::pixel_bytes() const noexcept {
    size_t total = 0;
    for (size_t cb : channel_bytes) total += cb;
    return total;
}

size_t ImageSpec::image_bytes(uint32_t w, uint32_t h) const {
    return checked_mul(checked_mul(static_cast<size_t>(w), static_cast<size_t>(h)), pixel_bytes());
}

size_t ImageSpec::plane_row_stride(size_t channel_index, uint32_t w) const {
    if (channel_index >= channel_bytes.size()) throw std::out_of_range("Channel index out of range");
    return checked_mul(static_cast<size_t>(w), channel_bytes[channel_index]);
}

size_t ImageSpec::plane_offset(size_t channel_index, uint32_t w, uint32_t h) const {
    if (channel_index >= channel_bytes.size()) throw std::out_of_range("Channel index out of range");
    const size_t pixels = checked_mul(static_cast<size_t>(w), static_cast<size_t>(h));
    size_t off = 0;
    for (size_t c = 0; c < channel_index; ++c) {
        off = checked_add(off, checked_mul(pixels, channel_bytes[c]));
    }
    return off;
}

bool convert_planar_to_interleaved(const ImageSpec& spec, uint32_t w, uint32_t h,
                                   const void* planar_src, size_t src_bytes,
                                   void* interleaved_dst, size_t dst_bytes,
                                   std::string& err_out) {
    if (!planar_src || !interleaved_dst || spec.channel_bytes.empty()) {
        err_out = "Invalid buffers or empty channel layout";
        return false;
    }
    size_t need = 0;
    try {
        need = spec.image_bytes(w, h);
    } catch (const std::exception& e) {
        err_out = e.what();
        return false;
    }
    if (src_bytes < need || dst_bytes < need) {
        err_out = "Planar or interleaved buffer smaller than spec.image_bytes(w, h)";
        return false;
    }
    const size_t n_pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    const size_t pix_stride = spec.pixel_bytes();
    const auto* src = static_cast<const uint8_t*>(planar_src);
    auto* dst = static_cast<uint8_t*>(interleaved_dst);

    size_t ch_dst_off = 0;
    for (size_t c = 0; c < spec.channel_bytes.size(); ++c) {
        const size_t cb = spec.channel_bytes[c];
        const uint8_t* plane = src + spec.plane_offset(c, w, h);
        for (size_t p = 0; p < n_pixels; ++p) {
            std::memcpy(dst + p * pix_stride + ch_dst_off, plane + p * cb, cb);
        }
        ch_dst_off += cb;
    }
    return true;
}

ZxImageInput::~ZxImageInput() { close(); }

void ZxImageInput::close() {
    if (reader_) {
        zxdec_close(reader_);
        reader_ = nullptr;
    }
    subimage_ = 0;
    miplevel_ = 0;
    spec_ = {};
}

bool ZxImageInput::open(const std::string& filename, ImageSpec& newspec) {
    close();
    if (zxdec_open_file(filename.c_str(), &reader_) != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    return seek_subimage(0, 0, newspec);
}

bool ZxImageInput::open_memory(const uint8_t* data, size_t size, ImageSpec& newspec) {
    close();
    if (zxdec_open_memory(data, size, &reader_) != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    return seek_subimage(0, 0, newspec);
}

bool ZxImageInput::populate_spec(int subimage, int miplevel, ImageSpec& out) {
    zxdec_info info{};
    if (zxdec_get_info(reader_, &info) != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    out = {};
    out.x = info.data_x;
    out.y = info.data_y;
    out.full_x = info.display_x;
    out.full_y = info.display_y;
    out.full_width = static_cast<int>(info.display_width ? info.display_width : info.width);
    out.full_height = static_cast<int>(info.display_height ? info.display_height : info.height);

    const void* icc_ptr = nullptr;
    size_t icc_sz = 0;
    if (zxdec_get_icc(reader_, &icc_ptr, &icc_sz) == ZXDEC_OK && icc_ptr && icc_sz) {
        const auto* b = static_cast<const uint8_t*>(icc_ptr);
        out.icc_profile.assign(b, b + icc_sz);
    }
    (void)zxdec_get_display_metadata(reader_, &out.display_meta);

    if (info.format == ZXDEC_FORMAT_ZXI) {
        if (subimage != 0 || miplevel != 0) {
            error_ = "ZXI has only subimage 0, miplevel 0";
            return false;
        }
        out.width = static_cast<int>(info.width);
        out.height = static_cast<int>(info.height);
        out.nchannels = static_cast<int>(info.channels);
        out.sample_type = info.sample_type;
        out.planar = false;
        out.subimages = 1;
        out.miplevels = 1;
        if (info.channels == 1) out.channelnames = {"Y"};
        else if (info.channels == 3) out.channelnames = {"R", "G", "B"};
        else out.channelnames = {"R", "G", "B", "A"};
        out.channelformats.assign(info.channels, info.sample_type);
        out.channel_bytes.assign(info.channels, bytes_for_sample_type(info.sample_type));
        return true;
    }

    if (info.format == ZXDEC_FORMAT_ZXIL) {
        out.subimages = static_cast<int>(info.layer_count);
        if (subimage < 0 || subimage >= out.subimages) {
            error_ = "ZXIL subimage out of range";
            return false;
        }
        zxdec_layer_info linfo{};
        if (zxdec_get_layer_info(reader_, static_cast<uint32_t>(subimage), &linfo) != ZXDEC_OK) {
            error_ = zxdec_last_error();
            return false;
        }
        out.miplevels = static_cast<int>(linfo.level_count);
        uint32_t lw = 0, lh = 0;
        if (zxdec_get_level_size(reader_, static_cast<uint32_t>(subimage),
                                 static_cast<uint32_t>(miplevel), &lw, &lh) != ZXDEC_OK) {
            error_ = zxdec_last_error();
            return false;
        }
        out.width = static_cast<int>(lw);
        out.height = static_cast<int>(lh);
        out.x = linfo.x;
        out.y = linfo.y;
        out.nchannels = static_cast<int>(linfo.channels);
        out.sample_type = linfo.sample_type;
        out.planar = false;
        if (linfo.channels == 1) out.channelnames = {"Y"};
        else if (linfo.channels == 3) out.channelnames = {"R", "G", "B"};
        else out.channelnames = {"R", "G", "B", "A"};
        out.channelformats.assign(linfo.channels, linfo.sample_type);
        out.channel_bytes.assign(linfo.channels, bytes_for_sample_type(linfo.sample_type));
        return true;
    }

    if (info.format == ZXDEC_FORMAT_ZXF) {
        if (subimage != 0 || miplevel != 0) {
            error_ = "ZXF has only subimage 0, miplevel 0";
            return false;
        }
        out.width = static_cast<int>(info.width);
        out.height = static_cast<int>(info.height);
        out.nchannels = static_cast<int>(info.channels);
        out.sample_type = info.sample_type;
        out.planar = true;
        out.channelnames.reserve(info.channels);
        out.channelformats.reserve(info.channels);
        out.channel_bytes.reserve(info.channels);
        for (uint32_t c = 0; c < info.channels; ++c) {
            zxdec_hdr_channel ch{};
            if (zxdec_hdr_get_channel(reader_, c, &ch) != ZXDEC_OK) {
                error_ = zxdec_last_error();
                return false;
            }
            const uint32_t cfmt = sample_type_for_hdr_channel(ch.type);
            out.channelnames.emplace_back(ch.name ? ch.name : "");
            out.channelformats.push_back(cfmt);
            out.channel_bytes.push_back(bytes_for_sample_type(cfmt));
        }
        const void* attr_ptr = nullptr;
        size_t attr_sz = 0;
        if (zxdec_get_exr_attributes(reader_, &attr_ptr, &attr_sz) == ZXDEC_OK && attr_ptr && attr_sz) {
            const auto* b = static_cast<const uint8_t*>(attr_ptr);
            out.exr_attributes.assign(b, b + attr_sz);
        }
        return true;
    }

    if (info.format == ZXDEC_FORMAT_ZXRAW) {
        if (subimage != 0 || miplevel != 0) {
            error_ = "ZXRAW has only subimage 0, miplevel 0";
            return false;
        }
        zxdec_raw_info ri{};
        if (zxdec_raw_get_info(reader_, &ri) != ZXDEC_OK) {
            error_ = zxdec_last_error();
            return false;
        }
        out.width = static_cast<int>(ri.width);
        out.height = static_cast<int>(ri.height);
        out.nchannels = static_cast<int>(ri.channels);
        out.sample_type = ZXDEC_SAMPLE_U16;
        out.planar = false;
        out.channelnames = (ri.channels == 1) ? std::vector<std::string>{"CFA"}
                                              : std::vector<std::string>{"R", "G", "B"};
        out.channelformats.assign(ri.channels, ZXDEC_SAMPLE_U16);
        out.channel_bytes.assign(ri.channels, bytes_for_sample_type(ZXDEC_SAMPLE_U16));
        return true;
    }

    error_ = "Unsupported format for OIIO image adapter";
    return false;
}

bool ZxImageInput::seek_subimage(int subimage, int miplevel, ImageSpec& newspec) {
    if (!reader_) {
        error_ = "Reader not open";
        return false;
    }
    ImageSpec spec{};
    if (!populate_spec(subimage, miplevel, spec)) return false;
    subimage_ = subimage;
    miplevel_ = miplevel;
    spec_ = spec;
    newspec = spec_;
    return true;
}

bool ZxImageInput::read_image(void* dst, size_t dst_bytes, uint32_t threads) {
    if (!reader_) { error_ = "Reader not open"; return false; }
    zxdec_status st = ZXDEC_ERR_UNSUPPORTED;
    switch (zxdec_get_format(reader_)) {
    case ZXDEC_FORMAT_ZXI:
        st = zxdec_read_image(reader_, nullptr, dst, dst_bytes, 0, threads);
        break;
    case ZXDEC_FORMAT_ZXIL:
        st = zxdec_read_layer(reader_, static_cast<uint32_t>(subimage_),
                              static_cast<uint32_t>(miplevel_), nullptr,
                              dst, dst_bytes, 0, threads);
        break;
    case ZXDEC_FORMAT_ZXF:
        st = zxdec_hdr_read_channels(reader_, nullptr, 0, nullptr, dst, dst_bytes, threads);
        break;
    case ZXDEC_FORMAT_ZXRAW:
        st = zxdec_raw_read_u16(reader_, nullptr, static_cast<uint16_t*>(dst),
                                dst_bytes / sizeof(uint16_t), threads);
        break;
    default:
        error_ = "Unsupported format in read_image";
        return false;
    }
    if (st != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    return true;
}

bool ZxImageInput::read_tile(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             void* dst, size_t dst_bytes, uint32_t threads) {
    if (!reader_) { error_ = "Reader not open"; return false; }
    const zxdec_rect roi{x, y, w, h};
    zxdec_status st = ZXDEC_ERR_UNSUPPORTED;
    switch (zxdec_get_format(reader_)) {
    case ZXDEC_FORMAT_ZXI:
        st = zxdec_read_image(reader_, &roi, dst, dst_bytes, 0, threads);
        break;
    case ZXDEC_FORMAT_ZXIL:
        st = zxdec_read_layer(reader_, static_cast<uint32_t>(subimage_),
                              static_cast<uint32_t>(miplevel_), &roi,
                              dst, dst_bytes, 0, threads);
        break;
    case ZXDEC_FORMAT_ZXF:
        st = zxdec_hdr_read_channels(reader_, nullptr, 0, &roi, dst, dst_bytes, threads);
        break;
    case ZXDEC_FORMAT_ZXRAW:
        st = zxdec_raw_read_u16(reader_, &roi, static_cast<uint16_t*>(dst),
                                dst_bytes / sizeof(uint16_t), threads);
        break;
    default:
        error_ = "Unsupported format in read_tile";
        return false;
    }
    if (st != ZXDEC_OK) {
        error_ = zxdec_last_error();
        return false;
    }
    return true;
}

} // namespace oiio_contract
