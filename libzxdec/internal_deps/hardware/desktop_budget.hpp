// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zx_hw_profile.h"
#include <mutex>

namespace zx_graphics {
inline const zx_hw::Profile& startup_profile() {
    static zx_hw::Profile profile;
    static std::once_flag once;
    std::call_once(once,[] {
        try { profile=zx_hw::detect(); }
        catch (const std::bad_alloc&) { profile=zx_hw::memory_profile(); }
    });
    return profile;
}
inline uint64_t tile_budget(uint64_t budget) {
    return std::min<uint64_t>(160*zx_hw::MiB,budget/32);
}
}
