// SPDX-License-Identifier: Apache-2.0
#include "hdr_decode.hpp"
#include "hdr_decode_neon.hpp"
#include "zxdec_internal.hpp"
#include "zx_simd_runtime.h"

#define ZSTD_STATIC_LINKING_ONLY
#include "zstd.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <climits>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

#if defined(_M_X64) || defined(__x86_64__) || defined(_M_IX86) || defined(__i386__)
#  include <immintrin.h>
#endif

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

namespace zxdec_hdr {
namespace {

static_assert(std::endian::native == std::endian::little, "ZXF requires a little-endian host");

using Byte = uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;

inline void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

inline void cpu_pause() noexcept {
#if defined(_M_X64) || defined(__x86_64__) || defined(_M_IX86) || defined(__i386__)
    _mm_pause();
#elif defined(__aarch64__) || defined(_M_ARM64)
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
}

template <class T> inline T load_u(const uint8_t* p) noexcept {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}
template <class T> inline void store_u(uint8_t* p, T v) noexcept {
    std::memcpy(p, &v, sizeof(T));
}

template <class T> constexpr T kSign = T(1) << (sizeof(T) * 8 - 1);
template <class T> inline T key_of(T a) noexcept { return (a & kSign<T>) ? T(~a) : T(a ^ kSign<T>); }
template <class T> inline T unkey_of(T a) noexcept { return (a & kSign<T>) ? T(a ^ kSign<T>) : T(~a); }
template <class T> inline T unzig_of(T a) noexcept { return T((a >> 1) ^ (0u - (a & 1))); }

struct Cursor {
    View rest;
    View take(size_t n) {
        require(n <= rest.size(), "Truncated ZXF field");
        auto v = rest.first(n);
        rest = rest.subspan(n);
        return v;
    }
    template <class T> T get() {
        T v{};
        std::memcpy(&v, take(sizeof(v)).data(), sizeof(v));
        return v;
    }
    void end() const { require(rest.empty(), "Trailing ZXF data"); }
};

// Split private namespace prefix and field suffix to keep attribute parser clean.
inline constexpr std::string_view kPrivatePrefix = "__zx_";
inline constexpr std::string_view kAnchorSuffix = "anchor_v1";

struct Attr { std::string type; Bytes bytes; };
using AttrMap = std::map<std::string, Attr>;

void append_bytes(Bytes& dst, const void* p, size_t n) {
    if (n) {
        const auto* b = static_cast<const uint8_t*>(p);
        dst.insert(dst.end(), b, b + n);
    }
}
void append_cstr(Bytes& dst, const std::string& s) {
    append_bytes(dst, s.data(), s.size());
    dst.push_back(0);
}
AttrMap parse_attrs(View bytes) {
    size_t p = 0;
    auto read_name = [&]() {
        const size_t start = p;
        while (p < bytes.size() && bytes[p] && p - start <= 255) ++p;
        require(p < bytes.size() && !bytes[p] && p > start && p - start <= 255, "Invalid EXR attribute name/type");
        std::string v(reinterpret_cast<const char*>(bytes.data() + start), p - start);
        ++p;
        return v;
    };
    AttrMap out;
    while (p < bytes.size()) {
        std::string k = read_name(), t = read_name();
        require(bytes.size() - p >= 4, "Incomplete EXR attribute size");
        const uint32_t n = load_u<uint32_t>(bytes.data() + p);
        p += 4;
        require(n <= 16u * 1024u * 1024u && bytes.size() - p >= n && p + n <= 16u * 1024u * 1024u,
                "Oversized EXR header");
        require(out.emplace(std::move(k), Attr{std::move(t), Bytes(bytes.begin() + p, bytes.begin() + p + n)}).second,
                "Duplicate EXR attribute");
        p += n;
    }
    return out;
}
Bytes serialize_attrs(const AttrMap& attrs) {
    Bytes out;
    for (const auto& [k, v] : attrs) {
        append_cstr(out, k);
        append_cstr(out, v.type);
        const int32_t n = static_cast<int32_t>(v.bytes.size());
        append_bytes(out, &n, 4);
        append_bytes(out, v.bytes.data(), v.bytes.size());
    }
    return out;
}
bool is_anchor_attr(std::string_view name) noexcept {
    return name.starts_with(kPrivatePrefix) && name.substr(kPrivatePrefix.size()) == kAnchorSuffix;
}
void extract_mixed_anchors(Spec& spec) {
    auto attrs = parse_attrs(spec.attrs);
    auto it = std::find_if(attrs.begin(), attrs.end(), [](const auto& kv) { return is_anchor_attr(kv.first); });
    if (it == attrs.end()) return;
    const auto& attr = it->second;
    require(attr.type == "bytes" && attr.bytes.size() == 2 * spec.names.size(), "Invalid ZXF2 anchor attribute");
    spec.anchors.reserve(spec.names.size());
    for (size_t i = 0; i < attr.bytes.size(); i += 2)
        spec.anchors.push_back(uint16_t(attr.bytes[i] | (uint16_t(attr.bytes[i + 1]) << 8)));
    attrs.erase(it);
    spec.attrs = serialize_attrs(attrs);
}

void validate_spec(const Spec& s) {
    require(s.w > 0 && s.h > 0 && s.fw > 0 && s.fh > 0 && s.w <= (1 << 20) && s.h <= (1 << 20),
            "Invalid ZXF image dimensions");
    auto ok_end = [](int start, int width) { return int64_t(start) + width - 1 <= INT_MAX; };
    require(ok_end(s.x, s.w) && ok_end(s.y, s.h) && ok_end(s.fx, s.fw) && ok_end(s.fy, s.fh),
            "ZXF window coordinates overflow");
    require(!s.names.empty() && s.names.size() <= 65535 && s.linear.size() == s.names.size(),
            "Invalid ZXF channel count");
    const uint64_t pixels = uint64_t(s.w) * uint64_t(s.h);
    require(pixels <= (uint64_t(1) << 33) / s.names.size() &&
            pixels <= std::numeric_limits<size_t>::max() / s.names.size() &&
            uint64_t(s.w) * std::min(s.h, kStripeRows) * s.names.size() <= (uint64_t(1) << 28),
            "ZXF image or stripe too large");
    if (!s.types.empty()) {
        require(s.types.size() == s.names.size(), "Invalid ZXF channel types");
        for (uint8_t t : s.types) {
            if (t == 3u) {
                throw zxdec_internal::StatusError(
                    ZXDEC_ERR_UNSUPPORTED,
                    "Unsupported ZXF2 16-bit low-precision float channel type (only UINT, HALF, and FLOAT are supported)");
            }
            require(t <= ZXDEC_HDR_FLOAT, "Invalid ZXF channel types");
        }
    }
    if (!s.anchors.empty()) {
        require(s.anchors.size() == s.names.size(), "Invalid ZXF2 anchor count");
        for (size_t c = 0; c < s.anchors.size(); ++c) {
            const auto a = s.anchors[c];
            require(a == kNoAnchor || (a < s.anchors.size() && a != c && s.anchors[a] == kNoAnchor && s.unit(a) == s.unit(c)),
                    "Invalid ZXF2 depth-1 anchor");
        }
    }
    require(std::all_of(s.linear.begin(), s.linear.end(), [](uint8_t v) { return v <= 1; }), "Invalid pLinear");
    std::set<std::string> distinct;
    for (const auto& n : s.names)
        require(!n.empty() && n.size() <= 255 && n.find('\0') == std::string::npos && distinct.insert(n).second,
                "Invalid or repeated ZXF channel name");
    require(s.attrs.size() <= 16u * 1024u * 1024u, "ZXF ancillary attributes too large");
}

uint64_t mixed_packet_limit(const Spec& spec, int rows, size_t c) noexcept {
    return 4099ull + 2ull * spec.w * rows * spec.unit(c);
}
uint64_t mixed_stripe_limit(const Spec& spec, int rows) noexcept {
    uint64_t limit = 0;
    for (size_t c = 0; c < spec.names.size(); ++c) limit += 4 + mixed_packet_limit(spec, rows, c);
    return limit;
}

template <class State, class Fn>
void parallel_jobs(size_t tasks, uint32_t workers, const Fn& fn) {
    require(workers >= 1u && workers <= 256u, "ZXF worker count must be 1..256");
    const size_t n = std::min<size_t>(workers, tasks);
    if (n <= 1) {
        State state;
        for (size_t i = 0; i < tasks; ++i) fn(i, state);
        return;
    }
    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex lock;
    std::exception_ptr err;
    auto work = [&] {
        try {
            State state;
            while (!failed.load(std::memory_order_relaxed)) {
                const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= tasks) break;
                fn(i, state);
            }
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            std::lock_guard guard(lock);
            if (!err) err = std::current_exception();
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
            for (size_t i = 1; i < n; ++i) pool.threads.emplace_back(work);
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
        work();
    }
    if (err) std::rethrow_exception(err);
}

template <class T>
void inverse_scalar(unsigned mode, const PlaneInput* planes, uint8_t* dst, const uint8_t* root,
                    int w, int h, bool floating, uint32_t* prev_scratch) noexcept {
    auto* prev = reinterpret_cast<T*>(prev_scratch);
    for (int y = 0; y < h; ++y) {
        T carry = 0;
        for (int x = 0; x < w; ++x) {
            const size_t p = size_t(y) * w + x;
            T d = 0;
            for (size_t b = 0; b < sizeof(T); ++b) d |= T(uint32_t(planes[b].at(p)) << (8 * b));
            T v = unzig_of(d);
            if (mode & 1) v = (carry = T(carry + v));
            if (mode & 2) {
                if (y) v = T(v + prev[x]);
                prev[x] = v;
            }
            if (root) {
                const T base = load_u<T>(root + p * sizeof(T));
                v = T(v + (floating ? key_of(base) : base));
            }
            store_u(dst + p * sizeof(T), floating ? unkey_of(v) : v);
        }
    }
}

void inverse_dispatch(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
                      uint8_t* dst, const uint8_t* root, int w, int h, std::vector<uint32_t>& prev_buf) {
    if (mode & 2) prev_buf.resize(size_t(w));
    uint32_t* prev = (mode & 2) ? prev_buf.data() : nullptr;
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx512()) {
        avx512::inverse(width, floating, mode, planes, dst, root, w, h, prev);
        return;
    }
    if (zx_simd_avx2()) {
        avx2::inverse(width, floating, mode, planes, dst, root, w, h, prev);
        return;
    }
#elif defined(ZXDEC_HDR_NEON)
    if (!zx_simd_force_scalar()) {
        neon::inverse(width, floating, mode, planes, dst, root, w, h, prev);
        return;
    }
#endif
    if (width == 2) inverse_scalar<uint16_t>(mode, planes, dst, root, w, h, floating, prev);
    else inverse_scalar<uint32_t>(mode, planes, dst, root, w, h, floating, prev);
}

struct Entropy {
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context{nullptr, ZSTD_freeDCtx};
    Bytes planes;
    Bytes micro;
    std::vector<uint32_t> prev_row;

