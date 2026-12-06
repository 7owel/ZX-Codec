<a id="english"></a>

# Public Updates

[简体中文](public-updates.zh-CN.md)




[English Home](../README.md) · [Chinese Home](../README.zh-CN.md) · [Verification Guide](TESTING.md) · [Benchmarks](BENCHMARKS.md) · [Changelog](../CHANGELOG.md)

### Repository Layout

- `README.md` / `README.zh-CN.md` — Project overview, Quick Install channels, two-tier benchmarks, and `v1.0.0` downloads
- `docs/TESTING*.md` and `docs/BENCHMARKS*.md` — CLI verification guide and full benchmark tables
- `docs/specs/` — Bilingual bitstream format specifications
- `docs/demo/` — Browser **ZX Studio 2.4** (Wasm)
- `reference/zxi-strip/` — Cross-platform `ZXI` lossless strip C++20 CMake reference implementation (tested across Windows, Linux, and macOS in CI)
- `reference/ffmpeg/` — Clean integration patch and notes for `FFmpeg 8.0.1`
- `samples/` — `ZXI` / `ZXIL` / `ZXV1` conformance test vectors and stdlib verifier (checked in CI)

### Format Specifications

| Format Family | Specification |
| --- | --- |
| `ZXI` lossless images and `ZXIL` layered workfiles | [English](specs/SPEC-ZXI-ZXIL.md) · [Chinese](specs/SPEC-ZXI-ZXIL.zh-CN.md) |
| `ZXV1` all-intra editing and grading intermediates | [English](specs/SPEC-ZXV1.md) · [Chinese](specs/SPEC-ZXV1.zh-CN.md) |
| `ZX-Photo` lossy photography | [English](specs/SPEC-ZX-Photo.md) · [Chinese](specs/SPEC-ZX-Photo.zh-CN.md) |

### Reference Code, Vectors, and Licensing

- **Reference source**: [`reference/zxi-strip/`](../reference/zxi-strip/README.md) provides a standalone cross-platform CMake build and bit-exact roundtrip test; [`reference/ffmpeg/`](../reference/ffmpeg/README.md) provides the `FFmpeg 8.0.1` integration patch.
- **Vectors and CI**: [`samples/`](../samples/README.md) is verified automatically by [Verify samples](../.github/workflows/verify-samples.yml); multi-OS C++ builds run in [ZXI cross-platform CI](../.github/workflows/ci-cross-platform.yml).
- **Licensing**: See [Distribution and Licensing](distribution.md#english). Every release archive bundles the third-party license texts matching its linked components.
- **Feedback and Citation**: Report issues via [Issues](https://github.com/7owel/ZX-Codec/issues) with package version, OS, and reproduction steps. See [CITATION.cff](../CITATION.cff) for citation metadata.

Premiere Pro / After Effects video plug-ins, the Lightroom Classic photo plug-in and the Cinema 4D image adapter are available from the [downloads table](../README.md#downloads).
