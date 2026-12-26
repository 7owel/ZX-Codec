// SPDX-License-Identifier: Apache-2.0
// Lightweight CLI benchmark & byte-exact FIPS 180-4 SHA-256 verifier calling ONLY public zxdec/zxdec.h.

#include "zxdec/zxdec.h"
#include "sha256_fips180.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

const char* format_name(zxdec_format fmt) noexcept {
    switch (fmt) {
    case ZXDEC_FORMAT_ZXI: return "ZXI";
    case ZXDEC_FORMAT_ZXIL: return "ZXIL";
    case ZXDEC_FORMAT_ZXF: return "ZXF";
    case ZXDEC_FORMAT_ZXV1: return "ZXV1";
    case ZXDEC_FORMAT_ZXRAW: return "ZXRAW";
    case ZXDEC_FORMAT_ZXV3D: return "ZXV3D";
    default: return "UNKNOWN";
    }
}

bool parse_u32_strict(const std::string& s, uint32_t& out) {
    if (s.empty() || s[0] == '-' || s[0] == '+') return false;
    try {
        size_t pos = 0;
        const unsigned long v = std::stoul(s, &pos, 10);
        if (pos != s.size() || v > 0xFFFFFFFFul) return false;
        out = static_cast<uint32_t>(v);
        return true;
    } catch (...) {
        return false;
    }
}

double compute_median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return (n % 2u == 1u) ? v[n / 2u] : 0.5 * (v[n / 2u - 1u] + v[n / 2u]);
}

bool decode_all(zxdec_reader* r, uint32_t threads, std::vector<uint8_t>& out, std::string& err) {
    zxdec_info info{};
    if (zxdec_get_info(r, &info) != ZXDEC_OK) { err = zxdec_last_error(); return false; }

    switch (info.format) {
    case ZXDEC_FORMAT_ZXI: {
        const size_t bpp = size_t(info.channels) * (info.bit_depth <= 8 ? 1u : 2u);
        out.resize(size_t(info.width) * size_t(info.height) * bpp);
        if (zxdec_read_image(r, nullptr, out.data(), out.size(), 0, threads) != ZXDEC_OK) {
            err = zxdec_last_error();
            return false;
        }
        return true;
    }
    case ZXDEC_FORMAT_ZXIL: {
        out.clear();
        for (uint32_t i = 0; i < info.layer_count; ++i) {
            zxdec_layer_info li{};
            if (zxdec_get_layer_info(r, i, &li) != ZXDEC_OK) { err = zxdec_last_error(); return false; }
            const size_t bpp = size_t(li.channels) * (li.sample_type == ZXDEC_SAMPLE_U8 ? 1u : 2u);
            const size_t layer_bytes = size_t(li.width) * size_t(li.height) * bpp;
            const size_t off = out.size();
            out.resize(off + layer_bytes);
            if (zxdec_read_layer(r, i, 0, nullptr, out.data() + off, layer_bytes, 0, threads) != ZXDEC_OK) {
                err = zxdec_last_error();
                return false;
            }
        }
        return true;
    }
    case ZXDEC_FORMAT_ZXF: {
        size_t total = 0;
        for (uint32_t c = 0; c < info.channels; ++c) {
            zxdec_hdr_channel ch{};
            if (zxdec_hdr_get_channel(r, c, &ch) != ZXDEC_OK) { err = zxdec_last_error(); return false; }
            const size_t unit = (ch.type == ZXDEC_HDR_HALF) ? 2u : 4u;
            total += size_t(info.width) * size_t(info.height) * unit;
        }
        out.resize(total);
        if (zxdec_hdr_read_channels(r, nullptr, 0, nullptr, out.data(), out.size(), threads) != ZXDEC_OK) {
            err = zxdec_last_error();
            return false;
        }
        return true;
    }
    case ZXDEC_FORMAT_ZXV1: {
        zxdec_video_info vi{};
        uint64_t frames = 0;
        size_t fbytes = 0;
        if (zxdec_video_get_info(r, &vi, &frames) != ZXDEC_OK ||
            zxdec_video_frame_size(&vi, &fbytes) != ZXDEC_OK) {
            err = zxdec_last_error();
            return false;
        }
        out.resize(static_cast<size_t>(frames) * fbytes);
        if (threads > 1 && frames > 1) {
            zxdec_video_batch* batch = nullptr;
            if (zxdec_video_batch_create(std::min(threads, 32u), &batch) != ZXDEC_OK) {
                err = zxdec_last_error();
                return false;
            }
            std::vector<zxdec_video_batch_item> items(static_cast<size_t>(frames));
            for (uint64_t f = 0; f < frames; ++f) items[static_cast<size_t>(f)] = {r, f};
            const auto st = zxdec_video_batch_read(batch, items.data(), items.size(), out.data(), out.size(), fbytes);
            zxdec_video_batch_destroy(batch);
            if (st != ZXDEC_OK) { err = zxdec_last_error(); return false; }
        } else {
            const uint32_t pw = std::clamp(threads, 1u, 32u);
            for (uint64_t f = 0; f < frames; ++f) {
                if (zxdec_video_read_frame(r, f, out.data() + static_cast<size_t>(f) * fbytes, fbytes, pw) != ZXDEC_OK) {
                    err = zxdec_last_error();
                    return false;
                }
            }
        }
        return true;
    }
    case ZXDEC_FORMAT_ZXRAW: {
        const size_t elems = size_t(info.width) * size_t(info.height) * size_t(info.channels);
        out.resize(elems * sizeof(uint16_t));
        if (zxdec_raw_read_u16(r, nullptr, reinterpret_cast<uint16_t*>(out.data()), elems, threads) != ZXDEC_OK) {
            err = zxdec_last_error();
            return false;
        }
        return true;
    }
    case ZXDEC_FORMAT_ZXV3D: {
        zxdec_volume_info vi{};
        if (zxdec_volume_get_info(r, &vi) != ZXDEC_OK) { err = zxdec_last_error(); return false; }
        out.resize(size_t(vi.depth) * size_t(vi.height) * size_t(vi.width) * sizeof(uint16_t));
        if (zxdec_volume_read_full(r, reinterpret_cast<uint16_t*>(out.data()), out.size(), threads) != ZXDEC_OK) {
            err = zxdec_last_error();
            return false;
        }
        return true;
    }
    default:
        err = "unsupported format";
        return false;
    }
}