    ZSTD_DCtx* decoder() {
        if (!context) context.reset(ZSTD_createDCtx());
        require(bool(context), "Cannot allocate Zstandard decoder");
        return context.get();
    }
};

void read_fused(Entropy& entropy, Cursor& in, std::span<uint8_t> planes) {
    auto* ctx = entropy.decoder();
    require(!ZSTD_isError(ZSTD_DCtx_reset(ctx, ZSTD_reset_session_only)) &&
            !ZSTD_isError(ZSTD_DCtx_setParameter(ctx, ZSTD_d_format, ZSTD_f_zstd1_magicless)) &&
            !ZSTD_isError(ZSTD_DCtx_setParameter(ctx, ZSTD_d_windowLogMax, 18)),
            "Cannot initialize magicless Zstd decoder");
    ZSTD_inBuffer source{in.rest.data(), in.rest.size(), 0};
    ZSTD_outBuffer output{planes.data(), planes.size(), 0};
    const auto status = ZSTD_decompressStream(ctx, &output, &source);
    require(!ZSTD_isError(ZSTD_DCtx_reset(ctx, ZSTD_reset_session_and_parameters)),
            "Cannot reset magicless Zstd decoder");
    require(status == 0 && source.pos == source.size && output.pos == output.size,
            "Invalid magicless Zstd packet");
    in.take(source.pos);
}

uint32_t read_varint(Cursor& in) {
    uint32_t n = 0;
    for (int shift = 0; shift <= 28; shift += 7) {
        const auto b = in.get<uint8_t>();
        require(shift < 28 || b < 16, "Invalid rank integer");
        n |= uint32_t(b & 127) << shift;
        if (!(b & 128)) return n;
    }
    throw std::runtime_error("Invalid rank integer");
}

void decode_ids(Cursor& in, uint8_t* dst, size_t n) {
    const auto count = in.get<uint16_t>();
    require(count && count <= 2048, "Invalid ID dictionary size");
    std::vector<uint32_t> dict(count);
    uint32_t last = 0;
    for (int k = 0; k < count; ++k) {
        const auto d = read_varint(in);
        require(!k || (d && d <= UINT32_MAX - last), "Invalid ID dictionary order");
        dict[k] = (last += d);
    }
    uint32_t rank = 0;
    for (size_t i = 0; i < n;) {
        const auto length = read_varint(in);
        rank += unzig_of(read_varint(in));
        require(length && length <= n - i && rank < count, "Invalid ID run");
        const auto value = dict[rank];
        for (size_t j = 0; j < length; ++j) store_u(dst + 4 * (i + j), value);
        i += length;
    }
}

struct DecodeBounds {
    int row_lo = 0;
    int row_hi = 0;
    int col_hi = 0;
};

constexpr size_t kMicroBlockSamples = 1024;

template <class T>
void unpack_micro1024_slice(const uint8_t* src, size_t total_n, size_t start_sample,
                            size_t count, uint8_t* dst_planes) noexcept {
    size_t done = 0;
    while (done < count) {
        const size_t pos = start_sample + done;
        const size_t bstart = (pos / kMicroBlockSamples) * kMicroBlockSamples;
        const size_t cnt = std::min(kMicroBlockSamples, total_n - bstart);
        const size_t boff = pos - bstart;
        const size_t take = std::min(count - done, cnt - boff);
        const uint8_t* blk_src = src + bstart * sizeof(T);
        for (size_t b = 0; b < sizeof(T); ++b) {
            std::memcpy(dst_planes + b * count + done, blk_src + b * cnt + boff, take);
        }
        done += take;
    }
}

template <class T>
void unpack_fused_planes(Entropy& entropy, Cursor& in, uint8_t* dst, const uint8_t* root,
                         int w, int h, bool floating, unsigned m, DecodeBounds bounds) {
    const size_t n = size_t(w) * h;
    require(m <= 3, "Unknown ZXF2 predictor");
    if (floating && m == 0) {
        throw zxdec_internal::StatusError(
            ZXDEC_ERR_UNSUPPORTED,
            "Zero-order floating-point ZXF2 coding is not enabled in public libzxdec");
    }
    require(n <= 65536, "Oversized magicless ZXF2 packet");
    auto& buf = entropy.planes;
    buf.resize(sizeof(T) * n);
    read_fused(entropy, in, buf);
    if ((m & 2) == 0 && (bounds.row_lo > 0 || bounds.row_hi < h || bounds.col_hi < w)) {
        const size_t row_bytes = size_t(w) * sizeof(T);
        for (int y = bounds.row_lo; y < bounds.row_hi; ++y) {
            PlaneInput row_inputs[4]{};
            for (size_t b = 0; b < sizeof(T); ++b) row_inputs[b] = {buf.data() + b * n + size_t(y) * w, 0};
            inverse_dispatch(sizeof(T), floating, m, row_inputs, dst + size_t(y) * row_bytes,
                             root ? root + size_t(y) * row_bytes : nullptr, bounds.col_hi, 1, entropy.prev_row);
        }
        return;
    }
    PlaneInput inputs[4]{};
    for (size_t b = 0; b < sizeof(T); ++b) inputs[b] = {buf.data() + b * n, 0};
    inverse_dispatch(sizeof(T), floating, m, inputs, dst, root, w, bounds.row_hi, entropy.prev_row);
}

template <class T>
void unpack_single_stream(Entropy& entropy, Cursor& in, uint8_t* dst, const uint8_t* root,
                          int w, int h, bool floating, unsigned m, unsigned layout, DecodeBounds bounds) {
    const size_t n = size_t(w) * h;
    const size_t raw_bytes = sizeof(T) * n;
    require(layout <= 2 && m <= 3, "Unknown ZXF2 single-stream layout");
    if (layout == 2) {
        require(!root, "Literal single-stream packet cannot use root anchor");
        const auto src = in.take(raw_bytes);
        const size_t row_bytes = size_t(w) * sizeof(T);
        std::memcpy(dst + size_t(bounds.row_lo) * row_bytes,
                    src.data() + size_t(bounds.row_lo) * row_bytes,
                    size_t(bounds.row_hi - bounds.row_lo) * row_bytes);
        return;
    }
    if (floating && m == 0) {
        throw zxdec_internal::StatusError(
            ZXDEC_ERR_UNSUPPORTED,
            "Zero-order floating-point ZXF2 coding is not enabled in public libzxdec");
    }
    const auto src = in.take(in.rest.size());
    require(!src.empty() && ZSTD_findFrameCompressedSize(src.data(), src.size()) == src.size(),
            "Invalid ZXF2 single-stream Zstd frame");
    auto& buf = entropy.planes;
    if (layout == 1) {
        entropy.micro.resize(raw_bytes);
        require(ZSTD_decompressDCtx(entropy.decoder(), entropy.micro.data(), raw_bytes, src.data(), src.size()) == raw_bytes,
                "Invalid ZXF2 micro-interleaved Zstd payload");
        if ((m & 2) == 0) {
            const size_t row_bytes = size_t(w) * sizeof(T);
            const size_t col_cnt = size_t(bounds.col_hi);
            buf.resize(col_cnt * sizeof(T));
            PlaneInput row_inputs[4]{};
            for (size_t b = 0; b < sizeof(T); ++b) row_inputs[b] = {buf.data() + b * col_cnt, 0};
            for (int y = bounds.row_lo; y < bounds.row_hi; ++y) {
                unpack_micro1024_slice<T>(entropy.micro.data(), n, size_t(y) * w, col_cnt, buf.data());
                inverse_dispatch(sizeof(T), floating, m, row_inputs, dst + size_t(y) * row_bytes,
                                 root ? root + size_t(y) * row_bytes : nullptr, bounds.col_hi, 1, entropy.prev_row);
            }
            return;
        }
        const size_t need_n = size_t(bounds.row_hi) * size_t(w);
        buf.resize(need_n * sizeof(T));
        unpack_micro1024_slice<T>(entropy.micro.data(), n, 0, need_n, buf.data());
        PlaneInput inputs[4]{};
        for (size_t b = 0; b < sizeof(T); ++b) inputs[b] = {buf.data() + b * need_n, 0};
        inverse_dispatch(sizeof(T), floating, m, inputs, dst, root, w, bounds.row_hi, entropy.prev_row);
        return;
    }
    buf.resize(raw_bytes);
    require(ZSTD_decompressDCtx(entropy.decoder(), buf.data(), raw_bytes, src.data(), src.size()) == raw_bytes,
            "Invalid ZXF2 single-stream Zstd payload");
    if ((m & 2) == 0 && (bounds.row_lo > 0 || bounds.row_hi < h || bounds.col_hi < w)) {
        const size_t row_bytes = size_t(w) * sizeof(T);
        for (int y = bounds.row_lo; y < bounds.row_hi; ++y) {
            PlaneInput row_inputs[4]{};
            for (size_t b = 0; b < sizeof(T); ++b) row_inputs[b] = {buf.data() + b * n + size_t(y) * w, 0};
            inverse_dispatch(sizeof(T), floating, m, row_inputs, dst + size_t(y) * row_bytes,
                             root ? root + size_t(y) * row_bytes : nullptr, bounds.col_hi, 1, entropy.prev_row);
        }
        return;
    }
    PlaneInput inputs[4]{};
    for (size_t b = 0; b < sizeof(T); ++b) inputs[b] = {buf.data() + b * n, 0};
    inverse_dispatch(sizeof(T), floating, m, inputs, dst, root, w, bounds.row_hi, entropy.prev_row);
}

template <class T>
void unpack_channel(Entropy& entropy, Cursor& in, uint8_t* dst, int w, int h, uint8_t type,
                    uint16_t anchor, const uint8_t* root, DecodeBounds bounds) {
    const size_t n = size_t(w) * h;
    const bool floating = type != ZXDEC_HDR_UINT;
    const auto kind = in.get<uint8_t>();
    if (kind == 0) {
        const T a = in.get<T>();
        for (int y = bounds.row_lo; y < bounds.row_hi; ++y) {
            uint8_t* row_dst = dst + size_t(y) * size_t(w) * sizeof(T);
            for (int x = 0; x < bounds.col_hi; ++x) store_u(row_dst + sizeof(T) * size_t(x), a);
        }
        return;
    }
    if (kind == 1) {
        throw zxdec_internal::StatusError(
            ZXDEC_ERR_UNSUPPORTED,
            "This file uses a legacy v2.0.x isolated per-plane ZXF2 layout outside the v2.1.0+ unified single-stream "
            "ZXF2 public whitelist; recover all channels bit-exact to OpenEXR offline with ZX-Codec-Exporter (--hdr-format exr)");
    }
    if (kind == 2) {
        require(!floating && sizeof(T) == 4, "ID dictionary on floating channel");
        decode_ids(in, dst, n);
        return;
    }
    if (kind == 3) {
        const auto submode = in.get<uint8_t>();
        const auto ref = in.get<uint16_t>();
        require(root && ref == anchor && submode <= 14, "Invalid ZXF2 anchored packet");
        if (!submode) {
            const size_t row_bytes = size_t(w) * sizeof(T);
            std::memcpy(dst + size_t(bounds.row_lo) * row_bytes,
                        root + size_t(bounds.row_lo) * row_bytes,
                        size_t(bounds.row_hi - bounds.row_lo) * row_bytes);
            return;
        }
        if (submode <= 4) {
            throw zxdec_internal::StatusError(
                ZXDEC_ERR_UNSUPPORTED,
                "This file uses a legacy v2.0.x isolated per-plane anchored ZXF2 layout outside the v2.1.0+ unified "
                "single-stream ZXF2 public whitelist; recover all channels bit-exact to OpenEXR offline with "
                "ZX-Codec-Exporter (--hdr-format exr)");
        }
        if (submode >= 9) {
            const bool micro = submode >= 12;
            const unsigned pred = submode - (micro ? 11u : 8u);
            unpack_single_stream<T>(entropy, in, dst, root, w, h, floating, pred, micro ? 1u : 0u, bounds);
            return;
        }
        unpack_fused_planes<T>(entropy, in, dst, root, w, h, floating, submode - 5u, bounds);
        return;
    }
    if (kind == 4) {
        unpack_fused_planes<T>(entropy, in, dst, nullptr, w, h, floating, in.get<uint8_t>(), bounds);
        return;
    }
    if (kind == 7) {
        const auto flags = in.get<uint8_t>();
        unpack_single_stream<T>(entropy, in, dst, nullptr, w, h, floating, flags & 0x0Fu, flags >> 4, bounds);
        return;
    }
    if (kind == 6) {
        throw zxdec_internal::StatusError(
            ZXDEC_ERR_UNSUPPORTED,
            "Unsupported ZXF2 single-stream 16-bit float channel coding");
    }
    throw std::runtime_error("Invalid ZXF2 channel coding");
}

struct Mapping {
#ifdef _WIN32
    HANDLE file = INVALID_HANDLE_VALUE, map = nullptr;
    const uint8_t* base = nullptr;
    size_t len = 0;
    ~Mapping() {
        if (base) UnmapViewOfFile(base);
        if (map) CloseHandle(map);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
    void open(const std::filesystem::path& path) {
        file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(file != INVALID_HANDLE_VALUE, "Cannot open ZXF file");
        LARGE_INTEGER sz{};
        require(GetFileSizeEx(file, &sz) && sz.QuadPart >= 4, "Empty or truncated ZXF file");
        map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        require(map != nullptr, "Cannot map ZXF file");
        base = static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
        require(base != nullptr, "Cannot view ZXF file");
        len = static_cast<size_t>(sz.QuadPart);
    }
#else
    int fd = -1;
    const uint8_t* base = nullptr;
    size_t len = 0;
    ~Mapping() {
        if (base && base != MAP_FAILED) ::munmap(const_cast<uint8_t*>(base), len);
        if (fd >= 0) ::close(fd);
    }
    void open(const std::filesystem::path& path) {
        fd = ::open(path.c_str(), O_RDONLY);
        require(fd >= 0, "Cannot open ZXF file");
        struct stat st{};
        require(::fstat(fd, &st) == 0 && st.st_size >= 4, "Empty or truncated ZXF file");
        len = static_cast<size_t>(st.st_size);
        void* p = ::mmap(nullptr, len, PROT_READ, MAP_PRIVATE, fd, 0);
        require(p != MAP_FAILED, "Cannot map ZXF file");
        base = static_cast<const uint8_t*>(p);
    }
#endif
};

struct Entry { uint64_t pos; uint32_t size; };

} // namespace

struct HdrReader::Impl {
    // A single worker owns these buffers until its batch returns. Retain only
    // one stripe's packets, one root and one dependent (never a full ROI).
    struct Target {
        uint8_t* dst;
        uint32_t x, top, width, height, dst_stride_px;
        size_t next;
    };
    struct Selection {
        size_t head = SIZE_MAX, child = SIZE_MAX, sibling = SIZE_MAX;
    };
    struct Workspace {
        Entropy entropy;
        Bytes scratch, root_plane, crop_plane;
        std::vector<Entry> packets;
        std::vector<Selection> channels;
        std::vector<Target> targets;
    };

