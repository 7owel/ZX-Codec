// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <thread>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::abort(); } } while (0)
namespace {
using Bytes = std::vector<uint8_t>;
constexpr uint32_t w = 7, h = 101;

void put(Bytes& b, uint32_t value, unsigned n = 4) {
    for (unsigned i = 0; i < n; ++i) b.push_back(uint8_t(value >> (8 * i)));
}

// B and R reference G even when G is not among the output planes.
uint32_t sample(uint32_t c, uint32_t x, uint32_t y, uint32_t seed) {
    const uint32_t p = y * w + x + seed;
    const uint32_t half[] = {0x8000, 0x7e55, 1, 0xfc00, 0x7c01};
    const uint32_t fp[] = {0x80000000, 0x7fc12345, 1, 0xff800000, 0x7f800001};
    return c < 3 ? half[p % 5] : c == 3 ? fp[p % 5] : 0xffffffffu - p;
}

Bytes fixture(uint32_t seed) {
    Bytes b{'Z','X','F','2',2,0,32,0};
    for (auto v : {w, h, uint32_t(-3), 2u, 0u, 0u, w + 8, h + 4, 5u, 35u}) put(b, v);
    for (auto c : {'B','G','R','Z','I'}) {
        b.insert(b.end(), {1, 0, uint8_t(c == 'I' ? 0 : c == 'Z' ? 2 : 1), uint8_t(c)});
    }
    // Match the decoder's attribute namespace and field. Only the field ends in NUL.
    for (auto c : std::string_view{"__zx_"}) b.push_back(uint8_t(c));
    for (auto c : "anchor_v1") b.push_back(uint8_t(c));
    for (auto c : "bytes") b.push_back(uint8_t(c));
    put(b, 10);
    for (auto a : {1u, 65535u, 1u, 65535u, 65535u}) put(b, a, 2);
    Bytes body;
    const uint32_t offset = uint32_t(b.size()) + 4 * 12;
    for (uint32_t top = 0; top < h; top += 32) {
        const auto before = uint32_t(body.size());
        for (uint32_t c = 0; c < 5; ++c) {
            Bytes pkt;
            if (c == 0 || c == 2) pkt = {3, 0, 1, 0};
            else {
                pkt = {7, 0x20};
                for (uint32_t y = top; y < top + 32 && y < h; ++y)
                    for (uint32_t x = 0; x < w; ++x)
                        put(pkt, sample(c, x, y, seed), c < 3 ? 2 : 4);
            }
            put(body, uint32_t(pkt.size()));
            body.insert(body.end(), pkt.begin(), pkt.end());
        }
        put(b, offset + before);
        put(b, 0);
        put(b, uint32_t(body.size()) - before);
    }
    b.insert(b.end(), body.begin(), body.end());
    return b;
}

struct Source {
    Bytes b;
    std::atomic<size_t> bytes{0};
    static int read(void* p, uint64_t at, void* out, size_t n) {
        auto& s = *static_cast<Source*>(p);
        if (at > s.b.size() || n > s.b.size() - size_t(at)) return 1;
        s.bytes += n;
        std::memcpy(out, s.b.data() + size_t(at), n);
        return 0;
    }
};

void check(zxdec_reader* a, zxdec_reader* b, unsigned threads) {
    uint32_t channels[]{2, 3, 4, 0, 1};
    uint8_t* planes[5]{};
    size_t sizes[5]{};
    Bytes storage[5];
    for (unsigned i = 0; i < 5; ++i) {
        sizes[i] = w * h * (channels[i] < 3 ? 2u : 4u);
        storage[i].resize(sizes[i]);
        planes[i] = storage[i].data();
    }
    std::array<uint8_t, 5 * 2 * 39> crop{};
    auto* ptr = crop.data();
    const size_t len = crop.size();
    zxdec_hdr_plane_job jobs[]{
        {a, channels, 3, 0, 0, w, h, planes, sizes},
        {b, channels + 3, 1, 1, 30, 5, 39, &ptr, &len},
        {a, channels + 3, 1, 0, 0, w, h, planes + 3, sizes + 3},
        {a, channels + 4, 1, 0, 0, w, h, planes + 4, sizes + 4}
    };
    CHECK(zxdec_hdr_read_planes_batch(jobs, 4, threads) == ZXDEC_OK);
    for (unsigned i = 0; i < 5; ++i) {
        Bytes expected;
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x)
                put(expected, sample(channels[i], x, y, 0), channels[i] < 3 ? 2 : 4);
        CHECK(storage[i] == expected);
    }
    Bytes expected;
    for (uint32_t y = 30; y < 69; ++y)
        for (uint32_t x = 1; x < 6; ++x) put(expected, sample(0, x, y, 1), 2);
    CHECK(std::memcmp(crop.data(), expected.data(), len) == 0);
}
} // namespace

