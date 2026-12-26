// SPDX-License-Identifier: Apache-2.0
// 100% Symmetric Pure C++ Benchmark: Native OpenEXR (multi-threaded global pool +
// preallocated FrameBuffer reuse) vs Apache-2.0 libzxdec ZXF (same preallocated
// planar buffer reuse), plus symmetric Cold Fresh-Open/Fresh-Alloc mode and
// per-round FIPS 180-4 SHA-256 bit-exact parity verification.

#include "bench_common.hpp"
#include "zxdec/zxdec.h"

#include <ImfChannelList.h>
#include <ImfCompression.h>
#include <ImfFrameBuffer.h>
#include <ImfHeader.h>
#include <ImfIO.h>
#include <ImfInputFile.h>
#include <ImfOutputFile.h>
#include <ImfPixelType.h>
#include <ImfThreading.h>
#include <ImathBox.h>
#include <OpenEXRConfig.h>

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

// Zero-copy in-memory OpenEXR IStream matching zxdec_open_memory() boundary exactly.
class MemoryIStream final : public Imf::IStream {
public:
    MemoryIStream(const uint8_t* data, size_t size, const char* name)
        : Imf::IStream(name), data_(data), size_(size) {}

    bool isMemoryMapped() const override { return true; }

    char* readMemoryMapped(int n) override {
        if (n < 0 || pos_ + static_cast<size_t>(n) > size_) {
            throw std::runtime_error("OpenEXR MemoryIStream read out of bounds");
        }
        char* p = reinterpret_cast<char*>(const_cast<uint8_t*>(data_ + pos_));
        pos_ += static_cast<size_t>(n);
        return p;
    }

    bool read(char c[], int n) override {
        if (n < 0 || pos_ + static_cast<size_t>(n) > size_) {
            throw std::runtime_error("OpenEXR MemoryIStream read EOF");
        }
        if (n > 0) std::memcpy(c, data_ + pos_, static_cast<size_t>(n));
        pos_ += static_cast<size_t>(n);
        return pos_ < size_;
    }

    uint64_t tellg() override { return static_cast<uint64_t>(pos_); }