    // Per-reader persistent worker pool (cleanly joined in ~Impl; zero global static threads).
    struct LocalPool {
        std::mutex mtx;
        std::condition_variable work_cv;
        std::condition_variable done_cv;
        std::vector<std::thread> helpers;
        Workspace caller_ws;

        std::atomic<size_t> next{0};
        std::atomic<size_t> active_done{0};
        std::atomic<bool> failed{false};
        std::mutex err_mtx;
        std::exception_ptr err;

        size_t total_tasks = 0;
        size_t active_helpers = 0;
        uint64_t gen = 0;
        bool stop = false;
        void (*trampoline)(void*, size_t, Workspace&) = nullptr;
        void* ctx = nullptr;

        ~LocalPool() noexcept {
            {
                std::lock_guard lk(mtx);
                stop = true;
            }
            work_cv.notify_all();
            for (auto& t : helpers) {
                if (t.joinable()) t.join();
            }
        }

        void run_loop(Workspace& ws) noexcept {
            try {
                while (!failed.load(std::memory_order_relaxed)) {
                    const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                    if (i >= total_tasks) break;
                    trampoline(ctx, i, ws);
                }
            } catch (...) {
                failed.store(true, std::memory_order_relaxed);
                std::lock_guard guard(err_mtx);
                if (!err) err = std::current_exception();
            }
        }

