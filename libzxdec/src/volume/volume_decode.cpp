// SPDX-License-Identifier: Apache-2.0
#include "volume_decode.hpp"
#include "tile/read_pool.hpp"
#include "zxdec_internal.hpp"
#include "public_profile.hpp"
#include "zx_simd_runtime.h"
#if defined(ZXDEC_VOL_PCLMUL)
#  include "v22_pclmul.hpp"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstring>
#include <list>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <sys/mman.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

namespace zxdec_vol {
namespace {

using Byte = uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;
using u32 = uint32_t;
using u64 = uint64_t;
using U16 = uint16_t;

inline void need(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

inline size_t mul_checked(size_t a, size_t b) {
    need(!a || b <= SIZE_MAX / a, "ZXV3D size overflow");
    return a * b;
}

template <class T>
inline T load_le(const Byte* p) noexcept {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}

inline constexpr auto kCrcTable = [] {
    std::array<std::array<u32, 256>, 8> slices{};
    for (u32 i = 0; i < 256u; ++i) {
        u32 c = i;
        for (unsigned bit = 0; bit < 8; ++bit)
            c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0u);
        slices[0][i] = c;
    }
    for (size_t s = 1; s < 8; ++s) {
        for (u32 i = 0; i < 256u; ++i) {
            const u32 c = slices[s - 1][i];
            slices[s][i] = (c >> 8) ^ slices[0][c & 255u];
        }
    }
    return slices;
}();

struct Crc32 {
    u32 state = 0xffffffffu;
    void add(const void* ptr, size_t n) noexcept {
        const auto* bytes = static_cast<const Byte*>(ptr);
#if defined(ZXDEC_VOL_PCLMUL)
        // Reuse the tile reader's running IEEE CRC before final complement.
        if (n >= 64 && (zx_simd_selected() & ZX_SIMD_PCLMUL)) {
            state = zx_v22_avx2::crc32_pclmul(state, bytes, n);
            return;
        }
#endif
        while (n >= 8) {
            u64 w = load_le<u64>(bytes) ^ state;
            state = kCrcTable[7][w & 255u] ^ kCrcTable[6][(w >> 8) & 255u] ^
                    kCrcTable[5][(w >> 16) & 255u] ^ kCrcTable[4][(w >> 24) & 255u] ^
                    kCrcTable[3][(w >> 32) & 255u] ^ kCrcTable[2][(w >> 40) & 255u] ^
                    kCrcTable[1][(w >> 48) & 255u] ^ kCrcTable[0][(w >> 56) & 255u];
            bytes += 8;
            n -= 8;
        }
        while (n--) state = (state >> 8) ^ kCrcTable[0][(state ^ *bytes++) & 255u];
    }
    u32 value() const noexcept { return ~state; }
};

inline u32 join_crc(u32 id, View frame, View l2) noexcept {
    Crc32 crc;
    Byte le_id[4]{Byte(id), Byte(id >> 8), Byte(id >> 16), Byte(id >> 24)};
    crc.add(le_id, 4);
    crc.add(frame.data(), frame.size());
    crc.add(l2.data(), l2.size());
    return crc.value();
}

inline Crc32 slice_prefix(u64 index, u32 mode, u32 sz) noexcept {
    Byte prefix[16]{};
    for (unsigned i = 0; i < 8; ++i) prefix[i] = Byte(index >> (8 * i));
    for (unsigned i = 0; i < 4; ++i) prefix[8 + i] = Byte(mode >> (8 * i));
    for (unsigned i = 0; i < 4; ++i) prefix[12 + i] = Byte(sz >> (8 * i));
    Crc32 crc;
    crc.add(prefix, sizeof(prefix));
    return crc;
}

inline u32 slice_crc(u64 index, u32 mode, View raw) noexcept {
    auto crc = slice_prefix(index, mode, u32(raw.size()));
    crc.add(raw.data(), raw.size());
    return crc.value();
}

struct Cursor {
    View input;
    View take(size_t n) {
        need(n <= input.size(), "ZXV3D truncated packet");
        const View out = input.first(n);
        input = input.subspan(n);
        return out;
    }
    u32 word(unsigned bytes) {
        const View d = take(bytes);
        u32 v = 0;
        for (unsigned i = 0; i < bytes; ++i) v |= u32(d[i]) << (8 * i);
        return v;
    }
    u32 frequency() {
        const u32 first = word(1);
        if (first < 128u) return first;
        const u32 second = word(1);
        need(second && second < 32u, "ZXV3D invalid frequency");
        return (first & 127u) | (second << 7);
    }
};

inline int med(int west, int north, int nw) noexcept {
    // Keep the bounds and the result as values in the recurrence.
    const int lo = west < north ? west : north;
    const int hi = west < north ? north : west;
    const int p = west + north - nw;
    const int v = p < lo ? lo : p;
    return v > hi ? hi : v;
}

inline u32 ctx_bucket(u32 north, u32 nw, u32 ne) noexcept {
    return std::min(11u, u32(std::bit_width((4u * north + nw + ne) >> 2)));
}

inline u32 bypass_width(u32 s) noexcept {
    return s < 16u ? 0u : 3u + ((s - 16u) >> 1);
}

void read_rans_table(Cursor& p, RansTable& table) {
    table.active = 0;
    for (u32 c = 0; c < kContexts; ++c) {
        u64 mask = p.word(4);
        mask |= u64(p.word(1)) << 32;
        if (mask) table.active |= 1u << c;
        u32 base = 0;
        while (mask) {
            const u32 j = u32(std::countr_zero(mask));
            mask &= mask - 1;
            const u32 f = mask ? p.frequency() : kSlots - base;
            need(f && f <= kSlots - base, "ZXV3D invalid model");
            const u32 tag = (bypass_width(j) << 19) | ((j < 16u ? j : 2u + (j & 1u)) << 23);
            std::fill_n(table.lut.data() + c * kSlots + base, f, base | (f << kPower) | tag);
            base += f;
        }
    }
}

void decode_plane_scalar(const RansTable& table, View payload, U16* dst, const U16* root,
                         u32 w, u32 h, u32 rows, u32 cols, Domain d) {
    Cursor p{payload};
    need(p.input.size() >= 30u, "ZXV3D slice too short");
    std::array<u32, 4> states{};
    for (auto& st : states) {
        st = p.word(4);
        need(st >= kNorm, "ZXV3D initial state");
    }
    const u32 bits = p.word(2);
    const u32 len = (bits + 7u) / 8u;
    need(bits <= 14u * w * h && p.input.size() >= len + 12u && !((p.input.size() - len) & 1u), "ZXV3D bypass");
    const Byte* cursor = p.input.data();
    const Byte* low = cursor + p.input.size() - 12u - len;
    need(load_le<u64>(low + len) == 0 && load_le<u32>(low + len + 8) == 0 &&
         (!(bits & 7u) || !(low[len - 1] >> (bits & 7u))), "ZXV3D padding");

    std::array<int, 64> prev{}, delta{};
    std::array<u32, 66> padded{};
    u32* err = padded.data() + 1;
    u32 pos = 0;

    for (u32 y = 0; y < rows; ++y) {
        u32 enw = 0;
        if (!(w & 3u)) {
            for (u32 x = 0; x < w; x += 4) {
                u32* e = err + x;
                const u32 c0 = ctx_bucket(e[0], enw, e[1]);
                const u32 c1 = ctx_bucket(e[1], e[0], e[2]);
                const u32 c2 = ctx_bucket(e[2], e[1], e[3]);
                const u32 c3 = ctx_bucket(e[3], e[2], e[4]);
                const u32 cmask = (1u << c0) | (1u << c1) | (1u << c2) | (1u << c3);
                need((table.active & cmask) == cmask, "ZXV3D inactive context");
                enw = e[3];
                auto lookup = [&](u32 c, u32 lane) { return table.lut[c * kSlots + (states[lane] & (kSlots - 1u))]; };
                const u32 t0 = lookup(c0, 0), t1 = lookup(c1, 1), t2 = lookup(c2, 2), t3 = lookup(c3, 3);
                auto advance = [&](u32 t, u32 lane) {
                    auto& st = states[lane];
                    st = (st >> kPower) * ((t >> kPower) & 1023u) + (st & (kSlots - 1u)) - (t & (kSlots - 1u));
                    const U16 next = load_le<U16>(cursor);
                    const bool refill = st < kNorm;
                    cursor += refill ? 2u : 0u;
                    st = refill ? ((st << 16) | next) : st;
                };
                advance(t0, 0); advance(t1, 1); advance(t2, 2); advance(t3, 3);
                const u64 tail = load_le<u64>(low + (pos >> 3)) >> (pos & 7u);
                const u32 a = (t0 >> 19) & 15u, b = (t1 >> 19) & 15u, c = (t2 >> 19) & 15u, dn = (t3 >> 19) & 15u;
                pos += a + b + c + dn;
                auto unpack = [&](u32 i, u32 t, u32 bw, u32 skip) {
                    const u32 z = ((t >> 23) << bw) | (u32(tail >> skip) & ((1u << bw) - 1u));
                    delta[x + i] = int(z >> 1) ^ -int(z & 1u);
                    e[i] = (z + 1u) / 2u;
                    return z;
                };
                const u32 z0 = unpack(0, t0, a, 0);
                const u32 z1 = unpack(1, t1, b, a);
                const u32 z2 = unpack(2, t2, c, a + b);
                const u32 z3 = unpack(3, t3, dn, a + b + c);
                need(cursor <= low && pos <= bits && std::max(std::max(z0, z1), std::max(z2, z3)) < d.k, "ZXV3D symbol");
            }
        } else {
            for (u32 x = 0; x < w; ++x) {
                auto& st = states[(y * w + x) & 3u];
                const u32 c = ctx_bucket(err[x], enw, err[x + 1]);
                const u32 at = st & (kSlots - 1u);
                need((table.active & (1u << c)) != 0u, "ZXV3D inactive context");
                const u32 t = table.lut[c * kSlots + at];
                const u32 bw = (t >> 19) & 15u;
                st = (st >> kPower) * ((t >> kPower) & 1023u) + at - (t & (kSlots - 1u));
                if (st < kNorm) {
                    st = (st << 16) | load_le<U16>(cursor);
                    cursor += 2;
                }
                const u32 tail = load_le<u32>(low + (pos >> 3)) >> (pos & 7u);
                pos += bw;
                const u32 z = ((t >> 23) << bw) | (tail & ((1u << bw) - 1u));
                need(cursor <= low && pos <= bits && z < d.k, "ZXV3D symbol");
                delta[x] = int(z >> 1) ^ -int(z & 1u);
                enw = err[x];
                err[x] = (z + 1u) / 2u;
            }
        }
        int nw = prev[0], west = nw;
        for (u32 x = 0; x < cols; ++x) {
            const u32 i = y * w + x;
            const int north = prev[x];
            const int pred = med(west, north, nw);
            const int a = pred + delta[x];
            const int v = a + (int(d.k) & (a >> 31)) - (int(d.k) & ((int(d.k) - 1 - a) >> 31));
            nw = north;
            west = prev[x] = v;
            const int res = root ? d.wrap(v + int((root[i] - d.lo) >> d.shift)) : v;
            dst[i] = U16(d.lo + (u32(res) << d.shift));
        }
    }
    if (rows == h) {
        need(cursor == low && pos == bits, "ZXV3D trailing payload");
        for (u32 st : states) need(st == kNorm, "ZXV3D terminal state");
    }
}

void decode_plane_dispatch(const RansTable& table, View payload, U16* dst, const U16* root,
                           u32 w, u32 h, u32 rows, u32 cols, Domain d) {
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx2()) {
        decode_plane_avx2(table, payload.data(), payload.size(), dst, root, w, h, rows, cols, d);
        return;
    }
#endif
    decode_plane_scalar(table, payload, dst, root, w, h, rows, cols, d);
}

template <class Fn>
void run_parallel(size_t count, uint32_t workers, const Fn& fn) {
    if (!count) return;
    const size_t n = std::min<size_t>(std::max<uint32_t>(1u, workers), count);
    if (n <= 1) {
        for (size_t i = 0; i < count; ++i) fn(i);
        return;
    }
    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex lock;
    std::exception_ptr error;
    auto loop = [&] {
        try {
            while (!failed.load(std::memory_order_relaxed)) {
                const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= count) break;
                fn(i);
            }
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            std::lock_guard guard(lock);
            if (!error) error = std::current_exception();
        }
    };
    {
        struct JoinGuard {
            std::vector<std::thread> threads;
            ~JoinGuard() noexcept {
                for (auto& t : threads) {
                    if (t.joinable()) t.join();
                }
            }
        } pool;
        pool.threads.reserve(n - 1);
        try {
            for (size_t t = 1; t < n; ++t) pool.threads.emplace_back(loop);
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
        loop();
    }
    if (error) std::rethrow_exception(error);
}

struct Mapping {
#ifdef _WIN32
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE map = nullptr;
    const Byte* base = nullptr;
    size_t len = 0;
    ~Mapping() {
        if (base) UnmapViewOfFile(base);
        if (map) CloseHandle(map);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
    void open(const std::filesystem::path& path) {
        file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        need(file != INVALID_HANDLE_VALUE, "Cannot open ZXV3D file");
        LARGE_INTEGER sz{};
        need(GetFileSizeEx(file, &sz) && sz.QuadPart >= kHeaderBytes, "ZXV3D file too short");
        map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        need(map != nullptr, "Cannot map ZXV3D file");
        base = static_cast<const Byte*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
        need(base != nullptr, "Cannot view ZXV3D file");
        len = static_cast<size_t>(sz.QuadPart);
    }
#else
    int fd = -1;
    const Byte* base = nullptr;
    size_t len = 0;
    ~Mapping() {
        if (base && base != MAP_FAILED) ::munmap(const_cast<Byte*>(base), len);
        if (fd >= 0) ::close(fd);
    }
    void open(const std::filesystem::path& path) {
        fd = ::open(path.c_str(), O_RDONLY);
        need(fd >= 0, "Cannot open ZXV3D file");
        struct stat st{};
        need(::fstat(fd, &st) == 0 && st.st_size >= static_cast<off_t>(kHeaderBytes), "ZXV3D file too short");
        len = static_cast<size_t>(st.st_size);
        void* p = ::mmap(nullptr, len, PROT_READ, MAP_PRIVATE, fd, 0);
        need(p != MAP_FAILED, "Cannot map ZXV3D file");
        base = static_cast<const Byte*>(p);
    }
#endif
};

struct Geometry {
    u32 depth{}, height{}, width{};
    u32 kind{}; // layout, independent of sample type
    bool is_signed{};
    u32 e{}, nx{}, ny{}, per{}, count{};
    size_t second{}, data{};

