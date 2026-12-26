// SPDX-License-Identifier: Apache-2.0
// Self-contained FIPS 180-4 SHA-256, timing statistics (Cold, Warm P50, Warm P99),
// and JSON formatting helpers for 100% symmetric C++ codec benchmarks.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fair_bench {

// Standard FIPS 180-4 SHA-256 (self-tested against NIST vectors on startup).
class Sha256 {
public:
    Sha256() { reset(); }

    void reset() noexcept {
        h_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
              0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        total_bits_ = 0;
        buf_len_ = 0;
    }

    void update(const void* data, size_t len) noexcept {
        const auto* p = static_cast<const uint8_t*>(data);
        total_bits_ += static_cast<uint64_t>(len) * 8ull;
        if (buf_len_ > 0) {
            const size_t take = std::min(64u - buf_len_, len);
            std::memcpy(buf_.data() + buf_len_, p, take);
            buf_len_ += take;
            p += take;
            len -= take;
            if (buf_len_ == 64u) {
                compress(buf_.data());
                buf_len_ = 0;
            }
        }
        while (len >= 64u) {
            compress(p);
            p += 64u;
            len -= 64u;
        }
        if (len > 0) {
            std::memcpy(buf_.data(), p, len);
            buf_len_ = len;
        }
    }

    std::string hex_digest() {
        uint8_t pad[72]{};
        pad[0] = 0x80u;
        const size_t pad_len = (buf_len_ < 56u) ? (56u - buf_len_) : (120u - buf_len_);
        const uint64_t bits = total_bits_;
        update_raw(pad, pad_len);
        uint8_t len_be[8];
        for (int i = 0; i < 8; ++i) len_be[i] = static_cast<uint8_t>((bits >> (56 - 8 * i)) & 0xFFu);
        update_raw(len_be, 8u);
        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (uint32_t w : h_) oss << std::setw(8) << w;
        return oss.str();
    }

    static std::string hash_bytes(const void* data, size_t len) {
        Sha256 ctx;
        ctx.update(data, len);
        return ctx.hex_digest();
    }

    static void verify_nist_vectors() {
        if (hash_bytes("", 0) != "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" ||
            hash_bytes("abc", 3) != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") {
            throw std::runtime_error("SHA-256 FIPS 180-4 self-test failed");
        }
    }

private:
    static inline uint32_t rotr(uint32_t x, unsigned n) noexcept { return (x >> n) | (x << (32u - n)); }

    void update_raw(const uint8_t* p, size_t len) noexcept {
        while (len > 0) {
            const size_t take = std::min(64u - buf_len_, len);
            std::memcpy(buf_.data() + buf_len_, p, take);
            buf_len_ += take;
            p += take;
            len -= take;
            if (buf_len_ == 64u) {
                compress(buf_.data());
                buf_len_ = 0;
            }
        }
    }

    void compress(const uint8_t block[64]) noexcept {
        static constexpr std::array<uint32_t, 64> K = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (uint32_t(block[4 * i]) << 24) | (uint32_t(block[4 * i + 1]) << 16) |
                   (uint32_t(block[4 * i + 2]) << 8) | uint32_t(block[4 * i + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t t1 = h + S1 + ch + K[i] + w[i];
            const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    std::array<uint32_t, 8> h_{};
    uint64_t total_bits_ = 0;
    std::array<uint8_t, 64> buf_{};
    size_t buf_len_ = 0;
};

struct TimingStats {
    double cold_ms = 0.0;
    double p50_ms = 0.0;
    double p99_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    double mib_s_p50 = 0.0;
    std::vector<double> trials_ms;
    std::string sha256;
    bool per_round_sha256_verified = true;
};

inline double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    if (v.size() == 1) return v[0];
    const double idx = (p / 100.0) * static_cast<double>(v.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = static_cast<size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

inline TimingStats summarize(double cold_ms, const std::vector<double>& warm_trials,
                             size_t raw_bytes, const std::string& sha256) {
    TimingStats s{};
    s.cold_ms = cold_ms;
    s.trials_ms = warm_trials;
    s.p50_ms = percentile(warm_trials, 50.0);
    s.p99_ms = percentile(warm_trials, 99.0);
    if (!warm_trials.empty()) {
        s.min_ms = *std::min_element(warm_trials.begin(), warm_trials.end());
        s.max_ms = *std::max_element(warm_trials.begin(), warm_trials.end());
    }
    s.mib_s_p50 = (s.p50_ms > 0.0) ? ((double(raw_bytes) / (1024.0 * 1024.0)) / (s.p50_ms / 1000.0)) : 0.0;
    s.sha256 = sha256;
    return s;
}

inline std::vector<uint8_t> read_file_all(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("Cannot open file: " + p.string());
    const auto sz = f.tellg();
    if (sz < 0) throw std::runtime_error("Cannot determine size: " + p.string());
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    f.seekg(0);
    if (sz > 0 && !f.read(reinterpret_cast<char*>(buf.data()), sz)) {
        throw std::runtime_error("Failed reading file: " + p.string());
    }
    return buf;
}

inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

inline std::string timing_to_json(const TimingStats& s) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4);
    oss << "{"
        << "\"cold_ms\": " << s.cold_ms
        << ", \"warm_p50_ms\": " << s.p50_ms
        << ", \"warm_p99_ms\": " << s.p99_ms
        << ", \"warm_min_ms\": " << s.min_ms
        << ", \"warm_max_ms\": " << s.max_ms
        << ", \"warm_p50_MiB_s\": " << std::setprecision(2) << s.mib_s_p50
        << ", \"per_round_sha256_verified\": " << (s.per_round_sha256_verified ? "true" : "false")
        << ", \"sha256\": \"" << s.sha256 << "\""
        << ", \"warm_trials_ms\": [";
    oss << std::setprecision(4);
    for (size_t i = 0; i < s.trials_ms.size(); ++i) {
        if (i) oss << ", ";
        oss << s.trials_ms[i];
    }
    oss << "]}";
    return oss.str();
}

} // namespace fair_bench
