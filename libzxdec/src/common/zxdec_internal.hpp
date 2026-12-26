// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxdec/zxdec.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace zxdec_internal {

struct StatusError : std::runtime_error {
    zxdec_status code;
    StatusError(zxdec_status st, const char* msg) : std::runtime_error(msg), code(st) {}
};

inline void require(bool ok, zxdec_status code, const char* msg) {
    if (!ok) throw StatusError(code, msg);
}

inline uint32_t resolve_threads(uint32_t requested, uint32_t cap = 64u) noexcept {
    if (requested > 0u) return std::min(requested, cap);
    const unsigned hw = std::thread::hardware_concurrency();
    const uint32_t auto_n = hw ? static_cast<uint32_t>(hw) : 4u;
    return std::clamp(auto_n, 1u, std::min(cap, 16u));
}

inline size_t mul_checked(size_t a, size_t b, const char* msg = "Buffer size overflow") {
    require(!a || b <= SIZE_MAX / a, ZXDEC_ERR_UNSUPPORTED, msg);
    return a * b;
}

inline size_t add_checked(size_t a, size_t b, const char* msg = "Buffer size overflow") {
    require(b <= SIZE_MAX - a, ZXDEC_ERR_UNSUPPORTED, msg);
    return a + b;
}

inline size_t mul_add_checked(size_t count, size_t stride, size_t extra,
                              const char* msg = "Buffer size overflow") {
    return add_checked(mul_checked(count, stride, msg), extra, msg);
}

inline uint64_t mul_checked_u64(uint64_t a, uint64_t b, const char* msg = "Offset overflow") {
    require(!a || b <= UINT64_MAX / a, ZXDEC_ERR_UNSUPPORTED, msg);
    return a * b;
}

inline size_t checked_size_t(uint64_t v, const char* msg = "Size exceeds address space") {
    require(v <= static_cast<uint64_t>(SIZE_MAX), ZXDEC_ERR_UNSUPPORTED, msg);
    return static_cast<size_t>(v);
}

} // namespace zxdec_internal
