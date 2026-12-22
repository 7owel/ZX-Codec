/* SPDX-License-Identifier: Apache-2.0 */
/* Out-of-tree libFuzzer + ASan harness #2: full zx_zxi_ref_decode with real libzstd */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "zx_zxi_ref.h"
#include "zstd.h"

#define MAX_FUZZ_DECODE_BYTES (4u * 1024u * 1024u)

static int zstd_cb(void *opaque, const uint8_t *src, size_t src_size,
                   uint8_t *dst, size_t dst_capacity, size_t *out_written) {
    (void)opaque;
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

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    zx_zxi_ref_info info;
    if (zx_zxi_ref_probe(data, size, &info) != ZX_ZXI_REF_OK) {
        /* Still verify decode rejects invalid streams cleanly */
        uint8_t dummy[16];
        zx_zxi_ref_decode_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.zstd = zstd_cb;
        (void)zx_zxi_ref_decode(data, size, &opts, dummy, sizeof(dummy), 0, NULL);
        return 0;
    }

    uint64_t bpp = (uint64_t)info.channels * (info.depth == 8 ? 1u : 2u);
    uint64_t total = (uint64_t)info.width * (uint64_t)info.height * bpp;
    uint64_t block_w = info.is_zxti ? (info.width < 512u ? info.width : 512u) : info.width;
    uint64_t block_bytes = block_w * (uint64_t)info.stripe_rows * bpp;

    /* Avoid host OOM under 24 parallel ASan workers while still checking undersized rejection */
    if (total == 0 || total > MAX_FUZZ_DECODE_BYTES || block_bytes > MAX_FUZZ_DECODE_BYTES) {
        uint8_t small_buf[32];
        zx_zxi_ref_decode_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.zstd = zstd_cb;
        (void)zx_zxi_ref_decode(data, size, &opts, small_buf, sizeof(small_buf), 0, NULL);
        return 0;
    }

    uint8_t *dst = (uint8_t *)malloc((size_t)total);
    if (!dst)
        return 0;

    zx_zxi_ref_decode_opts opts;
    memset(&opts, 0, sizeof(opts));
    opts.zstd = zstd_cb;
    zx_zxi_ref_info out_info;
    zx_zxi_ref_status st = zx_zxi_ref_decode(data, size, &opts, dst, (size_t)total, 0, &out_info);
    (void)zx_zxi_ref_status_string(st);

    /* Also exercise NULL opts (NEEDS_ZSTD path) and exact off-by-one buffer check */
    if (total > 1) {
        (void)zx_zxi_ref_decode(data, size, NULL, dst, (size_t)total, 0, NULL);
        (void)zx_zxi_ref_decode(data, size, &opts, dst, (size_t)(total - 1), 0, NULL);
    }

    free(dst);
    return 0;
}
