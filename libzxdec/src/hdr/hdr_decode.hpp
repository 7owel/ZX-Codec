// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxdec/zxdec.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace zxdec_hdr {

inline constexpr int kStripeRows = 32;
inline constexpr uint16_t kNoAnchor = 0xffffu;

struct PlaneInput {
    const uint8_t* ptr = nullptr;
    uint8_t fill = 0;
    uint8_t at(size_t i) const noexcept { return ptr ? ptr[i] : fill; }
};

struct Spec {
    int w = 0, h = 0, x = 0, y = 0, fx = 0, fy = 0, fw = 0, fh = 0;
    uint32_t version = 2;
    std::vector<std::string> names;
    std::vector<uint8_t> linear;
    std::vector<uint8_t> attrs;
    std::vector<uint8_t> types;
    std::vector<uint16_t> anchors;

    uint8_t type(size_t c) const noexcept { return types.empty() ? uint8_t(ZXDEC_HDR_HALF) : types[c]; }
    size_t unit(size_t c) const noexcept {
        return (type(c) == ZXDEC_HDR_HALF) ? 2u : 4u;
    }
    uint16_t anchor(size_t c) const noexcept { return anchors.empty() ? kNoAnchor : anchors[c]; }
    size_t pixel_bytes() const noexcept {
        size_t sum = 0;
        for (size_t c = 0; c < names.size(); ++c) sum += unit(c);
        return sum;
    }
};

#if defined(ZXDEC_ENABLE_X86_AVX2)
namespace avx2 {
void inverse(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
             uint8_t* dst, const uint8_t* root, int w, int h, uint32_t* prev_scratch);
} // namespace avx2

namespace avx512 {
void inverse(unsigned width, bool floating, unsigned mode, const PlaneInput* planes,
             uint8_t* dst, const uint8_t* root, int w, int h, uint32_t* prev_scratch);
} // namespace avx512
#endif

class HdrReader {
public:
    using ReadAt = std::function<void(uint64_t, std::span<uint8_t>)>;

    explicit HdrReader(const std::filesystem::path& path);
    explicit HdrReader(std::span<const uint8_t> memory);
    HdrReader(uint64_t length, ReadAt read_at);
    ~HdrReader();

    HdrReader(const HdrReader&) = delete;
    HdrReader& operator=(const HdrReader&) = delete;

    const Spec& spec() const noexcept;

    void read_channels(std::span<const uint32_t> indices,
                       uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                       uint8_t* dst, size_t dst_bytes, uint32_t workers) const;

    struct PlaneJob {
        const HdrReader* reader;
        std::span<const uint32_t> channels;
        uint32_t x, y, w, h;
        uint8_t* const* planes;
        const size_t* plane_bytes;
    };

    static void read_planes_batch(std::span<const PlaneJob> jobs, uint32_t workers);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace zxdec_hdr
