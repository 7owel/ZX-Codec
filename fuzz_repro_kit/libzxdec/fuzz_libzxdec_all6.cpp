// SPDX-License-Identifier: Apache-2.0
// Public libFuzzer harness covering the Apache-2.0 C++20 multi-core SIMD decoder (`libzxdec`)
// across all 6 public formats (ZXI, ZXIL, ZXF2, ZXV1, ZXRAW, ZXV3D), metadata queries,
// ROI/stride boundary paths, and strict resource cleanup under ASan + UBSan + LSan.

#include "zxdec/zxdec.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

constexpr size_t kMaxFuzzBufferBytes = 8u * 1024u * 1024u; // 8 MiB per decode to keep fuzzing fast

bool safe_mul(size_t a, size_t b, size_t& out) noexcept {
    if (a != 0u && b > SIZE_MAX / a) return false;
    out = a * b;
    return true;
}

void exercise_metadata(const zxdec_reader* r) {
    const void* ptr = nullptr;
    size_t sz = 0;
    (void)zxdec_get_icc(r, &ptr, &sz);
    zxdec_display_metadata dm{};
    (void)zxdec_get_display_metadata(r, &dm);
    (void)zxdec_get_exr_attributes(r, &ptr, &sz);
    (void)zxdec_get_edit_tree(r, &ptr, &sz);
}

void exercise_zxi(const zxdec_reader* r, const zxdec_info& info, uint8_t selector) {
    const size_t bps = (info.bit_depth <= 8u) ? 1u : 2u;
    size_t row = 0, total = 0;
    if (!safe_mul(size_t(info.width), size_t(info.channels) * bps, row)) return;
    if (!safe_mul(row, size_t(info.height), total) || total == 0u || total > kMaxFuzzBufferBytes) return;

    std::vector<uint8_t> buf(total);
    (void)zxdec_read_image(r, nullptr, buf.data(), buf.size(), 0u, 1u);

    // Exercise ROI + padded row_stride contract
    if (info.width > 1u && info.height > 1u) {
        const uint32_t rx = uint32_t(selector & 7u) % info.width;
        const uint32_t ry = uint32_t((selector >> 3) & 7u) % info.height;
        const uint32_t rw = std::min(info.width - rx, 32u);
        const uint32_t rh = std::min(info.height - ry, 32u);
        const zxdec_rect roi{rx, ry, rw, rh};
        const size_t roi_row = size_t(rw) * size_t(info.channels) * bps;
        const size_t pad = 37u;
        const size_t stride = roi_row + pad;
        std::vector<uint8_t> rbuf(stride * rh, uint8_t(0xA5));
        (void)zxdec_read_image(r, &roi, rbuf.data(), rbuf.size(), stride, 1u);
    }
}

void exercise_zxil(const zxdec_reader* r, const zxdec_info& info, uint8_t selector) {
    const uint32_t max_layers = std::min(info.layer_count, 4u);
    for (uint32_t i = 0; i < max_layers; ++i) {
        zxdec_layer_info li{};
        if (zxdec_get_layer_info(r, i, &li) != ZXDEC_OK) continue;
        uint32_t lw = 0, lh = 0;
        const uint32_t level = (li.level_count > 1u && (selector & 1u)) ? 1u : 0u;
        if (zxdec_get_level_size(r, i, level, &lw, &lh) != ZXDEC_OK || lw == 0u || lh == 0u) continue;
        const size_t bps = (li.sample_type == ZXDEC_SAMPLE_U8) ? 1u : 2u;
        size_t row = 0, total = 0;
        if (!safe_mul(size_t(lw), size_t(li.channels) * bps, row)) continue;
        if (!safe_mul(row, size_t(lh), total) || total == 0u || total > kMaxFuzzBufferBytes) continue;
        const size_t pad = (selector & 2u) ? 19u : 0u;
        const size_t stride = pad ? (row + pad) : 0u;
        const size_t alloc_bytes = stride ? (stride * lh) : total;
        if (alloc_bytes > kMaxFuzzBufferBytes) continue;
        std::vector<uint8_t> buf(alloc_bytes);
        (void)zxdec_read_layer(r, i, level, nullptr, buf.data(), buf.size(), stride, 1u);
    }
}