        void ensure_helpers(size_t need) {
            if (helpers.size() >= need) return;
            uint64_t init_gen = 0;
            {
                std::lock_guard lk(mtx);
                init_gen = gen;
            }
            helpers.reserve(need);
            while (helpers.size() < need) {
                const size_t id = helpers.size();
                helpers.emplace_back([this, id, init_gen] {
                    Workspace ws;
                    uint64_t seen = init_gen;
                    for (;;) {
                        size_t round_helpers = 0;
                        {
                            std::unique_lock lk(mtx);
                            work_cv.wait(lk, [&] { return stop || (gen != seen && id < active_helpers); });
                            if (stop) return;
                            seen = gen;
                            round_helpers = active_helpers;
                        }
                        run_loop(ws);
                        if (active_done.fetch_add(1, std::memory_order_acq_rel) + 1 == round_helpers) {
                            std::lock_guard lk(mtx);
                            done_cv.notify_one();
                        }
                    }
                });
            }
        }

        template <class Fn>
        void dispatch(size_t tasks, size_t n_threads, Fn& fn) {
            const size_t need_helpers = n_threads - 1;
            ensure_helpers(need_helpers);
            {
                std::lock_guard lk(mtx);
                total_tasks = tasks;
                active_helpers = need_helpers;
                next.store(0, std::memory_order_relaxed);
                active_done.store(0, std::memory_order_relaxed);
                failed.store(false, std::memory_order_relaxed);
                err = nullptr;
                ctx = &fn;
                trampoline = [](void* p, size_t idx, Workspace& ws) {
                    (*static_cast<Fn*>(p))(idx, ws);
                };
                ++gen;
            }
            work_cv.notify_all();
            run_loop(caller_ws);
            for (int spin = 0; spin < 256; ++spin) {
                if (active_done.load(std::memory_order_acquire) == need_helpers) break;
                cpu_pause();
            }
            if (active_done.load(std::memory_order_acquire) < need_helpers) {
                std::unique_lock lk(mtx);
                done_cv.wait(lk, [&] { return active_done.load(std::memory_order_acquire) == need_helpers; });
            }
            std::exception_ptr thrown = err;
            err = nullptr;
            if (thrown) std::rethrow_exception(thrown);
        }
    };

