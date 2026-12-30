// SPDX-License-Identifier: Apache-2.0
// 100% Symmetric Pure C++ Benchmark: Native FFmpeg libavcodec C API (in-memory
// preloaded AVPackets + preallocated output/AVFrame reuse) vs Apache-2.0 libzxdec
// ZXV1 (in-memory preloaded packets + preallocated output buffer reuse).
// Reports BOTH:
//   (a) Symmetric Tight-Plane Output Reuse (both decode into identical tight planar
//       memory buffers, verified bit-exact per round with FIPS 180-4 SHA-256), AND
//   (b) Zero-Copy FFmpeg Raw AVFrame Receive (measures FFmpeg libavcodec without
//       copying AVFrame lines into a contiguous buffer, giving FFmpeg the fastest
//       possible lower bound!).

#include "bench_common.hpp"
#include "zxdec/zxdec.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libavutil/version.h>
}

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double elapsed_ms(Clock::time_point t0, Clock::time_point t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

struct PlaneGeom {
    size_t row_bytes = 0;
    uint32_t height = 0;
};

std::vector<PlaneGeom> describe_planes(const zxdec_video_info& vi) {
    const std::string fmt(vi.pix_fmt);
    const size_t bps = (fmt.find("10le") != std::string::npos ||
                        fmt.find("12le") != std::string::npos ||
                        fmt.find("16le") != std::string::npos) ? 2u : 1u;
    const uint32_t w = vi.width;
    const uint32_t h = vi.height;
    const uint32_t cw = (w + 1u) / 2u;
    const uint32_t ch = (h + 1u) / 2u;

    if (fmt.rfind("gbrap", 0) == 0) {
        return {{w * bps, h}, {w * bps, h}, {w * bps, h}, {w * bps, h}};
    }
    if (fmt.rfind("gbrp", 0) == 0) {
        return {{w * bps, h}, {w * bps, h}, {w * bps, h}};
    }
    if (fmt.rfind("yuva420p", 0) == 0) {
        return {{w * bps, h}, {cw * bps, ch}, {cw * bps, ch}, {w * bps, h}};
    }
    if (fmt.rfind("yuv420p", 0) == 0) {
        return {{w * bps, h}, {cw * bps, ch}, {cw * bps, ch}};
    }
    if (fmt.rfind("yuva422p", 0) == 0) {
        return {{w * bps, h}, {cw * bps, h}, {cw * bps, h}, {w * bps, h}};
    }
    if (fmt.rfind("yuv422p", 0) == 0) {
        return {{w * bps, h}, {cw * bps, h}, {cw * bps, h}};
    }
    if (fmt.rfind("yuva444p", 0) == 0) {
        return {{w * bps, h}, {w * bps, h}, {w * bps, h}, {w * bps, h}};
    }
    if (fmt.rfind("yuv444p", 0) == 0) {
        return {{w * bps, h}, {w * bps, h}, {w * bps, h}};
    }
    throw std::runtime_error("Unsupported pix_fmt in benchmark harness: " + fmt);
}

void copy_avframe_tight(const AVFrame* frame, const std::vector<PlaneGeom>& planes, uint8_t* dst) {
    // FFV1 encodes 8-bit RGBA as packed AV_PIX_FMT_BGRA (1 plane, B,G,R,A byte order)
    // whereas ZXV1 uses planar gbrap (4 planes: G, B, R, A). Unpack losslessly when needed.
    if (frame->format == AV_PIX_FMT_BGRA && planes.size() == 4) {
        const uint32_t w = static_cast<uint32_t>(frame->width);
        const uint32_t h = static_cast<uint32_t>(frame->height);
        const size_t plane_sz = static_cast<size_t>(w) * static_cast<size_t>(h);
        uint8_t* dst_g = dst;
        uint8_t* dst_b = dst + plane_sz;
        uint8_t* dst_r = dst + 2 * plane_sz;
        uint8_t* dst_a = dst + 3 * plane_sz;
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t* src = frame->data[0] + static_cast<size_t>(y) * static_cast<size_t>(frame->linesize[0]);
            const size_t row_off = static_cast<size_t>(y) * static_cast<size_t>(w);
            for (uint32_t x = 0; x < w; ++x) {
                dst_b[row_off + x] = src[4 * x + 0];
                dst_g[row_off + x] = src[4 * x + 1];
                dst_r[row_off + x] = src[4 * x + 2];
                dst_a[row_off + x] = src[4 * x + 3];
            }
        }
        return;
    }

    size_t off = 0;
    for (size_t p = 0; p < planes.size(); ++p) {
        const auto& pg = planes[p];
        const uint8_t* src = frame->data[p];
        if (!src) {
            const char* fname = av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format));
            throw std::runtime_error(std::string("Unexpected null AVFrame plane ") + std::to_string(p) +
                                     " for AVPixelFormat=" + (fname ? fname : "unknown"));
        }
        const int stride = frame->linesize[p];
        if (static_cast<size_t>(stride) == pg.row_bytes) {
            const size_t n = pg.row_bytes * pg.height;
            std::memcpy(dst + off, src, n);
            off += n;
        } else {
            for (uint32_t y = 0; y < pg.height; ++y) {
                std::memcpy(dst + off, src + static_cast<size_t>(y) * static_cast<size_t>(stride), pg.row_bytes);
                off += pg.row_bytes;
            }
        }
    }
}

