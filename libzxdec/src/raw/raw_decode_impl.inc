// SPDX-License-Identifier: Apache-2.0
// This product includes DNG technology under license by Adobe.
// Included by raw_decode.cpp (portable SIMDe) and raw_decode_avx2.cpp (native AVX2).
// Expects ZXDEC_RAW_NS to be defined as the target C++ namespace.

#include "raw_decode.hpp"
#include "zxdec_internal.hpp"
#include "public_profile.hpp"
#include "bit_ops.hpp"
#include "render.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>

namespace ZXDEC_RAW_NS {

class ConcreteRawReader final : public zxdec_raw::RawReader {
public:
    explicit ConcreteRawReader(const std::filesystem::path& path)
        : archive_(std::make_unique<rw::Archive>(path)) { init(); }

    explicit ConcreteRawReader(std::span<const uint8_t> memory)
        : archive_(std::make_unique<rw::Archive>(memory)) { init(); }

    ConcreteRawReader(uint64_t length, zxdec_raw::ReadAt read_at)
        : callback_(std::move(read_at)),
          archive_(std::make_unique<rw::Archive>(length, [this](uint64_t at, std::span<rw::Byte> dst) {
              std::lock_guard lock(cb_mutex_);
              callback_(at, dst);
          })) { init(); }

    zxdec_raw_info info() const noexcept override { return info_; }

    const std::vector<uint16_t>& linearization_table() const noexcept override {
        return profile_.linearization;
    }

    void linearize_u16(uint16_t* samples, size_t count) const override {
        if (!count || profile_.linearization.empty()) return;
        profile_.linearize({samples, count});
    }

    void read_u16(const zxdec_rect* region, uint16_t* dst, size_t count, uint32_t threads) const override {
        const auto& s = archive_->h.shape;
        const unsigned workers = std::clamp<unsigned>(threads ? threads : 4u, 1u, 64u);
        if (!region || (region->x == 0 && region->y == 0 && region->width == s.w && region->height == s.h)) {
            const size_t expected = rw::sample_count(s.w, s.h, s.ch);
            rw::need(count >= expected, "ZXRAW output buffer too small");
            archive_->decode(dst, workers);
            return;
        }
        throw zxdec_internal::StatusError(ZXDEC_ERR_UNSUPPORTED, zxdec_profile::raw_crop_error);
    }

    void read_preview_rgb8(uint32_t mode, uint8_t* dst, size_t dst_bytes, uint32_t threads) const override {
        rw::need(mode == ZXDEC_RAW_PREVIEW_HALF || mode == ZXDEC_RAW_PREVIEW_MALVAR, "Invalid ZXRAW preview mode");
        const bool full = (mode == ZXDEC_RAW_PREVIEW_MALVAR);
        const auto g = rw::geometry(archive_->h.shape, profile_, full);
        const size_t need_bytes = size_t(g.width()) * size_t(g.height()) * 3u;
        rw::need(dst_bytes >= need_bytes, "ZXRAW preview buffer too small");
        const unsigned workers = std::clamp<unsigned>(threads ? threads : 4u, 1u, 64u);
        rw::decode_preview(*archive_, profile_, full, dst, workers);
    }

private:
    void init() {
        const auto& h = archive_->h;
        profile_ = archive_->profile(1u);
        info_ = {};
        info_.version = h.version;
        info_.width = h.shape.w;
        info_.height = h.shape.h;
        info_.channels = h.shape.ch;
        info_.bit_depth = h.bits;
        info_.is_bayer = h.shape.bayer ? 1u : 0u;
        for (size_t i = 0; i < 4; ++i) info_.cfa[i] = h.shape.cfa[i];
        info_.orientation = profile_.orientation;
        info_.has_preview = (h.shape.bayer && profile_.valid && !(h.version == 1 && h.flags == 2)) ? 1u : 0u;
        info_.baseline_exposure = std::isfinite(profile_.baseline_exposure) ? profile_.baseline_exposure : 0.f;
        if (info_.has_preview) {
            const auto gh = rw::geometry(h.shape, profile_, false);
            const auto gf = rw::geometry(h.shape, profile_, true);
            info_.half_width = gh.width();
            info_.half_height = gh.height();
            info_.full_width = gf.width();
            info_.full_height = gf.height();
        }
    }

    zxdec_raw::ReadAt callback_;
    mutable std::mutex cb_mutex_;
    std::unique_ptr<rw::Archive> archive_;
    rw::Profile profile_;
    zxdec_raw_info info_{};
};

std::unique_ptr<zxdec_raw::RawReader> open_file(const std::filesystem::path& path) {
    return std::make_unique<ConcreteRawReader>(path);
}
std::unique_ptr<zxdec_raw::RawReader> open_memory(std::span<const uint8_t> memory) {
    return std::make_unique<ConcreteRawReader>(memory);
}
std::unique_ptr<zxdec_raw::RawReader> open_callbacks(uint64_t total_size, zxdec_raw::ReadAt read_at) {
    return std::make_unique<ConcreteRawReader>(total_size, std::move(read_at));
}

} // namespace ZXDEC_RAW_NS