    void seekg(uint64_t pos) override {
        if (pos > size_) throw std::runtime_error("OpenEXR MemoryIStream seek out of bounds");
        pos_ = static_cast<size_t>(pos);
    }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

struct ChannelDesc {
    std::string name;
    uint32_t zx_type = 0;
    Imf::PixelType exr_type = Imf::HALF;
    size_t unit = 2;
    size_t plane_offset = 0;
};

struct ImageLayout {
    uint32_t width = 0;
    uint32_t height = 0;
    int32_t data_x = 0;
    int32_t data_y = 0;
    int32_t disp_x = 0;
    int32_t disp_y = 0;
    uint32_t disp_w = 0;
    uint32_t disp_h = 0;
    size_t total_bytes = 0;
    std::vector<ChannelDesc> channels;
};

ImageLayout inspect_zxf_layout(const zxdec_reader* r) {
    zxdec_info info{};
    if (zxdec_get_info(r, &info) != ZXDEC_OK) {
        throw std::runtime_error(std::string("zxdec_get_info failed: ") + zxdec_last_error());
    }
    if (info.format != ZXDEC_FORMAT_ZXF) {
        throw std::runtime_error("Input file is not ZXF");
    }
    ImageLayout lay{};
    lay.width = info.width;
    lay.height = info.height;
    lay.data_x = info.data_x;
    lay.data_y = info.data_y;
    lay.disp_x = info.display_x;
    lay.disp_y = info.display_y;
    lay.disp_w = info.display_width;
    lay.disp_h = info.display_height;
    lay.channels.reserve(info.channels);

    size_t offset = 0;
    const size_t npix = static_cast<size_t>(info.width) * static_cast<size_t>(info.height);
    for (uint32_t c = 0; c < info.channels; ++c) {
        zxdec_hdr_channel ch{};
        if (zxdec_hdr_get_channel(r, c, &ch) != ZXDEC_OK) {
            throw std::runtime_error(std::string("zxdec_hdr_get_channel failed: ") + zxdec_last_error());
        }
        ChannelDesc d{};
        d.name = ch.name;
        d.zx_type = ch.type;
        if (ch.type == ZXDEC_HDR_HALF) {
            d.exr_type = Imf::HALF;
            d.unit = 2;
        } else if (ch.type == ZXDEC_HDR_FLOAT) {
            d.exr_type = Imf::FLOAT;
            d.unit = 4;
        } else if (ch.type == ZXDEC_HDR_UINT) {
            d.exr_type = Imf::UINT;
            d.unit = 4;
        } else {
            throw std::runtime_error("Unsupported ZXF channel type");
        }
        d.plane_offset = offset;
        offset += npix * d.unit;
        lay.channels.push_back(std::move(d));
    }
    lay.total_bytes = offset;
    return lay;
}

Imf::FrameBuffer build_exr_framebuffer(const ImageLayout& lay, const Imath::Box2i& dw, uint8_t* dst) {
    Imf::FrameBuffer fb;
    const int64_t width = static_cast<int64_t>(lay.width);
    for (const auto& ch : lay.channels) {
        const size_t x_stride = ch.unit;
        const size_t y_stride = ch.unit * static_cast<size_t>(width);
        char* base = reinterpret_cast<char*>(dst + ch.plane_offset) -
                     static_cast<ptrdiff_t>(dw.min.x) * static_cast<ptrdiff_t>(x_stride) -
                     static_cast<ptrdiff_t>(dw.min.y) * static_cast<ptrdiff_t>(y_stride);
        fb.insert(ch.name, Imf::Slice(ch.exr_type, base, x_stride, y_stride));
    }
    return fb;
}

Imf::Compression parse_compression(const std::string& name) {
    if (name == "zip") return Imf::ZIP_COMPRESSION;
    if (name == "zips") return Imf::ZIPS_COMPRESSION;
    if (name == "piz") return Imf::PIZ_COMPRESSION;
    if (name == "none") return Imf::NO_COMPRESSION;
    if (name == "rle") return Imf::RLE_COMPRESSION;
    throw std::runtime_error("Unsupported EXR compression: " + name);
}

int export_exr_from_zxf(const std::filesystem::path& zxf_path,
                        const std::filesystem::path& exr_path,
                        const std::string& comp_name,
                        uint32_t threads) {
    Imf::setGlobalThreadCount(static_cast<int>(threads));
    zxdec_reader* r = nullptr;
    if (zxdec_open_file(zxf_path.string().c_str(), &r) != ZXDEC_OK) {
        throw std::runtime_error(std::string("zxdec_open_file failed: ") + zxdec_last_error());
    }
    const auto lay = inspect_zxf_layout(r);
    std::vector<uint8_t> buf(lay.total_bytes);
    if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, buf.data(), buf.size(), threads) != ZXDEC_OK) {
        zxdec_close(r);
        throw std::runtime_error(std::string("zxdec_hdr_read_channels failed: ") + zxdec_last_error());
    }
    zxdec_close(r);

    const Imath::Box2i dw(
        Imath::V2i(lay.data_x, lay.data_y),
        Imath::V2i(lay.data_x + static_cast<int>(lay.width) - 1,
                   lay.data_y + static_cast<int>(lay.height) - 1));
    const Imath::Box2i dispw(
        Imath::V2i(lay.disp_x, lay.disp_y),
        Imath::V2i(lay.disp_x + static_cast<int>(lay.disp_w) - 1,
                   lay.disp_y + static_cast<int>(lay.disp_h) - 1));

    Imf::Header hdr(dispw, dw, 1.0f, Imath::V2f(0.0f, 0.0f), 1.0f, Imf::INCREASING_Y, parse_compression(comp_name));
    for (const auto& ch : lay.channels) {
        hdr.channels().insert(ch.name, Imf::Channel(ch.exr_type));
    }
    {
        Imf::OutputFile out(exr_path.string().c_str(), hdr, static_cast<int>(threads));
        out.setFrameBuffer(build_exr_framebuffer(lay, dw, buf.data()));
        out.writePixels(static_cast<int>(lay.height));
    }
    const std::string sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());
    std::cout << "Exported " << exr_path.filename().string() << " (" << comp_name << ", "
              << std::filesystem::file_size(exr_path) << " B, raw=" << buf.size()
              << " B, sha256=" << sha << ")\n";
    return 0;
}

