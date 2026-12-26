// SPDX-License-Identifier: Apache-2.0
// Pure read-only internal C API declarations for ZXV1 decoding inside libzxdec.
#ifndef ZXV1_CAPI_H
#define ZXV1_CAPI_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(ZXV1_BUILD_DLL)
#define ZXV1_API __declspec(dllexport)
#elif defined(_WIN32) && defined(ZXV1_USE_DLL)
#define ZXV1_API __declspec(dllimport)
#elif defined(__GNUC__) && !defined(_WIN32)
#define ZXV1_API __attribute__((visibility("default")))
#else
#define ZXV1_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ZXV1_ABI_VERSION 1u
#define ZXV1_CONTAINER_VERSION 1u
typedef int32_t zxv1_status;
enum {
    ZXV1_OK = 0, ZXV1_INVALID_ARGUMENT = 1, ZXV1_BAD_DATA = 2,
    ZXV1_IO_ERROR = 3, ZXV1_OUT_OF_MEMORY = 4, ZXV1_INVALID_STATE = 5,
    ZXV1_BUFFER_TOO_SMALL = 6, ZXV1_INTERNAL_ERROR = 7,
    ZXV1_UNSUPPORTED = 8
};

typedef struct zxv1_video {
    uint32_t width, height, time_num, time_den;
    char pix_fmt[24], color_range[24], color_primaries[24], color_transfer[24];
    char color_space[24], chroma_location[24], alpha_mode[24];
} zxv1_video;

typedef struct zxv1_time { int64_t pts, duration; } zxv1_time;
typedef struct zxv1_timecode {
    uint32_t rate_num, rate_den, start_frame, drop_frame;
} zxv1_timecode;
typedef struct zxv1_pcm {
    uint32_t rate, channels, bits;
    int64_t start_sample;
    uint64_t samples;
    char layout[24];
} zxv1_pcm;

#ifndef ZX_ZXV1_READER_TYPEDEF
#define ZX_ZXV1_READER_TYPEDEF
typedef struct zxv1_reader zxv1_reader;
#endif
typedef struct zxv1_frame_pool zxv1_frame_pool;
typedef struct zxv1_batch zxv1_batch;
typedef struct zxv1_batch_item {
    const zxv1_reader *reader;
    uint64_t frame;
} zxv1_batch_item;

ZXV1_API uint32_t zxv1_abi_version(void);
ZXV1_API uint32_t zxv1_container_version(void);
ZXV1_API const char *zxv1_version_string(void);
ZXV1_API const char *zxv1_last_error(void);
ZXV1_API const char *zxv1_status_string(zxv1_status status);

ZXV1_API zxv1_status zxv1_frame_size(const zxv1_video *video, size_t *bytes);
ZXV1_API zxv1_status zxv1_decode_frame(const zxv1_video *video, const void *packet,
                                       size_t packet_size, void *raw, size_t capacity,
                                       uint32_t plane_workers);

ZXV1_API zxv1_status zxv1_reader_open(const char *path, zxv1_reader **out);
ZXV1_API void zxv1_reader_close(zxv1_reader *reader);
ZXV1_API zxv1_status zxv1_reader_info(const zxv1_reader *reader, zxv1_video *video,
                                      uint64_t *frame_count);
ZXV1_API zxv1_status zxv1_reader_time(const zxv1_reader *reader, uint64_t index, zxv1_time *out);
ZXV1_API zxv1_status zxv1_reader_decode(const zxv1_reader *reader, uint64_t index,
                                        void *raw, size_t capacity, uint32_t plane_workers);
ZXV1_API zxv1_status zxv1_reader_master(const zxv1_reader *reader, zxv1_timecode *timecode,
                                        char reel_utf8[256], uint32_t *pcm_tracks);
ZXV1_API zxv1_status zxv1_reader_pcm_info(const zxv1_reader *reader, uint32_t index, zxv1_pcm *out);
ZXV1_API zxv1_status zxv1_reader_pcm_read(const zxv1_reader *reader, uint32_t index,
                                          uint64_t first_sample, uint64_t sample_count,
                                          void *out, size_t capacity);

ZXV1_API zxv1_status zxv1_pool_create(uint32_t slots, zxv1_frame_pool **out);
ZXV1_API zxv1_status zxv1_pool_decode(zxv1_frame_pool *pool, uint32_t slot,
                                      const zxv1_reader *reader, uint64_t index,
                                      uint32_t plane_workers, const uint8_t **pixels, size_t *size);
ZXV1_API void zxv1_pool_free(zxv1_frame_pool *pool);

ZXV1_API zxv1_status zxv1_batch_create(uint32_t workers, zxv1_batch **out);
ZXV1_API zxv1_status zxv1_read_frames_batch(zxv1_batch *batch, const zxv1_batch_item *items,
                                           size_t count, void *raw, size_t capacity, size_t frame_stride);
ZXV1_API void zxv1_batch_free(zxv1_batch *batch);

#ifdef __cplusplus
}
#endif
#endif
