// SPDX-License-Identifier: Apache-2.0
// Private compile-time symbol prefixing for the vendored decompressor-only LZ4 subset.
// Prevents static library (libzxdec.a / zxdec_static.lib) symbol collisions when downstream
// applications (e.g. OpenImageIO, FFmpeg) also link system or vendored liblz4.
#ifndef ZXDEC_LZ4_PREFIX_H
#define ZXDEC_LZ4_PREFIX_H

#define LZ4_decompress_safe zxdec_priv_LZ4_decompress_safe
#define LZ4_decompress_safe_partial zxdec_priv_LZ4_decompress_safe_partial
#define LZ4_decompress_safe_withPrefix64k zxdec_priv_LZ4_decompress_safe_withPrefix64k
#define LZ4_versionNumber zxdec_priv_LZ4_versionNumber
#define LZ4_versionString zxdec_priv_LZ4_versionString

#endif /* ZXDEC_LZ4_PREFIX_H */
