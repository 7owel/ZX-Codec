/* SPDX-License-Identifier: Apache-2.0 */
#ifndef REF_ZSTD_CALLBACK_H
#define REF_ZSTD_CALLBACK_H
#include "zx_zxi_ref.h"

int ref_zstd(void *opaque, const uint8_t *src, size_t size,
             uint8_t *dst, size_t capacity, size_t *written);
#endif
