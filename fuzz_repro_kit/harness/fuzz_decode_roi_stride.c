/* SPDX-License-Identifier: Apache-2.0 */
/* Out-of-tree libFuzzer + ASan harness #3: ROI + non-packed stride + sentinel canary check */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "zx_zxi_ref.h"
#include "zstd.h"

#define MAX_FUZZ_ROI_BYTES (4u * 1024u * 1024u)
#define CTRL_BYTES 20u

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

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
    if (size <= CTRL_BYTES)
        return 0;

    uint32_t raw_x = rd32(data + 0);
    uint32_t raw_y = rd32(data + 4);
    uint32_t raw_w = rd32(data + 8);
    uint32_t raw_h = rd32(data + 12);
    uint16_t pad_bytes = (uint16_t)(data[16] | ((uint16_t)data[17] << 8)) & 0x7Fu;
    uint8_t flags = data[18];
    const uint8_t *payload = data + CTRL_BYTES;
    size_t payload_size = size - CTRL_BYTES;

    zx_zxi_ref_info info;
    if (zx_zxi_ref_probe(payload, payload_size, &info) != ZX_ZXI_REF_OK)
        return 0;

    uint64_t bpp = (uint64_t)info.channels * (info.depth == 8 ? 1u : 2u);
    uint64_t block_w = info.is_zxti ? (info.width < 512u ? info.width : 512u) : info.width;
    uint64_t block_bytes = block_w * (uint64_t)info.stripe_rows * bpp;
    if (block_bytes == 0 || block_bytes > MAX_FUZZ_ROI_BYTES)
        return 0;

    zx_zxi_ref_decode_opts opts;
    memset(&opts, 0, sizeof(opts));
    opts.has_roi = (flags & 1u) ? 1 : 0;
    if (flags & 2u) {
        opts.zstd = zstd_cb;
    }

    if (opts.has_roi) {
        if (flags & 4u) {
            /* Direct unchecked ROI values (tests overflow/out-of-bounds validation) */
            opts.roi.x = raw_x;
            opts.roi.y = raw_y;
            opts.roi.width = raw_w;
            opts.roi.height = raw_h;
        } else {
            /* Valid in-bounds sub-rectangle to deeply exercise ROI cropping & tile skipping */
            opts.roi.x = raw_x % info.width;
            opts.roi.y = raw_y % info.height;
            uint32_t rem_w = info.width - opts.roi.x;
            uint32_t rem_h = info.height - opts.roi.y;
            opts.roi.width = 1u + (raw_w % rem_w);
            opts.roi.height = 1u + (raw_h % rem_h);
        }
    }

    uint64_t eff_w = opts.has_roi ? opts.roi.width : info.width;
    uint64_t eff_h = opts.has_roi ? opts.roi.height : info.height;
    if (eff_w == 0 || eff_h == 0 || eff_w > info.width || eff_h > info.height) {
        /* Should cleanly reject invalid ROI */
        uint8_t tiny[32];
        (void)zx_zxi_ref_decode(payload, payload_size, &opts, tiny, sizeof(tiny), 0, NULL);
        return 0;
    }

    uint64_t row_bytes = eff_w * bpp;
    uint64_t stride = row_bytes + pad_bytes;
    uint64_t buf_bytes = stride * eff_h;
    if (buf_bytes == 0 || buf_bytes > MAX_FUZZ_ROI_BYTES)
        return 0;

    uint8_t *dst = (uint8_t *)malloc((size_t)buf_bytes);
    if (!dst)
        return 0;
    memset(dst, 0xA5, (size_t)buf_bytes);

    zx_zxi_ref_info out_info;
    zx_zxi_ref_status st = zx_zxi_ref_decode(
        payload, payload_size, &opts, dst, (size_t)buf_bytes, (size_t)stride, &out_info);

    /* Verify row padding sentinel bytes were NEVER overwritten on OK */
    if (st == ZX_ZXI_REF_OK && pad_bytes > 0) {
        for (uint64_t y = 0; y < eff_h; ++y) {
            const uint8_t *pad_ptr = dst + y * stride + row_bytes;
            for (uint16_t p = 0; p < pad_bytes; ++p) {
                if (pad_ptr[p] != 0xA5) {
                    abort(); /* Out-of-row overwrite bug detected! */
                }
            }
        }
    }

    free(dst);
    return 0;
}
