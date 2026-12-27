# ZX-Codec v2.1.1 Benchmarks and Methodology

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.**  
Current release tag: **`v2.1.1`** (`40255a5`, `libzxdec 2.1.1`, `C11 ABI 1`, vendored Zstd `1.5.7`), with subsequent `Unreleased` security and CTest hardening on `main` (vendored Zstd `1.6.0` for `CVE-2026-124851`). Section 1 leads with the **same-process symmetric pure C++ head-to-head suite** ([`repro_fair_cpp/`](../repro_fair_cpp/README.md)) comparing `libzxdec` against native C++ `OpenEXR 3.1.5` and native C `FFmpeg libavcodec 60.31.102` under identical memory boundaries, thread budgets, and per-round SHA-256 verification on every tight-output path (with a separate zero-copy raw `AVFrame` FFmpeg lower-bound control). Section 2 reports the `3.005 GB` industrial 3D CT evaluation (`.z3` vs `Zarr 3.4.2` `Blosc1`, warm OS page cache) with one-command public reproduction. Section 3 documents the broader 6-format Windows cleanroom suite and explicitly labels every cross-tool timing boundary. Section 4 preserves historical `v2.0.0 / v2.0.1` extended workloads (four-tier physical cold-disk storage, cloud NVIDIA A100 PyTorch DataLoader, and 19-camera Bayer DNG suites). Section 5 summarizes crash-safety fuzzing by target and high-load contention verification.

> **Version & Baseline Provenance (`v2.1.0` Recorded Baseline vs `v2.1.1` Tag vs `main`):** The archived raw JSON records in [`repro_fair_cpp/results/`](../repro_fair_cpp/results/) and the cleanroom baseline tables in Sections 2 and 3 were measured on **`libzxdec 2.1.0`** (`C11 ABI 1`, `simd_caps=0x3f`, vendored Zstd `1.5.7`). The **`v2.1.1` release tag (`40255a5`)** kept vendored Zstd `1.5.7` while tightening C11 status-code and oversized volume-buffer checks and refreshing packaging metadata. Subsequent **`main`** commits (`Unreleased` in [`CHANGELOG.md`](../CHANGELOG.md)) upgraded vendored Zstandard `1.5.7 -> 1.6.0` for `CVE-2026-124851` (exercised by `ZXF2`, `ZXV1`, `ZXI`, and `ZXIL` decompression paths, including `libzxdec/src/hdr/hdr_decode.cpp`) and added DCtx-reuse regression tests. Full throughput suites have **not** been re-run under Zstd `1.6.0`, so all Section 1–3 measurements remain attributed to the recorded `libzxdec 2.1.0` (Zstd `1.5.7`) baseline.
>
> **Self-Contained Local Verification:** Build Apache-2.0 `libzxdec` from source via CMake and run `./build/zxdec-bench --threads 16 --iters 5 --verify-sha256 --dir libzxdec/tests/fixtures` (or benchmark the public `1.912 GB` `ZX-Codec-Battery-CT-Full.z3` sample directly via `./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 /path/to/ZX-Codec-Battery-CT-Full.z3`). For quick local Python round-trip checks without large downloads, install `pip install zx-codec numpy` and run [`python samples/benchmark_quick.py`](../samples/benchmark_quick.py) to measure sizes, medians, pure-noise anti-expansion, `alpha == 0` hidden RGB preservation, and optional `--c99-bin` cross-implementation decode parity. For the public C99 reference decoder fuzzing audit and reproduction commands, see [docs/c99-fuzz-summary.md](c99-fuzz-summary.md).

---

## 1. Symmetric Pure C++ Head-to-Head Verification (`repro_fair_cpp/`, Primary Table)

To eliminate cross-language binding overhead, CLI process spawning, and demuxer timing differences, [`repro_fair_cpp/`](../repro_fair_cpp/README.md) benchmarks Apache-2.0 `libzxdec` inside the **same C++20 process** against native C++ **OpenEXR** (`Imf::InputFile` + `Imf::setGlobalThreadCount`) and native C **FFmpeg `libavcodec`** (preloaded in-memory `AVPacket`s, zero CLI spawn, zero demux overhead), with identical thread budgets, identical planar output layouts, and per-round FIPS 180-4 SHA-256 bit-exact checks on every tight-output decode path (the zero-copy raw `AVFrame` FFmpeg lower-bound control omits per-round planar copy and SHA hashing by design).

- **Environment & raw JSON provenance:** AMD Ryzen 9 9950X3D (16C/32T), WSL2 Ubuntu 24.04 (`Linux 6.18.58.1-microsoft-standard-WSL2`), GCC `13.3.0`, **`libzxdec 2.1.0`** (`C11 ABI 1`, `simd_caps=0x3f`, vendored Zstd `1.5.7`, not yet re-run under `main`'s Zstd `1.6.0` security update), `OpenEXR 3.1.5`, `FFmpeg Lavc60.31.102`. All 12 raw JSON records are committed under [`repro_fair_cpp/results/`](../repro_fair_cpp/results/).

| Workload & Symmetric Boundary (16T unless noted) | `libzxdec` P50 (P99) | Native C/C++ Baseline P50 (P99) | `libzxdec` Ratio & Parity |
| :--- |---:|---:| :--- |
| **4K 14ch *The Lone Monk* (`315.19 MB`) · Mem Prealloc Reuse (16T)** | **15.47 ms** (`15.99`, `19,432 MiB/s`) | OpenEXR ZIP **`71.95 ms`** (`76.50`) / PIZ **`89.30 ms`** (`96.01`) | **`4.65x`** vs ZIP, **`5.77x`** vs PIZ (`BIT-EXACT` per-round SHA-256) |
| **4K 14ch *The Lone Monk* · Mem Prealloc Reuse (1T)** | **157.14 ms** (`159.61`, `1,913 MiB/s`) | OpenEXR ZIP `884.86 ms` / PIZ `900.76 ms` | **`5.63x`** vs ZIP, **`5.73x`** vs PIZ (`BIT-EXACT` per-round SHA-256) |
| **4K 14ch *The Lone Monk* · Mem Fresh Open + Fresh Alloc (16T)** | **104.41 ms** | OpenEXR ZIP `173.08 ms` / PIZ `200.21 ms` | **`1.66x`** vs ZIP, **`1.92x`** vs PIZ (`~89–111 ms` fresh-vs-reuse delta on both covering open, allocation/first-touch, and close/destructor) |
| **4K 16-bit Straight-Alpha 30f (`1,990.66 MB`) · Mem Packet Reuse (16T)** | **137.70 ms** (`142.89`, `217.9 fps`) | FFV1 tight **`1,046.44 ms`** / raw `AVFrame` **`1,032.35 ms`** | **`7.60x`** tight (`BIT-EXACT` per-round SHA-256), **`7.50x`** zero-copy `AVFrame` lower bound (no planar copy or per-round SHA, standalone 30f sizes in §3.3: FFV1 `12.7%` smaller) |
| **4K 16-bit Straight-Alpha 30f · Mem Packet Reuse (1T)** | **875.47 ms** (`883.41`, `34.3 fps`) | FFV1 tight `12,553.28 ms` / raw `AVFrame` `12,533.62 ms` | **`14.34x`** tight (`BIT-EXACT` per-round SHA-256), **`14.32x`** zero-copy `AVFrame` lower bound (no planar copy or per-round SHA) |
| **1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`) · 16T** | `694.53 ms` (`86.4 fps`, `106.7 MB`) | **FFV1** tight **`443.95 ms`** / raw **`443.49 ms`** (`83.3 MB`) | **`0.64x`** — **FFV1 wins** (`1.56x` faster, `21.9%` smaller, tight per-round SHA-256, raw `AVFrame` omits copy/per-round SHA) |
| **1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`) · 16T** | `829.51 ms` (`217.0 fps`, `174.1 MB`) | **FFV1** tight **`688.81 ms`** / raw **`697.90 ms`** (`140.3 MB`) | **`0.83x`** — **FFV1 wins** (`1.20x` faster, `19.4%` smaller, tight per-round SHA-256, raw `AVFrame` omits copy/per-round SHA) |