    void init(u32 z, u32 y, u32 x, u32 tag) {
        if (!zxdec_profile::zxv3d_tag_read_allowed(tag))
            throw zxdec_internal::StatusError(ZXDEC_ERR_UNSUPPORTED, "Unsupported ZXV3D sample or layout");
        need(z && y && x && z <= 65536u && y <= 65536u && x <= 65536u, "ZXV3D dimensions");
        depth = z; height = y; width = x;
        is_signed = tag == zxdec_profile::zxv3d_i16_b48;
        kind = tag & 0xffu;
        e = (kind == ZXDEC_VOL_KIND_B64) ? 64u : 48u;
        const u64 voxel_bytes = u64(z) * u64(y) * u64(x) * 2ull;
        need(voxel_bytes <= (64ull << 30), "ZXV3D volume too large");
        nx = (x + e - 1u) / e;
        ny = (y + e - 1u) / e;
        per = nx * ny;
        const size_t n = mul_checked(per, (z + kGroupDepth - 1u) / kGroupDepth);
        need(n <= 16777216u, "ZXV3D directory too large");
        count = u32(n);
        second = kHeaderBytes + n * 16u;
        data = second + 7u * size_t(per) * size_t(z);
    }

    size_t l2_offset(u32 brick_id) const noexcept {
        const u32 base = (brick_id / per) * kGroupDepth;
        const u32 d = std::min(kGroupDepth, depth - base);
        return second + 7u * (size_t(base) * per + size_t(brick_id % per) * d);
    }

