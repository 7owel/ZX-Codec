// SPDX-License-Identifier: Apache-2.0
#include "../common/cold_io.hpp"
#include "../common/workers.hpp"
#include "../common/caller_state.hpp"
#include "zxv1_capi_common.hpp"
#include "reader_validation.hpp"
#include "clip_reader.hpp"
#include "decode_scratch.hpp"
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <utility>

using namespace zxv1::clip;
using namespace zxv1::capi_detail;
static_assert(std::endian::native == std::endian::little, "ZXV1 requires a little-endian target");

struct zxv1_reader {
    Reader file;
    using Scratch = zxv1::ReaderDecodeScratch;
    mutable std::mutex scratch_mutex;
    mutable std::unique_ptr<Scratch> idle;
    explicit zxv1_reader(fs::path path) : file(path) {}
};
struct zxv1_frame_pool {
    std::vector<Bytes> slots;
    std::mutex capacity_mutex;
    explicit zxv1_frame_pool(uint32_t n) : slots(n) {}
};

namespace {
zx_state::ErrorBuffer<512, struct VideoErrors> last_error;

void decode(const Metadata& m, std::span<const uint8_t> pkt, void *raw, size_t cap, uint32_t workers,
            const zxv1_reader* owner = nullptr) {
    arg(workers >= 1 && workers <= 32, "plane_workers must be 1 through 32");
    check(cap >= m.frame_bytes, ZXV1_BUFFER_TOO_SMALL, "insufficient pixel capacity");
    check_raw(m, raw);
    std::span output(static_cast<uint8_t*>(raw), static_cast<size_t>(m.frame_bytes));
    if (workers > 1 && pkt.size() >= 256u * 1024u && zx_cold_io::is_memory_cold(pkt.data(), pkt.size())) {
        size_t max_chunk = 8u << 20;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
        if (const uint64_t ov = zx_cold_io::g_test_window_bytes_override.load(std::memory_order_acquire))
            max_chunk = size_t(ov);
#endif
        zx_cold_io::prefetch_range_bounded(pkt.data(), pkt.size(), max_chunk);
    }
    if (!owner || m.bits <= 8 || m.planes.size() != 3 || !m.planes[1].green_difference ||
        pkt.size() < 4 || (std::memcmp(pkt.data(), "ZIF1", 4) && std::memcmp(pkt.data(), "ZIF2", 4)))
        return zxv1::decode_into(pkt, m.planes, m.bits, output, workers);
    std::unique_ptr<zxv1_reader::Scratch> scratch;
    {
        std::lock_guard lock(owner->scratch_mutex);
        scratch = std::move(owner->idle);
    }
    if (!scratch) scratch = std::make_unique<zxv1_reader::Scratch>();
    zxv1::decode_into(pkt, m.planes, m.bits, output, workers, nullptr, true, scratch.get());
    // Cache at most one frame workspace. Overlapping calls own independent
    // buffers; failed calls discard theirs without disturbing other readers.
    std::lock_guard lock(owner->scratch_mutex);
    if (!owner->idle) owner->idle = std::move(scratch);
}
const Reader& reader(const zxv1_reader *r) {
    arg(r, "missing reader"); return r->file;
}
Entry entry(const Reader& r, uint64_t index) {
    arg(index < r.count, "frame index out of range"); return r.entry(index);
}
const master::Track& track(const Reader& r, uint32_t i) {
    arg(i < r.mastering.tracks.size(), "PCM index out of range"); return r.mastering.tracks[i];
}
}

namespace zxv1::capi_detail {
void set_last_error(const char* message) noexcept { last_error.set(message); }
}

#include "batch_reader.hpp"

zxv1_status zxv1::validate_index(const zxv1_reader* value) {
    return protect(ZXV1_BAD_DATA, [&] { reader(value).validate_index(); });
}

