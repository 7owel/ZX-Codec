// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include <zstd.h>
#include "../../tile/read_pool.hpp"

namespace zxv1 {
class Workspace {
public:
    uint8_t* reserve(size_t size) {
        if (size > capacity_) {
            bytes_ = std::make_unique_for_overwrite<uint8_t[]>(size);
            capacity_ = size;
        }
        return bytes_.get();
    }
    size_t capacity() const noexcept { return capacity_; }
    void reset() noexcept {
        bytes_.reset();
        capacity_ = 0;
    }
private:
    std::unique_ptr<uint8_t[]> bytes_;
    size_t capacity_{};
};

// One active frame/plane worker has exclusive use. Only capacity survives a
// frame boundary. Directory cursors, predictors and mapped pointers are local.
struct FrameDecodeScratch {
    Workspace residual;
    Workspace bands;
    std::vector<uint8_t> rows;
    std::vector<int16_t> dc;
    std::vector<uint16_t> stripe;
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context{nullptr, ZSTD_freeDCtx};

    ZSTD_DCtx* decompressor() {
        if (!context) context.reset(ZSTD_createDCtx());
        if (!context) throw std::bad_alloc();
        return context.get();
    }
};
struct ReaderDecodeScratch {
    std::array<FrameDecodeScratch, 4> planes;
    zx_tile::WorkPool plane_pool;
    std::array<zx_tile::WorkPool, 4> stripe_pools;
};
}
