<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/brand/zx-mark-light.svg">
    <img src="assets/v210/brand/zx-mark-dark.svg" alt="ZX-Codec official mark" width="76" height="76">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a> ·
  <a href="#libzxdec-6-format-native-decode-benchmarks">Benchmarks</a> ·
  <a href="#quick-start-build-and-link-libzxdec">libzxdec</a> ·
  <a href="#301-gb-industrial-3d-ct-z3-vs-zarr-3-sharding-blosc1">3D CT Eval</a> ·
  <a href="COMMERCIAL.md">Commercial</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">Releases</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=090D16&color=4148E3&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
</p>

**Apache-2.0 multi-core C++20 pure decoder library (`libzxdec`) for all 6 ZX bit-exact lossless formats, built for OpenImageIO, FFmpeg (`--enable-version3`), 16K float HDR, 16-bit straight-alpha video, and single-file industrial 3D CT volumes.**

ZX-Codec combines an open-source, runtime-SIMD C++20 decoder (`libzxdec`) and public format specs with native Win32 desktop tools, 5 clean native host plug-ins, Python wheels, a full 3.01 GB public 3D CT volume sample, and a perpetual free offline exporter. Reading all 6 public formats via `libzxdec` is permanently Apache-2.0 open source, while prebuilt desktop tools, encoders, and host plug-ins ship separately under Proprietary freeware (`EULA-2026.12-v6`) and commercial licensing. Every channel round-trips bit-identically, preserving 100% of RGB data stored beneath `alpha == 0` pixels so glow and blur filters never produce dark fringes.

- **Apache-2.0 6-format native decoder (`libzxdec`)**: Runtime AVX2, AVX-512, PCLMUL, and ARM64 NEON dispatch with a locked C11 ABI and header-only C++20 RAII wrapper. On Ryzen 9 9950X3D (16T, per-round FIPS SHA-256), `libzxdec` reaches **17,344 MiB/s** on 16K FP32 HDRI (`88.56 ms`), **17,190 MiB/s** on 4K 19-channel HDR (`25.77 ms`, **7.22x** faster than same-16T OpenEXR 3.5.5 HTJ2K256 under the timing boundaries below), **15,140 MiB/s** on 4K 14-channel HDR (`19.85 ms`), **235.58 fps** (`14,908 MiB/s`) on 120-frame 4K 16-bit straight-alpha video (**202.87 fps** on the 30-frame clip vs FFmpeg 9.1 FFV1 16T CLI at `18.13 fps`), and **14.91x** 16-thread scaling on 3.01 GB 3D CT volumes.
- **Native desktop suite and 5 clean host plug-ins**: Windows Explorer thumbnails, zero-Electron Win32 + D3D11 Viewer, Player with 1-click zero-copy `.mov` rewrap, and 5 clean native host plug-ins (**Adobe Photoshop `ZXI.8bi`, DaVinci Resolve `ZXV1.dvcp`, Blender, Cinema 4D, and Windows QuickLook**).
- **Single-file industrial 3D CT engine (`.z3`)**: Packs a 3.01 GB industrial lithium-battery CT volume (`1,152 × 1,142 × 1,142 uint16`, Zenodo `17010124`) into **1 single `1.912 GB` file** (compared with `82` standard sharded, `451` fine-chunk sharded, or `2,917` unsharded files in `Zarr 3 Blosc1`), delivering **2.18 / 30.10 / 32.34 ms** hot orthogonal slices, **2.61x–2.75x** faster cold coronal slicing, and **601.3 patches/s** on `16×96³` ROI reads at **23.81 MiB** peak streaming encode RAM.
- **Reproducible crash testing and open exit path**: **0 crashes** across 24.08 billion public C99 reference fuzz runs (`516.8M` deep decodes + `23.56B` header probes, see [docs/c99-fuzz-summary.md](docs/c99-fuzz-summary.md) and [fuzz_repro_kit/](fuzz_repro_kit/)) and 36.71 million proprietary 5-engine SIMD encode/decode fuzz runs, backed by open-source `libzxdec` and portable Windows/Linux offline exporters.

<p align="center">
  <img src="assets/v210/demos/demo1-desktop-all-formats-en.webp" alt="ZX-Codec v2.1.0 live desktop showcase: native Windows Explorer thumbnails, 4K 1:1 viewer zoom, 5-layer 16-bit Display P3, 10-channel float HDR EV and AOV inspection, 47MP RAW, 16-bit straight-alpha video player, and 3D industrial CT 3-axis slicing" width="100%">
</p>

---

## `libzxdec` 6-Format Native Decode Benchmarks