    struct Bounds { u32 z, y, x, d, h, w; };
    Bounds bounds(u32 brick_id) const noexcept {
        const u32 z = (brick_id / per) * kGroupDepth;
        const u32 y = ((brick_id % per) / nx) * e;
        const u32 x = (brick_id % nx) * e;
        return {z, y, x, std::min(kGroupDepth, depth - z), std::min(e, height - y), std::min(e, width - x)};
    }
};

} // namespace

struct VolumeReader::Impl {
    std::unique_ptr<Mapping> mapped_file;
    View mapped;
    ReadAt read_at;
    uint64_t length{};
    uint64_t prefix_offset{};
    uint64_t payload_length{};
    Geometry g{};
    u32 header_crc{};

    struct BrickEntry { u64 offset; u32 len; };
    std::vector<BrickEntry> directory;

    static constexpr size_t cache_limit = 512;
    using TableList = std::list<std::pair<u32, std::shared_ptr<const RansTable>>>;
    mutable std::mutex cache_mutex;
    mutable TableList table_lru;
    mutable std::unordered_map<u32, TableList::iterator> table_index;

    void fetch_raw(uint64_t at, std::span<Byte> dst) const {
        need(at <= length && dst.size() <= length - at, "ZXV3D read out of bounds");
        if (dst.empty()) return;
        if (!mapped.empty()) {
            std::memcpy(dst.data(), mapped.data() + static_cast<size_t>(at), dst.size());
        } else {
            read_at(at, dst);
        }
    }

