// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
using Bytes = std::vector<uint8_t>;
void put(uint8_t* p, uint64_t v, unsigned n = 4) {
    for (unsigned i = 0; i < n; ++i) p[i] = uint8_t(v >> (8 * i));
}

// A complete native stream with distinct stored GBR+A16 planes. The callback
// synthesizes any byte range, including cross-packet reads, without a large file.
struct Clip {
    static constexpr size_t pixels = 512 * 256, raw = pixels * 8, packet = raw + 28;
    static constexpr size_t audio = 48000 * 6;
    Bytes index, tail;
    uint64_t end, total, traffic = 0;
    bool fail = false;
    explicit Clip(uint64_t frames)
        : index(size_t(256 + frames * 32)), tail(128 + audio),
          end(index.size() + frames * packet), total(end + tail.size()) {
        auto* h = index.data();
        std::memcpy(h, "ZXV1INT", 7);
        put(h+8, 256); put(h+12, 32); put(h+16, 512); put(h+20, 256);
        put(h+24, 1); put(h+28, 48000); put(h+32, frames, 8);
        put(h+40, raw, 8); put(h+48, index.size(), 8);
        for (auto tag : {"gbrap16le","pc","bt709","bt709","rgb","unknown","straight"}) {
            std::memcpy(h+56, tag, std::strlen(tag));
            h += 24;
        }
        h = index.data()+224;
        std::memcpy(h, "ZXV1MX1", 7);
        put(h+8, end, 8); put(h+16, tail.size(), 8);
        for (uint64_t i = 0; i < frames; ++i) {
            auto* e = index.data()+256+32*i;
            put(e, index.size()+i*packet, 8); put(e+8, packet, 8);
            put(e+16, 2000*i+i/2-100, 8); put(e+24, 2000+i%2, 8);
        }
        auto* t = tail.data();
        std::memcpy(t, "ZXV1MSTR", 8);
        put(t+8, 64); put(t+16, 1); put(t+64, 128, 8); put(t+72, 48000, 8);
        put(t+88, 48000); put(t+92, 2); put(t+96, 24);
        std::memcpy(t+104, "stereo", 6);
        for (size_t i = 128; i < tail.size(); ++i) tail[i] = uint8_t(i*19+i/256);
    }
    static void frame(uint64_t i, uint8_t* p) {
        for (size_t j = 0; j < 4*pixels; ++j)
            put(p+2*j, j >= 3*pixels && j%3 == 0 ? 0 : (i*91+j*7+j/pixels+1) & 65535, 2);
    }
    static int read(void* user, uint64_t at, void* out, size_t n) {
        auto& c = *static_cast<Clip*>(user);
        if (c.fail || at > c.total || n > c.total-at) return 1;
        c.traffic += n;
        auto* dst = static_cast<uint8_t*>(out);
        while (n) {
            size_t take;
            if (at < c.index.size()) {
                take = std::min(n, c.index.size()-size_t(at));
                std::memcpy(dst, c.index.data()+at, take);
            } else if (at >= c.end) {
                take = n;
                std::memcpy(dst, c.tail.data()+(at-c.end), n);
            } else {
                const auto pos = at - c.index.size();
                const auto offset = size_t(pos % packet);
                take = std::min(n, packet-offset);
                Bytes buf(packet);
                std::memcpy(buf.data(), "ZIF1", 4);
                buf[4] = 4; buf[5] = 16;
                for (unsigned j = 0; j < 4; ++j) put(buf.data()+9+5*j, pixels*2);
                frame(pos/packet, buf.data()+28);
                std::memcpy(dst, buf.data()+offset, take);
            }
            dst += take; at += take; n -= take;
        }
        return 0;
    }
};
}