int export_raw_from_zxv1(const std::filesystem::path& zxv1_path,
                         const std::filesystem::path& raw_out,
                         uint32_t max_frames,
                         uint32_t threads) {
    zxdec_reader* r = nullptr;
    if (zxdec_open_file(zxv1_path.string().c_str(), &r) != ZXDEC_OK) {
        throw std::runtime_error(std::string("zxdec_open_file failed: ") + zxdec_last_error());
    }
    zxdec_video_info vi{};
    uint64_t total_frames = 0;
    size_t fbytes = 0;
    if (zxdec_video_get_info(r, &vi, &total_frames) != ZXDEC_OK ||
        zxdec_video_frame_size(&vi, &fbytes) != ZXDEC_OK) {
        zxdec_close(r);
        throw std::runtime_error("zxdec_video_get_info failed");
    }
    const uint64_t count = (max_frames > 0 && max_frames < total_frames) ? max_frames : total_frames;
    std::vector<uint8_t> buf(static_cast<size_t>(count) * fbytes);
    if (threads > 1 && count > 1) {
        zxdec_video_batch* batch = nullptr;
        if (zxdec_video_batch_create(std::min(threads, 32u), &batch) != ZXDEC_OK) {
            zxdec_close(r);
            throw std::runtime_error("zxdec_video_batch_create failed");
        }
        std::vector<zxdec_video_batch_item> items(static_cast<size_t>(count));
        for (uint64_t i = 0; i < count; ++i) items[static_cast<size_t>(i)] = {r, i};
        const auto st = zxdec_video_batch_read(batch, items.data(), items.size(), buf.data(), buf.size(), fbytes);
        zxdec_video_batch_destroy(batch);
        if (st != ZXDEC_OK) {
            zxdec_close(r);
            throw std::runtime_error(std::string("zxdec_video_batch_read failed: ") + zxdec_last_error());
        }
    } else {
        for (uint64_t i = 0; i < count; ++i) {
            if (zxdec_video_read_frame(r, i, buf.data() + static_cast<size_t>(i) * fbytes, fbytes, 1u) != ZXDEC_OK) {
                zxdec_close(r);
                throw std::runtime_error("zxdec_video_read_frame failed");
            }
        }
    }
    zxdec_close(r);

    std::ofstream ofs(raw_out, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    const std::string sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());
    std::cout << "Exported " << count << " frames (" << vi.width << "x" << vi.height << " " << vi.pix_fmt
              << ", " << buf.size() << " B, sha256=" << sha << ") -> " << raw_out.string() << "\n";
    return 0;
}

struct PreloadedFfv1 {
    AVCodecParameters* codecpar = nullptr;
    const AVCodec* codec = nullptr;
    std::vector<AVPacket*> packets;
    size_t file_bytes = 0;
    bool reached_video_eof = false;

    ~PreloadedFfv1() {
        for (AVPacket* p : packets) av_packet_free(&p);
        if (codecpar) avcodec_parameters_free(&codecpar);
    }
};