    void fetch_payload(uint64_t at, std::span<Byte> dst) const {
        need(at <= payload_length && dst.size() <= payload_length - at, "ZXV3D payload out of bounds");
        fetch_raw(prefix_offset + at, dst);
    }

    void parse_header_and_index() {
        need(length >= kHeaderBytes, "ZXV3D file too short");
        std::array<Byte, 40> probe{};
        const size_t probe_len = static_cast<size_t>(std::min<uint64_t>(probe.size(), length));
        fetch_raw(0, std::span<Byte>(probe.data(), probe_len));
        if (probe_len >= 5 + kHeaderBytes && std::memcmp(probe.data(), "ZXV3D", 5) == 0) {
            prefix_offset = 5;
        }
        need(length >= prefix_offset + kHeaderBytes, "ZXV3D header truncated");
        const Byte* hdr = probe.data() + prefix_offset;
        need(load_le<u32>(hdr + 0) == kMagic, "ZXV3D signature mismatch");
        need(load_le<u32>(hdr + 4) == kVersion, "ZXV3D unsupported version");

        const u32 sz = load_le<u32>(hdr + 8);
        const u32 sy = load_le<u32>(hdr + 12);
        const u32 sx = load_le<u32>(hdr + 16);
        const u32 tag = load_le<u32>(hdr + 20);
        const u32 cnt = load_le<u32>(hdr + 24);
        header_crc = load_le<u32>(hdr + 28);
        g.init(sz, sy, sx, tag);
        payload_length = length - prefix_offset;
        need(cnt == g.count && g.data <= payload_length, "ZXV3D header geometry mismatch");

        Bytes dir_buf;
        View dir_view;
        View head28_view;
        if (!mapped.empty()) {
            const View payload = mapped.subspan(static_cast<size_t>(prefix_offset));
            head28_view = payload.first(28);
            dir_view = payload.subspan(kHeaderBytes, g.second - kHeaderBytes);
        } else {
            dir_buf.resize(g.second);
            fetch_payload(0, dir_buf);
            head28_view = View(dir_buf).first(28);
            dir_view = View(dir_buf).subspan(kHeaderBytes);
        }
        need(header_crc == join_crc(kMagic, head28_view, dir_view), "ZXV3D index CRC mismatch");

        directory.resize(g.count);
        u64 expected = g.data;
        for (u32 i = 0; i < g.count; ++i) {
            const Byte* e = dir_view.data() + size_t(i) * 16u;
            const u64 off = load_le<u64>(e);
            const u32 len = load_le<u32>(e + 8);
            need(off == expected && len >= 6u && len < 0x1000000u && len <= payload_length - off,
                 "ZXV3D brick directory extent invalid");
            if (g.is_signed) need(load_le<u32>(e + 12) == 0, "ZXV3D reserved directory field");
            directory[i] = {off, len};
            expected += len;
        }
        need(expected == payload_length, "ZXV3D file length mismatch");
    }