fair_bench::TimingStats bench_zxf_mem_reuse(const std::vector<uint8_t>& file_bytes,
                                            const ImageLayout& lay,
                                            uint32_t threads,
                                            uint32_t warmup,
                                            uint32_t iters) {
    zxdec_reader* r = nullptr;
    if (zxdec_open_memory(file_bytes.data(), file_bytes.size(), &r) != ZXDEC_OK) {
        throw std::runtime_error(std::string("zxdec_open_memory failed: ") + zxdec_last_error());
    }
    std::vector<uint8_t> buf(lay.total_bytes);

    // Cold first decode (fresh buffer first-touch)
    const auto c0 = Clock::now();
    if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, buf.data(), buf.size(), threads) != ZXDEC_OK) {
        zxdec_close(r);
        throw std::runtime_error(std::string("libzxdec cold decode failed: ") + zxdec_last_error());
    }
    const auto c1 = Clock::now();
    const double cold_ms = elapsed_ms(c0, c1);
    const std::string ref_sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());

    for (uint32_t w = 0; w < warmup; ++w) {
        if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, buf.data(), buf.size(), threads) != ZXDEC_OK) {
            zxdec_close(r);
            throw std::runtime_error("libzxdec warmup failed");
        }
    }

    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto t0 = Clock::now();
        if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, buf.data(), buf.size(), threads) != ZXDEC_OK) {
            zxdec_close(r);
            throw std::runtime_error("libzxdec warm decode failed");
        }
        const auto t1 = Clock::now();
        trials.push_back(elapsed_ms(t0, t1));
        const std::string iter_sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());
        if (iter_sha != ref_sha) {
            zxdec_close(r);
            throw std::runtime_error("libzxdec SHA-256 drift on iter " + std::to_string(it));
        }
    }
    zxdec_close(r);
    return fair_bench::summarize(cold_ms, trials, lay.total_bytes, ref_sha);
}

fair_bench::TimingStats bench_zxf_fresh_alloc(const std::vector<uint8_t>& file_bytes,
                                              const ImageLayout& lay,
                                              uint32_t threads,
                                              uint32_t iters) {
    auto run_once = [&]() -> std::pair<double, std::string> {
        std::vector<uint8_t> buf;
        const auto t0 = Clock::now();
        {
            zxdec_reader* r = nullptr;
            if (zxdec_open_memory(file_bytes.data(), file_bytes.size(), &r) != ZXDEC_OK) {
                throw std::runtime_error(std::string("zxdec_open_memory failed: ") + zxdec_last_error());
            }
            buf.resize(lay.total_bytes);
            if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, buf.data(), buf.size(), threads) != ZXDEC_OK) {
                zxdec_close(r);
                throw std::runtime_error("libzxdec fresh decode failed");
            }
            zxdec_close(r);
        }
        const auto t1 = Clock::now();
        return {elapsed_ms(t0, t1), fair_bench::Sha256::hash_bytes(buf.data(), buf.size())};
    };

    const auto [cold_ms, ref_sha] = run_once();
    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto [ms, sha] = run_once();
        if (sha != ref_sha) throw std::runtime_error("libzxdec fresh SHA-256 drift");
        trials.push_back(ms);
    }
    return fair_bench::summarize(cold_ms, trials, lay.total_bytes, ref_sha);
}

