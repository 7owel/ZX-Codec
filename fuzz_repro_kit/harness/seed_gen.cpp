/* SPDX-License-Identifier: Apache-2.0 */
/* Valid multi-mode R_ref seed generator for out-of-tree fuzzing corpus */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "zx_zxi_ref.h"
#include "zstd.h"

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static void append_le(Bytes& b, unsigned n, uint64_t v) {
    for (unsigned i = 0; i < n; ++i) b.push_back(uint8_t(v >> (8 * i)));
}

static Bytes zstd_pack(const Bytes& raw) {
    Bytes out(ZSTD_compressBound(raw.size()));
    size_t sz = ZSTD_compress(out.data(), out.size(), raw.data(), raw.size(), 1);
    if (ZSTD_isError(sz)) std::abort();
    out.resize(sz);
    return out;
}

static int zstd_cb(void*, const uint8_t* src, size_t src_size,
                   uint8_t* dst, size_t cap, size_t* written) {
    if (ZSTD_findFrameCompressedSize(src, src_size) != src_size) return 1;
    if (ZSTD_getDictID_fromFrame(src, src_size) != 0) return 1;
    size_t r = ZSTD_decompress(dst, cap, src, src_size);
    if (ZSTD_isError(r)) return 1;
    *written = r;
    return 0;
}

static Bytes make_zxi27s(uint32_t w, uint32_t h, uint32_t srows, uint8_t ch, uint8_t depth,
                         uint8_t alpha, uint8_t family, const std::vector<Bytes>& stripes,
                         const Bytes& icc = {}) {
    Bytes r{'Z','X','I','2','7','S','\r','\n'};
    append_le(r, 4, w);
    append_le(r, 4, h);
    append_le(r, 4, srows);
    append_le(r, 4, icc.size());
    r.push_back(ch); r.push_back(depth); r.push_back(alpha); r.push_back(family);
    append_le(r, 4, 0);
    r.insert(r.end(), icc.begin(), icc.end());
    for (const auto& s : stripes) append_le(r, 8, s.size());
    for (const auto& s : stripes) r.insert(r.end(), s.begin(), s.end());
    return r;
}

static Bytes make_zxti(uint32_t w, uint32_t h, const std::vector<Bytes>& tiles, const Bytes& icc = {}) {
    uint32_t bw = w < 512 ? w : 512;
    uint32_t bh = h < 512 ? h : 512;
    Bytes r{'Z','X','T','I'};
    append_le(r, 4, w);
    append_le(r, 4, h);
    uint8_t hdr8[8] = {8, 1, 1, 0, 0, 0, 0, 0};
    r.insert(r.end(), hdr8, hdr8 + 8);
    append_le(r, 4, icc.size());
    r.insert(r.end(), icc.begin(), icc.end());
    append_le(r, 4, bw);
    append_le(r, 4, bh);
    append_le(r, 4, tiles.size());
    for (const auto& t : tiles) append_le(r, 4, t.size());
    for (const auto& t : tiles) r.insert(r.end(), t.begin(), t.end());
    return r;
}

/* Build a valid 4-way rANS stream for an all-zero or simple 2-symbol plane */
static Bytes make_const_plane(uint8_t val) {
    Bytes b;
    append_le(b, 4, 1); /* n == 1 -> constant fill */
    b.push_back(val);
    return b;
}

static Bytes make_raw_plane(const Bytes& data) {
    Bytes b;
    append_le(b, 4, 0); /* n == 0 -> raw */
    b.insert(b.end(), data.begin(), data.end());
    return b;
}

