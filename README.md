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
  <a href="#benchmarks-symmetric-c20-and-3d-ct">Benchmarks</a> ·
  <a href="docs/specs/README.md">Specs</a> ·
  <a href="COMMERCIAL.md">Commercial</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">Releases</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=090D16&color=4148E3&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec Continuous Fuzzing CI" height="20"></a>
</p>

**`libzxdec` is an Apache-2.0 multi-core C++20 pure decoder (no encoder in this repo) plus complete 6-format bit-level wire specifications** for high-bit-depth lossless media: multi-channel float HDR (`.zxf`), 16-bit straight-alpha video (`.zxv1`), 16-bit layered P3 (`.zxil`), camera RAW (`.zxraw`), lossless stills (`.zxi`), and single-file industrial and research volumes (`.z3`).

**ZX-Codec `v2.2.1` (`libzxdec 2.2.1`, C11 ABI 1, vendored Zstd `1.6.0`)** adds pure-decode acceleration (non-exclusive per-patch development comparisons, C11 ABI 1 and bitstreams unchanged): 16-bit 3/4-plane `ZIF1` video (`7.90–9.54x` on 4K16 synthetic single-packet checks), `.z3` diagonal prefix/PCLMUL reads (`1.76–2.87x` across 28 1T/4T battery CT cases: 1T `1.84–2.87x`, 4T `1.76–2.85x`), `.zxil` 4-channel interleave (`2.27x` on 5-layer full-read 1T), and `.zxraw` mode-5/rANS decoding (`1.47x` on mode-5 full-image 1T, `1.16x` on 47MP full-image 1T). It builds on `v2.2.0`, which adds signed 16-bit B48 volume reads (`0x101`) alongside existing unsigned 16-bit profiles, random-access streaming callbacks for large `.zxv1` files, strip-level `.zxraw` ROI decoding, overlapping 3D brick deduplication, and shared-anchor multi-plane `.zxf` batch reads while resolving the earlier 47MP 16-bit `.zxi` single-thread slowdown. Release badges, downloads and `pip install zx-codec` refer to published packages. Check the license and format matrix supplied with each package.

**Encoders, desktop apps and host plug-ins are proprietary.** Eligible individuals, independent freelancers and non-commercial academic users may use them free outside EULA §4.1(3)–(5) restricted activities. Enterprises have one free 30-day isolated single-machine non-production evaluation under §2.3. Production use requires a prior paid written license. See the [EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.en.txt) and [licensing guide](COMMERCIAL.md).

## Quick Start

```bash
# Build and test (all 6 formats + SHA-256 fixture checks) Apache-2.0 libzxdec (CMake >= 3.20, single-config shell)
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json --dir libzxdec/tests/fixtures
```

```bash
# Independent zero-libzxdec Python spec decoder (ZXF2 needs Python 3.14+ or a Python/system Zstd backend)
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures

# Local Python encode/decode round-trip check (proprietary freeware wheels, Win/Linux x86-64)
pip install zx-codec numpy && python samples/benchmark_quick.py
```

