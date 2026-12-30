// SPDX-License-Identifier: Apache-2.0
#ifndef ZXDEC_H
#define ZXDEC_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#  if defined(ZXDEC_STATIC)
#    define ZXDEC_API
#  elif defined(ZXDEC_BUILD_DLL)
#    define ZXDEC_API __declspec(dllexport)
#  else
#    define ZXDEC_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ZXDEC_API __attribute__((visibility("default")))
#else
#  define ZXDEC_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ZXDEC_ABI_VERSION 1u
#define ZXDEC_VERSION_MAJOR 2u
#define ZXDEC_VERSION_MINOR 2u
#define ZXDEC_VERSION_PATCH 2u
#define ZXDEC_LAYER_PREVIEW UINT32_MAX

/* Status code semantics:
 *   - ZXDEC_OK (0): Operation succeeded. Note that 2D/HDR/video/RAW containers
 *     do not embed a mandatory payload CRC (whereas .z3 enforces 3-tier CRC-32
 *     and .zxil v2.2 supports optional CRC-32); verify storage/transfer
 *     integrity externally when end-to-end bit-flip detection is required.
 *   - ZXDEC_ERR_INVALID_ARGUMENT (1): NULL pointer, zero/out-of-bounds region,
 *     non-zero row_stride smaller than a tight row, invalid axis/index, or
 *     insufficient probe bytes.
 *   - ZXDEC_ERR_UNSUPPORTED (2): Unrecognized magic, format mismatch for a
 *     format-specific call, legacy/non-public bitstream mode,
 *     or unsupported header dimensions/bit depth.
 *   - ZXDEC_ERR_CORRUPT (3): Truncated payload, invalid entropy stream,
 *     inconsistent tile/brick directory, or malformed bitstream structure.
 *   - ZXDEC_ERR_IO (4): File open/read failure or nonzero zxdec_read_at_fn return.
 *   - ZXDEC_ERR_OUT_OF_MEMORY (5): Host memory allocation failure.
 *   - ZXDEC_ERR_BUFFER_TOO_SMALL (6): Caller-supplied dst_bytes/capacity is
 *     smaller than the required output size. Functions accepting dst_bytes
 *     allow dst_bytes >= required_bytes and write only the required prefix.
 *   - ZXDEC_ERR_NOT_FOUND (7): Requested optional metadata/item is absent.
 *   - ZXDEC_ERR_INTERNAL (8): Unexpected internal error. */
typedef int32_t zxdec_status;
enum {
    ZXDEC_OK = 0,
    ZXDEC_ERR_INVALID_ARGUMENT = 1,
    ZXDEC_ERR_UNSUPPORTED = 2,
    ZXDEC_ERR_CORRUPT = 3,
    ZXDEC_ERR_IO = 4,
    ZXDEC_ERR_OUT_OF_MEMORY = 5,
    ZXDEC_ERR_BUFFER_TOO_SMALL = 6,
    ZXDEC_ERR_NOT_FOUND = 7,
    ZXDEC_ERR_INTERNAL = 8
};

typedef uint32_t zxdec_format;
enum {
    ZXDEC_FORMAT_UNKNOWN = 0,
    ZXDEC_FORMAT_ZXI = 1,
    ZXDEC_FORMAT_ZXIL = 2,
    ZXDEC_FORMAT_ZXF = 3,
    ZXDEC_FORMAT_ZXV1 = 4,
    ZXDEC_FORMAT_ZXRAW = 5,
    ZXDEC_FORMAT_ZXV3D = 6
};

enum {
    ZXDEC_SIMD_AVX2 = 1u << 0,
    ZXDEC_SIMD_F16C = 1u << 1,
    ZXDEC_SIMD_FMA = 1u << 2,
    ZXDEC_SIMD_AVX512 = 1u << 3,
    ZXDEC_SIMD_BMI2 = 1u << 4,
    ZXDEC_SIMD_PCLMUL = 1u << 5,
    ZXDEC_SIMD_NEON = 1u << 6
};

enum {
    ZXDEC_SAMPLE_U8 = 1,
    ZXDEC_SAMPLE_U16 = 2,
    ZXDEC_SAMPLE_F16 = 3,
    ZXDEC_SAMPLE_F32 = 4,
    ZXDEC_SAMPLE_U32 = 5,
    ZXDEC_SAMPLE_I16 = 6
};

