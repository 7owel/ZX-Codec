# Raster format support

The public columns refer to the [ZXI and ZXIL specification](../../../docs/specs/SPEC-ZXI-ZXIL.md)
and [video specification](../../../docs/specs/SPEC-ZXV1.md)
(bit-compatible with the v1.0.1 and v2.0.0 public specifications). The last two columns report local v2.0.0 fixture checks of
the free standalone 6-format offline exporter (ZX-Codec-Exporter) and the commercial SDK image decoder. A match
means exact packed pixel bytes for the named examples only. These tools
are separate products and are not dependencies of this library.

| Input | Public specification | C99 Reference | Free offline export | Commercial image engine |
|---|---|---|---|---|
| RGB8 and RGBA8 stripes | §§2–3 | Family 0 and family 3 methods 0, 1, 2, 4, 5 with restrictions below | Literal, rANS and tag 1/2/5 samples match | Same matches |
| RGB10 in 16-bit words | §§2–3 | Family 0, high six bits zero | Rejects `rgb10.zxi` (code 6) | Rejects same input (code 6) |
| Native D=12 stripe header | Outside §2 | INVALID | Untested | Untested |
| 12 significant bits in RGB16 | §3, D=16 | Preserves 0–4095 without scaling | Matches | Matches |
| RGB16 and RGBA16 | §§2–3 | Family 0 and family 2 tags 0/1/2 | Literal and tag 2 match | Same matches |
| ZXTI RGB8 | §4.2 | Specified profile, clipped edge tiles | Two-tile edge case matches | Same match |
| TW2 RGB8 | §§2, 5 | UNSUPPORTED | Both zero-band samples match | Same matches |
| ZXIL layers | §6 | Outside raster API | Legacy layer 0, 640 × 400 RGBA8 | Same layer 0 bytes |
| ZXF floating point | Outside cited specs | Outside raster API | Untested | Untested |
| 3D volume | Outside cited specs | Outside raster API | Untested | Untested |
| ZXV1 video | SPEC-ZXV1 §§2–6 | Outside raster API | Legacy video rejected by image entry point | Same rejection |

ZXIL layer 0 is a single image. These checks make no claim about exporting a
full layer stack, video playback, other formats, throughput or metadata
round trips in the separate products. The two TW2 inputs each represent
4 × 4 black RGB pixels. The 10-bit discrepancy is specific to the tested
entry points and does not change the published syntax.

## C99 details

- Family 3 method 4 wraps a high-depth record. Method 5 is RGB only with
  at most 512 rows. Family 3 methods 1 and 2, family 2 tag 2 and compressed
  Z8MP tables need a caller-supplied Zstandard callback. If an intersecting
  record needs one, absence returns `NEEDS_ZSTD`. Callback failure or an
  incorrect byte count returns `INVALID`.
- Family 1 TW2 is rejected at probe. Family 3 TW2 passes outer validation
  and returns `UNSUPPORTED` when expanded. A magic value outside ZXI27S
  and ZXTI returns `INVALID` from this raster-only API, even for a valid
  layered document or video. Dispatch containers before calling it.
- Alpha values 0, 1 and 2 mean none, associated and straight. All samples,
  including RGB behind zero alpha, are preserved. ICC is an opaque byte slice.
- **An ROI does not verify the whole file.** The directory is checked in
  full, but only intersecting records are expanded. In
  `invalid/last-stripe.zxi` the top ROI succeeds while a full decode fails.
  Even full decoding cannot detect every bit change. Use an independently
  trusted digest when integrity matters.
