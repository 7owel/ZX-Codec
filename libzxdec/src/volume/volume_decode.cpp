// SPDX-License-Identifier: Apache-2.0
#include "volume_decode.hpp"
#include "zxdec_internal.hpp"
#include "public_profile.hpp"
#include "zx_simd_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstring>
#include <list>
#include <mutex>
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

inline u32 slice_crc(u64 index, u32 mode, View raw) noexcept {
    Byte prefix[16]{};
    for (unsigned i = 0; i < 8; ++i) prefix[i] = Byte(index >> (8 * i));
    for (unsigned i = 0; i < 4; ++i) prefix[8 + i] = Byte(mode >> (8 * i));
    const u32 sz = u32(raw.size());
    for (unsigned i = 0; i < 4; ++i) prefix[12 + i] = Byte(sz >> (8 * i));
    Crc32 crc;
    crc.add(prefix, sizeof(prefix));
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
    return std::clamp(west + north - nw, std::min(west, north), std::max(west, north));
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
                         u32 w, u32 h, u32 rows, Domain d) {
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
        for (u32 x = 0; x < w; ++x) {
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
                           u32 w, u32 h, u32 rows, Domain d) {
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx2()) {
        decode_plane_avx2(table, payload.data(), payload.size(), dst, root, w, h, rows, d);
        return;
    }
#endif
    decode_plane_scalar(table, payload, dst, root, w, h, rows, d);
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
    u32 kind{}; // strictly 1..4 (B48, B64, B48solo, B48root)
    u32 e{}, nx{}, ny{}, per{}, count{};
    size_t second{}, data{};

    void init(u32 z, u32 y, u32 x, u32 tag) {
        need(z && y && x && z <= 65536u && y <= 65536u && x <= 65536u, "ZXV3D dimensions");
        if (!zxdec_profile::zxv3d_kind_read_allowed(tag)) {
            throw zxdec_internal::StatusError(
                ZXDEC_ERR_UNSUPPORTED,
                "ZXV3D unsupported layout kind (public profiles are kind 1..4)");
        }
        depth = z; height = y; width = x;
        kind = tag;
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
            if (table_lru.size() >= 512u) {
                table_index.erase(table_lru.back().first);
                table_lru.pop_back();
            }
            table_lru.emplace_front(brick_id, built);
            table_index.emplace(brick_id, table_lru.begin());
        }
        return built;
    }

    struct BrickTask {
        u32 brick_id;
        u32 z0, nz;
        u32 y0, ny;
        u32 x0, nx;
        Geometry::Bounds b;
        Bytes owned_body;
        std::array<Byte, 7 * kGroupDepth> owned_l2{};
        View body;
        View l2;
        std::function<void(u32 s, const U16* plane)> emit;
        std::function<void(U16 value)> emit_const;
    };

    void stage_and_run(std::vector<BrickTask>& tasks, uint32_t threads) const {
        for (auto& task : tasks) {
            const auto& entry = directory[task.brick_id];
            const size_t l2_off = g.l2_offset(task.brick_id);
            const size_t l2_len = 7u * size_t(task.b.d);
            if (!mapped.empty()) {
                const View payload = mapped.subspan(static_cast<size_t>(prefix_offset));
                task.l2 = payload.subspan(l2_off, l2_len);
                task.body = payload.subspan(static_cast<size_t>(entry.offset), entry.len);
            } else {
                fetch_payload(l2_off, std::span<Byte>(task.owned_l2.data(), l2_len));
                task.l2 = View(task.owned_l2.data(), l2_len);
                task.owned_body.resize(entry.len);
                fetch_payload(entry.offset, task.owned_body);
                task.body = task.owned_body;
            }
        }

        const bool shared = (g.kind != ZXDEC_VOL_KIND_B48SOLO);
        const bool can_ref = (g.kind == ZXDEC_VOL_KIND_B48ROOT);
        const uint32_t workers = std::clamp<uint32_t>(threads ? threads : 4u, 1u, 64u);

        run_parallel(tasks.size(), workers, [&](size_t idx) {
            const auto& task = tasks[idx];
            const auto b = task.b;
            const u32 id = task.brick_id;

            Cursor body_cur{task.body};
            const u32 meta_len = body_cur.word(2);
            const View meta_view = body_cur.take(meta_len);
            need(body_cur.word(4) == join_crc(id, task.body.first(2u + meta_view.size()), task.l2),
                 "ZXV3D brick model or L2 CRC mismatch");

            std::array<u32, 9> end{};
            end[0] = u32(meta_view.size()) + 6u;
            Cursor hdr{meta_view};
            const u32 lo = hdr.word(2);
            const u32 k = hdr.word(2) + 1u;
            const u32 flags = hdr.word(1);
            const Domain domain{lo, k, flags & 15u};
            const bool root = (flags & 16u) != 0u;
            need(flags < 32u && (!root || (can_ref && b.d > 1u)) &&
                 ((k - 1u) << domain.shift) <= 65535u - lo, "ZXV3D brick domain");
            const View model_bytes = hdr.input;

            for (u32 s = 0; s < b.d; ++s) {
                const u32 e_pos = load_le<u32>(task.l2.data() + 7u * s) & 0xffffffu;
                end[s + 1] = e_pos;
                need(e_pos > end[s] && e_pos <= task.body.size(), "ZXV3D L2 range");
            }
            need(end[b.d] == task.body.size(), "ZXV3D brick extent");

            auto fetch_slice = [&](u32 s) -> View {
                const View v = task.body.subspan(end[s], end[s + 1] - end[s]);
                need(load_le<u32>(task.l2.data() + 7u * s + 3u) == slice_crc(id, s, v), "ZXV3D slice CRC");
                return v;
            };

            if (domain.k == 1u) {
                for (u32 s = 0; s < b.d; ++s) (void)fetch_slice(s);
                task.emit_const(U16(domain.lo));
                return;
            }

            RansTable local_table;
            std::shared_ptr<const RansTable> cached_table;
            const RansTable* table_ptr = &local_table;
            if (shared) {
                cached_table = lookup_or_build_table(id, model_bytes);
                table_ptr = cached_table.get();
            } else {
                need(model_bytes.empty(), "ZXV3D unexpected shared model");
            }

            const u32 rows_needed = task.y0 + task.ny;
            std::array<U16, 4096> anchor{}, tmp{};
            auto decode_layer = [&](u32 s) {
                Cursor cur{fetch_slice(s)};
                if (!shared) read_rans_table(cur, local_table);
                U16* target = (s == 0 && root) ? anchor.data() : tmp.data();
                decode_plane_dispatch(*table_ptr, cur.input, target, (root && s) ? anchor.data() : nullptr,
                                      b.w, b.h, rows_needed, domain);
                if (s >= task.z0 && s < task.z0 + task.nz) task.emit(s, target);
            };
            if (task.z0 && root) decode_layer(0);
            for (u32 s = task.z0; s < task.z0 + task.nz; ++s) decode_layer(s);
        });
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

zxdec_volume_info VolumeReader::info() const noexcept {
    const auto& g = impl_->g;
    return {
        g.depth, g.height, g.width, g.kind,
        kGroupDepth, g.e, g.e, g.count,
        static_cast<uint64_t>(g.data - kHeaderBytes)
    };
}

void VolumeReader::read_rois(std::span<const zxdec_volume_roi> rois, uint16_t* dst,
                             size_t dst_bytes, uint32_t threads) const {
    const auto& g = impl_->g;
    need(!rois.empty() && rois.size() <= 4096u, "ZXV3D ROI count must be 1..4096");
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

    std::vector<Impl::BrickTask> tasks;
    for (size_t qi = 0; qi < rois.size(); ++qi) {
        const auto& q = rois[qi];
        uint16_t* roi_dst = dst + roi_offsets[qi];
        const u32 z_first = q.z / kGroupDepth;
        const u32 z_last = (q.z + q.depth - 1u) / kGroupDepth;
        const u32 y_first = q.y / g.e;
        const u32 y_last = (q.y + q.height - 1u) / g.e;
        const u32 x_first = q.x / g.e;
        const u32 x_last = (q.x + q.width - 1u) / g.e;
        for (u32 gz = z_first; gz <= z_last; ++gz) {
            for (u32 gy = y_first; gy <= y_last; ++gy) {
                for (u32 gx = x_first; gx <= x_last; ++gx) {
                    const u32 id = gz * g.per + gy * g.nx + gx;
                    const auto b = g.bounds(id);
                    const u32 oz0 = std::max(q.z, b.z), oz1 = std::min(q.z + q.depth, b.z + b.d);
                    const u32 oy0 = std::max(q.y, b.y), oy1 = std::min(q.y + q.height, b.y + b.h);
                    const u32 ox0 = std::max(q.x, b.x), ox1 = std::min(q.x + q.width, b.x + b.w);
                    Impl::BrickTask task{};
                    task.brick_id = id;
                    task.z0 = oz0 - b.z; task.nz = oz1 - oz0;
                    task.y0 = oy0 - b.y; task.ny = oy1 - oy0;
                    task.x0 = ox0 - b.x; task.nx = ox1 - ox0;
                    task.b = b;
                    task.emit = [roi_dst, q, b, oy0, oy1, ox0, ox1](u32 s, const U16* plane) {
                        const u32 gz_abs = b.z + s;
                        const size_t z_off = size_t(gz_abs - q.z) * size_t(q.height) * size_t(q.width);
                        for (u32 y_abs = oy0; y_abs < oy1; ++y_abs) {
                            const size_t dst_off = z_off + size_t(y_abs - q.y) * size_t(q.width) + (ox0 - q.x);
                            const size_t src_off = size_t(y_abs - b.y) * size_t(b.w) + (ox0 - b.x);
                            std::memcpy(roi_dst + dst_off, plane + src_off, size_t(ox1 - ox0) * sizeof(U16));
                        }
                    };
                    task.emit_const = [roi_dst, q, oz0, oz1, oy0, oy1, ox0, ox1](U16 val) {
                        for (u32 z_abs = oz0; z_abs < oz1; ++z_abs) {
                            const size_t z_off = size_t(z_abs - q.z) * size_t(q.height) * size_t(q.width);
                            for (u32 y_abs = oy0; y_abs < oy1; ++y_abs) {
                                const size_t dst_off = z_off + size_t(y_abs - q.y) * size_t(q.width) + (ox0 - q.x);
                                std::fill_n(roi_dst + dst_off, ox1 - ox0, val);
                            }
                        }
                    };
                    tasks.push_back(std::move(task));
                }
            }
        }
    }
    impl_->stage_and_run(tasks, threads);
}

void VolumeReader::read_slice(zxdec_volume_axis axis, uint32_t slice_index, uint16_t* dst,
                              size_t dst_bytes, uint32_t threads) const {
    const auto& g = impl_->g;
    zxdec_internal::require(axis <= ZXDEC_AXIS_YZ, ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXV3D slice axis");
    const u32 axis_len = (axis == ZXDEC_AXIS_XY) ? g.depth : ((axis == ZXDEC_AXIS_XZ) ? g.height : g.width);
    zxdec_internal::require(slice_index < axis_len, ZXDEC_ERR_INVALID_ARGUMENT, "ZXV3D slice index out of range");
    const u32 out_w = (axis == ZXDEC_AXIS_YZ) ? g.height : g.width;
    const u32 out_h = (axis == ZXDEC_AXIS_XY) ? g.height : g.depth;
    const size_t required = mul_checked(mul_checked(out_w, out_h), sizeof(uint16_t));
    zxdec_internal::require(dst_bytes >= required, ZXDEC_ERR_BUFFER_TOO_SMALL,
                            "ZXV3D slice output buffer too small");

    std::vector<Impl::BrickTask> tasks;
    if (axis == ZXDEC_AXIS_XY) {
        const u32 j = slice_index / kGroupDepth;
        tasks.reserve(size_t(g.ny) * size_t(g.nx));
        for (u32 r = 0; r < g.ny; ++r) {
            for (u32 t = 0; t < g.nx; ++t) {
                const u32 id = j * g.per + r * g.nx + t;
                const auto b = g.bounds(id);
                Impl::BrickTask task{};
                task.brick_id = id;
                task.z0 = slice_index - b.z; task.nz = 1u;
                task.y0 = 0; task.ny = b.h;
                task.x0 = 0; task.nx = b.w;
                task.b = b;
                task.emit = [dst, out_w, b](u32, const U16* plane) {
                    for (u32 iy = 0; iy < b.h; ++iy)
                        std::memcpy(dst + size_t(b.y + iy) * out_w + b.x, plane + size_t(iy) * b.w, size_t(b.w) * 2u);
                };
                task.emit_const = [dst, out_w, b](U16 val) {
                    for (u32 iy = 0; iy < b.h; ++iy)
                        std::fill_n(dst + size_t(b.y + iy) * out_w + b.x, b.w, val);
                };
                tasks.push_back(std::move(task));
            }
        }
    } else if (axis == ZXDEC_AXIS_XZ) {
        const u32 r = slice_index / g.e;
        const u32 z_groups = (g.depth + kGroupDepth - 1u) / kGroupDepth;
        tasks.reserve(size_t(z_groups) * size_t(g.nx));
        for (u32 j = 0; j < z_groups; ++j) {
            for (u32 t = 0; t < g.nx; ++t) {
                const u32 id = j * g.per + r * g.nx + t;
                const auto b = g.bounds(id);
                const u32 local_y = slice_index - b.y;
                Impl::BrickTask task{};
                task.brick_id = id;
                task.z0 = 0; task.nz = b.d;
                task.y0 = local_y; task.ny = 1u;
                task.x0 = 0; task.nx = b.w;
                task.b = b;
                task.emit = [dst, out_w, b, local_y](u32 s, const U16* plane) {
                    std::memcpy(dst + size_t(b.z + s) * out_w + b.x, plane + size_t(local_y) * b.w, size_t(b.w) * 2u);
                };
                task.emit_const = [dst, out_w, b](U16 val) {
                    for (u32 s = 0; s < b.d; ++s)
                        std::fill_n(dst + size_t(b.z + s) * out_w + b.x, b.w, val);
                };
                tasks.push_back(std::move(task));
            }
        }
    } else {
        const u32 t = slice_index / g.e;
        const u32 z_groups = (g.depth + kGroupDepth - 1u) / kGroupDepth;
        tasks.reserve(size_t(z_groups) * size_t(g.ny));
        for (u32 j = 0; j < z_groups; ++j) {
            for (u32 r = 0; r < g.ny; ++r) {
                const u32 id = j * g.per + r * g.nx + t;
                const auto b = g.bounds(id);
                const u32 local_x = slice_index - b.x;
                Impl::BrickTask task{};
                task.brick_id = id;
                task.z0 = 0; task.nz = b.d;
                task.y0 = 0; task.ny = b.h;
                task.x0 = local_x; task.nx = 1u;
                task.b = b;
                task.emit = [dst, out_w, b, local_x](u32 s, const U16* plane) {
                    const size_t row_off = size_t(b.z + s) * out_w + b.y;
                    for (u32 iy = 0; iy < b.h; ++iy) dst[row_off + iy] = plane[size_t(iy) * b.w + local_x];
                };
                task.emit_const = [dst, out_w, b](U16 val) {
                    for (u32 s = 0; s < b.d; ++s)
                        std::fill_n(dst + size_t(b.z + s) * out_w + b.y, b.h, val);
                };
                tasks.push_back(std::move(task));
            }
        }
    }
    impl_->stage_and_run(tasks, threads);
}

void VolumeReader::read_full(uint16_t* dst, size_t dst_bytes, uint32_t threads) const {
    const auto& g = impl_->g;
    const size_t total_voxels = mul_checked(mul_checked(g.depth, g.height), g.width);
    const size_t required_bytes = mul_checked(total_voxels, sizeof(uint16_t));
    zxdec_internal::require(dst_bytes >= required_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                            "ZXV3D full-volume output buffer too small");
    const zxdec_volume_roi full{0, 0, 0, g.depth, g.height, g.width};
    read_rois(std::span<const zxdec_volume_roi>(&full, 1), dst, dst_bytes, threads);
}

} // namespace zxdec_vol
