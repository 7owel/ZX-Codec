// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../include/zx_hw_profile.h"

namespace zx {
inline constexpr uint32_t worker_limit = 64;
inline uint32_t available_physical_workers() { return zx_hw::detect().workers; }
inline uint32_t workers_or_auto(uint32_t requested) {
    // Positive counts are a caller-specified upper bound (including an
    // already-negotiated parent pool). Never rediscover the topology per tile.
    if (requested) {
        if (requested == 1) return 1;
        const auto ceiling = zx_hw::env_limit("ZX_WORKERS");
        const auto memory = zx_hw::memory_profile().budget_bytes;
        const auto limit = std::max<uint64_t>(1, memory / (64 * zx_hw::MiB));
        return uint32_t(std::min<uint64_t>({requested, ceiling ? ceiling : requested, limit}));
    }
    return available_physical_workers();
}
}
