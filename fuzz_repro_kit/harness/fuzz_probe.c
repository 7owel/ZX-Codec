/* SPDX-License-Identifier: Apache-2.0 */
/* Out-of-tree libFuzzer + ASan harness #1: zx_zxi_ref_probe + tiny-buffer decode bounds */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "zx_zxi_ref.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    zx_zxi_ref_info info;
    memset(&info, 0x5a, sizeof(info));
    zx_zxi_ref_status st = zx_zxi_ref_probe(data, size, &info);
    (void)zx_zxi_ref_status_string(st);

    /* Exercise argument/NULL checks and tiny-buffer rejection even for huge declared dimensions */
    uint8_t tiny[64];
    memset(tiny, 0xa5, sizeof(tiny));
    zx_zxi_ref_info info2;
    (void)zx_zxi_ref_decode(data, size, NULL, tiny, sizeof(tiny), 0, &info2);
    (void)zx_zxi_ref_decode(data, size, NULL, tiny, sizeof(tiny), 1, NULL);

    /* Overflow boundary test: >= 3 rows require >= 2 stride advances, so 2 * ((SIZE_MAX/2)+1) ALWAYS overflows size_t */
    if (st == ZX_ZXI_REF_OK && info.height >= 3) {
        zx_zxi_ref_status ov = zx_zxi_ref_decode(
            data, size, NULL, tiny, SIZE_MAX, (SIZE_MAX / 2) + 1, NULL);
        (void)zx_zxi_ref_status_string(ov);
    }
    return 0;
}
