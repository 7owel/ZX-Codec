// SPDX-License-Identifier: Apache-2.0
#include "b10_common.hpp"
namespace b10 {
// Read base, mask and bit count with one indexed load.
inline constexpr std::array<uint32_t, alphabet> suffix_info = [] {
    std::array<uint32_t, alphabet> t{};
    for (unsigned c = 0; c < alphabet; ++c) {
        const auto k = suffix_len(c);
        t[c] = (k << 16) | (base_val(c) << 6) | ((1u << k) - 1);
    }
    return t;
}();

inline void advance_safe(uint32_t& state, const Byte*& p, const Byte* end) {
    if (!zx_rans::refill_u16_checked(state, p, end)) fail("ZXV1 B10 short refill");
}

// The first byte of each 4-sample destination group temporarily holds
// its context. The rANS pass consumes it before committing residuals.
inline void prepare_activity(const Byte* top, Byte* cur, size_t w) {
    size_t x = 0;
#if defined(ZXV1_NATIVE_AVX2)
    const auto weights = _mm256_setr_epi16(1,1,1,0,1,1,1,0,1,1,1,0,1,1,1,0);
    for (; x + 16 <= w; x += 16) {
        const auto v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(top+2*x));
        const auto diff = _mm256_abs_epi16(_mm256_sub_epi16(v,_mm256_srli_si256(v,2)));
        const auto pairs = _mm256_madd_epi16(diff,weights);
        const auto sum = _mm256_add_epi32(pairs,_mm256_srli_epi64(pairs,32));
        const auto c0 = _mm256_cmpgt_epi32(sum,_mm256_setzero_si256());
        const auto c1 = _mm256_cmpgt_epi32(sum,_mm256_set1_epi32(8));
        const auto c2 = _mm256_cmpgt_epi32(sum,_mm256_set1_epi32(48));
        const auto ctx = _mm256_sub_epi32(_mm256_setzero_si256(),_mm256_add_epi32(c0,_mm256_add_epi32(c1,c2)));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(cur+2*x),ctx);
    }
#endif
    for (; x < w; x += 4) cur[2*x] = Byte(activity(top + 2*x));
}

inline void restore_planar_row(const Byte* top, Byte* cur, size_t w) {
    size_t x = 0;
    uint16_t carry = 0;
#if defined(ZXV1_NATIVE_AVX2)
    auto prefix = _mm256_setzero_si256();
    const __m256i mask1023 = _mm256_set1_epi16(1023);
    for (; x + 16 <= w; x += 16) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(cur + 2*x));
        const auto sign = _mm256_sub_epi16(_mm256_setzero_si256(),_mm256_and_si256(v,_mm256_set1_epi16(1)));
        v = _mm256_xor_si256(_mm256_srli_epi16(v,1),sign);
        v = _mm256_add_epi16(v, _mm256_slli_si256(v, 2));
        v = _mm256_add_epi16(v, _mm256_slli_si256(v, 4));
        v = _mm256_add_epi16(v, _mm256_slli_si256(v, 8));
        // Bridge the two 128-bit prefix scans without a scalar round trip.
        const auto tails = _mm256_shuffle_epi8(v,_mm256_set1_epi16(0x0f0e));
        const auto local = _mm256_add_epi16(v,_mm256_permute2x128_si256(tails,tails,0x08));
        v = _mm256_add_epi16(local,prefix);
        const auto total = _mm256_add_epi16(tails,_mm256_permute2x128_si256(tails,tails,0x01));
        prefix = _mm256_add_epi16(prefix,total);
        const __m256i nvec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(top + 2 * x));
        const __m256i out = _mm256_and_si256(_mm256_add_epi16(v, nvec), mask1023);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(cur + 2 * x), out);
    }
    carry = uint16_t(_mm_extract_epi16(_mm256_castsi256_si128(prefix),0));
#endif
    ZXV1_SCALAR_LOOP
    for (; x < w; ++x) {
        const unsigned z = sample<16>(cur + 2*x);
        carry = uint16_t((carry + ((z >> 1) ^ (0u - (z & 1)))) & 1023);
        const unsigned val = (sample<10>(top + 2 * x) + carry) & 1023;
        put_sample<10>(cur + 2 * x, val);
    }
}

