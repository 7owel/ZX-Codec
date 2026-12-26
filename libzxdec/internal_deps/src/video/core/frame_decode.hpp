// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

namespace zxv1 {

struct UnsupportedError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct DecodeStats {
    uint64_t setup_ns{}, entropy_ns{}, transform_ns{};
};

struct Plane {
    uint32_t width;
    uint32_t height;
    bool green_difference = false; // Channel difference flag for B/R in planar G,B,R,[A].
};

struct FrameDecodeScratch;
struct ReaderDecodeScratch;
#include "frame_api_decode.inc"

}
