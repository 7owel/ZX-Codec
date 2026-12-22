/* SPDX-License-Identifier: Apache-2.0 */
#include "zx_zxi_ref.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef REF_HAVE_ZSTD
#include "../examples/zstd_callback.h"
#endif
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* One fixture per process. Binary stdin/stdout keep paths and byte order
 * independent of the current code page. Diagnostics go to stderr. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

static uint8_t input[65536], packed[65536], padded[131072];

#ifdef REF_HAVE_ZSTD
static void check_frame_window(void)
{
    /* Known content size 1, non-single segment, one last raw block. */
    uint8_t frame[] = {0x28, 0xb5, 0x2f, 0xfd, 0x80, 0x70, 1, 0, 0, 0, 9, 0, 0, 'X'};
    uint8_t dst = 0;
    size_t written = 1;
    CHECK(ref_zstd(NULL, frame, sizeof frame, &dst, 1, &written) != 0); /* 16 MiB */
    CHECK(!written && !dst);
    frame[5] = 0x69; /* 9 MiB */
    CHECK(ref_zstd(NULL, frame, sizeof frame, &dst, 1, &written) != 0);
    CHECK(!written && !dst);
    frame[5] = 0x68; /* exactly 8 MiB */
    CHECK(ref_zstd(NULL, frame, sizeof frame, &dst, 1, &written) == 0);
    CHECK(written == 1 && dst == 'X');
}
#endif

static const char *name(zx_zxi_ref_status st)
{
    static const char *const names[] = {
        "OK", "ARGUMENT", "INVALID", "UNSUPPORTED", "NOMEM", "NEEDS_ZSTD", "BUFFER"
    };
    CHECK((unsigned)st < sizeof names / sizeof names[0]);
    CHECK(strcmp(zx_zxi_ref_status_string(st), "Unknown status") != 0);
    return names[st];
}

static int fail_frame(void *opaque, const uint8_t *src, size_t n,
                      uint8_t *dst, size_t cap, size_t *written)
{
    (void)src;
    (void)n;
    (void)dst;
    *written = opaque ? cap - 1 : cap;
    return opaque ? 0 : 1;
}

static void check_rows(size_t n, zx_zxi_ref_decode_opts opts,
                       const zx_zxi_ref_info *info)
{
    size_t w = opts.has_roi ? opts.roi.width : info->width;
    size_t h = opts.has_roi ? opts.roi.height : info->height;
    size_t row = w * info->channels * (info->depth == 8 ? 1u : 2u);
    size_t stride = row + 7, end = stride * (h - 1) + row;
    size_t i, j;
    CHECK(row * h <= sizeof packed && stride * h <= sizeof padded);
    memset(padded, 0xa5, sizeof padded);
    CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end, stride, NULL) == ZX_ZXI_REF_OK);
    for (i = 0; i < h; ++i) {
        CHECK(!memcmp(padded + i*stride, packed + i*row, row));
        for (j = row; j < stride; ++j)
            CHECK(padded[i*stride+j] == 0xa5);
    }
    CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end-1, stride, NULL) == ZX_ZXI_REF_ERR_BUFFER);
    CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end, row-1, NULL) == ZX_ZXI_REF_ERR_BUFFER);
    if (h > 1)
        CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end, SIZE_MAX, NULL) == ZX_ZXI_REF_ERR_BUFFER);
    opts.has_roi = 1;
    opts.roi.width = 0;
    CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end, 0, NULL) == ZX_ZXI_REF_ERR_ARGUMENT);
    opts.roi.width = opts.roi.height = 1;
    opts.roi.x = UINT32_MAX;
    CHECK(zx_zxi_ref_decode(input, n, &opts, padded, end, 0, NULL) == ZX_ZXI_REF_ERR_ARGUMENT);
    CHECK(fwrite(packed, row, h, stdout) == h);
}