    std::shared_ptr<const RansTable> lookup_or_build_table(u32 brick_id, View model_bytes) const {
        {
            std::lock_guard lock(cache_mutex);
            auto it = table_index.find(brick_id);
            if (it != table_index.end()) {
                table_lru.splice(table_lru.begin(), table_lru, it->second);
                return it->second->second;
            }
        }
        auto built = std::make_shared<RansTable>();
        Cursor cur{model_bytes};
        read_rans_table(cur, *built);
        need(cur.input.empty(), "ZXV3D shared model trailing bytes");
        {
            std::lock_guard lock(cache_mutex);
            auto it = table_index.find(brick_id);
            if (it != table_index.end()) {
                table_lru.splice(table_lru.begin(), table_lru, it->second);
                return it->second->second;
            }
            if (table_lru.size() >= cache_limit) {
                table_index.erase(table_lru.back().first);
                table_lru.pop_back();
            }
            table_lru.emplace_front(brick_id, built);
            table_index.emplace(brick_id, table_lru.begin());
        }
        return built;
    }

    // Each job refers to a contiguous run of ROI indices in one shared array.
    struct Job {
        u32 id, count;
        size_t first;
    };

    struct Window {
        u32 id;
        Geometry::Bounds b;
        std::span<const U16> hits;
        u32 layers = 0, rows = 0, cols = 0;
    };

    struct Output {
        std::span<const zxdec_volume_roi> rois;
        std::span<const size_t> offsets;
        Byte* dst;

        Window window(const Geometry& g, Job job, std::span<const U16> indices) const {
            const auto b = g.bounds(job.id);
            Window w{job.id, b, indices.subspan(job.first, job.count)};
            for (const auto qi : w.hits) {
                const auto& q = rois[qi];
                const u32 first = std::max(q.z, b.z) - b.z;
                const u32 last = std::min(q.z + q.depth, b.z + b.d) - b.z;
                w.layers |= (1u << last) - (1u << first);
                // Entropy needs full rows. MED only depends on the prefix
                // ending at the rightmost output, including any root plane.
                w.cols = std::max(w.cols, std::min(q.x + q.width, b.x + b.w) - b.x);
                w.rows = std::max(w.rows, std::min(q.y + q.height, b.y + b.h) - b.y);
            }
            return w;
        }

        // Jobs own disjoint output voxels, even when input rectangles overlap.
        // Destinations may be unaligned. Keep every store byte-addressed.
        void scatter(const Window& w, u32 s, const U16* plane, U16 value = 0) const {
            const auto& b = w.b;
            const u32 z = b.z + s;
            for (const auto qi : w.hits) {
                const auto& q = rois[qi];
                if (z < q.z || z >= q.z + q.depth) continue;
                const u32 left = std::max(q.x, b.x);
                const u32 width = std::min(q.x + q.width, b.x + b.w) - left;
                const u32 bottom = std::min(q.y + q.height, b.y + b.h);
                for (u32 y = std::max(q.y, b.y); y < bottom; ++y) {
                    const size_t row = size_t(z - q.z) * q.height + (y - q.y);
                    Byte* out = dst + (offsets[qi] + row * q.width + (left - q.x)) * sizeof(U16);
                    if (plane) {
                        const auto* in = plane + size_t(y - b.y) * b.w + (left - b.x);
                        std::memcpy(out, in, size_t(width) * sizeof(U16));
                    } else {
                        for (u32 x = 0; x < width; ++x)
                            std::memcpy(out + x * sizeof(value), &value, sizeof(value));
                    }
                }
            }
        }
    };

    struct Packet {
        View l2, model;
        Domain domain;
        bool root, literal;
        std::array<View, kGroupDepth> slices;

        View checked_slice(u32 id, u32 s) const {
            const auto raw = slices[s];
            need(load_le<u32>(l2.data() + 7u * s + 3u) == slice_crc(id, s, raw), "ZXV3D slice CRC");
            return raw;
        }
    };

