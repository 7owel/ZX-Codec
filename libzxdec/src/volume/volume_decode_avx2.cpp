// SPDX-License-Identifier: Apache-2.0
#include "volume_decode.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <immintrin.h>
#include <stdexcept>

namespace zxdec_vol {
namespace {

inline void need(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

template <class T>
inline T load_le(const uint8_t* p) noexcept {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}

inline int med(int west, int north, int nw) noexcept {
    // Keep the bounds and the result as values in the recurrence.
    const int lo = west < north ? west : north;
    const int hi = west < north ? north : west;
    const int p = west + north - nw;
    const int v = p < lo ? lo : p;
    return v > hi ? hi : v;
}

inline uint32_t ctx_bucket(uint32_t north, uint32_t nw, uint32_t ne) noexcept {
    return std::min(11u, static_cast<uint32_t>(std::bit_width((4u * north + nw + ne) >> 2)));
}

inline __m128i load128(const void* q) noexcept {
    return _mm_loadu_si128(static_cast<const __m128i*>(q));
}

inline void store128(void* q, __m128i v) noexcept {
    _mm_storeu_si128(static_cast<__m128i*>(q), v);
}

// Rows are shifted right by their lane number. Column t of this
// workspace holds (row r, x=t-r). North and west are both on t-1.
using Band = std::array<std::array<int16_t, 56>, 8>;

inline void transpose8(__m128i* a) noexcept {
    __m128i b[8];
    for (int i = 0; i < 4; ++i) {
        b[2*i] = _mm_unpacklo_epi16(a[2*i], a[2*i+1]);
        b[2*i+1] = _mm_unpackhi_epi16(a[2*i], a[2*i+1]);
    }
    for (int i : {0, 4}) {
        a[i] = _mm_unpacklo_epi32(b[i], b[i+2]);
        a[i+1] = _mm_unpackhi_epi32(b[i], b[i+2]);
        a[i+2] = _mm_unpacklo_epi32(b[i+1], b[i+3]);
        a[i+3] = _mm_unpackhi_epi32(b[i+1], b[i+3]);
    }
    for (int i = 0; i < 4; ++i) {
        b[2*i] = _mm_unpacklo_epi64(a[i], a[i+4]);
        b[2*i+1] = _mm_unpackhi_epi64(a[i], a[i+4]);
    }
    for (int i = 0; i < 8; ++i) a[i] = b[i];
}

// Only for k <= 16384. The MED intermediate is in [-16383,32766],
// and the clamped prediction plus signed error is in [-8192,24574].
inline void restore_band(Band& band, int16_t* top, uint16_t* dst, uint32_t n,
                         uint32_t cols, Domain d) noexcept {
    const auto zero = _mm_setzero_si128();
    const auto k = _mm_set1_epi16(static_cast<short>(d.k));
    const auto last = _mm_set1_epi16(static_cast<short>(d.k - 1));
    auto west = zero, nw = zero;
    for (uint32_t t = 0; t < cols + 7; t += 8) {
        __m128i a[8];
        for (int r = 0; r < 8; ++r) a[r] = load128(&band[r][t]);
        transpose8(a);
        for (int i = 0; i < 8; ++i) {
            // Leading zero padding supplies west=nw=0 at x=0, so MED=north.
            const auto north = _mm_insert_epi16(_mm_slli_si128(west, 2), top[t+i], 0);
            const auto p = _mm_sub_epi16(_mm_add_epi16(west, north), nw);
            const auto pred = _mm_min_epi16(_mm_max_epi16(west, north),
                                            _mm_max_epi16(_mm_min_epi16(west, north), p));
            const auto v = _mm_add_epi16(pred, a[i]);
            const auto neg = _mm_and_si128(_mm_cmpgt_epi16(zero, v), k);
            const auto pos = _mm_and_si128(_mm_cmpgt_epi16(v, last), k);
            west = a[i] = _mm_add_epi16(v, _mm_sub_epi16(neg, pos));
            nw = north;
        }
        transpose8(a);
        for (int r = 0; r < 8; ++r) store128(&band[r][t], a[r]);
    }
    const auto lo = _mm_set1_epi16(static_cast<short>(d.lo));
    const auto shift = _mm_cvtsi32_si128(static_cast<int>(d.shift));
    for (uint32_t r = 0; r < n; ++r) {
        for (uint32_t x = 0; x < cols; x += 8) {
            auto v = load128(&band[r][x+r]);
            store128(dst + r * 48 + x, _mm_add_epi16(lo, _mm_sll_epi16(v, shift)));
        }
    }
    std::memcpy(top, &band[7][7], cols * sizeof(int16_t));
}

inline __m128i buckets4(const uint32_t* e) noexcept {
    auto energy = _mm_add_epi32(_mm_slli_epi32(load128(e), 2),
                                _mm_add_epi32(load128(e - 1), load128(e + 1)));
    energy = _mm_srli_epi32(energy, 2);
    auto exp = _mm_srli_epi32(_mm_castps_si128(_mm_cvtepi32_ps(_mm_add_epi32(energy, energy))), 23);
    return _mm_min_epi32(_mm_max_epi32(_mm_sub_epi32(exp, _mm_set1_epi32(127)), _mm_setzero_si128()),
                         _mm_set1_epi32(static_cast<int>(kContexts - 1)));
}

inline constexpr auto kPerm = [] {
    std::array<std::array<uint8_t, 16>, 16> a{};
    for (int m = 0; m < 16; ++m) {
        int n = 0;
        for (int i = 0; i < 16; ++i)
            a[m][i] = ((m >> (i / 4)) & 1) && (i % 4 < 2) ? static_cast<uint8_t>(n++) : static_cast<uint8_t>(128);
    }
    return a;
}();

} // namespace

void decode_plane_avx2(const RansTable& table, const uint8_t* payload, size_t payload_size,
                       uint16_t* dst, const uint16_t* root,
                       uint32_t w, uint32_t h, uint32_t rows, uint32_t cols, Domain d) {
    need(payload_size >= 30u, "ZXV3D slice too short");
    std::array<uint32_t, 4> states{};
    for (uint32_t i = 0; i < 4; ++i) {
        states[i] = load_le<uint32_t>(payload + 4u * i);
        need(states[i] >= kNorm, "ZXV3D initial state");
    }
    const uint32_t bits = load_le<uint16_t>(payload + 16u);
    const uint32_t len = (bits + 7u) / 8u;
    const size_t body_len = payload_size - 18u;
    need(bits <= 14u * w * h && body_len >= len + 12u && !((body_len - len) & 1u), "ZXV3D bypass");
    const uint8_t* cursor = payload + 18u;
    const uint8_t* low = cursor + body_len - 12u - len;
    need(load_le<uint64_t>(low + len) == 0 && load_le<uint32_t>(low + len + 8) == 0 &&
         (!(bits & 7u) || !(low[len - 1] >> (bits & 7u))),
         "ZXV3D padding");

    const bool diagonal = !root && w == 48 && rows >= 8 && cols >= 16 && d.k <= 16384;
    Band band{};
    std::array<int16_t, 56> top{};
    std::array<int, 64> prev{}, delta{};
    std::array<uint32_t, 66> padded{};
    uint32_t* err = padded.data() + 1;
    std::array<uint32_t, 66> errors[2]{};
    uint32_t pos = 0;

    for (uint32_t y = 0; y < rows; ++y) {
        uint32_t enw = 0;
        if (!(w & 3u)) {
            auto st = load128(states.data());
            auto* prev_err = errors[y & 1u].data() + 1;
            auto* new_err = errors[1u - (y & 1u)].data() + 1;
            const auto zero = _mm_setzero_si128();
            const auto ones = _mm_set1_epi32(1);
            const auto mask = _mm_set1_epi32(255);
            for (uint32_t x = 0; x < w; x += 4) {
                auto ctx = buckets4(prev_err + x);
                auto missing = _mm_and_si128(_mm_srlv_epi32(_mm_set1_epi32(static_cast<int>(table.active)), ctx), ones);
                auto at = _mm_and_si128(st, mask);
                auto index = _mm_or_si128(_mm_slli_epi32(ctx, 8), at);
                need(_mm_movemask_epi8(_mm_cmpeq_epi32(missing, ones)) == 65535, "ZXV3D inactive context");
                auto t = _mm_i32gather_epi32(reinterpret_cast<const int*>(table.lut.data()), index, 4);
                auto freq = _mm_and_si128(_mm_srli_epi32(t, 8), _mm_set1_epi32(511));
                auto next = _mm_add_epi32(_mm_mullo_epi32(_mm_srli_epi32(st, 8), freq),
                                          _mm_sub_epi32(at, _mm_and_si128(t, mask)));
                auto refill = _mm_cmpeq_epi32(_mm_srli_epi32(next, 16), zero);
                const int m = _mm_movemask_ps(_mm_castsi128_ps(refill));
                auto add = _mm_shuffle_epi8(_mm_cvtsi64_si128(static_cast<int64_t>(load_le<uint64_t>(cursor))),
                                            load128(kPerm[m].data()));
                cursor += 2u * static_cast<uint32_t>(std::popcount(static_cast<unsigned>(m)));
                st = _mm_or_si128(_mm_blendv_epi8(next, _mm_slli_epi32(next, 16), refill), add);
                auto lengths = _mm_and_si128(_mm_srli_epi32(t, 19), _mm_set1_epi32(15));
                auto sums = _mm_add_epi32(lengths, _mm_slli_si128(lengths, 4));
                sums = _mm_add_epi32(sums, _mm_slli_si128(sums, 8));
                auto shifts = _mm_slli_si128(sums, 4);
                auto word = _mm256_set1_epi64x(static_cast<int64_t>(load_le<uint64_t>(low + (pos >> 3)) >> (pos & 7u)));
                auto unpacked = _mm256_srlv_epi64(word, _mm256_cvtepu32_epi64(shifts));
                auto halves = _mm256_shuffle_epi32(unpacked, _MM_SHUFFLE(2, 0, 2, 0));
                auto vals = _mm_unpacklo_epi64(_mm256_castsi256_si128(halves), _mm256_extracti128_si256(halves, 1));
                pos += static_cast<uint32_t>(_mm_extract_epi32(sums, 3));
                auto z = _mm_or_si128(_mm_sllv_epi32(_mm_srli_epi32(t, 23), lengths),
                                      _mm_andnot_si128(_mm_sllv_epi32(_mm_set1_epi32(-1), lengths), vals));
                need(cursor <= low && pos <= bits &&
                     _mm_movemask_epi8(_mm_cmpgt_epi32(_mm_set1_epi32(static_cast<int>(d.k)), z)) == 65535,
                     "ZXV3D symbol");
                store128(delta.data() + x, _mm_xor_si128(_mm_srli_epi32(z, 1), _mm_sub_epi32(zero, _mm_and_si128(z, ones))));
                store128(new_err + x, _mm_srli_epi32(_mm_add_epi32(z, ones), 1));
            }
            store128(states.data(), st);
        } else {
            for (uint32_t x = 0; x < w; ++x) {
                auto& st = states[(y * w + x) & 3u];
                const uint32_t c = ctx_bucket(err[x], enw, err[x + 1]);
                const uint32_t at = st & (kSlots - 1u);
                need((table.active & (1u << c)) != 0u, "ZXV3D inactive context");
                const uint32_t t = table.lut[c * kSlots + at];
                const uint32_t bw = (t >> 19) & 15u;
                st = (st >> kPower) * ((t >> kPower) & 1023u) + at - (t & (kSlots - 1u));
                if (st < kNorm) {
                    st = (st << 16) | load_le<uint16_t>(cursor);
                    cursor += 2;
                }
                const uint32_t tail = load_le<uint32_t>(low + (pos >> 3)) >> (pos & 7u);
                pos += bw;
                const uint32_t z = ((t >> 23) << bw) | (tail & ((1u << bw) - 1u));
                need(cursor <= low && pos <= bits && z < d.k, "ZXV3D symbol");
                delta[x] = static_cast<int>(z >> 1) ^ -static_cast<int>(z & 1u);
                enw = err[x];
                err[x] = (z + 1u) / 2u;
            }
        }
        if (diagonal) {
            const uint32_t r = y & 7u;
            for (uint32_t x = 0; x < 48; x += 8) {
                auto v = _mm_packs_epi32(load128(&delta[x]), load128(&delta[x+4]));
                store128(&band[r][x+r], v);
            }
            if (r == 7 || y + 1 == rows) {
                restore_band(band, top.data(), dst + (y-r)*48, r+1, cols, d);
                band = {};
            }
            continue;
        }
        int nw = prev[0], west = nw;
        for (uint32_t x = 0; x < cols; ++x) {
            const uint32_t i = y * w + x;
            const int north = prev[x];
            const int pred = med(west, north, nw);
            const int a = pred + delta[x];
            const int v = a + (static_cast<int>(d.k) & (a >> 31))
                            - (static_cast<int>(d.k) & ((static_cast<int>(d.k) - 1 - a) >> 31));
            nw = north;
            west = prev[x] = v;
            const int res = root ? d.wrap(v + static_cast<int>((root[i] - d.lo) >> d.shift)) : v;
            dst[i] = static_cast<uint16_t>(d.lo + (static_cast<uint32_t>(res) << d.shift));
        }
    }
    if (rows == h) {
        need(cursor == low && pos == bits, "ZXV3D trailing payload");
        for (uint32_t st : states) need(st == kNorm, "ZXV3D terminal state");
    }
}

} // namespace zxdec_vol
