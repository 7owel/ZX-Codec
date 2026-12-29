// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxdec/zxdec.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace zxdec_vol {

inline constexpr uint32_t kMagic = 0x3344585au; // "ZXD3"
inline constexpr uint32_t kVersion = 0x00030302u;
inline constexpr uint32_t kHeaderBytes = 32u;
inline constexpr uint32_t kGroupDepth = 8u;
inline constexpr uint32_t kPower = 8u;
inline constexpr uint32_t kSlots = 1u << kPower;
inline constexpr uint32_t kContexts = 12u;
inline constexpr uint32_t kNorm = 65536u;

struct Domain {
    uint32_t lo{};
    uint32_t k{};
    uint32_t shift{};
    int wrap(int x) const noexcept {
        return x < 0 ? x + static_cast<int>(k)
                     : (x >= static_cast<int>(k) ? x - static_cast<int>(k) : x);
    }
};

struct RansTable {
    std::array<uint32_t, kSlots * kContexts> lut{};
    uint32_t active{};
};

#if defined(ZXDEC_ENABLE_X86_AVX2)
// Runtime-dispatched AVX2 4-lane rANS plane decoder for public ZXV3D kind 1..4.
void decode_plane_avx2(const RansTable& table, const uint8_t* payload, size_t payload_size,
                       uint16_t* dst, const uint16_t* root,
                       uint32_t w, uint32_t h, uint32_t rows, uint32_t cols, Domain d);
#endif

class VolumeReader {
public:
    using ReadAt = std::function<void(uint64_t, std::span<uint8_t>)>;

    explicit VolumeReader(const std::filesystem::path& path);
    explicit VolumeReader(std::span<const uint8_t> memory);
    VolumeReader(uint64_t length, ReadAt read_at);
    ~VolumeReader();

    VolumeReader(const VolumeReader&) = delete;
    VolumeReader& operator=(const VolumeReader&) = delete;

    zxdec_volume_info info() const noexcept;
    uint32_t sample_type() const noexcept;

    void read_rois(std::span<const zxdec_volume_roi> rois, void* dst, size_t dst_bytes,
                   uint32_t threads) const;
    void read_slice(zxdec_volume_axis axis, uint32_t slice_index, void* dst, size_t dst_bytes,
                    uint32_t threads) const;
    void read_full(void* dst, size_t dst_bytes, uint32_t threads) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace zxdec_vol