enum {
    ZXDEC_ALPHA_NONE = 0,
    ZXDEC_ALPHA_ASSOCIATED = 1,
    ZXDEC_ALPHA_STRAIGHT = 2
};

enum {
    ZXDEC_BLEND_NORMAL = 0,
    ZXDEC_BLEND_MULTIPLY = 1,
    ZXDEC_BLEND_SCREEN = 2,
    ZXDEC_BLEND_OVERLAY = 3
};

enum {
    ZXDEC_META_CICP = 1u << 0,
    ZXDEC_META_WINDOW = 1u << 1
};

enum {
    ZXDEC_HDR_UINT = 0,
    ZXDEC_HDR_HALF = 1,
    ZXDEC_HDR_FLOAT = 2
};

enum {
    ZXDEC_RAW_PREVIEW_HALF = 0,
    ZXDEC_RAW_PREVIEW_MALVAR = 1
};

typedef uint32_t zxdec_volume_axis;
enum {
    ZXDEC_AXIS_XY = 0,
    ZXDEC_AXIS_XZ = 1,
    ZXDEC_AXIS_YZ = 2
};

enum {
    ZXDEC_VOL_KIND_B48 = 1,
    ZXDEC_VOL_KIND_B64 = 2,
    ZXDEC_VOL_KIND_B48SOLO = 3,
    ZXDEC_VOL_KIND_B48ROOT = 4
};

typedef struct zxdec_reader zxdec_reader;
typedef struct zxdec_video_batch zxdec_video_batch;

/* Random-access byte callback. Return 0 on exact read of 'size' bytes, nonzero on I/O failure.
 * For multi-threaded calls, libzxdec serializes callback invocations if required by the format. */
typedef int (*zxdec_read_at_fn)(void *user_data, uint64_t offset, void *dst, size_t size);

typedef struct zxdec_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
} zxdec_rect;

typedef struct zxdec_display_metadata {
    uint32_t flags;
    uint8_t cicp[4];
    uint8_t valid_bits;
    uint8_t is_signed;
    double window_width;
    double window_center;
} zxdec_display_metadata;

typedef struct zxdec_info {
    zxdec_format format;
    uint32_t format_version;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t channels;
    uint32_t bit_depth;
    uint32_t sample_type;
    uint32_t alpha_mode;
    uint32_t layer_count;
    uint32_t has_preview;
    uint32_t tile_size;
    int32_t data_x;
    int32_t data_y;
    int32_t display_x;
    int32_t display_y;
    uint32_t display_width;
    uint32_t display_height;
    uint64_t frame_count;
    uint64_t icc_size;
    uint64_t exr_attributes_size;
    uint64_t edit_tree_size;
} zxdec_info;

typedef struct zxdec_layer_info {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t channels;
    uint32_t sample_type;
    uint32_t opacity;
    uint32_t blend_mode;
    uint32_t visible;
    uint32_t level_count;
    const char *name;
    int32_t stored_x;
    int32_t stored_y;
    uint32_t stored_width;
    uint32_t stored_height;
} zxdec_layer_info;

typedef struct zxdec_hdr_channel {
    const char *name;
    uint32_t type;
    uint32_t p_linear;
} zxdec_hdr_channel;

typedef struct zxdec_hdr_plane_job {
    const zxdec_reader *reader;
    const uint32_t *channels;
    uint32_t channel_count;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint8_t *const *planes;
    const size_t *plane_bytes;
} zxdec_hdr_plane_job;

typedef struct zxdec_raw_info {
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t channels;
    uint32_t bit_depth;
    uint32_t is_bayer;
    uint8_t cfa[4];
    uint32_t orientation;
    uint32_t half_width;
    uint32_t half_height;
    uint32_t full_width;
    uint32_t full_height;
    uint32_t has_preview;
    float baseline_exposure;
} zxdec_raw_info;

typedef struct zxdec_video_info {
    uint32_t width;
    uint32_t height;
    uint32_t time_num;
    uint32_t time_den;
    char pix_fmt[24];
    char color_range[24];
    char color_primaries[24];
    char color_transfer[24];
    char color_space[24];
    char chroma_location[24];
    char alpha_mode[24];
} zxdec_video_info;

typedef struct zxdec_video_time {
    int64_t pts;
    int64_t duration;
} zxdec_video_time;

typedef struct zxdec_video_timecode {
    uint32_t rate_num;
    uint32_t rate_den;
    uint32_t start_frame;
    uint32_t drop_frame;
} zxdec_video_timecode;