fair_bench::TimingStats bench_exr_mem_reuse(const std::vector<uint8_t>& file_bytes,
                                            const ImageLayout& lay,
                                            uint32_t threads,
                                            uint32_t warmup,
                                            uint32_t iters) {
    Imf::setGlobalThreadCount(static_cast<int>(threads));
    MemoryIStream stream(file_bytes.data(), file_bytes.size(), "mem.exr");
    Imf::InputFile file(stream, static_cast<int>(threads));
    const Imath::Box2i dw = file.header().dataWindow();
    const uint32_t exr_w = static_cast<uint32_t>(dw.max.x - dw.min.x + 1);
    const uint32_t exr_h = static_cast<uint32_t>(dw.max.y - dw.min.y + 1);
    if (exr_w != lay.width || exr_h != lay.height) {
        throw std::runtime_error("EXR dimensions do not match ZXF dimensions");
    }

    std::vector<uint8_t> buf(lay.total_bytes);
    Imf::FrameBuffer fb = build_exr_framebuffer(lay, dw, buf.data());
    file.setFrameBuffer(fb);

    // Cold first decode (fresh buffer first-touch)
    const auto c0 = Clock::now();
    file.readPixels(dw.min.y, dw.max.y);
    const auto c1 = Clock::now();
    const double cold_ms = elapsed_ms(c0, c1);
    const std::string ref_sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());

    for (uint32_t w = 0; w < warmup; ++w) {
        file.readPixels(dw.min.y, dw.max.y);
    }

    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto t0 = Clock::now();
        file.readPixels(dw.min.y, dw.max.y);
        const auto t1 = Clock::now();
        trials.push_back(elapsed_ms(t0, t1));
        const std::string iter_sha = fair_bench::Sha256::hash_bytes(buf.data(), buf.size());
        if (iter_sha != ref_sha) {
            throw std::runtime_error("OpenEXR SHA-256 drift on iter " + std::to_string(it));
        }
    }
    return fair_bench::summarize(cold_ms, trials, lay.total_bytes, ref_sha);
}

fair_bench::TimingStats bench_exr_fresh_alloc(const std::vector<uint8_t>& file_bytes,
                                              const ImageLayout& lay,
                                              uint32_t threads,
                                              uint32_t iters) {
    Imf::setGlobalThreadCount(static_cast<int>(threads));
    auto run_once = [&]() -> std::pair<double, std::string> {
        std::vector<uint8_t> buf;
        const auto t0 = Clock::now();
        {
            MemoryIStream stream(file_bytes.data(), file_bytes.size(), "mem.exr");
            Imf::InputFile file(stream, static_cast<int>(threads));
            const Imath::Box2i dw = file.header().dataWindow();
            buf.resize(lay.total_bytes);
            file.setFrameBuffer(build_exr_framebuffer(lay, dw, buf.data()));
            file.readPixels(dw.min.y, dw.max.y);
        }
        const auto t1 = Clock::now();
        return {elapsed_ms(t0, t1), fair_bench::Sha256::hash_bytes(buf.data(), buf.size())};
    };

    const auto [cold_ms, ref_sha] = run_once();
    std::vector<double> trials;
    trials.reserve(iters);
    for (uint32_t it = 0; it < iters; ++it) {
        const auto [ms, sha] = run_once();
        if (sha != ref_sha) throw std::runtime_error("OpenEXR fresh SHA-256 drift");
        trials.push_back(ms);
    }
    return fair_bench::summarize(cold_ms, trials, lay.total_bytes, ref_sha);
}

} // namespace

