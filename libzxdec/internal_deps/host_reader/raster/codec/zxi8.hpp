// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "zxi16.hpp"
namespace zx8 {
using zx16::Byte;
using zx16::Bytes;
void decode_stripe(std::span<const Byte>, std::span<Byte>, unsigned, unsigned, unsigned, Byte);
bool has_avx2();
void context_avx2(const Byte*, unsigned, unsigned, Byte*);
void unpack_avx2(const Byte*, Byte*, unsigned, unsigned, unsigned);
}