typedef struct zxdec_video_pcm_info {
    uint32_t rate;
    uint32_t channels;
    uint32_t bits;
    int64_t start_sample;
    uint64_t samples;
    char layout[24];
} zxdec_video_pcm_info;

typedef struct zxdec_video_batch_item {
    const zxdec_reader *reader;
    uint64_t frame_index;
} zxdec_video_batch_item;

typedef struct zxdec_volume_info {
    uint32_t depth;
    uint32_t height;
    uint32_t width;
    uint32_t kind;
    uint32_t brick_depth;
    uint32_t brick_height;
    uint32_t brick_width;
    uint32_t brick_count;
    uint64_t directory_bytes;
} zxdec_volume_info;

typedef struct zxdec_volume_roi {
    uint32_t z;
    uint32_t y;
    uint32_t x;
    uint32_t depth;
    uint32_t height;
    uint32_t width;
} zxdec_volume_roi;

/* --- Library Info & Diagnostics ---
 * zxdec_version_string() and zxdec_status_string() return static immutable
 * NUL-terminated strings.
 * zxdec_last_error() returns a thread-local NUL-terminated diagnostic string
 * valid until the next zxdec_* call on the calling thread; copy if needed. */
ZXDEC_API uint32_t zxdec_abi_version(void);
ZXDEC_API const char *zxdec_version_string(void);
ZXDEC_API uint32_t zxdec_simd_caps(void);
ZXDEC_API uint32_t zxdec_default_threads(void);
ZXDEC_API const char *zxdec_status_string(zxdec_status status);
ZXDEC_API const char *zxdec_last_error(void);

/* --- Format Probing & Unified Reader Lifecycle ---
 * Memory ownership & lifetime contract:
 *   - zxdec_open_memory(): BORROWS the caller-supplied immutable byte range
 *     [data, data + size) zero-copy where supported. The caller MUST keep the
 *     buffer allocated, readable, and unmodified until zxdec_close(reader)
 *     returns. Modifying or freeing the memory earlier causes undefined behavior.
 *   - zxdec_open_callbacks(): BORROWS user_data and read_at until zxdec_close()
 *     returns. libzxdec internally serializes read_at callbacks per reader.
 * Thread-safety contract:
 *   - Independent zxdec_reader handles are fully reentrant and may be used
 *     concurrently from separate threads.
 *   - Serialize calls on each reader, including batch submissions. A reader
 *     may appear more than once in one batch. Internal workers may run in
 *     parallel. Wait for every operation using the reader before closing it. */
ZXDEC_API zxdec_format zxdec_probe_bytes(const void *data, size_t size);
ZXDEC_API zxdec_status zxdec_open_file(const char *utf8_path, zxdec_reader **out);
ZXDEC_API zxdec_status zxdec_open_memory(const void *data, size_t size, zxdec_reader **out);
ZXDEC_API zxdec_status zxdec_open_callbacks(uint64_t total_size, zxdec_read_at_fn read_at,
                                            void *user_data, zxdec_reader **out);
ZXDEC_API void zxdec_close(zxdec_reader *reader);
ZXDEC_API zxdec_format zxdec_get_format(const zxdec_reader *reader);

/* --- Unified Metadata ---
 * Returned pointer lifetime contract:
 *   - Borrowed pointers returned by zxdec_get_icc(), zxdec_get_exr_attributes(),
 *     zxdec_get_edit_tree(), zxdec_layer_info.name, and zxdec_hdr_channel.name
 *     are owned by the zxdec_reader instance and remain valid and immutable
 *     until zxdec_close(reader) is called. Copy the bytes/strings if you need
 *     them to outlive the reader. */
ZXDEC_API zxdec_status zxdec_get_info(const zxdec_reader *reader, zxdec_info *out);
ZXDEC_API zxdec_status zxdec_get_icc(const zxdec_reader *reader, const void **data, size_t *size);
ZXDEC_API zxdec_status zxdec_get_display_metadata(const zxdec_reader *reader,
                                                  zxdec_display_metadata *out);
ZXDEC_API zxdec_status zxdec_get_exr_attributes(const zxdec_reader *reader,
                                                const void **data, size_t *size);
ZXDEC_API zxdec_status zxdec_get_edit_tree(const zxdec_reader *reader,
                                           const void **data, size_t *size);