int main(int argc, char** argv) {
    try {
        fair_bench::Sha256::verify_nist_vectors();

        std::filesystem::path zxf_path;
        std::vector<std::pair<std::string, std::filesystem::path>> exr_inputs;
        std::filesystem::path export_zxf;
        std::filesystem::path export_exr;
        std::string export_comp = "zip";
        std::filesystem::path out_json;
        uint32_t threads = zxdec_default_threads();
        uint32_t warmup = 2;
        uint32_t iters = 11;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--zxf" && i + 1 < argc) zxf_path = argv[++i];
            else if (arg == "--exr" && i + 1 < argc) {
                std::string spec = argv[++i];
                const auto sep = spec.find('=');
                if (sep != std::string::npos) {
                    exr_inputs.emplace_back(spec.substr(0, sep), spec.substr(sep + 1));
                } else {
                    std::filesystem::path p(spec);
                    exr_inputs.emplace_back(p.stem().string(), p);
                }
            } else if (arg == "--threads" && i + 1 < argc) threads = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--warmup" && i + 1 < argc) warmup = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--iters" && i + 1 < argc) iters = static_cast<uint32_t>(std::stoul(argv[++i]));
            else if (arg == "--out-json" && i + 1 < argc) out_json = argv[++i];
            else if (arg == "--export-exr-from-zxf" && i + 2 < argc) {
                export_zxf = argv[++i];
                export_exr = argv[++i];
            } else if (arg == "--compression" && i + 1 < argc) export_comp = argv[++i];
            else if (arg == "--help" || arg == "-h") {
                std::cout << "Usage:\n"
                          << "  bench_exr_vs_zxf --zxf <a.zxf> --exr label=<a.exr> [--exr label2=<b.exr>] "
                          << "[--threads N] [--warmup W] [--iters I] [--out-json out.json]\n"
                          << "  bench_exr_vs_zxf --export-exr-from-zxf <in.zxf> <out.exr> [--compression zip|piz|none] [--threads N]\n";
                return 0;
            } else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        if (!export_zxf.empty()) {
            return export_exr_from_zxf(export_zxf, export_exr, export_comp, threads);
        }
        if (zxf_path.empty() || exr_inputs.empty()) {
            std::cerr << "ERROR: specify --zxf <path> and at least one --exr label=<path>\n";
            return 2;
        }

        const auto zxf_bytes = fair_bench::read_file_all(zxf_path);
        zxdec_reader* probe_r = nullptr;
        if (zxdec_open_memory(zxf_bytes.data(), zxf_bytes.size(), &probe_r) != ZXDEC_OK) {
            throw std::runtime_error(std::string("Cannot open ZXF: ") + zxdec_last_error());
        }
        const auto lay = inspect_zxf_layout(probe_r);
        zxdec_close(probe_r);

        std::cout << "=== Symmetric Pure C++ HDR Benchmark (threads=" << threads
                  << ", warmup=" << warmup << ", iters=" << iters << ") ===\n"
                  << "  libzxdec : " << zxdec_version_string() << " simd_caps=0x" << std::hex << zxdec_simd_caps() << std::dec << "\n"
                  << "  OpenEXR  : " << OPENEXR_VERSION_STRING << " (native C++ Imf::InputFile + global thread pool)\n"
                  << "  Image    : " << lay.width << "x" << lay.height << " (" << lay.channels.size()
                  << " channels, raw=" << lay.total_bytes << " B)\n";

        const auto zxf_reuse = bench_zxf_mem_reuse(zxf_bytes, lay, threads, warmup, iters);
        const auto zxf_fresh = bench_zxf_fresh_alloc(zxf_bytes, lay, threads, iters);
        if (zxf_reuse.sha256 != zxf_fresh.sha256) {
            throw std::runtime_error("ZXF reuse vs fresh SHA-256 mismatch");
        }
        std::cout << "  [libzxdec ZXF] size=" << zxf_bytes.size() << " B ("
                  << std::fixed << std::setprecision(2) << (double(lay.total_bytes) / double(zxf_bytes.size())) << "x)"
                  << " | reuse_p50=" << std::setprecision(3) << zxf_reuse.p50_ms << "ms (p99=" << zxf_reuse.p99_ms
                  << "ms, " << std::setprecision(1) << zxf_reuse.mib_s_p50 << " MiB/s)"
                  << " | fresh_p50=" << std::setprecision(3) << zxf_fresh.p50_ms << "ms"
                  << " | sha=" << zxf_reuse.sha256.substr(0, 16) << "\n";

        struct ExrRow {
            std::string label;
            size_t file_bytes;
            fair_bench::TimingStats reuse;
            fair_bench::TimingStats fresh;
        };
        std::vector<ExrRow> exr_rows;

        for (const auto& [label, path] : exr_inputs) {
            const auto exr_bytes = fair_bench::read_file_all(path);
            const auto exr_reuse = bench_exr_mem_reuse(exr_bytes, lay, threads, warmup, iters);
            const auto exr_fresh = bench_exr_fresh_alloc(exr_bytes, lay, threads, iters);
            if (exr_reuse.sha256 != zxf_reuse.sha256 || exr_fresh.sha256 != zxf_reuse.sha256) {
                throw std::runtime_error("BIT-EXACT PARITY FAILURE between libzxdec and OpenEXR (" + label + ")!\n"
                                         "  ZXF=" + zxf_reuse.sha256 + "\n  EXR=" + exr_reuse.sha256);
            }
            const double speedup_reuse = exr_reuse.p50_ms / zxf_reuse.p50_ms;
            const double speedup_fresh = exr_fresh.p50_ms / zxf_fresh.p50_ms;
            std::cout << "  [OpenEXR " << label << "] size=" << exr_bytes.size() << " B ("
                      << std::fixed << std::setprecision(2) << (double(lay.total_bytes) / double(exr_bytes.size())) << "x)"
                      << " | reuse_p50=" << std::setprecision(3) << exr_reuse.p50_ms << "ms (p99=" << exr_reuse.p99_ms
                      << "ms, " << std::setprecision(1) << exr_reuse.mib_s_p50 << " MiB/s)"
                      << " | fresh_p50=" << std::setprecision(3) << exr_fresh.p50_ms << "ms"
                      << " | ZXF_vs_EXR reuse=" << std::setprecision(2) << speedup_reuse << "x fresh=" << speedup_fresh << "x"
                      << " | BIT-EXACT OK\n";
            exr_rows.push_back({label, exr_bytes.size(), exr_reuse, exr_fresh});
        }

        if (!out_json.empty()) {
            std::ostringstream js;
            js << "{\n"
               << "  \"benchmark\": \"symmetric_cpp_openexr_vs_libzxdec_zxf\",\n"
               << "  \"libzxdec_version\": \"" << fair_bench::json_escape(zxdec_version_string()) << "\",\n"
               << "  \"libzxdec_simd_caps_hex\": \"0x" << std::hex << zxdec_simd_caps() << std::dec << "\",\n"
               << "  \"openexr_version\": \"" << OPENEXR_VERSION_STRING << "\",\n"
               << "  \"threads\": " << threads << ",\n"
               << "  \"warmup\": " << warmup << ",\n"
               << "  \"iters\": " << iters << ",\n"
               << "  \"width\": " << lay.width << ",\n"
               << "  \"height\": " << lay.height << ",\n"
               << "  \"channels\": " << lay.channels.size() << ",\n"
               << "  \"raw_bytes\": " << lay.total_bytes << ",\n"
               << "  \"bit_exact_sha256\": \"" << zxf_reuse.sha256 << "\",\n"
               << "  \"zxf\": {\n"
               << "    \"file\": \"" << fair_bench::json_escape(zxf_path.filename().string()) << "\",\n"
               << "    \"file_bytes\": " << zxf_bytes.size() << ",\n"
               << "    \"ratio\": " << std::fixed << std::setprecision(4) << (double(lay.total_bytes) / double(zxf_bytes.size())) << ",\n"
               << "    \"mem_prealloc_reuse\": " << fair_bench::timing_to_json(zxf_reuse) << ",\n"
               << "    \"mem_fresh_open_alloc\": " << fair_bench::timing_to_json(zxf_fresh) << "\n"
               << "  },\n"
               << "  \"openexr\": [\n";
            for (size_t i = 0; i < exr_rows.size(); ++i) {
                const auto& r = exr_rows[i];
                js << "    {\n"
                   << "      \"label\": \"" << fair_bench::json_escape(r.label) << "\",\n"
                   << "      \"file_bytes\": " << r.file_bytes << ",\n"
                   << "      \"ratio\": " << std::fixed << std::setprecision(4) << (double(lay.total_bytes) / double(r.file_bytes)) << ",\n"
                   << "      \"mem_prealloc_reuse\": " << fair_bench::timing_to_json(r.reuse) << ",\n"
                   << "      \"mem_fresh_open_alloc\": " << fair_bench::timing_to_json(r.fresh) << ",\n"
                   << "      \"zxf_speedup_mem_prealloc_reuse\": " << std::setprecision(4) << (r.reuse.p50_ms / zxf_reuse.p50_ms) << ",\n"
                   << "      \"zxf_speedup_mem_fresh_open_alloc\": " << std::setprecision(4) << (r.fresh.p50_ms / zxf_fresh.p50_ms) << "\n"
                   << "    }" << (i + 1 < exr_rows.size() ? "," : "") << "\n";
            }
            js << "  ]\n}\n";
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