void decode(const Layout& l, std::span<const Byte> wire, Byte* dst,
            unsigned budget, zx_tile::WorkPool* pool) {
    if (!eligible(l)) fail("ZXV1 B10 invalid plane geometry");
    // 16 KB L1D-resident packed 4-byte LUT: code:6 | rank:10<<8 | freq:12<<18.
    alignas(64) std::array<uint32_t, contexts * scale> lut;
    unsigned valid_mask = 0;
    size_t pos = 0;
    for (size_t c = 0; c < contexts; ++c) {
        if (pos >= wire.size()) fail("ZXV1 B10 truncated model");
        const unsigned used = wire[pos++];
        if (used > alphabet) fail("ZXV1 B10 invalid symbol count");
        if (pos + size_t(used) * 3 > wire.size()) fail("ZXV1 B10 truncated model table");
        unsigned at = 0, min_code = 0;
        uint32_t* dst_lut = lut.data() + c * scale;
        for (unsigned i = 0; i < used; ++i) {
            const unsigned code = wire[pos++];
            const unsigned freq = sample<16>(wire.data() + pos);
            pos += 2;
            if (code < min_code || code >= alphabet || !freq || freq > scale - at)
                fail("ZXV1 B10 invalid frequency");
            min_code = code + 1;
            zx_rans::build_lut_u32_s10(dst_lut + at, code, freq);
            at += freq;
        }
        if (used && at != scale) fail("ZXV1 B10 incomplete model");
        if (used) valid_mask |= 1u << c;
    }
    wire = wire.subspan(pos);

    const size_t count = (l.height + rows - 1) / rows;
    std::array<std::span<const Byte>, 16384 / rows> slices;
    for (size_t i = 0; i < count; ++i) {
        if (wire.size() < 4) fail("ZXV1 B10 missing stripe");
        const size_t n = get32(wire.data());
        if (n < l.stride + 20 || n > wire.size() - 4) fail("ZXV1 B10 invalid stripe");
        slices[i] = wire.subspan(4, n);
        wire = wire.subspan(4 + n);
    }
    if (!wire.empty()) fail("ZXV1 B10 trailing data");

    const size_t w = l.width;
    constexpr uint32_t mask = scale - 1;
    // Each worker owns its stripe entries. The model spans the entire plane.
    std::array<Byte, 16384 / rows> stripe_contexts{};
    decode_ranges(count, budget, [&](size_t first, size_t last) {
        for (size_t k = first; k < last; ++k) {
            Byte* cur_base = dst + k * rows * l.stride;
            const Byte* p = slices[k].data();
            const Byte* const stripe_end = p + slices[k].size();
            check_stored(p, l.stride, 10);
            std::memcpy(cur_base, p, l.stride);
            p += l.stride;

            const size_t stripe_rows = std::min(rows, l.height - k * rows);
            const size_t coded_n = (stripe_rows - 1) * w;
            const uint32_t low_bits = get32(p);
            p += 4;
            if (uint64_t(low_bits) > uint64_t(coded_n) * 6) fail("ZXV1 B10 bad low bits");
            uint32_t a = get32(p), b = get32(p + 4), c = get32(p + 8), d = get32(p + 12);
            if (std::min({a, b, c, d}) < lower) fail("ZXV1 B10 bad state");
            p += 16;

            const size_t low_byte_count = (size_t(low_bits) + 7) / 8;
            if (low_byte_count > size_t(stripe_end - p)) fail("ZXV1 B10 short low stream");
            const Byte* const eend = stripe_end - low_byte_count;
            if ((size_t(eend - p) & 1) != 0) fail("ZXV1 B10 odd rans stream");
            const Byte* const low_base = eend;
            if ((low_bits & 7) && (stripe_end[-1] >> (low_bits & 7)))
                fail("ZXV1 B10 dirty low padding");

            uint64_t bits_read = 0;
            unsigned seen = 0;
            const bool all_valid = (valid_mask == 15u);
            auto read_low_safe = [&](unsigned k) -> unsigned {
                if (!k) return 0u;
                if (bits_read + k > low_bits) fail("ZXV1 B10 low underflow");
                uint64_t val = 0;
                const size_t b0 = size_t(bits_read >> 3);
                const unsigned sh = unsigned(bits_read & 7);
                const size_t avail = std::min<size_t>(8, low_byte_count - b0);
                for (size_t i = 0; i < avail; ++i) val |= uint64_t(low_base[b0 + i]) << (i * 8);
                bits_read += k;
                return unsigned((val >> sh) & ((1u << k) - 1u));
            };

            for (size_t r = 1; r < stripe_rows; ++r) {
                Byte* cur = cur_base + r * l.stride;
                const Byte* top = cur - l.stride;
                // Stage folded residuals in the uncommitted destination row.
                prepare_activity(top, cur, w);
                for (size_t x = 0; x < w; x += 4) {
                    const unsigned ctx = cur[2*x];
                    seen |= 1u << ctx;
                    if (!all_valid && !(valid_mask & (1u << ctx))) fail("ZXV1 B10 unused context");
                    const uint32_t* t = lut.data() + (ctx << precision);
                    const uint32_t ia = t[a & mask];
                    const uint32_t ib = t[b & mask];
                    const uint32_t ic = t[c & mask];
                    const uint32_t id = t[d & mask];
                    a = zx_rans::step_lut_u32_s10(ia, a);
                    b = zx_rans::step_lut_u32_s10(ib, b);
                    c = zx_rans::step_lut_u32_s10(ic, c);
                    d = zx_rans::step_lut_u32_s10(id, d);
                    if (eend - p >= 8) {
                        zx_rans::refill4_u16_le(a, b, c, d, p);
                    } else {
                        advance_safe(a, p, eend); advance_safe(b, p, eend);
                        advance_safe(c, p, eend); advance_safe(d, p, eend);
                    }
                    const unsigned ca = suffix_info[ia & 63], cb = suffix_info[ib & 63], cc = suffix_info[ic & 63], cd = suffix_info[id & 63];
                    const unsigned ka = (ca >> 16), kb = (cb >> 16), kc = (cc >> 16), kd = (cd >> 16);
                    const unsigned o1 = ka, o2 = o1 + kb, o3 = o2 + kc, ksum = o3 + kd;
                    unsigned za, zb, zc, zd;
                    const size_t b0 = size_t(bits_read >> 3);
                    if (b0 + 8 <= low_byte_count) {
                        uint64_t lw = zx_rans::load_u64_le(low_base + b0);
                        lw >>= (bits_read & 7);
                        bits_read += ksum;
                        za = ((ca >> 6) & 1023) | unsigned(lw & (ca & 63));
                        zb = ((cb >> 6) & 1023) | unsigned((lw >> o1) & (cb & 63));
                        zc = ((cc >> 6) & 1023) | unsigned((lw >> o2) & (cc & 63));
                        zd = ((cd >> 6) & 1023) | unsigned((lw >> o3) & (cd & 63));
                    } else {
                        za = ((ca >> 6) & 1023) | read_low_safe(ka);
                        zb = ((cb >> 6) & 1023) | read_low_safe(kb);
                        zc = ((cc >> 6) & 1023) | read_low_safe(kc);
                        zd = ((cd >> 6) & 1023) | read_low_safe(kd);
                    }
                    put_sample<16>(cur + 2*(x + 0), za);
                    put_sample<16>(cur + 2*(x + 1), zb);
                    put_sample<16>(cur + 2*(x + 2), zc);
                    put_sample<16>(cur + 2*(x + 3), zd);
                }
                restore_planar_row(top, cur, w);
            }
            if (p != eend || bits_read != low_bits ||
                a != lower || b != lower || c != lower || d != lower)
                fail("ZXV1 B10 invalid stream end");
            stripe_contexts[k] = Byte(seen);
        }
    }, pool);
    unsigned used_mask = 0;
    for (size_t k = 0; k < count; ++k) used_mask |= stripe_contexts[k];
    if (used_mask != valid_mask) fail("ZXV1 B10 redundant context");
}
} // namespace b10
