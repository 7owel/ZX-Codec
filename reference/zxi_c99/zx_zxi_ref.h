/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright (c) 2026-2027 ZhenXiang (Wuxi) Technology Co., Ltd. */
#ifndef ZX_ZXI_REF_H
#define ZX_ZXI_REF_H

#include <stddef.h>
#include <stdint.h>

/* Library release, independent of the bitstream revision. ABI changes
 * increment ABI_VERSION. Use the same enum size and struct packing on
 * both sides of the call. No library-owned object crosses the boundary. */
#define ZX_ZXI_REF_VERSION_MAJOR 2
#define ZX_ZXI_REF_VERSION_MINOR 0
#define ZX_ZXI_REF_VERSION_PATCH 0
#define ZX_ZXI_REF_ABI_VERSION   1

#ifdef __cplusplus
extern "C" {
#endif

/* ARGUMENT covers null required pointers and invalid ROIs. INVALID covers
 * bad framing, unknown magic and malformed decoded records. UNSUPPORTED
 * identifies recognized profiles/methods outside this subset. NOMEM is
 * allocation failure. NEEDS_ZSTD indicates a missing callback. BUFFER
 * covers insufficient stride/capacity and output arithmetic overflow. */
typedef enum {
    ZX_ZXI_REF_OK = 0,
    ZX_ZXI_REF_ERR_ARGUMENT,
    ZX_ZXI_REF_ERR_INVALID,
    ZX_ZXI_REF_ERR_UNSUPPORTED,
    ZX_ZXI_REF_ERR_NOMEM,
    ZX_ZXI_REF_ERR_NEEDS_ZSTD,
    ZX_ZXI_REF_ERR_BUFFER
} zx_zxi_ref_status;

typedef struct {
    /* Full image dimensions. For ZXTI, rows per tile and tile row count. */
    uint32_t width, height, stripe_rows, stripe_count;
    /* RGB(A), depth 8/10/16, alpha 0 none / 1 associated / 2 straight,
     * family 0/2/3 (3 for ZXTI). No alpha or color conversion. */
    uint8_t channels, depth, alpha, family;
    /* Opaque byte slice in the original input. Zero size means absent. */
    size_t icc_offset, icc_size;
    int is_zxti; /* Nonzero for the standalone tile envelope. */
} zx_zxi_ref_info;

typedef struct {
    /* Nonempty rectangle in full-image pixels, top-left origin. */
    uint32_t x, y, width, height;
} zx_zxi_ref_rect;

/* Return zero after decoding exactly one complete dictionary-free RFC 8878
 * frame. Reject trailing input. Capacity and expected output size are equal.
 * Set *out_written on success. Buffers are borrowed for this call only.
 * Nonzero return or a size mismatch maps to ERR_INVALID. The callback
 * owns decoder resource limits and synchronization of any shared state. */
typedef int (*zx_zxi_ref_zstd_fn)(void *opaque, const uint8_t *src,
    size_t src_size, uint8_t *dst, size_t dst_capacity, size_t *out_written);

typedef struct {
    int has_roi; /* Zero selects the entire image and ignores roi. */
    zx_zxi_ref_rect roi;
    zx_zxi_ref_zstd_fn zstd;
    void *opaque; /* Passed unchanged to zstd, may be NULL. */
} zx_zxi_ref_decode_opts;

/* Both pointers are required. On success, return the layout and ICC range.
 * Validates outer framing and the directory only. No payload is decoded. */
zx_zxi_ref_status zx_zxi_ref_probe(const uint8_t *data, size_t size,
    zx_zxi_ref_info *out_info);

/* data and dst are required, caller-owned and non-overlapping. opts may be
 * NULL or zero-initialized. Output starts at the requested top-left pixel,
 * row-major interleaved RGB(A), preserving hidden color at zero alpha.
 * Samples use one byte at depth 8 and little-endian words at 10/16.
 * dst_stride is in bytes (0 = packed). Allow (rows-1)*stride + row_bytes
 * bytes after checked arithmetic. Padding is untouched. On success the
 * optional out_info describes the full image. Discard output on error.
 * Only intersecting records are expanded. A successful ROI does not
 * validate skipped payloads. See docs/security-limits.md before allocating. */
zx_zxi_ref_status zx_zxi_ref_decode(const uint8_t *data, size_t size,
    const zx_zxi_ref_decode_opts *opts, uint8_t *dst, size_t dst_size,
    size_t dst_stride, zx_zxi_ref_info *out_info);

/* Static diagnostic text. Do not free it or parse it as a status code. */
const char *zx_zxi_ref_status_string(zx_zxi_ref_status st);

#ifdef __cplusplus
}
#endif
#endif
