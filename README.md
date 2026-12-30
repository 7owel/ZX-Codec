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
  <a href="https://pypi.org/project/pyzxdec/0.2.0/"><img src="https://img.shields.io/badge/pyzxdec-0.2.0-469AFF?style=flat&logo=pypi&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="pyzxdec 0.2.0 on PyPI" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec Continuous Fuzzing CI" height="20"></a>
</p>

**Lossless compression for high-bit-depth images, video and 3D volumes.**

A 14-channel EXR is fine. Opening it for the hundredth time gets old. If you keep reading the same frames or slicing the same CT volume, try a ZX local working copy.

**Reading ZX files.** [`libzxdec`](libzxdec/README.md) is a C++20 decoder with a stable C11 interface (ABI 1). This repo includes version 2.2.2, [specs](docs/specs/README.md) for all six public formats, test files and [benchmarks](#project-benchmarks). The decoder is available under Apache-2.0, including for commercial use. The read-only Python package [`pyzxdec 0.2.0`](https://pypi.org/project/pyzxdec/0.2.0/) bundles `libzxdec 2.2.0`. See the [changelog](CHANGELOG.md).

**Encoder & Desktop Suite.** Prebuilt encoders ([`zx-codec 2.2.2`](https://pypi.org/project/zx-codec/2.2.2/) on PyPI for supported 2D/video/HDR formats, excluding `.z3` volumes), the Windows Viewer/Player, and host plug-ins for Photoshop, DaVinci Resolve, Blender, and Cinema 4D ship in [Releases](https://github.com/7owel/ZX-Codec/releases/latest), free to start for personal, creator, and academic work (see [Licensing & Notices](#licensing--notices) below).

## Quick Start

To try the decoder without a compiler, get `zxdec-bench` for Windows or Linux from the [latest release](https://github.com/7owel/ZX-Codec/releases/latest). For larger tests, download the [4K samples](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) or the [battery CT volume](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) from v2.1.0.

**Build and check the decoder.** From the repo root, use Bash, a C++20 compiler and CMake 3.20 or later with a single-config generator. The last command checks the decoded fixtures against their SHA-256 hashes.

```bash
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 \
  --json --dir libzxdec/tests/fixtures
```

**Read files in Python.** Both Python packages have x86-64 wheels for Windows and Linux (`manylinux_2_28`).

```bash
python -m pip install pyzxdec==0.2.0
```

**Check the specs independently.** This Python script needs neither package. For ZXF2, use Python 3.14+ or a Python or system Zstd backend.

```bash
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures
```

**Optional encode & round trip.** Encode a sample and read it back (see [Licensing & Notices](#licensing--notices)):

```bash
python -m pip install zx-codec==2.2.2 numpy
python samples/benchmark_quick.py
```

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
- The historical six-format `libzxdec` fuzz baseline recorded 287,053,606 executions covering full decode and parser paths (exact completed full-decode count was not split out, and its 5,419 minimized inputs are not distributed). The 892 public corpus inputs belong to a separate C99 reference test (24,080,075,808 total executions: 23,563,312,749 header/framing probes and 516,763,059 full-image, region, and callback runs. 110,796,143 executions targeted full images).
- **Windows x64.** The desktop suite includes Viewer, Player and four plug-ins from ZX-Codec for Photoshop (`ZXI.8bi`), DaVinci Resolve (`ZXV1.dvcp`), Blender and Cinema 4D. Windows Shell and QuickLook are separate integrations. Host names describe compatibility only. The offline Exporter ships separately for Windows and Linux x86-64. The [macOS workflow](.github/workflows/ci-macos.yml) covers build and test jobs.

## Licensing & Notices

| Layer | License | What You Can Do |
| :--- | :--- | :--- |
| **Open-Source Pure Decoder**<br>`libzxdec`, `pyzxdec 0.2.0`, C99 reference (raster subset), 6 specs & vectors | **Apache-2.0**<br>([LICENSE](LICENSE) · [NOTICE](NOTICE)) | Apache-2.0 permits commercial use, including cloud APIs and paid decoding. `libzxdec` covers six public profiles. The C99 reference covers a raster subset. Encoders and `ZX-N1-BF16` are separate. Upstream FFmpeg builds linking `libzxdec` require `--enable-version3`. |
| **Standalone Tools & Writer**<br>Desktop suite, 4 host plug-ins, Shell/QuickLook, `zx-codec 2.2.2` | **Proprietary Freeware**<br>([EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) | Individuals working alone may use up to two directly controlled devices for eligible personal projects. Commissions qualify only for substantial independent creative work delivered as finished pieces and made on personally owned and controlled devices. Recognized schools, universities and nonprofit research institutions qualify for teaching and publication-oriented noncommercial research. Commercial R&D, paid conversion and data processing services fall outside these grants. See the EULA for all conditions. |
| **Enterprise Evaluation, Production & Commercial SDKs**<br>All 6 formats, `ZX-N1-BF16`, OEM & multi-machine trials | **30-Day Eval / Commercial**<br>([COMMERCIAL.md](COMMERCIAL.md)) | Each affiliated group or unaffiliated licensee gets one free evaluation per major version series, for 30 consecutive calendar days on one internal machine isolated from production. Keep evaluation outputs out of business use. Extensions and multi-machine trials need prior written consent. Enterprise production with proprietary tools requires a paid written license in advance. Commercial SDKs require a separate agreement. |
| **Offline Archive Exporter (`R_exit`)**<br>Portable Win x64 / Linux x86-64 binaries | **Proprietary Freeware**<br>([EULA](docs/licenses/LICENSE-FREEWARE-EULA.en.txt) · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)) | Individuals and organizations can use a lawfully obtained standalone exporter offline for free to recover their own lawfully created archives, including supported `v2.0.x` `.zxf` files. See the release’s format matrix for recovery options. Use it only for your own archives. Encoding, pipeline integration and commercial services for others are excluded. |

> **Important Notices:**
> 1. **General-purpose storage (non-medical):** ZX-Codec and `.z3` are general-purpose storage tools. Neither is registered, filed or certified as a medical device. Proprietary software excludes clinical diagnosis, clinical decision support, and safety-critical use under the EULA. Apache-2.0 imposes no field-of-use restrictions on the separately licensed open-source code and is provided AS IS under [Apache-2.0 Sections 7–8](https://www.apache.org/licenses/LICENSE-2.0).
> 2. **Adobe video plug-ins:** Starting with v2.1.0, we voluntarily stopped shipping the Premiere Pro, After Effects and Media Encoder plug-ins in light of Adobe’s Developer Terms. Adobe did not ask us to remove them. We still ship the Photoshop plug-in (`ZXI.8bi`) under separate terms. See [ADOBE-VIDEO-PLUGINS-NOTICE.md](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md).
> 3. **This product includes DNG technology under license by Adobe.** Required attribution under Adobe's public, royalty-free [DNG Specification Patent License](https://helpx.adobe.com/camera-raw/digital-negative.html). ZhenXiang (Wuxi) Technology Co., Ltd. has no affiliation, endorsement, certification, or partnership with Adobe, and ships no Adobe DNG SDK code or binaries. The grant covers DNG-compliant I/O only (not `.zxraw` itself) and does not alter `libzxdec`'s Apache-2.0 license.
> 4. **Legacy `v2.0.x` `.zxf` files:** Open-source `libzxdec` implements the unified `ZXF2` profile (`v2.1.0+`) and returns `ZXDEC_ERR_UNSUPPORTED` on excluded `v2.0.x` layouts. Your own lawful `v2.0.x` `.zxf` archives remain recoverable offline via the standalone **ZX-Codec Exporter** (to full multi-channel OpenEXR or primary-channel 32-bit float TIFF; see [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)).

---

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`) · This product includes DNG technology under license by Adobe. (Required under Adobe's public DNG Specification Patent License, implying no Adobe endorsement or partnership.)

[Website (EN)](https://zxcodec.com/?lang=en) · [Specs](docs/specs/README.md) · [Supported Formats & ABI](docs/SUPPORTED-FORMATS.md) · [Full Benchmarks](docs/benchmarks.md) · [Fuzzing & Audit](docs/FUZZING-AND-AUDIT.md) · [Adobe Plug-ins Notice](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [Commercial](COMMERCIAL.md) · [Patent Policy](docs/legal/patent-policy.md) · [Credits](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