    // Check the L2 and model CRC together before using
    // the offsets to request individual planes from a callback.
    Packet parse_packet(const Window& w, View l2, View body, std::span<Byte>* storage = nullptr) const {
        const auto& entry = directory[w.id];
        Cursor cur{body};
        const u32 meta_len = cur.word(2);
        Cursor hdr{cur.take(meta_len)};
        need(cur.word(4) == join_crc(w.id, body.first(2u + meta_len), l2),
             "ZXV3D brick model or L2 CRC mismatch");
        const u32 lo = hdr.word(2);
        const u32 k = hdr.word(2) + 1u;
        const u32 flags = hdr.word(1);
        const Domain domain{lo, k, flags & 15u};
        const bool root = (flags & 16u) != 0u;
        const bool literal = g.is_signed && flags == 32u;
        const auto& b = w.b;
        // Preserve the bit pattern for both kernels but check the span in
        // the signed domain before any modular reconstruction.
        const u32 span = g.is_signed ? u32(32767 - int(std::bit_cast<int16_t>(U16(lo)))) : 65535u - lo;
        need(literal || (flags < 32u && (!root || (g.kind == ZXDEC_VOL_KIND_B48ROOT && b.d > 1u)) &&
                         ((k - 1u) << domain.shift) <= span), "ZXV3D brick domain");
        if (literal) need(!lo && k == 1 && hdr.input.empty(), "ZXV3D literal header");
        const bool constant = !literal && k == 1;
        if (constant && g.is_signed) need(!flags && hdr.input.empty(), "ZXV3D signed constant model");

        Packet packet{l2, hdr.input, domain, root, literal, {}};
        u32 begin = 6u + meta_len;
        for (u32 s = 0; s < b.d; ++s) {
            const u32 end = load_le<u32>(l2.data() + 7u * s) & 0xffffffu;
            need(end > begin && end <= entry.len, "ZXV3D L2 range");
            const u32 n = end - begin;
            if (literal) need(n == b.w * b.h * sizeof(U16), "ZXV3D literal plane size");
            if (constant && g.is_signed) need(n == 1, "ZXV3D signed constant plane size");
            if (!storage) {
                packet.slices[s] = body.subspan(begin, n);
            } else if (constant) {
                // Legacy unsigned constant payloads can exceed the entire
                // staging budget. Verify every slice using the same scratch.
                verify_constant(w.id, s, l2, entry.offset + begin, n, *storage);
            } else if ((w.layers & (1u << s)) || (root && s == 0)) {
                packet.slices[s] = stage(*storage, entry.offset + begin, n);
            }
            if (constant && !storage) {
                const auto raw = packet.checked_slice(w.id, s);
                if (g.is_signed) need(!raw[0], "ZXV3D signed constant plane");
            }
            begin = end;
        }
        need(begin == entry.len, "ZXV3D brick extent");
        return packet;
    }

    void decode(const Output& out, const Window& w, const Packet& packet, bool cache) const {
        const auto& b = w.b;
        const auto& domain = packet.domain;
        if (packet.literal) {
            std::array<U16, 48 * 48> plane;
            for (u32 s = 0; s < b.d; ++s) {
                if (!(w.layers & (1u << s))) continue;
                const auto src = packet.checked_slice(w.id, s);
                std::memcpy(plane.data(), src.data(), src.size());
                out.scatter(w, s, plane.data());
            }
            return;
        }
        if (domain.k == 1u) {
            for (u32 s = 0; s < b.d; ++s)
                if (w.layers & (1u << s)) out.scatter(w, s, nullptr, U16(domain.lo));
            return;
        }

        const bool shared = g.kind != ZXDEC_VOL_KIND_B48SOLO;
        RansTable local_table;
        std::shared_ptr<const RansTable> cached_table;
        const RansTable* table = &local_table;
        if (!shared) {
            need(packet.model.empty(), "ZXV3D unexpected shared model");
        } else if (cache) {
            cached_table = lookup_or_build_table(w.id, packet.model);
            table = cached_table.get();
        } else {
            Cursor model{packet.model};
            read_rans_table(model, local_table);
            need(model.input.empty(), "ZXV3D shared model trailing bytes");
        }

        std::array<U16, 4096> anchor{}, tmp{};
        for (u32 s = 0; s < b.d; ++s) {
            const bool requested = (w.layers & (1u << s)) != 0;
            if (!requested && !(packet.root && s == 0)) continue;
            Cursor cur{packet.checked_slice(w.id, s)};
            if (!shared) read_rans_table(cur, local_table);
            U16* target = (s == 0 && packet.root) ? anchor.data() : tmp.data();
            decode_plane_dispatch(*table, cur.input, target, (packet.root && s) ? anchor.data() : nullptr,
                                  b.w, b.h, w.rows, w.cols, domain);
            if (requested) out.scatter(w, s, target);
        }
    }

    static constexpr size_t byte_budget = 8u << 20;

    View stage(std::span<Byte>& storage, u64 at, size_t n) const {
        need(n <= storage.size(), "ZXV3D plane exceeds staging space");
        const auto bytes = storage.first(n);
        fetch_payload(at, bytes);
        storage = storage.subspan(n);
        return bytes;
    }

    void verify_constant(u32 id, u32 s, View l2, u64 at, u32 n, std::span<Byte> scratch) const {
        need(!scratch.empty(), "ZXV3D missing constant payload");
        auto crc = slice_prefix(id, s, n);
        while (n) {
            const auto chunk = scratch.first(std::min<size_t>(n, scratch.size()));
            fetch_payload(at, chunk);
            if (g.is_signed) need(!chunk[0], "ZXV3D signed constant plane");
            crc.add(chunk.data(), chunk.size());
            at += chunk.size();
            n -= u32(chunk.size());
        }
        need(load_le<u32>(l2.data() + 7u * s + 3u) == crc.value(), "ZXV3D slice CRC");
    }

    Packet stage_packet(const Window& w, std::span<Byte>& storage, bool xy) const {
        const auto& entry = directory[w.id];
        const auto l2 = stage(storage, g.l2_offset(w.id), 7u * w.b.d);
        if (!xy && entry.len <= storage.size())
            return parse_packet(w, l2, stage(storage, entry.offset, entry.len));

        // Read only the prefix and model, then fetch the XY plane and any
        // required anchor. The first two bytes are part of the brick CRC.
        const auto header = storage.data();
        const auto prefix = stage(storage, entry.offset, 2);
        const u32 rest = load_le<U16>(prefix.data()) + 4u;
        need(rest <= entry.len - 2u, "ZXV3D truncated brick header");
        stage(storage, entry.offset + 2, rest);
        return parse_packet(w, l2, View(header, 2u + rest), &storage);
    }

