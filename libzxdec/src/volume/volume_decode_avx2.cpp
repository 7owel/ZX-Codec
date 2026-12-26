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
    return std::clamp(west + north - nw, std::min(west, north), std::max(west, north));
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
                       uint32_t w, uint32_t h, uint32_t rows, Domain d) {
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
        int nw = prev[0], west = nw;
        for (uint32_t x = 0; x < w; ++x) {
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