All numbers below come from a single-pass **`v2.1.0` cleanroom exclusive benchmark** using standalone `zxdec-bench` (`libzxdec 2.1.0`, `C11 ABI 1`, `simd_caps=0x3f`) on **AMD Ryzen 9 9950X3D (16C/32T, 32 GB RAM, Windows 11)** under warm OS page cache, reporting 3-round P50 medians with per-round FIPS 180-4 SHA-256 verification.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/libzxdec-6format-throughput-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/libzxdec-6format-throughput-en-light.svg">
    <img src="assets/v210/libzxdec-6format-throughput-en-dark.svg" alt="libzxdec 2.1.0 all-6-format 16T native decode throughput, 1T scaling, and OpenEXR, FFV1, libjxl comparisons" width="100%">
  </picture>
</p>

| Format and Real Dataset | Stored Size (Ratio) | `libzxdec` 1T P50 | `libzxdec` 16T P50 (Scaling) | Primary Baseline and Notes (16T unless noted) |
| :--- | :--- | ---: | ---: | :--- |
| **ZXF · 16K 3ch FP32 HDRI**<br>`1,610.61 MB` raw (`layout=1` Fast) | **287.49 MB**<br>(`5.60x`) | 812.22 ms<br>`1,891 MiB/s` | **88.56 ms** (`9.17x`)<br>**`17,344 MiB/s`** | Compact: `283.53 MB` (`5.68x`), 16T `97.89 ms` (`15,690 MiB/s`) |
| **ZXF · 4K 19ch FP16/FP32**<br>`464.49 MB` raw (`layout=1` Compact) | **164.80 MB**<br>(`2.82x`) | 172.68 ms<br>`2,565 MiB/s` | **25.77 ms** (`6.70x`)<br>**`17,190 MiB/s`** | OpenEXR 3.5.5 ZIP*: `80.28 ms` (`246.75 MB`)<br>PIZ*: `117.08 ms` (`242.14 MB`) · HTJ2K256*: `186.01 ms` (**7.22x faster**) |
| **ZXF · 8K 3ch FP32 HDRI**<br>`402.65 MB` raw (`layout=1` Fast) | **66.85 MB**<br>(`6.02x`) | 211.01 ms<br>`1,820 MiB/s` | **22.38 ms** (`9.43x`)<br>**`17,162 MiB/s`** | OpenEXR 3.5.5 ZIP*: `36.44 ms` (`86.68 MB`) · PIZ*: `54.15 ms` (`69.76 MB`)<br>Compact: `64.22 MB` (`6.27x`), 16T `23.49 ms` (`16,349 MiB/s`) |
| **ZXF · 4K 14ch *The Lone Monk***<br>`315.19 MB` raw (`layout=1` Compact) | **160.21 MB**<br>(`1.97x`) | 135.36 ms<br>`2,221 MiB/s` | **19.85 ms** (`6.82x`)<br>**`15,140 MiB/s`** | Unified single-stream (0 isolated single-byte Zstd blocks), Fast `166.80 MB` / `21.66 ms` |
| **ZXV1 · 4K 16-bit Alpha 120f**<br>`7,962.62 MB` raw (`gbrap16le`) | **1,054.51 MB**<br>(`7.55x`) | 4,092.72 ms<br>`29.32 fps` | **509.38 ms** (`8.03x`)<br>**`235.58 fps`** · `14,908 MiB/s` | 100% of 526.6M hidden RGB pixels preserved, 16T encode `1,450.0 ms` (`82.76 fps`) |
| **ZXV1 · 4K 16-bit Alpha 30f**<br>`1,990.66 MB` raw (`gbrap16le`) | **261.74 MB**<br>(`7.61x`) | 1,032.68 ms<br>`29.05 fps` | **147.88 ms** (`6.98x`)<br>**`202.87 fps`** · `12,838 MiB/s` | FFmpeg 9.1 FFV1 v3 CLI*: `1,654.50 ms` (`18.13 fps`, `228.62 MB`, 12.7% smaller) |
| **ZXIL · 4K 5-Layer 16-bit P3**<br>`331.78 MB` raw (public whitelist) | **36.09 MB**<br>(`9.19x`) | 194.13 ms<br>`1,630 MiB/s` | **35.19 ms** (`5.52x`)<br>**`8,993 MiB/s`** | `512x512` ROI: Layer 0 `1.53 ms` (16T), sparse Layer 2 `0.062 ms` (1T) |
| **ZXRAW · 61MP / 47MP Bayer**<br>Sigma fp L / Leica SL2 (Fast) | **72.17 / 66.88 MB**<br>(`1.68x / 1.42x`) | 78.32 / 69.30 ms<br>`1,473 / 1,306` | **15.68 / 13.21 ms**<br>**`7,358 / 6,851 MiB/s`** | Compact: `60.37 / 52.09 MB` (`2.00x / 1.82x`), 16T `92.51 / 78.35 ms` (`12.02x / 11.84x` scale) |
| **ZXV3D · 3.005 GB Raw CT**<br>`1,152x1,142x1,142` (B64 / B48) | **1.894 / 1.912 GB**<br>(`1.59x / 1.57x`) | 11.66 / 11.62 s<br>`246 / 247` | **781.8 / 797.5 ms**<br>**`3,665 / 3,593 MiB/s`** | **14.91x / 14.57x** 16-thread scaling across 3.005 GB raw voxels (3.01 GB TIFF stack) |
| **ZXI · 10K RGB8 Nebula**<br>`173.73 MB` raw (Fast) | **50.02 MB**<br>(`3.47x`) | 387.21 ms<br>`428 MiB/s` | **86.98 ms** (`4.45x`)<br>**`1,905 MiB/s`** | `libjxl` e1 in-mem: `110.05 ms` (`1,505 MiB/s`, `58.05 MB`) · e7: `461.32 ms` (`41.31 MB`)<br>16T Fast encode `84.75 ms` · `R_ref` 1T: `1,486.45 ms` |
| **ZXI · 47MP RGB16 Leica SL2**<br>`282.63 MB` raw (Fast) | **199.42 MB**<br>(`1.42x`) | 495.69 ms*<br>`544 MiB/s` | **272.74 ms** (`1.82x`)<br>**`988 MiB/s`** | `R_ref` C99 scalar 1T: `317.92 ms` (`848 MiB/s`)<br>Compact 16T: `286.30 ms` (`186.93 MB`, `5.13x` scale) |

