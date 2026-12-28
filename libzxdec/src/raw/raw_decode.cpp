// SPDX-License-Identifier: Apache-2.0
// This product includes DNG technology under license by Adobe.
#include "zx_simd_runtime.h"
#if defined(__MINGW32__)
// Parse MinGW intrinsics before the portable reader enables SIMDe aliases.
#include <windows.h>
#endif

#define rw zxdec_raw_portable_rw
#define ZXDEC_RAW_NS zxdec_raw::portable
#include "raw_decode_impl.inc"
#undef ZXDEC_RAW_NS
#undef rw

namespace zxdec_raw {

std::unique_ptr<RawReader> open_file(const std::filesystem::path& path) {
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx2()) return avx2::open_file(path);
#endif
    return portable::open_file(path);
}

std::unique_ptr<RawReader> open_memory(std::span<const uint8_t> memory) {
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx2()) return avx2::open_memory(memory);
#endif
    return portable::open_memory(memory);
}

std::unique_ptr<RawReader> open_callbacks(uint64_t total_size, ReadAt read_at) {
#if defined(ZXDEC_ENABLE_X86_AVX2)
    if (zx_simd_avx2()) return avx2::open_callbacks(total_size, std::move(read_at));
#endif
    return portable::open_callbacks(total_size, std::move(read_at));
}

} // namespace zxdec_raw
