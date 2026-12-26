/* Compiler version detection for the bundled SIMDe header subset.
 * SPDX-License-Identifier: CC0-1.0
 */
#pragma once

#if defined(__clang__)
#define SIMDE_DETECT_CLANG_VERSION_CHECK(major, minor, revision) \
    ((__clang_major__ * 1000000 + __clang_minor__ * 1000 + __clang_patchlevel__) >= \
     ((major) * 1000000 + (minor) * 1000 + (revision)))
#define SIMDE_DETECT_CLANG_VERSION_NOT(major, minor, revision) \
    (!SIMDE_DETECT_CLANG_VERSION_CHECK(major, minor, revision))
#else
#define SIMDE_DETECT_CLANG_VERSION_CHECK(major, minor, revision) (0)
#define SIMDE_DETECT_CLANG_VERSION_NOT(major, minor, revision) (0)
#endif