void exercise_zxf(const zxdec_reader* r, const zxdec_info& info, uint8_t selector) {
    size_t total = 0;
    const uint32_t ch_n = std::min(info.channels, 16u);
    for (uint32_t c = 0; c < ch_n; ++c) {
        zxdec_hdr_channel ch{};
        if (zxdec_hdr_get_channel(r, c, &ch) != ZXDEC_OK) return;
        const size_t unit = (ch.type == ZXDEC_HDR_HALF) ? 2u : 4u;
        size_t px = 0, ch_bytes = 0;
        if (!safe_mul(size_t(info.width), size_t(info.height), px) ||
            !safe_mul(px, unit, ch_bytes) || ch_bytes > kMaxFuzzBufferBytes - total) {
            return;
        }
        total += ch_bytes;
    }
    if (total == 0u || total > kMaxFuzzBufferBytes) return;
    std::vector<uint8_t> buf(total);
    if (info.channels <= 16u) {
        (void)zxdec_hdr_read_channels(r, nullptr, 0u, nullptr, buf.data(), buf.size(), 1u);
    } else {
        const uint32_t c0 = uint32_t(selector) % info.channels;
        (void)zxdec_hdr_read_channels(r, &c0, 1u, nullptr, buf.data(), buf.size(), 1u);
    }
}

void exercise_zxv1(const zxdec_reader* r, uint8_t selector) {
    zxdec_video_info vi{};
    uint64_t frames = 0;
    size_t fbytes = 0;
    if (zxdec_video_get_info(r, &vi, &frames) != ZXDEC_OK) return;
    zxdec_video_timecode tc{};
    char reel[256] = {};
    uint32_t pcm_tracks = 0;
    (void)zxdec_video_get_mastering(r, &tc, reel, &pcm_tracks);
    if (zxdec_video_frame_size(&vi, &fbytes) != ZXDEC_OK || fbytes == 0u || fbytes > kMaxFuzzBufferBytes) return;
    if (frames > 0u) {
        const uint64_t idx = uint64_t(selector) % std::min<uint64_t>(frames, 4u);
        zxdec_video_time ft{};
        (void)zxdec_video_get_frame_time(r, idx, &ft);
        std::vector<uint8_t> buf(fbytes);
        (void)zxdec_video_read_frame(r, idx, buf.data(), buf.size(), 1u);
    }
}

void exercise_zxraw(const zxdec_reader* r, uint8_t selector) {
    zxdec_raw_info ri{};
    if (zxdec_raw_get_info(r, &ri) != ZXDEC_OK) return;
    size_t elems = 0, bytes = 0;
    if (!safe_mul(size_t(ri.width), size_t(ri.height), elems) ||
        !safe_mul(elems, size_t(ri.channels), elems) ||
        !safe_mul(elems, sizeof(uint16_t), bytes) ||
        bytes == 0u || bytes > kMaxFuzzBufferBytes) {
        return;
    }
    std::vector<uint16_t> raw(elems);
    (void)zxdec_raw_read_u16(r, nullptr, raw.data(), raw.size(), 1u);
    size_t lut_n = 0;
    (void)zxdec_raw_get_linearization_table(r, nullptr, 0u, &lut_n);
    if (ri.half_width > 0u && ri.half_height > 0u) {
        size_t pbytes = 0;
        if (safe_mul(size_t(ri.half_width), size_t(ri.half_height) * 3u, pbytes) && pbytes <= kMaxFuzzBufferBytes) {
            std::vector<uint8_t> prev(pbytes);
            const uint32_t mode = (selector & 1u) ? ZXDEC_RAW_PREVIEW_MALVAR : ZXDEC_RAW_PREVIEW_HALF;
            (void)zxdec_raw_read_preview_rgb8(r, mode, prev.data(), prev.size(), 1u);
        }
    }
}