/* --- OIIO-Style Still / Layered / Tile Decode (ZXI, ZXRAW & ZXIL) ---
 * zxdec_read_image accepts ZXI and original ZXRAW sensor samples (native u16).
 * For ZXRAW the ROI origin is in full sensor coordinates, before orientation,
 * linearization or demosaicing. A partial read checks only intersecting strips.
 * Row-stride contract:
 *   - row_stride == 0 selects tightly packed rows (width * channels * bytes_per_sample).
 *   - row_stride > 0 must be >= tight_row_bytes; bytes in [tight_row_bytes, row_stride)
 *     are never written by libzxdec.
 *   - dst_bytes must be >= required_bytes ((height - 1) * effective_stride + tight_row_bytes);
 *     larger buffers (dst_bytes > required_bytes) are accepted cleanly. */
ZXDEC_API zxdec_status zxdec_read_image(const zxdec_reader *reader, const zxdec_rect *region,
                                        void *dst, size_t dst_bytes, size_t row_stride,
                                        uint32_t threads);
ZXDEC_API zxdec_status zxdec_get_layer_info(const zxdec_reader *reader, uint32_t layer_index,
                                            zxdec_layer_info *out);
ZXDEC_API zxdec_status zxdec_get_level_size(const zxdec_reader *reader, uint32_t layer_index,
                                            uint32_t level, uint32_t *width, uint32_t *height);
ZXDEC_API zxdec_status zxdec_read_layer(const zxdec_reader *reader, uint32_t layer_index,
                                        uint32_t level, const zxdec_rect *region,
                                        void *dst, size_t dst_bytes, size_t row_stride,
                                        uint32_t threads);

/* --- OIIO-Style HDR Multi-Channel Decode (ZXF2; legacy ZXF1 returns ZXDEC_ERR_UNSUPPORTED) --- */
ZXDEC_API zxdec_status zxdec_hdr_get_channel(const zxdec_reader *reader, uint32_t channel_index,
                                             zxdec_hdr_channel *out);
ZXDEC_API zxdec_status zxdec_hdr_read_channels(const zxdec_reader *reader,
                                               const uint32_t *channel_indices,
                                               uint32_t channel_count,
                                               const zxdec_rect *region,
                                               void *dst, size_t dst_bytes, uint32_t threads);
ZXDEC_API zxdec_status zxdec_hdr_read_planes_batch(const zxdec_hdr_plane_job *jobs,
                                                   uint32_t job_count, uint32_t threads);

/* --- OIIO-Style Camera RAW Decode (ZXRAW) --- */
ZXDEC_API zxdec_status zxdec_raw_get_info(const zxdec_reader *reader, zxdec_raw_info *out);
ZXDEC_API zxdec_status zxdec_raw_get_linearization_table(const zxdec_reader *reader,
                                                         uint16_t *dst, size_t capacity,
                                                         size_t *count);
ZXDEC_API zxdec_status zxdec_raw_linearize_u16(const zxdec_reader *reader, uint16_t *samples,
                                               size_t element_count);
/* Original sensor codes, tightly packed. NULL selects the full sensor.
 * For a region supply width * height * channels elements. Use zxdec_read_image
 * for padded rows. Apply zxdec_raw_linearize_u16 separately if desired. */
ZXDEC_API zxdec_status zxdec_raw_read_u16(const zxdec_reader *reader, const zxdec_rect *region,
                                          uint16_t *dst, size_t element_count, uint32_t threads);
ZXDEC_API zxdec_status zxdec_raw_read_preview_rgb8(const zxdec_reader *reader, uint32_t mode,
                                                   uint8_t *dst, size_t dst_bytes,
                                                   uint32_t threads);

/* --- FFmpeg-Style Video Packet, Container, Batch & PCM Decode (ZXV1) ---
 * Pixel outputs above 8 bits require a 2-byte-aligned destination.
 * For batches, frame_stride is in bytes. Zero selects tight packing.
 * A nonzero stride must be at least the frame size and must be even for
 * multiple frames above 8 bits. These alignment rules do not apply to PCM. */
ZXDEC_API zxdec_status zxdec_video_frame_size(const zxdec_video_info *video, size_t *bytes);
ZXDEC_API zxdec_status zxdec_video_decode_packet(const zxdec_video_info *video,
                                                 const void *packet, size_t packet_size,
                                                 void *dst, size_t dst_bytes,
                                                 uint32_t plane_workers);
