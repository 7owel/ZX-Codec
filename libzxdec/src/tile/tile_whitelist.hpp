// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "public_profile.hpp"
#include <stdexcept>

namespace zx {

struct UnsupportedModeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline void require_whitelisted_mode(unsigned mode) {
    if (!zxdec_profile::zxil_mode_allowed(mode)) {
        throw UnsupportedModeError(zxdec_profile::strict_read_error);
    }
}

} // namespace zx
