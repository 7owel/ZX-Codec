<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/brand/zx-mark-light.svg">
    <img src="assets/brand/zx-mark-dark.svg" alt="ZX-Codec official mark" width="68" height="68">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a> ·
  <a href="https://zxcodec.com/?lang=en">Website</a> ·
  <a href="#quick-start">Quick Start</a> ·
  <a href="#project-benchmarks">Benchmarks</a> ·
  <a href="docs/specs/README.md">Specs</a> ·
  <a href="COMMERCIAL.md">Commercial</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">Releases</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/pyzxdec/0.2.0/">pyzxdec 0.2.0 · Apache-2.0</a> · <a href="https://pypi.org/project/zx-codec/2.2.2/">zx-codec 2.2.2 · EULA v7</a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec Continuous Fuzzing CI" height="20"></a>
</p>

`libzxdec` is a C++20 decoder for six lossless formats. This repository includes the reader, [bitstream specifications](docs/specs/README.md) and test files for still images, layers, floating-point HDR, camera RAW, video and 3D volumes. The encoder ships separately.

Consider ZX-Codec for working storage in pipelines that repeatedly read multichannel float HDR, 3D volumes, 16-bit straight-alpha video or camera RAW. Test a local cache against your usual files. Keep the original and an OpenEXR, TIFF or Zarr master appropriate to the material. Keep PNG, JPEG or WebP for browser delivery. Check that the receiving application can read the files before changing an exchange format.

