// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
using Voxels = std::array<int16_t, 16>;
constexpr uint32_t i16 = ZXDEC_SAMPLE_I16;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); std::abort(); } } while (0)

void put(Bytes& data, size_t offset, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) data.at(offset + i) = uint8_t(v >> (8 * i));
}

// One B48 brick, two 2x4 planes. Keep checksums valid when testing the
// signed domain, reserved fields, and literal/constant grammar in isolation.
uint32_t crc(std::initializer_list<std::span<const uint8_t>> spans) {
    uint32_t sum = UINT32_MAX;
    for (auto s : spans) for (auto byte : s) {
        sum ^= byte;
        for (unsigned b = 0; b < 8; ++b) sum = (sum >> 1) ^ ((sum & 1u) ? 0xedb88320u : 0u);
    }
    return ~sum;
}

Bytes fixture(Bytes meta, const Bytes& plane, bool reserved = false) {
    Bytes b(62);
    put(b, 0, 0x3344585a);
    put(b, 4, 0x00030302);
    put(b, 8, 2);
    put(b, 12, 2);
    put(b, 16, 4);
    put(b, 20, 0x101);
    put(b, 24, 1);
    put(b, 32, 62);
    put(b, 40, uint32_t(6 + meta.size() + 2 * plane.size()));
    put(b, 44, reserved ? 1u : 0u);
    const std::span<const uint8_t> header(b);
    put(b, 28, crc({header.first(4), header.first(28), header.subspan(32, 16)}));
    for (unsigned s = 0; s < 2; ++s) {
        Bytes prefix(16);
        put(prefix, 8, s);
        put(prefix, 12, uint32_t(plane.size()));
        put(b, 48 + 7 * s, uint32_t(6 + meta.size() + (s + 1) * plane.size()));
        put(b, 51 + 7 * s, crc({prefix, plane}));
    }
    b.push_back(uint8_t(meta.size()));
    b.push_back(0);
    b.insert(b.end(), meta.begin(), meta.end());
    const std::span<const uint8_t> body(b);
    const auto check = crc({Bytes(4), body.subspan(62), body.subspan(48, 14)});
    b.resize(b.size() + 4);
    put(b, 64 + meta.size(), check);
    for (int i = 0; i < 2; ++i) b.insert(b.end(), plane.begin(), plane.end());
    return b;
}

int read_at(void* user, uint64_t off, void* out, size_t n) {
    const auto& bytes = *static_cast<Bytes*>(user);
    if (off > bytes.size() || n > bytes.size() - off) return 1;
    std::memcpy(out, bytes.data() + off, n);
    return 0;
}