    std::unique_ptr<Mapping> mapped_file;
    View wire;
    ReadAt read_at;
    mutable std::mutex callback_mutex;
    uint64_t total_size = 0;
    Spec spec;

    // v2 stripe directory (and wire-only lazy cached channel packet table)
    std::vector<Entry> stripes;
    mutable std::unique_ptr<std::once_flag[]> v2_stripe_once;
    mutable std::vector<std::vector<Entry>> v2_stripe_packets;

    // Thread-safe reusable workspace freelist + per-reader persistent LocalPool
    mutable std::mutex ws_mutex;
    mutable std::vector<std::unique_ptr<Workspace>> ws_free;
    mutable std::atomic<bool> pool_busy{false};
    mutable std::unique_ptr<LocalPool> local_pool;

    std::unique_ptr<Workspace> acquire_ws() const {
        std::lock_guard lk(ws_mutex);
        if (!ws_free.empty()) {
            auto ws = std::move(ws_free.back());
            ws_free.pop_back();
            return ws;
        }
        return std::make_unique<Workspace>();
    }
    void release_ws(std::unique_ptr<Workspace> ws) const noexcept {
        if (!ws) return;
        std::lock_guard lk(ws_mutex);
        if (ws_free.size() < 64) ws_free.push_back(std::move(ws));
    }

    struct WsLease {
        const Impl* owner;
        std::unique_ptr<Workspace> ws;
        explicit WsLease(const Impl* o) : owner(o), ws(o->acquire_ws()) {}
        ~WsLease() noexcept { owner->release_ws(std::move(ws)); }
        Workspace& operator*() noexcept { return *ws; }
    };

