// SPDX-License-Identifier: Apache-2.0
// Lightweight CLI benchmark & byte-exact FIPS 180-4 SHA-256 verifier calling ONLY public zxdec/zxdec.h.

#include "zxdec/zxdec.h"
#include "sha256_fips180.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#  include <intrin.h>
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#  include <cpuid.h>
#endif
#if defined(__APPLE__)
#  include <sys/sysctl.h>
#endif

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

const char* host_os_name() noexcept {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

const char* host_arch_name() noexcept {
#if defined(_M_X64) || defined(__x86_64__)
    return "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "arm64";
#else
    return "unknown";
#endif
}

std::string trim_spaces(std::string s) {
    const auto is_sp = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && is_sp(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && is_sp(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::string out;
    out.reserve(s.size());
    bool prev_sp = false;
    for (char ch : s) {
        if (is_sp(static_cast<unsigned char>(ch))) {
            if (!prev_sp) out.push_back(' ');
            prev_sp = true;
        } else {
            out.push_back(ch);
            prev_sp = false;
        }
    }
    return out;
}

std::string detect_cpu_brand() {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    int regs[4] = {0, 0, 0, 0};
    __cpuid(regs, static_cast<int>(0x80000000u));
    if (static_cast<unsigned>(regs[0]) >= 0x80000004u) {
        char brand[49] = {};
        for (unsigned i = 0; i < 3u; ++i) {
            __cpuid(regs, static_cast<int>(0x80000002u + i));
            std::memcpy(brand + i * 16u, regs, 16u);
        }
        std::string s = trim_spaces(std::string(brand));
        if (!s.empty()) return s;
    }
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (__get_cpuid(0x80000000u, &eax, &ebx, &ecx, &edx) && eax >= 0x80000004u) {
        char brand[49] = {};
        for (unsigned i = 0; i < 3u; ++i) {
            __get_cpuid(0x80000002u + i, &eax, &ebx, &ecx, &edx);
            unsigned r[4] = {eax, ebx, ecx, edx};
            std::memcpy(brand + i * 16u, r, 16u);
        }
        std::string s = trim_spaces(std::string(brand));
        if (!s.empty()) return s;
    }
#endif
#if defined(__APPLE__)
    char buf[256] = {};
    size_t sz = sizeof(buf) - 1;
    if (sysctlbyname("machdep.cpu.brand_string", buf, &sz, nullptr, 0) == 0 && buf[0] != '\0') {
        std::string s = trim_spaces(std::string(buf));
        if (!s.empty()) return s;
    }
#elif defined(__linux__)
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("model name", 0) == 0 || line.rfind("Model", 0) == 0) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                std::string s = trim_spaces(line.substr(colon + 1));
                if (!s.empty()) return s;
            }
        }
    }
#endif
    return "unknown";
}

std::string detect_git_sha() {
#if defined(ZXDEC_GIT_SHA)
    return ZXDEC_GIT_SHA;
#else
#if defined(_MSC_VER)
    char env[128]{};
    size_t needed = 0;
    if (getenv_s(&needed, env, sizeof env, "ZXDEC_GIT_SHA") == 0 && needed > 1)
        return std::string(env);
#else
    if (const char* env = std::getenv("ZXDEC_GIT_SHA")) {
        if (*env) return std::string(env);
    }
#endif
    return "unknown";
#endif
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8u);
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20u) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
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

double compute_percentile(std::vector<double> v, double q) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    if (v.size() == 1u) return v[0];
    if (q <= 0.0) return v.front();
    if (q >= 1.0) return v.back();
    const double idx = q * static_cast<double>(v.size() - 1u);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = static_cast<size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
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
        if (zxdec_volume_read_full_typed(r, info.sample_type, out.data(), out.size(), threads) != ZXDEC_OK) {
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

bool bench_one(const std::filesystem::path& path, uint32_t threads, uint32_t iters, bool verify_hash,
               bool json_mode, const std::string& cpu_brand, const std::string& git_sha) {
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
    const double p50_ms = compute_percentile(times_ms, 0.50);
    const double p95_ms = compute_percentile(times_ms, 0.95);
    const double min_ms = compute_percentile(times_ms, 0.0);
    const double mib_s = p50_ms > 0.0 ? (double(buf.size()) / (1024.0 * 1024.0)) / (p50_ms / 1000.0) : 0.0;

    if (json_mode) {
        const auto fn_u8 = path.filename().u8string();
        const std::string fname(reinterpret_cast<const char*>(fn_u8.data()), fn_u8.size());
        char simd_buf[24];
        std::snprintf(simd_buf, sizeof(simd_buf), "0x%x", zxdec_simd_caps());
        std::ostringstream js;
        js << std::fixed;
        js << "{\"cpu\":\"" << json_escape(cpu_brand) << "\""
           << ",\"os\":\"" << host_os_name() << "\""
           << ",\"arch\":\"" << host_arch_name() << "\""
           << ",\"version\":\"" << json_escape(zxdec_version_string()) << "\""
           << ",\"abi\":" << zxdec_abi_version()
           << ",\"simd_caps\":\"" << simd_buf << "\""
           << ",\"file\":\"" << json_escape(fname) << "\""
           << ",\"format\":\"" << format_name(info.format) << "\""
           << ",\"width\":" << info.width
           << ",\"height\":" << info.height
           << ",\"depth\":" << info.depth
           << ",\"raw_bytes\":" << buf.size()
           << ",\"threads\":" << effective_threads
           << ",\"iters\":" << iters
           << ",\"p50_ms\":" << std::setprecision(3) << p50_ms
           << ",\"min_ms\":" << std::setprecision(3) << min_ms
           << ",\"p95_ms\":" << std::setprecision(3) << p95_ms
           << ",\"mib_s\":" << std::setprecision(1) << mib_s
           << ",\"sha256\":\"" << digest << "\""
           << ",\"git_sha\":\"" << json_escape(git_sha) << "\""
           << "}\n";
        std::cout << js.str();
    } else {
        std::cout << format_name(info.format) << " | " << path.filename().string()
                  << " | " << info.width << "x" << info.height << "x" << info.depth
                  << " | raw=" << buf.size() << "B"
                  << " | threads=" << effective_threads
                  << " | median=" << std::fixed << std::setprecision(3) << p50_ms << "ms"
                  << " | " << std::setprecision(1) << mib_s << "MiB/s"
                  << " | sha256=" << digest.substr(0, 16);
        if (effective_threads != threads) {
            std::cout << " | requested_threads=" << threads;
        }
        std::cout << "\n";
    }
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
        bool json_mode = false;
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
            } else if (arg == "--json") {
                json_mode = true;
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
                        ext == ".zxv1" || ext == ".zxraw" || ext == ".zxv3d" || ext == ".z3") {
                        files.push_back(e.path());
                    }
                }
            } else if (arg == "--help" || arg == "-h") {
                std::cout << "Usage: zxdec-bench [--threads auto|1..64] [--iters N] [--verify-sha256|--no-sha256] [--json] [--dir DIR] [files...]\n";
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
        const std::string cpu_brand = json_mode ? detect_cpu_brand() : std::string();
        const std::string git_sha = json_mode ? detect_git_sha() : std::string();
        if (!json_mode) {
            std::cout << zxdec_version_string() << " | abi=" << zxdec_abi_version()
                      << " | simd_caps=0x" << std::hex << zxdec_simd_caps() << std::dec
                      << " | default_threads=" << zxdec_default_threads() << "\n";
        }

        bool ok = true;
        for (const auto& f : files) {
            if (!bench_one(f, threads, iters, verify_hash, json_mode, cpu_brand, git_sha)) ok = false;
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
