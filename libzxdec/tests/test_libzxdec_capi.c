// SPDX-License-Identifier: Apache-2.0
/* Strict C11 ABI smoke & probe test for libzxdec. */
#include "zxdec/zxdec.h"

#include <stdio.h>
#include <string.h>

static int check(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s (last_error=%s)\n", msg, zxdec_last_error());
        return 0;
    }
    return 1;
}

int main(void) {
    int ok = 1;
    ok &= check(zxdec_abi_version() == ZXDEC_ABI_VERSION, "abi version matches header");
    ok &= check(zxdec_version_string() != NULL && strlen(zxdec_version_string()) > 0, "version string non-empty");
    ok &= check(zxdec_default_threads() >= 1u && zxdec_default_threads() <= 64u, "default threads in 1..64");
    ok &= check(strcmp(zxdec_status_string(ZXDEC_OK), "ok") == 0, "status string OK");

    /* Probe all 6 formats + unknown */
    ok &= check(zxdec_probe_bytes("ZXI27S\r\n", 8) == ZXDEC_FORMAT_ZXI, "probe ZXI");
    ok &= check(zxdec_probe_bytes("ZXTIxxxx", 8) == ZXDEC_FORMAT_ZXI, "probe ZXI legacy");
    ok &= check(zxdec_probe_bytes("ZXILxxxx", 8) == ZXDEC_FORMAT_ZXIL, "probe ZXIL");
    ok &= check(zxdec_probe_bytes("ZXF1xxxx", 8) == ZXDEC_FORMAT_ZXF, "probe ZXF1");
    ok &= check(zxdec_probe_bytes("ZXF2xxxx", 8) == ZXDEC_FORMAT_ZXF, "probe ZXF2");
    ok &= check(zxdec_probe_bytes("ZXV1xxxx", 8) == ZXDEC_FORMAT_ZXV1, "probe ZXV1");
    ok &= check(zxdec_probe_bytes("ZXRWxxxx", 8) == ZXDEC_FORMAT_ZXRAW, "probe ZXRAW");
    ok &= check(zxdec_probe_bytes("ZXD3xxxx", 8) == ZXDEC_FORMAT_ZXV3D, "probe ZXV3D raw");
    ok &= check(zxdec_probe_bytes("ZXV3DZXD3", 9) == ZXDEC_FORMAT_ZXV3D, "probe ZXV3D prefixed");
    ok &= check(zxdec_probe_bytes("NOPE", 4) == ZXDEC_FORMAT_UNKNOWN, "probe unknown");
    ok &= check(zxdec_probe_bytes(NULL, 0) == ZXDEC_FORMAT_UNKNOWN, "probe null");

    /* Verify malformed input and null guards fail cleanly without crash */
    {
        zxdec_reader *r = NULL;
        const unsigned char garbage[16] = {0x5a, 0x58, 0x44, 0x33, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        ok &= check(zxdec_open_memory(garbage, sizeof(garbage), &r) != ZXDEC_OK && r == NULL,
                    "reject truncated ZXV3D");
        ok &= check(zxdec_open_file(NULL, &r) == ZXDEC_ERR_INVALID_ARGUMENT, "reject null path");
        ok &= check(zxdec_get_format(NULL) == ZXDEC_FORMAT_UNKNOWN, "null reader format is unknown");
        zxdec_close(NULL);
    }

    if (ok) {
        printf("PASS: test_libzxdec_capi (abi=%u, simd=0x%x, threads=%u)\n",
               zxdec_abi_version(), zxdec_simd_caps(), zxdec_default_threads());
    }
    return ok ? 0 : 1;
}