PreloadedFfv1 preload_ffv1_packets(const std::filesystem::path& mkv_path, uint64_t max_frames) {
    PreloadedFfv1 res{};
    res.file_bytes = static_cast<size_t>(std::filesystem::file_size(mkv_path));
    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, mkv_path.string().c_str(), nullptr, nullptr) < 0) {
        throw std::runtime_error("avformat_open_input failed: " + mkv_path.string());
    }
    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        avformat_close_input(&fmt);
        throw std::runtime_error("avformat_find_stream_info failed");
    }
    int vstream = -1;
    for (unsigned i = 0; i < fmt->nb_streams; ++i) {
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            vstream = static_cast<int>(i);
            break;
        }
    }
    if (vstream < 0) {
        avformat_close_input(&fmt);
        throw std::runtime_error("No video stream found in " + mkv_path.string());
    }
    res.codecpar = avcodec_parameters_alloc();
    avcodec_parameters_copy(res.codecpar, fmt->streams[vstream]->codecpar);
    res.codec = avcodec_find_decoder(res.codecpar->codec_id);
    if (!res.codec) {
        avformat_close_input(&fmt);
        throw std::runtime_error("Decoder not found for stream");
    }

    AVPacket* tmp = av_packet_alloc();
    if (!tmp) {
        avformat_close_input(&fmt);
        throw std::runtime_error("av_packet_alloc failed");
    }
    bool saw_extra_video_packet = false;
    int read_rc = 0;
    while ((read_rc = av_read_frame(fmt, tmp)) >= 0) {
        if (tmp->stream_index == vstream) {
            if (max_frames > 0 && res.packets.size() >= max_frames) {
                saw_extra_video_packet = true;
                av_packet_unref(tmp);
                break;
            }
            AVPacket* clone = av_packet_clone(tmp);
            if (!clone) {
                av_packet_unref(tmp);
                av_packet_free(&tmp);
                avformat_close_input(&fmt);
                throw std::runtime_error("av_packet_clone failed");
            }
            res.packets.push_back(clone);
        }
        av_packet_unref(tmp);
    }
    if (!saw_extra_video_packet) {
        const int io_err = (read_rc != AVERROR_EOF)
                               ? read_rc
                               : ((fmt->pb && fmt->pb->error < 0) ? fmt->pb->error : 0);
        if (io_err < 0) {
            char errbuf[AV_ERROR_MAX_STRING_SIZE] = {};
            av_strerror(io_err, errbuf, sizeof(errbuf));
            av_packet_free(&tmp);
            avformat_close_input(&fmt);
            throw std::runtime_error(std::string("av_read_frame failed before EOF: ") + errbuf +
                                     " (rc=" + std::to_string(io_err) + ")");
        }
    }
    res.reached_video_eof = (!saw_extra_video_packet && read_rc == AVERROR_EOF);
    av_packet_free(&tmp);
    avformat_close_input(&fmt);
    return res;
}

fair_bench::TimingStats bench_zxv1_mem_reuse(const std::vector<uint8_t>& file_bytes,
                                             uint64_t frame_count,
                                             size_t frame_bytes,
                                             uint32_t threads,
                                             uint32_t warmup,
                                             uint32_t iters) {
    zxdec_reader* r = nullptr;
    if (zxdec_open_memory(file_bytes.data(), file_bytes.size(), &r) != ZXDEC_OK) {
        throw std::runtime_error(std::string("zxdec_open_memory failed: ") + zxdec_last_error());
    }
    const size_t total_bytes = static_cast<size_t>(frame_count) * frame_bytes;
    std::vector<uint8_t> buf(total_bytes);

    zxdec_video_batch* batch = nullptr;
    std::vector<zxdec_video_batch_item> items;
    const bool use_batch = (threads > 1 && frame_count > 1);
    if (use_batch) {
        if (zxdec_video_batch_create(std::min(threads, 32u), &batch) != ZXDEC_OK) {
            zxdec_close(r);
            throw std::runtime_error("zxdec_video_batch_create failed");
        }
        items.resize(static_cast<size_t>(frame_count));
        for (uint64_t f = 0; f < frame_count; ++f) items[static_cast<size_t>(f)] = {r, f};
    }

    auto decode_all = [&]() {
        if (use_batch) {
            if (zxdec_video_batch_read(batch, items.data(), items.size(), buf.data(), buf.size(), frame_bytes) != ZXDEC_OK) {
                throw std::runtime_error(std::string("zxdec_video_batch_read failed: ") + zxdec_last_error());
            }
        } else {
            for (uint64_t f = 0; f < frame_count; ++f) {
                if (zxdec_video_read_frame(r, f, buf.data() + static_cast<size_t>(f) * frame_bytes, frame_bytes, 1u) != ZXDEC_OK) {
                    throw std::runtime_error(std::string("zxdec_video_read_frame failed: ") + zxdec_last_error());
                }
            }
        }
    };

    const auto c0 = Clock::now();
    decode_all();
    const auto c1 = Clock::now();
    const double cold_ms = elapsed_ms(c0, c1);
    const std::string ref_sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());

    for (uint32_t w = 0; w < warmup; ++w) decode_all();

    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto t0 = Clock::now();
        decode_all();
        const auto t1 = Clock::now();
        trials.push_back(elapsed_ms(t0, t1));
        const std::string sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());
        if (sha != ref_sha) {
            if (batch) zxdec_video_batch_destroy(batch);
            zxdec_close(r);
            throw std::runtime_error("ZXV1 SHA-256 drift on iter " + std::to_string(it));
        }
    }
    if (batch) zxdec_video_batch_destroy(batch);
    zxdec_close(r);
    return fair_bench::summarize(cold_ms, trials, total_bytes, ref_sha);
}