**Methodology and Boundary Disclosures:**
- **Timing boundaries differ across tools**: `libzxdec` (`zxdec-bench`) opens the handle once and reuses the output buffer (measuring core decode). `*`OpenEXR 3.5.5 (Python binding) opens the file fresh and allocates fresh NumPy arrays each round. `*`FFmpeg 9.1 FFV1 includes CLI process startup and Matroska demuxing to `-f null -` (its lossless SHA-256 parity is verified once via full rawvideo decode rather than per timed null-sink round). `libjxl` reports in-memory decode (`imagecodecs`, fresh allocation), whereas `djxl` CLI to PPM on disk takes `271.18 ms` (e1) and `590.36 ms` (e7) at 16T.
- **Known single-thread regression**: On 47MP 16-bit RGB (`Leica_SL2_47MP_RGB16` Fast tier), `libzxdec` 1T (`495.69 ms`) is slower than `R_ref` C99 scalar 1T (`317.92 ms`, `0.64x`), while 16T (`272.74 ms`) is `1.17x` faster than `R_ref` 1T.
- **Extended historical workloads**: 4-tier physical storage cold-disk matrices (PCIe 5.0 NVMe to 7200 RPM HDD), cloud NVIDIA A100 PyTorch DataLoader runs, and 19-camera DNG results remain documented separately in [docs/benchmarks.md](docs/benchmarks.md).

---

## Quick Start: Build and Link `libzxdec`

`libzxdec` is a standalone, zero-encoder Apache-2.0 C++20 multi-core pure decoder supporting all 6 public ZX formats: `.zxi`, `.zxil`, `.zxf` (`HALF` / `FLOAT` / `UINT`), `.zxraw`, `.zxv1`, and `.z3` (`kind 1..4`), shipped with a locked C11 ABI (`zxdec/zxdec.h`) and header-only C++20 RAII wrapper (`zxdec/zxdec.hpp`).

```bash
# Build libzxdec, run CTest (C11 ABI, all-6 formats, scalar fallback, OIIO & FFmpeg contracts)
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# Run bundled CLI decoder benchmark with per-round SHA-256 verification
./build/zxdec-bench --threads 16 --iters 5 --verify-sha256 --dir libzxdec/tests/fixtures
```

### Minimal C11 ABI Snippet (`zxdec/zxdec.h`)

```c
#include "zxdec/zxdec.h"

zxdec_reader *reader = NULL;
zxdec_info info = {0};
if (zxdec_open_file(path, &reader) == ZXDEC_OK && zxdec_get_info(reader, &info) == ZXDEC_OK) {
    size_t bpp = (info.sample_type == ZXDEC_SAMPLE_U16) ? 2u : 1u;
    size_t row_stride = (size_t)info.width * info.channels * bpp;
    void *pixels = malloc(row_stride * info.height);
    if (pixels) {
        zxdec_read_image(reader, NULL, pixels, row_stride * info.height, row_stride, 4u);
        free(pixels);
    }
    zxdec_close(reader);
}
```

<details>
<summary>Expand complete overflow-checked C11 production example (U8 / U16 <code>.zxi</code>)</summary>

