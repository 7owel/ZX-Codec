// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include "../src/common/read_workload.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::abort(); } } while (0)
using zxdec_internal::read_workers;
static_assert(zxdec_internal::covered_extent(1, 2, 256, 640) == 384);
static_assert(read_workers(16, 1, 4096 * 4096, 8) == 1);
static_assert(read_workers(16, 4, 8 * 8, 4) == 1);
// A corner with four compact clipped tiles, then the complete dense layer.
static_assert(read_workers(16, 4, 512 * 384, 4, 560) == 1);
static_assert(read_workers(16, 4, 512 * 384, 4, 180000) == 4);
static_assert(read_workers(16, 6, 640 * 384, 4, 805) == 6);
static_assert(read_workers(16, 2, 4096 * 1024, 3) == 2);
static_assert(read_workers(16, 2, 6144 * 512, 8) == 2);
static_assert(read_workers(16, 4, 1024 * 1024, 8, 704) == 4);
static_assert(read_workers(16, 2, 2 * 512 * 512, 8, 32) == 2);
static_assert(read_workers(16, 64, 8192 * 8192, 8) == 16);
static_assert(read_workers(1, 64, 8192 * 8192, 8) == 1);
static_assert(read_workers(16, 2, UINT64_MAX / 8 + 1, 8, 1) == 2);

namespace {
using Bytes = std::vector<uint8_t>;
void put(Bytes& dst, uint64_t value, unsigned bytes = 4) {
    for (unsigned i = 0; i < bytes; ++i) dst.push_back(uint8_t(value >> (8 * i)));
}

// Four nonempty literal stripes on a transparent background.
Bytes raster() {
    Bytes b{'Z','X','I','2','7','S',13,10};
    for (auto v : {8u, 8u, 2u, 0u}) put(b, v);
    b.insert(b.end(), {4,8,2,3,0,0,0,0});
    for (int i = 0; i < 4; ++i) put(b, 65, 8);
    for (int i = 0; i < 4; ++i) {
        b.push_back(0);
        for (int j = 0; j < 16; ++j) b.insert(b.end(), {uint8_t(i + 1), 71, 93, 0});
    }
    return b;
}

// The layer bounds cover the canvas but only an 8x8 island is stored.
Bytes sparse(const Bytes& data) {
    Bytes b{'Z','X','I','L',1,0,0,0,64,0,64,0};
    for (auto v : {0u,4096u,4096u,8u,2u,0u,2u}) put(b, v);
    for (auto v : {3u,64u,0u}) put(b, v, 8);
    for (unsigned i = 0; i < 2; ++i) {
        for (auto v : {0u,0u,4096u,4096u,100u*i,100u*i,8u*i,8u*i,i,1u}) put(b, v);
        b.insert(b.end(), {255,255,0,1,4,0,0,0});
        put(b, i ? 197 : 0, 8);
        put(b, i ? data.size() : 0, 8);
    }
    b.insert(b.end(), {'A','B',10,20,30});
    b.insert(b.end(), data.begin(), data.end());
    return b;
}

struct Source {
    const Bytes& bytes;
    std::thread::id owner = std::this_thread::get_id();
    std::atomic<size_t> traffic{0};
    static int read(void* ctx, uint64_t at, void* dst, size_t n) {
        auto& src = *static_cast<Source*>(ctx);
        if (std::this_thread::get_id() != src.owner ||
            at > src.bytes.size() || n > src.bytes.size() - size_t(at)) return 1;
        src.traffic += n;
        std::memcpy(dst, src.bytes.data() + size_t(at), n);
        return 0;
    }
};

void test(const Bytes& data, bool layer) {
    Source src{data};
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(data.size(), Source::read, &src, &r) == ZXDEC_OK);
    const zxdec_rect roi{99,99,10,10};
    const unsigned edge = layer ? 10 : 8;
    const unsigned stride = edge * 4 + 3;
    Bytes out(stride * edge, 0xa5);
    src.traffic = 0;
    if (layer) {
        CHECK(zxdec_read_layer(r, 1, 0, &roi, out.data(), out.size(), stride, 16) == ZXDEC_OK);
        CHECK(src.traffic == 324);
        zxdec_layer_info info{};
        CHECK(zxdec_get_layer_info(r, 1, &info) == ZXDEC_OK);
        CHECK(info.stored_x == 100 && info.stored_height == 8 && !std::strcmp(info.name, "B"));
        size_t n = 0;
        const void* icc = nullptr;
        CHECK(zxdec_get_icc(r, &icc, &n) == ZXDEC_OK);
        const uint8_t expected[]{10,20,30};
        CHECK(n == sizeof(expected) && !std::memcmp(icc, expected, n));
    } else {
        CHECK(zxdec_read_image(r, nullptr, out.data(), out.size(), stride, 16) == ZXDEC_OK);
        CHECK(src.traffic == 260);
    }
    for (unsigned y = 0; y < edge; ++y) {
        for (unsigned x = 0; x < edge; ++x) {
            const auto* p = out.data() + stride * y + 4 * x;
            if (layer && (!x || !y || x == 9 || y == 9)) CHECK(!(p[0] | p[1] | p[2] | p[3]));
            else CHECK(p[0] == 1 + (y - unsigned(layer)) / 2 && p[1] == 71 && p[2] == 93 && !p[3]);
        }
        for (unsigned k = 4 * edge; k < stride; ++k) CHECK(out[y * stride + k] == 0xa5);
    }
    if (layer) {
        src.traffic = 0;
        CHECK(zxdec_read_layer(r, 0, 0, &roi, out.data(), out.size(), stride, 16) == ZXDEC_OK);
        CHECK(!src.traffic);
        for (unsigned y = 0; y < edge; ++y)
            for (unsigned k = 0; k < stride; ++k) CHECK(out[y * stride + k] == (k < edge * 4 ? 0 : 0xa5));
    }
    zxdec_close(r);
}
// ZXIL v2. Cross four constant tiles with a tiny crop. Include one
// transparent black tile and three distinct hidden RGB values.
void tile_corner() {
    Bytes b{'Z','X','I','L',2,0,0,0};
    for (auto v : {64,0,512,512,1,0,256,1,0,0}) put(b, unsigned(v));
    put(b, 4, 8);
    put(b, 209, 8);
    for (auto v : {0,0,512,512,4,1,65535,0,1,1,0,1}) put(b, unsigned(v));
    put(b, 0, 8);
    put(b, 0, 8);
    b.push_back('X');
    for (unsigned i = 0; i < 4; ++i) {
        put(b, 193 + 4 * i, 8);
        put(b, 4);
        put(b, 1);
    }
    for (unsigned i = 0; i < 4; ++i) put(b, i);
    Source src{b};
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(b.size(), Source::read, &src, &r) == ZXDEC_OK);
    const zxdec_rect roi{255,255,2,2};
    const uint8_t expected[]{0,0,0,0,1,0,0,0,99,2,0,0,0,3,0,0,0};
    Bytes out(sizeof(expected), 99);
    src.traffic = 0;
    CHECK(zxdec_read_layer(r, 0, 0, &roi, out.data(), out.size(), 9, 16) == ZXDEC_OK);
    CHECK(src.traffic == 80 && !std::memcmp(out.data(), expected, out.size()));
    zxdec_close(r);
}