ZXDEC_API zxdec_status zxdec_video_get_info(const zxdec_reader *reader, zxdec_video_info *video,
                                            uint64_t *frame_count);
ZXDEC_API zxdec_status zxdec_video_get_frame_time(const zxdec_reader *reader, uint64_t frame_index,
                                                  zxdec_video_time *out);
ZXDEC_API zxdec_status zxdec_video_get_mastering(const zxdec_reader *reader,
                                                 zxdec_video_timecode *timecode,
                                                 char reel_utf8[256], uint32_t *pcm_track_count);
ZXDEC_API zxdec_status zxdec_video_get_pcm_info(const zxdec_reader *reader, uint32_t track_index,
                                                zxdec_video_pcm_info *out);
ZXDEC_API zxdec_status zxdec_video_read_pcm(const zxdec_reader *reader, uint32_t track_index,
                                            uint64_t first_sample, uint64_t sample_count,
                                            void *dst, size_t dst_bytes);
ZXDEC_API zxdec_status zxdec_video_read_frame(const zxdec_reader *reader, uint64_t frame_index,
                                              void *dst, size_t dst_bytes, uint32_t plane_workers);
ZXDEC_API zxdec_status zxdec_video_batch_create(uint32_t workers, zxdec_video_batch **out);
ZXDEC_API zxdec_status zxdec_video_batch_read(zxdec_video_batch *batch,
                                              const zxdec_video_batch_item *items,
                                              size_t item_count, void *dst, size_t dst_bytes,
                                              size_t frame_stride);
ZXDEC_API void zxdec_video_batch_destroy(zxdec_video_batch *batch);

/* --- ZXV3D volume decode (industrial and research data) ---
 * zxdec_get_info().sample_type is U16 (kinds 1..4) or I16 (B48 only).
 * zxdec_volume_info.kind describes layout only. Wire tags are not sample IDs.
 * The uint16_t* entry points accept only U16. On a volume reader, a signed
 * input to those functions or a type mismatch in a typed call returns
 * ZXDEC_ERR_UNSUPPORTED before capacity checks or destination writes.
 * Output is packed in Z,Y,X order (X fastest). Slices XY/XZ/YZ yield YX/ZX/ZY.
 * ROIs concatenate in request order. Each integer uses two native-endian bytes,
 * I16 in two's complement, with no bias or rescaling. Capacities are bytes.
 * Short buffers return ZXDEC_ERR_BUFFER_TOO_SMALL before writing. Trailing
 * bytes are untouched on success. Discard output after a decode error. */
ZXDEC_API zxdec_status zxdec_volume_get_info(const zxdec_reader *reader, zxdec_volume_info *out);
ZXDEC_API zxdec_status zxdec_volume_read_rois(const zxdec_reader *reader,
                                              const zxdec_volume_roi *rois, size_t roi_count,
                                              uint16_t *dst, size_t dst_bytes, uint32_t threads);
ZXDEC_API zxdec_status zxdec_volume_read_slice(const zxdec_reader *reader, zxdec_volume_axis axis,
                                               uint32_t slice_index, uint16_t *dst,
                                               size_t dst_bytes, uint32_t threads);
ZXDEC_API zxdec_status zxdec_volume_read_full(const zxdec_reader *reader, uint16_t *dst,
                                              size_t dst_bytes, uint32_t threads);

/* Added in 2.2.0, ABI 1. Pass ZXDEC_SAMPLE_U16 or ZXDEC_SAMPLE_I16.
 * dst may be unaligned. Older ABI 1 libraries lack these three functions. */
ZXDEC_API zxdec_status zxdec_volume_read_rois_typed(const zxdec_reader *reader,
                                                    const zxdec_volume_roi *rois, size_t roi_count,
                                                    uint32_t expected_sample_type, void *dst,
                                                    size_t dst_bytes, uint32_t threads);
ZXDEC_API zxdec_status zxdec_volume_read_slice_typed(const zxdec_reader *reader, zxdec_volume_axis axis,
                                                     uint32_t slice_index, uint32_t expected_sample_type,
                                                     void *dst, size_t dst_bytes, uint32_t threads);
ZXDEC_API zxdec_status zxdec_volume_read_full_typed(const zxdec_reader *reader, uint32_t expected_sample_type,
                                                    void *dst, size_t dst_bytes, uint32_t threads);

#ifdef __cplusplus
}
#endif

#endif /* ZXDEC_H */