void exercise_zxv3d(const zxdec_reader* r, uint8_t selector) {
    zxdec_volume_info vi{};
    if (zxdec_volume_get_info(r, &vi) != ZXDEC_OK) return;
    if (vi.depth == 0u || vi.height == 0u || vi.width == 0u) return;

    // Exercise one orthogonal slice
    const zxdec_volume_axis axis = zxdec_volume_axis(selector % 3u);
    const uint32_t axis_len = (axis == ZXDEC_AXIS_XY) ? vi.depth : ((axis == ZXDEC_AXIS_XZ) ? vi.height : vi.width);
    const uint32_t out_w = (axis == ZXDEC_AXIS_YZ) ? vi.height : vi.width;
    const uint32_t out_h = (axis == ZXDEC_AXIS_XY) ? vi.height : vi.depth;
    size_t s_elems = 0, s_bytes = 0;
    if (safe_mul(size_t(out_w), size_t(out_h), s_elems) &&
        safe_mul(s_elems, sizeof(uint16_t), s_bytes) &&
        s_bytes > 0u && s_bytes <= kMaxFuzzBufferBytes) {
        std::vector<uint16_t> sbuf(s_elems);
        (void)zxdec_volume_read_slice(r, axis, uint32_t(selector) % axis_len, sbuf.data(), s_bytes, 1u);
    }

    // Exercise bounded full-volume decode (with oversized buffer contract)
    size_t v_elems = 0, v_bytes = 0;
    if (safe_mul(size_t(vi.depth), size_t(vi.height), v_elems) &&
        safe_mul(v_elems, size_t(vi.width), v_elems) &&
        safe_mul(v_elems, sizeof(uint16_t), v_bytes) &&
        v_bytes > 0u && v_bytes <= kMaxFuzzBufferBytes) {
        std::vector<uint16_t> full(v_elems + 16u);
        (void)zxdec_volume_read_full(r, full.data(), full.size() * sizeof(uint16_t), 1u);
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (!data || size == 0u) return 0;

    // 1. Always exercise stateless probe
    (void)zxdec_probe_bytes(data, size);

    // 2. Exercise unified container open & all 6 format decode paths
    zxdec_reader* r = nullptr;
    if (zxdec_open_memory(data, size, &r) == ZXDEC_OK && r) {
        zxdec_info info{};
        if (zxdec_get_info(r, &info) == ZXDEC_OK) {
            exercise_metadata(r);
            const uint8_t selector = data[size - 1u];
            switch (info.format) {
            case ZXDEC_FORMAT_ZXI: exercise_zxi(r, info, selector); break;
            case ZXDEC_FORMAT_ZXIL: exercise_zxil(r, info, selector); break;
            case ZXDEC_FORMAT_ZXF: exercise_zxf(r, info, selector); break;
            case ZXDEC_FORMAT_ZXV1: exercise_zxv1(r, selector); break;
            case ZXDEC_FORMAT_ZXRAW: exercise_zxraw(r, selector); break;
            case ZXDEC_FORMAT_ZXV3D: exercise_zxv3d(r, selector); break;
            default: break;
            }
        }
        zxdec_close(r);
    }

    // 3. Also exercise stateless ZXV1 packet decode path on small payloads
    if (size >= 8u && size <= 512u * 1024u) {
        zxdec_video_info vi{};
        vi.width = 64u;
        vi.height = 64u;
        vi.time_num = 1u;
        vi.time_den = 24u;
        std::memcpy(vi.pix_fmt, "rgba64le", 9u);
        size_t fbytes = 0;
        if (zxdec_video_frame_size(&vi, &fbytes) == ZXDEC_OK && fbytes <= kMaxFuzzBufferBytes) {
            std::vector<uint8_t> fbuf(fbytes);
            (void)zxdec_video_decode_packet(&vi, data, size, fbuf.data(), fbuf.size(), 1u);
        }
    }
    return 0;
}
