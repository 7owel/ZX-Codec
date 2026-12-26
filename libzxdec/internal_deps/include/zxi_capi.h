// SPDX-License-Identifier: Apache-2.0
// Pure read-only internal C API declarations for ZXI / ZXIL v1 decoding inside libzxdec.
#ifndef ZXI_CAPI_H
#define ZXI_CAPI_H

#include <stddef.h>
#include <stdint.h>
#include "zx_image_metadata.h"

#if defined(_WIN32) && !defined(ZXI_STATIC)
#  if defined(ZXI_BUILD_DLL)
#    define ZXI_API __declspec(dllexport)
#  else
#    define ZXI_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && !defined(ZX_INTERNAL_COMPONENT_ABI)
#  define ZXI_API __attribute__((visibility("default")))
#else
#  define ZXI_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ZXI_ABI_VERSION 1u

typedef int32_t zxi_status;
enum {
    ZXI_OK = 0, ZXI_INVALID_ARGUMENT = 1, ZXI_UNSUPPORTED = 2,
    ZXI_CORRUPT = 3, ZXI_IO_ERROR = 4, ZXI_OUT_OF_MEMORY = 5,
    ZXI_BUFFER_TOO_SMALL = 6, ZXI_NOT_FOUND = 7, ZXI_AMBIGUOUS = 8,
    ZXI_INTERNAL_ERROR = 9
};

enum { ZXI_FAST = 0, ZXI_COMPACT = 1 };
enum { ZXI_ALPHA_NONE = 0, ZXI_ALPHA_ASSOCIATED = 1, ZXI_ALPHA_STRAIGHT = 2 };

typedef struct zxi_options {
    uint32_t effort;
    uint32_t threads;
    uint32_t stripe_rows;
} zxi_options;

typedef struct zxi_rect { uint32_t x, y, width, height; } zxi_rect;
typedef struct zxi_buffer { void *data; size_t size; } zxi_buffer;
typedef struct zxi_bytes_view { const void *data; size_t size; } zxi_bytes_view;

typedef struct zxi_image_info {
    uint32_t width, height, channels, depth, alpha, stripe_rows;
    uint64_t icc_size;
} zxi_image_info;

typedef struct zxi_image {
    zxi_image_info info;
    zxi_buffer pixels, icc;
} zxi_image;

typedef struct zxi_read_stats {
    uint64_t metadata_bytes, payload_bytes;
    uint32_t stripes_read, stripes_total;
} zxi_read_stats;

typedef struct zxi_reader zxi_reader;

ZXI_API uint32_t zxi_abi_version(void);
ZXI_API const char *zxi_status_string(zxi_status status);
ZXI_API const char *zxi_last_error(void);
ZXI_API void zxi_buffer_release(zxi_buffer *buffer);
ZXI_API void zxi_image_release(zxi_image *image);

ZXI_API zxi_status zxi_open_memory(const void *data, size_t size, zxi_reader **reader);
ZXI_API zxi_status zxi_open_file(const char *utf8_path, zxi_reader **reader);
ZXI_API void zxi_close(zxi_reader *reader);
ZXI_API zxi_status zxi_get_info(const zxi_reader *reader, zxi_image_info *info);
ZXI_API zxi_status zxi_get_icc(const zxi_reader *reader, zxi_bytes_view *icc);
ZXI_API zxi_status zxi_get_display_metadata(const zxi_reader *reader, zx_image_metadata *metadata);

ZXI_API zxi_status zxi_read(const zxi_reader *reader, const zxi_rect *region,
                            const zxi_options *options, zxi_image *image, zxi_read_stats *stats);
ZXI_API zxi_status zxi_read_into(const zxi_reader *reader, const zxi_rect *region,
                                 const zxi_options *options, void *pixels, size_t pixel_size,
                                 size_t row_stride, zxi_read_stats *stats);
ZXI_API zxi_status zxi_decode_memory(const void *data, size_t size, const zxi_rect *region,
                                     const zxi_options *options, zxi_image *image,
                                     zxi_read_stats *stats);
ZXI_API zxi_status zxi_decode_file(const char *utf8_path, const zxi_rect *region,
                                   const zxi_options *options, zxi_image *image,
                                   zxi_read_stats *stats);

enum { ZXI_BLEND_NORMAL = 0, ZXI_BLEND_MULTIPLY = 1, ZXI_BLEND_SCREEN = 2,
       ZXI_BLEND_OVERLAY = 3 };
#define ZXI_PREVIEW_INDEX UINT32_MAX

typedef struct zxi_layers_info {
    uint32_t width, height, depth, layer_count, has_preview;
    uint64_t icc_size;
} zxi_layers_info;

typedef struct zxi_layer_info {
    const char *name;
    zxi_rect bounds, stored_bounds;
    uint32_t channels, depth, alpha, opacity, blend, visible;
    uint64_t payload_offset, payload_size;
} zxi_layer_info;

typedef struct zxi_layers_reader zxi_layers_reader;

ZXI_API zxi_status zxi_layers_open_memory(const void *data, size_t size, zxi_layers_reader **reader);
ZXI_API zxi_status zxi_layers_open_file(const char *utf8_path, zxi_layers_reader **reader);
ZXI_API void zxi_layers_close(zxi_layers_reader *reader);
ZXI_API zxi_status zxi_layers_get_info(const zxi_layers_reader *reader, zxi_layers_info *info);
ZXI_API zxi_status zxi_layers_get_icc(const zxi_layers_reader *reader, zxi_bytes_view *icc);
ZXI_API zxi_status zxi_layers_get_layer(const zxi_layers_reader *reader, uint32_t index,
                                       zxi_layer_info *info);
ZXI_API zxi_status zxi_layers_find(const zxi_layers_reader *reader, const char *utf8_name,
                                   uint32_t *index);
ZXI_API zxi_status zxi_layers_read(const zxi_layers_reader *reader, uint32_t index,
                                   const zxi_rect *region, const zxi_options *options,
                                   zxi_image *image, zxi_read_stats *stats);
ZXI_API zxi_status zxi_layers_read_into(const zxi_layers_reader *reader, uint32_t index,
                                        const zxi_rect *region, const zxi_options *options,
                                        void *pixels, size_t pixel_size, size_t row_stride,
                                        zxi_read_stats *stats);
ZXI_API zxi_status zxi_layers_read_all(const zxi_layers_reader *reader,
                                       const zxi_options *options, zxi_image *images,
                                       size_t image_count);

#ifdef __cplusplus
}
#endif
#endif