void check_volume(Bytes bytes, const Voxels& expected) {
    constexpr auto n = sizeof(expected);
    const zxdec_volume_roi rois[]{{1,0,1,1,2,2},{0,1,0,1,1,4},{1,0,1,1,2,2}};
    const int16_t batch[]{expected[9],expected[10],expected[13],expected[14],
                          expected[4],expected[5],expected[6],expected[7],
                          expected[9],expected[10],expected[13],expected[14]};
    for (int prefix = 0; prefix < 2; ++prefix) {
        if (prefix) bytes.insert(bytes.begin(), {'Z','X','V','3','D'});
        for (int callback = 0; callback < 2; ++callback) {
            zxdec_reader* r = nullptr;
            CHECK((callback ? zxdec_open_callbacks(bytes.size(), read_at, &bytes, &r)
                            : zxdec_open_memory(bytes.data(), bytes.size(), &r)) == ZXDEC_OK);
            zxdec::Reader reader(r);
            const auto info = reader.info();
            CHECK(info.sample_type == i16 && info.bit_depth == 16 && info.channels == 1);
            CHECK(reader.volume_info().kind == ZXDEC_VOL_KIND_B48);
            zxdec_display_metadata m{};
            CHECK(zxdec_get_display_metadata(r,&m) == ZXDEC_OK && m.is_signed == 1);
            uint16_t old = 0x5555;
            CHECK(zxdec_volume_read_full(r,&old,1,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(zxdec_volume_read_slice(r,0,0,&old,1,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(zxdec_volume_read_rois(r,rois,3,&old,1,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(zxdec_volume_read_full_typed(r,UINT32_MAX,nullptr,0,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(zxdec_volume_read_slice_typed(r,3,0,ZXDEC_SAMPLE_U16,&old,1,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(zxdec_volume_read_rois_typed(r,nullptr,0,0,&old,1,16) == ZXDEC_ERR_UNSUPPORTED);
            CHECK(old == 0x5555);
            CHECK(zxdec_volume_read_rois_typed(r,rois,4097,i16,&old,2,16) == ZXDEC_ERR_INVALID_ARGUMENT);
            alignas(8) std::array<uint8_t, n+2> out{};
            out.fill(0xa5);
            auto* dst = out.data() + 1;
            CHECK(zxdec_volume_read_full_typed(r,i16,dst,n-1,16) == ZXDEC_ERR_BUFFER_TOO_SMALL);
            CHECK(zxdec_volume_read_slice_typed(r,0,0,i16,dst,15,16) == ZXDEC_ERR_BUFFER_TOO_SMALL);
            CHECK(zxdec_volume_read_rois_typed(r,rois,3,i16,dst,sizeof(batch)-1,16) == ZXDEC_ERR_BUFFER_TOO_SMALL);
            for (auto x : out) CHECK(x == 0xa5);
            CHECK(zxdec_volume_read_full_typed(r,i16,dst,n+1,16) == ZXDEC_OK);
            CHECK(!std::memcmp(dst,expected.data(),n) && out.front()==0xa5 && out.back()==0xa5);
            CHECK(zxdec_volume_read_rois_typed(r,rois,3,i16,dst,n,16) == ZXDEC_OK);
            CHECK(!std::memcmp(dst,batch,sizeof(batch)));
            Voxels v{};
            reader.volume_read_full(v,16);
            CHECK(v == expected);
            reader.volume_read_rois(rois,v,16);
            CHECK(!std::memcmp(v.data(),batch,sizeof(batch)));
            for (unsigned axis = 0; axis < 3; ++axis) {
                const unsigned count = axis == 2 ? 4u : 8u;
                for (unsigned i = 0; i < 16 / count; ++i) {
                    out.fill(0xa5);
                    CHECK(zxdec_volume_read_slice_typed(r,axis,i,i16,dst,n,16) == ZXDEC_OK);
                    reader.volume_read_slice(axis,i,v,16);
                    CHECK(!std::memcmp(dst,v.data(),count*2) && dst[count*2] == 0xa5);
                    for (unsigned j = 0; j < count; ++j) {
                        const auto k = axis == 0 ? 8*i + j : axis == 1 ? (j/4)*8 + i*4 + j%4 : 4*j+i;
                        CHECK(v[j] == expected[k]);
                    }
                }
            }
        }
    }
}

void invalid_brick(const Bytes& bytes) {
    auto reader = zxdec::Reader::open_memory(bytes);
    Voxels v{};
    CHECK(zxdec_volume_read_full_typed(reader.get(),i16,v.data(),sizeof(v),16) == ZXDEC_ERR_CORRUPT);
}

void reject_tags() {
    unsigned rejected = 0;
    Bytes bytes(24);
    put(bytes,0,0x3344585a);
    put(bytes,4,0x00030302);
    for (unsigned prefix : {0u,5u}) {
        if (prefix) bytes.insert(bytes.begin(), {'Z','X','V','3','D'});
        auto reject = [&](uint32_t tag) {
            put(bytes,prefix+20,tag);
            zxdec_reader* r = nullptr;
            CHECK(zxdec_open_memory(bytes.data(),bytes.size(),&r) == ZXDEC_ERR_UNSUPPORTED && !r);
            CHECK(zxdec_open_callbacks(bytes.size(),read_at,&bytes,&r) == ZXDEC_ERR_UNSUPPORTED && !r);
            ++rejected;
        };
        for (uint32_t t = 0; t <= 65535; ++t)
            if (!(t >= 1 && t <= 4) && t != 0x101u) reject(t);
        for (uint32_t t : {0x10000u,0x10001u,0x10101u,0x80000001u,0x80000101u,0xffff0101u,UINT32_MAX}) reject(t);
    }
    CHECK(rejected == 2 * 65538);
}
} // namespace

int main() {
    reject_tags();
    const Bytes constant{0,128,0,0,0}, literal{0,0,0,0,32};
    Voxels all_min{};
    all_min.fill(INT16_MIN);
    check_volume(fixture(constant,{0}),all_min);
    const Bytes raw{0,128,255,127,255,255,0,0,1,0,0,4,0,252,7,0};
    check_volume(fixture(literal,raw),{-32768,32767,-1,0,1,1024,-1024,7,
                                       -32768,32767,-1,0,1,1024,-1024,7});
    // Every context has a single symbol, +1. Each lane stays at the terminal
    // state. Prediction wraps in a five-value domain spanning zero.
    Bytes model{254,255,4,0,0}, coded(30);
    for (int i=0;i<12;++i) model.insert(model.end(),{4,0,0,0,0});
    for (int i=0;i<4;++i) put(coded,4*i,65536);
    check_volume(fixture(model,coded),{-1,0,1,2,0,1,2,-2,-1,0,1,2,0,1,2,-2});
    invalid_brick(fixture({255,127,1,0,0},{0}));
    invalid_brick(fixture({0,128,0,0,1},{0}));
    invalid_brick(fixture({0,128,0,0,0,0},{0}));
    invalid_brick(fixture(constant,{1}));
    invalid_brick(fixture(constant,{0,0}));
    invalid_brick(fixture({1,0,0,0,32},raw));
    invalid_brick(fixture({0,0,1,0,32},raw));
    invalid_brick(fixture({0,0,0,0,32,0},raw));
    invalid_brick(fixture({0,0,0,0,16},raw));
    invalid_brick(fixture(literal,{0}));
    auto bad = fixture(literal,raw);
    bad.back() ^= 1;
    invalid_brick(bad);
    auto reserved = fixture(constant,{0},true);
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_memory(reserved.data(),reserved.size(),&r) == ZXDEC_ERR_CORRUPT && !r);
}
