/* SPDX-License-Identifier: Apache-2.0 */
/* Out-of-tree libFuzzer + ASan harness #4: adversarial zstd callback & truncated/faulty inflate edge cases */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "zx_zxi_ref.h"
#include "zstd.h"

#define MAX_FUZZ_EDGE_BYTES (4u * 1024u * 1024u)

typedef struct {
    uint8_t mode;
    uint8_t fill_byte;
} FaultCtx;

static int faulty_zstd_cb(void *opaque, const uint8_t *src, size_t src_size,
                          uint8_t *dst, size_t dst_capacity, size_t *out_written) {
    FaultCtx *ctx = (FaultCtx *)opaque;
    switch (ctx->mode & 7u) {
    case 0:
    case 1:
    case 2: {
        /* Real libzstd */
        if (ZSTD_findFrameCompressedSize(src, src_size) != src_size)
            return 1;
        if (ZSTD_getDictID_fromFrame(src, src_size) != 0)
            return 1;
        size_t res = ZSTD_decompress(dst, dst_capacity, src, src_size);
        if (ZSTD_isError(res))
            return 1;
        *out_written = res;
        return 0;
    }
    case 3:
        /* Synthetic exact-size fill (bypasses zstd compression so fuzzer reaches vertical8/vertical16/tile_tables directly!) */
        if (src_size > 0 && dst_capacity > 0) {
            for (size_t i = 0; i < dst_capacity; ++i)
                dst[i] = src[i % src_size];
        } else if (dst_capacity > 0) {
            memset(dst, ctx->fill_byte, dst_capacity);
        }
        *out_written = dst_capacity;
        return 0;
    case 4:
        /* Short write claiming OK (R_ref must reject written != expected) */
        *out_written = dst_capacity > 0 ? dst_capacity - 1 : 0;
        return 0;
    case 5:
        /* Over-reported written length claiming OK (R_ref must reject) */
        *out_written = dst_capacity + 1;
        return 0;
    case 6:
        /* Zero write claiming OK */
        *out_written = 0;
        return 0;
    default:
        /* Explicit callback failure */
        *out_written = dst_capacity;
        return -1;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 3)
        return 0;

    FaultCtx ctx;
    ctx.mode = data[0];
    ctx.fill_byte = data[1];
    const uint8_t *payload = data + 2;
    size_t payload_size = size - 2;

    zx_zxi_ref_info info;
    if (zx_zxi_ref_probe(payload, payload_size, &info) != ZX_ZXI_REF_OK)
        return 0;

    uint64_t bpp = (uint64_t)info.channels * (info.depth == 8 ? 1u : 2u);
    uint64_t total = (uint64_t)info.width * (uint64_t)info.height * bpp;
    uint64_t block_w = info.is_zxti ? (info.width < 512u ? info.width : 512u) : info.width;
    uint64_t block_bytes = block_w * (uint64_t)info.stripe_rows * bpp;
    if (total == 0 || total > MAX_FUZZ_EDGE_BYTES || block_bytes > MAX_FUZZ_EDGE_BYTES)
        return 0;

    uint8_t *dst = (uint8_t *)malloc((size_t)total);
    if (!dst)
        return 0;

    zx_zxi_ref_decode_opts opts;
    memset(&opts, 0, sizeof(opts));
    opts.zstd = faulty_zstd_cb;
    opts.opaque = &ctx;

    zx_zxi_ref_status st = zx_zxi_ref_decode(payload, payload_size, &opts, dst, (size_t)total, 0, &info);
    (void)zx_zxi_ref_status_string(st);
    free(dst);
    return 0;
}
