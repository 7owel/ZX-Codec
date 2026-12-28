// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <span>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;
constexpr uint32_t edge = 48, plane = edge * edge * 2, body = 11 + 8 * plane;
constexpr size_t limit = 8u << 20;

void put(Bytes& b, size_t at, uint32_t v) {
    for (unsigned j = 0; j < 4; ++j) b[at+j] = uint8_t(v >> (8*j));
}

uint32_t crc(std::initializer_list<View> parts) {
    static constexpr auto table = [] {
        std::array<uint32_t,256> a{};
        for (uint32_t i = 0; i < 256; ++i) {
            auto v = i;
            for (int j = 0; j < 8; ++j) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
            a[i] = v;
        }
        return a;
    }();
    uint32_t value = UINT32_MAX;
    for (auto part : parts)
        for (auto x : part) value = (value >> 8) ^ table[uint8_t(value ^ x)];
    return ~value;
}

// Every brick intersects the selected slice. The marker at its first
// destination sample identifies when the preceding batch was consumed.
struct Fixture {
    uint32_t nx, ny, nz, count, axis;
    size_t l2, start;
    Bytes data;
    std::vector<uint16_t> output;
    size_t next = 0, staged = 0, peak = 0, total = 0, batches = 1;
    bool monitor = false;

    explicit Fixture(uint32_t a)
        : nx(a == ZXDEC_AXIS_YZ ? 1 : 40), ny(a == ZXDEC_AXIS_XZ ? 1 : 48),
          nz(a == ZXDEC_AXIS_XY ? 1 : 8), count(nx*ny*nz), axis(a),
          l2(32+16*count), start(l2+56*count), data(start+body*count),
          output(a == ZXDEC_AXIS_XY ? nx*ny*edge*edge : nz*8*nx*ny*edge) {
        put(data,0,0x3344585a);
        put(data,4,0x00030302);
        put(data,8,8*nz);
        put(data,12,edge*ny);
        put(data,16,edge*nx);
        put(data,20,0x101);
        put(data,24,count);
        View v(data);
        Bytes prefix(16);
        for (uint32_t i = 0; i < count; ++i) {
            const auto off = start+body*i;
            put(data,32+16*i,uint32_t(off));
            put(data,40+16*i,body);
            data[off] = 5;
            data[off+6] = 32;
            put(prefix,0,i);
            put(prefix,12,plane);
            for (uint32_t s = 0; s < 8; ++s) {
                const auto pos = off+11+s*plane;
                const uint16_t value = uint16_t(0x8000+i*8+s);
                for (size_t j = 0; j < plane; j += 2) {
                    data[pos+j] = uint8_t(value);
                    data[pos+j+1] = uint8_t(value >> 8);
                }
                put(prefix,8,s);
                put(data,l2+56*i+7*s,11+(s+1)*plane);
                put(data,l2+56*i+7*s+3,crc({prefix,v.subspan(pos,plane)}));
            }
            put(data,off+7,crc({View(prefix).first(4),v.subspan(off,7),v.subspan(l2+56*i,56)}));
        }
        put(data,28,crc({v.first(4),v.first(28),v.subspan(32,l2-32)}));
    }

    size_t first(size_t i) const {
        const size_t cols = axis == ZXDEC_AXIS_YZ ? ny : nx;
        return ((i/cols)*(axis == ZXDEC_AXIS_XY ? edge : 8)*cols + i%cols)*edge;
    }

    static int read(void* ctx, uint64_t at, void* dst, size_t n) {
        auto& f = *static_cast<Fixture*>(ctx);
        if (at > f.data.size() || n > f.data.size()-at) return 1;
        f.total += n;
        if (f.monitor) {
            // The decoder stages on the caller only, between synchronous
            // worker batches. Count L2, metadata and payload bytes together.
            if (f.next < f.count && f.output[f.first(f.next)]) {
                while (f.next < f.count && f.output[f.first(f.next)]) ++f.next;
                ++f.batches;
                f.staged = 0;
            }
            f.staged += n;
            f.peak = std::max(f.peak,f.staged);
            if (f.peak > limit) return 1;
        }
        std::memcpy(dst,f.data.data()+at,n);
        return 0;
    }
};

