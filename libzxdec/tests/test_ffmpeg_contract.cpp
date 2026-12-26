// SPDX-License-Identifier: Apache-2.0
// FFmpeg contract adapter verification test linking ONLY libzxdec.

#include "../examples/ffmpeg_contract_adapter.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string to_utf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::vector<uint8_t> slurp(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot read " + p.string());
    const auto n = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> out(static_cast<size_t>(n));
    if (n > 0 && !f.read(reinterpret_cast<char*>(out.data()), n)) throw std::runtime_error("read failed");
    return out;
}

#define CHECK(cond, msg) do { if (!(cond)) throw std::runtime_error(std::string("FFMPEG CHECK FAILED: ") + (msg)); } while (0)

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) return 2;
        const std::filesystem::path dir(argv[1]);

        ffmpeg_contract::Zxv1DecoderContext ctx_file;
        CHECK(ctx_file.open_container_file(to_utf8(dir / "sample.zxv1")), ctx_file.last_error());
        CHECK(ctx_file.frame_count() == 3, "frame_count");

        const auto container_bytes = slurp(dir / "sample.zxv1");
        ffmpeg_contract::Zxv1DecoderContext ctx_mem;
        CHECK(ctx_mem.open_container_memory(container_bytes.data(), container_bytes.size()), ctx_mem.last_error());
        CHECK(ctx_mem.frame_count() == ctx_file.frame_count(), "mem frame_count");

        ffmpeg_contract::AVFrameBuffer f0{}, f1{}, f2{}, m0{};
        CHECK(ctx_file.decode_container_frame(0, f0, 1), ctx_file.last_error());
        CHECK(ctx_file.decode_container_frame(1, f1, 2), ctx_file.last_error());
        CHECK(ctx_file.decode_container_frame(2, f2, 2), ctx_file.last_error());
        CHECK(ctx_mem.decode_container_frame(0, m0, 2), ctx_mem.last_error());
        CHECK(f0.data == m0.data, "file vs mem frame 0 mismatch");
        CHECK(f0.pts < f1.pts && f1.pts < f2.pts, "PTS monotonic");

        // Multi-core batch container decode
        std::vector<uint8_t> batch_buf;
        CHECK(ctx_file.decode_container_batch(0, 3, batch_buf, 3), ctx_file.last_error());
        const size_t fb = ctx_file.frame_bytes();
        CHECK(batch_buf.size() == 3 * fb, "batch buffer size");
        CHECK(std::memcmp(batch_buf.data(), f0.data.data(), fb) == 0, "batch frame 0 mismatch");
        CHECK(std::memcmp(batch_buf.data() + fb, f1.data.data(), fb) == 0, "batch frame 1 mismatch");
        CHECK(std::memcmp(batch_buf.data() + 2 * fb, f2.data.data(), fb) == 0, "batch frame 2 mismatch");

        // Stateless AVCodec packet decode + hidden RGB preservation check where alpha == 0
        const auto pkt0 = slurp(dir / "sample.zxv1.pkt0");
        std::vector<uint8_t> stateless_f0;
        std::string err;
        CHECK(ffmpeg_contract::Zxv1DecoderContext::decode_stateless_packet(
                  ctx_file.stream_info(), pkt0.data(), pkt0.size(), stateless_f0, 2, err), err);
        CHECK(stateless_f0 == f0.data, "stateless packet vs container frame 0 mismatch");

        const size_t plane_sz = size_t(f0.width) * f0.height;
        CHECK(f0.data.size() == plane_sz * 4, "gbrap 4 planes");
        size_t hidden_rgb_preserved = 0;
        for (size_t i = 0; i < plane_sz; ++i) {
            if (f0.data[3 * plane_sz + i] == 0 &&
                (f0.data[i] != 0 || f0.data[plane_sz + i] != 0 || f0.data[2 * plane_sz + i] != 0)) {
                ++hidden_rgb_preserved;
            }
        }
        CHECK(hidden_rgb_preserved > 0, "hidden RGB under alpha==0 was not preserved");

        // Boundary, range & overflow guards for decode_container_batch
        std::vector<uint8_t> bad_batch;
        CHECK(!ctx_file.decode_container_batch(0, UINT64_MAX, bad_batch, 2),
              "batch count=UINT64_MAX must be rejected");
        CHECK(!ctx_file.decode_container_batch(UINT64_MAX, 1, bad_batch, 2),
              "batch start_frame=UINT64_MAX must be rejected");
        CHECK(!ctx_file.decode_container_batch(2, 2, bad_batch, 2),
              "batch range past frame_count must be rejected");
        CHECK(ctx_file.decode_container_batch(1, 0, bad_batch, 2) && bad_batch.empty(),
              "empty batch count=0 must succeed cleanly");
        // Verify context remains healthy and reusable after failed batch requests
        std::vector<uint8_t> ok_after_fail;
        CHECK(ctx_file.decode_container_batch(1, 2, ok_after_fail, 2), ctx_file.last_error());
        CHECK(ok_after_fail.size() == 2 * fb &&
              std::memcmp(ok_after_fail.data(), f1.data.data(), fb) == 0 &&
              std::memcmp(ok_after_fail.data() + fb, f2.data.data(), fb) == 0,
              "batch recovery after rejected boundary calls mismatch");

        // Verify stripped non-public video layouts (ZVL1, ZIF3 mode 8, ZVL2 alpha) return ZXDEC_ERR_UNSUPPORTED
        // across file, memory, batch, and stateless FFmpeg adapter entrypoints.
        {
            auto build_single_clip = [](const char* pix_fmt, const std::vector<uint8_t>& pkt) {
                std::vector<uint8_t> out(256u + 32u + pkt.size(), 0u);
                const uint8_t sig[8] = {'Z', 'X', 'V', '1', 'I', 'N', 'T', 0};
                std::memcpy(out.data(), sig, 8);
                auto put32 = [&](size_t off, uint32_t v) { std::memcpy(out.data() + off, &v, 4); };
                auto put64 = [&](size_t off, uint64_t v) { std::memcpy(out.data() + off, &v, 8); };
                auto put_str = [&](size_t off, const char* s) { std::memcpy(out.data() + off, s, std::strlen(s)); };
                put32(8, 256u); put32(12, 32u); put32(16, 64u); put32(20, 16u);
                put32(24, 1u); put32(28, 24u); put64(32, 1u);
                put64(40, size_t(64u) * 16u * 4u * 2u); put64(48, 288u);
                put_str(56, pix_fmt); put_str(80, "pc"); put_str(104, "bt709");
                put_str(128, "bt709"); put_str(152, "gbr"); put_str(176, "unspecified"); put_str(200, "straight");
                put64(256, 288u); put64(264, pkt.size()); put64(272, 0u); put64(280, 1u);
                std::memcpy(out.data() + 288u, pkt.data(), pkt.size());
                return out;
            };
            std::vector<uint8_t> zvl1_pkt(32, 0u);
            std::memcpy(zvl1_pkt.data(), "ZVL1", 4); zvl1_pkt[4] = 4; zvl1_pkt[5] = 12;
            std::vector<uint8_t> zif3_m8_pkt(8 + 4 * 5 + 64, 0u);
            std::memcpy(zif3_m8_pkt.data(), "ZIF3", 4); zif3_m8_pkt[4] = 4; zif3_m8_pkt[5] = 12; zif3_m8_pkt[6] = 1;
            for (size_t i = 0; i < 4; ++i) {
                zif3_m8_pkt[8 + i * 5] = (i == 3) ? 8u : 0u;
                uint32_t sz = 16u;
                std::memcpy(zif3_m8_pkt.data() + 8 + i * 5 + 1, &sz, 4);
            }
            auto make_zvl2_a = [](uint8_t bits, uint8_t ver, uint8_t m3) {
                std::vector<uint8_t> p(8 + 4 * 9 + 64, 0u);
                std::memcpy(p.data(), "ZVL2", 4); p[4] = 4; p[5] = bits; p[6] = ver; p[7] = 3;
                for (size_t i = 0; i < 4; ++i) {
                    p[8 + i * 9] = (i == 3) ? m3 : 0u;
                    uint32_t sz = 16u;
                    std::memcpy(p.data() + 8 + i * 9 + 1, &sz, 4);
                    std::memcpy(p.data() + 8 + i * 9 + 5, &sz, 4);
                }
                return p;
            };
            struct StripCase { const char* pix_fmt; std::vector<uint8_t> pkt; };
            const std::vector<StripCase> strip_cases{
                {"gbrap12le", zvl1_pkt},
                {"gbrap12le", zif3_m8_pkt},
                {"gbrap12le", make_zvl2_a(12, 1, 4)},
                {"gbrap12le", make_zvl2_a(12, 1, 5)},
                {"gbrap10le", make_zvl2_a(10, 2, 0)},
            };
            const auto neg_path = std::filesystem::temp_directory_path() /
                                  ("zxdec_ffmpeg_strip_neg_" + std::to_string(reinterpret_cast<uintptr_t>(&zvl1_pkt)) + ".zxv1");
            struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code ec; std::filesystem::remove(p, ec); } } clean{neg_path};
            for (const auto& sc : strip_cases) {
                const auto clip = build_single_clip(sc.pix_fmt, sc.pkt);
                {
                    std::ofstream f(neg_path, std::ios::binary | std::ios::trunc);
                    CHECK(bool(f), "write neg clip");
                    f.write(reinterpret_cast<const char*>(clip.data()), std::streamsize(clip.size()));
                }
                ffmpeg_contract::Zxv1DecoderContext nf, nm;
                CHECK(nf.open_container_file(to_utf8(neg_path)) && nf.last_status() == ZXDEC_OK, nf.last_error());
                CHECK(nm.open_container_memory(clip.data(), clip.size()) && nm.last_status() == ZXDEC_OK, nm.last_error());
                ffmpeg_contract::AVFrameBuffer dummy{};
                std::vector<uint8_t> bbuf, sbuf;
                std::string serr;
                zxdec_status st_stateless = ZXDEC_OK;
                CHECK(!nf.decode_container_frame(0, dummy, 1) && nf.last_status() == ZXDEC_ERR_UNSUPPORTED,
                      "FFmpeg file decode must return ZXDEC_ERR_UNSUPPORTED");
                CHECK(!nm.decode_container_frame(0, dummy, 1) && nm.last_status() == ZXDEC_ERR_UNSUPPORTED,
                      "FFmpeg memory decode must return ZXDEC_ERR_UNSUPPORTED");
                CHECK(!nf.decode_container_batch(0, 1, bbuf, 1) && nf.last_status() == ZXDEC_ERR_UNSUPPORTED,
                      "FFmpeg file batch must return ZXDEC_ERR_UNSUPPORTED");
                CHECK(!nm.decode_container_batch(0, 1, bbuf, 1) && nm.last_status() == ZXDEC_ERR_UNSUPPORTED,
                      "FFmpeg memory batch must return ZXDEC_ERR_UNSUPPORTED");
                CHECK(!ffmpeg_contract::Zxv1DecoderContext::decode_stateless_packet(
                          nf.stream_info(), sc.pkt.data(), sc.pkt.size(), sbuf, 1, serr, &st_stateless) &&
                      st_stateless == ZXDEC_ERR_UNSUPPORTED,
                      "FFmpeg stateless packet must return ZXDEC_ERR_UNSUPPORTED");
                // Verify last_status() refreshes cleanly on subsequent valid operations
                CHECK(nf.decode_container_batch(0, 0, bbuf, 1) && nf.last_status() == ZXDEC_OK,
                      "FFmpeg empty batch must refresh last_status() to ZXDEC_OK");
                nf.close();
                CHECK(nf.last_status() == ZXDEC_OK, "FFmpeg close() must clear last_status()");
            }
        }

        std::cout << "test_ffmpeg_contract PASS (container file/mem + 3-frame batch + overflow/range guards + stripped layout UNSUPPORTED + stateless packet + hidden RGB="
                  << hidden_rgb_preserved << " px)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
