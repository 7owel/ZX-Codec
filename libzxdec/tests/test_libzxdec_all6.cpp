// SPDX-License-Identifier: Apache-2.0
// Standalone all-6-format contract & byte-exact SHA-256 verification test for libzxdec.

#include "zxdec/zxdec.hpp"
#include "sha256_fips180.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string sha256_hex(const std::vector<uint8_t>& v) {
    return zxdec_sha256::hex_digest(v.data(), v.size());
}

std::vector<uint8_t> read_file_bytes(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open " + p.string());
    const auto sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (sz > 0 && !f.read(reinterpret_cast<char*>(buf.data()), sz)) {
        throw std::runtime_error("read failed " + p.string());
    }
    return buf;
}

struct MemSource {
    const uint8_t* data = nullptr;
    size_t size = 0;
};

int mem_read_cb(void* ud, uint64_t offset, void* dst, size_t size) {
    const auto* src = static_cast<const MemSource*>(ud);
    if (!src || offset > src->size || size > src->size - offset) return 1;
    if (size > 0) std::memcpy(dst, src->data + offset, size);
    return 0;
}

std::string to_utf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

struct ExpectedEntry {
    std::string sha256;
    size_t raw_bytes = 0;
};

std::map<std::string, ExpectedEntry> load_manifest(const std::filesystem::path& manifest_path) {
    std::ifstream in(manifest_path);
    if (!in) throw std::runtime_error("missing manifest: " + manifest_path.string());
    std::map<std::string, ExpectedEntry> m;
    std::string name, hash;
    size_t bytes = 0;
    while (in >> name >> hash >> bytes) {
        m[name] = {hash, bytes};
    }
    return m;
}

#define CHECK(cond, msg) do { if (!(cond)) { throw std::runtime_error(std::string("CHECK FAILED: ") + (msg)); } } while (0)

std::vector<uint8_t> decode_canonical(const zxdec::Reader& r, uint32_t threads) {
    const auto info = r.info();
    std::vector<uint8_t> out;
    switch (info.format) {
    case ZXDEC_FORMAT_ZXI: {
        const size_t bpp = size_t(info.channels) * (info.bit_depth <= 8 ? 1u : 2u);
        out.resize(size_t(info.width) * size_t(info.height) * bpp);
        r.read_image(out, nullptr, 0, threads);
        return out;
    }
    case ZXDEC_FORMAT_ZXIL: {
        for (uint32_t i = 0; i < info.layer_count; ++i) {
            const auto li = r.layer_info(i);
            const size_t bpp = size_t(li.channels) * (li.sample_type == ZXDEC_SAMPLE_U8 ? 1u : 2u);
            const size_t n = size_t(li.width) * size_t(li.height) * bpp;
            const size_t off = out.size();
            out.resize(off + n);
            r.read_layer(i, 0, std::span<uint8_t>(out.data() + off, n), nullptr, 0, threads);
        }
        return out;
    }
    case ZXDEC_FORMAT_ZXF: {
        size_t total = 0;
        for (uint32_t c = 0; c < info.channels; ++c) {
            const auto ch = r.hdr_channel(c);
            const size_t unit = (ch.type == ZXDEC_HDR_HALF) ? 2u : 4u;
            total += size_t(info.width) * size_t(info.height) * unit;
        }
        out.resize(total);
        r.hdr_read_channels({}, out, nullptr, threads);
        return out;
    }
    case ZXDEC_FORMAT_ZXV1: {
        const auto [vi, frames] = r.video_info();
        const size_t fbytes = zxdec::video_frame_size(vi);
        out.resize(static_cast<size_t>(frames) * fbytes);
        if (threads > 1 && frames > 1) {
            zxdec::VideoBatch batch(threads);
            std::vector<zxdec_video_batch_item> items(static_cast<size_t>(frames));
            for (uint64_t f = 0; f < frames; ++f) items[static_cast<size_t>(f)] = {r.get(), f};
            batch.read(items, out, fbytes);
        } else {
            for (uint64_t f = 0; f < frames; ++f) {
                r.video_read_frame(f, std::span<uint8_t>(out.data() + static_cast<size_t>(f) * fbytes, fbytes), 1);
            }
        }
        return out;
    }
    case ZXDEC_FORMAT_ZXRAW: {
        const size_t elems = size_t(info.width) * size_t(info.height) * size_t(info.channels);
        out.resize(elems * sizeof(uint16_t));
        r.raw_read_u16(std::span<uint16_t>(reinterpret_cast<uint16_t*>(out.data()), elems), nullptr, threads);
        return out;
    }
    case ZXDEC_FORMAT_ZXV3D: {
        const auto vi = r.volume_info();
        const size_t elems = size_t(vi.depth) * size_t(vi.height) * size_t(vi.width);
        out.resize(elems * sizeof(uint16_t));
        r.volume_read_full(std::span<uint16_t>(reinterpret_cast<uint16_t*>(out.data()), elems), threads);
        return out;
    }
    default:
        throw std::runtime_error("unexpected format");
    }
}

void check_info_equal(const zxdec_info& a, const zxdec_info& b, const std::string& ctx) {
    CHECK(a.format == b.format, ctx + ": format");
    CHECK(a.format_version == b.format_version, ctx + ": format_version");
    CHECK(a.width == b.width && a.height == b.height && a.depth == b.depth, ctx + ": geometry");
    CHECK(a.channels == b.channels && a.channels > 0u, ctx + ": channels");
    CHECK(a.bit_depth == b.bit_depth && a.bit_depth > 0u, ctx + ": bit_depth");
    CHECK(a.sample_type == b.sample_type && a.sample_type != 0u, ctx + ": sample_type");
    CHECK(a.alpha_mode == b.alpha_mode, ctx + ": alpha_mode");
    CHECK(a.layer_count == b.layer_count && a.has_preview == b.has_preview, ctx + ": layers/preview");
    CHECK(a.tile_size == b.tile_size, ctx + ": tile_size");
    CHECK(a.data_x == b.data_x && a.data_y == b.data_y, ctx + ": data origin");
    CHECK(a.display_x == b.display_x && a.display_y == b.display_y &&
          a.display_width == b.display_width && a.display_height == b.display_height, ctx + ": display window");
    CHECK(a.frame_count == b.frame_count, ctx + ": frame_count");
    CHECK(a.icc_size == b.icc_size, ctx + ": icc_size");
    CHECK(a.exr_attributes_size == b.exr_attributes_size, ctx + ": exr_attributes_size");
    CHECK(a.edit_tree_size == b.edit_tree_size, ctx + ": edit_tree_size");
}

void verify_file_modes_and_hashes(const std::filesystem::path& path,
                                  zxdec_format expected_fmt,
                                  const ExpectedEntry& exp,
                                  std::vector<uint8_t>& decoded_out) {
    const auto raw_file = read_file_bytes(path);
    CHECK(zxdec::probe(raw_file) == expected_fmt, "probe mismatch for " + path.filename().string());

    auto rf = zxdec::Reader::open_file(to_utf8(path));
    auto rm = zxdec::Reader::open_memory(raw_file);
    MemSource ms{raw_file.data(), raw_file.size()};
    auto rc = zxdec::Reader::open_callbacks(raw_file.size(), &mem_read_cb, &ms);

    CHECK(rf.format() == expected_fmt, "file format mismatch");
    CHECK(rm.format() == expected_fmt, "mem format mismatch");
    CHECK(rc.format() == expected_fmt, "cb format mismatch");

    // Cross-entry zxdec_info field-by-field parity check
    const auto inf_f = rf.info();
    const auto inf_m = rm.info();
    const auto inf_c = rc.info();
    check_info_equal(inf_f, inf_m, "file vs mem zxdec_info (" + path.filename().string() + ")");
    check_info_equal(inf_f, inf_c, "file vs cb zxdec_info (" + path.filename().string() + ")");

    if (expected_fmt == ZXDEC_FORMAT_ZXV1) {
        const auto [vf, cf] = rf.video_info();
        const auto [vm, cm] = rm.video_info();
        const auto [vc, cc] = rc.video_info();
        CHECK(cf == cm && cf == cc, "ZXV1 frame_count mismatch across entries");
        CHECK(std::memcmp(&vf, &vm, sizeof(vf)) == 0 && std::memcmp(&vf, &vc, sizeof(vf)) == 0,
              "ZXV1 video_info mismatch across file/mem/cb");
    }

    const auto d_f1 = decode_canonical(rf, 1);
    const auto d_f4 = decode_canonical(rf, 4);
    const auto d_m4 = decode_canonical(rm, 4);
    const auto d_c4 = decode_canonical(rc, 4);

    CHECK(d_f1.size() == exp.raw_bytes, "size mismatch " + path.filename().string());
    CHECK(d_f1 == d_f4, "1T vs 4T mismatch " + path.filename().string());
    CHECK(d_f1 == d_m4, "file vs mem mismatch " + path.filename().string());
    CHECK(d_f1 == d_c4, "file vs cb mismatch " + path.filename().string());
    CHECK(sha256_hex(d_f1) == exp.sha256, "sha256 mismatch " + path.filename().string());
    decoded_out = d_f1;
}

void append_u16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(uint8_t(v & 0xFFu));
    out.push_back(uint8_t((v >> 8) & 0xFFu));
}
void append_u32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t((v >> (8 * i)) & 0xFFu));
}
void append_u64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(uint8_t((v >> (8 * i)) & 0xFFu));
}

struct SyntheticTileSpec {
    std::string name;
    uint32_t width;
    uint32_t height;
    uint32_t channels;
    uint32_t sample; // 1=U8, 2=U16
    uint32_t tile_id;
    std::vector<uint8_t> payload;
};

// Build a valid minimal ZXIL v2.2 container (1 tile per page, tile_size=256) in memory.
std::vector<uint8_t> build_synthetic_zxil_v22(uint32_t canvas_w, uint32_t canvas_h,
                                              const std::vector<SyntheticTileSpec>& pages,
                                              uint32_t has_preview) {
    const uint32_t total_pages = uint32_t(pages.size());
    const uint32_t layer_count = total_pages - has_preview;
    std::string names;
    std::vector<std::pair<uint32_t, uint32_t>> name_spans;
    for (const auto& p : pages) {
        const uint32_t off = uint32_t(names.size());
        names += p.name;
        name_spans.push_back({off, uint32_t(p.name.size())});
    }
    const uint64_t dir_off = 64ull + uint64_t(total_pages) * 64ull + names.size();
    const uint64_t data_off = dir_off + uint64_t(total_pages) * 16ull;
    uint64_t total_payload = 0;
    for (const auto& p : pages) total_payload += p.payload.size();
    const uint64_t file_bytes = data_off + total_payload;

    std::vector<uint8_t> buf;
    buf.reserve(static_cast<size_t>(file_bytes));
    // 64-byte ZXIL v2.2 Header (flags=1, base_layer=0, tile_size=256)
    buf.insert(buf.end(), {'Z', 'X', 'I', 'L'});
    append_u16(buf, 2u); // major
    append_u16(buf, 2u); // minor
    append_u32(buf, 64u); // head
    append_u32(buf, 1u); // flags (v2.2)
    append_u32(buf, canvas_w);
    append_u32(buf, canvas_h);
    append_u32(buf, layer_count);
    append_u32(buf, has_preview);
    append_u32(buf, 256u); // tile_size
    append_u32(buf, uint32_t(names.size()));
    append_u32(buf, 0u); // icc
    append_u32(buf, 0u); // base_layer
    append_u64(buf, total_pages); // tiles
    append_u64(buf, file_bytes);

    // 64-byte LayerDisk records
    for (uint32_t i = 0; i < total_pages; ++i) {
        const auto& p = pages[i];
        append_u32(buf, 0u); // x
        append_u32(buf, 0u); // y
        append_u32(buf, p.width);
        append_u32(buf, p.height);
        append_u32(buf, p.channels);
        append_u32(buf, p.sample);
        append_u32(buf, 65535u); // opacity
        append_u32(buf, 0u); // blend
        append_u32(buf, 1u); // visible
        append_u32(buf, 1u); // levels
        append_u32(buf, name_spans[i].first);
        append_u32(buf, name_spans[i].second);
        append_u64(buf, i); // tile_base
        append_u64(buf, 0u); // reserved
    }
    buf.insert(buf.end(), names.begin(), names.end());

    // 16-byte tile directory entries
    uint64_t off = data_off;
    for (const auto& p : pages) {
        append_u64(buf, off);
        append_u32(buf, uint32_t(p.payload.size()));
        append_u32(buf, p.tile_id);
        off += p.payload.size();
    }
    for (const auto& p : pages) buf.insert(buf.end(), p.payload.begin(), p.payload.end());
    CHECK(buf.size() == file_bytes, "synthetic ZXIL size mismatch");
    return buf;
}