int main() {
    Source s{fixture(0)}, t{fixture(1)};
    zxdec_reader *a = nullptr, *b = nullptr;
    CHECK(zxdec_open_callbacks(s.b.size(), Source::read, &s, &a) == ZXDEC_OK);
    CHECK(zxdec_open_memory(t.b.data(), t.b.size(), &b) == ZXDEC_OK);
    zxdec_info info{};
    CHECK(zxdec_get_info(a, &info) == ZXDEC_OK);
    CHECK(info.data_x == -3 && info.data_y == 2 && info.display_width == w + 8);
    CHECK(zxdec_hdr_read_planes_batch(nullptr, 0, 8) == ZXDEC_OK);
    CHECK(zxdec_hdr_read_planes_batch(nullptr, 1, 8) == ZXDEC_ERR_INVALID_ARGUMENT);
    s.bytes = 0;
    check(a, b, 4);
    // One directory walk and one copy of every selected packet per band.
    CHECK(s.bytes == s.b.size() - (48 + 5 * 4 + 35 + 4 * 12));
    std::thread other([&] { check(a, b, 3); });
    check(a, b, 1);
    other.join();

    // Tight one-row jobs into a padded image, a gap, and a duplicate ROI.
    const uint32_t indices[]{0, 0};
    const size_t n[]{8, 8};
    uint8_t rows[5][13]{};
    uint8_t* dst[5]{};
    zxdec_hdr_plane_job jobs[5]{};
    const uint32_t ys[]{99, 31, 32, 33, 32};
    for (unsigned i = 0; i < 5; ++i) {
        dst[i] = rows[i];
        jobs[i] = {a, indices, 1, 2, ys[i], 4, 1, dst + i, n};
    }
    s.bytes = 0;
    CHECK(zxdec_hdr_read_planes_batch(jobs, 5, 2) == ZXDEC_OK);
    CHECK(s.bytes == 3 * (5 * 4 + 4 + 2) + (32 + 32 + 5) * w * 2);
    for (unsigned i = 0; i < 5; ++i) {
        Bytes expected;
        for (unsigned x = 2; x < 6; ++x) put(expected, sample(0, x, ys[i], 0), 2);
        expected.resize(13);
        CHECK(std::memcmp(rows[i], expected.data(), 13) == 0);
    }
    s.bytes = 0;
    jobs[1].channel_count = 2;
    CHECK(zxdec_hdr_read_planes_batch(jobs, 5, 2) == ZXDEC_ERR_INVALID_ARGUMENT);
    jobs[1].channel_count = 1;
    jobs[1].width = 5;
    CHECK(zxdec_hdr_read_planes_batch(jobs, 5, 2) == ZXDEC_ERR_BUFFER_TOO_SMALL);
    jobs[1].width = 0;
    CHECK(zxdec_hdr_read_planes_batch(jobs, 5, 2) == ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(!s.bytes);
    zxdec_close(b);
    zxdec_close(a);
}
