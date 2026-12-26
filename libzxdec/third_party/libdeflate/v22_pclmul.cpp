/*
 * Folding and reduction adapted from core/third_party/libdeflate/lib/x86/
 * crc32_pclmul_template.h, with constants from lib/crc32_multipliers.h.
 *
 * Copyright 2016 Eric Biggers
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use,
 * copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
#include "v22_pclmul.hpp"
#include "tile_crc32.hpp"
#include <immintrin.h>

namespace zx_v22_avx2 {
namespace {
inline __m128i load_block(const uint8_t* data) {
    return _mm_loadu_si128(reinterpret_cast<const __m128i*>(data));
}

inline __m128i fold(__m128i from, __m128i into, __m128i powers) {
    const __m128i low = _mm_clmulepi64_si128(from, powers, 0x00);
    const __m128i high = _mm_clmulepi64_si128(from, powers, 0x11);
    return _mm_xor_si128(into, _mm_xor_si128(low, high));
}
}

uint32_t crc32_pclmul(uint32_t init_crc, const uint8_t* data, std::size_t len) {
    if (len < 64) return zx_tile_crc32::slice8(init_crc, data, len);

    // Reflected IEEE polynomial powers reduced modulo G for 16, 32 and 64 bytes.
    const __m128i powers16 = _mm_set_epi64x(0xccaa009e, 0xae689191);
    const __m128i powers32 = _mm_set_epi64x(0x81256527, 0xf1da05aa);
    const __m128i powers64 = _mm_set_epi64x(0x1d9513d7, 0x8f352d95);

    __m128i a = _mm_xor_si128(load_block(data), _mm_cvtsi32_si128(static_cast<int32_t>(init_crc)));
    __m128i b = load_block(data + 16);
    __m128i c = load_block(data + 32);
    __m128i d = load_block(data + 48);
    data += 64;
    len -= 64;
    while (len >= 64) {
        a = fold(a, load_block(data), powers64);
        b = fold(b, load_block(data + 16), powers64);
        c = fold(c, load_block(data + 32), powers64);
        d = fold(d, load_block(data + 48), powers64);
        data += 64;
        len -= 64;
    }

    __m128i block = fold(fold(a, c, powers32), fold(b, d, powers32), powers16);
    while (len >= 16) {
        block = fold(block, load_block(data), powers16);
        data += 16;
        len -= 16;
    }

    // Multiply by x^32 and reduce modulo G using the reflected Barrett constants.
    const __m128i reduction = _mm_set_epi64x(0x1db710641, 0xb4e5b025f7011641ULL);
    block = _mm_xor_si128(_mm_clmulepi64_si128(block, powers16, 0x10), _mm_srli_si128(block, 8));
    const __m128i quotient = _mm_clmulepi64_si128(block, reduction, 0x00);
    block = _mm_xor_si128(block, _mm_clmulepi64_si128(quotient, reduction, 0x10));
    return zx_tile_crc32::slice8(static_cast<uint32_t>(_mm_extract_epi32(block, 2)), data, len);
}
}