int main() {
    Clip c(4097);
    zxdec_reader* r = nullptr;
    CHECK(zxdec_open_callbacks(c.total, Clip::read, &c, &r) == ZXDEC_OK);
    CHECK(c.traffic == 16+c.index.size()+128);
    std::printf("stream=%llu open=%llu packet=%zu\n", (unsigned long long)c.total,
                (unsigned long long)c.traffic, Clip::packet);
    zxdec_video_info vi{};
    uint64_t count = 0;
    CHECK(zxdec_video_get_info(r, &vi, &count) == ZXDEC_OK && count == 4097);
    zxdec_video_pcm_info info{};
    CHECK(zxdec_video_get_pcm_info(r, 0, &info) == ZXDEC_OK && info.samples == 48000 && info.bits == 24);
    c.traffic = 0;
    for (unsigned i = 0; i < count; ++i) {
        zxdec_video_time t{};
        CHECK(zxdec_video_get_frame_time(r, i, &t) == ZXDEC_OK);
        CHECK(t.pts == int64_t(i)*2000+i/2-100 && t.duration == 2000+i%2);
    }
    CHECK(c.traffic == 0);
    Bytes ref(Clip::raw), dst(Clip::raw);
    for (unsigned i : {0u,4096u,1823u,2048u,1u,4095u,0u}) {
        Clip::frame(i, ref.data());
        CHECK(zxdec_video_read_frame(r, i, dst.data(), dst.size(), 2) == ZXDEC_OK);
        CHECK(dst == ref && c.traffic == Clip::packet);
        c.traffic = 0;
    }
    zxdec_video_batch* pool = nullptr;
    CHECK(zxdec_video_batch_create(4, &pool) == ZXDEC_OK);
    const zxdec_video_batch_item items[] = {{r,4096},{r,0},{r,3031},{r,4096},{r,7}};
    constexpr size_t stride = Clip::raw+14;
    Bytes batch(5*stride, 0xcc);
    CHECK(zxdec_video_batch_read(pool,items,5,batch.data(),batch.size(),stride-1)
          == ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(zxdec_video_batch_read(pool,items,5,batch.data()+1,batch.size()-1,stride)
          == ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(c.traffic==0 && std::all_of(batch.begin(),batch.end(),[](uint8_t b){return b==0xcc;}));
    CHECK(zxdec_video_batch_read(pool,items,1,batch.data(),batch.size(),stride-1)==ZXDEC_OK);
    CHECK(batch[Clip::raw]==0xcc && c.traffic==Clip::packet);
    c.traffic=0;
    CHECK(zxdec_video_batch_read(pool, items, 5, batch.data(), batch.size(), stride) == ZXDEC_OK);
    CHECK(c.traffic == 5*Clip::packet);
    for (size_t j = 0; j < 5; ++j) {
        Clip::frame(items[j].frame_index, ref.data());
        CHECK(std::memcmp(ref.data(),batch.data()+j*stride,ref.size()) == 0);
        for (size_t k = Clip::raw; k < stride; ++k) CHECK(batch[j*stride+k] == 0xcc);
    }
    zxdec_video_batch_destroy(pool);
    Bytes pcm(37*6);
    for (unsigned first : {0u,47963u,17819u}) {
        c.traffic = 0;
        CHECK(zxdec_video_read_pcm(r, 0, first, 37, pcm.data(), pcm.size()) == ZXDEC_OK);
        CHECK(c.traffic == pcm.size() && !std::memcmp(pcm.data(), c.tail.data()+128+first*6, pcm.size()));
    }
    CHECK(zxdec_video_read_pcm(r, 0, 47964, 37, pcm.data(), pcm.size()) == ZXDEC_ERR_INVALID_ARGUMENT);
    c.fail = true;
    CHECK(zxdec_video_read_frame(r, 0, dst.data(), dst.size(), 1) == ZXDEC_ERR_IO);
    CHECK(zxdec_video_read_pcm(r, 0, 0, 1, pcm.data(), pcm.size()) == ZXDEC_ERR_IO);
    zxdec_close(r);
    c.fail = false;
    put(c.tail.data()+72, 48001, 8);
    CHECK(zxdec_open_callbacks(c.total, Clip::read, &c, &r) == ZXDEC_ERR_CORRUPT && !r);

    Clip large_index(32769);
    CHECK(zxdec_open_callbacks(large_index.total, Clip::read, &large_index, &r) == ZXDEC_OK);
    CHECK(large_index.traffic == 16+256+128);
    CHECK(zxdec_video_read_frame(r, 32768, dst.data(), dst.size(), 1) == ZXDEC_OK);
    Clip::frame(32768, ref.data());
    CHECK(dst == ref && large_index.traffic == 400+32+Clip::packet);
    std::printf("lazy_stream=%llu open=400 index_read=32 timing=4097 random=7 batch=5 pcm=3x222\n",
                (unsigned long long)large_index.total);
    zxdec_close(r);
    return 0;
}