- **What this proves and where baselines win:**
  - Under strict symmetric preallocated reuse on 4K 14-channel production HDR, `libzxdec` is **`4.65x`** faster than native C++ OpenEXR `ZIP` and **`5.77x`** faster than `PIZ` at 16T (`19,432` vs `4,178` / `3,366 MiB/s`), and **`1.66x` / `1.92x`** faster under fresh open + fresh allocation where `~89–111 ms` of total open, allocation/first-touch, and close/destructor overhead applies to both codecs. Headline OpenEXR comparisons cite both `ZIP` and `PIZ`, rather than `HTJ2K256` alone.
  - On 4K 16-bit straight-alpha VFX/compositing (`gbrap16le`), removing CLI spawn and MKV demux still leaves `libzxdec` **`7.60x`** faster at 16T on the tight planar path (per-round FIPS 180-4 SHA-256 verified) and **`7.50x`** faster against the zero-copy raw `AVFrame` lower-bound control (which omits planar copy and per-round SHA hashing by design, `per_round_sha256_verified: false` in JSON), and **`14.34x`** / **`14.32x`** faster at 1T. For this 30-frame speed run, `libzxdec` decodes the first 30 frames of the 120-frame master (`ratio: null` in JSON), while identical 30-frame file sizes (`261.74 MB` ZXV1 vs `228.62 MB` FFV1, FFV1 `12.7%` smaller) are compared in Section 3.3.
  - On standard 8-bit/10-bit live-action YUV (`yuv420p` and `yuv444p10le`), native in-memory `FFV1` beats `libzxdec` in both file size (`19.4%–21.9%` smaller) and 16T decode speed (`1.20x–1.56x` faster).
- **Zero-proprietary-tool build & reproduction:** See [`repro_fair_cpp/README.md`](../repro_fair_cpp/README.md) (`bench_exr_vs_zxf` and `bench_ffv1_vs_zxv1` include built-in open-source exporters to derive bit-exact OpenEXR and FFV1 baselines directly from public `.zxf` / `.zxv1` files).

---

## 2. `3.005 GB` Industrial 3D CT (`.z3` vs `Zarr 3.4.2` Sharding `Blosc1`, Warm OS Cache)