    template <class Fn>
    void run_tasks(size_t tasks, uint32_t workers, Fn&& fn) const {
        require(workers >= 1u && workers <= 256u, "ZXF worker count must be 1..256");
        if (!tasks) return;
        const size_t n = std::min<size_t>(workers, tasks);
        if (n <= 1) {
            WsLease lease(this);
            for (size_t i = 0; i < tasks; ++i) fn(i, *lease);
            return;
        }
        if (!pool_busy.exchange(true, std::memory_order_acquire)) {
            struct BusyGuard {
                std::atomic<bool>& flag;
                ~BusyGuard() noexcept { flag.store(false, std::memory_order_release); }
            } guard{pool_busy};
            if (!local_pool) local_pool = std::make_unique<LocalPool>();
            local_pool->dispatch(tasks, n, fn);
            return;
        }
        // Concurrent caller on the same HdrReader: fall back cleanly while still reusing workspaces.
        struct PooledState {
            const Impl* owner = nullptr;
            std::unique_ptr<Workspace> ws;
            ~PooledState() noexcept { if (owner && ws) owner->release_ws(std::move(ws)); }
            Workspace& get(const Impl* o) {
                if (!ws) { owner = o; ws = o->acquire_ws(); }
                return *ws;
            }
        };
        parallel_jobs<PooledState>(tasks, workers, [&](size_t idx, PooledState& st) {
            fn(idx, st.get(this));
        });
    }

    void fetch(uint64_t at, std::span<uint8_t> dst) const {
        require(at <= total_size && dst.size() <= total_size - at, "ZXF read out of bounds");
        if (dst.empty()) return;
        if (!wire.empty()) {
            std::memcpy(dst.data(), wire.data() + size_t(at), dst.size());
        } else {
            std::lock_guard lock(callback_mutex);
            read_at(at, dst);
        }
    }

    View slice_or_read(uint64_t at, size_t n, Bytes& scratch) const {
        require(at <= total_size && n <= total_size - at, "ZXF slice out of bounds");
        if (!wire.empty()) return wire.subspan(size_t(at), n);
        scratch.resize(n);
        if (n) fetch(at, scratch);
        return scratch;
    }

    void parse() {
        require(total_size >= 48, "Truncated ZXF header");
        uint64_t pos = 0;
        Bytes scratch;
        auto next = [&](size_t n) -> View {
            require(pos <= total_size && n <= total_size - pos, "Truncated ZXF header");
            const uint64_t at = pos;
            pos += n;
            return slice_or_read(at, n, scratch);
        };
        Cursor head{next(48)};
        const auto sig = head.take(4);
        if (std::memcmp(sig.data(), "ZXF1", 4) == 0) {
            throw zxdec_internal::StatusError(
                ZXDEC_ERR_UNSUPPORTED,
                "Legacy ZXF1 streams are not supported in public libzxdec; "
                "recover bit-exact OpenEXR offline with ZX-Codec Exporter (--hdr-format exr)");
        }
        require(std::memcmp(sig.data(), "ZXF2", 4) == 0 &&
                head.get<uint16_t>() == 2 && head.get<uint16_t>() == kStripeRows,
                "Unsupported ZXF signature or version");
        spec.version = 2;
        for (auto* f : {&spec.w, &spec.h, &spec.x, &spec.y, &spec.fx, &spec.fy, &spec.fw, &spec.fh})
            *f = head.get<int32_t>();
        const auto count = head.get<uint32_t>();
        const auto attrs = head.get<uint32_t>();
        require(count && count <= 65535 && count <= (total_size - pos) / 4 && attrs <= (16u << 20),
                "Invalid ZXF2 header counts");
        for (uint32_t c = 0; c < count; ++c) {
            const auto info = next(3);
            const uint8_t name_len = info[0];
            spec.linear.push_back(info[1]);
            spec.types.push_back(info[2]);
            const auto name = next(name_len);
            require(!name.empty(), "Empty ZXF2 channel name");
            spec.names.emplace_back(reinterpret_cast<const char*>(name.data()), name.size());
        }
        const auto attr = next(attrs);
        spec.attrs.assign(attr.begin(), attr.end());
        extract_mixed_anchors(spec);
        validate_spec(spec);
        const size_t n_stripes = size_t(spec.h + kStripeRows - 1) / kStripeRows;
        Cursor dir{next(12 * n_stripes)};
        uint64_t expected = pos;
        const auto full_limit = mixed_stripe_limit(spec, kStripeRows);
        const auto last_limit = mixed_stripe_limit(spec, spec.h - int(n_stripes - 1) * kStripeRows);
        stripes.reserve(n_stripes);
        for (size_t i = 0; i < n_stripes; ++i) {
            const auto at = dir.get<uint64_t>();
            const auto n = dir.get<uint32_t>();
            const auto limit = (i + 1 == n_stripes) ? last_limit : full_limit;
            require(at == expected && n >= count * 5ull && n <= limit && n <= total_size - expected,
                    "Invalid ZXF2 stripe extent");
            stripes.push_back({at, n});
            expected += n;
        }
        require(expected == total_size, "ZXF2 file length mismatch");
        if (!wire.empty()) {
            v2_stripe_once = std::make_unique<std::once_flag[]>(n_stripes);
            v2_stripe_packets.resize(n_stripes);
        }
    }

    const std::vector<Entry>& resolve_v2_packets(int band, int rows, Workspace& ws) const {
        const size_t num_ch = spec.names.size();
        auto scan = [&](std::vector<Entry>& out) {
            const auto entry = stripes[band];
            uint64_t pos = entry.pos, end = pos + entry.size;
            out.resize(num_ch);
            for (size_t c = 0; c < num_ch; ++c) {
                std::array<uint8_t, 4> hdr_bytes{};
                require(hdr_bytes.size() <= end - pos, "Truncated ZXF2 channel packet");
                fetch(pos, hdr_bytes);
                pos += hdr_bytes.size();
                const auto length = load_u<uint32_t>(hdr_bytes.data());
                require(length && length <= end - pos && length <= mixed_packet_limit(spec, rows, c),
                        "Invalid ZXF2 channel extent");
                out[c] = {pos, length};
                pos += length;
            }
            require(pos == end, "Unexpected bytes in ZXF2 stripe");
        };
        // Only cache on memory/mmap wire readers so callback readers keep exact per-call I/O semantics.
        if (!wire.empty()) {
            std::call_once(v2_stripe_once[size_t(band)], [&] {
                std::vector<Entry> parsed;
                scan(parsed);
                v2_stripe_packets[size_t(band)] = std::move(parsed);
            });
            return v2_stripe_packets[size_t(band)];
        }
        scan(ws.packets);
        return ws.packets;
    }

