/* SPDX-License-Identifier: Apache-2.0 */
#include "zx_zxi_ref.h"
#include <stdio.h>
#ifdef REF_HAVE_ZSTD
#include "zstd_callback.h"
#endif

/* Small-file example. Limit encoded input and packed image independently.
 * For this full decode, every pixel block also fits the image budget. */
static uint8_t input[1024 * 1024 + 1], pixels[4 * 1024 * 1024];

int main(int argc, char **argv)
{
    FILE *file;
    size_t size;
    zx_zxi_ref_info info;
    zx_zxi_ref_decode_opts options = {0};
    zx_zxi_ref_status status;
    if (argc != 2) {
        fprintf(stderr, "Usage: zx_zxi_ref_example image.zxi\n");
        return 1;
    }
    file = fopen(argv[1], "rb");
    if (!file) {
        perror(argv[1]);
        return 1;
    }
    size = fread(input, 1, sizeof input, file);
    if (ferror(file) || size == sizeof input) {
        fclose(file);
        fprintf(stderr, "Read failed or input exceeds 1 MiB\n");
        return 1;
    }
    fclose(file);
#ifdef REF_HAVE_ZSTD
    options.zstd = ref_zstd;
#endif
    status = zx_zxi_ref_probe(input, size, &info);
    if (status == ZX_ZXI_REF_OK)
        status = zx_zxi_ref_decode(input, size, &options, pixels, sizeof pixels, 0, NULL);
    if (status != ZX_ZXI_REF_OK) {
        fprintf(stderr, "%s\n", zx_zxi_ref_status_string(status));
        return 1;
    }
    printf("%lu x %lu, %u channels, %u bits, first sample %u\n",
           (unsigned long)info.width, (unsigned long)info.height,
           (unsigned)info.channels, (unsigned)info.depth,
           (unsigned)pixels[0] + (info.depth == 8 ? 0u : 256u * pixels[1]));
    return 0;
}
