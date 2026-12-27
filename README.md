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

**`libzxdec` is an Apache-2.0 multi-core C++20 pure decoder (no encoder in this repo) plus complete 6-format bit-level wire specifications** for high-bit-depth lossless media: multi-channel float HDR (`.zxf`), 16-bit straight-alpha video (`.zxv1`), 16-bit layered P3 (`.zxil`), camera RAW (`.zxraw`), lossless stills (`.zxi`), and single-file 3D CT volumes (`.z3`).

**Encoders, desktop apps, and host plug-ins are separately distributed proprietary software**—free for individuals, independent freelancers, and non-commercial academia, with a 30-day isolated single-machine enterprise evaluation ([`EULA-2026.12-v6`](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) and paid written licensing for enterprise production ([`COMMERCIAL.md`](COMMERCIAL.md))—and you can generate `.zx*` files and verify bit-exact round-trips locally right now with `pip install zx-codec` and `libzxdec`.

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

Zero-build Windows/Linux `zxdec-bench` verification bundles and optional full-resolution samples ship on [Latest Release](https://github.com/7owel/ZX-Codec/releases/latest). Live in-browser WASM verification runs at [zxcodec.com/?lang=en](https://zxcodec.com/?lang=en).

<p align="center">
  <img src="assets/demos/demo1-desktop-all-formats-en.webp" alt="ZX-Codec desktop showcase covering Explorer thumbnails, 4K 1:1 viewer, 16-bit Display P3 layers, multi-channel float HDR, 47MP RAW, 16-bit straight-alpha video player, and 3D CT tri-axis slicing" width="100%">
</p>

## Benchmarks: Symmetric C++20 and 3D CT

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-en-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-en-dark.svg" alt="libzxdec 6-format 16T native decode throughput and symmetric pure C++ OpenEXR, FFV1, and libjxl baselines" width="100%">
  </picture>
</p>

### 1. Symmetric Pure C++20 (`repro_fair_cpp/`, Same-Process, Per-Round SHA-256 on Tight Paths)

`libzxdec`, native C++ **OpenEXR 3.1.5** (`Imf::InputFile`), and native C **FFmpeg `libavcodec 60.31.102`** (preloaded in-memory `AVPacket`s) run inside the same C++20 binary on **AMD Ryzen 9 9950X3D (WSL2 Ubuntu 24.04, GCC `13.3.0`)** with identical thread budgets and per-round FIPS 180-4 SHA-256 checks on every tight-output decode path (the zero-copy raw `AVFrame` control skips planar copy and per-round hashing by design as an FFmpeg lower bound). Raw JSON logs in [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md) were recorded on `libzxdec 2.1.0` (bundled `Zstd 1.5.7`), while subsequent `main` upgraded vendored `Zstd` to `1.6.0` (CVE fix) and this suite was not rerun on `1.6.0`.

| Workload & Symmetric Timing Boundary | `libzxdec` P50 (Throughput) | Native C/C++ Baseline P50 | Ratio & Trade-Offs |
| :--- | ---: | ---: | :--- |
| **4K 14ch *The Lone Monk* (`315.19 MB`)** · 16T Prealloc Reuse | **15.47 ms** (`19,432 MiB/s`) | EXR ZIP `71.95 ms` · PIZ `89.30 ms` | **`4.65x`** vs ZIP · **`5.77x`** vs PIZ (`162.99` vs `206.7 / 202.5 MB`) |
| **4K 14ch *The Lone Monk*** · 16T Fresh Open + Alloc + Close | **104.41 ms** (`2,879 MiB/s`) | EXR ZIP `173.08 ms` · PIZ `200.21 ms` | **`1.66x`** vs ZIP · **`1.92x`** vs PIZ (`~89–111 ms` total fresh-vs-reuse delta on both, covering open, alloc, page-fault, and close) |
| **4K 14ch *The Lone Monk*** · 1T Reuse / 1T Fresh | **157.14** / **245.06 ms** | ZIP `884.86 / 973.65` · PIZ `900.76 / 1,000.62` | Reuse **`5.63x / 5.73x`** · Fresh **`3.97x / 4.08x`** |
| **4K 16-bit Straight-Alpha 30f (`1,990.66 MB`, `gbrap16le`)** · 16T | **137.70 ms** (**`217.9 fps`**) | FFV1 tight `1,046.44` · raw `AVFrame` `1,032.35 ms` | **`7.60x`** tight (per-round SHA-256) · **`7.50x`** raw `AVFrame` (zero-copy, no per-round hash lower bound) · 100% hidden RGB under `alpha==0` · standalone 30f FFV1 `12.7%` smaller |
| **4K 16-bit Straight-Alpha 30f** · 1T In-Memory `libavcodec` | **875.47 ms** (`34.3 fps`) | FFV1 tight `12,553.28` · raw `12,533.62 ms` | **`14.34x`** tight (per-round SHA-256) · **`14.32x`** raw `AVFrame` (zero-copy, no per-round hash lower bound) |
| **1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`)** · 16T | `694.53 ms` (`86.4 fps`, `106.7 MB`) | **FFV1** tight **`443.95 ms`** (`83.3 MB`) | **`0.64x` — FFV1 wins** (`1.56x` faster, `21.9%` smaller) |
| **1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`)** · 16T | `829.51 ms` (`217.0 fps`, `174.1 MB`) | **FFV1** tight **`688.81 ms`** (`140.3 MB`) | **`0.83x` — FFV1 wins** (`1.20x` faster, `19.4%` smaller) |

*Cross-tool Win11 all-6-format timings, known 47MP 16-bit `.zxi` 1T regression (`0.64x` vs C99 scalar), 4-tier cold physical disk matrices, A100 PyTorch DataLoader runs, and 19-camera DNG suites are separated in [`docs/benchmarks.md`](docs/benchmarks.md).*

### 2. 3.01 GB Industrial 3D CT: Single-File `.z3` vs `Zarr 3 Sharding (Blosc1)`

Measured on **Ryzen 9 9950X3D (16T, Windows 11, warm OS cache, 3-round P50, per-round SHA-256)** across `Li_Fe_S2` (`1,152 × 1,142 × 1,142 uint16`, `3,004.79 MB` raw voxels, Zenodo `17010124`). Zarr 3 uses `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (**Blosc1 C library**, `blosc2` not installed and not claimed).

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-light.svg">
    <img src="assets/charts/ct3d-z3-vs-zarr3-blosc1-en-dark.svg" alt="3.01 GB industrial 3D CT benchmark comparing single-file .z3 against Zarr 3 Sharding Blosc1" width="100%">
  </picture>
</p>

| Format (`16T`, `3,004.79 MB` Raw) | Files | Size (Ratio) | E2E Write | Full Read (Alloc / Hot) | Fresh-Handle Slices XY / XZ / YZ (ms) | Hot `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: |
| **ZXV3D B48 (`.z3`)** | **1** | **1.912 GB** (`1.57x`) | **1,683.0 ms** | `1,097.2` / **796.6 ms** | **4.0 / 36.7 / 41.9** | **26.6 ms** (**601.3 p/s**) |
| **ZXV3D B64 (`.z3`)** | **1** | **1.894 GB** (`1.59x`) | **1,738.8 ms** | `1,084.3` / **783.1 ms** | **3.3 / 48.3 / 52.4** | **28.3 ms** (**565.9 p/s**) |
| Zarr 3 Sharded Blosc1 Zstd3 Shuffle | 82 | `2.049 GB` (`1.47x`) | `3,122.0 ms` | `1,606.4` / `1,406.7 ms` | `26.8 / 101.0 / 95.8` | `74.7 ms` (`214.3 p/s`) |
| Zarr 3 Sharded Blosc1 Zstd3 Bitshuf | 82 | `2.047 GB` (`1.47x`) | `2,865.8 ms` | `1,578.9` / `1,415.5 ms` | `25.7 / 96.0 / 89.9` | `76.5 ms` (`209.2 p/s`) |
| Zarr 3 Sharded Blosc1 LZ4 Shuffle | 82 | `2.539 GB` (`1.18x`) | `2,366.9 ms`* | `1,583.4` / `1,400.1 ms` | `26.9 / 96.7 / 90.1` | `74.2 ms` (`215.5 p/s`) |
| Zarr 3 Sharded FineChunk Zstd3 | 451 | `2.046 GB` (`1.47x`) | `6,599.8 ms` | `3,689.4` / `3,530.0 ms` | `48.1 / 178.5 / 175.7` | `109.2 ms` (`146.6 p/s`) |
| Zarr 3 Unsharded Blosc1 Zstd3 | 2,917 | `2.049 GB` (`1.47x`) | `3,163.0 ms` | **1,060.5** / `937.8 ms` | `28.1 / 97.0 / 112.8` | `57.2 ms` (`279.8 p/s`) |

- **Trade-offs & memory**: Under warm OS page cache, hot-handle orthogonal slices for `.z3` B48 hit **2.18 / 30.10 / 32.34 ms** (vs Zarr 3 Sharded Bitshuffle `24.72 / 95.83 / 86.50 ms`), and streaming encode peaks at **23.81–27.22 MiB** RAM. Unsharded 2,917-file Zarr edges `.z3` on fresh-open full-volume alloc read (`1,060.5` vs `1,084.3 / 1,097.2 ms`), and `*`LZ4 RAM-only write (`1,620.4 ms`, excluding raw disk read) is slightly faster while its same-boundary disk-to-disk E2E write is `2,366.9 ms` (vs `.z3` B48 `1,683.0 ms`) at `+32.8%` larger volume size.
- **Reproduce**: Download `ZX-Codec-Battery-CT-Full.z3` (`1.912 GB`) from [Releases](https://github.com/7owel/ZX-Codec/releases/latest) or run `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3`.

## Integration, Ecosystem & Audit

- **C11 / C++20 library (`libzxdec/`)**: `44` locked C11 ABI 1 symbols (`zxdec/zxdec.h`), header-only C++20 RAII (`zxdec/zxdec.hpp`), standard CMake `find_package(libzxdec CONFIG REQUIRED)` and `pkg-config`, zero static vendored symbol leaks (`nm = 0` / `dumpbin = 0`). Status codes, stride rules, and checksum boundaries: [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md).
- **OpenImageIO & FFmpeg reference adapters**: `libzxdec/examples/oiio_contract_adapter.cpp` and `ffmpeg_contract_adapter.cpp` are reference contract adapters (not upstream merged integrations). Upstream FFmpeg builds linking Apache-2.0 `libzxdec` **must** pass `--enable-version3`.
- **Independent spec checks & fuzzing audit**: [`docs/specs/verify_specs.py`](docs/specs/verify_specs.py) (1,282 lines, zero `libzxdec` calls) independently decodes and verifies full pixel/voxel FIPS 180-4 SHA-256 parity across 4 bundled fixtures covering 3 formats (`sample.zxf` via standard RFC 8878 Zstd, `sample.zxraw` in pure Python, and `sample.zxv3d` B48 + `sample_b48root.zxv3d` B48root in pure Python with 3-tier CRC-32), alongside `reference/zxi_c99` for `ZXI` (4 of 6 formats have independent non-`libzxdec` reference decoders, while `ZXIL` and `ZXV1` are verified by `libzxdec` SIMD-vs-scalar CTest parity). Source audit metrics, `287.05M`-run 6-format `libzxdec` / `24.08B`-run C99 fuzzing details, and sample-pack footnotes: [`docs/FUZZING-AND-AUDIT.md`](docs/FUZZING-AND-AUDIT.md).
- **Desktop suite & host integrations**: Windows x64 installer ships Viewer, Player (1-click `.mov` rewrap), **4 Native Creative Host Plug-ins** (Adobe Photoshop `ZXI.8bi`, DaVinci Resolve `ZXV1.dvcp`, Blender, Cinema 4D) + **Windows Shell/QuickLook** integration, plus portable Windows/Linux x86-64 Offline Exporter (`R_exit`) and `win_amd64` / `manylinux_2_28_x86_64` Python wheels. Current `macos-15` ARM64 CI covers both `reference/zxi_c99` and C++20 `libzxdec` (`8/8` CTest, install/`pkg-config`, and `nm` symbol-leak gate on GitHub `macos-15` Apple Silicon runners, while real hardware ARM64/NEON throughput benchmarks are not yet published).

## Licensing, Compliance & Legacy Compatibility

| Tier | License | Permitted Scope & Key Obligations |
| :--- | :--- | :--- |
| **Open-Source Pure Decoder**<br>`libzxdec`, C99 ref, 6 specs, vectors | **Apache-2.0**<br>([LICENSE](LICENSE) · [NOTICE](NOTICE)) | Permanently free worldwide for personal, OSS, and commercial decoding of all 6 public formats (zero encoders, **`ZX-N1-BF16` physically excluded**, FFmpeg builds **must pass `--enable-version3`**). |
| **Proprietary Freeware**<br>Desktop suite, 4 host plug-ins, Shell/QuickLook, PyPI wheels | **Proprietary Freeware**<br>([EULA-2026.12-v6](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) | Free read and write across all 6 formats for **natural persons / independent freelancers** (EULA §2.1, up to 2 directly controlled devices) and **non-commercial schools, universities, and research labs** (EULA §2.2). |
| **Enterprise / Org Production & SDKs**<br>All 6 formats (**incl. 8-bit `.zxi`**), `ZX-N1-BF16` | **30-Day Eval / Paid License**<br>([COMMERCIAL.md](COMMERCIAL.md)) | Registered enterprises and organizations of any size get one free **30-day isolated 1-machine eval** (multi-machine PoC via `COMMERCIAL.md §4`). **Formal commercial production using proprietary encoders/tools across all 6 formats—expressly including 8-bit `.zxi`—and commercial SDKs / `ZX-N1-BF16` require a paid written license.** |
| **Perpetual Free Offline Exporter (`R_exit`)**<br>Portable Win x64 / Linux x86-64 binaries | **Proprietary Freeware**<br>(EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)) | Permanently free offline archive recovery back to PNG, TIFF, OpenEXR, DNG, MOV, or slices (including legacy `v2.0.x` `.zxf` archives, zero activation, zero telemetry). |

> **Mandatory Legal Notices:**
> 1. **Non-Clinical Scope:** `.z3` and all ZX-Codec software are general-purpose lossless codecs, **not registered or certified medical devices**, and must not be used for clinical diagnosis or safety-critical systems (`EULA §4.3`).
> 2. **Adobe Video Plug-ins:** Adobe Photoshop (`ZXI.8bi`) remains supported, while Premiere Pro, After Effects, and Media Encoder plug-ins were removed starting in `v2.1.0` under Adobe Developer Terms §6.17 / §6.12 (see [`docs/ADOBE-VIDEO-PLUGINS-NOTICE.md`](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)).
> 3. **Adobe DNG Specification Notice (Zero Adobe DNG SDK Code):** `libzxdec` contains **zero Adobe DNG SDK source code or binaries**, and its own source tree is licensed exclusively under **Apache-2.0** (alongside the four permissive MIT/BSD/CC0 decode-only third-party libraries listed in [`NOTICE`](NOTICE)). The attribution *"This product includes DNG technology under license by Adobe."* is displayed solely under Adobe's separate, public, worldwide, royalty-free **Digital Negative (DNG) Specification Patent License** for clean-room parsing of DNG-compliant companion metadata (such as `.zxraw` DNG linearization tags) without modifying Apache-2.0. Enterprises shipping Apache-2.0 `libzxdec` to decode `.zxraw` do **not** need to sign a separate agreement with or pay royalties to Adobe to rely on that public patent grant, provided they retain the required attribution notice in source and documentation where DNG-compliant functionality is distributed and abide by Adobe's published DNG Specification Patent License terms (including its DNG-specific defensive revocation clause, with no third-party patent warranty per Apache-2.0 Section 7).
> 4. **Legacy `v2.0.x` `.zxf` Compatibility:** Apache-2.0 `libzxdec` implements the unified public `ZXF2` profile introduced in `v2.1.0` and explicitly returns `ZXDEC_ERR_UNSUPPORTED` on excluded legacy `v2.0.x` layouts (such as isolated per-plane coding). All lawfully held historical `v2.0.x` `.zxf` archives remain permanently readable and bit-exact exportable offline via the free standalone **ZX-Codec Exporter** (Windows/Linux, zero activation) and desktop Viewer to full multi-channel **OpenEXR** (or **32-bit float TIFF** for primary Gray/RGB/RGBA channels only, refusing unrepresentable `UINT` channels, see [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md)).

---

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`) · This product includes DNG technology under license by Adobe.  
[Website (EN)](https://zxcodec.com/?lang=en) · [Specs](docs/specs/README.md) · [Supported Formats & ABI](docs/SUPPORTED-FORMATS.md) · [Full Benchmarks](docs/benchmarks.md) · [Fuzzing & Audit](docs/FUZZING-AND-AUDIT.md) · [Adobe Plug-ins Notice](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [Commercial](COMMERCIAL.md) · [Patent Policy](docs/legal/patent-policy.md) · [Credits](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
