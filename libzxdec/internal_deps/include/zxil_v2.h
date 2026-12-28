// SPDX-License-Identifier: Apache-2.0
// Pure read-only internal C API declarations for ZXIL v2/v2.2 decoding inside libzxdec.
#ifndef ZXIL_V2_H
#define ZXIL_V2_H

#include <stddef.h>
#include <stdint.h>
#include "zx_image_metadata.h"

#if defined(__GNUC__) && !defined(_WIN32) && !defined(ZX_INTERNAL_COMPONENT_ABI)
#define ZXIL_V2_API __attribute__((visibility("default")))
#else
#define ZXIL_V2_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ZXIL_PREVIEW UINT32_MAX
enum zxil_result {
    ZXIL_SUCCESS = 0, ZXIL_INVALID_DATA = 1, ZXIL_UNSUPPORTED_MODE = 2,
    ZXIL_READ_ERROR = 3, ZXIL_OUT_OF_MEMORY = 4
};
enum zxil_sample { ZXIL_U8 = 1, ZXIL_U16 = 2, ZXIL_F16 = 3 };
enum zxil_blend { ZXIL_NORMAL = 0, ZXIL_MULTIPLY = 1, ZXIL_SCREEN = 2, ZXIL_OVERLAY = 3 };

typedef struct zxil_reader zxil_reader;

typedef struct zxil_document {
    uint32_t version, width, height, layer_count, has_preview, tile_size;
    uint64_t file_bytes, open_read_bytes;
} zxil_document;

typedef struct zxil_layer {
    int32_t x, y;
    uint32_t width, height, channels, sample, opacity, blend, visible, levels;
    const char *name;
    int32_t stored_x, stored_y;
    uint32_t stored_width, stored_height;
} zxil_layer;

typedef struct zxil_io {
    uint64_t directory_bytes, payload_bytes;
    uint32_t tile_count;
} zxil_io;

ZXIL_V2_API const char *zxil_error(void);
ZXIL_V2_API int zxil_open(const char *path, zxil_reader **out);
ZXIL_V2_API int zxil_open_memory(const void *data, size_t size, zxil_reader **out);
ZXIL_V2_API void zxil_close(zxil_reader *reader);
ZXIL_V2_API int zxil_info(zxil_reader *reader, zxil_document *out);
ZXIL_V2_API int zxil_get_layer(zxil_reader *reader, uint32_t layer, zxil_layer *out);
ZXIL_V2_API int zxil_get_icc(zxil_reader *reader, const void **data, size_t *size);
ZXIL_V2_API int zxil_get_display_metadata(zxil_reader *reader, zx_image_metadata *metadata);
ZXIL_V2_API int zxil_level_size(zxil_reader *reader, uint32_t layer, uint32_t level,
                                uint32_t *width, uint32_t *height);
ZXIL_V2_API int zxil_crop(zxil_reader *reader, uint32_t layer, uint32_t level,
                          uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                          void *dst, size_t dst_bytes, zxil_io *io);
ZXIL_V2_API int zxil_crop_threads(zxil_reader *reader, uint32_t layer, uint32_t level,
                                  uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                  void *dst, size_t dst_bytes, zxil_io *io, uint32_t threads);
ZXIL_V2_API void zxil_profile(int enable, uint64_t *out);
ZXIL_V2_API void zxil_profile_workers(uint64_t *out);

#ifdef __cplusplus
}
#endif
#endif