bool bench_one(const std::filesystem::path& path, uint32_t threads, uint32_t iters, bool verify_hash) {
    const auto u8 = path.u8string();
    const std::string utf8(reinterpret_cast<const char*>(u8.data()), u8.size());
    zxdec_reader* r = nullptr;
    if (zxdec_open_file(utf8.c_str(), &r) != ZXDEC_OK) {
        std::cerr << "FAIL open " << utf8 << ": " << zxdec_last_error() << "\n";
        return false;
    }
    zxdec_info info{};
    if (zxdec_get_info(r, &info) != ZXDEC_OK) {
        std::cerr << "FAIL info " << utf8 << ": " << zxdec_last_error() << "\n";
        zxdec_close(r);
        return false;
    }
    std::vector<uint8_t> buf;
    std::string err;
    uint32_t effective_threads = std::max(1u, threads);
    if (info.format == ZXDEC_FORMAT_ZXV1) {
        effective_threads = std::min(effective_threads, 32u);
    }

    // Warmup + baseline standard FIPS 180-4 SHA-256
    if (!decode_all(r, effective_threads, buf, err)) {
        std::cerr << "FAIL decode " << utf8 << ": " << err << "\n";
        zxdec_close(r);
        return false;
    }
    const std::string digest = zxdec_sha256::hex_digest(buf.data(), buf.size());

    std::vector<double> times_ms;
    times_ms.reserve(size_t(iters));
    for (uint32_t it = 0; it < iters; ++it) {
        const auto t0 = std::chrono::steady_clock::now();
        if (!decode_all(r, effective_threads, buf, err)) {
            std::cerr << "FAIL iter " << it << " " << utf8 << ": " << err << "\n";
            zxdec_close(r);
            return false;
        }
        const auto t1 = std::chrono::steady_clock::now();
        times_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        if (verify_hash) {
            const std::string iter_digest = zxdec_sha256::hex_digest(buf.data(), buf.size());
            if (iter_digest != digest) {
                std::cerr << "FAIL sha256 drift on " << utf8 << " iter " << it << "\n";
                zxdec_close(r);
                return false;
            }
        }
    }
    const double med_ms = compute_median(times_ms);
    const double mib_s = med_ms > 0.0 ? (double(buf.size()) / (1024.0 * 1024.0)) / (med_ms / 1000.0) : 0.0;
    std::cout << format_name(info.format) << " | " << path.filename().string()
              << " | " << info.width << "x" << info.height << "x" << info.depth
              << " | raw=" << buf.size() << "B"
              << " | threads=" << effective_threads
              << " | median=" << std::fixed << std::setprecision(3) << med_ms << "ms"
              << " | " << std::setprecision(1) << mib_s << "MiB/s"
              << " | sha256=" << digest.substr(0, 16);
    if (effective_threads != threads) {
        std::cout << " | requested_threads=" << threads;
    }
    std::cout << "\n";
    zxdec_close(r);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    try {
        zxdec_sha256::verify_fips_180_4_vectors();
        uint32_t threads = zxdec_default_threads();
        uint32_t iters = 3u;
        bool verify_hash = true;
        std::vector<std::filesystem::path> files;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--threads") {
                if (i + 1 >= argc) {
                    std::cerr << "ERROR: --threads requires a value (auto or positive integer)\n";
                    return 2;
                }
                const std::string v = argv[++i];
                if (v == "auto" || v == "0") {
                    threads = zxdec_default_threads();
                } else {
                    uint32_t parsed = 0;
                    if (!parse_u32_strict(v, parsed) || parsed == 0u || parsed > 64u) {
                        std::cerr << "ERROR: invalid --threads value '" << v << "' (expected auto or 1..64)\n";
                        return 2;
                    }
                    threads = parsed;
                }
            } else if (arg == "--iters") {
                if (i + 1 >= argc) {
                    std::cerr << "ERROR: --iters requires a positive integer\n";
                    return 2;
                }
                const std::string v = argv[++i];
                uint32_t parsed = 0;
                if (!parse_u32_strict(v, parsed) || parsed == 0u || parsed > 10000u) {
                    std::cerr << "ERROR: invalid --iters value '" << v << "' (expected 1..10000)\n";
                    return 2;
                }
                iters = parsed;
            } else if (arg == "--verify-sha256") {
                verify_hash = true;
            } else if (arg == "--no-sha256") {
                verify_hash = false;
            } else if (arg == "--dir") {
                if (i + 1 >= argc) {
                    std::cerr << "ERROR: --dir requires a directory path\n";
                    return 2;
                }
                const std::filesystem::path dir(argv[++i]);
                std::error_code ec;
                if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
                    std::cerr << "ERROR: --dir path is not an accessible directory: " << dir.string() << "\n";
                    return 1;
                }
                for (const auto& e : std::filesystem::directory_iterator(dir)) {
                    if (!e.is_regular_file(ec) || ec) continue;
                    const auto ext = e.path().extension().string();
                    if (ext == ".zxi" || ext == ".zxil" || ext == ".zxf" ||
                        ext == ".zxv1" || ext == ".zxraw" || ext == ".zxv3d") {
                        files.push_back(e.path());
                    }
                }
            } else if (arg == "--help" || arg == "-h") {
                std::cout << "Usage: zxdec-bench [--threads auto|1..64] [--iters N] [--verify-sha256|--no-sha256] [--dir DIR] [files...]\n";
                return 0;
            } else if (!arg.empty() && arg[0] == '-') {
                std::cerr << "ERROR: unknown option '" << arg << "'\n";
                return 2;
            } else {
                files.emplace_back(arg);
            }
        }

        if (threads == 0u) threads = std::max(1u, zxdec_default_threads());

        if (files.empty()) {
            std::cerr << "No input files specified. Pass --dir <dir> or file paths.\n";
            return 2;
        }
        std::sort(files.begin(), files.end());
        std::cout << zxdec_version_string() << " | abi=" << zxdec_abi_version()
                  << " | simd_caps=0x" << std::hex << zxdec_simd_caps() << std::dec
                  << " | default_threads=" << zxdec_default_threads() << "\n";

        bool ok = true;
        for (const auto& f : files) {
            if (!bench_one(f, threads, iters, verify_hash)) ok = false;
        }
        return ok ? 0 : 1;
    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << "ERROR: filesystem error: " << e.what() << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