static Bytes make_rans_2sym_plane(size_t count, uint8_t s0, uint8_t s1) {
    /* Encode count symbols (alternating s0/s1) with equal freq 2048/2048 in 4-way rANS */
    uint32_t states[4] = {1u << 23, 1u << 23, 1u << 23, 1u << 23};
    Bytes rev;
    for (size_t k = count; k > 0; --k) {
        size_t idx = k - 1;
        uint8_t sym = (idx & 1) ? s1 : s0;
        uint16_t freq = 2048;
        uint16_t start = (sym == s0) ? 0 : 2048;
        uint32_t x = states[idx & 3];
        uint32_t x_max = ((1u << 23) >> 12) << 8;
        x_max *= freq;
        while (x >= x_max) {
            rev.push_back(uint8_t(x & 0xff));
            x >>= 8;
        }
        states[idx & 3] = ((x / freq) << 12) + (x % freq) + start;
    }
    Bytes body;
    body.push_back(1); /* used = 2 */
    body.push_back(s0); append_le(body, 2, 2048);
    body.push_back(s1); append_le(body, 2, 2048);
    for (int j = 0; j < 4; ++j) append_le(body, 4, states[j]);
    for (size_t i = rev.size(); i > 0; --i) body.push_back(rev[i - 1]);
    Bytes out;
    append_le(out, 4, body.size());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

/* Build a valid Z8MP tile where all 12 contexts put freq=4096 on symbol 0 (so every symbol decodes to 0 cleanly!) */
static Bytes make_z8mp_tile(uint32_t w, uint32_t h, bool compress_table) {
    Bytes tbl(6144, 0);
    for (unsigned j = 0; j < 12; ++j) {
        /* symbol 0 has freq 4096 */
        tbl[j * 512 + 0] = 0x00;
        tbl[j * 512 + 1] = 0x10;
    }
    Bytes body;
    if (compress_table) {
        Bytes zt = zstd_pack(tbl);
        body.push_back(1);
        append_le(body, 4, zt.size());
        body.insert(body.end(), zt.begin(), zt.end());
    } else {
        body.push_back(0);
        append_le(body, 4, tbl.size());
        body.insert(body.end(), tbl.begin(), tbl.end());
    }
    /* With freq=4096, start=0, x = 4096*(x>>12) + (x&4095) - 0 = x! So initial state = RANS_BASE stays RANS_BASE! */
    for (int j = 0; j < 4; ++j) append_le(body, 4, 1u << 23);

    Bytes tile{'Z','8','M','P'};
    append_le(tile, 4, w);
    append_le(tile, 4, h);
    append_le(tile, 4, 0);
    append_le(tile, 4, 84);
    append_le(tile, 4, body.size());
    tile.insert(tile.end(), body.begin(), body.end());
    return tile;
}

static void save_seed(const fs::path& dir, const std::string& name, const Bytes& data) {
    fs::create_directories(dir);
    std::ofstream f(dir / name, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

int main(int argc, char** argv) {
    fs::path corpus_root = argc > 1 ? fs::path(argv[1]) : fs::path("corpus");
    std::vector<std::pair<std::string, Bytes>> valid_seeds;

    /* 1. Minimum 1x1 RGB8 family 3 tag 0 */
    {
        Bytes s{0, 0x12, 0x34, 0x56};
        valid_seeds.push_back({"01_min_rgb8_f3_t0.zxi", make_zxi27s(1, 1, 1, 3, 8, 0, 3, {s})});
    }
    /* 2. Minimum 1x1 RGBA16 family 0 tag 0 */
    {
        Bytes s{0, 1, 0, 0, 1, 0xff, 0xff, 0, 0};
        valid_seeds.push_back({"02_min_rgba16_f0_t0.zxi", make_zxi27s(1, 1, 1, 4, 16, 2, 0, {s})});
    }
    /* 3. 10-bit RGB family 0 tag 0 with ICC */
    {
        Bytes s{0};
        for (int i = 0; i < 4 * 3 * 3; ++i) append_le(s, 2, (i * 37) & 0x3FF);
        Bytes icc{'I','C','C','_','T','E','S','T','0','1','2','3'};
        valid_seeds.push_back({"03_rgb10_f0_t0_icc.zxi", make_zxi27s(4, 3, 3, 3, 10, 0, 0, {s}, icc)});
    }
    /* 4. Family 0 tag 1 high_depth 8-bit RGB with const + raw + rANS planes (32x4 = 128 pixels) */
    {
        Bytes s{1};
        Bytes c0 = make_rans_2sym_plane(128, 0, 2);
        Bytes c1 = make_const_plane(4);
        Bytes raw(128, 1);
        Bytes c2 = make_raw_plane(raw);
        s.insert(s.end(), c0.begin(), c0.end());
        s.insert(s.end(), c1.begin(), c1.end());
        s.insert(s.end(), c2.begin(), c2.end());
        valid_seeds.push_back({"04_rgb8_f0_t1_rans.zxi", make_zxi27s(32, 4, 4, 3, 8, 0, 0, {s})});
    }
    /* 5. Family 0 tag 1 high_depth 16-bit RGBA with rANS + const planes (16x4 = 64 pixels) */
    {
        Bytes s{1};
        for (int p = 0; p < 8; ++p) {
            Bytes pl = (p % 2 == 0) ? make_rans_2sym_plane(64, 0, 3) : make_const_plane(0);
            s.insert(s.end(), pl.begin(), pl.end());
        }
        valid_seeds.push_back({"05_rgba16_f0_t1_rans.zxi", make_zxi27s(16, 4, 4, 4, 16, 1, 0, {s})});
    }
    /* 6. Family 3 tag 1 Zstd direct frame (16x8 RGBA8, 2 stripes) */
    {
        Bytes raw1(16 * 4 * 4, 0x33), raw2(16 * 4 * 4, 0x77);
        Bytes s1{1}, s2{1};
        Bytes z1 = zstd_pack(raw1), z2 = zstd_pack(raw2);
        s1.insert(s1.end(), z1.begin(), z1.end());
        s2.insert(s2.end(), z2.begin(), z2.end());
        valid_seeds.push_back({"06_rgba8_f3_t1_zstd_2stripes.zxi", make_zxi27s(16, 8, 4, 4, 8, 1, 3, {s1, s2})});
    }
    /* 7. Family 3 tag 2 Zstd vertical8 (13x5 RGB8 and 13x5 RGBA8) */
    {
        size_t area = 13 * 5;
        size_t n3 = 24 * (1 + (area - 1) / 8);
        Bytes raw3(n3, 0x11), s3{2}, z3 = zstd_pack(raw3);
        s3.insert(s3.end(), z3.begin(), z3.end());
        valid_seeds.push_back({"07_rgb8_f3_t2_vert8.zxi", make_zxi27s(13, 5, 5, 3, 8, 0, 3, {s3})});

        size_t n4 = n3 + area;
        Bytes raw4(n4, 0x22), s4{2}, z4 = zstd_pack(raw4);
        s4.insert(s4.end(), z4.begin(), z4.end());
        valid_seeds.push_back({"08_rgba8_f3_t2_vert8.zxi", make_zxi27s(13, 5, 5, 4, 8, 2, 3, {s4})});
    }
    /* 8. Family 2 tag 2 Zstd vertical16 (9x7 RGB16 and RGBA16) */
    {
        Bytes raw3(9 * 7 * 6, 0x05), s3{2}, z3 = zstd_pack(raw3);
        s3.insert(s3.end(), z3.begin(), z3.end());
        valid_seeds.push_back({"09_rgb16_f2_t2_vert16.zxi", make_zxi27s(9, 7, 7, 3, 16, 0, 2, {s3})});

        Bytes raw4(9 * 7 * 8, 0x07), s4{2}, z4 = zstd_pack(raw4);
        s4.insert(s4.end(), z4.begin(), z4.end());
        valid_seeds.push_back({"10_rgba16_f2_t2_vert16.zxi", make_zxi27s(9, 7, 7, 4, 16, 1, 2, {s4})});
    }
    /* 9. Family 3 tag 4 -> high_depth wrapper */
    {
        Bytes s{4, 1};
        for (int c = 0; c < 3; ++c) {
            Bytes pl = make_const_plane(uint8_t(c * 5));
            s.insert(s.end(), pl.begin(), pl.end());
        }
        valid_seeds.push_back({"11_rgb8_f3_t4_hd.zxi", make_zxi27s(8, 4, 4, 3, 8, 0, 3, {s})});
    }
    /* 10. Family 3 tag 5 -> Z8MP tile (compressed table & raw table) */
    {
        Bytes s1{5}, t1 = make_z8mp_tile(8, 8, true);
        s1.insert(s1.end(), t1.begin(), t1.end());
        valid_seeds.push_back({"12_rgb8_f3_t5_z8mp_zstd.zxi", make_zxi27s(8, 8, 8, 3, 8, 0, 3, {s1})});

        Bytes s2{5}, t2 = make_z8mp_tile(6, 5, false);
        s2.insert(s2.end(), t2.begin(), t2.end());
        valid_seeds.push_back({"13_rgb8_f3_t5_z8mp_raw.zxi", make_zxi27s(6, 5, 5, 3, 8, 0, 3, {s2})});
    }
    /* 11. ZXTI tiled 1-tile and 2x2 multi-tile (520x520 using compact Zstd tables!) */
    {
        Bytes t1 = make_z8mp_tile(8, 8, true);
        valid_seeds.push_back({"14_zxti_1tile_zstd.zxi", make_zxti(8, 8, {t1})});

        Bytes t2 = make_z8mp_tile(5, 7, false);
        Bytes icc{'Z','X','T','I','I','C','C'};
        valid_seeds.push_back({"15_zxti_1tile_raw_icc.zxi", make_zxti(5, 7, {t2}, icc)});

        Bytes tl = make_z8mp_tile(512, 512, true);
        Bytes tr = make_z8mp_tile(8, 512, true);
        Bytes bl = make_z8mp_tile(512, 8, true);
        Bytes br = make_z8mp_tile(8, 8, true);
        valid_seeds.push_back({"16_zxti_2x2_multitile.zxi", make_zxti(520, 520, {tl, tr, bl, br})});
    }

    int verified = 0;
    for (const auto& [name, bytes] : valid_seeds) {
        zx_zxi_ref_info info{};
        if (zx_zxi_ref_probe(bytes.data(), bytes.size(), &info) != ZX_ZXI_REF_OK) {
            std::fprintf(stderr, "SEED PROBE FAILED: %s\n", name.c_str());
            return 2;
        }
        size_t bpp = info.channels * (info.depth == 8 ? 1u : 2u);
        Bytes out((size_t)info.width * info.height * bpp);
        zx_zxi_ref_decode_opts opts{};
        opts.zstd = zstd_cb;
        zx_zxi_ref_status st = zx_zxi_ref_decode(bytes.data(), bytes.size(), &opts, out.data(), out.size(), 0, &info);
        if (st != ZX_ZXI_REF_OK) {
            std::fprintf(stderr, "SEED DECODE FAILED: %s -> %s\n", name.c_str(), zx_zxi_ref_status_string(st));
            return 3;
        }
        ++verified;

        /* Distribute into all 4 target corpora */
        save_seed(corpus_root / "fuzz_probe", name, bytes);
        save_seed(corpus_root / "fuzz_decode_full", name, bytes);

        /* Prepend 20-byte ROI control header for fuzz_decode_roi_stride */
        Bytes roi_seed;
        append_le(roi_seed, 4, 1); /* roi.x */
        append_le(roi_seed, 4, 1); /* roi.y */
        append_le(roi_seed, 4, 4); /* roi.w */
        append_le(roi_seed, 4, 4); /* roi.h */
        append_le(roi_seed, 2, 13); /* stride padding */
        roi_seed.push_back(0x03);   /* has_roi=1, use_zstd=1, valid in-bounds */
        roi_seed.push_back(0x00);
        roi_seed.insert(roi_seed.end(), bytes.begin(), bytes.end());
        save_seed(corpus_root / "fuzz_decode_roi_stride", name, roi_seed);

        /* Prepend 2-byte fault-mode header for fuzz_decode_zstd_edge */
        for (uint8_t m : {uint8_t(0), uint8_t(3), uint8_t(4)}) {
            Bytes edge_seed{m, 0x00};
            edge_seed.insert(edge_seed.end(), bytes.begin(), bytes.end());
            save_seed(corpus_root / "fuzz_decode_zstd_edge", "m" + std::to_string(m) + "_" + name, edge_seed);
        }
    }
    std::printf("SEED_GEN_OK verified=%d\n", verified);
    return 0;
}