```c
#include "zxdec/zxdec.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    zxdec_reader *reader = NULL;
    if (zxdec_open_file(argv[1], &reader) != ZXDEC_OK) {
        fprintf(stderr, "open failed: %s\n", zxdec_last_error());
        return 1;
    }

    zxdec_info info = {0};
    if (zxdec_get_info(reader, &info) != ZXDEC_OK) {
        fprintf(stderr, "get_info failed: %s\n", zxdec_last_error());
        zxdec_close(reader);
        return 1;
    }
    if (info.format != ZXDEC_FORMAT_ZXI ||
        (info.sample_type != ZXDEC_SAMPLE_U8 && info.sample_type != ZXDEC_SAMPLE_U16)) {
        fprintf(stderr, "expected U8 or U16 .zxi input\n");
        zxdec_close(reader);
        return 1;
    }

    size_t sample_bytes = (info.sample_type == ZXDEC_SAMPLE_U16) ? 2u : 1u;
    if (info.width == 0 || info.height == 0 || info.channels == 0 ||
        (size_t)info.width > SIZE_MAX / info.channels / sample_bytes) {
        zxdec_close(reader);
        return 1;
    }
    size_t row_stride = (size_t)info.width * info.channels * sample_bytes;
    if ((size_t)info.height > SIZE_MAX / row_stride) {
        zxdec_close(reader);
        return 1;
    }
    size_t dst_bytes = row_stride * info.height;
    void *pixels = malloc(dst_bytes);
    if (!pixels) {
        zxdec_close(reader);
        return 1;
    }

    zxdec_status st = zxdec_read_image(reader, NULL, pixels, dst_bytes, row_stride, 4u);
    if (st != ZXDEC_OK) fprintf(stderr, "decode failed: %s\n", zxdec_last_error());

    free(pixels);
    zxdec_close(reader);
    return st == ZXDEC_OK ? 0 : 1;
}
```

</details>

- **OpenImageIO (`ImageInput`)**: Reference adapter in `libzxdec/examples/oiio_contract_adapter.cpp` maps `.zxi`, `.zxil` subimages/mipmaps, `.zxf` multi-channel FP16/FP32/UINT32, and `.zxraw` full-frame sensor decode cleanly onto OIIO specs.
- **FFmpeg (`AVCodec` / `AVFormat`)**: Reference adapter in `libzxdec/examples/ffmpeg_contract_adapter.cpp` exposes stateless packet decode, container random access, multi-core batch decode, mastering timecode/reel, and interleaved PCM. **Licensing requirement**: Apache-2.0 is incompatible with FFmpeg's default `LGPL-2.1` and `GPL-2` license modes, so upstream FFmpeg builds linking `libzxdec` **must** pass `--enable-version3` (selecting `LGPL-3.0` or `GPL-3.0`).
- **ZXRAW Camera DNG Linearization**: `libzxdec` decodes `.zxraw` Bayer sensor frames and DNG linearization metadata. This product includes DNG technology under license by Adobe.

---

## 3.01 GB Industrial 3D CT: `.z3` vs `Zarr 3 Sharding (Blosc1)`

On the same 16-thread budget (`v2.1.0` cleanroom exclusive benchmark, AMD Ryzen 9 9950X3D, Windows 11, warm OS cache, 3-round P50, per-round FIPS SHA-256), we benchmarked the full `Li_Fe_S2` lithium-battery CT volume (`3.01 GB` source TIFF stack, `3.005 GB` / `3,004.79 MB` raw voxels, `1,152 × 1,142 × 1,142 uint16`) across single-file `.z3` (`B48`, `B64`) and 5 `Zarr 3.4.2` configurations backed by **`numcodecs.blosc 1.21.7.dev` (Blosc1 C library, `blosc2` Python package not installed and not claimed)**.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/ct3d-z3-vs-zarr3-blosc1-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/ct3d-z3-vs-zarr3-blosc1-en-light.svg">
    <img src="assets/v210/ct3d-z3-vs-zarr3-blosc1-en-dark.svg" alt="3.01 GB industrial 3D CT benchmark comparing single-file .z3 against Zarr 3 Sharding Blosc1 across size, file count, 3-axis slicing, 16x96^3 ROI, and full-volume I/O" width="100%">
  </picture>
</p>