Zero-build Windows/Linux `zxdec-bench` verification bundles ship on [Latest Release](https://github.com/7owel/ZX-Codec/releases/latest), while the optional full-resolution sample packs ([`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) and [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)) use permanent `v2.1.0` Release links. Live in-browser WASM verification runs at [zxcodec.com/?lang=en](https://zxcodec.com/?lang=en).

<p align="center">
  <img src="assets/demos/zx-codec-v220-showcase.webp" alt="ZX-Codec desktop showcase: Windows Explorer native thumbnails, 4K 16-bit straight-alpha playback, and 3D industrial CT tri-axis slicing" width="100%">
</p>

## Benchmarks: Symmetric C++20 and 3D CT

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-en-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-en-dark.svg" alt="libzxdec 2.2.0 6-format 16T native decode throughput and symmetric pure C++ OpenEXR, FFV1, and libjxl baselines" width="100%">
  </picture>
</p>

### 1. Symmetric Pure C++20 (`repro_fair_cpp/`, Same-Process, Per-Round SHA-256 on Tight Paths)

`libzxdec 2.2.0` (vendored `Zstd 1.6.0`), native C++ **OpenEXR 3.1.5** (`Imf::InputFile`), and native C **FFmpeg `libavcodec 60.31.102`** (preloaded in-memory `AVPacket`s) run inside the same C++20 binary on an idle **AMD Ryzen 9 9950X3D (WSL2 Ubuntu 24.04, GCC `13.3.0`)** with identical thread budgets and per-round FIPS 180-4 SHA-256 checks on every tight-output decode path (the zero-copy raw `AVFrame` control skips planar copy and per-round hashing by design as an FFmpeg lower bound). All 12 raw JSON logs are documented in [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md).

| Workload & Symmetric Timing Boundary | `libzxdec 2.2.0` P50 (Throughput) | Native C/C++ Baseline P50 | Ratio & Trade-Offs |
| :--- | ---: | ---: | :--- |
| **4K 14ch *The Lone Monk* (`315.19 MB`)** · 16T Prealloc Reuse | **14.07 ms** (`21,363 MiB/s`) | EXR ZIP `70.89 ms` · PIZ `82.92 ms` | **`5.04x`** vs ZIP · **`5.89x`** vs PIZ (`162.99` vs `206.7 / 202.5 MB`) |
| **4K 14ch *The Lone Monk*** · 16T Fresh Open + Alloc + Close | **100.37 ms** (`2,995 MiB/s`) | EXR ZIP `174.48 ms` · PIZ `201.58 ms` | **`1.74x`** vs ZIP · **`2.01x`** vs PIZ (`~86–119 ms` fresh-vs-reuse delta on both, covering open, alloc, page-fault, and close) |
| **4K 14ch *The Lone Monk*** · 1T Reuse / 1T Fresh | **130.24** / **218.13 ms** | ZIP `880.18 / 974.53` · PIZ `901.46 / 994.09` | Reuse **`6.76x / 6.92x`** · Fresh **`4.47x / 4.56x`** |
| **4K 16-bit Straight-Alpha 30f (`1,990.66 MB`, `gbrap16le`)** · 16T | **128.98 ms** (**`232.60 fps`**) | FFV1 tight `1,094.62` · raw `AVFrame` `1,053.29 ms` | **`8.49x`** tight (per-round SHA-256) · **`8.17x`** raw `AVFrame` (zero-copy lower bound) · 100% hidden RGB under `alpha==0` · standalone 30f FFV1 `13.4%` smaller |
| **4K 16-bit Straight-Alpha 30f** · 1T In-Memory `libavcodec` | **755.14 ms** (`39.73 fps`) | FFV1 tight `12,438.52` · raw `12,298.35 ms` | **`16.47x`** tight (per-round SHA-256) · **`16.29x`** raw `AVFrame` (zero-copy lower bound) |
| **1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`)** · 16T | `666.10 ms` (`90.08 fps`, `106.7 MB`) | **FFV1** tight **`424.12 ms`** (`83.3 MB`) | **`0.64x` — FFV1 wins** (`1.57x` faster, `21.9%` smaller) |
| **1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`)** · 16T | `797.86 ms` (`225.60 fps`, `174.1 MB`) | **FFV1** tight **`658.70 ms`** (`140.3 MB`) | **`0.83x` — FFV1 wins** (`1.21x` faster, `19.4%` smaller) |

*Full Win11 all-6-format timings (including the resolved 47MP 16-bit `.zxi` path at `114.36 ms` 1T / `2.68x` vs C99 scalar and `41.52 ms` / `6,491 MiB/s` at 16T, regional `.zxv1` encoder build boundaries, streaming callbacks, and signed `int16` 3D volume scaling), historical 4-tier cold physical disk matrices, A100 PyTorch DataLoader runs, and 19-camera DNG suites are detailed in [`docs/benchmarks.md`](docs/benchmarks.md).*

### 2. 3.01 GB Industrial 3D CT: Single-File `.z3` vs `Zarr 3 Sharding (Blosc1)`

