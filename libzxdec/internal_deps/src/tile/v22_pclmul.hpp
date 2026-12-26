// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>

namespace zx_v22_avx2 {
// The input and result are the running CRC state before the final complement.
uint32_t crc32_pclmul(uint32_t init_crc, const uint8_t* data, std::size_t len);
}
