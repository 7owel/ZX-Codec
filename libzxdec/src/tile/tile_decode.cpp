// SPDX-License-Identifier: Apache-2.0
// Pure compile-time whitelist ZXIL tile decoder for libzxdec (Apache-2.0).
// Supports only modes 0..2, 8..11, and 16 (modes 32..36 and 45 are handled in container_decode.cpp).

#include "tile_whitelist.hpp"
#include "profile.hpp"
#include "common.hpp"
#include "w102_band.hpp"
#include "zstd.h"

namespace zx {
TileScratch::~TileScratch() { ZSTD_freeDCtx(static_cast<ZSTD_DCtx*>(decoder)); }
namespace {

void expand(View packed, Bytes& raw, size_t n, TileScratch& s) {
    if (!s.decoder) s.decoder = ZSTD_createDCtx();
    auto* decoder = static_cast<ZSTD_DCtx*>(s.decoder);
    need(decoder != nullptr && ZSTD_getFrameContentSize(packed.data(), packed.size()) == n,
         "Invalid tile frame length");
    raw.resize(n);
    need(ZSTD_decompressDCtx(decoder, raw.data(), n, packed.data(), packed.size()) == n,
         "Invalid entropy payload");
}

template <class T> using Planes = std::vector<T>;

// Each output vector is a shuffle from three or four planar channel vectors.
template <class T, unsigned C, unsigned K, unsigned J> __m128i shuffled(__m128i values) {
    alignas(16) static constexpr auto mask = [] {
        std::array<Byte, 16> m{};
        for (unsigned j = 0; j < 16; ++j) {
            unsigned elem = (16 * K + j) / sizeof(T);
            m[j] = elem % C == J ? Byte(elem / C * sizeof(T) + j % sizeof(T)) : Byte(0x80);
        }
        return m;
    }();
    return _mm_shuffle_epi8(values, _mm_load_si128(reinterpret_cast<const __m128i*>(mask.data())));
}

template <class T, unsigned C, unsigned K> void emit(Byte* out, const __m128i (&v)[4]) {
    const auto s0 = shuffled<T, C, K, 0>(v[0]);
    const auto s1 = shuffled<T, C, K, 1>(v[1]);
    const auto s2 = shuffled<T, C, K, 2>(v[2]);
    auto word = _mm_or_si128(s0, s1);
    word = _mm_or_si128(word, s2);
    if constexpr (C == 4) {
        const auto s3 = shuffled<T, C, K, 3>(v[3]);
        word = _mm_or_si128(word, s3);
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16 * K), word);
}

template <class T, unsigned C> void interleave(const T* p, size_t n, Byte* out, size_t count) {
    size_t i = 0;
    constexpr unsigned lanes = 16 / sizeof(T);
    for (; i + lanes <= count; i += lanes) {
        __m128i v[4]{};
        for (unsigned c = 0; c < C; ++c)
            v[c] = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + c * n + i));
        if constexpr (sizeof(T) == 1) {
            v[0] = _mm_add_epi8(v[0], v[1]);
            v[2] = _mm_add_epi8(v[2], v[1]);
        } else {
            v[0] = _mm_add_epi16(v[0], v[1]);
            v[2] = _mm_add_epi16(v[2], v[1]);
        }
        Byte* dst = out + i * C * sizeof(T);
        if constexpr (C == 4) {
            // Interleave RG and BA in pairs, then zip the pairs into RGBA.
            // Only baseline unpack instructions are needed, including for alpha zero.
            __m128i rg0, rg1, ba0, ba1;
            if constexpr (sizeof(T) == 1) {
                rg0 = _mm_unpacklo_epi8(v[0], v[1]);
                rg1 = _mm_unpackhi_epi8(v[0], v[1]);
                ba0 = _mm_unpacklo_epi8(v[2], v[3]);
                ba1 = _mm_unpackhi_epi8(v[2], v[3]);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst),      _mm_unpacklo_epi16(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 16), _mm_unpackhi_epi16(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 32), _mm_unpacklo_epi16(rg1, ba1));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 48), _mm_unpackhi_epi16(rg1, ba1));
            } else {
                rg0 = _mm_unpacklo_epi16(v[0], v[1]);
                rg1 = _mm_unpackhi_epi16(v[0], v[1]);
                ba0 = _mm_unpacklo_epi16(v[2], v[3]);
                ba1 = _mm_unpackhi_epi16(v[2], v[3]);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst),      _mm_unpacklo_epi32(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 16), _mm_unpackhi_epi32(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 32), _mm_unpacklo_epi32(rg1, ba1));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 48), _mm_unpackhi_epi32(rg1, ba1));
            }
        } else {
            emit<T, C, 0>(dst, v);
            emit<T, C, 1>(dst, v);
            emit<T, C, 2>(dst, v);
        }
    }
    for (; i < count; ++i) {
        const T green = p[n + i];
        const T rgb[] = {T(p[i] + green), green, T(p[2 * n + i] + green)};
        Byte* dst = out + i * C * sizeof(T);
        std::memcpy(dst, rgb, sizeof(rgb));
        if constexpr (C == 4) std::memcpy(dst + sizeof(rgb), &p[3 * n + i], sizeof(T));
    }
}

