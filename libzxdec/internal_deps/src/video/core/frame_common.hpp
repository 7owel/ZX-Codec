// SPDX-License-Identifier: Apache-2.0
// MSVC can synthesize its own AVX dispatch even in an SSE2 translation unit.
// Leave short scalar tails scalar and let the codec own ISA selection.
#if defined(_MSC_VER) && !defined(ZXV1_NATIVE_AVX2)
#define ZXV1_SCALAR_LOOP __pragma(loop(no_vector))
#else
#define ZXV1_SCALAR_LOOP
#endif

using Byte = uint8_t;
using Bytes = std::vector<Byte>;
constexpr size_t quantum = 128 * 1024;
constexpr size_t fixed_header = 8;
constexpr size_t directory_entry = 5;
constexpr size_t u32_max = std::numeric_limits<uint32_t>::max();
enum Method : Byte {
    stored = 0, vertical = 1, green_vertical = 2,
    retired_3 = 3, retired_4 = 4, byte_rows = 5, green_byte_rows = 6,
    translated_rows = 7,
    med_rans10 = 9
};

[[noreturn]] inline void fail(const char* message) { throw std::runtime_error(message); }
[[noreturn]] inline void unsupported(const char* message) { throw UnsupportedError(message); }

inline size_t checked_zstd(size_t result) {
    if (ZSTD_isError(result))
        throw std::runtime_error(std::string("ZXV1 Zstd: ") + ZSTD_getErrorName(result));
    return result;
}

inline uint32_t get32(const Byte* in) { uint32_t value; std::memcpy(&value, in, 4); return value; }

#include "decode_stripes.hpp"

struct Layout {
    size_t width, height, stride, raw_size, packed_row, packed_size, stripe_rows;
};

inline std::array<Layout,4> plane_layouts(const std::vector<Plane>& planes, unsigned bits, size_t& total) {
    if ((bits != 8 && bits != 10 && bits != 12 && bits != 16) || planes.empty() || planes.size() > 4)
        fail("ZXV1 unsupported plane count or bit depth");
    std::array<Layout,4> out{};
    size_t i = 0;
    total = 0;
    for (const auto& p : planes) {
        const uint64_t area = uint64_t(p.width) * p.height;
        const size_t bytes_per_sample = bits == 8 ? 1 : 2;
        if (!area || area > u32_max / bytes_per_sample) fail("ZXV1 plane geometry out of range");
        Layout l{};
        l.width = p.width;
        l.height = p.height;
        l.stride = l.width * bytes_per_sample;
        l.raw_size = l.stride * l.height;
        l.packed_row = (l.width + 7) / 8;
        l.packed_size = l.packed_row * l.height * bits;
        l.stripe_rows = std::max<size_t>(1, quantum / l.width);
        if (l.packed_size > u32_max || l.raw_size > u32_max - total)
            fail("ZXV1 plane or frame exceeds v1 size limit");
        total += l.raw_size;
        out[i++] = l;
    }
    return out;
}

inline std::vector<Layout> layouts(const std::vector<Plane>& planes, unsigned bits, size_t& total) {
    const auto result = plane_layouts(planes, bits, total);
    return {result.begin(), result.begin() + planes.size()};
}

inline zx_vec256 load(const Byte* p) {
    return simde_mm256_loadu_si256(reinterpret_cast<const zx_vec256*>(p));
}
inline void store(Byte* p, zx_vec256 v) {
    simde_mm256_storeu_si256(reinterpret_cast<zx_vec256*>(p), v);
}
inline zx_vec256 above_or_zero(const Byte* p, size_t off) {
    return p ? load(p + off) : simde_mm256_setzero_si256();
}
template<int depth> inline unsigned sample(const Byte* p) {
    if constexpr (depth == 8) {
        return *p;
    } else {
        uint16_t value;
        std::memcpy(&value, p, 2);
        return value;
    }
}
template<int depth> inline void put_sample(Byte* p, unsigned v) {
    if constexpr (depth == 8) *p = Byte(v);
    else { const uint16_t w = uint16_t(v); std::memcpy(p, &w, 2); }
}

// Windows-ZXI-TIFF/zxi_tiff.cpp: expand four packed bytes into 32 byte flags.
inline zx_vec256 movm_epi8_avx2(uint32_t mask) {
    const auto bcast = simde_mm256_set1_epi32(static_cast<int>(mask));
    const auto byte_idx = simde_mm256_setr_epi8(
        0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3);
    const auto bit_mask = simde_mm256_setr_epi8(
        1,2,4,8,16,32,64,-128,1,2,4,8,16,32,64,-128,
        1,2,4,8,16,32,64,-128,1,2,4,8,16,32,64,-128);
    const auto v = simde_mm256_shuffle_epi8(bcast,byte_idx);
    return simde_mm256_cmpeq_epi8(simde_mm256_and_si256(v,bit_mask),bit_mask);
}

template<int count> inline zx_vec256 unpack_bytes(const Byte* in, size_t pitch) {
    auto value = simde_mm256_setzero_si256();
    for (int bit = 0; bit < count; ++bit) {
        const auto flags = movm_epi8_avx2(get32(in+bit*pitch));
        value = simde_mm256_or_si256(value,simde_mm256_and_si256(flags,simde_mm256_set1_epi8(char(1u<<bit))));
    }
    return value;
}

inline void widen(zx_vec256 low, zx_vec256 high, zx_vec256& a, zx_vec256& b) {
    const auto even = simde_mm256_unpacklo_epi8(low, high);
    const auto odd = simde_mm256_unpackhi_epi8(low, high);
    a = simde_mm256_permute2x128_si256(even, odd, 0x20);
    b = simde_mm256_permute2x128_si256(even, odd, 0x31);
}

inline size_t byte_row_mask_size(const Layout& layout) {
    return (layout.height + 7) / 8;
}

inline bool is_gradient(Method method) { return method == retired_3 || method == retired_4; }
inline bool uses_green(Method method) { return method == green_vertical || method == green_byte_rows; }


inline std::pair<size_t, size_t> packed_bounds(const Layout& layout, Method method) {
    if (method == translated_rows) {
        const size_t bytes = 2*(layout.width + layout.height - 1);
        return {bytes, bytes};
    }
    if (method == byte_rows || method == green_byte_rows) {
        const auto path = byte_row_mask_size(layout);
        return {path + layout.raw_size / 2, path + layout.raw_size};
    }
    return {layout.packed_size, layout.packed_size};
}

inline void check_stored(const Byte* data, size_t bytes, unsigned bits) {
    if (bits == 8 || bits == 16) return;
    const auto unused = simde_mm256_set1_epi16(static_cast<short>(0xffffu << bits));
    size_t i=0;
    for (; i+32<=bytes; i+=32)
        if (!simde_mm256_testz_si256(load(data+i),unused)) fail("ZXV1 stored sample exceeds bit depth");
    for (; i<bytes; i+=2)
        if (sample<16>(data+i) >= (1u << bits)) fail("ZXV1 stored sample exceeds bit depth");
}

inline bool can_difference(const std::vector<Plane>& planes, size_t channel) {
    return (channel == 1 || channel == 2) && planes[channel].width == planes[0].width &&
           planes[channel].height == planes[0].height;
}