int main(int argc, char **argv)
{
    zx_zxi_ref_info info, decoded;
    zx_zxi_ref_decode_opts opts = {0};
    zx_zxi_ref_status probe, status;
    size_t n;
    CHECK(argc == 2 || argc == 6);
#ifdef REF_HAVE_ZSTD
    if (!strcmp(argv[1], "window_limit")) {
        check_frame_window();
        return 0;
    }
#endif
    if (!strcmp(argv[1], "features")) {
#ifdef REF_HAVE_ZSTD
        puts("zstd");
#else
        puts("plain");
#endif
        return 0;
    }
#ifdef _WIN32
    CHECK(_setmode(_fileno(stdin), _O_BINARY) != -1);
    CHECK(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
    n = fread(input, 1, sizeof input, stdin);
    CHECK(!ferror(stdin) && n < sizeof input);
    CHECK(zx_zxi_ref_probe(NULL, n, &info) == ZX_ZXI_REF_ERR_ARGUMENT);
    CHECK(zx_zxi_ref_probe(input, n, NULL) == ZX_ZXI_REF_ERR_ARGUMENT);
    CHECK(zx_zxi_ref_decode(input, n, NULL, NULL, 0, 0, NULL) == ZX_ZXI_REF_ERR_ARGUMENT);
    probe = zx_zxi_ref_probe(input, n, &info);
    if (!strcmp(argv[1], "icc")) {
        CHECK(probe == ZX_ZXI_REF_OK);
        CHECK(info.icc_offset <= n && info.icc_size <= n - info.icc_offset);
        CHECK(fwrite(input + info.icc_offset, 1, info.icc_size, stdout) == info.icc_size);
        return 0;
    }
#ifdef REF_HAVE_ZSTD
    if (!strcmp(argv[1], "with_zstd"))
        opts.zstd = ref_zstd;
    else
#endif
        CHECK(!strcmp(argv[1], "status"));
    if (argc == 6) {
        opts.has_roi = 1;
        opts.roi.x = (uint32_t)strtoul(argv[2], NULL, 10);
        opts.roi.y = (uint32_t)strtoul(argv[3], NULL, 10);
        opts.roi.width = (uint32_t)strtoul(argv[4], NULL, 10);
        opts.roi.height = (uint32_t)strtoul(argv[5], NULL, 10);
    }
    status = zx_zxi_ref_decode(input, n, &opts, packed, sizeof packed, 0, &decoded);
    fprintf(stderr, "%s %s", name(probe), name(status));
    if (probe == ZX_ZXI_REF_OK) {
        fprintf(stderr, " %lu %lu %u %u %u %lu", (unsigned long)info.width,
                (unsigned long)info.height, (unsigned)info.depth, (unsigned)info.channels,
                (unsigned)info.alpha, (unsigned long)info.icc_size);
    }
    if (status == ZX_ZXI_REF_ERR_NEEDS_ZSTD) {
        opts.zstd = fail_frame;
        CHECK(zx_zxi_ref_decode(input, n, &opts, packed, sizeof packed, 0, NULL) == ZX_ZXI_REF_ERR_INVALID);
        opts.opaque = &opts;
        CHECK(zx_zxi_ref_decode(input, n, &opts, packed, sizeof packed, 0, NULL) == ZX_ZXI_REF_ERR_INVALID);
    }
    if (status == ZX_ZXI_REF_OK) {
        CHECK(probe == ZX_ZXI_REF_OK);
        CHECK(decoded.width == info.width && decoded.height == info.height &&
              decoded.channels == info.channels && decoded.depth == info.depth &&
              decoded.alpha == info.alpha && decoded.icc_size == info.icc_size &&
              decoded.icc_offset == info.icc_offset && decoded.is_zxti == info.is_zxti &&
              decoded.family == info.family && decoded.stripe_rows == info.stripe_rows &&
              decoded.stripe_count == info.stripe_count);
        check_rows(n, opts, &info);
    }
    return fflush(stdout) != 0;
}