template <class T> __m128i add128(__m128i a, __m128i b) {
    if constexpr (sizeof(T) == 1) return _mm_add_epi8(a, b);
    else return _mm_add_epi16(a, b);
}

template <class T>
void restore(View coded, u32 w, u32 h, u32 ch, bool gradient, bool lift,
             const Window& win, TileScratch& scratch) {
    const size_t n = size_t(w) * h;
    const unsigned end = win.x1;
    auto& p = [&]() -> Planes<T>& {
        if constexpr (sizeof(T) == 1) return scratch.rows8;
        else return scratch.rows16;
    }();
    p.resize(size_t(end) * ch);
    std::fill(p.begin(), p.end(), T{});
    auto& small = scratch.small;
    if (lift) small.resize(size_t(win.x1 - win.x0) * ch);
    zxperf::Timer timer;
    for (u32 y = 0; y < win.y1; ++y) {
        // Horizontal and vertical prefix sums commute modulo 2^bits. For
        // rows above the viewport, accumulate the unzigzagged columns and
        // take the horizontal prefix just once, before the first output.
        const bool horizontal = gradient && y >= win.y0;
        for (u32 c = 0; c < ch; ++c) {
            auto* row = p.data() + size_t(c) * end;
            const auto* lo = coded.data() + size_t(c) * n * sizeof(T) + size_t(y) * w;
            const auto* hi = lo + (sizeof(T) == 2 ? n : 0);
            u32 x = 0;
            T carry = 0;
            for (; x + 16 / sizeof(T) <= end; x += 16 / sizeof(T)) {
                __m128i v;
                if constexpr (sizeof(T) == 1) {
                    v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(lo + x));
                    auto bit = _mm_and_si128(v, _mm_set1_epi8(1));
                    v = _mm_xor_si128(_mm_and_si128(_mm_srli_epi16(v, 1), _mm_set1_epi8(127)),
                                      _mm_sub_epi8(_mm_setzero_si128(), bit));
                } else {
                    v = _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(lo + x)),
                                          _mm_loadl_epi64(reinterpret_cast<const __m128i*>(hi + x)));
                    v = _mm_xor_si128(_mm_srli_epi16(v, 1),
                                      _mm_sub_epi16(_mm_setzero_si128(), _mm_and_si128(v, _mm_set1_epi16(1))));
                }
                if (horizontal) {
                    if constexpr (sizeof(T) == 1) v = add128<T>(v, _mm_slli_si128(v, 1));
                    v = add128<T>(v, _mm_slli_si128(v, 2));
                    v = add128<T>(v, _mm_slli_si128(v, 4));
                    v = add128<T>(v, _mm_slli_si128(v, 8));
                    if constexpr (sizeof(T) == 1) {
                        v = add128<T>(v, _mm_set1_epi8(char(carry)));
                        carry = T(_mm_extract_epi16(v, 7) >> 8);
                    } else {
                        v = add128<T>(v, _mm_set1_epi16(short(carry)));
                        carry = T(_mm_extract_epi16(v, 7));
                    }
                }
                _mm_storeu_si128(reinterpret_cast<__m128i*>(row + x),
                                 add128<T>(v, _mm_loadu_si128(reinterpret_cast<const __m128i*>(row + x))));
            }
            for (; x < end; ++x) {
                T z = lo[x];
                if constexpr (sizeof(T) == 2) z |= T(hi[x]) << 8;
                T d = T((z >> 1) ^ T(0 - (z & 1)));
                if (horizontal) {
                    carry = T(carry + d);
                    d = carry;
                }
                row[x] = T(row[x] + d);
            }
            if (gradient && y + 1 == win.y0) {
                for (u32 j = 1; j < end; ++j) row[j] = T(row[j] + row[j - 1]);
            }
        }
        timer.next(zxperf::Predict);
        if (y >= win.y0) {
            auto* dst = win.dst + size_t(y - win.y0) * win.stride;
            Byte* out = lift ? small.data() : dst;
            unsigned width = win.x1 - win.x0;
            if (ch == 1) std::memcpy(out, p.data() + win.x0, size_t(width) * sizeof(T));
            else if (ch == 3) interleave<T, 3>(p.data() + win.x0, end, out, width);
            else interleave<T, 4>(p.data() + win.x0, end, out, width);
            if (lift) {
                size_t j = 0, count = size_t(width) * ch;
                for (; j + 16 <= count; j += 16) {
                    auto v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(small.data() + j));
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 2 * j), _mm_unpacklo_epi8(v, v));
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 2 * j + 16), _mm_unpackhi_epi8(v, v));
                }
                for (; j < count; ++j) dst[2 * j] = dst[2 * j + 1] = small[j];
            }
        }
        timer.next(zxperf::Output);
    }
}

} // namespace

