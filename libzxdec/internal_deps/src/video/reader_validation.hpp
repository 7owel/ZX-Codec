// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxv1_capi.h"

namespace zxv1 {
// The unified gateway validates the full directory when opening a clip.
zxv1_status validate_index(const zxv1_reader* reader);
}