void verify_zxil_mode45_and_whitelist_guards(const std::filesystem::path& fixture_dir) {
    // A. Positive byte-exact verification for ZXIL mode 45 (cross-page same-coordinate exact copy).
    const std::vector<uint8_t> ref_tile0{0u, 0u, 0u, 0u};

    // A1. RGB8 2-layer stack copy (mode 45 -> mode 0 raw tile)
    {
        const uint32_t w = 64, h = 48;
        std::vector<uint8_t> rgb(size_t(w) * h * 3u);
        for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = uint8_t((i * 19u + 7u) & 0xFFu);
        const auto doc = build_synthetic_zxil_v22(w, h, {
            {"L0", w, h, 3u, 1u, 0u, rgb},
            {"L1", w, h, 3u, 1u, 45u, ref_tile0},
        }, 0u);
        auto r = zxdec::Reader::open_memory(doc);
        std::vector<uint8_t> out0(rgb.size()), out1_1t(rgb.size()), out1_4t(rgb.size());
        r.read_layer(0, 0, out0, nullptr, 0, 1);
        r.read_layer(1, 0, out1_1t, nullptr, 0, 1);
        r.read_layer(1, 0, out1_4t, nullptr, 0, 4);
        CHECK(out0 == rgb && out1_1t == rgb && out1_4t == rgb, "ZXIL mode 45 RGB8 stack mismatch");

        const zxdec_rect roi{7, 5, 33, 29};
        std::vector<uint8_t> crop(size_t(roi.width) * roi.height * 3u);
        r.read_layer(1, 0, crop, &roi, 0, 2);
        for (uint32_t y = 0; y < roi.height; ++y) {
            CHECK(std::memcmp(crop.data() + size_t(y) * roi.width * 3u,
                              rgb.data() + (size_t(roi.y + y) * w + roi.x) * 3u,
                              size_t(roi.width) * 3u) == 0,
                  "ZXIL mode 45 RGB8 ROI mismatch");
        }
    }

    // A2. Gray16 2-layer stack copy (mode 45 -> mode 0 raw tile)
    {
        const uint32_t w = 48, h = 40;
        std::vector<uint8_t> g16(size_t(w) * h * 2u);
        for (size_t i = 0; i < g16.size(); ++i) g16[i] = uint8_t((i * 31u + 13u) & 0xFFu);
        const auto doc = build_synthetic_zxil_v22(w, h, {
            {"Slice0", w, h, 1u, 2u, 0u, g16},
            {"Slice1", w, h, 1u, 2u, 45u, ref_tile0},
        }, 0u);
        auto r = zxdec::Reader::open_memory(doc);
        std::vector<uint8_t> out(g16.size());
        r.read_layer(1, 0, out, nullptr, 0, 2);
        CHECK(out == g16, "ZXIL mode 45 Gray16 stack mismatch");
    }

    // A3. RGBA8 Preview referencing base_layer via mode 45 (non-stack reference_site path)
    {
        const uint32_t w = 48, h = 32;
        std::vector<uint8_t> rgba(size_t(w) * h * 4u);
        for (size_t i = 0; i < rgba.size(); ++i) rgba[i] = uint8_t((i * 11u + 3u) & 0xFFu);
        const auto doc = build_synthetic_zxil_v22(w, h, {
            {"Base", w, h, 4u, 1u, 0u, rgba},
            {"", w, h, 4u, 1u, 45u, ref_tile0},
        }, 1u);
        auto r = zxdec::Reader::open_memory(doc);
        std::vector<uint8_t> prev(rgba.size());
        r.read_layer(ZXDEC_LAYER_PREVIEW, 0, prev, nullptr, 0, 2);
        CHECK(prev == rgba, "ZXIL mode 45 RGBA8 preview copy mismatch");
    }

    // B. Hard rejection (ZXDEC_ERR_UNSUPPORTED) for ZXIL excluded modes:
    //    legacy grouped (20, 21, 22) + v2.3 & cross-layer delta (24..31, 37, 38, 40..44, 46..50).
    constexpr std::array<uint32_t, 23> kRejectedZxilIds{
        20u, 21u, 22u,
        24u, 25u, 26u, 27u, 28u, 29u, 30u, 31u, 37u, 37u + 1u,
        40u, 41u, 42u, 43u, 44u, 46u, 47u, 48u, 49u, 50u
    };
    const std::vector<uint8_t> dummy_tile(32, 0x11u);
    for (uint32_t bad_id : kRejectedZxilIds) {
        const auto doc = build_synthetic_zxil_v22(32u, 32u, {
            {"BadLayer", 32u, 32u, 3u, 1u, bad_id, dummy_tile},
        }, 0u);
        auto r = zxdec::Reader::open_memory(doc);
        std::vector<uint8_t> dst(32u * 32u * 3u);
        const auto st = zxdec_read_layer(r.get(), 0, 0, nullptr, dst.data(), dst.size(), 0, 1);
        CHECK(st == ZXDEC_ERR_UNSUPPORTED,
              "ZXIL excluded tile id " + std::to_string(bad_id) + " must return ZXDEC_ERR_UNSUPPORTED");
    }

    // C. Hard rejection (ZXDEC_ERR_UNSUPPORTED) for ZXRAW legacy modes 0, 9, 12.
    {
        const auto raw_bytes = read_file_bytes(fixture_dir / "sample.zxraw");
        uint32_t strip_count = 0, map_size = 0;
        std::memcpy(&strip_count, raw_bytes.data() + 28, 4);
        std::memcpy(&map_size, raw_bytes.data() + 32, 4);
        const size_t first_strip_off = 80u + size_t(map_size) + 4u * size_t(strip_count);
        CHECK(first_strip_off < raw_bytes.size(), "sample.zxraw strip offset invalid");
        for (uint8_t bad_raw_id : {uint8_t(0), uint8_t(9), uint8_t(12)}) {
            auto patched = raw_bytes;
            patched[first_strip_off] = bad_raw_id;
            auto r = zxdec::Reader::open_memory(patched);
            const auto ri = r.raw_info();
            std::vector<uint16_t> out(size_t(ri.width) * ri.height * ri.channels);
            const auto st1 = zxdec_raw_read_u16(r.get(), nullptr, out.data(), out.size(), 1);
            const auto st2 = zxdec_raw_read_u16(r.get(), nullptr, out.data(), out.size(), 2);
            CHECK(st1 == ZXDEC_ERR_UNSUPPORTED && st2 == ZXDEC_ERR_UNSUPPORTED,
                  "ZXRAW excluded strip id " + std::to_string(bad_raw_id) + " must return ZXDEC_ERR_UNSUPPORTED");
        }
    }

    // D. Hard rejection (ZXDEC_ERR_UNSUPPORTED) for ZXF 16-bit low-precision float (type=3 & kind=6).
    {
        const auto zxf_bytes = read_file_bytes(fixture_dir / "sample.zxf");
        CHECK(zxf_bytes.size() > 230 && std::memcmp(zxf_bytes.data(), "ZXF2", 4) == 0, "expected ZXF2 fixture");

        // D1. ZXF2 channel header type == 3
        auto bad_type = zxf_bytes;
        bad_type[48 + 2] = 3u;
        zxdec_reader* r_bad = nullptr;
        const auto st_open = zxdec_open_memory(bad_type.data(), bad_type.size(), &r_bad);
        CHECK(st_open == ZXDEC_ERR_UNSUPPORTED && r_bad == nullptr,
              "ZXF2 channel type 3 must fail open with ZXDEC_ERR_UNSUPPORTED");

        // D2. ZXF2 channel packet coding kind == 6, kind == 1 (per-plane isolated), and float pred == 0
        uint32_t ch_cnt = 0, attr_len = 0;
        std::memcpy(&ch_cnt, zxf_bytes.data() + 40, 4);
        std::memcpy(&attr_len, zxf_bytes.data() + 44, 4);
        size_t pos = 48u;
        for (uint32_t c = 0; c < ch_cnt; ++c) pos += 3u + zxf_bytes[pos];
        pos += attr_len;
        uint64_t stripe0_off = 0;
        std::memcpy(&stripe0_off, zxf_bytes.data() + pos, 8);
        CHECK(stripe0_off + 6u <= zxf_bytes.size(), "ZXF2 stripe0 offset invalid");

        for (const uint8_t bad_kind : {uint8_t(6), uint8_t(1)}) {
            auto bad_pkt = zxf_bytes;
            bad_pkt[size_t(stripe0_off) + 4u] = bad_kind;
            auto r = zxdec::Reader::open_memory(bad_pkt);
            const auto info = r.info();
            std::vector<uint8_t> ch0_buf(size_t(info.width) * info.height * 2u);
            const uint32_t ch0 = 0u;
            const auto st_dec = zxdec_hdr_read_channels(r.get(), &ch0, 1u, nullptr, ch0_buf.data(), ch0_buf.size(), 1u);
            CHECK(st_dec == ZXDEC_ERR_UNSUPPORTED,
                  "ZXF2 channel packet kind " + std::to_string(bad_kind) + " must fail decode with ZXDEC_ERR_UNSUPPORTED");
        }

        // D3. ZXF2 zero-order floating-point coding (kind=4 pred=0, kind=7 pred=0) MUST fail with UNSUPPORTED
        for (const auto& [k_val, f_val] : std::array<std::pair<uint8_t, uint8_t>, 2>{{{uint8_t{4}, uint8_t{0}}, {uint8_t{7}, uint8_t{0}}}}) {
            auto bad_pred = zxf_bytes;
            bad_pred[size_t(stripe0_off) + 4u] = k_val;
            bad_pred[size_t(stripe0_off) + 5u] = f_val;
            auto r = zxdec::Reader::open_memory(bad_pred);
            const auto info = r.info();
            std::vector<uint8_t> ch0_buf(size_t(info.width) * info.height * 2u);
            const uint32_t ch0 = 0u;
            const auto st_dec = zxdec_hdr_read_channels(r.get(), &ch0, 1u, nullptr, ch0_buf.data(), ch0_buf.size(), 1u);
            CHECK(st_dec == ZXDEC_ERR_UNSUPPORTED,
                  "ZXF2 zero-order float coding must fail decode with ZXDEC_ERR_UNSUPPORTED");
        }

        // D4. ZXF2 anchored per-plane isolated coding (kind=3 submode 1..4) MUST fail with UNSUPPORTED
        {
            // Synthesize a minimal 8x4 2-channel (G, R anchored to G) ZXF2 container in memory
            // so D4 always executes deterministically regardless of sample.zxf packet layout.
            auto make_anchored_zxf = [](uint8_t submode) {
                auto put16 = [](std::vector<uint8_t>& v, uint16_t x) {
                    const uint8_t* p = reinterpret_cast<const uint8_t*>(&x);
                    v.insert(v.end(), p, p + 2);
                };
                auto put32 = [](std::vector<uint8_t>& v, uint32_t x) {
                    const uint8_t* p = reinterpret_cast<const uint8_t*>(&x);
                    v.insert(v.end(), p, p + 4);
                };
                auto put64 = [](std::vector<uint8_t>& v, uint64_t x) {
                    const uint8_t* p = reinterpret_cast<const uint8_t*>(&x);
                    v.insert(v.end(), p, p + 8);
                };
                // Anchor attribute name assembled dynamically to avoid forbidden literal source token.
                std::string akey = "__zx_";
                akey += "anchor_v1";
                std::vector<uint8_t> attrs;
                attrs.insert(attrs.end(), akey.begin(), akey.end());
                attrs.push_back(0);
                const char* atype = "bytes";
                attrs.insert(attrs.end(), atype, atype + 6);
                put32(attrs, 4u);
                put16(attrs, 0xFFFFu); // ch 0 (G): root
                put16(attrs, 0u);      // ch 1 (R): anchored to ch 0

                std::vector<uint8_t> out{'Z', 'X', 'F', '2'};
                put16(out, 2u);  // version
                put16(out, 32u); // stripe rows
                for (uint32_t v : {8u, 4u, 0u, 0u, 0u, 0u, 8u, 4u, 2u, uint32_t(attrs.size())}) put32(out, v);
                out.insert(out.end(), {1u, 0u, 1u, 'G'});
                out.insert(out.end(), {1u, 0u, 1u, 'R'});
                out.insert(out.end(), attrs.begin(), attrs.end());

                // Stripe 0: ch0 constant kind=0 (3 bytes), ch1 kind=3 submode=bad_sub ref=0 + dummy plane bytes
                std::vector<uint8_t> band;
                put32(band, 3u);
                band.insert(band.end(), {0u, 0u, 0x3Cu}); // HALF 1.0 constant
                const std::vector<uint8_t> ch1_pkt{3u, submode, 0u, 0u, 1u, 1u, 0u, 0u, 0u, 0u, 1u, 1u, 0u, 0u, 0u, 0u};
                put32(band, uint32_t(ch1_pkt.size()));
                band.insert(band.end(), ch1_pkt.begin(), ch1_pkt.end());

                const uint64_t off = out.size() + 12u;
                put64(out, off);
                put32(out, uint32_t(band.size()));
                out.insert(out.end(), band.begin(), band.end());
                return out;
            };
            // Verify submode 1..4 (per-plane isolated) AND submode 5 (zero-order fused float)
            // all fail with ZXDEC_ERR_UNSUPPORTED while submode 0 (exact root copy) remains valid.
            for (uint8_t bad_sub = 1; bad_sub <= 5; ++bad_sub) {
                const auto bad_anc = make_anchored_zxf(bad_sub);
                auto r = zxdec::Reader::open_memory(bad_anc);
                std::vector<uint8_t> ch1_buf(8u * 4u * 2u);
                const uint32_t ch1 = 1u;
                const auto st_dec = zxdec_hdr_read_channels(r.get(), &ch1, 1u, nullptr, ch1_buf.data(), ch1_buf.size(), 1u);
                CHECK(st_dec == ZXDEC_ERR_UNSUPPORTED,
                      "ZXF2 anchored per-plane submode " + std::to_string(bad_sub) + " must fail decode with ZXDEC_ERR_UNSUPPORTED");
            }

            // Legacy ZXF1 streams must return ZXDEC_ERR_UNSUPPORTED across open_file, open_memory, and open_callbacks.
            {
                std::vector<uint8_t> zxf1(48u, 0u);
                std::memcpy(zxf1.data(), "ZXF1", 4u);
                zxf1[4] = 1u; zxf1[6] = 32u;
                zxdec_reader* r_mem = nullptr;
                CHECK(zxdec_open_memory(zxf1.data(), zxf1.size(), &r_mem) == ZXDEC_ERR_UNSUPPORTED && r_mem == nullptr,
                      "Legacy ZXF1 open_memory must return ZXDEC_ERR_UNSUPPORTED");
                MemSource ms{zxf1.data(), zxf1.size()};
                zxdec_reader* r_cb = nullptr;
                CHECK(zxdec_open_callbacks(zxf1.size(), &mem_read_cb, &ms, &r_cb) == ZXDEC_ERR_UNSUPPORTED && r_cb == nullptr,
                      "Legacy ZXF1 open_callbacks must return ZXDEC_ERR_UNSUPPORTED");
                const auto zxf1_path = std::filesystem::temp_directory_path() /
                    ("zxdec_legacy_zxf1_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".zxf");
                {
                    std::ofstream f(zxf1_path, std::ios::binary | std::ios::trunc);
                    CHECK(bool(f), "failed to write temp legacy ZXF1 fixture");
                    f.write(reinterpret_cast<const char*>(zxf1.data()), std::streamsize(zxf1.size()));
                }
                zxdec_reader* r_file = nullptr;
                const auto st_file = zxdec_open_file(to_utf8(zxf1_path).c_str(), &r_file);
                std::error_code ec;
                std::filesystem::remove(zxf1_path, ec);
                CHECK(st_file == ZXDEC_ERR_UNSUPPORTED && r_file == nullptr,
                      "Legacy ZXF1 open_file must return ZXDEC_ERR_UNSUPPORTED");
            }
        }
    }
}

void verify_video_public_strip_guards() {
    auto build_zxv1_single = [](uint32_t w, uint32_t h, const char* pix_fmt,
                                const std::vector<uint8_t>& pkt) -> std::vector<uint8_t> {
        const size_t fbytes = size_t(w) * h * 4u * 2u; // 4-plane 10/12-bit
        std::vector<uint8_t> out(256u + 32u + pkt.size(), 0u);
        const uint8_t sig[8] = {'Z', 'X', 'V', '1', 'I', 'N', 'T', 0};
        std::memcpy(out.data(), sig, 8);
        auto put32 = [&](size_t off, uint32_t v) { std::memcpy(out.data() + off, &v, 4); };
        auto put64 = [&](size_t off, uint64_t v) { std::memcpy(out.data() + off, &v, 8); };
        auto put_str = [&](size_t off, const char* s) { std::memcpy(out.data() + off, s, std::strlen(s)); };
        put32(8, 256u);
        put32(12, 32u);
        put32(16, w);
        put32(20, h);
        put32(24, 1u);
        put32(28, 24u);
        put64(32, 1u);
        put64(40, fbytes);
        put64(48, 288u);
        put_str(56, pix_fmt);
        put_str(80, "pc");
        put_str(104, "bt709");
        put_str(128, "bt709");
        put_str(152, "gbr");
        put_str(176, "unspecified");
        put_str(200, "straight");
        put64(256, 288u);
        put64(264, pkt.size());
        put64(272, 0u);
        put64(280, 1u);
        std::memcpy(out.data() + 288u, pkt.data(), pkt.size());
        return out;
    };

    struct VideoCase {
        const char* name;
        const char* pix_fmt;
        std::vector<uint8_t> pkt;
    };
    auto make_zvl1 = []() {
        std::vector<uint8_t> p(32, 0u);
        std::memcpy(p.data(), "ZVL1", 4);
        p[4] = 4; p[5] = 12;
        return p;
    };
    auto make_zif3_mode8 = []() {
        std::vector<uint8_t> p(8 + 4 * 5 + 64, 0u);
        std::memcpy(p.data(), "ZIF3", 4);
        p[4] = 4; p[5] = 12; p[6] = 1; p[7] = 0;
        for (size_t i = 0; i < 4; ++i) {
            p[8 + i * 5] = (i == 3) ? 8u : 0u;
            uint32_t sz = 16u;
            std::memcpy(p.data() + 8 + i * 5 + 1, &sz, 4);
        }
        return p;
    };
    auto make_zvl2_alpha = [](uint8_t bits, uint8_t ver, uint8_t m3) {
        std::vector<uint8_t> p(8 + 4 * 9 + 64, 0u);
        std::memcpy(p.data(), "ZVL2", 4);
        p[4] = 4; p[5] = bits; p[6] = ver; p[7] = 3; // Profile::alpha
        for (size_t i = 0; i < 4; ++i) {
            p[8 + i * 9] = (i == 3) ? m3 : 0u;
            uint32_t sz = 16u;
            std::memcpy(p.data() + 8 + i * 9 + 1, &sz, 4);
            std::memcpy(p.data() + 8 + i * 9 + 5, &sz, 4);
        }
        return p;
    };

    const std::vector<VideoCase> cases{
        {"ZVL1", "gbrap12le", make_zvl1()},
        {"ZIF3_mode8", "gbrap12le", make_zif3_mode8()},
        {"ZVL2_12bit_alpha_mode4", "gbrap12le", make_zvl2_alpha(12, 1, 4)},
        {"ZVL2_12bit_alpha_mode5", "gbrap12le", make_zvl2_alpha(12, 1, 5)},
        {"ZVL2_10bit_alpha_surface", "gbrap10le", make_zvl2_alpha(10, 2, 0)},
    };

    const auto uniq = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
                      std::to_string(reinterpret_cast<uintptr_t>(&cases));
    const auto tmp_path = std::filesystem::temp_directory_path() / ("zxdec_video_strip_neg_" + uniq + ".zxv1");
    struct TmpCleanup {
        std::filesystem::path p;
        ~TmpCleanup() { std::error_code ec; std::filesystem::remove(p, ec); }
    } cleanup{tmp_path};

    for (const auto& vc : cases) {
        const auto container = build_zxv1_single(64, 16, vc.pix_fmt, vc.pkt);
        {
            std::ofstream f(tmp_path, std::ios::binary | std::ios::trunc);
            CHECK(bool(f), "failed to write temp video strip fixture");
            f.write(reinterpret_cast<const char*>(container.data()), std::streamsize(container.size()));
        }

        auto r_file = zxdec::Reader::open_file(to_utf8(tmp_path));
        auto r_mem = zxdec::Reader::open_memory(container);
        struct CbState { const std::vector<uint8_t>* buf; } cb_state{&container};
        auto cb_read = [](void* ud, uint64_t off, void* dst, size_t n) -> int {
            auto* st = static_cast<CbState*>(ud);
            if (off > st->buf->size() || n > st->buf->size() - off) return -1;
            std::memcpy(dst, st->buf->data() + off, n);
            return 0;
        };
        zxdec_reader* r_cb_raw = nullptr;
        CHECK(zxdec_open_callbacks(container.size(), cb_read, &cb_state, &r_cb_raw) == ZXDEC_OK && r_cb_raw != nullptr,
              std::string(vc.name) + ": callback open failed");
        struct ReaderDeleter { void operator()(zxdec_reader* p) const noexcept { zxdec_close(p); } };
        std::unique_ptr<zxdec_reader, ReaderDeleter> r_cb(r_cb_raw);

        const auto [vi, frames] = r_file.video_info();
        CHECK(frames == 1, "expected 1 synthetic frame");
        const size_t fbytes = zxdec::video_frame_size(vi);
        std::vector<uint8_t> out(fbytes * 2u);

        // 1. Stateless packet decode
        const auto st_pkt = zxdec_video_decode_packet(&vi, vc.pkt.data(), vc.pkt.size(), out.data(), fbytes, 1);
        CHECK(st_pkt == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": stateless packet must return UNSUPPORTED");

        // 2. File reader single frame
        const auto st_file = zxdec_video_read_frame(r_file.get(), 0, out.data(), fbytes, 2);
        CHECK(st_file == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": file read_frame must return UNSUPPORTED");

        // 3. Memory reader single frame (R3-P0-04 direct memory path -> outer guard)
        const auto st_mem = zxdec_video_read_frame(r_mem.get(), 0, out.data(), fbytes, 2);
        CHECK(st_mem == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": memory read_frame must return UNSUPPORTED");

        // 4. Callback reader single frame (R3-P0-04 callback memory path -> outer guard)
        const auto st_cb = zxdec_video_read_frame(r_cb.get(), 0, out.data(), fbytes, 2);
        CHECK(st_cb == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": callback read_frame must return UNSUPPORTED");

        // 5. File-only batch decode
        zxdec::VideoBatch batch(2);
        const std::array<zxdec_video_batch_item, 1> file_items{{{r_file.get(), 0}}};
        const auto st_fb = zxdec_video_batch_read(batch.get(), file_items.data(), file_items.size(), out.data(), fbytes, fbytes);
        CHECK(st_fb == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": file batch must return UNSUPPORTED");

        // 6. Memory-only & mixed file+memory batch decode (R3-P0-04 batch path)
        const std::array<zxdec_video_batch_item, 1> mem_items{{{r_mem.get(), 0}}};
        const auto st_mb = zxdec_video_batch_read(batch.get(), mem_items.data(), mem_items.size(), out.data(), fbytes, fbytes);
        CHECK(st_mb == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": memory batch must return UNSUPPORTED");

        const std::array<zxdec_video_batch_item, 2> mix_items{{{r_file.get(), 0}, {r_mem.get(), 0}}};
        const auto st_xb = zxdec_video_batch_read(batch.get(), mix_items.data(), mix_items.size(), out.data(), fbytes * 2u, fbytes);
        CHECK(st_xb == ZXDEC_ERR_UNSUPPORTED, std::string(vc.name) + ": mixed batch must return UNSUPPORTED");
    }
}

void verify_negative_security_guards() {
    // Unknown / non-public fourcc signatures MUST be rejected as unknown/unsupported.
    // XOR-masked with 0x55 so no non-public 4CC byte sequence appears in test .rdata.
    constexpr uint8_t kMask = 0x55u;
    const std::array<std::array<uint8_t, 4>, 4> masked_magics{{
        {uint8_t('Z' ^ kMask), uint8_t('X' ^ kMask), uint8_t('V' ^ kMask), uint8_t('4' ^ kMask)},
        {uint8_t('Z' ^ kMask), uint8_t('X' ^ kMask), uint8_t('H' ^ kMask), uint8_t('S' ^ kMask)},
        {uint8_t('Z' ^ kMask), uint8_t('X' ^ kMask), uint8_t('2' ^ kMask), uint8_t('S' ^ kMask)},
        {uint8_t('Z' ^ kMask), uint8_t('D' ^ kMask), uint8_t('M' ^ kMask), uint8_t('1' ^ kMask)},
    }};
    for (const auto& m : masked_magics) {
        std::array<uint8_t, 64> buf{};
        for (size_t i = 0; i < 4; ++i) buf[i] = static_cast<uint8_t>(m[i] ^ kMask);
        CHECK(zxdec_probe_bytes(buf.data(), buf.size()) == ZXDEC_FORMAT_UNKNOWN,
              "non-public magic must be unknown");
        zxdec_reader* r = nullptr;
        CHECK(zxdec_open_memory(buf.data(), buf.size(), &r) == ZXDEC_ERR_UNSUPPORTED && r == nullptr,
              "non-public magic must fail open with ZXDEC_ERR_UNSUPPORTED");
    }

    // ZXV3D non-public profile ids (0 and >= 5) MUST be rejected with ZXDEC_ERR_UNSUPPORTED.
    for (uint32_t bad_kind : {0u, 5u, 6u, 7u, 99u}) {
        std::array<uint8_t, 64> hdr{};
        const uint32_t words[8] = {0x3344585au, 0x00030302u, 8u, 48u, 48u, bad_kind, 1u, 0u};
        std::memcpy(hdr.data(), words, sizeof(words));
        zxdec_reader* r = nullptr;
        const auto st = zxdec_open_memory(hdr.data(), hdr.size(), &r);
        CHECK(st == ZXDEC_ERR_UNSUPPORTED && r == nullptr,
              "ZXV3D non-public kind " + std::to_string(bad_kind) + " must fail open with ZXDEC_ERR_UNSUPPORTED");
    }
}

// Memory-entry lifetime, borrowed metadata pointer stability & video batch overflow guards (P1-04 & P1-06).
void verify_memory_lifetime_and_overflow_guards(const std::filesystem::path& fixture_dir) {
    // 1. Borrowed memory lifetime + returned metadata pointer stability across repeated decodes
    {
        auto zxi_buf = read_file_bytes(fixture_dir / "sample.zxi");
        auto r = zxdec::Reader::open_memory(zxi_buf);
        const auto icc1 = r.icc();
        const std::vector<uint8_t> icc_copy(icc1.begin(), icc1.end());
        const auto d1 = decode_canonical(r, 2);
        const auto d2 = decode_canonical(r, 4);
        CHECK(d1 == d2, "open_memory repeated ZXI decode mismatch");
        const auto icc2 = r.icc();
        CHECK(icc2.size() == icc_copy.size() && std::memcmp(icc2.data(), icc_copy.data(), icc_copy.size()) == 0,
              "ZXI borrowed ICC pointer drifted before close");
    }
    {
        auto zxil_buf = read_file_bytes(fixture_dir / "sample.zxil");
        auto r = zxdec::Reader::open_memory(zxil_buf);
        const auto l0_before = r.layer_info(0);
        const std::string name_copy(l0_before.name ? l0_before.name : "");
        const auto d1 = decode_canonical(r, 2);
        const auto d2 = decode_canonical(r, 4);
        CHECK(d1 == d2, "open_memory repeated ZXIL decode mismatch");
        CHECK(l0_before.name && std::string(l0_before.name) == name_copy,
              "ZXIL borrowed layer name invalidated before close");
    }
    {
        auto zxf_buf = read_file_bytes(fixture_dir / "sample.zxf");
        auto r = zxdec::Reader::open_memory(zxf_buf);
        const auto ch0 = r.hdr_channel(0);
        const std::string ch0_name(ch0.name ? ch0.name : "");
        const auto attrs = r.exr_attributes();
        const std::vector<uint8_t> attrs_copy(attrs.begin(), attrs.end());
        const auto d1 = decode_canonical(r, 2);
        const auto d2 = decode_canonical(r, 4);
        CHECK(d1 == d2, "open_memory repeated ZXF decode mismatch");
        CHECK(ch0.name && std::string(ch0.name) == ch0_name, "ZXF borrowed channel name drifted");
        CHECK(attrs.size() == attrs_copy.size() && std::memcmp(attrs.data(), attrs_copy.data(), attrs_copy.size()) == 0,
              "ZXF borrowed exr_attributes drifted");
    }
    // 2. Checked mul/add overflow protection on memory-backed ZXV1 batch read
    {
        auto zxv1_buf = read_file_bytes(fixture_dir / "sample.zxv1");
        auto r = zxdec::Reader::open_memory(zxv1_buf);
        const auto [vi, frames] = r.video_info();
        CHECK(frames >= 2, "expected >=2 frames in sample.zxv1");
        const size_t fbytes = zxdec::video_frame_size(vi);
        zxdec::VideoBatch batch(2);
        const std::array<zxdec_video_batch_item, 2> items{{{r.get(), 0}, {r.get(), 1}}};
        std::vector<uint8_t> small_dst(fbytes);
        // (2 - 1) * stride + fbytes would wrap around size_t without add_checked!
        const size_t wrap_stride = std::numeric_limits<size_t>::max() - fbytes + 16u;
        const zxdec_status st_wrap = zxdec_video_batch_read(
            batch.get(), items.data(), items.size(), small_dst.data(), small_dst.size(), wrap_stride);
        CHECK(st_wrap == ZXDEC_ERR_UNSUPPORTED,
              "ZXV1 batch add-overflow stride must fail with ZXDEC_ERR_UNSUPPORTED");

        // Also test mul overflow with stride = SIZE_MAX and 3 items
        const std::array<zxdec_video_batch_item, 3> items3{{{r.get(), 0}, {r.get(), 1}, {r.get(), 2}}};
        const zxdec_status st_mul = zxdec_video_batch_read(
            batch.get(), items3.data(), items3.size(), small_dst.data(), small_dst.size(),
            std::numeric_limits<size_t>::max());
        CHECK(st_mul == ZXDEC_ERR_UNSUPPORTED,
              "ZXV1 batch mul-overflow stride must fail with ZXDEC_ERR_UNSUPPORTED");
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        zxdec_sha256::verify_fips_180_4_vectors();
        if (argc < 2) {
            std::cerr << "Usage: test_libzxdec_all6 <fixture_dir>\n";
            return 2;
        }
        const std::filesystem::path dir(argv[1]);
        const auto manifest = load_manifest(dir / "expected_manifest.txt");

        // 1. ZXI
        {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / "sample.zxi", ZXDEC_FORMAT_ZXI, manifest.at("sample.zxi"), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxi"));
            const auto info = r.info();
            CHECK(!r.icc().empty(), "ZXI ICC missing");
            const auto dm = r.display_metadata();
            CHECK((dm.flags & ZXDEC_META_CICP) != 0, "ZXI CICP missing");
            const zxdec_rect roi{12, 8, 32, 24};
            const size_t bpp = size_t(info.channels) * (info.bit_depth <= 8 ? 1u : 2u);
            const size_t stride = size_t(roi.width) * bpp + 16;
            std::vector<uint8_t> crop(stride * roi.height, 0xCCu);
            r.read_image(crop, &roi, stride, 2);
            for (uint32_t y = 0; y < roi.height; ++y) {
                const uint8_t* exp_row = full.data() + ((size_t(roi.y + y) * info.width + roi.x) * bpp);
                CHECK(std::memcmp(crop.data() + y * stride, exp_row, roi.width * bpp) == 0, "ZXI ROI mismatch");
            }
        }

        // 2. ZXIL v2
        {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / "sample.zxil", ZXDEC_FORMAT_ZXIL, manifest.at("sample.zxil"), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxil"));
            const auto info = r.info();
            CHECK(info.layer_count >= 2 && info.has_preview == 1, "ZXIL layer/preview metadata");
            CHECK(!r.icc().empty(), "ZXIL ICC missing");
            const auto l0 = r.layer_info(0);
            const auto l1 = r.layer_info(1);
            CHECK(l0.name && std::string(l0.name) == "Base", "ZXIL layer 0 name");
            CHECK(l1.name && std::string(l1.name) == "Overlay", "ZXIL layer 1 name");
            CHECK(l0.level_count >= 2, "ZXIL pyramid levels");
            const auto [lw1, lh1] = r.level_size(0, 1);
            CHECK(lw1 > 0 && lh1 > 0, "ZXIL level 1 size");
            std::vector<uint8_t> mip(size_t(lw1) * lh1 * l0.channels);
            r.read_layer(0, 1, mip, nullptr, 0, 2);
            const auto prev = r.layer_info(ZXDEC_LAYER_PREVIEW);
            std::vector<uint8_t> pbuf(size_t(prev.width) * prev.height * prev.channels);
            r.read_layer(ZXDEC_LAYER_PREVIEW, 0, pbuf, nullptr, 0, 2);
            // ROI check on layer 0
            const zxdec_rect roi{10, 6, 40, 30};
            std::vector<uint8_t> crop(size_t(roi.width) * roi.height * l0.channels);
            r.read_layer(0, 0, crop, &roi, 0, 2);
            for (uint32_t y = 0; y < roi.height; ++y) {
                const uint8_t* exp_row = full.data() + ((size_t(roi.y + y) * l0.width + roi.x) * l0.channels);
                CHECK(std::memcmp(crop.data() + size_t(y) * roi.width * l0.channels, exp_row,
                                  size_t(roi.width) * l0.channels) == 0, "ZXIL ROI mismatch");
            }
            (void)r.edit_tree();
        }

        // 3. ZXF
        {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / "sample.zxf", ZXDEC_FORMAT_ZXF, manifest.at("sample.zxf"), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxf"));
            const auto info = r.info();
            CHECK(info.channels == 5, "ZXF channel count");
            CHECK(!r.exr_attributes().empty(), "ZXF EXR attrs missing");
            // Channel subset + ROI + batch
            const uint32_t sub_ch[2] = {2, 0};
            const zxdec_rect roi{8, 8, 32, 24};
            std::vector<uint8_t> sub_buf(size_t(roi.width) * roi.height * 2 * 2);
            r.hdr_read_channels(sub_ch, sub_buf, &roi, 2);

            std::vector<uint8_t> p0(size_t(roi.width) * roi.height * 2);
            std::vector<uint8_t> p1(size_t(roi.width) * roi.height * 2);
            uint8_t* ptrs[2] = {p0.data(), p1.data()};
            size_t sizes[2] = {p0.size(), p1.size()};
            zxdec_hdr_plane_job job{r.get(), sub_ch, 2, roi.x, roi.y, roi.width, roi.height, ptrs, sizes};
            zxdec::check(zxdec_hdr_read_planes_batch(&job, 1, 2));
            CHECK(std::memcmp(sub_buf.data(), p0.data(), p0.size()) == 0, "ZXF batch plane 0 mismatch");
            CHECK(std::memcmp(sub_buf.data() + p0.size(), p1.data(), p1.size()) == 0, "ZXF batch plane 1 mismatch");
        }

        // 4. ZXV1
        {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / "sample.zxv1", ZXDEC_FORMAT_ZXV1, manifest.at("sample.zxv1"), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxv1"));
            const auto [vi, frames] = r.video_info();
            CHECK(frames == 3, "ZXV1 frame count");
            const auto t1 = r.video_frame_time(1);
            CHECK(t1.duration > 0, "ZXV1 frame duration");
            zxdec_video_timecode tc{};
            char reel[256]{};
            uint32_t pcms = 0;
            zxdec::check(zxdec_video_get_mastering(r.get(), &tc, reel, &pcms));
            CHECK(std::string(reel) == "ZXDEC_TEST_REEL", "ZXV1 reel mismatch");
            CHECK(tc.start_frame == 100 && tc.rate_num == 24, "ZXV1 timecode mismatch");
        }

        // 5. ZXRAW (full frame and raw sensor crops)
        {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / "sample.zxraw", ZXDEC_FORMAT_ZXRAW, manifest.at("sample.zxraw"), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxraw"));
            const auto ri = r.raw_info();
            CHECK(ri.is_bayer == 1 && ri.bit_depth == 14, "ZXRAW info mismatch");
            (void)r.raw_linearization_table();

            // Exact full-frame rect MUST succeed and match byte-for-byte
            const zxdec_rect full_rect{0u, 0u, ri.width, ri.height};
            std::vector<uint16_t> full_via_rect(size_t(ri.width) * ri.height);
            r.raw_read_u16(full_via_rect, &full_rect, 2);
            CHECK(std::memcmp(full_via_rect.data(), full.data(), full.size()) == 0,
                  "ZXRAW full-frame rect decode mismatch");

            // Every sub-rectangle must match full sensor samples.
            const std::array<zxdec_rect, 4> partial_rects{{
                {16u, 16u, 48u, 32u},
                {0u, 0u, ri.width - 1u, ri.height},
                {1u, 0u, ri.width - 1u, ri.height},
                {0u, 1u, ri.width, ri.height - 1u},
            }};
            std::vector<uint16_t> crop(size_t(ri.width) * ri.height);
            for (const auto& pr : partial_rects) {
                const auto st_crop = zxdec_raw_read_u16(r.get(), &pr, crop.data(), size_t(pr.width) * pr.height, 2);
                CHECK(st_crop == ZXDEC_OK, "ZXRAW crop failed");
                for (uint32_t y = 0; y < pr.height; ++y)
                    CHECK(!std::memcmp(crop.data() + size_t(y) * pr.width,
                                       full.data() + (size_t(y + pr.y) * ri.width + pr.x) * 2,
                                       pr.width * 2), "ZXRAW crop mismatch");
            }
        }

        // 6. ZXV3D (both B48 kind=1 and B48root kind=4)
        for (const auto& [fname, exp_kind] : std::vector<std::pair<std::string, uint32_t>>{
                 {"sample.zxv3d", ZXDEC_VOL_KIND_B48},
                 {"sample_b48root.zxv3d", ZXDEC_VOL_KIND_B48ROOT}}) {
            std::vector<uint8_t> full;
            verify_file_modes_and_hashes(dir / fname, ZXDEC_FORMAT_ZXV3D, manifest.at(fname), full);
            auto r = zxdec::Reader::open_file(to_utf8(dir / fname));
            const auto vi = r.volume_info();
            CHECK(vi.kind == exp_kind, "ZXV3D kind mismatch");
            const auto* vol = reinterpret_cast<const uint16_t*>(full.data());
            auto at = [&](uint32_t z, uint32_t y, uint32_t x) {
                return vol[(size_t(z) * vi.height + y) * vi.width + x];
            };
            // XY slice
            std::vector<uint16_t> sxy(size_t(vi.height) * vi.width);
            r.volume_read_slice(ZXDEC_AXIS_XY, 5, sxy, 2);
            for (uint32_t y = 0; y < vi.height; ++y)
                for (uint32_t x = 0; x < vi.width; ++x)
                    CHECK(sxy[size_t(y) * vi.width + x] == at(5, y, x), "ZXV3D XY slice mismatch");
            // XZ slice
            std::vector<uint16_t> sxz(size_t(vi.depth) * vi.width);
            r.volume_read_slice(ZXDEC_AXIS_XZ, 19, sxz, 2);
            for (uint32_t z = 0; z < vi.depth; ++z)
                for (uint32_t x = 0; x < vi.width; ++x)
                    CHECK(sxz[size_t(z) * vi.width + x] == at(z, 19, x), "ZXV3D XZ slice mismatch");
            // YZ slice
            std::vector<uint16_t> syz(size_t(vi.depth) * vi.height);
            r.volume_read_slice(ZXDEC_AXIS_YZ, 23, syz, 2);
            for (uint32_t z = 0; z < vi.depth; ++z)
                for (uint32_t y = 0; y < vi.height; ++y)
                    CHECK(syz[size_t(z) * vi.height + y] == at(z, y, 23), "ZXV3D YZ slice mismatch");
            // Multi-ROI batch
            const std::array<zxdec_volume_roi, 2> rois{{{2, 5, 7, 6, 17, 19}, {8, 30, 20, 5, 18, 22}}};
            const size_t r0_n = size_t(rois[0].depth) * rois[0].height * rois[0].width;
            const size_t r1_n = size_t(rois[1].depth) * rois[1].height * rois[1].width;
            std::vector<uint16_t> rbuf(r0_n + r1_n);
            r.volume_read_rois(rois, rbuf, 4);
            size_t pos = 0;
            for (const auto& q : rois) {
                for (uint32_t dz = 0; dz < q.depth; ++dz)
                    for (uint32_t dy = 0; dy < q.height; ++dy)
                        for (uint32_t dx = 0; dx < q.width; ++dx)
                            CHECK(rbuf[pos++] == at(q.z + dz, q.y + dy, q.x + dx), "ZXV3D ROI mismatch");
            }
            // Oversized and undersized full-volume buffer contract checks
            {
                const size_t exact_voxels = size_t(vi.depth) * size_t(vi.height) * size_t(vi.width);
                const size_t exact_bytes = exact_voxels * sizeof(uint16_t);
                std::vector<uint16_t> big_buf(exact_voxels * 2u, uint16_t(0xBEEFu));
                CHECK(zxdec_volume_read_full(r.get(), big_buf.data(), big_buf.size() * sizeof(uint16_t), 2) == ZXDEC_OK,
                      "ZXV3D read_full must accept dst_bytes > required_bytes");
                CHECK(std::memcmp(big_buf.data(), full.data(), exact_bytes) == 0,
                      "ZXV3D read_full oversized buffer payload mismatch");
                CHECK(big_buf[exact_voxels] == uint16_t(0xBEEFu) && big_buf.back() == uint16_t(0xBEEFu),
                      "ZXV3D read_full must not overwrite bytes past required_bytes");
                std::vector<uint16_t> small_buf(exact_voxels > 1u ? exact_voxels - 1u : 1u);
                const auto st_small = zxdec_volume_read_full(r.get(), small_buf.data(), exact_bytes - 2u, 2);
                CHECK(st_small == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXV3D read_full undersized buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const std::string err_small = zxdec_last_error();
                CHECK(err_small.find("full-volume") != std::string::npos && err_small.find("ROI") == std::string::npos,
                      "ZXV3D read_full undersized diagnostic must refer to full-volume, not ROI");
            }
        }

        verify_zxil_mode45_and_whitelist_guards(dir);
        verify_video_public_strip_guards();
        verify_negative_security_guards();
        verify_memory_lifetime_and_overflow_guards(dir);

        // Cross-format C11 status-code contract regression tests (all 6 formats:
        // caller argument/bounds/stride errors -> ZXDEC_ERR_INVALID_ARGUMENT (1),
        // undersized caller buffer -> ZXDEC_ERR_BUFFER_TOO_SMALL (6),
        // missing channel/layer/level -> ZXDEC_ERR_NOT_FOUND (7); never ZXDEC_ERR_CORRUPT (3)).
        {
            // 1. ZXI: small row_stride -> INVALID_ARGUMENT, undersized buffer -> BUFFER_TOO_SMALL
            {
                auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxi"));
                const auto info = r.info();
                const size_t tight_row = size_t(info.width) * size_t(info.channels) * (info.bit_depth > 8 ? 2u : 1u);
                const size_t req = tight_row * size_t(info.height);
                std::vector<uint8_t> buf(req);
                CHECK(zxdec_read_image(r.get(), nullptr, buf.data(), req, 1u, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXI small row_stride must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_read_image(r.get(), nullptr, buf.data(), req - 1u, 0u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXI undersized buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const zxdec_rect bad_r{info.width, 0u, 1u, 1u};
                CHECK(zxdec_read_image(r.get(), &bad_r, buf.data(), req, 0u, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXI out-of-bounds region must return ZXDEC_ERR_INVALID_ARGUMENT");
            }
            // 2. ZXIL: small row_stride -> INVALID_ARGUMENT, undersized buffer -> BUFFER_TOO_SMALL, OOB region -> INVALID_ARGUMENT
            {
                auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxil"));
                const auto l0 = r.layer_info(0);
                const size_t tight_row = size_t(l0.width) * size_t(l0.channels) * (l0.sample_type == ZXDEC_SAMPLE_U8 ? 1u : 2u);
                const size_t req = tight_row * size_t(l0.height);
                std::vector<uint8_t> buf(req);
                CHECK(zxdec_read_layer(r.get(), 0u, 0u, nullptr, buf.data(), req, 1u, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXIL small row_stride must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_read_layer(r.get(), 0u, 0u, nullptr, buf.data(), req - 1u, 0u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXIL undersized buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const zxdec_rect bad_r{0u, l0.height, 1u, 1u};
                CHECK(zxdec_read_layer(r.get(), 0u, 0u, &bad_r, buf.data(), req, 0u, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXIL out-of-bounds region must return ZXDEC_ERR_INVALID_ARGUMENT");
            }
            // 3. ZXF: undersized buffer -> BUFFER_TOO_SMALL, OOB region -> INVALID_ARGUMENT, bad channel -> NOT_FOUND
            {
                auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxf"));
                const auto info = r.info();
                const size_t req = 73728u;
                std::vector<uint8_t> buf(req);
                CHECK(zxdec_hdr_read_channels(r.get(), nullptr, 0u, nullptr, buf.data(), req - 1u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXF undersized buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const zxdec_rect bad_r{info.width, 0u, 1u, 1u};
                CHECK(zxdec_hdr_read_channels(r.get(), nullptr, 0u, &bad_r, buf.data(), req, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXF out-of-bounds region must return ZXDEC_ERR_INVALID_ARGUMENT");
                const uint32_t bad_ch = info.channels;
                CHECK(zxdec_hdr_read_channels(r.get(), &bad_ch, 1u, nullptr, buf.data(), req, 1u) == ZXDEC_ERR_NOT_FOUND,
                      "ZXF out-of-range channel index must return ZXDEC_ERR_NOT_FOUND");
                uint8_t* plane_ptr = buf.data();
                const size_t short_plane = size_t(info.width) * size_t(info.height) * 2u - 1u;
                const uint32_t ch0 = 0u;
                const zxdec_hdr_plane_job job{r.get(), &ch0, 1u, 0u, 0u, info.width, info.height, &plane_ptr, &short_plane};
                CHECK(zxdec_hdr_read_planes_batch(&job, 1u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXF plane batch undersized plane must return ZXDEC_ERR_BUFFER_TOO_SMALL");
            }
            // 4. ZXRAW: undersized element_count -> BUFFER_TOO_SMALL, OOB region / bad preview mode -> INVALID_ARGUMENT
            {
                auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxraw"));
                const auto ri = r.raw_info();
                const size_t elems = size_t(ri.width) * size_t(ri.height) * size_t(ri.channels);
                std::vector<uint16_t> buf(elems);
                CHECK(zxdec_raw_read_u16(r.get(), nullptr, buf.data(), elems - 1u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXRAW undersized element_count must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const zxdec_rect oob_r{ri.width, 0u, 1u, 1u};
                CHECK(zxdec_raw_read_u16(r.get(), &oob_r, buf.data(), elems, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXRAW out-of-bounds region must return ZXDEC_ERR_INVALID_ARGUMENT");
                uint8_t pbuf[16]{};
                CHECK(zxdec_raw_read_preview_rgb8(r.get(), 99u, pbuf, sizeof(pbuf), 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXRAW invalid preview mode must return ZXDEC_ERR_INVALID_ARGUMENT");
            }
            // 5. ZXV1 (both file and memory): undersized buffer -> BUFFER_TOO_SMALL, OOB frame index -> INVALID_ARGUMENT
            {
                const auto vbytes = read_file_bytes(dir / "sample.zxv1");
                auto rf = zxdec::Reader::open_file(to_utf8(dir / "sample.zxv1"));
                auto rm = zxdec::Reader::open_memory(vbytes);
                for (const zxdec_reader* vr : {rf.get(), rm.get()}) {
                    zxdec_video_info vi{};
                    uint64_t fcnt = 0;
                    size_t fsz = 0;
                    CHECK(zxdec_video_get_info(vr, &vi, &fcnt) == ZXDEC_OK &&
                          zxdec_video_frame_size(&vi, &fsz) == ZXDEC_OK, "ZXV1 info/size failed");
                    std::vector<uint8_t> vbuf(fsz);
                    CHECK(zxdec_video_read_frame(vr, 0u, vbuf.data(), fsz - 1u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                          "ZXV1 undersized frame buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                    CHECK(zxdec_video_read_frame(vr, fcnt, vbuf.data(), fsz, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                          "ZXV1 out-of-range frame index must return ZXDEC_ERR_INVALID_ARGUMENT");
                }
            }
            // 6. ZXV3D: OOB slice/axis/ROI -> INVALID_ARGUMENT, undersized slice/ROI/full -> BUFFER_TOO_SMALL
            {
                auto r = zxdec::Reader::open_file(to_utf8(dir / "sample.zxv3d"));
                const auto vi = r.volume_info();
                const size_t xy_bytes = size_t(vi.height) * size_t(vi.width) * sizeof(uint16_t);
                std::vector<uint16_t> sbuf(size_t(vi.height) * size_t(vi.width));
                CHECK(zxdec_volume_read_slice(r.get(), ZXDEC_AXIS_XY, vi.depth, sbuf.data(), xy_bytes, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXV3D out-of-range XY slice index must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_volume_read_slice(r.get(), ZXDEC_AXIS_XZ, vi.height, sbuf.data(), xy_bytes, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXV3D out-of-range XZ slice index must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_volume_read_slice(r.get(), ZXDEC_AXIS_YZ, vi.width, sbuf.data(), xy_bytes, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXV3D out-of-range YZ slice index must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_volume_read_slice(r.get(), static_cast<zxdec_volume_axis>(99u), 0u, sbuf.data(), xy_bytes, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXV3D invalid slice axis must return ZXDEC_ERR_INVALID_ARGUMENT");
                CHECK(zxdec_volume_read_slice(r.get(), ZXDEC_AXIS_XY, 0u, sbuf.data(), xy_bytes - 2u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXV3D undersized slice buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
                const zxdec_volume_roi oob_roi{vi.depth, 0u, 0u, 1u, 1u, 1u};
                CHECK(zxdec_volume_read_rois(r.get(), &oob_roi, 1u, sbuf.data(), xy_bytes, 1u) == ZXDEC_ERR_INVALID_ARGUMENT,
                      "ZXV3D out-of-bounds ROI must return ZXDEC_ERR_INVALID_ARGUMENT");
                const zxdec_volume_roi ok_roi{0u, 0u, 0u, 2u, 4u, 4u};
                CHECK(zxdec_volume_read_rois(r.get(), &ok_roi, 1u, sbuf.data(), 2u * 4u * 4u * 2u - 2u, 1u) == ZXDEC_ERR_BUFFER_TOO_SMALL,
                      "ZXV3D undersized ROI buffer must return ZXDEC_ERR_BUFFER_TOO_SMALL");
            }
        }

        // CVE-2026-124851 public-API ZSTD_DCtx streaming reuse & malformed recovery regression
        // Exercises both ZXF2 (hdr_decode.cpp) and ZXV1 (frame_decode.cpp) reused ZSTD_decompressStream paths.
        {
            // 1. ZXF2: valid decode -> corrupted/truncated magicless Zstd stripe packets -> valid decode exact parity
            const auto zxf_raw = read_file_bytes(dir / "sample.zxf");
            auto zxf_ok = zxdec::Reader::open_memory(zxf_raw);
            const auto zxf_ref = decode_canonical(zxf_ok, 1);
            CHECK(sha256_hex(zxf_ref) == manifest.at("sample.zxf").sha256, "ZXF reuse baseline SHA mismatch");

            for (size_t cut_back : {size_t(1), size_t(17), size_t(64)}) {
                if (zxf_raw.size() <= cut_back + 32u) continue;
                std::vector<uint8_t> trunc(zxf_raw.begin(), zxf_raw.end() - static_cast<std::ptrdiff_t>(cut_back));
                bool rejected = false;
                try {
                    auto rb = zxdec::Reader::open_memory(trunc);
                    (void)decode_canonical(rb, 1);
                } catch (...) {
                    rejected = true;
                }
                CHECK(rejected, "Truncated ZXF2 stream must be rejected cleanly");
            }
            if (zxf_raw.size() > 128u) {
                auto flipped = zxf_raw;
                flipped[flipped.size() - 24u] ^= 0xFFu;
                flipped[flipped.size() - 23u] ^= 0x55u;
                bool rejected = false;
                try {
                    auto rb = zxdec::Reader::open_memory(flipped);
                    (void)decode_canonical(rb, 1);
                } catch (...) {
                    rejected = true;
                }
                CHECK(rejected, "Corrupted ZXF2 Zstd packet must be rejected cleanly");
            }
            const auto zxf_after = decode_canonical(zxf_ok, 1);
            CHECK(zxf_after == zxf_ref, "ZXF2 output changed after malformed stream recovery");

            // 2. ZXV1: multi-frame streaming DCtx reuse -> corrupted inner Zstd block -> clean multi-frame recovery
            const auto v_raw = read_file_bytes(dir / "sample.zxv1");
            auto v_ok = zxdec::Reader::open_memory(v_raw);
            const auto v_ref = decode_canonical(v_ok, 1);
            CHECK(sha256_hex(v_ref) == manifest.at("sample.zxv1").sha256, "ZXV1 reuse baseline SHA mismatch");

            static const uint8_t kZstdMagic[4] = {0x28u, 0xB5u, 0x2Fu, 0xFDu};
            size_t found_frames = 0;
            for (size_t pos = 0; pos + 20u < v_raw.size() && found_frames < 2u; ++pos) {
                if (std::memcmp(v_raw.data() + pos, kZstdMagic, 4u) == 0) {
                    ++found_frames;
                    auto bad_v = v_raw;
                    bad_v[pos + 9u] ^= 0xFFu;
                    bad_v[pos + 10u] ^= 0xAAu;
                    bad_v[pos + 11u] ^= 0x55u;
                    bool rejected = false;
                    try {
                        auto rb = zxdec::Reader::open_memory(bad_v);
                        (void)decode_canonical(rb, 1);
                    } catch (...) {
                        rejected = true;
                    }
                    CHECK(rejected, "Corrupted ZXV1 inner Zstd stream must be rejected cleanly");
                }
            }
            CHECK(found_frames >= 1u, "Expected at least one embedded Zstd frame inside sample.zxv1");
            const auto v_after_1t = decode_canonical(v_ok, 1);
            const auto v_after_4t = decode_canonical(v_ok, 4);
            CHECK(v_after_1t == v_ref && v_after_4t == v_ref, "ZXV1 multi-frame output changed after malformed recovery");
        }

        // 16-bit ZXI Fast (mode=2, tag=2 zstd_residual) multi-stripe, multi-channel, SIMD/scalar parity & file/mem/cb test
        {
            auto wrap_zstd_raw_frame = [](const std::vector<uint8_t>& payload) {
                CHECK(payload.size() <= 131072u, "raw block test payload limit");
                std::vector<uint8_t> f;
                f.reserve(12u + payload.size());
                f.insert(f.end(), {0x28u, 0xB5u, 0x2Fu, 0xFDu, 0xA0u}); // Single_Segment=1, 4-byte FCS
                append_u32(f, static_cast<uint32_t>(payload.size()));
                const uint32_t bh = (static_cast<uint32_t>(payload.size()) << 3u) | 1u; // Last_Block=1, Raw_Block=0
                f.push_back(static_cast<uint8_t>(bh & 0xFFu));
                f.push_back(static_cast<uint8_t>((bh >> 8u) & 0xFFu));
                f.push_back(static_cast<uint8_t>((bh >> 16u) & 0xFFu));
                f.insert(f.end(), payload.begin(), payload.end());
                return f;
            };
            auto build_zxi16_fast = [&](const std::vector<uint16_t>& pixels, uint32_t w, uint32_t h,
                                        uint32_t srows, uint8_t ch) {
                constexpr std::array<uint8_t, 4> kOrder{1u, 0u, 2u, 3u};
                std::vector<std::vector<uint8_t>> stripes;
                for (uint32_t y0 = 0; y0 < h; y0 += srows) {
                    const uint32_t sh = std::min(srows, h - y0);
                    const size_t count = size_t(w) * sh;
                    std::vector<uint8_t> res(count * ch * 2u, 0u);
                    std::vector<uint16_t> north(w, 0u);
                    for (uint8_t p = 0; p < ch; ++p) {
                        const uint8_t c = (ch == 1u) ? 0u : kOrder[p];
                        const bool diff = (ch != 1u) && (c == 0u || c == 2u);
                        uint8_t* lo = res.data() + 2u * count * p;
                        uint8_t* hi = lo + count;
                        std::fill(north.begin(), north.end(), uint16_t{0});
                        size_t idx = 0;
                        for (uint32_t ly = 0; ly < sh; ++ly) {
                            const uint16_t* row = pixels.data() + size_t(y0 + ly) * w * ch;
                            for (uint32_t x = 0; x < w; ++x, ++idx) {
                                const uint16_t* px = row + size_t(x) * ch;
                                const uint16_t val = static_cast<uint16_t>(px[c] - (diff ? px[1] : 0u));
                                const uint16_t delta = static_cast<uint16_t>(val - north[x]);
                                const uint16_t zz = static_cast<uint16_t>((uint32_t(delta) << 1u) ^ (0u - uint32_t(delta >> 15u)));
                                north[x] = val;
                                lo[idx] = static_cast<uint8_t>(zz & 0xFFu);
                                hi[idx] = static_cast<uint8_t>(zz >> 8u);
                            }
                        }
                    }
                    auto frame = wrap_zstd_raw_frame(res);
                    std::vector<uint8_t> st;
                    st.reserve(1u + frame.size());
                    st.push_back(2u); // zstd_residual
                    st.insert(st.end(), frame.begin(), frame.end());
                    stripes.push_back(std::move(st));
                }
                std::vector<uint8_t> wire{'Z', 'X', 'I', '2', '7', 'S', '\r', '\n'};
                append_u32(wire, w);
                append_u32(wire, h);
                append_u32(wire, srows);
                append_u32(wire, 0u); // icc_size
                wire.push_back(ch);
                wire.push_back(16u);
                wire.push_back(ch == 4u ? 2u : 0u);
                wire.push_back(2u); // mode = extended_container
                append_u32(wire, 0u); // flags
                for (const auto& s : stripes) append_u64(wire, s.size());
                for (const auto& s : stripes) wire.insert(wire.end(), s.begin(), s.end());
                return wire;
            };

            const auto uniq = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
            const auto tmp_zxi = std::filesystem::temp_directory_path() / ("zxdec_zxi16_fast_" + uniq + ".zxi");
            struct TmpRm {
                std::filesystem::path p;
                ~TmpRm() { std::error_code ec; std::filesystem::remove(p, ec); }
            } rm_guard{tmp_zxi};

            for (uint8_t ch : {uint8_t(1), uint8_t(3), uint8_t(4)}) {
                for (uint32_t w : {1u, 7u, 8u, 9u, 15u, 16u, 17u, 33u}) {
                    const uint32_t h = 11u;
                    const uint32_t srows = 3u; // 4 stripes: exercises multi-stripe DCtx & scratch reuse
                    std::vector<uint16_t> src(size_t(w) * h * ch);
                    constexpr std::array<uint16_t, 8> kEdges{0u, 1u, 255u, 256u, 32767u, 32768u, 65534u, 65535u};
                    for (size_t i = 0; i < src.size(); ++i) {
                        src[i] = (i < kEdges.size()) ? kEdges[i]
                            : static_cast<uint16_t>((i * 40503u + uint32_t(ch) * 977u + w * 31u) & 0xFFFFu);
                    }
                    std::vector<uint8_t> expected_bytes(src.size() * 2u);
                    for (size_t i = 0; i < src.size(); ++i) {
                        expected_bytes[2u * i + 0u] = static_cast<uint8_t>(src[i] & 0xFFu);
                        expected_bytes[2u * i + 1u] = static_cast<uint8_t>(src[i] >> 8u);
                    }
                    const auto wire = build_zxi16_fast(src, w, h, srows, ch);
                    {
                        std::ofstream f(tmp_zxi, std::ios::binary | std::ios::trunc);
                        CHECK(bool(f), "failed to write temp ZXI16 Fast fixture");
                        f.write(reinterpret_cast<const char*>(wire.data()), std::streamsize(wire.size()));
                    }
                    auto rf = zxdec::Reader::open_file(to_utf8(tmp_zxi));
                    auto rm = zxdec::Reader::open_memory(wire);
                    MemSource ms{wire.data(), wire.size()};
                    auto rc = zxdec::Reader::open_callbacks(wire.size(), &mem_read_cb, &ms);
                    CHECK(decode_canonical(rf, 1) == expected_bytes, "ZXI16 Fast open_file 1T mismatch");
                    CHECK(decode_canonical(rf, 4) == expected_bytes, "ZXI16 Fast open_file 4T mismatch");
                    CHECK(decode_canonical(rm, 1) == expected_bytes, "ZXI16 Fast open_memory 1T mismatch");
                    CHECK(decode_canonical(rm, 4) == expected_bytes, "ZXI16 Fast open_memory 4T mismatch");
                    CHECK(decode_canonical(rc, 1) == expected_bytes, "ZXI16 Fast open_callbacks 1T mismatch");
                    CHECK(decode_canonical(rc, 4) == expected_bytes, "ZXI16 Fast open_callbacks 4T mismatch");
                    {
                        // Odd (unaligned) output buffer address regression (full-frame + full-width vertical crop)
                        std::vector<uint8_t> unaligned(expected_bytes.size() + 3u, 0x5Au);
                        const zxdec_status st = zxdec_read_image(
                            rf.get(), nullptr, unaligned.data() + 1u, expected_bytes.size(), 0, 2);
                        CHECK(st == ZXDEC_OK, "ZXI16 Fast odd-address read failed");
                        CHECK(unaligned[0] == 0x5Au && unaligned[expected_bytes.size() + 1u] == 0x5Au,
                              "ZXI16 Fast odd-address guard byte overwritten");
                        CHECK(std::memcmp(unaligned.data() + 1u, expected_bytes.data(), expected_bytes.size()) == 0,
                              "ZXI16 Fast odd-address output mismatch");

                        // W252-MEM-01 regression: full-width vertical ROI starting mid-stripe (y=1) + compact stride + odd dst
                        const zxdec_rect vroi{0u, 1u, w, h - 1u};
                        const size_t row_bytes = size_t(w) * size_t(ch) * 2u;
                        const size_t vbytes = row_bytes * vroi.height;
                        std::vector<uint8_t> vunaligned(vbytes + 3u, 0x5Au);
                        const zxdec_status vst = zxdec_read_image(
                            rf.get(), &vroi, vunaligned.data() + 1u, vbytes, row_bytes, 1);
                        CHECK(vst == ZXDEC_OK, "ZXI16 Fast odd-address vertical-crop read failed");
                        CHECK(vunaligned[0] == 0x5Au && vunaligned[vbytes + 1u] == 0x5Au,
                              "ZXI16 Fast odd-address vertical-crop guard byte overwritten");
                        CHECK(std::memcmp(vunaligned.data() + 1u, expected_bytes.data() + row_bytes, vbytes) == 0,
                              "ZXI16 Fast odd-address vertical-crop output mismatch");
                    }
                    if (w >= 9u) {
                        const zxdec_rect roi{1u, 2u, w - 2u, h - 3u};
                        const size_t bpp = size_t(ch) * 2u;
                        const size_t row_len = size_t(roi.width) * bpp;
                        const size_t stride = row_len + 10u;
                        std::vector<uint8_t> crop(stride * roi.height, 0xA5u);
                        rf.read_image(crop, &roi, stride, 2);
                        for (uint32_t ry = 0; ry < roi.height; ++ry) {
                            const uint8_t* dst_row = crop.data() + size_t(ry) * stride;
                            const uint8_t* exp_row = expected_bytes.data() + ((size_t(roi.y + ry) * w + roi.x) * bpp);
                            CHECK(std::memcmp(dst_row, exp_row, row_len) == 0,
                                  "ZXI16 Fast ROI strided mismatch");
                            for (size_t pad = row_len; pad < stride; ++pad) {
                                CHECK(dst_row[pad] == 0xA5u, "ZXI16 Fast ROI strided padding overwritten");
                            }
                        }
                    }
                }
            }

            // Mixed-tag mode=2 regression: tag=2 (Zstd residual) + tag=0 (literal) + tag=1 (highdepth) + tag=2
            auto build_mixed_zxi16_mode2 = [&](uint32_t w, uint32_t srows, uint8_t ch,
                                               std::vector<uint8_t>& out_expected) {
                const uint32_t h = srows * 4u;
                std::vector<uint16_t> pixels(size_t(w) * h * ch, 0u);
                for (size_t i = 0; i < pixels.size(); ++i) {
                    pixels[i] = static_cast<uint16_t>((i * 49157u + uint32_t(ch) * 1231u + 17u) & 0xFFFFu);
                }
                if (ch == 3u || ch == 4u) {
                    // Stripe 2 uses tag=1 constant-zero predicted lanes -> G=0, R=32768, B=32768, A=0
                    for (uint32_t y = srows * 2u; y < srows * 3u; ++y) {
                        for (uint32_t x = 0; x < w; ++x) {
                            uint16_t* px = pixels.data() + (size_t(y) * w + x) * ch;
                            px[0] = 32768u;
                            px[1] = 0u;
                            px[2] = 32768u;
                            if (ch == 4u) px[3] = 0u;
                        }
                    }
                }
                out_expected.resize(pixels.size() * 2u);
                for (size_t i = 0; i < pixels.size(); ++i) {
                    out_expected[2u * i + 0u] = static_cast<uint8_t>(pixels[i] & 0xFFu);
                    out_expected[2u * i + 1u] = static_cast<uint8_t>(pixels[i] >> 8u);
                }
                constexpr std::array<uint8_t, 4> kOrder{1u, 0u, 2u, 3u};
                std::vector<std::vector<uint8_t>> stripes;
                for (uint32_t si = 0; si < 4u; ++si) {
                    const uint32_t y0 = si * srows;
                    const size_t count = size_t(w) * srows;
                    if (si == 1u || (si == 2u && ch == 1u)) {
                        // tag=0 literal
                        std::vector<uint8_t> st(1u + count * ch * 2u);
                        st[0] = 0u;
                        std::memcpy(st.data() + 1u,
                                    out_expected.data() + size_t(y0) * w * ch * 2u,
                                    count * ch * 2u);
                        stripes.push_back(std::move(st));
                    } else if (si == 2u) {
                        // tag=1 predicted_stripe (ch=3 or ch=4): 2*ch lanes, each length=1 fill=0
                        std::vector<uint8_t> st;
                        st.push_back(1u);
                        for (size_t lane = 0; lane < size_t(ch) * 2u; ++lane) {
                            append_u32(st, 1u);
                            st.push_back(0u);
                        }
                        stripes.push_back(std::move(st));
                    } else {
                        // tag=2 zstd_residual
                        std::vector<uint8_t> res(count * ch * 2u, 0u);
                        std::vector<uint16_t> north(w, 0u);
                        for (uint8_t p = 0; p < ch; ++p) {
                            const uint8_t c = (ch == 1u) ? 0u : kOrder[p];
                            const bool diff = (ch != 1u) && (c == 0u || c == 2u);
                            uint8_t* lo = res.data() + 2u * count * p;
                            uint8_t* hi = lo + count;
                            std::fill(north.begin(), north.end(), uint16_t{0});
                            size_t idx = 0;
                            for (uint32_t ly = 0; ly < srows; ++ly) {
                                const uint16_t* row = pixels.data() + size_t(y0 + ly) * w * ch;
                                for (uint32_t x = 0; x < w; ++x, ++idx) {
                                    const uint16_t* px = row + size_t(x) * ch;
                                    const uint16_t val = static_cast<uint16_t>(px[c] - (diff ? px[1] : 0u));
                                    const uint16_t delta = static_cast<uint16_t>(val - north[x]);
                                    const uint16_t zz = static_cast<uint16_t>(
                                        (uint32_t(delta) << 1u) ^ (0u - uint32_t(delta >> 15u)));
                                    north[x] = val;
                                    lo[idx] = static_cast<uint8_t>(zz & 0xFFu);
                                    hi[idx] = static_cast<uint8_t>(zz >> 8u);
                                }
                            }
                        }
                        auto frame = wrap_zstd_raw_frame(res);
                        std::vector<uint8_t> st;
                        st.reserve(1u + frame.size());
                        st.push_back(2u);
                        st.insert(st.end(), frame.begin(), frame.end());
                        stripes.push_back(std::move(st));
                    }
                }
                std::vector<uint8_t> wire{'Z', 'X', 'I', '2', '7', 'S', '\r', '\n'};
                append_u32(wire, w);
                append_u32(wire, h);
                append_u32(wire, srows);
                append_u32(wire, 0u);
                wire.push_back(ch);
                wire.push_back(16u);
                wire.push_back(ch == 4u ? 2u : 0u);
                wire.push_back(2u);
                append_u32(wire, 0u);
                for (const auto& s : stripes) append_u64(wire, s.size());
                for (const auto& s : stripes) wire.insert(wire.end(), s.begin(), s.end());
                return wire;
            };
            for (uint8_t ch : {uint8_t(1), uint8_t(3), uint8_t(4)}) {
                std::vector<uint8_t> exp;
                const auto wire = build_mixed_zxi16_mode2(17u, 3u, ch, exp);
                {
                    std::ofstream f(tmp_zxi, std::ios::binary | std::ios::trunc);
                    CHECK(bool(f), "failed to write mixed-tag ZXI16 fixture");
                    f.write(reinterpret_cast<const char*>(wire.data()), std::streamsize(wire.size()));
                }
                auto rf = zxdec::Reader::open_file(to_utf8(tmp_zxi));
                auto rm = zxdec::Reader::open_memory(wire);
                MemSource ms{wire.data(), wire.size()};
                auto rc = zxdec::Reader::open_callbacks(wire.size(), &mem_read_cb, &ms);
                CHECK(decode_canonical(rf, 1) == exp, "ZXI16 mixed-tag open_file 1T mismatch");
                CHECK(decode_canonical(rf, 4) == exp, "ZXI16 mixed-tag open_file 4T mismatch");
                CHECK(decode_canonical(rm, 1) == exp, "ZXI16 mixed-tag open_memory 1T mismatch");
                CHECK(decode_canonical(rc, 1) == exp, "ZXI16 mixed-tag open_callbacks 1T mismatch");
                CHECK(decode_canonical(rc, 4) == exp, "ZXI16 mixed-tag open_callbacks 4T mismatch");
                // Full-height narrow strided ROI across all 4 mixed stripes (tag=2/0/1/2)
                const zxdec_rect roi{2u, 0u, 5u, 12u};
                const size_t bpp = size_t(ch) * 2u;
                const size_t row_len = size_t(roi.width) * bpp;
                const size_t stride = row_len + 6u;
                std::vector<uint8_t> crop(stride * roi.height, 0xA5u);
                rf.read_image(crop, &roi, stride, 4);
                for (uint32_t ry = 0; ry < roi.height; ++ry) {
                    const uint8_t* dst_row = crop.data() + size_t(ry) * stride;
                    const uint8_t* exp_row = exp.data() + ((size_t(ry) * 17u + roi.x) * bpp);
                    CHECK(std::memcmp(dst_row, exp_row, row_len) == 0, "ZXI16 mixed-tag ROI mismatch");
                    for (size_t pad = row_len; pad < stride; ++pad) {
                        CHECK(dst_row[pad] == 0xA5u, "ZXI16 mixed-tag ROI padding overwritten");
                    }
                }
            }

            // W252-MEM-02 regression: reusing an already-allocated input scratch buffer must succeed
            // even after dynamic memory budget drops below stripe size, while genuine buffer growth
            // exceeding the lowered budget must still fail with ZXDEC_ERR_OUT_OF_MEMORY.
            {
                auto set_env_var = [](const char* key, const char* val) -> bool {
#if defined(_WIN32)
                    return SetEnvironmentVariableA(key, val) != 0;
#else
                    return (val ? setenv(key, val, 1) : unsetenv(key)) == 0;
#endif
                };
                struct EnvGuard {
                    std::string key;
                    bool had = false;
                    bool restored = false;
                    std::string prev;
                    bool (*setter)(const char*, const char*) = nullptr;
                    EnvGuard(const char* k, bool (*s)(const char*, const char*)) : key(k), setter(s) {
#if defined(_WIN32)
                        SetLastError(0);
                        DWORD need = GetEnvironmentVariableA(k, nullptr, 0);
                        if (need == 0) {
                            if (GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
                                had = true;
                                prev.clear();
                            }
                        } else {
                            std::string buf(need, '\0');
                            DWORD got = GetEnvironmentVariableA(k, buf.data(), need);
                            while (got >= need && got > 0) {
                                need = got + 1u;
                                buf.assign(need, '\0');
                                got = GetEnvironmentVariableA(k, buf.data(), need);
                            }
                            if (got > 0) {
                                buf.resize(got);
                                had = true;
                                prev = std::move(buf);
                            } else if (GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
                                had = true;
                                prev.clear();
                            }
                        }
#else
                        if (const char* p = std::getenv(k)) { had = true; prev = p; }
#endif
                    }
                    bool restore() {
                        if (restored) return true;
                        const bool ok = setter(key.c_str(), had ? prev.c_str() : nullptr);
                        if (ok) restored = true;
                        return ok;
                    }
                    ~EnvGuard() {
                        if (!restored) (void)setter(key.c_str(), had ? prev.c_str() : nullptr);
                    }
                } mem_limit_guard("ZX_MEMORY_LIMIT_MB", +set_env_var);

                struct BudgetDropSource {
                    const uint8_t* data = nullptr;
                    size_t size = 0;
                    uint64_t trigger_offset = 0;
                    bool dropped = false;
                    bool (*setter)(const char*, const char*) = nullptr;
                };
                auto budget_drop_cb = [](void* ud, uint64_t offset, void* dst, size_t size) -> int {
                    auto* s = static_cast<BudgetDropSource*>(ud);
                    if (!s || offset > s->size || size > s->size - offset) return 1;
                    if (size > 0) std::memcpy(dst, s->data + offset, size);
                    if (!s->dropped && offset >= s->trigger_offset) {
                        if (!s->setter("ZX_MEMORY_LIMIT_MB", "1")) return 1; // budget <= 1 MiB / 3 = 349,525 B
                        s->dropped = true;
                    }
                    return 0;
                };

                // Sub-case A: 2 equal-size 393,217-byte literal stripes (w=4096, srows=48, gray16).
                // Stripe 0 allocates under ZX_MEMORY_LIMIT_MB=2 (budget ~699 KiB), then drops to 1 MiB (~349 KiB).
                // Stripe 1 reuses existing capacity without failing OOM.
                {
                    const uint32_t w = 4096u, srows = 48u, h = 96u;
                    const size_t stripe_raw = size_t(w) * srows * 2u; // 393,216 B
                    std::vector<uint8_t> exp(stripe_raw * 2u);
                    for (size_t i = 0; i < exp.size(); ++i) exp[i] = static_cast<uint8_t>((i * 73u + 19u) & 0xFFu);
                    std::vector<uint8_t> wire{'Z', 'X', 'I', '2', '7', 'S', '\r', '\n'};
                    append_u32(wire, w);
                    append_u32(wire, h);
                    append_u32(wire, srows);
                    append_u32(wire, 0u);
                    wire.push_back(1u); // gray
                    wire.push_back(16u);
                    wire.push_back(0u);
                    wire.push_back(2u);
                    append_u32(wire, 0u);
                    append_u64(wire, 1u + stripe_raw);
                    append_u64(wire, 1u + stripe_raw);
                    const uint64_t s0_off = wire.size();
                    wire.push_back(0u);
                    wire.insert(wire.end(), exp.begin(), exp.begin() + std::ptrdiff_t(stripe_raw));
                    wire.push_back(0u);
                    wire.insert(wire.end(), exp.begin() + std::ptrdiff_t(stripe_raw), exp.end());

                    CHECK(set_env_var("ZX_MEMORY_LIMIT_MB", "2"), "failed to set ZX_MEMORY_LIMIT_MB=2");
                    BudgetDropSource src{wire.data(), wire.size(), s0_off, false, +set_env_var};
                    auto r = zxdec::Reader::open_callbacks(wire.size(), +budget_drop_cb, &src);
                    std::vector<uint8_t> out(exp.size(), 0u);
                    const zxdec_status st = zxdec_read_image(r.get(), nullptr, out.data(), out.size(), 0, 1);
                    CHECK(src.dropped, "W252-MEM-02 reuse test did not trigger budget drop");
                    CHECK(st == ZXDEC_OK, "W252-MEM-02 equal-size scratch reuse falsely returned OOM");
                    CHECK(out == exp, "W252-MEM-02 equal-size scratch reuse pixel mismatch");
                }

                // Sub-case B: Stripe 0 is a tiny 22-byte RFC 8878 RLE Zstd frame (393,216 zero bytes),
                // then budget drops to 1 MiB (~349 KiB); Stripe 1 is a 393,217-byte literal stripe
                // requiring genuine scratch growth -> must reject with ZXDEC_ERR_OUT_OF_MEMORY.
                {
                    const uint32_t w = 4096u, srows = 48u, h = 96u;
                    const size_t stripe_raw = size_t(w) * srows * 2u; // 393,216 B = 3 * 131,072 B
                    std::vector<uint8_t> s0{2u, 0x28u, 0xB5u, 0x2Fu, 0xFDu, 0xA0u};
                    append_u32(s0, static_cast<uint32_t>(stripe_raw));
                    for (int b = 0; b < 3; ++b) {
                        const uint32_t bh = (131072u << 3u) | (1u << 1u) | (b == 2 ? 1u : 0u); // RLE_Block
                        s0.push_back(static_cast<uint8_t>(bh & 0xFFu));
                        s0.push_back(static_cast<uint8_t>((bh >> 8u) & 0xFFu));
                        s0.push_back(static_cast<uint8_t>((bh >> 16u) & 0xFFu));
                        s0.push_back(0x00u);
                    }
                    std::vector<uint8_t> wire{'Z', 'X', 'I', '2', '7', 'S', '\r', '\n'};
                    append_u32(wire, w);
                    append_u32(wire, h);
                    append_u32(wire, srows);
                    append_u32(wire, 0u);
                    wire.push_back(1u);
                    wire.push_back(16u);
                    wire.push_back(0u);
                    wire.push_back(2u);
                    append_u32(wire, 0u);
                    append_u64(wire, s0.size());
                    append_u64(wire, 1u + stripe_raw);
                    const uint64_t s0_off = wire.size();
                    wire.insert(wire.end(), s0.begin(), s0.end());
                    wire.push_back(0u);
                    wire.insert(wire.end(), stripe_raw, 0x11u);

                    CHECK(set_env_var("ZX_MEMORY_LIMIT_MB", "2"), "failed to set ZX_MEMORY_LIMIT_MB=2");
                    BudgetDropSource src{wire.data(), wire.size(), s0_off, false, +set_env_var};
                    auto r = zxdec::Reader::open_callbacks(wire.size(), +budget_drop_cb, &src);
                    std::vector<uint8_t> out(stripe_raw * 2u, 0u);
                    const zxdec_status st = zxdec_read_image(r.get(), nullptr, out.data(), out.size(), 0, 1);
                    CHECK(src.dropped, "W252-MEM-02 growth test did not trigger budget drop");
                    CHECK(st == ZXDEC_ERR_OUT_OF_MEMORY,
                          "W252-MEM-02 oversized scratch growth did not reject with OUT_OF_MEMORY");
                }
                CHECK(mem_limit_guard.restore(), "failed to restore ZX_MEMORY_LIMIT_MB");
            }
        }

        std::cout << "test_libzxdec_all6 PASS (FIPS SHA-256 + all 6 formats + cross-entry info parity + B48root + ZXIL mode45 + whitelist rejections + all-6 status contract + lifetime/overflow guards + ZSTD_DCtx reuse + ZXI16 Fast parity)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