void decode_window(u32 mode, View packed, u32 w, u32 h, u32 ch, u32 typ,
                   const Window& win, TileScratch& scratch) {
    require_whitelisted_mode(mode);
    auto& out = scratch.tile;
    const size_t n = raster_size(w, h, ch, typ);
    const u32 bpp = ch * (typ == ZXIL_U8 ? 1u : 2u);
    if (mode <= 2u) {
        View pixels = packed;
        if (mode == 0u) need(packed.size() == n, "Wrong raw tile size");
        if (mode == 1u) need(packed.size() == bpp, "Wrong constant tile size");
        if (mode == 2u) {
            expand(packed, out, n, scratch);
            pixels = out;
        }
        const size_t line = size_t(win.x1 - win.x0) * bpp;
        for (u32 y = win.y0; y < win.y1; ++y) {
            Byte* dst = win.dst + size_t(y - win.y0) * win.stride;
            if (mode == 1u) {
                std::memcpy(dst, pixels.data(), bpp);
                for (size_t filled = bpp; filled < line; filled *= 2)
                    std::memcpy(dst + filled, dst, std::min(filled, line - filled));
            } else {
                std::memcpy(dst, pixels.data() + (size_t(y) * w + win.x0) * bpp, line);
            }
        }
        return;
    }
    if (mode == 16u) {
        need(typ == ZXIL_U8 && ch == 3u && w <= 512u && h <= 512u, "Invalid ZXI tile layout");
        zxw102::decode_roi(packed, w, h, win.x0, win.y0, win.x1, win.y1, win.dst, win.stride);
        return;
    }
    if (mode < 8u || mode > 11u) {
        throw UnsupportedModeError(zxdec_profile::strict_read_error);
    }
    const bool narrow = mode >= 10u;
    const bool gradient = (mode & 1u) != 0u;
    need(!narrow || typ == ZXIL_U16, "Invalid 8-bit lift");
    need(ch != 1u || !narrow, "Invalid gray tile mode");
    auto& work = scratch.work;
    const size_t count = narrow ? n / 2 : n;
    zxperf::Timer entropy;
    expand(packed, work, count, scratch);
    entropy.next(zxperf::Entropy);
    if (typ == ZXIL_U8 || narrow) restore<Byte>(work, w, h, ch, gradient, narrow, win, scratch);
    else restore<uint16_t>(work, w, h, ch, gradient, false, win, scratch);
}

} // namespace zx