// One 19 x 15 RGBA tile. Fixed Zstd RLE blocks give one code per
// byte plane, including negative residuals and two's-complement wrap.
void predictor_crops(unsigned mode, unsigned sample) {
    static const Bytes lanes8{
        0x28,0xb5,0x2f,0xfd,0x60,0x74,0x03,
        0xea,8,0,2, 0xea,8,0,1, 0xea,8,0,255, 0xeb,8,0,0
    };
    static const Bytes lanes16{
        0x28,0xb5,0x2f,0xfd,0x60,0xe8,0x07,
        0xea,8,0,2,   0xea,8,0,0,   0xea,8,0,1, 0xea,8,0,0,
        0xea,8,0,255, 0xea,8,0,255, 0xea,8,0,0, 0xeb,8,0,1
    };
    const bool lift = mode == 10 || mode == 11;
    const auto& frame = (sample == 1 || lift) ? lanes8 : lanes16;
    const bool v22 = mode >= 32;
    Bytes b{'Z','X','I','L',2,0,uint8_t(v22 ? 2 : 0),0};
    for (auto v : {64u,unsigned(v22),19u,15u,1u,0u,256u,1u,0u,0u}) put(b,v);
    put(b,1,8);
    put(b,145 + frame.size(),8);
    for (auto v : {0u,0u,19u,15u,4u,sample,65535u,0u,1u,1u,0u,1u}) put(b,v);
    put(b,0,8);
    put(b,0,8);
    b.push_back('P');
    put(b,145,8);
    put(b,frame.size());
    put(b,mode);
    b.insert(b.end(),frame.begin(),frame.end());

    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_memory(b.data(),b.size(),&r) == ZXDEC_OK);
    const unsigned pixel = 4 * sample;
    Bytes full(19 * 15 * pixel);
    CHECK(zxdec_read_layer(r,0,0,nullptr,full.data(),full.size(),0,1) == ZXDEC_OK);
    if (mode == 9 || mode == 11) {
        // R-G and B-G planes each add the decoded green residual.
        const int delta8[] = {0,-1,-129,0};
        const int delta16[] = {0,-1,-32769,128};
        for (unsigned y = 0; y < 15; ++y) for (unsigned x = 0; x < 19; ++x)
            for (unsigned c = 0; c < 4; ++c) {
                const int d = (sample == 1 || lift) ? delta8[c] : delta16[c];
                const int v = d * int((x + 1) * (y + 1));
                const auto off = ((y * 19 + x) * 4 + c) * sample;
                CHECK(full[off] == uint8_t(v));
                if (sample == 2) CHECK(full[off + 1] == (lift ? uint8_t(v) : uint8_t(uint16_t(v) >> 8)));
            }
    }
    for (const auto roi : {zxdec_rect{0,0,9,1}, zxdec_rect{0,1,8,3}, zxdec_rect{2,7,15,5},
                           zxdec_rect{11,3,8,12}, zxdec_rect{18,14,1,1}}) {
        const size_t line = roi.width * pixel, stride = line + 3;
        Bytes dst(stride * roi.height + 1,0xa5);
        CHECK(zxdec_read_layer(r,0,0,&roi,dst.data()+1,dst.size()-1,stride,16) == ZXDEC_OK);
        CHECK(dst[0] == 0xa5);
        for (unsigned y = 0; y < roi.height; ++y) {
            const auto* row = dst.data() + 1 + y * stride;
            CHECK(!std::memcmp(row,full.data() + ((y + roi.y) * 19 + roi.x) * pixel,line));
            for (auto k = line; k < stride; ++k) CHECK(row[k] == 0xa5);
        }
    }
    zxdec_close(r);
}
} // namespace

int main() {
    const auto data = raster();
    test(data, false);
    test(sparse(data), true);
    tile_corner();
    for (auto mode : {8u,9u,32u,33u,34u,36u}) {
        predictor_crops(mode,1);
        predictor_crops(mode,2);
    }
    for (auto mode : {10u,11u,35u}) predictor_crops(mode,2);
}
