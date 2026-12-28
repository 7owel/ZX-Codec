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

    void read_rows(const zxdec_rect* region, void* dst, size_t bytes,
                   size_t row_stride, uint32_t threads) const override {
        const auto& h = archive_->h;
        const auto& s = h.shape;
        const auto r = region ? *region : zxdec_rect{0, 0, s.w, s.h};
        zxdec_internal::require(r.width && r.height && r.x < s.w && r.y < s.h &&
                                r.width <= s.w - r.x && r.height <= s.h - r.y,
                                ZXDEC_ERR_INVALID_ARGUMENT, "ZXRAW region out of bounds");
        const size_t samples = size_t(r.width) * s.ch;
        const size_t tight = samples * sizeof(uint16_t);
        const size_t stride = row_stride ? row_stride : tight;
        zxdec_internal::require(stride >= tight &&
                                (r.height == 1 || stride <= (SIZE_MAX - tight) / (r.height - 1)),
                                ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXRAW row stride");
        zxdec_internal::require(bytes >= (r.height - 1) * stride + tight,
                                ZXDEC_ERR_BUFFER_TOO_SMALL, "ZXRAW output buffer too small");
        const unsigned workers = std::clamp<unsigned>(threads ? threads : 4u, 1u, 64u);
        const bool full = r.width == s.w && r.height == s.h;
        if (full && stride == tight && reinterpret_cast<uintptr_t>(dst) % alignof(uint16_t) == 0) {
            archive_->decode(static_cast<uint16_t*>(dst), workers);
            return;
        }
        if (full) archive_->preflight();
        const size_t first = r.y / h.strip;
        const size_t last = (r.y + r.height - 1) / h.strip;
        // unpack_strip checks each requested mode. A partial read never
        // probes unrelated strips. Restore at the original CFA coordinates.
        rw::parallel(last - first + 1, workers, [&](size_t part) {
            const size_t i = first + part;
            const auto ranked = archive_->unpack_strip(i);
            const auto top = static_cast<uint32_t>(i * h.strip);
            const auto bottom = std::min(top + h.strip, r.y + r.height);
            rw::Words row(samples);
            for (auto y = std::max(top, r.y); y < bottom; ++y) {
                const size_t off = (size_t(y - top) * s.w + r.x) * s.ch;
                rw::restore_row(s, archive_->maps, r.x, y, r.width, ranked.data() + off, row.data());
                std::memcpy(static_cast<uint8_t*>(dst) + size_t(y - r.y) * stride, row.data(), tight);
            }
        });
    }

    void read_preview_rgb8(uint32_t mode, uint8_t* dst, size_t dst_bytes, uint32_t threads) const override {
        zxdec_internal::require(mode == ZXDEC_RAW_PREVIEW_HALF || mode == ZXDEC_RAW_PREVIEW_MALVAR,
                                ZXDEC_ERR_INVALID_ARGUMENT, "Invalid ZXRAW preview mode");
        zxdec_internal::require(info_.has_preview != 0u, ZXDEC_ERR_UNSUPPORTED,
                                "ZXRAW preview unavailable for this archive");
        const bool full = (mode == ZXDEC_RAW_PREVIEW_MALVAR);
        const auto g = rw::geometry(archive_->h.shape, profile_, full);
        const size_t need_bytes = zxdec_internal::mul_checked(
            zxdec_internal::mul_checked(g.width(), g.height(), "ZXRAW preview pixel count overflow"),
            3u, "ZXRAW preview byte count overflow");
        zxdec_internal::require(dst_bytes >= need_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                                "ZXRAW preview buffer too small");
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
