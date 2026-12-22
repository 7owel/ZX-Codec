# Frozen answers

[manifest.json](manifest.json) schema 1 uses paths relative to this directory.
The specification references name sections in the v1.0.1 public documents, which remain bit-compatible with the v2.0.0 specification in this repository.
All digests are lowercase SHA-256 over bytes. Use [the verifier](../verify_reference.py)
with the built test program. Neither verifier updates the answers.

- `probe` is the expected result before decoding. `status` is the decode
  result without an external callback. `with_zstd` uses the example callback.
  Names omit the common `ZX_ZXI_REF_` and error `ERR_` prefixes.
- `width`, `height`, `depth`, `channels` and `alpha` describe the full image.
  Alpha is 0 for none, 1 for associated or 2 for straight. On failed probes,
  values are descriptive header fields when available. A layered canvas
  has no single channel or alpha layout. Null means unavailable or inapplicable.
- `pixels_sha256` covers tightly packed rows, top to bottom, interleaved
  RGB(A), without padding, scaling or alpha conversion. Samples above
  eight bits are little-endian words. `pixels_hex` gives small raw answers.
  Null means no successful C99 output is expected. `roi` uses zero-based
  x, y, width and height. Its digest covers only the cropped pixels.
- `icc_sha256` covers exactly the opaque ICC slice, including embedded zeros.
  No profile means the SHA-256 of zero bytes. A failed probe has no slice.
  Synthetic ICC bytes exercise transport, not color management.

## Provenance

| Directory | Basis for answers |
|---|---|
| valid | Hand-specified samples and public layout rules. The rANS row has green 1 through 32, each twice, with red and blue equal to green + 128. The ZXTI rows have 512 pixels (128,0,192) followed by (131,3,195). |
| invalid | Explicit violations of the cited rules. Payload-only errors can pass probe. Damaged Zstandard frames need a callback to be classified. |
| unsupported | Legal TW2 all-zero bands in families 1 and 3, plus a dictionary-free frame that needs an external decoder. |
| legacy/v1.0.x | Byte-identical copies of all four samples at [v1.0.0](https://github.com/7owel/ZX-Codec/tree/v1.0.0/samples/vectors) and [v1.0.1](https://github.com/7owel/ZX-Codec/tree/v1.0.1/samples/vectors). Only the two ZXI files are C99 decode positives. The ZXIL and ZXV1 files check raster dispatch. |
| v2.0.0_frozen | Synthetic source pixels packed with the frozen v2.0.0 raster tool. Pixel and crop digests come from the input arrays before compression. |

The frozen RGB8 ramp uses `(7*x + 3*y + 17*c) % 256` for zero-based channel
`c`. RGBA16 uses `(1+x, 256+y, 65535-x, 0 if x%3 == 0 else x*y)`.
Its opaque profile is hex `005a58492049434320736c696365ff00`.
The tiny RGBA8 array is given directly in the manifest. The legacy RGB
and RGBA answers come from §7. These fixtures bound compatibility claims
to the samples checked. Preserve historical bytes when adding coverage.