    void decode_block_channels(int block_w, int rows, Workspace& ws,
                               const std::function<View(size_t)>& get_packet) const {
        const size_t samples = size_t(block_w) * size_t(rows);
        auto& channels = ws.channels;
        auto decode_one = [&](size_t c, Bytes& storage, const uint8_t* root, bool need_full) {
            const size_t head = channels[c].head;
            uint8_t* plane = nullptr;
            int row_lo = rows, row_hi = 0, col_hi = 0;
            for (auto i = head; i != SIZE_MAX; i = ws.targets[i].next) {
                const auto& t = ws.targets[i];
                if (!plane && t.x == 0 && t.top == 0 &&
                    t.width == uint32_t(block_w) && t.height == uint32_t(rows) &&
                    t.dst_stride_px == uint32_t(block_w)) {
                    plane = t.dst;
                }
                row_lo = std::min(row_lo, int(t.top));
                row_hi = std::max(row_hi, int(t.top + t.height));
                col_hi = std::max(col_hi, int(t.x + t.width));
            }
            DecodeBounds bounds = need_full ? DecodeBounds{0, rows, block_w}
                                            : DecodeBounds{row_lo, row_hi, col_hi};
            if (plane) bounds = {0, rows, block_w};
            const auto unit = spec.unit(c);
            if (!plane) {
                storage.resize(samples * unit);
                plane = storage.data();
            }
            View packed = get_packet(c);
            Cursor pkt{packed};
            const auto anchor = spec.anchor(c);
            if (unit == 2) {
                unpack_channel<uint16_t>(ws.entropy, pkt, plane, block_w, rows, spec.type(c), anchor, root, bounds);
            } else {
                unpack_channel<uint32_t>(ws.entropy, pkt, plane, block_w, rows, spec.type(c), anchor, root, bounds);
            }
            pkt.end();
            for (auto i = head; i != SIZE_MAX; i = ws.targets[i].next) {
                const auto& t = ws.targets[i];
                if (t.dst == plane) continue;
                const size_t copy_bytes = size_t(t.width) * unit;
                const size_t dst_stride = size_t(t.dst_stride_px) * unit;
                const size_t src_stride = size_t(block_w) * unit;
                uint8_t* d = t.dst;
                const uint8_t* s = plane + (size_t(t.top) * size_t(block_w) + size_t(t.x)) * unit;
                for (uint32_t row = 0; row < t.height; ++row) {
                    std::memcpy(d, s, copy_bytes);
                    d += dst_stride;
                    s += src_stride;
                }
            }
            return plane;
        };

        for (size_t c = 0; c < channels.size(); ++c) {
            if (spec.anchor(c) != kNoAnchor) continue;
            const auto child = channels[c].child;
            if (channels[c].head == SIZE_MAX && child == SIZE_MAX) continue;
            const auto* root = decode_one(c, ws.root_plane, nullptr, child != SIZE_MAX);
            for (auto i = child; i != SIZE_MAX; i = channels[i].sibling)
                decode_one(i, ws.crop_plane, root, false);
        }
    }

    void decode_v2_stripe(int band, std::span<const PlaneJob* const> jobs, Workspace& ws) const {
        const uint32_t base = uint32_t(band) * kStripeRows;
        const int rows = std::min(kStripeRows, spec.h - int(base));
        auto& channels = ws.channels;
        channels.assign(spec.names.size(), Selection{});
        ws.targets.clear();
        for (const auto* j : jobs) {
            const auto lo = std::max(base, j->y);
            const auto hi = std::min(base + uint32_t(rows), j->y + j->h);
            for (size_t i = 0; i < j->channels.size(); ++i) {
                const auto c = j->channels[i];
                auto& list = channels[c];
                const auto anchor = spec.anchor(c);
                if (list.head == SIZE_MAX && anchor != kNoAnchor) {
                    list.sibling = channels[anchor].child;
                    channels[anchor].child = c;
                }
                auto* dst = j->planes[i] + size_t(lo - j->y) * j->w * spec.unit(c);
                ws.targets.push_back({dst, j->x, lo - base, j->w, hi - lo, j->w, list.head});
                list.head = ws.targets.size() - 1;
            }
        }
        const auto& packets = resolve_v2_packets(band, rows, ws);
        decode_block_channels(spec.w, rows, ws, [&](size_t c) -> View {
            const auto [at, length] = packets[c];
            return slice_or_read(at, length, ws.scratch);
        });
    }