- **Dataset & cache state:** Public industrial lithium-battery CT `Li_Fe_S2` (Zenodo `17010124`, CC BY 4.0), `1,152 x 1,142 x 1,142 uint16` (`3,004.79 MB` / `3.005 GB` raw voxels across `1,152` source TIFFs totaling `3.01 GB`). All Section 2 timings run on **Windows 11 under warm OS page cache** (3-round P50, per-round SHA-256) — "Fresh-Handle" rows measure re-opening handles under warm OS page cache, not unbuffered cold physical disk I/O (see Section 4.1 for unbuffered `FILE_FLAG_NO_BUFFERING` cold-disk tests).
- **Zarr 3 stack:** `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (**Blosc1 C library**, `blosc2` Python package not installed and not claimed, Zarr worker pool locked to `16`). Unsharded store uses `[32, 128, 128]` chunks (`2,916` chunk files + metadata = `2,917` files).
- **Direct open-source decode reproduction:** Download `ZX-Codec-Battery-CT-Full.z3` (`1.912 GB`) from GitHub Releases and run:

```bash
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 /path/to/ZX-Codec-Battery-CT-Full.z3
```

### 2.1 Full-Volume Write, Decode, Orthogonal Slicing, and `16 x 96^3` ROI Matrix (16T, Warm OS Page Cache, 3-Round P50)

| Config (`16T`, `3,004.79 MB` raw) | Files | Size (Ratio) | E2E Disk Write (RAM-to-Zarr / Peak RAM) | Full Read Fresh-Handle / Hot | Fresh-Handle Slices XY / XZ / YZ | Hot-Handle Slices XY / XZ / YZ | Hot `16x96^3` ROI (Fresh-Handle) |
| :--- | ---: | :--- | :--- | ---: | :--- | :--- | ---: |
| **ZXV3D B48 (`.z3`)** | **1** | **1.912 GB** (`1.57x`) | **1,683.0 ms** (N/A / **23.81 MiB**) | `1,097.2` / **796.6 ms** | **4.0 / 36.7 / 41.9 ms** | **2.18 / 30.10 / 32.34 ms** | **26.61 ms** (`601.3 p/s`) / Fresh-Handle `50.10 ms` (`319.4 p/s`) |
| **ZXV3D B64 (`.z3`)** | **1** | **1.894 GB** (`1.59x`) | **1,738.8 ms** (N/A / **27.22 MiB**) | `1,084.3` / **783.1 ms** | **3.3 / 48.3 / 52.4 ms** | **1.47 / 40.34 / 42.13 ms** | **28.27 ms** (`565.9 p/s`) / Fresh-Handle `46.79 ms` (`342.0 p/s`) |
| Zarr 3 Sharded Blosc1 Zstd3 Shuffle | 82 | `2.049 GB` (`1.47x`) | `3,122.0 ms` (`2,354.9 ms`) | `1,606.4` / `1,406.7 ms` | `26.8 / 101.0 / 95.8 ms` | `26.44 / 98.08 / 93.22 ms` | `74.66 ms` (`214.3 p/s`) / Fresh-Handle `91.55 ms` (`174.8 p/s`) |
| Zarr 3 Sharded Blosc1 Zstd3 Bitshuf | 82 | `2.047 GB` (`1.47x`) | `2,865.8 ms` (`2,252.4 ms`) | `1,578.9` / `1,415.5 ms` | `25.7 / 96.0 / 89.9 ms` | `24.72 / 95.83 / 86.50 ms` | `76.49 ms` (`209.2 p/s`) / Fresh-Handle `90.73 ms` (`176.4 p/s`) |
| Zarr 3 Sharded Blosc1 LZ4 Shuffle | 82 | `2.539 GB` (`1.18x`) | `2,366.9 ms` (`1,620.4 ms`*) | `1,583.4` / `1,400.1 ms` | `26.9 / 96.7 / 90.1 ms` | `25.58 / 93.14 / 88.79 ms` | `74.23 ms` (`215.5 p/s`) / Fresh-Handle `106.34 ms` (`150.5 p/s`) |
| Zarr 3 Sharded FineChunk Blosc1 Zstd3 | 451 | `2.046 GB` (`1.47x`) | `6,599.8 ms` (`6,001.5 ms`) | `3,689.4` / `3,530.0 ms` | `48.1 / 178.5 / 175.7 ms` | `46.21 / 184.60 / 175.49 ms` | `109.17 ms` (`146.6 p/s`) / Fresh-Handle `123.22 ms` (`129.9 p/s`) |
| Zarr 3 Unsharded Blosc1 Zstd3 | 2,917 | `2.049 GB` (`1.47x`) | `3,163.0 ms` (`2,586.2 ms`) | **1,060.5** / `937.8 ms` | `28.1 / 97.0 / 112.8 ms` | `24.51 / 97.57 / 105.02 ms` | `57.19 ms` (`279.8 p/s`) / Fresh-Handle `70.40 ms` (`227.3 p/s`) |

- **Core `libzxdec` 1T vs 16T full-volume decode scaling:** `ZXV3D B64` scales **`14.91x`** (`11,660.3 ms` at 1T, `246 MiB/s` to **`781.8 ms`** at 16T, **`3,665 MiB/s`**). `ZXV3D B48` scales **`14.57x`** (`11,620.7 ms` at 1T, `247 MiB/s` to **`797.5 ms`** at 16T, **`3,593 MiB/s`**).
- **Per-axis speedup (`.z3` B48 vs the two 82-file sharded Zstd3 Zarr configs, fresh-handle under warm OS cache):** Fresh-handle XY axial is **`6.4x–6.7x`** faster (`4.0` vs `25.7–26.8 ms`), fresh-handle XZ coronal is **`2.61x–2.75x`** faster (`36.7` vs `96.0–101.0 ms`), and fresh-handle YZ sagittal is **`2.15x–2.29x`** faster (`41.9` vs `89.9–95.8 ms`). Stored size is `6.55%–7.58%` smaller than Zarr 3 Zstd3 configs and `24.7%` smaller than Zarr 3 LZ4 (`LZ4` is `+32.8%` larger).
- **Where Zarr 3 wins (disclosed side by side):**
  1. Unsharded `2,917`-file Zarr 3 edges out `.z3` on fresh-open full-volume alloc read (`1,060.5 ms` vs `.z3` B64 `1,084.3 ms` and B48 `1,097.2 ms`), while hot-handle full-volume decode favors `.z3` (`783.1 / 796.6 ms` vs `937.8 ms`).
  2. Sharded LZ4 pure RAM-to-Zarr write (`1,620.4 ms`, excluding reading `battery.raw` from disk) is slightly faster than `.z3` disk-to-disk write (`1,683.0 ms`), at the cost of `+32.8%` larger stored volume (`2.539 GB` vs `1.912 GB`) and slower disk-to-disk write (`2,366.9 ms`).
- **Scope disclaimer:** `.z3` is a general-purpose lossless volumetric storage engine for industrial and research data and is **not intended for clinical or diagnostic medical use**.

### 2.2 Exact Zarr 3 Configuration Matrix and One-Command Reproduction

All five `Zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (Blosc1 C library, `blosc2` Python package not installed, `blosc.use_threads = False`) rows in Section 2.1 use the exact shard/chunk shapes, compressor parameters, and Zarr worker pool lock below:

| Row Name in Section 2.1 | `shards` `(Z, Y, X)` | `chunks` `(Z, Y, X)` | `BloscCodec` Parameters | Stored Files |
| :--- | :--- | :--- | :--- |---:|
| `Zarr3_Sharded_Blosc1_Zstd3_Shuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `82` |
| `Zarr3_Sharded_Blosc1_Zstd3_Bitshuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="bitshuffle", typesize=2` | `82` |
| `Zarr3_Sharded_Blosc1_LZ4_Shuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="lz4", clevel=3, shuffle="shuffle", typesize=2` | `82` |
| `Zarr3_Sharded_FineChunk_Blosc1_Zstd3` | `(64, 256, 256)` | `(16, 64, 64)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `451` |
| `Zarr3_Unsharded_Blosc1_Zstd3` | `None` (unsharded) | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `2,917` |

- **Locked Zarr 3 worker pool (`--threads 16`)**: `numcodecs.blosc.use_threads = False` and `zarr.config.set({"async.concurrency": 16, "threading.max_workers": 16, "codec_pipeline.max_workers": 16})`.
- **Deterministic query schedule (`np.random.default_rng(20261217)`)**: orthogonal slices `XY` (`z = 576`), `XZ` (`y = 571`), `YZ` (`x = 571`), plus 16 random `96 x 96 x 96` cubic ROIs. Every timed round is readback-verified with FIPS 180-4 SHA-256 outside the timer. *(Fresh-handle ROI boundary note, under warm OS page cache rather than cold disk: `.z3` fresh-handle 16x ROI opens 1 handle to issue the batch via `zxdec_volume_read_rois`, whereas Zarr 3 fresh-handle 16x ROI re-opens the array per query (16 opens). Both hot-handle 16x ROI rows reuse 1 already-open handle.)*
- **Public reproduction script**: [`repro/bench_zarr3_ct3d.py`](../repro/bench_zarr3_ct3d.py)

```bash
# Install exact public Python dependencies
pip install "zarr==3.4.2" "numcodecs>=0.15" numpy tifffile

# 1. Full 3.005 GB reproduction on Zenodo 17010124 (Li_Fe_S2_full-battery_recon.zip, CC BY 4.0)
#    Optionally pass --z3-file ZX-Codec-Battery-CT-Full.z3 --libzxdec /path/to/libzxdec.so
python repro/bench_zarr3_ct3d.py \
  --tiff-zip /path/to/Li_Fe_S2_full-battery_recon.zip \
  --threads 16 --rounds 3 \
  --out-json zarr3_ct3d_repro.json

# 2. Fast local smoke test without downloading 3 GB of CT slices
python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3
```

---

## 3. Cross-Tool & Extended 6-Format Native Suite (Different I/O & Allocation Boundaries)