**Read in Python.** [pyzxdec 0.2.0](https://pypi.org/project/pyzxdec/0.2.0/) bundles `libzxdec 2.2.0` under Apache-2.0. It has no encoder. The [native source](libzxdec/README.md) here is `2.2.2` (C11 ABI 1). See the [change log](CHANGELOG.md) for individual development measurements.

**Read and write in Python.** [zx-codec 2.2.2](https://pypi.org/project/zx-codec/2.2.2/) is proprietary and has no CT writer. This package, the desktop tools and the plug-ins use [EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.en.txt). Free personal, freelance and academic use depends on §§2.1–2.2 and the exclusions in §4.1(3)–(5). See [evaluation and production terms](COMMERCIAL.md).

You can build the Apache-2.0 decoder from public source and compare decoded samples. The encoder is closed source. Test its output with an authorized build. Eligible users can run the standalone tools free of charge within the EULA limits. Commercial SDKs require a separate agreement. A round trip tests the files and builds used. It cannot verify the private encoder implementation.

## Quick Start

```bash
# Build and test (all 6 formats + SHA-256 fixture checks) Apache-2.0 libzxdec (CMake >= 3.20, single-config shell)
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json --dir libzxdec/tests/fixtures
```

For the read-only Python package, run `python -m pip install pyzxdec==0.2.0`. Both Python distributions provide x86-64 wheels for Windows and Linux (manylinux_2_28). The checks below use the repository checkout.

```bash
# Independent zero-libzxdec Python spec decoder (ZXF2 needs Python 3.14+ or a Python/system Zstd backend)
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures

# Optional round trip with the proprietary writer (EULA v7)
python -m pip install zx-codec==2.2.2 numpy
python samples/benchmark_quick.py
```

Zero-build Windows/Linux `zxdec-bench` verification bundles ship on [Latest Release](https://github.com/7owel/ZX-Codec/releases/latest), while the optional full-resolution sample packs ([`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) and [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)) use permanent `v2.1.0` Release links. Live in-browser WASM verification runs at [zxcodec.com/demo/?lang=en](https://zxcodec.com/demo/?lang=en).

<p align="center">
  <img src="assets/demos/zx-codec-v220-showcase.webp" alt="ZX-Codec desktop showcase: Windows Explorer native thumbnails, 4K 16-bit straight-alpha playback, and 3D industrial CT tri-axis slicing" width="100%">
</p>

## Project benchmarks

The project measured `libzxdec 2.2.0` on one machine. With a reused handle the decoder writes to a preallocated buffer. A fresh open includes opening the in-memory input, allocating output, decoding and closing. First writes may incur page faults. The timing difference combines these costs and does not isolate page faults or measure cold disk I/O.

> **Where the results change.** On the 4K 14-channel test at 16 threads, ZXF took 14.07 ms with reuse and 100.37 ms with fresh open and allocation, both in memory. FFV1 was faster and smaller on both 8/10-bit YUV clips. Four of five Zarr 3 configurations wrote faster. The CT test used Blosc1. Matched Blosc2, lossless JPEG XL and tiled OpenEXR or HTJ2K results are still missing from this suite. Budget separately for `.zxf` writes and the lower 16-bit alpha decode rate with `ZX_US_SAFE_FTO=ON`. Both are under investigation. See [timing boundaries and build profiles](docs/benchmarks.md).

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-en-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-en-dark.svg" alt="libzxdec 2.2.0 6-format 16T native decode throughput and symmetric pure C++ OpenEXR, FFV1, and libjxl baselines" width="100%">
  </picture>
</p>

### 1. Symmetric Pure C++20 (`repro_fair_cpp/`, Same-Process, Per-Round SHA-256 on Tight Paths)

`libzxdec 2.2.0` (vendored `Zstd 1.6.0`), native C++ **OpenEXR 3.1.5** (`Imf::InputFile`), and native C **FFmpeg `libavcodec 60.31.102`** (preloaded in-memory `AVPacket`s) run inside the same C++20 binary on an idle **AMD Ryzen 9 9950X3D (WSL2 Ubuntu 24.04, GCC `13.3.0`)** with identical thread budgets and per-round standard SHA-256 checks on every tight-output decode path (the zero-copy raw `AVFrame` control skips planar copy and per-round hashing by design as an FFmpeg lower bound). All 12 raw JSON logs are documented in [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md).

**Units.** 1 MB = 10^6 B (1,000,000 bytes). 1 MiB/s = 2^20 B/s (1,048,576 bytes per second). For decoded throughput use raw MB × 1,000,000 ÷ 1,048,576 ÷ elapsed seconds. Rounded values may differ slightly.

| Workload & Symmetric Timing Boundary | `libzxdec 2.2.0` P50 (Throughput) | Native C/C++ Baseline P50 | Ratio & Trade-Offs |
| :--- | ---: | ---: | :--- |
| **4K 14ch *The Lone Monk* (`315.19 MB`)** · 16T Prealloc Reuse | **14.07 ms** reused handle (`21,363 MiB/s`) · 100.37 ms fresh open | EXR ZIP `70.89 ms` · PIZ `82.92 ms` | **`5.04x`** vs ZIP · **`5.89x`** vs PIZ (`162.99` vs `206.7 / 202.5 MB`) |
| **4K 14ch *The Lone Monk*** · 16T Fresh Open + Alloc + Close | **100.37 ms** (`2,995 MiB/s`) | EXR ZIP `174.48 ms` · PIZ `201.58 ms` | **`1.74x`** vs ZIP · **`2.01x`** vs PIZ |
| **4K 14ch *The Lone Monk*** · 1T Reuse / 1T Fresh | **130.24** / **218.13 ms** | ZIP `880.18 / 974.53` · PIZ `901.46 / 994.09` | Reuse **`6.76x / 6.92x`** · Fresh **`4.47x / 4.56x`** |
| **4K 16-bit Straight-Alpha 30f (`1,990.66 MB`, `gbrap16le`)** · 16T | **128.98 ms** (**`232.60 fps`**) | FFV1 tight `1,094.62` · raw `AVFrame` `1,053.29 ms` | **`8.49x`** tight (per-round SHA-256) · **`8.17x`** raw `AVFrame` (zero-copy lower bound) · 100% hidden RGB under `alpha==0` · standalone 30f FFV1 `13.4%` smaller |
| **4K 16-bit Straight-Alpha 30f** · 1T In-Memory `libavcodec` | **755.14 ms** (`39.73 fps`) | FFV1 tight `12,438.52` · raw `12,298.35 ms` | **`16.47x`** tight (per-round SHA-256) · **`16.29x`** raw `AVFrame` (zero-copy lower bound) |
| **1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`)** · 16T | `666.10 ms` (`90.08 fps`, `106.7 MB`) | **FFV1** tight **`424.12 ms`** (`83.3 MB`) | **`0.64x` — FFV1 wins** (`1.57x` faster, `21.9%` smaller) |
| **1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`)** · 16T | `797.86 ms` (`225.60 fps`, `174.1 MB`) | **FFV1** tight **`658.70 ms`** (`140.3 MB`) | **`0.83x` — FFV1 wins** (`1.21x` faster, `19.4%` smaller) |

For the 4K 14-channel frame at 16 threads, subtracting the displayed reuse median from the fresh-open median gives 86.30 ms for ZX, 103.59 ms for ZIP and 118.66 ms for PIZ. These differences apply to this run.

*Full Win11 all-6-format timings (including the resolved 47MP 16-bit `.zxi` path at `114.36 ms` 1T / `2.68x` vs C99 scalar and `41.52 ms` / `6,491 MiB/s` at 16T, regional `.zxv1` encoder build boundaries, streaming callbacks, and signed `int16` 3D volume scaling), historical cold reads on four drives, A100 PyTorch DataLoader runs, and 19-camera DNG suites are detailed in [`docs/benchmarks.md`](docs/benchmarks.md).*

### 2. 3.01 GB Industrial 3D CT: Single-File `.z3` vs `Zarr 3 Sharding (Blosc1)`

1 GB = 10^9 B. 1 MiB/s = 2^20 B/s. For a full volume, divide uncompressed voxel bytes by 1,048,576 and by elapsed seconds.

Measured on an idle **Ryzen 9 9950X3D (16T, Windows 11, warm OS cache, per-round SHA-256)** across `Li_Fe_S2` (`1,152 × 1,142 × 1,142 uint16`, `3,004.79 MB` raw voxels, Zenodo `17010124`). Zarr 3 uses `zarr 3.4.2` + `numcodecs 0.17.1` + `Blosc 1.21.7.dev` (**Blosc1 C library**, `blosc2` not installed and not claimed), evaluated on both standard sequential reads and an optimized synchronous `FusedCodecPipeline` 16-worker path.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-light.svg">
    <img src="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-dark.svg" alt="3.01 GB industrial 3D CT benchmark comparing single-file .z3 against Zarr 3 Sharding Blosc1 including synchronous pipeline and overlapping ROI" width="100%">
  </picture>
</p>

| Format (`16T`, `3,004.79 MB` Raw) | Files | Size (Ratio) | E2E Write (Peak RAM) | Full Read (Fresh / Hot) | Hot Slices XY / XZ / YZ (ms) | Random `16×96³` ROI (Std / Sync) | Overlap `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: | ---: |
| **ZXV3D B48 (`.z3`)** | **1** | **1.912 GB** (`1.57x`) | `5,801.6 ms` (**23.81 MiB**) | `1,172.1` / **762.3 ms** | **1.68 / 29.36 / 31.83** | **14.10 ms** (**1,134.7 p/s**) | **3.19 ms** (**5,012.9 p/s**) |
| **ZXV3D B64 (`.z3`)** | **1** | **1.894 GB** (`1.59x`) | `5,817.2 ms` (**26.30 MiB**) | `1,325.4` / **762.9 ms** | **1.69 / 39.79 / 41.79** | **16.27 ms** (**983.3 p/s**) | **4.12 ms** (**3,880.8 p/s**) |
| Zarr 3 Sharded Blosc1 Zstd3 Shuffle | 82 | `2.049 GB` (`1.47x`) | `3,170.3 ms` (full RAM) | `1,556.0` / `1,368.7 ms` | `24.56 / 93.35 / 89.82` | `70.62` / `38.80 ms` (`412.4 p/s`) | `40.18 ms` (`398.2 p/s`) |
| Zarr 3 Sharded Blosc1 Zstd3 Bitshuf | 82 | `2.047 GB` (`1.47x`) | `2,799.8 ms` (full RAM) | `1,539.2` / `1,364.1 ms` | `23.57 / 90.16 / 84.07` | `76.11` / `37.35 ms` (`428.4 p/s`) | `36.36 ms` (`440.1 p/s`) |
| Zarr 3 Sharded Blosc1 LZ4 Shuffle | 82 | `2.539 GB` (`1.18x`) | **2,337.9 ms** (full RAM) | `1,541.6` / `1,361.1 ms` | `24.53 / 90.28 / 90.62` | `69.67` / `36.53 ms` (`437.9 p/s`) | `35.87 ms` (`446.0 p/s`) |
| Zarr 3 Sharded FineChunk Zstd3 | 451 | `2.046 GB` (`1.47x`) | `6,290.8 ms` (full RAM) | `3,523.3` / `3,341.3 ms` | `43.89 / 174.98 / 162.68` | `99.35` / `41.89 ms` (`382.0 p/s`) | `47.02 ms` (`340.3 p/s`) |
| Zarr 3 Unsharded Blosc1 Zstd3 | 2,917 | `2.049 GB` (`1.47x`) | `3,131.7 ms` (full RAM) | **984.9** / `892.8 ms` | `23.82 / 100.72 / 97.68` | `55.06` / `30.56 ms` (`523.6 p/s`) | `32.92 ms` (`486.0 p/s`) |

- **Full volume, warm OS cache.** Unsharded Zarr 3 reopened and read the volume in 984.9 ms versus 1,172.1 ms for B48. With handles reused, the same pair took 892.8 and 762.3 ms. The table covers five Zarr layouts.
- **Allocation & ROI scheduling boundaries.** In the hot orthogonal slice columns (`XY / XZ / YZ`), `libzxdec` reuses a preallocated slice buffer (`hot_handle_reuse`), whereas Zarr 3 allocates a fresh output array per round (`hot_handle_alloc`). For random `16×96³` ROIs, `14.10` vs `70.62 ms` (`5.01x`) compares one native C11 batch read against 16 sequential Python Zarr 3 indexes. Against the synchronous 16-worker Zarr 3 pipeline (`FusedCodecPipeline.read_sync`), sharded Zstd3 Shuffle takes `38.80 ms` (`2.75x`) and unsharded takes `30.56 ms` (`2.17x`), so batch-scheduling gains should not be attributed solely to entropy decoding.
- **Trade-offs, memory & signed `int16` scaling**: Under warm OS cache, `.z3` B48 reaches **3,759 MiB/s** (`15.11x` from 1 to 16 threads on 16 physical cores, 11,521.9 to 762.3 ms), beats standard sharded Zarr 3 by **`5.01x`** on random `16×96³` ROIs (`14.10` vs `70.62 ms`), stays **`2.75x`** faster even against the optimized synchronous 16-worker Zarr 3 pipeline (`38.80 ms`), and reaches **`12.60x`** (`3.19` vs `40.18 ms`, `5,012.9 p/s`) on overlapping ROIs via brick deduplication. On signed 16-bit B48 (`0x101`, `583×512×512`), `libzxdec 2.2.0` decodes the full volume in **`65.71 ms`** (**`4,436 MiB/s`**, `15.41x` scaling vs 1T). **Where Zarr 3 wins**: 4 of the 5 tested Zarr 3 configurations finish end-to-end write faster (`2,337.9–3,170.3 ms` while holding the full `3.005 GB` volume in RAM, whereas `FineChunk` takes `6,290.8 ms`, compared with `.z3` streaming at `5,801.6 ms` B48 / `5,817.2 ms` B64 within **`23.81–26.30 MiB`** peak RAM), and unsharded `2,917`-file Zarr 3 edges `.z3` on fresh-open full-volume read (`984.9` vs `1,172.1 ms`, while hot full read favors `.z3` at `762.3` vs `892.8 ms`).
- **Baseline reproduction**: Download [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) (`1.912 GB`, permanent `v2.1.0` sample link) for direct `zxdec-bench` decoding, or reproduce all 5 Zarr 3 configurations, orthogonal slices, standard random ROIs, synchronous `FusedCodecPipeline.read_sync` worker reads, overlapping `16×` ROI schedules, and symmetric cold-handle controls via `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3` (for side-by-side real CT timing, replace `--synthetic 128x128x128` with `--tiff-zip <path> --z3-file <path> --libzxdec <path>` as shown in [`docs/benchmarks.md`](docs/benchmarks.md) Section 2.4).

## Integration and test coverage

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/open-decoder-architecture-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/open-decoder-architecture-en-light.svg">
    <img src="assets/charts/open-decoder-architecture-en-dark.svg" alt="libzxdec 2.2.0 open-source decoder architecture, 47-function C11 ABI 1, and dual-track licensing boundaries" width="100%">
  </picture>
</p>

- **C11 / C++20 library (`libzxdec/`, `216` files / `4.05 MB`).** The **frozen C ABI v1 (47 exported symbols)** retains binary compatibility (`0` encoder symbols, `0` static third-party symbol leaks verified on Linux `nm` and Windows `dumpbin`, with macOS ARM64 `Mach-O` symbol-leak gates configured in the [macOS workflow](.github/workflows/ci-macos.yml) to run on push). All 44 previous entry points remain, with three new `zxdec_volume_read_*_typed` functions for signed 16-bit (`0x101`) volumes. Read the `sample_type` returned by `zxdec_get_info` before allocating a volume buffer. The [C11 header](libzxdec/include/zxdec/zxdec.h), [C++20 wrapper](libzxdec/include/zxdec/zxdec.hpp) and [format matrix](docs/SUPPORTED-FORMATS.md) document buffer sizes, status codes and integrity checks. Both `find_package(libzxdec CONFIG REQUIRED)` and `pkg-config` are supported, and `-DZXDEC_USE_SYSTEM_DEPS=ON` links against system `libzstd`, `liblz4`, and SIMDe headers without building vendored `third_party/` copies.
- **OpenImageIO & FFmpeg reference adapters**: `libzxdec/examples/oiio_contract_adapter.cpp` and `ffmpeg_contract_adapter.cpp` are reference contract adapters (not upstream merged integrations). [Upstream FFmpeg](https://ffmpeg.org/doxygen/trunk/md_LICENSE.html) builds linking Apache-2.0 `libzxdec` **must** pass `--enable-version3`.
- [Python specification checks](docs/specs/README.md) cover seven manifest fixtures across six formats and four conformance vectors without calling `libzxdec`. They test these examples. See [historical test coverage](docs/FUZZING-AND-AUDIT.md) for separate test runs.

- The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. Of 24,080,075,808 C99 executions, 23,563,312,749 were header or framing probes. The other 516,763,059 covered full-image, region and callback tests. Only the full-image group targeted a complete image (110,796,143 executions).
- **Windows x64.** The desktop suite includes Viewer, Player and four plug-ins from ZX-Codec for Photoshop (`ZXI.8bi`), DaVinci Resolve (`ZXV1.dvcp`), Blender and Cinema 4D. Windows Shell and QuickLook are separate integrations. Host names describe compatibility only. The offline Exporter ships separately for Windows and Linux x86-64. The [macOS workflow](.github/workflows/ci-macos.yml) covers build and test jobs.

## Licensing, Compliance & Legacy Compatibility

| Tier | License | Permitted Scope & Key Obligations |
| :--- | :--- | :--- |
| **Open-Source Pure Decoder**<br>`pyzxdec 0.2.0` / `libzxdec`, C99 ref, 6 specs, vectors | **Apache-2.0**<br>([LICENSE](LICENSE) · [NOTICE](NOTICE)) | Permanently free worldwide for personal, open-source and commercial use of `libzxdec` (six documented public profiles), `reference/zxi_c99` (supported raster subset) and the public specifications. This includes paid SaaS, cloud APIs and paid decoding or read-side conversion. Encoders and `ZX-N1-BF16` are excluded. Separate terms apply to third-party components such as FFmpeg (`--enable-version3`) and to DNG-compliant functionality (Adobe attribution). |
| **Proprietary Freeware**<br>Desktop suite, 4 host plug-ins, Shell/QuickLook, `zx-codec 2.2.2` | **Proprietary Freeware**<br>([EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) | Free use within each package’s supported formats for eligible **natural persons / independent freelancers** (EULA §2.1, up to 2 directly controlled devices) and **non-commercial schools, universities, and research labs** (EULA §2.2), outside EULA §4.1(3)–(5) restricted activities. |
| **Enterprise / Org Production & SDKs**<br>All 6 formats (**incl. 8-bit `.zxi`**), `ZX-N1-BF16` | **30-Day Eval / Paid License**<br>([COMMERCIAL.md](COMMERCIAL.md)) | EULA §2.3 allows one free **30-calendar-day isolated single-machine non-production evaluation** per affiliated group or independent licensee per major release series. Formal production with proprietary tools requires a **prior paid written license**. Commercial SDKs require a separate agreement. For a multi-machine proof of concept, see `COMMERCIAL.md` §4. |
| **Perpetual Free Offline Exporter (`R_exit`)**<br>Portable Win x64 / Linux x86-64 binaries | **Proprietary Freeware**<br>(EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)) | Permanently free offline recovery of **your own lawful archives** to PNG, TIFF, OpenEXR, DNG, MOV or slices, including legacy `v2.0.x` `.zxf` archives. No activation or telemetry. Paid third-party processing services are excluded. |

> **Mandatory Legal Notices:**
> 1. **Industrial and research use.** ZX-Codec is designed for general-purpose storage. The `.z3` examples concern industrial inspection and research. These tools are not registered, filed or certified medical devices. For ZhenXiang’s separately distributed proprietary software, direct use for clinical diagnosis or clinical decision support and use in safety-critical systems are excluded under EULA §4.3. Apache-2.0 imposes no field-of-use restrictions on the separately licensed open-source works. The warranty disclaimer and limitation of liability in [Apache-2.0 Sections 7 and 8](https://www.apache.org/licenses/LICENSE-2.0) apply, including the exceptions where applicable law requires otherwise or the parties agree otherwise in writing. Each party remains responsible for its own obligations under applicable law.
> 2. **Adobe video plug-ins.** From v2.1.0 we voluntarily discontinued the Premiere Pro, After Effects and Media Encoder plug-ins in light of Adobe Developer Terms §6.17. Adobe did not request removal. Photoshop (`ZXI.8bi`) remains included under separate terms. See [regional scope and interchange](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md).
> 3. **This product includes DNG technology under license by Adobe.** This attribution is required in source and documentation under Adobe’s public, royalty-free [DNG Specification Patent License](https://helpx.adobe.com/camera-raw/digital-negative.html). Any compliant implementer can use that license without application or review. ZhenXiang (Wuxi) Technology Co., Ltd. has no affiliation or partnership with Adobe. Adobe does not sponsor, certify or endorse us. This product includes no Adobe DNG SDK source or binaries. The grant covers only Essential Claims for DNG-compliant reading or writing. It expressly excludes “(c) the implementation of file formats other than DNG”. It does not cover `.zxraw` itself or change the Apache-2.0 license for `libzxdec`. Keep the attribution with DNG functionality. See [metadata, revocation and warranty terms](COMMERCIAL.md).
> 4. **Legacy `v2.0.x` `.zxf` Compatibility:** Apache-2.0 `libzxdec` implements the unified public `ZXF2` profile introduced in `v2.1.0` and explicitly returns `ZXDEC_ERR_UNSUPPORTED` on excluded legacy `v2.0.x` layouts (such as isolated per-plane coding). Your own lawful legacy `v2.0.x` `.zxf` archives remain recoverable offline through the standalone **ZX-Codec Exporter** under EULA §2.4. Desktop Viewer access remains subject to its applicable license. The Exporter supports full multi-channel **OpenEXR** and **32-bit float TIFF** for primary Gray/RGB/RGBA channels only, rejecting unrepresentable `UINT` channels. See [supported formats](docs/SUPPORTED-FORMATS.md).

---

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`) · DNG specification attribution · This product includes DNG technology under license by Adobe.

Adobe’s public DNG Specification Patent License requires this attribution. It implies no Adobe endorsement, certification or partnership.
[Website (EN)](https://zxcodec.com/?lang=en) · [Specs](docs/specs/README.md) · [Supported Formats & ABI](docs/SUPPORTED-FORMATS.md) · [Full Benchmarks](docs/benchmarks.md) · [Fuzzing & Audit](docs/FUZZING-AND-AUDIT.md) · [Adobe Plug-ins Notice](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [Commercial](COMMERCIAL.md) · [Patent Policy](docs/legal/patent-policy.md) · [Credits](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