| Format (`16T`, `3,004.79 MB` Raw) | Files | Size (Ratio) | E2E Write | Full Read<br>(Alloc / Hot) | Cold Slices<br>XY / XZ / YZ (ms) | Hot `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: |
| **ZXV3D B48 (`.z3`)** | **1** | **1.912 GB** (`1.57x`) | **1,683.0 ms** | 1,097.2 / **796.6 ms** | **4.0 / 36.7 / 41.9** | **26.6 ms** (**601.3 p/s**) |
| **ZXV3D B64 (`.z3`)** | **1** | **1.894 GB** (`1.59x`) | **1,738.8 ms** | 1,084.3 / **783.1 ms** | **3.3 / 48.3 / 52.4** | **28.3 ms** (**565.9 p/s**) |
| Zarr 3 Sharded Blosc1 Zstd3 Shuffle | 82 | 2.049 GB (`1.47x`) | 3,122.0 ms | 1,606.4 / 1,406.7 ms | 26.8 / 101.0 / 95.8 | 74.7 ms (214.3 p/s) |
| Zarr 3 Sharded Blosc1 Zstd3 Bitshuf | 82 | 2.047 GB (`1.47x`) | 2,865.8 ms | 1,578.9 / 1,415.5 ms | 25.7 / 96.0 / 89.9 | 76.5 ms (209.2 p/s) |
| Zarr 3 Sharded Blosc1 LZ4 Shuffle | 82 | 2.539 GB (`1.18x`) | 2,366.9 ms* | 1,583.4 / 1,400.1 ms | 26.9 / 96.7 / 90.1 | 74.2 ms (215.5 p/s) |
| Zarr 3 Sharded FineChunk Zstd3 | 451 | 2.046 GB (`1.47x`) | 6,599.8 ms | 3,689.4 / 3,530.0 ms | 48.1 / 178.5 / 175.7 | 109.2 ms (146.6 p/s) |
| Zarr 3 Unsharded Blosc1 Zstd3 | 2,917 | 2.049 GB (`1.47x`) | 3,163.0 ms | **1,060.5** / 937.8 ms | 28.1 / 97.0 / 112.8 | 57.2 ms (279.8 p/s) |

- **Trade-offs disclosed side by side**: On hot-handle orthogonal slices, ZX B48 delivers **2.18 / 30.10 / 32.34 ms** (vs Zarr 3 Sharded Bitshuffle `24.72 / 95.83 / 86.50 ms`). Unsharded Zarr 3 (2,917 files) is slightly faster on fresh-open full-volume alloc read (`1,060.5 ms` vs ZX `1,084.3 / 1,097.2 ms`), whereas ZX leads hot-handle full-volume decode (`783.1 / 796.6 ms` vs `937.8 ms`) as well as every orthogonal slice and 3D ROI workload. `*`Zarr 3 Sharded LZ4 RAM-to-Zarr write (`1,620.4 ms`, excluding reading `battery.raw` from disk) is slightly faster than ZX disk-to-disk E2E write (`1,683.0 ms`), at the cost of **+32.8%** larger volume size (`2.539 GB` vs `1.912 GB`) and slower disk-to-disk E2E write (`2,366.9 ms`).
- **Low memory and scope**: ZX streaming encode peaks at **23.81–27.22 MiB** working set. `.z3` is a general-purpose lossless volumetric storage engine for industrial and research data and is not intended for clinical or diagnostic medical use.

### Direct Local 3D CT Evaluation (`libzxdec` + `ZX-Codec-Battery-CT-Full.z3`)

Download the full public `ZX-Codec-Battery-CT-Full.z3` volume (`1.912 GB`, Zenodo `17010124`) from [Releases](https://github.com/7owel/ZX-Codec/releases/latest) to inspect 3-axis slices directly in ZX-Codec Viewer or benchmark bit-exact multi-core full-volume decoding with open-source `zxdec-bench` (complete Zarr 3 Blosc1 benchmark methodology and reference commands are documented in [docs/benchmarks.md](docs/benchmarks.md)):

```bash
# Benchmark 16T full-volume bit-exact decode on the public 3.005 GB lithium-battery CT sample
./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 /path/to/ZX-Codec-Battery-CT-Full.z3
```

---

## Desktop Suite, 5 Native Host Plug-ins, Python SDK, and Offline Exporter

Prebuilt proprietary freeware packages on [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) and [PyPI](https://pypi.org/project/zx-codec/) bring native media support to creative workstations and Python pipelines.

<p align="center">
  <img src="assets/v210/demos/demo2-5hosts-studio-en.webp" alt="ZX-Codec v2.1.0 5 clean native host plug-ins ecosystem, native Adobe Photoshop ZXIL lossless save dialog, and live 16-bit alpha player paired with 10-channel float HDR viewer" width="100%">
</p>

| Component | Supported Workflows and Formats | Platform |
| :--- | :--- | :---: |
| **Windows Shell** | Explorer thumbnails, bit-depth properties, and context menu integration | Windows x64 |
| **QuickLook Plug-in (Windows)** | Instant spacebar preview for stills, multi-channel HDR, and RAW masters | Windows x64 |
| **ZX-Codec Viewer** | Stills, 16-bit P3 layers, multi-channel float32 HDR, 47MP RAW (byte-exact DNG recovery on uncompressed sources), 3D CT 3-axis browsing | Windows x64 |
| **ZX-Codec Player** | Standard and 16-bit straight-alpha video with checkerboard view and 1-click zero-copy `.mov` rewrap for DaVinci Resolve | Windows x64 |
| **Adobe Photoshop (`ZXI.8bi`)** | Native `.zxi`, multi-layer `.zxil`, and float32 `.zxf` I/O preserving 16-bit gamut (Photoshop 2023+) | Windows x64 |
| **DaVinci Resolve (`ZXV1.dvcp`)** | Native OFX IO video read/write plus lossless `.mov` rewrap for 16-bit straight-alpha masters (v18+) | Windows x64 |
| **Blender (4.2–5.x) and Cinema 4D (2025/2026)** | Multi-channel float32 `.zxf` (and `.zxi` in Cinema 4D) render and texture I/O | Windows x64 |
| **Perpetual Free Offline Exporter** | Portable Windows (`2.36 MiB` archive, `4.56 MiB` binary) and Linux (`2.37 MiB` archive, `4.96 MiB` binary) GUI + `--cli` batch recovery for all 6 formats with SHA-256 manifests | Win x64 / Linux x86-64 |

> **Notice on the Removal of Adobe Video Host Plug-ins Starting in `v2.1.0`**
>
> Starting with `v2.1.0`, the public ZX-Codec installer and release packages no longer include native plug-ins for **Adobe Premiere Pro, After Effects, or Media Encoder** (formerly `ZXMediaCore.prm`, `ZXMediaCoreExport.prm`, and `ZX_AEIO.aex`).
>
> This change reflects strict adherence to third-party SDK licensing boundaries and prudent stewardship of our independent intellectual property. Those video SDKs are governed by the **Adobe Developer Terms of Use (last updated June 18, 2024)**. Under Section 6.17 (*Regional Service Limitations*), unless specifically authorized by Adobe, developers are not permitted to use the Developer Tools in a Restricted Country—expressly defined to include mainland China—or to enable users in a Restricted Country to use the Developer Software. In addition, Section 6.12 (*Non-Blocking of Adobe Development*) imposes a broad intellectual-property non-assertion covenant covering the Developer Software as a whole, which survives termination under Section 14.4. To respect those contractual territorial restrictions and safeguard ZhenXiang's independent core codec intellectual property, we have elected to discontinue distribution of those three Adobe video plug-ins starting in `v2.1.0`.
>
> **Unchanged Native Host Support & Recommended Workflows**:
> - **Adobe Photoshop (`ZXI.8bi`) remains fully supported**: The Adobe Photoshop SDK is distributed under its own separate *Adobe Photoshop SDK License Agreement*, which contains no mainland China territorial restriction and scopes its patent non-assertion clause specifically to patents arising out of or in connection with that SDK or modifications made thereto.
> - **All other native hosts and tools remain intact**: Native plug-ins for **DaVinci Resolve** (`ZXV1.dvcp`), **Blender**, and **Cinema 4D**, together with the standalone **ZX-Codec Player** and **Viewer**, the Apache-2.0 open-source decoder library **`libzxdec`**, and the free standalone **ZX-Codec Exporter** (providing lossless export and `.mov`, PNG/TIFF sequence, and OpenEXR interchange with any post-production suite), remain fully included.

### Python SDK Quickstart and Local Verification

```bash
pip install zx-codec
```

```python
import numpy as np
import zxcodec as zx