The tables in this section report the broader 6-format Windows cleanroom suite (Ryzen 9 9950X3D, warm OS cache, 3-round P50, measured on the **`libzxdec 2.1.0`** baseline with vendored Zstd `1.5.7`, not yet re-run under `main`'s Zstd `1.6.0` security update). Unlike Section 1 (`repro_fair_cpp/`), several rows in Sections 3.2, 3.3, and 3.6 compare tools with **different I/O, binding, or buffer-allocation boundaries**. Read Section 3.1's boundary disclosure table before comparing cross-tool timings, and treat Section 1 as the authoritative apples-to-apples speed comparison for OpenEXR and FFV1.

### 3.1 Hardware, Tool Versions, Platform Scope, and Explicit Timing Boundaries

- **Primary desktop host:** AMD Ryzen 9 9950X3D (16 physical cores / 32 logical threads, benchmarked at `1T` and `16T`), 32 GB RAM (`30.99 GiB` usable), Windows 11 (`10.0.26300`), warm OS page cache.
- **Idle-host telemetry:** Pre/post-run host CPU utilization measured `1.7%–3.2%` (`96.8%–98.3%` idle) with idle GPU.
- **Aggregation and bit-exact verification:** Every benchmark row reports the **3-round P50 median**, with **per-round FIPS 180-4 SHA-256 verification** executed outside the timed window (except FFmpeg CLI `-f null -`, where full rawvideo SHA-256 parity is verified once separately).
- **Units convention:**
  - Raw pixel/voxel inputs and stored archive sizes use **decimal `MB` / `GB`** (`1 MB = 10^6 B`, `1 GB = 10^9 B`).
  - Decode throughput uses **binary `MiB/s`** (`1 MiB = 2^20 B`) computed over decoded raw output bytes.
  - Process peak working set (`GetProcessMemoryInfo`) and portable Offline Exporter package/binary sizes use **binary `MiB`**.
- **Standalone pure-decoder tree & platform scope (`v2.1.1` tag vs `main`):**
  - **Tagged `v2.1.1` (`40255a5`)**: `libzxdec/` contains **`199` files / `3.72 MB`** (`3,717,190 B` in Git LF tree: `154` first-party files, `36` vendored decode-only third-party files with `Zstd v1.5.7`, and `9` fixtures and manifests).
  - **Current `main` (`Unreleased` security update in `CHANGELOG.md`)**: adding `tests/test_libzxdec_zstd_dctx_reuse.c` and upgrading vendored Zstandard to **`v1.6.0`** (`CVE-2026-124851`), `libzxdec/` contains **`200` files / `3.82 MB`** (`3,817,372 B` in Git LF tree): **`155`** first-party files (**`23,416`** lines), **`36`** vendored decode-only third-party files (`SIMDe` 24, `Zstd v1.6.0` 6, `LZ4 v1.12.0` 4, `libdeflate`/PCLMUL 2, all attributed in `NOTICE`), and **`9`** test fixtures and manifests. Both revisions export **`44`** frozen C11 ABI symbols with zero encoder symbols, zero static third-party symbol leaks (`Linux nm = 0` and `Windows dumpbin = 0`), zero static Windows PE TLS directories, and zero network imports.
  - **macOS ARM64 & NEON status:** Runtime AVX2, AVX-512, PCLMUL, and ARM64 NEON dispatch exist in the `libzxdec` source tree. Active macOS ARM64 CI (`.github/workflows/ci-macos.yml` on `macos-15` Apple Silicon) builds and tests both `reference/zxi_c99` (with and without external `libzstd`) and standalone C++20 `libzxdec` (`8/8` CTest, CMake/`pkg-config` install consumer checks with Homebrew `zstd`/`lz4`, and `nm` zero-symbol-leak + `44` ABI export gates after replacing `std::jthread` sites with RAII `std::thread`). Real bare-metal Apple Silicon hardware throughput benchmarks are not yet published, and no ARM64/NEON throughput claims are made in this document.
  - **Offline Exporter size distinction (`R_exit`):** Portable Windows download archive is **`2.36 MiB`** (unpacked executable **`4.56 MiB`**), and portable Linux download archive is **`2.37 MiB`** (unpacked executable **`4.96 MiB`**).

| Tool / Library | Exact Version / Build Notes (`v2.1.0` Cleanroom Baseline) |
| :--- | :--- |
| **`libzxdec` (`zxdec-bench`)** | `libzxdec 2.1.0`, `C11 ABI 1`, `simd_caps=0x3f`, `default_threads=16`, vendored Zstd `1.5.7` (recorded baseline not yet re-run under `main`'s Zstd `1.6.0`) |
| **OpenEXR** | `OpenEXR 3.5.5` (Python `3.12.13`, `numpy 2.5.5`) |
| **FFmpeg** | `FFmpeg 9.1` (Windows full build, `ffv1` v3, 16 slices, 16 threads) |
| **JPEG XL (`libjxl`)** | `libjxl 0.13.0` (`imagecodecs 2026.11.11` in-memory + `djxl 0.13.0` CLI) |
| **Zarr 3 + Blosc** | `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (**Blosc1 C library**, `use_threads=False`, Zarr pool locked to `16` workers). **`blosc2` Python package is not installed and is not claimed.** |

| Tool / Harness | Timed Window Scope | Key Boundary Implications |
| :--- | :--- | :--- |
| **`libzxdec` (`zxdec-bench`)** | Opens the file handle once and reuses a preallocated output buffer under warm OS page cache | Measures steady-state core multi-core decode throughput without per-round allocation overhead |
| **OpenEXR 3.5.5 (Python binding)** | Opens the file fresh and allocates fresh NumPy buffers on every timed round | On `16K` (`1.61 GB` output buffer), first-touch page-fault allocation overhead accounts for a meaningful share of the `79 ms` gap vs `OpenEXR ZIP` (see Section 1 for symmetric C++ reuse and fresh-alloc timings) |
| **FFmpeg 9.1 FFV1 (CLI)** | Full CLI invocation decoding Matroska to `-f null -` | Includes process startup and MKV demuxing, with full lossless rawvideo SHA-256 verified separately once (see Section 1 for zero-spawn in-memory `libavcodec` timings) |
| **`libjxl 0.13.0` (in-memory vs `djxl` CLI)** | `imagecodecs` decodes in memory with fresh array allocation, while `djxl` CLI writes PPM to disk | Both in-memory and CLI timings are reported side by side |
| **3D CT `.z3` vs `Zarr 3` (Section 2)** | Separately measures **Disk-to-Disk E2E Write**, **RAM-to-Zarr Write**, **Fresh-Open Alloc Read**, and **Hot-Handle Read** | Prevents conflating handle-reuse timings with fresh-allocation timings and keeps Zarr advantages visible |

### 3.2 Multi-Channel Float HDR (`.zxf` Unified Single-Stream `layout=1` vs Python OpenEXR 3.5.5*)

All four HDR datasets were encoded under the unified single-stream profile (`layout=1`, zero isolated single-byte Zstd blocks) and verified bit-exact per round. *Cross-tool boundary note: OpenEXR rows below use the Python binding (fresh open + fresh NumPy allocation per round), whereas `libzxdec` reuses a preallocated buffer. See Section 1 for same-process symmetric C++ comparisons.*

| Dataset & Format (16T unless noted) | Raw Size | Stored Size (Ratio) | 16T Encode P50 | Decode 1T P50 | Decode 16T P50 (Scale) | Decode 16T (MiB/s) |
| :--- | ---: | :--- | ---: | ---: | ---: | ---: |
| **16K 3ch FP32 (`16384x8192`) · ZXF Fast** | `1,610.61 MB` | **287.49 MB** (`5.60x`) | `5,055.20 ms` (CLI) | `812.22 ms` (`1,891`) | **88.56 ms** (`9.17x`) | **17,344** |
| **16K 3ch FP32 · ZXF Compact** | `1,610.61 MB` | **283.53 MB** (`5.68x`) | `6,911.09 ms` (CLI) | `785.63 ms` (`1,955`) | **97.89 ms** (`8.03x`) | **15,690** |
| 16K 3ch FP32 · OpenEXR 3.5.5 ZIP* | `1,610.61 MB` | `344.52 MB` (`4.67x`) | `556.14 ms` (in-mem) | — | `167.33 ms` | `9,179` |
| 16K 3ch FP32 · OpenEXR 3.5.5 PIZ* | `1,610.61 MB` | `306.23 MB` (`5.26x`) | `381.75 ms` (in-mem) | — | `221.51 ms` | `6,934` |
| 16K 3ch FP32 · OpenEXR 3.5.5 HTJ2K256* | `1,610.61 MB` | `985.23 MB` (`1.63x`) | `1,044.10 ms` (in-mem) | — | `586.45 ms` | `2,619` |
| **4K 19ch (`10xFP16 + 9xFP32`) · ZXF Fast** | `464.49 MB` | **176.48 MB** (`2.63x`) | — | `178.77 ms` (`2,478`) | **25.10 ms** (`7.12x`) | **17,645** |
| **4K 19ch (`10xFP16 + 9xFP32`) · ZXF Compact** | `464.49 MB` | **164.80 MB** (`2.82x`) | — | `172.68 ms` (`2,565`) | **25.77 ms** (`6.70x`) | **17,190** |
| 4K 19ch · OpenEXR 3.5.5 ZIP* | `464.49 MB` | `246.75 MB` (`1.88x`) | — | — | `80.28 ms` | `5,518` |
| 4K 19ch · OpenEXR 3.5.5 PIZ* | `464.49 MB` | `242.14 MB` (`1.92x`) | — | — | `117.08 ms` | `3,784` |
| 4K 19ch · OpenEXR 3.5.5 HTJ2K256* | `464.49 MB` | `176.46 MB` (`2.63x`) | — | — | `186.01 ms` | `2,381` |
| **8K 3ch FP32 (`8192x4096`) · ZXF Fast** | `402.65 MB` | **66.85 MB** (`6.02x`) | — | `211.01 ms` (`1,820`) | **22.38 ms** (`9.43x`) | **17,162** |
| **8K 3ch FP32 · ZXF Compact** | `402.65 MB` | **64.22 MB** (`6.27x`) | — | `195.05 ms` (`1,969`) | **23.49 ms** (`8.30x`) | **16,349** |
| 8K 3ch FP32 · OpenEXR 3.5.5 ZIP* | `402.65 MB` | `86.68 MB` (`4.65x`) | — | — | `36.44 ms` | `10,539` |
| 8K 3ch FP32 · OpenEXR 3.5.5 PIZ* | `402.65 MB` | `69.76 MB` (`5.77x`) | — | — | `54.15 ms` | `7,091` |
| 8K 3ch FP32 · OpenEXR 3.5.5 HTJ2K256* | `402.65 MB` | `239.40 MB` (`1.68x`) | — | — | `164.29 ms` | `2,337` |
| **4K 14ch *Lone Monk* (`9xFP16 + 5xFP32`) · ZXF Fast** | `315.19 MB` | **166.80 MB** (`1.89x`) | `1,804.39 ms` (CLI) | `171.42 ms` (`1,753`) | **21.66 ms** (`7.92x`) | **13,881** |
| **4K 14ch *Lone Monk* · ZXF Compact** | `315.19 MB` | **160.21 MB** (`1.97x`) | `2,042.25 ms` (CLI) | `135.36 ms` (`2,221`) | **19.85 ms** (`6.82x`) | **15,140** |
| 4K 14ch *Lone Monk* · OpenEXR 3.5.5 ZIP* | `315.19 MB` | `203.83 MB` (`1.55x`) | `177.92 ms` (in-mem) | — | `51.23 ms` | `5,868` |
| 4K 14ch *Lone Monk* · OpenEXR 3.5.5 PIZ* | `315.19 MB` | `202.45 MB` (`1.56x`) | `176.32 ms` (in-mem) | — | `76.33 ms` | `3,938` |
| 4K 14ch *Lone Monk* · OpenEXR 3.5.5 HTJ2K256* | `315.19 MB` | `168.90 MB` (`1.87x`) | `216.24 ms` (in-mem) | — | `138.01 ms` | `2,178` |

*HDR encode trade-off & legacy compatibility note:* `.zxf` CLI encode (which includes reading the source EXR from disk, encoding, and writing `.zxf`) is substantially slower than OpenEXR in-memory PIZ/ZIP encode (`5,055.20 ms` vs `381.75 ms` on 16K), making `.zxf` best suited to write-once, read-many HDRI and multi-AOV production libraries. *(OpenEXR ZIP version note: Windows OpenEXR `3.5.5` ZIP writes `203.83 MB` for Lone Monk above vs `206.69 MB` under WSL2 OpenEXR `3.1.5` in Section 1 / `repro_fair_cpp/`, decoding bit-identically.)* `libzxdec` implements the unified public `ZXF2` profile and returns `ZXDEC_ERR_UNSUPPORTED` on excluded legacy layouts (`ZXF1` and `v2.0.x` isolated per-plane coding). Lawfully held historical `ZXF1` and `v2.0.x` `.zxf` archives remain permanently recoverable offline via the free `ZX-Codec-Exporter`: **OpenEXR (`.exr`)** preserves all channels (`HALF`/`FLOAT`/`UINT`), data/display windows, and EXR attributes bit-exact, whereas **32-bit float TIFF (`.tiff`)** exports primary Gray/RGB/RGBA channels only and refuses unrepresentable `UINT` channels (see [`docs/SUPPORTED-FORMATS.md`](SUPPORTED-FORMATS.md)).

### 3.3 4K 16-Bit Straight-Alpha Video (`.zxv1` vs FFmpeg 9.1 FFV1 v3 CLI*)

Pixel format: `3840x2160` RGBA16 (`gbrap16le`, `8 B/px`, straight alpha preserving hidden RGB beneath `alpha == 0`). *Cross-tool boundary note: the FFmpeg row below is a full CLI run including process spawn and MKV demux. See Section 1 for zero-spawn in-memory `libavcodec` C API timings.*

| Clip & Format | Raw Size | Stored Size (Ratio) | 16T CLI Encode | Decode 1T P50 | Decode 16T P50 (Scale) | 16T Throughput | Notes |
| :--- | ---: | :--- | ---: | ---: | ---: | ---: | :--- |
| **120-Frame Master · `libzxdec` ZXV1** | `7,962.62 MB` | **1,054.51 MB** (`7.55x`) | `1,450.0 ms` (`82.76 fps`) | `4,092.72 ms` (`29.32 fps`) | **509.38 ms** (`8.03x`) | **235.58 fps** (`14,908 MiB/s`) | All **`526,625,052`** non-zero RGB pixels beneath `alpha == 0` verified bit-exact |
| **30-Frame Clip · `libzxdec` ZXV1** | `1,990.66 MB` | **261.74 MB** (`7.61x`) | — | `1,032.68 ms` (`29.05 fps`) | **147.88 ms** (`6.98x`) | **202.87 fps** (`12,838 MiB/s`) | Core decode (reused handle and buffer) |
| 30-Frame Clip · FFmpeg 9.1 FFV1 v3* | `1,990.66 MB` | `228.62 MB` (`8.71x`) | — | — | `1,654.50 ms` | `18.13 fps` (`1,147 MiB/s`) | CLI (`-f null -`, includes spawn + MKV demux). **FFV1 is 12.7% smaller.** |

*FFV1 version size note:* Windows FFmpeg `9.1` FFV1 v3 writes `228.62 MB` above, whereas WSL2 Ubuntu 24.04 `libavcodec 60.31.102` in Section 1 / `repro_fair_cpp/` muxes the same bit-exact 30-frame `gbrap16le` stream as `226.55 MB`.

### 3.4 5-Layer 4K 16-Bit Display P3 (`.zxil`)

Dataset: `3840x2160 x 5 layers x 4 channels uint16` (`331.78 MB` raw, `496 B` Display P3 ICC profile, public whitelist modes only, 0 private modes).

| Operation / Mode | Stored Size (Ratio) | 16T Encode P50 | Decode 1T P50 | Decode 16T P50 (Scale) | 16T Throughput |
| :--- | :--- | ---: | ---: | ---: | ---: |
| **Full 5-Layer Decode (Compact benchmark file)** | **36.09 MB** (`9.19x`) | `294.56 ms` (Fast: `129.32 ms` / `37.46 MB`) | `194.13 ms` (`1,630 MiB/s`) | **35.19 ms** (`5.52x`) | **8,993 MiB/s** |
| **`512x512` ROI · Layer 0 (dense, `2.00 MiB`)** | Same `36.09 MB` file | — | `3.39 ms` (`589 MiB/s`) | **1.53 ms** (`2.22x`) | **1,311 MiB/s** |
| **`512x512` ROI · Layer 2 (sparse, `2.00 MiB`)** | Same `36.09 MB` file | — | **0.0625 ms** (QPC) | `0.240 ms` | Thread-pool dispatch exceeds sparse decode time |

### 3.5 Camera Bayer RAW (`.zxraw`)

| Camera Sensor & Tier | Raw Sensor Size | Stored Size (Ratio vs Sensor) | 16T Encode P50 | Decode 1T P50 | Decode 16T P50 (Scale) | 16T Throughput |
| :--- | ---: | :--- | ---: | ---: | ---: | ---: |
| **Sigma fp L 61MP · Fast** | `120.99 MB` (`120,992,768 B`) | **72.17 MB** (`1.68x`) | `315.93 ms` | `78.32 ms` (`1,473`) | **15.68 ms** (`4.99x`) | **7,358 MiB/s** |
| **Sigma fp L 61MP · Compact** | `120.99 MB` (`120,992,768 B`) | **60.37 MB** (`2.00x`) | `640.94 ms` | `1,112.12 ms` (`104`) | **92.51 ms** (`12.02x`) | **1,247 MiB/s** |
| **Leica SL2 47MP · Fast** | `94.89 MB` (`94,887,936 B`) | **66.88 MB** (`1.42x`) | `271.52 ms` | `69.30 ms` (`1,306`) | **13.21 ms** (`5.25x`) | **6,851 MiB/s** |
| **Leica SL2 47MP · Compact** | `94.89 MB` (`94,887,936 B`) | **52.09 MB** (`1.82x`) | `524.92 ms` | `927.58 ms` (`98`) | **78.35 ms** (`11.84x`) | **1,155 MiB/s** |

### 3.6 Single-Layer Stills (`.zxi` vs `libjxl 0.13.0` & `R_ref` C99 Scalar) and Known 47MP Regression

| Image & Format | Raw Size | Stored Size (Ratio) | 16T Encode P50 | Decode 1T P50 | Decode 16T P50 (Scale) | Notes |
| :--- | ---: | :--- | ---: | ---: | ---: | :--- |
| **10K Carina Nebula RGB8 · ZXI Fast** | `173.73 MB` | **50.02 MB** (`3.47x`) | `84.75 ms` | `387.21 ms` (`428`) | **86.98 ms** (`4.45x`, `1,905 MiB/s`) | `R_ref` C99 scalar 1T: `1,486.45 ms` (`111 MiB/s`) |
| **10K Carina Nebula RGB8 · ZXI Compact** | `173.73 MB` | **48.77 MB** (`3.56x`) | `694.62 ms` | `907.77 ms` (`183`) | **173.12 ms** (`5.24x`, `957 MiB/s`) | — |
| 10K Carina Nebula · `libjxl 0.13.0` e1 | `173.73 MB` | `58.05 MB` (`2.99x`) | — | — | `110.05 ms` in-mem (`1,505 MiB/s`) | `djxl` CLI to PPM (16T): `271.18 ms` |
| 10K Carina Nebula · `libjxl 0.13.0` e7 | `173.73 MB` | **41.31 MB** (`4.21x`) | — | — | `461.32 ms` in-mem (`359 MiB/s`) | **8.71 MB smaller than ZXI Fast.** `djxl` CLI (16T): `590.36 ms` |
| **47MP Leica SL2 RGB16 · ZXI Fast*** | `282.63 MB` | `199.42 MB` (`1.42x`) | `103.54 ms` | **`495.69 ms`** (`544`) | `272.74 ms` (**`1.82x`**, `988 MiB/s`) | **Known anomaly:** slower than `R_ref` 1T (`317.92 ms`, `848 MiB/s`) + low 16T scaling |
| **47MP Leica SL2 RGB16 · ZXI Compact** | `282.63 MB` | `186.93 MB` (`1.51x`) | `641.11 ms` | `1,469.10 ms` (`183`) | `286.30 ms` (`5.13x`, `941 MiB/s`) | Normal 16T scaling |

*Known 47MP 16-bit Fast regression:* On `Leica_SL2_47MP_RGB16` Fast tier, `libzxdec` 1T (`495.69 ms`) is slower than our own C99 scalar reference decoder `R_ref` (`317.92 ms`, `0.64x`), and 16T scales only `1.82x` to `272.74 ms` (`1.17x` vs `R_ref` 1T). The bottleneck is per-tile dispatch and intermediate planar/interleave buffer staging in the 16-bit Fast path (by contrast, Compact scales `5.13x` on the same 47MP image) and is tracked as an open optimization target.

### 3.7 Public 4K Sample Pack vs Benchmark Dual-Track Accounting (`ZX-Codec-4K-Pro-Samples.zip`)

Two files inside the optional `1.43 GB` public sample pack (`ZX-Codec-4K-Pro-Samples.zip`) intentionally differ in file size from the standalone benchmark files in Section 3 while decoding bit-identically:

1. **`04_The_Lone_Monk_14ch.zxf`**: The member inside `ZX-Codec-4K-Pro-Samples.zip` is **`162.99 MB`** (`162,989,873 B`), encoded with anchor-free unified single-stream (`layout=1`) for maximum public-profile simplicity (matching the file used in Section 1 `repro_fair_cpp/`), compared with **`160.21 MB`** for the default anchored Compact benchmark file in Section 3.2. Decoded floating-point pixels are bit-identical.
2. **`03_Carina_5_Layers_P3.zxil`**: The member inside `ZX-Codec-4K-Pro-Samples.zip` is **`76.08 MB`** (`76,076,440 B`), consisting of **`36.08 MB`** (`36,083,468 B`) of 5-layer payload, **`39.99 MB`** (`39,986,410 B`) of full-resolution 16-bit Composite preview page plus 4-level pyramid for instant viewer browsing, and `6,562 B` of container directory and metadata. By contrast, **`36.09 MB`** (`36,088,943 B`) in Section 3.4 is the standalone 5-layer benchmark file without an embedded Composite preview page.

---

<a id="storage-tiers"></a>

## 4. Extended Historical Workloads (`v2.0.0 / v2.0.1` Reference Archive)

The tables in Section 4 preserve prior `v2.0.0 / v2.0.1` multi-tier physical storage, cloud NVIDIA A100 GPU DataLoader, and 19-camera Bayer DNG suites recorded before the `v2.1.0` `libzxdec` standalone split. They are retained separately for architectural reference and are not mixed with the `v2.1` 16T cleanroom numbers above.

### 4.1 Four-Tier Physical Storage Cold-Read Matrix (`v2.0.0`, Win32 `FILE_FLAG_NO_BUFFERING`)

- **Physical drives tested (`1,024 MiB` unbuffered sequential probe, 3-round P50):**
  - `C:` PCIe 5.0 NVMe SSD (Lexar SSD ARES PRO 1TB): `8,420.5 MiB/s` read, `6,261.2 MiB/s` write
  - `D:` PCIe 4.0 NVMe SSD (CF700 1TB): `3,115.5 MiB/s` read, `2,810.5 MiB/s` write
  - `F:` PCIe 3.0 NVMe SSD (GLOWAY Basic2TNVMe-M.2/80): `2,486.7 MiB/s` read, `2,042.5 MiB/s` write
  - `G:` SATA III 7200 RPM HDD (ST3000DM008-2DM166): `110.9 MiB/s` read, `91.8 MiB/s` write

| Workload & Comparison (Cold Disk) | `G:` 7200 RPM HDD cold | `F:` PCIe 3.0 NVMe cold | `C:` PCIe 5.0 NVMe cold |
| :--- | :--- | :--- | :--- |
| 10K 8-bit still (`ZXI Fast` `50.02 MB` vs `TIFF Uncomp` `173.73 MB`) | **3.83x** (`470.9` vs `1,805.6 ms`) | **2.89x** (`41.0` vs `118.4 ms`) | **1.64x** (`33.8` vs `55.4 ms`) |
| 16K FP32 HDRI (`ZXF Compact` `288.38 MB` vs `EXR NONE` / `PIZ`) | **5.51x** NONE / **1.25x** PIZ | **46.44x** NONE / **1.94x** PIZ | **33.79x** NONE / **2.23x** PIZ |
| 4K 16-bit alpha (`ZXV1 MOV` `261.74 MB` vs `NUT` / `FFV1`) | **5.96x** NUT / **0.92x** FFV1 | **5.49x** NUT / **6.39x** FFV1 | **2.63x** NUT / **6.64x** FFV1 |
| 3.01 GB CT full volume (`ZXV3D B48` `1.91 GB` vs `TIFF` / `Zarr3 LZ4`) | **2.84x** TIFF / **1.71x** Zarr | **1.52x** TIFF / **1.09x** Zarr | **1.10x** TIFF / **1.52x** Zarr |
| 3.01 GB CT `96^3 x 16` ROI (`ZXV3D B48` vs `TIFF` / `Zarr3 LZ4`) | **11.84x** TIFF / **0.98x** Zarr | **37.61x** TIFF / **2.92x** Zarr | **42.16x** TIFF / **4.04x** Zarr |
| 4K 16-bit RGBA still (`ZXI Fast` `29.99 MB` vs `TIFF Uncomp` `66.36 MB`) | **1.60x** (`472.6` vs `755.8 ms`) | **1.70x** (`27.6` vs `46.7 ms`) | **1.12x** (`20.5` vs `23.0 ms`) |

*Physical boundary note:* Uncompressed TIFF stacks are contiguous along Z and lead single XY axial cold slice reads (`1.9 ms` vs `7.7 ms` on PCIe 5.0). On the 7200 RPM spinning HDD, Zarr 3 measured faster than ZXV3D on cold YZ slices and 16-patch local reads, and the smaller FFV1 file finished slightly ahead of ZXV1 on HDD (`2.55 s` vs `2.77 s`).

<a id="gpu-data-loading"></a>

### 4.2 Cloud NVIDIA A100 GPU DataLoader Reference (`v2.0.0 / v2.0.1`)

Node: NVIDIA A100-SXM4-40GB (CUDA `13.0`), 12 vCPU Intel Xeon @ 2.20 GHz, PyTorch `2.14.1+cu130`, `ConvNeXt-Large` (BF16 + TF32, `384x384`).

- **Real 10K Carina Nebula Random Crops (`v2.0.1`, `512` verified `512x512` crops, `173.73 MB` raw, 8-worker `zarr.storage.LocalStore`):**
  - `ZXIL v2.0.1 Fast` (`63.06 MB`, 1 file, `2.76x`, encode `0.268 s`): pure CPU crop decode **`1,215.56 crops/s`** (3-run P50 `1,282.57 crops/s`), E2E `126.92 crops/s` (`99.2%` of `127.96 crops/s` compute ceiling), `512/512 diff=0`.
  - `ZXIL v2.0.1 Compact` (`62.49 MB`, 1 file, `2.78x`, encode `1.738 s`): pure CPU crop decode **`881.82 crops/s`**, E2E `126.65 crops/s` (`99.0%` ceiling), `512/512 diff=0`.
  - `Zarr 3.4.2 LocalStore Blosc-Zstd3` (`90.30 MB`, `241` files) / `Blosc-LZ4` (`142.78 MB`, `241` files): pure CPU crop decode `353.45` / `377.40 crops/s`, E2E `125.02` / `125.22 crops/s` (`97.7%–97.9%` ceiling under single-GPU warm cache).
- **Real 4K 10-Bit 4:2:2 *Cave Lion* Random Seek (`v2.0.0`, `3840x2160 yuv422p10le`, 24 frames, 192-frame random seek schedule, `b=8`):**
  - `ZXV1 All-Intra Lossless` (`230.50 MB`, encode `0.469 s`, 8w + 2-slot pinned H2D): **`95.49 fps`** (`2.01 s`, `88.5%` of `107.95 fps` ceiling, `max_diff = 0`).
  - `PyAV HEVC All-Intra Lossless` (`keyint=1`, `232.36 MB`, encode `34.24 s`, 16T): `3.96 fps` (`48.46 s`, `ZXV1` is **`24.11x`** faster decode and **`73.0x`** faster encode).
  - `PyAV HEVC All-Intra Lossy` (`crf=18, keyint=1`, `21.25 MB`, encode `23.91 s`, 16T): `15.54 fps` (`12.35 s`, `ZXV1` lossless is **`6.14x`** faster).
  - Prior-run `keyint=24` GOP references (`0.51 fps` lossless / `2.51 fps` lossy vs `96.68 fps` `ZXV1` anchor) reflect all-intra random access vs inter-frame GOP dependency decode on CPU (A100 NVDEC does not support 10-bit 4:2:2 or lossless HEVC).

### 4.3 19-Camera Multi-Brand Bayer DNG Suite (`v2.0.0 / v2.0.1`)

Suite: 19 camera DNGs (`832.32 MB` original DNGs / `1,247.3 MiB` raw sensor across Canon, Leica, Hasselblad, Pentax, Ricoh, Sigma, and Blackmagic, 5 uncompressed + 14 pre-compressed source DNGs):

| Format / Mode | Stored Size (MB) | Saved vs Orig DNG | Notes |
| :--- | ---: | ---: | :--- |
| Original DNG Baseline | `832.32` | `0.0%` | 5 uncompressed + 14 pre-compressed DNGs |
| **ZXRAW Compact Auto (`v2.0.1`)** | **474.03** | **43.0%** | `19/19` bit-exact sensor pixels, `5/19` uncompressed DNG SHA-256 exact (encode `7,981.0 ms`, decode `2,009.2 ms`) |
| **ZXRAW Fast Auto (`v2.0.1`)** | **672.91** | **19.15%** | `19/19` bit-exact sensor pixels, `5/19` uncompressed DNG SHA-256 exact (encode `3,866.5 ms`, decode `1,478.6 ms`, Python `read_raw` `318.9 ms` / `3,911.5 MiB/s`) |
| libjxl e7 (4-plane / 1-plane sensor, in-memory) | `477.58` / `571.75` | `42.6%` / `31.3%` | Sensor pixels only (no DNG tags), encode `33.8 s` / `18.6 s` |
| TIFF Zstd Sensor (warm disk) | `795.77` | `4.4%` | Sensor pixels only (no DNG tags) |

---

## 5. Fuzzing Accounting (By Target) and High-Load Stability Verification

Full source-exact accounting, all 4 standalone public C99 fuzz harnesses plus 2 helper tools (`replay_target_main.c` corpus replayer and `seed_gen.cpp` seed generator), 892-file minimized corpus counts, and independent local reproduction commands are published in [Public C99 Reference Decoder Offline Fuzzing Summary](c99-fuzz-summary.md). The full 6-format public `libzxdec` SIMD fuzzing audit (`287,053,606` executions, `5,419` minimized corpora, `0` crashes) is published in [Public `libzxdec` 6-Format SIMD Fuzzing Summary](libzxdec-fuzz-summary.md).

| Verification Target | License / Scope | Campaigns & Breakdown | Total Executions | Observed Crashes |
| :--- | :--- | :--- | ---: | :---: |
| **Public `libzxdec` 6-Format SIMD Decoder (`libzxdec/`)** | Apache-2.0 | Public WSL2 Clang-18 `ASan + UBSan + LSan` `libFuzzer` across all 6 formats (`zxi`, `zxf`, `zxraw`, `zxil`, `zxv1`, `zxv3d`), edge coverage `2,698 -> 5,137` (`+90.4%`), `5,419` minimized inputs ([`libzxdec-fuzz-summary.md`](libzxdec-fuzz-summary.md)) + continuous GitHub Actions CI | **287.05 million** (`287,053,606`) | **0** |
| **Public ZXI C99 Reference Decoder (`reference/zxi_c99`)** | Apache-2.0 | Audited Windows MSVC ASan + WSL2 Clang ASan/UBSan/LSan + extended same-source MSVC ASan (`516.8M` deep full/ROI/Zstd decodes + `23.56B` header probes) | **24.08 billion** (`24,080,075,808`) | **0** |
| **Proprietary 5-Engine SIMD Decoders** | Proprietary (internal record, not externally reproducible) | Offline WSL2 Clang 18 ASan/UBSan/LSan across ZXI/ZXIL, ZXF, ZXV3D, ZXRAW, ZXV1 + `3,120 / 3,120` malformed corpus replays | **36.71 million** (`36,713,565`) + `3,120` replays | **0** |
| **Standalone `libzxdec` C11 ABI Gate** | Apache-2.0 | Full CTest conformance across all 6 formats, scalar fallback parity, malformed/rejected non-public profile negative tests, and 50-cycle Windows dynamic load/unload checks | Continuous CTest pass | **0** |

### 5.1 High-Load Contention & Desktop Interactive Reference (`v2.0.0` Stress Probes)

| Stress Conditions (Ryzen 9 9950X3D, Win11) | Workload | Loaded Result | Gate Outcome |
| :--- | :--- | :--- | :--- |
| 22 background CPU workers (`88.0%` CPU P50) | 3.01 GB CT `96^3 x 32` ROI (`ZXV3D B48` vs `Zarr 3 LZ4 / Zstd`) | **`697.9 p/s`** (`78.4%` of `890.27 p/s` idle ref) vs `113.7` / `115.8 p/s` (`47.4%–50.0%`) | `0` faults |
| 12 CPU workers + `10 GiB` RAM + disk read | 3.01 GB CT streaming encode (`B48`) & 47MP RAW `read_raw` | CT peak **`28.95 MiB`** (`~1%` of volume), RAW `read_raw` P99 **`143.3 ms`** | `0 OOM`, bit-exact |
| 16+ background CPU workers (`54%–82.5%` CPU) | `ZXPlayer` 2 clips x `60.2 s` (`1,446` `WM_NULL` probes) & `ZXViewer` 3D 60x scroll | Player Hover/Seek P99 `0.62 / 1.37 ms`, Viewer 3D P99 **`1.13 ms`** | **`0 / 1,446`** over `33.33 ms`, `0` UI stalls |