int verify(uint32_t axis) {
    Fixture f(axis);
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(f.data.size(),Fixture::read,&f,&r) == ZXDEC_OK);
    f.total = 0;
    f.monitor = true;
    CHECK(zxdec_volume_read_slice_typed(r,axis,5,ZXDEC_SAMPLE_I16,f.output.data(),
                                        2*f.output.size(),16) == ZXDEC_OK);
    CHECK(f.batches > 1 && f.peak <= limit);
    const bool xy = axis == ZXDEC_AXIS_XY;
    CHECK(f.total == f.count*(56+11+(xy ? plane : 8*plane)));
    CHECK(f.total > limit);
    for (uint32_t i = 0; i < f.count; ++i) {
        const auto pitch = (axis == ZXDEC_AXIS_YZ ? f.ny : f.nx)*edge;
        for (uint32_t y = 0; y < (xy ? edge : 8); ++y)
            for (uint32_t x = 0; x < edge; ++x)
                CHECK(f.output[f.first(i)+y*pitch+x] == 0x8000+i*8+(xy ? 5 : y));
    }
    std::printf("axis=%u bricks=%u batches=%zu peak=%zu total=%zu\n",
                axis,f.count,f.batches,f.peak,f.total);
    if (axis == ZXDEC_AXIS_XZ) {
        // Cross a byte-budget boundary with multiple hits in every brick.
        // A batch must read each body and its L2 just once, preserving order.
        f.monitor = false;
        f.total = 0;
        std::vector<zxdec_volume_roi> rois;
        std::vector<uint16_t> expected;
        for (uint32_t s = 0; s < 8; ++s) {
            for (uint32_t i = f.count; i-- > 0;) {
                rois.push_back({8*(i/f.nx)+s,2,(i%f.nx)*edge,1,1,1});
                expected.push_back(uint16_t(0x8000+i*8+s));
            }
        }
        std::vector<uint16_t> out(rois.size());
        CHECK(zxdec_volume_read_rois_typed(r,rois.data(),rois.size(),ZXDEC_SAMPLE_I16,
                                           out.data(),out.size()*2,16)==ZXDEC_OK);
        CHECK(out == expected && f.total == f.count*(56+body));
        zxdec_reader* mem = nullptr;
        CHECK(zxdec_open_memory(f.data.data(),f.data.size(),&mem)==ZXDEC_OK);
        std::fill(out.begin(),out.end(),uint16_t{0});
        CHECK(zxdec_volume_read_rois_typed(mem,rois.data(),rois.size(),ZXDEC_SAMPLE_I16,
                                           out.data(),out.size()*2,16)==ZXDEC_OK);
        CHECK(out == expected);
        zxdec_close(mem);
    }
    zxdec_close(r);
    return 0;
}
// Legacy unsigned constant planes have no fixed payload length. Even a
// single plane larger than the batch must be checked in bounded chunks.
int large_constant() {
    constexpr uint32_t n = uint32_t(limit) + 19;
    Bytes data(62+11+n+1), prefix(16);
    put(data,0,0x3344585a);
    put(data,4,0x00030302);
    put(data,8,2);
    for (unsigned off : {12u,16u,20u,24u}) put(data,off,1);
    put(data,32,62);
    put(data,40,11+n+1);
    View v(data);
    put(data,28,crc({v.first(4),v.first(28),v.subspan(32,16)}));
    put(data,48,11+n);
    put(prefix,12,n);
    put(data,51,crc({prefix,v.subspan(73,n)}));
    put(data,55,11+n+1);
    put(prefix,8,1);
    put(prefix,12,1);
    put(data,58,crc({prefix,v.last(1)}));
    data[62] = 5;
    data[64] = 42;
    put(data,69,crc({View(prefix).first(4),v.subspan(62,7),v.subspan(48,14)}));
    auto read = [](void* ctx, uint64_t off, void* dst, size_t bytes) {
        const auto& input = *static_cast<Bytes*>(ctx);
        if (bytes > limit || off > input.size() || bytes > input.size()-off) return 1;
        std::memcpy(dst,input.data()+off,bytes);
        return 0;
    };
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(data.size(),read,&data,&r)==ZXDEC_OK);
    uint16_t out[2]{};
    CHECK(zxdec_volume_read_full(r,out,sizeof(out),4)==ZXDEC_OK && out[0]==42 && out[1]==42);
    data[data.size()-2] ^= 1; // Plane 0 must still be verified for an XY read of plane 1.
    CHECK(zxdec_volume_read_slice(r,ZXDEC_AXIS_XY,1,out,sizeof(out),4)==ZXDEC_ERR_CORRUPT);
    zxdec_close(r);
    return 0;
}
} // namespace

int main() {
    CHECK(!verify(ZXDEC_AXIS_XY));
    CHECK(!verify(ZXDEC_AXIS_XZ));
    CHECK(!verify(ZXDEC_AXIS_YZ));
    CHECK(!large_constant());
}
