<a id="english"></a>

# Public Updates

[简体中文](public-updates.zh-CN.md)

[English Home](../README.md) · [简体中文](../README.zh-CN.md) · [Verification Guide](TESTING.md) · [Benchmarks](BENCHMARKS.md) · [Changelog](../CHANGELOG.md)

### Repository Layout

- `README.md` / `README.zh-CN.md` — Project overview, Quick Install channels, calibrated benchmarks, and `v1.0.1` downloads
- `docs/TESTING*.md` and `docs/BENCHMARKS*.md` — Installation & verification guide and full benchmark disclosures
- `docs/specs/` — Bilingual bitstream format specifications (including `ZXIL v2` tiled layered specification)
- `docs/demo/` — Browser **ZX Studio 2.4** (WebAssembly) and Photoshop 201.3 MP replay
- `reference/zxi-strip/` — Cross-platform `ZXI` lossless strip C++20 CMake reference implementation (interoperates with `samples/vectors/minimum.zxi` & `minimum16.zxi`, tested across Windows, Linux, and macOS in CI)
- `reference/ffmpeg/` — Integration patch and C ABI bridge headers for `FFmpeg 8.0.1` (matching `v1.0.1 Core SDK`)
- `samples/` — `ZXI` / `ZXIL` / `ZXV1` conformance test vectors and stdlib verifier (checked in CI)

### Format Specifications

| Format Family | Specification |
| --- | --- |
| `ZXI` lossless images and `ZXIL` layered workfiles | [English](specs/SPEC-ZXI-ZXIL.md) · [简体中文](specs/SPEC-ZXI-ZXIL.zh-CN.md) |
| `ZXV1` all-intra editing and grading intermediates | [English](specs/SPEC-ZXV1.md) · [简体中文](specs/SPEC-ZXV1.zh-CN.md) |
| `ZX-Photo` lossy photography | [English](specs/SPEC-ZX-Photo.md) · [简体中文](specs/SPEC-ZX-Photo.zh-CN.md) |

### Reference Code, Vectors, and Licensing

- **Reference source**: [`reference/zxi-strip/`](../reference/zxi-strip/README.md) provides a standalone cross-platform CMake build, bit-exact roundtrip test, and public-vector interop CTest; [`reference/ffmpeg/`](../reference/ffmpeg/README.md) provides the `FFmpeg 8.0.1` integration patch and bridge headers.
- **Vectors and CI**: [`samples/`](../samples/README.md) is verified automatically by [Verify samples](../.github/workflows/verify-samples.yml); multi-OS C++ builds run in [ZXI cross-platform CI](../.github/workflows/ci-cross-platform.yml).
- **Licensing**: See [Distribution and Licensing](distribution.md). Every release archive bundles the third-party license texts matching its linked components.
- **Feedback and Citation**: Report issues via [Issues](https://github.com/7owel/ZX-Codec/issues) with package version, OS, and reproduction steps. See [CITATION.cff](../CITATION.cff) for citation metadata.

Premiere Pro / After Effects video plug-ins, the Lightroom Classic photo plug-in, and the Cinema 4D image adapter are available from the [downloads table](../README.md#downloads).
