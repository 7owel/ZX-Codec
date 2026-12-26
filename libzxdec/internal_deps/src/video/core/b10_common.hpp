// SPDX-License-Identifier: Apache-2.0
// Private ZIF1 method 9 (Round 2: 16 KB L1D-resident hybrid 4-way rANS +
// SIMD-vectorizable modular Planar predictor P = (W + N - NW) & 1023).
// All integers are little-endian. Four 64-symbol compact frequency tables, then
// per 128-row stripe: (byte length, raw first row, low_bits, four rANS states,
// rANS refill words, separated LSB-first suffix bit stream).
namespace b10 {
constexpr size_t rows = 128, alphabet = 64, contexts = 4;
constexpr unsigned precision = 10, scale = 1u << precision, lower = 1u << 16;

inline bool eligible(const Layout& l) {
    return l.width % 4 == 0 && l.width <= 16384 && l.height <= 16384 && l.raw_size > 256;
}

// Direct 0..15 (0 extra bits); octaves 16..1023 have 8 symbols each, max 6 suffix bits.
inline constexpr unsigned suffix_len(unsigned code) { return code < 16 ? 0u : (code >> 3) - 1u; }
inline constexpr unsigned base_val(unsigned code) {
    return code < 16 ? code : (8u + (code & 7u)) << suffix_len(code);
}
inline constexpr std::array<uint8_t, alphabet> suf_lut = [] {
    std::array<uint8_t, alphabet> t{};
    for (unsigned c = 0; c < alphabet; ++c) t[c] = uint8_t(suffix_len(c));
    return t;
}();
// Fixed single causal predictor: Planar P = (W + N - NW) mod 1024.
// Only the entropy context depends on variation across four already decoded north samples.
inline unsigned activity(const Byte* p) {
    const int a = int(sample<10>(p)), b = int(sample<10>(p + 2));
    const int c = int(sample<10>(p + 4)), d = int(sample<10>(p + 6));
    const int sum = std::abs(a - b) + std::abs(b - c) + std::abs(c - d);
    return unsigned(sum != 0) + unsigned(sum > 8) + unsigned(sum > 48);
}

} // namespace b10
