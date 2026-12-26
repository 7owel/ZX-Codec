// SPDX-License-Identifier: Apache-2.0
#ifndef ZX_IMAGE_METADATA_H
#define ZX_IMAGE_METADATA_H

#include <stdint.h>

enum { ZX_IMAGE_CICP = 1, ZX_IMAGE_WINDOW = 2 };

/* A getter returns flags=0 if no display metadata is present. CICP is ordered
 * as primaries, transfer, matrix, full range (0 or 1). Window values describe
 * 16-bit grayscale storage. valid_bits=0 uses all 16 bits; otherwise the
 * samples are right-aligned. is_signed selects two's-complement samples. */
typedef struct zx_image_metadata {
    uint32_t flags;
    uint8_t cicp[4];
    uint8_t valid_bits, is_signed;
    double window_width, window_center;
} zx_image_metadata;

#endif