    // One task per unique brick. The single-ROI path can derive any brick
    // directly, without a merge queue, a job list or an array of hits.
    void dispatch(const Output& out, u32 workers, bool xy) const {
        const auto rois = out.rois;
        const auto payload = mapped.empty() ? View{} : mapped.subspan(size_t(prefix_offset));
        auto decode_mapped = [&](const Window& w, bool cache) {
            const auto& e = directory[w.id];
            const auto l2 = payload.subspan(g.l2_offset(w.id), 7u * w.b.d);
            const auto body = payload.subspan(size_t(e.offset), e.len);
            decode(out, w, parse_packet(w, l2, body), cache);
        };

        const auto& q0 = rois.front();
        const u32 nx = (q0.x + q0.width - 1) / g.e - q0.x / g.e + 1;
        const u32 ny = (q0.y + q0.height - 1) / g.e - q0.y / g.e + 1;
        const u32 nz = (q0.z + q0.depth - 1) / kGroupDepth - q0.z / kGroupDepth + 1;
        const u32 count = nx * ny * nz;
        auto start = [&](const zxdec_volume_roi& q) {
            return (q.z / kGroupDepth) * g.per + (q.y / g.e) * g.nx + q.x / g.e;
        };
        const u32 base = start(q0);
        auto brick_at = [&](u32 i) {
            if (nx == g.nx && ny == g.ny) return base + i;
            return base + (i / (nx * ny)) * g.per + (i / nx % ny) * g.nx + i % nx;
        };
        if (!mapped.empty() && rois.size() == 1) {
            const U16 hit = 0;
            run_parallel(count, workers, [&](size_t i) {
                const auto w = out.window(g, {brick_at(u32(i)), 1, 0}, {&hit, 1});
                decode_mapped(w, count <= cache_limit);
            });
            return;
        }

        // Callback storage belongs to this call. No worker retains an input
        // view after run() returns. Only the caller invokes read_at.
        constexpr size_t max_batch = 256;
        ReadPool pool;
        std::vector<Job> jobs;
        std::vector<U16> hits;
        size_t bytes = 0;
        auto flush = [&] {
            struct Work { Window window; Packet packet; };
            std::vector<Work> batch;
            batch.reserve(jobs.size());
            std::unique_ptr<Byte[]> buffer(new Byte[bytes]);
            std::span<Byte> storage(buffer.get(), bytes);
            for (const auto& job : jobs) {
                const auto w = out.window(g, job, hits);
                batch.push_back({w, stage_packet(w, storage, xy)});
            }
            const u32 active = std::min(workers, u32(batch.size()));
            auto run = [&](unsigned, size_t i) {
                const auto& item = batch[i];
                decode(out, item.window, item.packet, rois.size() != 1 || count <= cache_limit);
            };
            if (active > 1) {
                pool.run(active, batch.size(), run);
            } else {
                for (size_t i = 0; i < batch.size(); ++i) run(0, i);
            }
            jobs.clear();
            hits.clear();
            bytes = 0;
        };
        auto begin_job = [&](u32 id) {
            if (mapped.empty()) {
                const size_t charge = std::min(byte_budget, size_t(directory[id].len) + 7u * g.bounds(id).d);
                if (jobs.size() == max_batch || charge > byte_budget - bytes) flush();
                bytes += charge;
            }
            jobs.push_back({id, 0, hits.size()});
        };

        if (rois.size() == 1) {
            for (u32 i = 0; i < count; ++i) {
                begin_job(brick_at(i));
                hits.push_back(0);
                jobs.back().count = 1;
            }
        } else {
            // Merge ascending iterators without constructing the Cartesian
            // product. Each job indexes a flat span, including one-hit jobs.
            struct RoiCursor {
                u32 id;
                U16 roi;
                bool operator<(const RoiCursor& rhs) const { return id > rhs.id; }
            };
            std::priority_queue<RoiCursor> queue;
            for (U16 i = 0; i < rois.size(); ++i) queue.push({start(rois[i]), i});
            while (!queue.empty()) {
                const u32 id = queue.top().id;
                const auto b = g.bounds(id);
                begin_job(id);
                do {
                    const auto qi = queue.top().roi;
                    queue.pop();
                    hits.push_back(qi);
                    ++jobs.back().count;
                    const auto& q = rois[qi];
                    if (b.x + b.w < q.x + q.width) {
                        queue.push({id + 1u, qi});
                    } else if (b.y + b.h < q.y + q.height) {
                        queue.push({id - id % g.nx + g.nx + q.x / g.e, qi});
                    } else if (b.z + b.d < q.z + q.depth) {
                        queue.push({id - id % g.per + g.per + (q.y / g.e) * g.nx + q.x / g.e, qi});
                    }
                } while (!queue.empty() && queue.top().id == id);
            }
        }
        if (mapped.empty()) {
            flush();
        } else {
            // A one-pass working set larger than the LRU would just evict
            // itself. Build its models on each worker's stack instead.
            run_parallel(jobs.size(), workers, [&](size_t i) {
                decode_mapped(out.window(g, jobs[i], hits), jobs.size() <= cache_limit);
            });
        }
    }
};

VolumeReader::VolumeReader(const std::filesystem::path& path) : impl_(std::make_unique<Impl>()) {
    impl_->mapped_file = std::make_unique<Mapping>();
    impl_->mapped_file->open(path);
    impl_->mapped = {impl_->mapped_file->base, impl_->mapped_file->len};
    impl_->length = impl_->mapped.size();
    impl_->parse_header_and_index();
}

VolumeReader::VolumeReader(std::span<const uint8_t> memory) : impl_(std::make_unique<Impl>()) {
    impl_->mapped = memory;
    impl_->length = memory.size();
    impl_->parse_header_and_index();
}

VolumeReader::VolumeReader(uint64_t length, ReadAt read_at) : impl_(std::make_unique<Impl>()) {
    need(bool(read_at), "Missing ZXV3D callback reader");
    impl_->length = length;
    impl_->read_at = std::move(read_at);
    impl_->parse_header_and_index();
}

VolumeReader::~VolumeReader() = default;

uint32_t VolumeReader::sample_type() const noexcept {
    return impl_->g.is_signed ? ZXDEC_SAMPLE_I16 : ZXDEC_SAMPLE_U16;
}

zxdec_volume_info VolumeReader::info() const noexcept {
    const auto& g = impl_->g;
    return {
        g.depth, g.height, g.width, g.kind,
        kGroupDepth, g.e, g.e, g.count,
        static_cast<uint64_t>(g.data - kHeaderBytes)
    };
}

void VolumeReader::read_rois(std::span<const zxdec_volume_roi> rois, void* output,
                             size_t dst_bytes, uint32_t threads) const {
    auto* dst = static_cast<Byte*>(output);
    const auto& g = impl_->g;
    zxdec_internal::require(!rois.empty() && rois.size() <= 4096u, ZXDEC_ERR_INVALID_ARGUMENT,
                            "ZXV3D ROI count must be 1..4096");
    size_t total_voxels = 0;
    std::vector<size_t> roi_offsets;
    roi_offsets.reserve(rois.size());
    for (const auto& q : rois) {
        zxdec_internal::require(q.depth && q.height && q.width &&
                                q.z < g.depth && q.depth <= g.depth - q.z &&
                                q.y < g.height && q.height <= g.height - q.y &&
                                q.x < g.width && q.width <= g.width - q.x,
                                ZXDEC_ERR_INVALID_ARGUMENT, "ZXV3D ROI out of volume bounds");
        roi_offsets.push_back(total_voxels);
        const size_t n = mul_checked(mul_checked(q.depth, q.height), q.width);
        zxdec_internal::require(n <= SIZE_MAX - total_voxels, ZXDEC_ERR_INVALID_ARGUMENT,
                                "ZXV3D ROI output overflow");
        total_voxels += n;
    }
    const size_t required_bytes = mul_checked(total_voxels, sizeof(uint16_t));
    zxdec_internal::require(dst_bytes >= required_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                            "ZXV3D ROI output buffer too small");

    const auto& first = rois.front();
    const bool xy = rois.size() == 1 && first.depth == 1 && first.height == g.height &&
                    first.width == g.width && g.depth > 1;
    impl_->dispatch({rois, roi_offsets, dst}, zxdec_internal::resolve_threads(threads), xy);
}

void VolumeReader::read_slice(zxdec_volume_axis axis, uint32_t slice_index, void* output,
                              size_t dst_bytes, uint32_t threads) const {
    const auto& g = impl_->g;
    zxdec_internal::require(axis <= ZXDEC_AXIS_YZ, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXV3D slice axis");
    const u32 axis_len = (axis == ZXDEC_AXIS_XY) ? g.depth : ((axis == ZXDEC_AXIS_XZ) ? g.height : g.width);
    zxdec_internal::require(slice_index < axis_len, ZXDEC_ERR_INVALID_ARGUMENT, "ZXV3D slice index out of range");
    // A unit extent in Z, Y or X gives exactly the packed YX, ZX or ZY
    // layout. Share validation, row stopping, staging and worker lifetime.
    zxdec_volume_roi q{0, 0, 0, g.depth, g.height, g.width};
    if (axis == ZXDEC_AXIS_XY) { q.z = slice_index; q.depth = 1; }
    else if (axis == ZXDEC_AXIS_XZ) { q.y = slice_index; q.height = 1; }
    else { q.x = slice_index; q.width = 1; }
    read_rois({&q, 1}, output, dst_bytes, threads);
}

void VolumeReader::read_full(void* dst, size_t dst_bytes, uint32_t threads) const {
    const auto& g = impl_->g;
    const size_t total_voxels = mul_checked(mul_checked(g.depth, g.height), g.width);
    const size_t required_bytes = mul_checked(total_voxels, sizeof(uint16_t));
    zxdec_internal::require(dst_bytes >= required_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                            "ZXV3D full-volume output buffer too small");
    const zxdec_volume_roi full{0, 0, 0, g.depth, g.height, g.width};
    read_rois(std::span<const zxdec_volume_roi>(&full, 1), dst, dst_bytes, threads);
}

} // namespace zxdec_vol
