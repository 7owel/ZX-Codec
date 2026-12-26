// SPDX-License-Identifier: Apache-2.0
#pragma once

// The WASI reactor has one caller. Scratch persists for its instance lifetime.
#if defined(ZX_WASM_SINGLE_THREAD)
#define ZX_LOCAL_SCRATCH static
#elif defined(ZX_NO_THREAD_LOCAL_SCRATCH)
#define ZX_LOCAL_SCRATCH
#else
#define ZX_LOCAL_SCRATCH static thread_local
#endif