extern "C" {
uint32_t zxv1_abi_version(void) { return ZXV1_ABI_VERSION; }
uint32_t zxv1_container_version(void) { return ZXV1_CONTAINER_VERSION; }
const char *zxv1_version_string(void) { return "ZXV1 ZVL2 v1/v2 (C ABI 1)"; }
const char *zxv1_last_error(void) { return last_error.get(); }
const char *zxv1_status_string(zxv1_status s) {
    switch (s) {
    case ZXV1_OK: return "success";
    case ZXV1_INVALID_ARGUMENT: return "invalid argument";
    case ZXV1_BAD_DATA: return "invalid codec or container data";
    case ZXV1_IO_ERROR: return "file I/O failed";
    case ZXV1_OUT_OF_MEMORY: return "out of memory";
    case ZXV1_INVALID_STATE: return "invalid handle state";
    case ZXV1_BUFFER_TOO_SMALL: return "buffer too small";
    case ZXV1_INTERNAL_ERROR: return "internal error";
    case ZXV1_UNSUPPORTED: return "unsupported video codec layout";
    default: return "unknown status";
    }
}
zxv1_status zxv1_frame_size(const zxv1_video *v, size_t *size) {
    return protect(ZXV1_INVALID_ARGUMENT, [&] {
        arg(size, "missing byte count output"); *size = static_cast<size_t>(layout(v).frame_bytes);
    });
}
zxv1_status zxv1_decode_frame(const zxv1_video *v, const void *p, size_t n,
                              void *raw, size_t cap, uint32_t workers) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(p && n, "missing frame payload");
        decode(layout(v), {static_cast<const uint8_t*>(p), n}, raw, cap, workers);
    });
}
zxv1_status zxv1_reader_open(const char *p, zxv1_reader **out) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(out, "missing reader output"); *out = nullptr;
        *out = new zxv1_reader(utf8_path(p));
    });
}
void zxv1_reader_close(zxv1_reader *r) { delete r; }
zxv1_status zxv1_reader_info(const zxv1_reader *r, zxv1_video *v, uint64_t *count) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(v && count, "missing video or frame count output"); const auto& f = reader(r);
        *v = {}; v->width = f.meta.width; v->height = f.meta.height;
        v->time_num = f.meta.time_num; v->time_den = f.meta.time_den;
        for (size_t i = 0; i < tag_members.size(); ++i) copy_string(v->*tag_members[i], f.meta.tags[i]);
        *count = f.count;
    });
}
zxv1_status zxv1_reader_time(const zxv1_reader *r, uint64_t i, zxv1_time *out) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(out, "missing timing output"); auto t = entry(reader(r), i).time; *out = {t.pts, t.duration};
    });
}
zxv1_status zxv1_reader_decode(const zxv1_reader *r, uint64_t i, void *raw, size_t cap, uint32_t workers) {
    return protect(ZXV1_BAD_DATA, [&] {
        auto& f = reader(r); decode(f.meta, f.packet(entry(f, i)), raw, cap, workers, r);
    });
}
// Private, statically linked player entry. Report the payload of the very frame decoded.
extern "C" zxv1_status zxv1_player_packet_bytes(const zxv1_reader *r, uint64_t i, uint64_t *bytes) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(bytes, "missing packet length");
        *bytes = entry(reader(r), i).size;
    });
}
extern "C" zxv1_status zxv1_player_decode(const zxv1_reader *r, uint64_t i, void *raw,
                                           size_t cap, uint32_t workers, unsigned *kind) {
    return protect(ZXV1_BAD_DATA, [&] {
        auto& f=reader(r);
        const auto packet=f.packet(entry(f,i));
        decode(f.meta,packet,raw,cap,workers,r);
        if(kind){
            if(!std::memcmp(packet.data(),"ZVL2",4)) *kind=4;
            else if(!std::memcmp(packet.data(),"ZVL1",4)) *kind=3;
            else if(!std::memcmp(packet.data(),"ZIF3",4)) *kind=2;
            else if(!std::memcmp(packet.data(),"ZIF2",4)) *kind=1;
            else *kind=0;
        }
    });
}
zxv1_status zxv1_reader_master(const zxv1_reader *r, zxv1_timecode *tc, char *reel, uint32_t *count) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(tc && reel && count, "missing mastering output"); const auto& m = reader(r).mastering;
        *tc = {m.tc.rate_num, m.tc.rate_den, m.tc.start_frame, m.tc.drop};
        std::memcpy(reel, m.reel.c_str(), m.reel.size() + 1); *count = static_cast<uint32_t>(m.tracks.size());
    });
}
zxv1_status zxv1_reader_pcm_info(const zxv1_reader *r, uint32_t i, zxv1_pcm *out) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(out, "missing PCM output"); const auto& t = track(reader(r), i);
        *out = {}; out->rate = t.rate; out->channels = t.channels; out->bits = t.bits;
        out->start_sample = t.start_sample; out->samples = t.samples; copy_string(out->layout, t.layout);
    });
}
zxv1_status zxv1_reader_pcm_read(const zxv1_reader *r, uint32_t i, uint64_t first, uint64_t n,
                                 void *out, size_t cap) {
    return protect(ZXV1_BAD_DATA, [&] {
        auto& f = reader(r); auto& t = track(f, i);
        arg(first <= t.samples && n <= t.samples - first, "PCM sample range out of bounds");
        const auto block = t.block_bytes();
        check(n * block <= cap, ZXV1_BUFFER_TOO_SMALL, "insufficient PCM output capacity");
        if (n) { arg(out, "missing PCM output"); f.read_pcm(i, size_t(first * block), {static_cast<uint8_t*>(out), size_t(n * block)}); }
    });
}
zxv1_status zxv1_pool_create(uint32_t n, zxv1_frame_pool **out) {
    return protect(ZXV1_INVALID_ARGUMENT, [&] {
        arg(out, "missing pool output"); *out = nullptr;
        arg(n > 0 && n <= 256, "frame pool requires 1 to 256 slots"); *out = new zxv1_frame_pool(n);
    });
}
zxv1_status zxv1_pool_decode(zxv1_frame_pool *p, uint32_t slot, const zxv1_reader *r, uint64_t i,
                             uint32_t workers, const uint8_t **raw, size_t *size) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(raw && size, "missing pool outputs"); *raw = nullptr; *size = 0;
        arg(p && slot < p->slots.size(), "pool slot out of bounds");
        auto& f = reader(r); auto pkt = f.packet(entry(f, i)); auto& buffer = p->slots[slot];
        if (buffer.size() != f.meta.frame_bytes) {
            // Different caller-owned slots can grow concurrently. Account for
            // their capacities under one lock, then decode without holding it.
            std::lock_guard lock(p->capacity_mutex);
            if (buffer.capacity() < f.meta.frame_bytes) {
                uint64_t reserved = 0;
                for (const auto& cached : p->slots) reserved += cached.capacity();
                const auto budget = zx_hw::memory_profile().budget_bytes;
                check(reserved <= budget && f.meta.frame_bytes <= budget - reserved, ZXV1_OUT_OF_MEMORY,
                      "Video pool exceeds available memory budget");
            }
            buffer.resize(static_cast<size_t>(f.meta.frame_bytes));
        }
        decode(f.meta, pkt, buffer.data(), buffer.size(), workers, r); *raw = buffer.data(); *size = buffer.size();
    });
}
void zxv1_pool_free(zxv1_frame_pool *p) { delete p; }

zxv1_status zxv1_batch_create(uint32_t n, zxv1_batch **out) {
    return protect(ZXV1_INTERNAL_ERROR, [&] {
        arg(out, "missing batch output"); *out = nullptr;
        arg(n >= 1 && n <= 32, "batch workers must be 1 through 32");
        auto batch = std::make_unique<zxv1_batch>();
        batch->start(zx::workers_or_auto(n));
        *out = batch.release();
    });
}
zxv1_status zxv1_read_frames_batch(zxv1_batch *batch, const zxv1_batch_item *items,
                                    size_t count, void *raw, size_t capacity, size_t frame_stride) {
    return protect(ZXV1_BAD_DATA, [&] {
        arg(batch, "missing batch");
        batch->read(items, count, raw, capacity, frame_stride);
    });
}
void zxv1_batch_free(zxv1_batch *batch) { delete batch; }
}