Measured on an idle **Ryzen 9 9950X3D (16T, Windows 11, warm OS cache, per-round SHA-256)** across `Li_Fe_S2` (`1,152 × 1,142 × 1,142 uint16`, `3,004.79 MB` raw voxels, Zenodo `17010124`). Zarr 3 uses `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (**Blosc1 C library**, `blosc2` not installed and not claimed), evaluated on both standard sequential reads and an optimized synchronous `FusedCodecPipeline` 16-worker path.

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

- **Trade-offs, memory & signed `int16` scaling**: Under warm OS cache, `.z3` B48 reaches **3,759 MiB/s** (`15.11x` 16T scaling), beats standard sharded Zarr 3 by **`5.01x`** on random `16×96³` ROIs (`14.10` vs `70.62 ms`), stays **`2.75x`** faster even against the optimized synchronous 16-worker Zarr 3 pipeline (`38.80 ms`), and reaches **`12.60x`** (`3.19` vs `40.18 ms`, `5,012.9 p/s`) on overlapping ROIs via brick deduplication. On signed 16-bit B48 (`0x101`, `583×512×512`), `libzxdec 2.2.0` decodes the full volume in **`65.71 ms`** (**`4,436 MiB/s`**, `15.41x` scaling vs 1T). **Where Zarr 3 wins**: 4 of the 5 tested Zarr 3 configurations finish end-to-end write faster (`2,337.9–3,170.3 ms` while holding the full `3.005 GB` volume in RAM, whereas `FineChunk` takes `6,290.8 ms`, compared with `.z3` streaming at `5,801.6 ms` B48 / `5,817.2 ms` B64 within **`23.81–26.30 MiB`** peak RAM), and unsharded `2,917`-file Zarr 3 edges `.z3` on fresh-open full-volume read (`984.9` vs `1,172.1 ms`, while hot full read favors `.z3` at `762.3` vs `892.8 ms`).
- **Baseline reproduction**: Download [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) (`1.912 GB`, permanent `v2.1.0` sample link) for direct `zxdec-bench` decoding, or reproduce the 5 baseline Zarr 3 configurations and standard random ROI reads via `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3` (for side-by-side real CT timing, replace `--synthetic 128x128x128` with `--tiff-zip <path> --z3-file <path> --libzxdec <path>` as shown in [`docs/benchmarks.md`](docs/benchmarks.md) Section 2.4, noting that `repro/bench_zarr3_ct3d.py` covers standard sequential Zarr 3 indexing and random ROIs rather than the separate synchronous `read_sync` pipeline or overlapping ROI schedule).

## Integration, Ecosystem & Audit

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/open-decoder-architecture-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/open-decoder-architecture-en-light.svg">
    <img src="assets/charts/open-decoder-architecture-en-dark.svg" alt="libzxdec 2.2.0 open-source decoder architecture, 47-function C11 ABI 1, and dual-track licensing boundaries" width="100%">
  </picture>
</p>

- **C11 / C++20 library (`libzxdec/`, `215` files / `4.01 MB`).** ABI 1 exposes **47 functions** (`0` encoder symbols, `0` static third-party symbol leaks verified on Linux `nm` and Windows `dumpbin`, with macOS ARM64 `Mach-O` symbol-leak gates configured in the [macOS workflow](.github/workflows/ci-macos.yml) to run on push). All 44 previous entry points remain, with three new `zxdec_volume_read_*_typed` functions for signed 16-bit (`0x101`) volumes. Read the `sample_type` returned by `zxdec_get_info` before allocating a volume buffer. The [C11 header](libzxdec/include/zxdec/zxdec.h), [C++20 wrapper](libzxdec/include/zxdec/zxdec.hpp) and [format matrix](docs/SUPPORTED-FORMATS.md) document buffer sizes, status codes and integrity checks. Both `find_package(libzxdec CONFIG REQUIRED)` and `pkg-config` are supported.
- **OpenImageIO & FFmpeg reference adapters**: `libzxdec/examples/oiio_contract_adapter.cpp` and `ffmpeg_contract_adapter.cpp` are reference contract adapters (not upstream merged integrations). [Upstream FFmpeg](https://ffmpeg.org/doxygen/trunk/md_LICENSE.html) builds linking Apache-2.0 `libzxdec` **must** pass `--enable-version3`.
- **Independent spec checks & fuzzing audit**: [`docs/specs/verify_specs.py`](docs/specs/verify_specs.py) (zero `libzxdec` calls) independently decodes and verifies full pixel/voxel FIPS 180-4 SHA-256 parity across 4 bundled fixtures covering 3 formats (`sample.zxf` via standard RFC 8878 Zstd, `sample.zxraw` in pure Python, and unsigned `sample.zxv3d` B48 + `sample_b48root.zxv3d` B48root in pure Python with 3-tier CRC-32), alongside `reference/zxi_c99` for `ZXI` (4 of 6 formats have independent non-`libzxdec` reference decoders, while `ZXIL` and `ZXV1` are verified by `libzxdec` SIMD-vs-scalar CTest parity). For historical audit and fuzzing results, tool versions and sample coverage, see [`docs/FUZZING-AND-AUDIT.md`](docs/FUZZING-AND-AUDIT.md).
- **Desktop suite & host integrations**: Windows x64 installer ships Viewer, Player (1-click `.mov` rewrap), **4 Native Creative Host Plug-ins** (Adobe Photoshop `ZXI.8bi`, DaVinci Resolve `ZXV1.dvcp`, Blender, Cinema 4D) + **Windows Shell/QuickLook** integration, plus portable Windows/Linux x86-64 Offline Exporter (`R_exit`) and `win_amd64` / `manylinux_2_28_x86_64` Python wheels. The [macOS workflow](.github/workflows/ci-macos.yml) defines Apple Silicon build and test checks.

## Licensing, Compliance & Legacy Compatibility

| Tier | License | Permitted Scope & Key Obligations |
| :--- | :--- | :--- |
| **Open-Source Pure Decoder**<br>`libzxdec`, C99 ref, 6 specs, vectors | **Apache-2.0**<br>([LICENSE](LICENSE) · [NOTICE](NOTICE)) | Permanently free worldwide for personal, open-source and commercial use of `libzxdec` (six documented public profiles), `reference/zxi_c99` (supported raster subset) and the public specifications. This includes paid SaaS, cloud APIs and paid decoding or read-side conversion. Encoders and `ZX-N1-BF16` are excluded. Separate terms apply to third-party components such as FFmpeg (`--enable-version3`) and to DNG-compliant functionality (Adobe attribution). |
| **Proprietary Freeware**<br>Desktop suite, 4 host plug-ins, Shell/QuickLook, PyPI wheels | **Proprietary Freeware**<br>([EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) | Free use within each package’s supported formats for eligible **natural persons / independent freelancers** (EULA §2.1, up to 2 directly controlled devices) and **non-commercial schools, universities, and research labs** (EULA §2.2), outside EULA §4.1(3)–(5) restricted activities. |
| **Enterprise / Org Production & SDKs**<br>All 6 formats (**incl. 8-bit `.zxi`**), `ZX-N1-BF16` | **30-Day Eval / Paid License**<br>([COMMERCIAL.md](COMMERCIAL.md)) | Enterprises and organizations have one free **30-day isolated single-machine non-production evaluation** under EULA §2.3. Formal production with proprietary tools requires a **prior paid written license**. Commercial SDKs require a separate agreement. For a multi-machine proof of concept, see `COMMERCIAL.md` §4. |
| **Perpetual Free Offline Exporter (`R_exit`)**<br>Portable Win x64 / Linux x86-64 binaries | **Proprietary Freeware**<br>(EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)) | Permanently free offline recovery of **your own lawful archives** to PNG, TIFF, OpenEXR, DNG, MOV or slices, including legacy `v2.0.x` `.zxf` archives. No activation or telemetry. Paid third-party processing services are excluded. |

> **Mandatory Legal Notices:**
> 1. **Industrial and research use.** ZX-Codec is designed for general-purpose storage. The `.z3` examples concern industrial inspection and research. These tools are not registered, filed or certified medical devices. For ZhenXiang’s separately distributed proprietary software, direct use for clinical diagnosis or clinical decision support and use in safety-critical systems are excluded under EULA §4.3. Apache-2.0 imposes no field-of-use restrictions on the separately licensed open-source works. The warranty disclaimer and limitation of liability in [Apache-2.0 Sections 7 and 8](https://www.apache.org/licenses/LICENSE-2.0) apply, including the exceptions where applicable law requires otherwise or the parties agree otherwise in writing. Each party remains responsible for its own obligations under applicable law.
> 2. **Adobe Video Plug-ins:** Adobe Photoshop (`ZXI.8bi`) remains supported, while Premiere Pro, After Effects, and Media Encoder plug-ins were removed starting in `v2.1.0` under Adobe Developer Terms §6.17 / §6.12 (see [`docs/ADOBE-VIDEO-PLUGINS-NOTICE.md`](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)).
> 3. **Adobe DNG attribution.** `libzxdec` contains no Adobe DNG SDK source or binaries. ZhenXiang is independent of Adobe and has no Adobe endorsement or certification. “This product includes DNG technology under license by Adobe.” Retain the attribution in source and documentation for DNG-compliant functionality. [Adobe’s DNG Specification Patent License](https://helpx.adobe.com/camera-raw/digital-negative.html) covers Essential Claims for DNG-compliant reading or writing and excludes “(c) the implementation of file formats other than DNG”. The grant does not cover `.zxraw` itself. See [the licensing guide](COMMERCIAL.md) for metadata interoperability, defensive revocation and warranty terms.
> 4. **Legacy `v2.0.x` `.zxf` Compatibility:** Apache-2.0 `libzxdec` implements the unified public `ZXF2` profile introduced in `v2.1.0` and explicitly returns `ZXDEC_ERR_UNSUPPORTED` on excluded legacy `v2.0.x` layouts (such as isolated per-plane coding). Your own lawful legacy `v2.0.x` `.zxf` archives remain recoverable offline through the standalone **ZX-Codec Exporter** under EULA §2.4. Desktop Viewer access remains subject to its applicable license. The Exporter supports full multi-channel **OpenEXR** and **32-bit float TIFF** for primary Gray/RGB/RGBA channels only, rejecting unrepresentable `UINT` channels. See [supported formats](docs/SUPPORTED-FORMATS.md).

---

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`) · This product includes DNG technology under license by Adobe.  
[Website (EN)](https://zxcodec.com/?lang=en) · [Specs](docs/specs/README.md) · [Supported Formats & ABI](docs/SUPPORTED-FORMATS.md) · [Full Benchmarks](docs/benchmarks.md) · [Fuzzing & Audit](docs/FUZZING-AND-AUDIT.md) · [Adobe Plug-ins Notice](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [Commercial](COMMERCIAL.md) · [Patent Policy](docs/legal/patent-policy.md) · [Credits](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