    void validate_job(const PlaneJob& j) const {
        const auto& indices = j.channels;
        const auto x = j.x, y = j.y, w = j.w, h = j.h;
        zxdec_internal::require(w > 0 && h > 0 && x < uint32_t(spec.w) && y < uint32_t(spec.h) &&
                                w <= uint32_t(spec.w) - x && h <= uint32_t(spec.h) - y,
                                ZXDEC_ERR_INVALID_ARGUMENT, "ROI outside ZXF data window");
        zxdec_internal::require(!indices.empty() && indices.size() <= spec.names.size(),
                                ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXF channel selection");
        std::vector<bool> seen(spec.names.size(), false);
        const size_t pixels = zxdec_internal::mul_checked(w, h, "ZXF output pixel count overflow");
        for (size_t i = 0; i < indices.size(); ++i) {
            const uint32_t c = indices[i];
            zxdec_internal::require(c < spec.names.size(), ZXDEC_ERR_NOT_FOUND,
                                    "ZXF channel index out of range");
            zxdec_internal::require(!seen[c], ZXDEC_ERR_INVALID_ARGUMENT,
                                    "Duplicate ZXF channel index");
            seen[c] = true;
            const size_t need_bytes = zxdec_internal::mul_checked(pixels, spec.unit(c), "ZXF output size overflow");
            zxdec_internal::require(j.planes[i] != nullptr, ZXDEC_ERR_INVALID_ARGUMENT,
                                    "Missing ZXF plane buffer");
            zxdec_internal::require(j.plane_bytes[i] >= need_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                                    "ZXF output plane buffer too small");
        }
    }

    void read_single(const PlaneJob& j, uint32_t workers) const {
        validate_job(j);
        const int first = int(j.y) / kStripeRows;
        const int last = int(j.y + j.h - 1) / kStripeRows;
        const PlaneJob* one = &j;
        run_tasks(size_t(last - first + 1), workers, [&](size_t job, Workspace& ws) {
            decode_v2_stripe(first + int(job), {&one, 1}, ws);
        });
    }
};

HdrReader::HdrReader(const std::filesystem::path& path) : impl_(std::make_unique<Impl>()) {
    impl_->mapped_file = std::make_unique<Mapping>();
    impl_->mapped_file->open(path);
    impl_->wire = {impl_->mapped_file->base, impl_->mapped_file->len};
    impl_->total_size = impl_->wire.size();
    impl_->parse();
}

HdrReader::HdrReader(std::span<const uint8_t> memory) : impl_(std::make_unique<Impl>()) {
    impl_->wire = memory;
    impl_->total_size = memory.size();
    impl_->parse();
}

HdrReader::HdrReader(uint64_t length, ReadAt read_at) : impl_(std::make_unique<Impl>()) {
    require(bool(read_at), "Missing ZXF callback reader");
    impl_->total_size = length;
    impl_->read_at = std::move(read_at);
    impl_->parse();
}

HdrReader::~HdrReader() = default;

const Spec& HdrReader::spec() const noexcept { return impl_->spec; }

void HdrReader::read_channels(std::span<const uint32_t> indices,
                              uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              uint8_t* dst, size_t dst_bytes, uint32_t workers) const {
    const auto& s = impl_->spec;
    zxdec_internal::require(w > 0 && h > 0 && x < uint32_t(s.w) && y < uint32_t(s.h) &&
                            w <= uint32_t(s.w) - x && h <= uint32_t(s.h) - y,
                            ZXDEC_ERR_INVALID_ARGUMENT, "ROI outside ZXF data window");
    std::vector<uint32_t> all_idx;
    if (indices.empty()) {
        all_idx.resize(s.names.size());
        for (size_t c = 0; c < s.names.size(); ++c) all_idx[c] = uint32_t(c);
        indices = all_idx;
    }
    zxdec_internal::require(indices.size() <= s.names.size(), ZXDEC_ERR_INVALID_ARGUMENT,
                            "Invalid ZXF channel selection");
    std::vector<uint8_t*> ptrs(indices.size());
    std::vector<size_t> sizes(indices.size());
    std::vector<bool> seen(s.names.size(), false);
    const size_t pixels = zxdec_internal::mul_checked(w, h, "ZXF output pixel count overflow");
    size_t offset = 0;
    for (size_t i = 0; i < indices.size(); ++i) {
        const uint32_t c = indices[i];
        zxdec_internal::require(c < s.names.size(), ZXDEC_ERR_NOT_FOUND, "ZXF channel index out of range");
        zxdec_internal::require(!seen[c], ZXDEC_ERR_INVALID_ARGUMENT, "Duplicate ZXF channel index");
        seen[c] = true;
        const size_t bytes = zxdec_internal::mul_checked(pixels, s.unit(c), "ZXF output size overflow");
        zxdec_internal::require(offset <= dst_bytes && bytes <= dst_bytes - offset,
                                ZXDEC_ERR_BUFFER_TOO_SMALL, "ZXF output buffer too small");
        ptrs[i] = dst + offset;
        sizes[i] = bytes;
        offset += bytes;
    }
    impl_->read_single({this, indices, x, y, w, h, ptrs.data(), sizes.data()}, workers);
}

void HdrReader::read_planes_batch(std::span<const PlaneJob> jobs, uint32_t workers) {
    if (jobs.empty()) return;
    zxdec_internal::require(workers >= 1u && workers <= 256u, ZXDEC_ERR_INVALID_ARGUMENT,
                            "ZXF batch workers must be 1..256");
    if (jobs.size() == 1) {
        const auto& j = jobs[0];
        zxdec_internal::require(j.reader != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing ZXF reader in batch job");
        j.reader->impl_->read_single(j, workers);
        return;
    }

    // Group by identity, then partition the union of touched stripes into
    // contiguous runs. Do not expand tall requests into one job per stripe.
    std::map<const HdrReader*, std::vector<const PlaneJob*>> groups;
    for (const auto& j : jobs) {
        zxdec_internal::require(j.reader != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "Missing ZXF reader in batch job");
        j.reader->impl_->validate_job(j);
        groups[j.reader].push_back(&j);
    }
    struct Run {
        std::span<const PlaneJob* const> items;
        uint32_t first;
        size_t begin;
    };
    std::vector<Run> runs;
    size_t tasks = 0;
    for (auto& [reader, items] : groups) {
        std::sort(items.begin(), items.end(), [](const auto* a, const auto* b) { return a->y < b->y; });
        for (size_t i = 0; i < items.size();) {
            const auto first = items[i]->y / kStripeRows;
            auto last = first;
            const auto start = i;
            do {
                const auto& j = *items[i++];
                last = std::max(last, (j.y + j.h - 1) / kStripeRows);
            } while (i < items.size() && items[i]->y / kStripeRows <= last);
            runs.push_back({{items.data() + start, i - start}, first, tasks});
            const size_t count = last - first + 1;
            require(count <= SIZE_MAX - tasks, "ZXF batch stripe count overflow");
            tasks += count;
        }
    }

    // Task indices increase monotonically within each worker. Sweep just the
    // overlapping jobs, including when this worker skips intervening stripes.
    struct Worker {
        Impl::Workspace ws;
        const Run* run = nullptr;
        size_t next = 0;
        std::vector<const PlaneJob*> active;
    };
    parallel_jobs<Worker>(tasks, workers, [&](size_t idx, Worker& worker) {
        const auto& run = *std::prev(std::upper_bound(runs.begin(), runs.end(), idx,
            [](size_t index, const Run& r) { return index < r.begin; }));
        const auto band = run.first + uint32_t(idx - run.begin);
        const auto base = band * kStripeRows;
        if (worker.run != &run) {
            worker.run = &run;
            worker.next = 0;
            worker.active.clear();
        }
        std::erase_if(worker.active, [base](const auto* j) { return j->y + j->h <= base; });
        while (worker.next < run.items.size() && run.items[worker.next]->y < base + kStripeRows) {
            const auto* j = run.items[worker.next++];
            if (j->y + j->h > base) worker.active.push_back(j);
        }
        run.items.front()->reader->impl_->decode_v2_stripe(int(band), worker.active, worker.ws);
    });
}

} // namespace zxdec_hdr