# 16-bit RGBA with non-zero RGB stored beneath fully transparent pixels (alpha == 0)
pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
zx.write_zxi("straight_alpha_check.zxi", pixels, alpha="straight")
restored = zx.read("straight_alpha_check.zxi")
np.testing.assert_array_equal(restored, pixels, strict=True)
```

**Quick Local Verification (Zero Large Downloads):** Run [`python samples/benchmark_quick.py`](samples/benchmark_quick.py) after `pip install zx-codec numpy` to benchmark compression sizes, latencies, pure-noise anti-expansion, `alpha == 0` hidden RGB preservation, and optional `--c99-bin` cross-implementation decode parity directly on your CPU.

*External ecosystem note: Standalone `ComfyUI-ZX-Codec` custom nodes and `zx-mcp` local inspection scripts are maintained in dedicated ecosystem repositories outside this core codec repo.*

---

## Architecture and Dual-Licensing Model

ZX-Codec enforces a strict physical source and licensing boundary between its open-source decoder stack (`Apache-2.0`) and its prebuilt proprietary freeware and commercial enterprise SDKs (`EULA-2026.12-v6` and `COMMERCIAL.md`). Closed-source 16-bit low-precision float AI inference decoding (`ZX-N1-BF16`), proprietary encoders, and private high-density compression modules are physically excluded from `libzxdec`.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/v210-open-decoder-architecture-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/v210-open-decoder-architecture-en-light.svg">
    <img src="assets/v210/v210-open-decoder-architecture-en-dark.svg" alt="ZX-Codec v2.1.0 open Apache-2.0 decoder libzxdec and proprietary writer commercial licensing boundary diagram" width="100%">
  </picture>
</p>

| Component Tier | Governing License | Permitted Scope and Commercial Terms |
| :--- | :--- | :--- |
| **Open-Source Decoder Stack**<br>`libzxdec`, `reference/zxi_c99`, specs, test vectors | **Apache-2.0**<br>([LICENSE](LICENSE) · [NOTICE](NOTICE)) | Permanently free worldwide for personal, open-source, and commercial decoding and source builds across all 6 public formats (FFmpeg builds require `--enable-version3`). `ZX-N1-BF16` physically excluded. |
| **Prebuilt Proprietary Freeware**<br>Desktop suite, 5 native host plug-ins, Python wheels | **Proprietary Freeware**<br>([EULA-2026.12-v6](docs/licenses/LICENSE-FREEWARE-EULA.en.txt)) | Free for **natural persons and independent freelancers** (non-commissioned use on up to 2 directly controlled devices, plus EULA Sec 2.1 independent creator safe harbor for client creative deliverables on owned and directly controlled devices, excluding pure transcoding bureaus) and **lawfully established schools, universities, and non-profit research institutions** for non-commercial teaching and academic research. |
| **Enterprises, Sole Proprietors, and Organizations**<br>(All registered companies and orgs, regardless of headcount or revenue) | **30-Day Eval / Written License**<br>([COMMERCIAL.md](COMMERCIAL.md)) | Includes one free **30-calendar-day** evaluation on 1 isolated non-production machine per corporate group/entity per major release series (evaluation outputs must not enter production). **Formal production using prebuilt proprietary encoders or tools across all 6 formats (expressly including 8-bit lossless `.zxi`)** requires a paid written commercial license, with lightweight tiers for small businesses (pure decoding via Apache-2.0 `libzxdec` remains permanently free). |
| **Perpetual Free Offline Exporter (`R_exit`)**<br>Windows x64 and Linux x86-64 portable binaries | **Proprietary Freeware**<br>(EULA Sec 2.4) | Permanently free for lawful offline archive recovery back to PNG, TIFF, OpenEXR, DNG, MOV, or slices. No suite install, no internet, no license activation. |
| **Commercial Enterprise SDKs**<br>Multi-core C/C++ encoders, private high-density engines, `ZX-N1-BF16` AI SDK | **Paid Written Agreement**<br>([COMMERCIAL.md](COMMERCIAL.md)) | Offline `.zxlic` commercial licensing, OEM hardware/software bundling, factory/CT/cluster pipelines, and enterprise support via [business@zxcodec.com](mailto:business@zxcodec.com). |

See [COMMERCIAL.md](COMMERCIAL.md), [docs/legal/patent-policy.md](docs/legal/patent-policy.md), and [docs/licenses/LICENSE-FREEWARE-EULA.en.txt](docs/licenses/LICENSE-FREEWARE-EULA.en.txt) for complete legal terms.

> **Compatibility & Offline Export Notice for Legacy `.zxf` Archives**: The Apache-2.0 open-source pure decoder library `libzxdec` implements the documented public decoding profile introduced in `v2.1.0`, providing full bit-exact decoding for `.zxf` floating-point HDR files produced by `v2.1.0` and later releases as well as compatible unified single-stream profiles. For legacy `.zxf` files encoded with older `v2.0.x` layouts, `libzxdec` explicitly returns `ZXDEC_ERR_UNSUPPORTED`. All lawfully held historical `v2.0.x` `.zxf` archives remain fully supported for permanent local offline, bit-exact lossless reading and export to standard OpenEXR or 32-bit float TIFF via the free standalone **ZX-Codec Exporter** (Windows / Linux, portable and zero-telemetry) and the desktop Viewer.

---

## Repository Layout, Code Audit Metrics, and Sample Packs

```text
ZX-Codec/
├── LICENSE             # Apache License 2.0 (libzxdec, C99 ref, specs, vectors)
├── NOTICE              # Third-party and component attributions
├── COMMERCIAL.md       # Commercial licensing, 30-day eval, and Enterprise SDK
├── CMakeLists.txt      # Unified CMake entry for libzxdec and reference/zxi_c99
├── libzxdec/           # Apache-2.0 6-format pure decoder + OIIO/FFmpeg examples
├── reference/zxi_c99/  # Minimal C99 scalar reference decoder + test vectors
├── samples/            # benchmark_quick.py and local verifiers
├── fuzz_repro_kit/     # 4 C99 fuzz harnesses + 2 tools (replay/seed) + 892-file corpus
└── docs/               # specs/, benchmarks.md, legal/patent-policy.md, licenses/
```

- **Standalone Pure-Decoder Audit Metrics**: `libzxdec/` ships as a clean `197`-file / `3.70 MB` standalone tree (`152` own files, `21,995` lines), exporting `44` locked C11 ABI symbols with zero `ZSTD_compress*` or `LZ4_compress*` encoder symbols, zero PE TLS, and zero network imports.
- **Crash Safety**: **0 crashes** across **24.08 billion** public C99 reference fuzz executions (`516.8M` deep full/ROI/Zstd decodes + `23.56B` header probes, see [docs/c99-fuzz-summary.md](docs/c99-fuzz-summary.md) and [fuzz_repro_kit/README.md](fuzz_repro_kit/README.md)) and **36.71 million** proprietary 5-engine SIMD fuzz executions + `3,120 / 3,120` malformed corpus replays.
- **Optional Master Sample Packs ([GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest))**:
  - `ZX-Codec-4K-Pro-Samples.zip` (`1.43 GB`): 8 full-resolution masters spanning 10K Carina Nebula, 120MP Sentinel-2 Tokyo Bay, public-whitelist 5-layer 16-bit Display P3 (`03_Carina_5_Layers_P3.zxil`, verified 24/24 pages in `libzxdec`), 14-channel *The Lone Monk* HDR, 47MP Leica SL2 RAW, 4K 10-bit *Cave Lion*, 16-bit straight-alpha `.mov`, and de-identified chest CT. *(Pack notes: `04_The_Lone_Monk_14ch.zxf` is `162.99 MB` in this public pack using anchor-free single-stream encoding vs `160.21 MB` for the default anchored benchmark above, with bit-identical decode. `03_Carina_5_Layers_P3.zxil` is `76.08 MB` in the ZIP (`36.08 MB` 5-layer payload + `39.99 MB` full-resolution 16-bit Composite preview and 4-level pyramid + container metadata), whereas `36.09 MB` above is the standalone 5-layer benchmark file without a Composite preview page.)*
  - `ZX-Codec-Battery-CT-Full.z3` (`1.78 GiB / 1.912 GB`): Full `1,152 x 1,142 x 1,142` 16-bit industrial lithium-battery CT volume (Zenodo `17010124`, CC BY 4.0) for direct viewer and `libzxdec` evaluation.

---

## Related Projects and Public Datasets

**Codecs and Standards**: [OpenImageIO](https://github.com/AcademySoftwareFoundation/OpenImageIO) · [FFmpeg / FFV1](https://ffmpeg.org/) · [OpenEXR](https://openexr.com/) · [JPEG XL (`libjxl`)](https://github.com/libjxl/libjxl) · [Zarr](https://zarr.dev/) · [Blosc / numcodecs](https://www.blosc.org/) · [Zstandard](https://github.com/facebook/zstd) · [LZ4](https://github.com/lz4/lz4) · [Adobe DNG](https://helpx.adobe.com/camera-raw/digital-negative.html) · [CharLS](https://github.com/team-charls/charls) · [OpenJPH](https://github.com/aous72/OpenJPH) · [LibTIFF](https://libtiff.gitlab.io/libtiff/)

**Public Datasets**: [NASA/ESA Webb (`weic2205a`, CC BY 4.0)](https://esawebb.org/images/weic2205a/) · [Poly Haven HDRIs (CC0)](https://polyhaven.com/) · [Blender Open Movies and Demo Files (CC BY 4.0)](https://www.blender.org/download/demo-files/) · [Copernicus Sentinel-2](https://dataspace.copernicus.eu/) · [raw.pixls.us (CC0)](https://raw.pixls.us/) · [TCIA](https://www.cancerimagingarchive.net/) and [NIH/NCI IDC](https://portal.imaging.datacommons.cancer.gov/) · [Battery Imaging Library / Zenodo `17010124` (CC BY 4.0)](https://doi.org/10.5281/zenodo.17010124)

---

**Publisher**: ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)  
This product includes DNG technology under license by Adobe.  
[Format Specs](docs/specs/) · [Full Benchmarks](docs/benchmarks.md) · [Commercial Licensing](COMMERCIAL.md) · [Patent Policy](docs/legal/patent-policy.md) · [Sample Credits](CREDITS.md) · Commercial and OEM: [business@zxcodec.com](mailto:business@zxcodec.com) · Legal: [legal@zxcodec.com](mailto:legal@zxcodec.com)
