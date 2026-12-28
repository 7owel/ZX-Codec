// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
using Roi = zxdec_volume_roi;
using Words = std::vector<uint16_t>;
struct Source {
    std::vector<char> data;
    std::map<uint64_t, unsigned> calls;
    size_t bytes = 0;
    uint64_t fail_at = UINT64_MAX;
    void reset() { calls.clear(); bytes = 0; }
    static int read(void* ctx, uint64_t off, void* p, size_t n) {
        auto& src = *static_cast<Source*>(ctx);
        if (off > src.data.size() || n > src.data.size()-off) return 1;
        if (off <= src.fail_at && src.fail_at - off < n) return 1;
        ++src.calls[off];
        src.bytes += n;
        std::memcpy(p, src.data.data()+off, n);
        return 0;
    }
};

int verify(const char* name) {
    Source src;
    std::ifstream f(name, std::ios::binary);
    src.data.assign(std::istreambuf_iterator<char>(f), {});
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(src.data.size(), Source::read, &src, &r) == ZXDEC_OK);
    Words full(16*64*64);
    CHECK(zxdec_volume_read_full(r, full.data(), full.size()*2, 2) == ZXDEC_OK);
    // The two fixtures have the same geometry. The first brick in the
    // B48root fixture predicts from plane 0. Neither reader needs plane 1.
    auto le = [&](size_t off, unsigned n) {
        uint32_t v = 0;
        for (unsigned j=0; j<n; ++j) v |= uint32_t(uint8_t(src.data[off+j])) << (8*j);
        return v;
    };
    const size_t body = le(32,4);
    const size_t root = body + 6 + le(body,2);
    const size_t second = body + le(32+16*8,3);
    const bool predicted = (le(body+6,1) & 16) != 0;
    Words xy(64*64);
    auto slice = [&] { return zxdec_volume_read_slice(r,ZXDEC_AXIS_XY,5,xy.data(),xy.size()*2,4); };
    src.fail_at = second;
    CHECK(slice()==ZXDEC_OK && !std::memcmp(xy.data(),full.data()+5*64*64,xy.size()*2));
    src.fail_at = root;
    CHECK(slice()==(predicted ? ZXDEC_ERR_IO : ZXDEC_OK));
    src.fail_at = UINT64_MAX;
    src.data[root] ^= 1;
    CHECK(slice()==(predicted ? ZXDEC_ERR_CORRUPT : ZXDEC_OK));
    src.data[root] ^= 1;
    CHECK(slice()==ZXDEC_OK);
    const Roi a{1,3,4,2,3,5}, b{10,51,52,3,5,7};
    const std::vector<Roi> varied{a,b,{7,45,47,5,9,13},{0,1,1,1,63,63},
                                 {6,2,3,1,5,7},{15,63,63,1,1,1},{5,46,46,6,11,9}};
    for (unsigned mode = 0; mode < 3; ++mode) {
        const auto input = mode == 0 ? std::vector<Roi>{a} : mode == 1 ? std::vector<Roi>{a,b} : varied;
        std::vector<Roi> batch;
        Words want;
        src.reset();
        for (const auto q : input) {
            Words one(size_t(q.depth)*q.height*q.width);
            CHECK(zxdec_volume_read_rois(r,&q,1,one.data(),one.size()*2,1) == ZXDEC_OK);
            for (unsigned z=0; z<q.depth; ++z)
                for (unsigned y=0; y<q.height; ++y)
                    CHECK(!std::memcmp(&one[(z*q.height+y)*q.width],
                          &full[((z+q.z)*64+y+q.y)*64+q.x], q.width*2));
            want.insert(want.end(),one.begin(),one.end());
        }
        const size_t single = src.bytes, unique = src.calls.size();
        Words expected;
        for (int i=0; i<8; ++i) {
            batch.insert(batch.end(),input.begin(),input.end());
            expected.insert(expected.end(),want.begin(),want.end());
        }
        Words out(expected.size()+1,0xabcd);
        const auto bytes = expected.size()*2;
        src.reset();
        CHECK(zxdec_volume_read_rois(r,batch.data(),batch.size(),out.data(),bytes-1,4)
              == ZXDEC_ERR_BUFFER_TOO_SMALL && src.bytes == 0);
        CHECK(zxdec_volume_read_rois(r,batch.data(),batch.size(),out.data(),bytes,4) == ZXDEC_OK);
        CHECK(!std::memcmp(out.data(),expected.data(),bytes) && out.back()==0xabcd);
        CHECK(src.calls.size() == unique && src.bytes <= single);
        CHECK(5 * src.bytes <= 8 * single); // At least 80% fewer bytes than eight separate repeats.
        for (auto range : src.calls) CHECK(range.second == 1);
        std::printf("%s rois=%zu single_sum=%zu repeated=%zu ranges=%zu verified=%zu\n",
                    name,batch.size(),single,src.bytes,unique,bytes);
        if (mode != 2) CHECK(unique == (mode+1)*2 && src.bytes == single);
        if (mode == 2) {
            src.reset();
            std::atomic<bool> ok{true};
            auto read = [&] {
                Words separate(expected.size());
                if (zxdec_volume_read_rois(r,batch.data(),batch.size(),separate.data(),bytes,3)
                    != ZXDEC_OK || separate != expected) ok = false;
            };
            std::thread other(read);
            read();
            other.join();
            CHECK(ok && src.calls.size()==unique);
            for (auto range : src.calls) CHECK(range.second==2);
        }
    }
    std::vector<Roi> many(4096, {15,63,63,1,1,1});
    Words result(many.size());
    src.reset();
    CHECK(zxdec_volume_read_rois(r,many.data(),many.size(),result.data(),result.size()*2,64)==ZXDEC_OK);
    CHECK(src.calls.size()==2);
    for (auto v : result) CHECK(v==full.back());
    zxdec_close(r);
    return 0;
}
}

int main() {
    CHECK(!verify("sample.zxv3d"));
    CHECK(!verify("sample_b48root.zxv3d"));
    return 0;
}