fair_bench::TimingStats bench_ffv1_mem_reuse(const PreloadedFfv1& pre,
                                             const std::vector<PlaneGeom>& planes,
                                             size_t frame_bytes,
                                             uint32_t threads,
                                             uint32_t warmup,
                                             uint32_t iters,
                                             bool copy_tight_output,
                                             const std::string& expected_sha) {
    AVCodecContext* ctx = avcodec_alloc_context3(pre.codec);
    if (!ctx) throw std::runtime_error("avcodec_alloc_context3 failed");
    if (avcodec_parameters_to_context(ctx, pre.codecpar) < 0) {
        avcodec_free_context(&ctx);
        throw std::runtime_error("avcodec_parameters_to_context failed");
    }
    ctx->thread_count = static_cast<int>(threads);
    ctx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    if (avcodec_open2(ctx, pre.codec, nullptr) < 0) {
        avcodec_free_context(&ctx);
        throw std::runtime_error("avcodec_open2 failed");
    }

    AVFrame* frame = av_frame_alloc();
    const size_t total_bytes = pre.packets.size() * frame_bytes;
    std::vector<uint8_t> out_buf(copy_tight_output ? total_bytes : 0u);

    auto decode_all = [&]() {
        avcodec_flush_buffers(ctx);
        size_t decoded_idx = 0;
        for (const AVPacket* pkt : pre.packets) {
            int rc = avcodec_send_packet(ctx, pkt);
            if (rc < 0) throw std::runtime_error("avcodec_send_packet error");
            while (true) {
                rc = avcodec_receive_frame(ctx, frame);
                if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) break;
                if (rc < 0) throw std::runtime_error("avcodec_receive_frame error");
                if (copy_tight_output) {
                    copy_avframe_tight(frame, planes, out_buf.data() + decoded_idx * frame_bytes);
                }
                ++decoded_idx;
                av_frame_unref(frame);
            }
        }
        // Flush delayed frame-threading queue
        avcodec_send_packet(ctx, nullptr);
        while (true) {
            const int rc = avcodec_receive_frame(ctx, frame);
            if (rc == AVERROR_EOF || rc == AVERROR(EAGAIN)) break;
            if (rc < 0) throw std::runtime_error("avcodec_receive_frame flush error");
            if (copy_tight_output) {
                copy_avframe_tight(frame, planes, out_buf.data() + decoded_idx * frame_bytes);
            }
            ++decoded_idx;
            av_frame_unref(frame);
        }
        if (decoded_idx != pre.packets.size()) {
            throw std::runtime_error("FFmpeg decoded frame count mismatch");
        }
    };

    const auto c0 = Clock::now();
    decode_all();
    const auto c1 = Clock::now();
    const double cold_ms = elapsed_ms(c0, c1);
    std::string ref_sha = expected_sha;
    if (copy_tight_output) {
        ref_sha = fair_bench::Sha256::hash_bytes(out_buf.data(), out_buf.size());
        if (!expected_sha.empty() && ref_sha != expected_sha) {
            av_frame_free(&frame);
            avcodec_free_context(&ctx);
            throw std::runtime_error("BIT-EXACT PARITY FAILURE between libzxdec ZXV1 and FFmpeg FFV1!\n"
                                     "  ZXV1=" + expected_sha + "\n  FFV1=" + ref_sha);
        }
    }

    for (uint32_t w = 0; w < warmup; ++w) decode_all();

    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto t0 = Clock::now();
        decode_all();
        const auto t1 = Clock::now();
        trials.push_back(elapsed_ms(t0, t1));
        if (copy_tight_output) {
            const std::string sha = fair_bench::Sha256::hash_bytes(out_buf.data(), out_buf.size());
            if (sha != ref_sha) {
                av_frame_free(&frame);
                avcodec_free_context(&ctx);
                throw std::runtime_error("FFmpeg FFV1 SHA-256 drift on iter " + std::to_string(it));
            }
        }
    }

    av_frame_free(&frame);
    avcodec_free_context(&ctx);
    auto stats = fair_bench::summarize(cold_ms, trials, total_bytes, ref_sha);
    stats.per_round_sha256_verified = copy_tight_output;
    return stats;
}

} // namespace

