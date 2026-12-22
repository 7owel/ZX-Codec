/* SPDX-License-Identifier: Apache-2.0 */
#include "zstd_callback.h"
#include <string.h>
#include <zstd.h>

/* Use the stable libzstd API. A known-size frame can bypass the streaming
 * allocation limit when it fits in one output buffer. Check the declaration
 * separately, before creating a decoder. */
enum { window_log_max = 23 };

static int allowed_header(const uint8_t *src, size_t size)
{
    if (size < 5 || memcmp(src, "\x28\xb5\x2f\xfd", 4) || (src[4] & 3))
        return 0;
    if (src[4] & 0x20) {
        /* Single segment: the content size is the window. Both error and
         * unknown-size sentinels exceed the limit. */
        return ZSTD_getFrameContentSize(src, size) <= (1ULL << window_log_max);
    }
    /* Window_Descriptor increases monotonically. Its high five bits give
     * log2(base) - 10 and the low three add eighths of that base. */
    return size >= 6 && src[5] <= ((window_log_max - 10) << 3);
}

int ref_zstd(void *opaque, const uint8_t *src, size_t size,
             uint8_t *dst, size_t capacity, size_t *written)
{
    ZSTD_inBuffer in = {src, size, 0};
    ZSTD_outBuffer out = {dst, capacity, 0};
    ZSTD_DCtx *ctx;
    size_t rc;
    (void)opaque;
    *written = 0;
    if (!allowed_header(src, size))
        return 1;
    ctx = ZSTD_createDCtx();
    if (!ctx)
        return 1;
    rc = ZSTD_DCtx_setParameter(ctx, ZSTD_d_windowLogMax, window_log_max);
    if (!ZSTD_isError(rc)) {
        do {
            size_t before = in.pos, produced = out.pos;
            rc = ZSTD_decompressStream(ctx, &out, &in);
            if (before == in.pos && produced == out.pos)
                break;
        } while (rc && !ZSTD_isError(rc));
    }
    ZSTD_freeDCtx(ctx);
    if (rc || in.pos != size || out.pos != capacity)
        return 1;
    *written = out.pos;
    return 0;
}
