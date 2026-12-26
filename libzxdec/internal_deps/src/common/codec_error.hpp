// SPDX-License-Identifier: Apache-2.0
#pragma once
#if defined(ZX_WASM_SINGLE_THREAD)
extern "C" [[noreturn]] __attribute__((import_module("studio"), import_name("fail")))
void zx_fail(const char* message);
#else
#include <stdexcept>
#endif

namespace zx_codec_error {
[[noreturn]] inline void fail(const char* message) {
#if defined(ZX_WASM_SINGLE_THREAD)
    zx_fail(message);
#else
    throw std::runtime_error(message);
#endif
}
[[noreturn]] inline void invalid(const char* message) {
#if defined(ZX_WASM_SINGLE_THREAD)
    zx_fail(message);
#else
    throw std::invalid_argument(message);
#endif
}
}