int main(int argc, char** argv) {
    try {
        fair_bench::Sha256::verify_nist_vectors();

        std::filesystem::path zxv1_path;
        std::filesystem::path ffv1_path;
        std::filesystem::path export_in;
        std::filesystem::path export_out;
        std::filesystem::path out_json;
        uint32_t threads = zxdec_default_threads();
        uint32_t warmup = 2;
        uint32_t iters = 7;
        uint32_t max_frames = 0;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--zxv1" && i + 1 < argc) zxv1_path = argv[++i];
            else if (arg == "--ffv1" && i + 1 < argc) ffv1_path = argv[++i];
            else if (arg == "--threads" && i + 1 < argc) threads = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--warmup" && i + 1 < argc) warmup = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--iters" && i + 1 < argc) iters = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--max-frames" && i + 1 < argc) max_frames = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--out-json" && i + 1 < argc) out_json = argv[++i];
            else if (arg == "--export-raw-from-zxv1" && i + 2 < argc) {
                export_in = argv[++i];
                export_out = argv[++i];
            } else if (arg == "--help" || arg == "-h") {
                std::cout << "Usage:\n"
                          << "  bench_ffv1_vs_zxv1 --zxv1 <a.zxv1> --ffv1 <a.mkv> [--threads N] [--warmup W] [--iters I] [--max-frames M] [--out-json out.json]\n"
                          << "  bench_ffv1_vs_zxv1 --export-raw-from-zxv1 <in.zxv1> <out.raw> [--max-frames M] [--threads N]\n";
                return 0;
            } else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        if (!export_in.empty()) {
            return export_raw_from_zxv1(export_in, export_out, max_frames, threads);
        }
        if (zxv1_path.empty() || ffv1_path.empty()) {
            std::cerr << "ERROR: specify both --zxv1 <path> and --ffv1 <path>\n";
            return 2;
        }

        const auto zxv1_bytes = fair_bench::read_file_all(zxv1_path);
        zxdec_reader* probe_r = nullptr;
        if (zxdec_open_memory(zxv1_bytes.data(), zxv1_bytes.size(), &probe_r) != ZXDEC_OK) {
            throw std::runtime_error(std::string("Cannot open ZXV1: ") + zxdec_last_error());
        }
        zxdec_video_info vi{};
        uint64_t total_frames = 0;
        size_t fbytes = 0;
        if (zxdec_video_get_info(probe_r, &vi, &total_frames) != ZXDEC_OK ||
            zxdec_video_frame_size(&vi, &fbytes) != ZXDEC_OK) {
            zxdec_close(probe_r);
            throw std::runtime_error("Cannot query ZXV1 info");
        }
        zxdec_close(probe_r);

        const uint64_t frames = (max_frames > 0 && max_frames < total_frames) ? max_frames : total_frames;
        const auto planes = describe_planes(vi);
        const auto ffv1_pre = preload_ffv1_packets(ffv1_path, frames);
        if (ffv1_pre.packets.size() != frames) {
            throw std::runtime_error("Frame count mismatch: ZXV1=" + std::to_string(frames) +
                                     " vs FFV1=" + std::to_string(ffv1_pre.packets.size()));
        }
        const size_t total_raw = static_cast<size_t>(frames) * fbytes;

        std::cout << "=== Symmetric Pure C++ Video Benchmark (threads=" << threads
                  << ", warmup=" << warmup << ", iters=" << iters << ") ===\n"
                  << "  libzxdec   : " << zxdec_version_string() << " simd_caps=0x" << std::hex << zxdec_simd_caps() << std::dec << "\n"
                  << "  libavcodec : " << LIBAVCODEC_IDENT << " (in-memory preloaded AVPacket reuse, 0 CLI spawn)\n"
                  << "  Clip       : " << vi.width << "x" << vi.height << " " << vi.pix_fmt
                  << " x " << frames << " frames (raw=" << total_raw << " B)\n";

        const auto zxv1_stats = bench_zxv1_mem_reuse(zxv1_bytes, frames, fbytes, threads, warmup, iters);
        const auto ffv1_tight = bench_ffv1_mem_reuse(ffv1_pre, planes, fbytes, threads, warmup, iters, true, zxv1_stats.sha256);
        const auto ffv1_nocopy = bench_ffv1_mem_reuse(ffv1_pre, planes, fbytes, threads, warmup, iters, false, zxv1_stats.sha256);

        const double zxv1_fps = (zxv1_stats.p50_ms > 0.0) ? (double(frames) * 1000.0 / zxv1_stats.p50_ms) : 0.0;
        const double ffv1_tight_fps = (ffv1_tight.p50_ms > 0.0) ? (double(frames) * 1000.0 / ffv1_tight.p50_ms) : 0.0;
        const double ffv1_nocopy_fps = (ffv1_nocopy.p50_ms > 0.0) ? (double(frames) * 1000.0 / ffv1_nocopy.p50_ms) : 0.0;

        const bool zxv1_is_slice = (frames < total_frames);
        const bool ffv1_full_file = ffv1_pre.reached_video_eof;
        std::cout << "  [libzxdec ZXV1 mem-reuse] size=" << zxv1_bytes.size() << " B";
        if (zxv1_is_slice) {
            std::cout << " (slice " << frames << "/" << total_frames << "f, ratio N/A for partial slice)";
        } else {
            std::cout << " (" << std::fixed << std::setprecision(2) << (double(total_raw) / double(zxv1_bytes.size())) << "x)";
        }
        std::cout << std::fixed << " | p50=" << std::setprecision(3) << zxv1_stats.p50_ms << "ms (p99=" << zxv1_stats.p99_ms
                  << "ms, " << std::setprecision(2) << zxv1_fps << " fps, " << std::setprecision(1) << zxv1_stats.mib_s_p50 << " MiB/s)"
                  << " | sha=" << zxv1_stats.sha256.substr(0, 16) << "\n";
        std::cout << "  [FFmpeg FFV1 tight-copy ] size=" << ffv1_pre.file_bytes << " B";
        if (!ffv1_full_file) {
            std::cout << " (partial slice " << frames << "f of larger MKV, ratio N/A)";
        } else {
            std::cout << " (" << std::fixed << std::setprecision(2) << (double(total_raw) / double(ffv1_pre.file_bytes)) << "x)";
        }
        std::cout << std::fixed << " | p50=" << std::setprecision(3) << ffv1_tight.p50_ms << "ms (p99=" << ffv1_tight.p99_ms
                  << "ms, " << std::setprecision(2) << ffv1_tight_fps << " fps, " << std::setprecision(1) << ffv1_tight.mib_s_p50 << " MiB/s)"
                  << " | ZXV1_vs_FFV1=" << std::setprecision(2) << (ffv1_tight.p50_ms / zxv1_stats.p50_ms) << "x | BIT-EXACT OK\n";
        std::cout << "  [FFmpeg FFV1 raw-avframe] (no planar copy lower bound)"
                  << " | p50=" << std::setprecision(3) << ffv1_nocopy.p50_ms << "ms (p99=" << ffv1_nocopy.p99_ms
                  << "ms, " << std::setprecision(2) << ffv1_nocopy_fps << " fps, " << std::setprecision(1) << ffv1_nocopy.mib_s_p50 << " MiB/s)"
                  << " | ZXV1_vs_FFV1=" << std::setprecision(2) << (ffv1_nocopy.p50_ms / zxv1_stats.p50_ms) << "x\n";

        if (!out_json.empty()) {
            std::ostringstream js;
            js << "{\n"
               << "  \"benchmark\": \"symmetric_cpp_ffmpeg_libavcodec_vs_libzxdec_zxv1\",\n"
               << "  \"libzxdec_version\": \"" << fair_bench::json_escape(zxdec_version_string()) << "\",\n"
               << "  \"libzxdec_simd_caps_hex\": \"0x" << std::hex << zxdec_simd_caps() << std::dec << "\",\n"
               << "  \"libavcodec_ident\": \"" << LIBAVCODEC_IDENT << "\",\n"
               << "  \"threads\": " << threads << ",\n"
               << "  \"warmup\": " << warmup << ",\n"
               << "  \"iters\": " << iters << ",\n"
               << "  \"width\": " << vi.width << ",\n"
               << "  \"height\": " << vi.height << ",\n"
               << "  \"pix_fmt\": \"" << fair_bench::json_escape(vi.pix_fmt) << "\",\n"
               << "  \"frames\": " << frames << ",\n"
               << "  \"raw_bytes\": " << total_raw << ",\n"
               << "  \"bit_exact_sha256\": \"" << zxv1_stats.sha256 << "\",\n"
               << "  \"zxv1\": {\n"
               << "    \"file\": \"" << fair_bench::json_escape(zxv1_path.filename().string()) << "\",\n"
               << "    \"file_bytes\": " << zxv1_bytes.size() << ",\n"
               << "    \"total_frames_in_file\": " << total_frames << ",\n"
               << "    \"slice_mode\": \"" << (zxv1_is_slice ? ("first_" + std::to_string(frames) + "_of_" + std::to_string(total_frames) + "f") : "full_file") << "\",\n"
               << "    \"file_ratio_comparable\": " << (zxv1_is_slice ? "false" : "true") << ",\n";
            if (zxv1_is_slice) {
                js << "    \"ratio\": null,\n";
            } else {
                js << "    \"ratio\": " << std::fixed << std::setprecision(4) << (double(total_raw) / double(zxv1_bytes.size())) << ",\n";
            }
            js << std::fixed << "    \"warm_p50_fps\": " << std::setprecision(2) << zxv1_fps << ",\n"
               << "    \"mem_prealloc_reuse\": " << fair_bench::timing_to_json(zxv1_stats) << "\n"
               << "  },\n"
               << "  \"ffv1\": {\n"
               << "    \"file\": \"" << fair_bench::json_escape(ffv1_path.filename().string()) << "\",\n"
               << "    \"file_bytes\": " << ffv1_pre.file_bytes << ",\n"
               << "    \"slice_mode\": \"" << (ffv1_full_file ? "full_file" : ("first_" + std::to_string(frames) + "_frames_partial")) << "\",\n"
               << "    \"file_ratio_comparable\": " << (ffv1_full_file ? "true" : "false") << ",\n";
            if (!ffv1_full_file) {
                js << "    \"ratio\": null,\n";
            } else {
                js << "    \"ratio\": " << std::fixed << std::setprecision(4) << (double(total_raw) / double(ffv1_pre.file_bytes)) << ",\n";
            }
            js << std::fixed << "    \"warm_p50_fps_tight_copy\": " << std::setprecision(2) << ffv1_tight_fps << ",\n"
               << "    \"warm_p50_fps_raw_avframe\": " << std::setprecision(2) << ffv1_nocopy_fps << ",\n"
               << "    \"mem_packet_reuse_tight_copy\": " << fair_bench::timing_to_json(ffv1_tight) << ",\n"
               << "    \"mem_packet_reuse_raw_avframe\": " << fair_bench::timing_to_json(ffv1_nocopy) << ",\n"
               << "    \"zxv1_speedup_tight_copy\": " << std::setprecision(4) << (ffv1_tight.p50_ms / zxv1_stats.p50_ms) << ",\n"
               << "    \"zxv1_speedup_raw_avframe\": " << std::setprecision(4) << (ffv1_nocopy.p50_ms / zxv1_stats.p50_ms) << "\n"
               << "  }\n}\n";
            if (out_json.has_parent_path()) std::filesystem::create_directories(out_json.parent_path());
            std::ofstream ofs(out_json);
            ofs << js.str();
            std::cout << "Wrote JSON -> " << out_json.string() << "\n";
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
