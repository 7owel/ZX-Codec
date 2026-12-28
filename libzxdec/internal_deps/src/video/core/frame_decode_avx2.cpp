// SPDX-License-Identifier: Apache-2.0
// Keep the vector decode backend and its inline helpers in their own namespace.
#include "frame_decode_avx2.hpp"
#include "decode_scratch.hpp"
#include "joining_thread.hpp"
namespace zxv1_avx2 {
using zxv1::Workspace;
using zxv1::JoiningThread;
using zxv1::UnsupportedError;
}
#undef zxv1
#define zxv1 zxv1_avx2
#define ZXV1_NATIVE_AVX2
#include "frame_decode.cpp"
