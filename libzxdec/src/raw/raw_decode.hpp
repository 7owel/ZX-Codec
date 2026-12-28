// SPDX-License-Identifier: Apache-2.0
// This product includes DNG technology under license by Adobe.
#pragma once

#include "zxdec/zxdec.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace zxdec_raw {

using ReadAt = std::function<void(uint64_t, std::span<uint8_t>)>;

class RawReader {
public:
    virtual ~RawReader() = default;
    virtual zxdec_raw_info info() const noexcept = 0;
    virtual const std::vector<uint16_t>& linearization_table() const noexcept = 0;
    virtual void linearize_u16(uint16_t* samples, size_t count) const = 0;
    virtual void read_rows(const zxdec_rect* region, void* dst, size_t bytes,
                           size_t row_stride, uint32_t threads) const = 0;
    virtual void read_preview_rgb8(uint32_t mode, uint8_t* dst, size_t dst_bytes, uint32_t threads) const = 0;
};

std::unique_ptr<RawReader> open_file(const std::filesystem::path& path);
std::unique_ptr<RawReader> open_memory(std::span<const uint8_t> memory);
std::unique_ptr<RawReader> open_callbacks(uint64_t total_size, ReadAt read_at);

#if defined(ZXDEC_ENABLE_X86_AVX2)
namespace avx2 {
std::unique_ptr<RawReader> open_file(const std::filesystem::path& path);
std::unique_ptr<RawReader> open_memory(std::span<const uint8_t> memory);
std::unique_ptr<RawReader> open_callbacks(uint64_t total_size, ReadAt read_at);
} // namespace avx2
#endif

} // namespace zxdec_raw
