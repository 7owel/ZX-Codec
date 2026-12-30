# ZX-Codec Benchmarks and Methodology · `v2.2.0` (`Zstd 1.6.0`) Exclusive Baseline

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.**  
Release baseline: **`v2.2.0`** (`libzxdec 2.2.0`, `C11 ABI 1`, `simd_caps=0x3f`, vendored **Zstd `1.6.0`** + **LZ4 `1.12.0`**). Section 1 leads with the **same-process symmetric pure C++20 head-to-head suite** ([`repro_fair_cpp/`](../repro_fair_cpp/README.md)) comparing `libzxdec 2.2.0` against native C++ `OpenEXR 3.1.5` and native C `FFmpeg libavcodec 60.31.102` under identical memory boundaries, thread budgets, and per-round standard SHA-256 verification on every tight-output path (with a separate zero-copy raw `AVFrame` FFmpeg lower-bound control). Section 2 reports the `3.005 GB` industrial 3D CT evaluation (`.z3` vs `Zarr 3.4.2` `Blosc1`, including an optimized synchronous 16-worker Zarr 3 pipeline and overlapping ROI deduplication, plus signed `int16 0x101` 16T brick-pool scaling). Section 3 documents the full 6-format Windows 11 cleanroom suite (explicitly labeling cross-tool boundaries and regional `.zxv1` encoder build profiles) and verifies `v2.2.0` streaming and anchor-reuse upgrades against post-`v2.1.1` main snapshot `c4bf3169`. Section 4 preserves historical `v2.0.0 / v2.0.1` extended workloads (cold reads on four drives, cloud NVIDIA A100 PyTorch DataLoader, and 19-camera Bayer DNG suites) separately. Section 5 summarizes crash-safety fuzzing by target and high-load contention verification.

> **Version & Idle-Host Provenance (`v2.2.0` + `Zstd 1.6.0`):** Every measurement in Sections 1–3 was executed on an idle **AMD Ryzen 9 9950X3D** (`0.6%–5.2%` pre-run Windows CPU across all segments, `14.56–19.07 GiB` free RAM) running **`libzxdec 2.2.0`** (`C11 ABI 1`, `47` exported C functions, vendored `Zstd 1.6.0` verified at compile and runtime via `ZSTD_versionString() == "1.6.0"`). The tight-output comparisons use standard SHA-256 checks outside the timed window. The raw AVFrame control omits the planar copy and per-round hash.
>
> **Self-Contained Local Verification:** Build Apache-2.0 `libzxdec` from source via CMake and run `./build/zxdec-bench --threads 16 --iters 5 --verify-sha256 --dir libzxdec/tests/fixtures` (or benchmark the public `1.912 GB` `ZX-Codec-Battery-CT-Full.z3` sample directly via `./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 --expected-sha256 5429b807b0552468b58ef0fd41940f91872c9f571735bffaebf4ed68a45adfd7 /path/to/ZX-Codec-Battery-CT-Full.z3`, or pass `--self-check-only` for arbitrary user-supplied files without a manifest or expected decoded digest). For the optional proprietary Python round trip ([EULA v7](licenses/LICENSE-FREEWARE-EULA.en.txt)), install `python -m pip install zx-codec==2.2.2 numpy` and run [`python samples/benchmark_quick.py`](../samples/benchmark_quick.py). For the public C99 reference decoder fuzzing audit and reproduction commands, see [docs/c99-fuzz-summary.md](c99-fuzz-summary.md).

**Reproducibility.** You can build the Apache-2.0 decoder from public source and compare decoded samples. The encoder is closed source. Test its output with an authorized build. Eligible users can run the standalone tools free of charge within the EULA limits. Commercial SDKs require a separate agreement. A round trip tests the files and builds used. It cannot verify the private encoder implementation. Results here are project measurements, including historical camera and GPU runs. They do not measure adoption or cross-application support.

---

## 1. Symmetric Pure C++20 Head-to-Head Verification (`repro_fair_cpp/`, Primary Table)

With a reused handle the decoder writes to a preallocated buffer. A fresh open includes opening the in-memory input, allocating output, decoding and closing. First writes may incur page faults. The timing difference combines these costs and does not isolate page faults or measure cold disk I/O.

To eliminate cross-language binding overhead, CLI process spawning, and demuxer timing differences, [`repro_fair_cpp/`](../repro_fair_cpp/README.md) benchmarks Apache-2.0 `libzxdec 2.2.0` inside the **same C++20 process** against native C++ **OpenEXR** (`Imf::InputFile` + `Imf::setGlobalThreadCount`) and native C **FFmpeg `libavcodec`** (preloaded in-memory `AVPacket`s, zero CLI spawn, zero demux overhead), with identical thread budgets, identical planar output layouts, and per-round standard SHA-256 bit-exact checks on every tight-output decode path (the zero-copy raw `AVFrame` FFmpeg lower-bound control omits per-round planar copy and SHA hashing by design).

- **Environment & provenance:** AMD Ryzen 9 9950X3D (16C/32T), WSL2 Ubuntu 24.04 (`Linux 6.18.58.1-microsoft-standard-WSL2`, local ext4 staging, zero 9P overhead), GCC `13.3.0` (`-O3`), **`libzxdec 2.2.0`** (`C11 ABI 1`, `simd_caps=0x3f`, vendored **Zstd `1.6.0`**), `OpenEXR 3.1.5`, `FFmpeg Lavc60.31.102`. All 12 raw JSON records are summarized in [`repro_fair_cpp/README.md`](../repro_fair_cpp/README.md).

**Units.** 1 MB = 10^6 B (1,000,000 bytes). 1 MiB/s = 2^20 B/s (1,048,576 bytes per second). For decoded throughput use raw MB × 1,000,000 ÷ 1,048,576 ÷ elapsed seconds. Rounded values may differ slightly.

For example, the [14-channel record](../repro_fair_cpp/results/hdr_lone_monk_4k_14ch_16T.json) contains 315,187,200 raw bytes. The table rounds the two medians to 14.07 ms with a reused handle and 100.37 ms fresh open. The corresponding rates round to 21,363 and 2,995 MiB/s. The stored file size is a different quantity.

| Workload & Symmetric Boundary (16T unless noted) | `libzxdec 2.2.0` P50 (P99) | Native C/C++ Baseline P50 (P99) | `libzxdec` Ratio & Parity |
| :--- |---:|---:| :--- |
| **4K 14ch *The Lone Monk* (`315.19 MB`) · Mem Prealloc Reuse (16T)** | **14.07 ms** reused handle (`15.07`, `21,363 MiB/s`) · 100.37 ms fresh open | OpenEXR ZIP **`70.89 ms`** (`75.41`) / PIZ **`82.92 ms`** (`94.41`) | **`5.04x`** vs ZIP, **`5.89x`** vs PIZ (`162.99` vs `206.69 / 202.45 MB`, `BIT-EXACT`) |
| **4K 14ch *The Lone Monk* · Mem Prealloc Reuse (1T)** | **130.24 ms** (`132.37`, `2,308 MiB/s`) | OpenEXR ZIP `880.18 ms` (`891.12`) / PIZ `901.46 ms` (`913.96`) | **`6.76x`** vs ZIP, **`6.92x`** vs PIZ (`BIT-EXACT` per-round SHA-256) |
| **4K 14ch *The Lone Monk* · Mem Fresh Open + Fresh Alloc (16T)** | **100.37 ms** (`103.38`, `2,995 MiB/s`) | OpenEXR ZIP `174.48 ms` / PIZ `201.58 ms` | **`1.74x`** vs ZIP, **`2.01x`** vs PIZ |
| **4K 14ch *The Lone Monk* · Mem Fresh Open + Fresh Alloc (1T)** | **218.13 ms** (`219.56`, `1,378 MiB/s`) | OpenEXR ZIP `974.53 ms` / PIZ `994.09 ms` | **`4.47x`** vs ZIP, **`4.56x`** vs PIZ (`BIT-EXACT` per-round SHA-256) |
| **4K 16-bit Straight-Alpha 30f (`1,990.66 MB`) · Mem Packet Reuse (16T)** | **128.98 ms** (`133.88`, `232.60 fps`, `14,719 MiB/s`) | FFV1 tight **`1,094.62 ms`** (`27.41 fps`) / raw `AVFrame` **`1,053.29 ms`** | **`8.49x`** tight (`BIT-EXACT` per-round SHA-256), **`8.17x`** zero-copy `AVFrame` lower bound (standalone 30f FFV1 `226.55 MB` vs ZXV1 `261.74 MB`, `13.4%` smaller) |
| **4K 16-bit Straight-Alpha 30f · Mem Packet Reuse (1T)** | **755.14 ms** (`757.16`, `39.73 fps`, `2,514 MiB/s`) | FFV1 tight `12,438.52 ms` (`2.41 fps`) / raw `AVFrame` `12,298.35 ms` | **`16.47x`** tight (`BIT-EXACT` per-round SHA-256), **`16.29x`** zero-copy `AVFrame` lower bound |
| **1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`) · 16T** | `666.10 ms` (`90.08 fps`, `106.74 MB`) | **FFV1** tight **`424.12 ms`** (`141.47 fps`) / raw `430.18 ms` (`83.32 MB`) | **`0.64x`** — **FFV1 wins** (`1.57x` faster, `21.9%` smaller, at 1T: `9,423.18` vs `4,728.76 ms`, `0.50x`) |
| **1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`) · 16T** | `797.86 ms` (`225.60 fps`, `174.09 MB`) | **FFV1** tight **`658.70 ms`** (`273.26 fps`) / raw `665.66 ms` (`140.27 MB`) | **`0.83x`** — **FFV1 wins** (`1.21x` faster, `19.4%` smaller, at 1T: `11,591.10` vs `8,620.62 ms`, `0.74x`) |

- **What this proves and where baselines win:**
  - For the 4K 14-channel frame, the fresh-open medians exceed the reused-handle medians by 86.30 ms for ZX, 103.59 ms for ZIP and 118.66 ms for PIZ, using the displayed values. These are differences between two test setups. On the smaller 96 × 64 five-channel fixture, ZIP and PIZ took 0.059 and 0.083 ms at 16T with reuse, compared with 0.116 ms for ZX. At 1T the same fixture took 0.019 ms for ZX (11.55× and 4.52× relative to ZIP and PIZ).
  - On 4K 16-bit straight-alpha VFX/compositing (`gbrap16le`), removing CLI spawn and MKV demux still leaves `libzxdec 2.2.0` **`8.49x`** faster at 16T on the tight planar path (per-round standard SHA-256 verified) and **`8.17x`** faster against the zero-copy raw `AVFrame` lower-bound control, and **`16.47x`** / **`16.29x`** faster at 1T. For this 30-frame speed run, `libzxdec` decodes the first 30 frames of the `1,059.93 MB` 120-frame master, while standalone 30-frame sizes (`261.74 MB` ZXV1 vs `226.55 MB` FFV1, FFV1 `13.4%` smaller) are compared in Section 3.3.
  - On standard 8-bit/10-bit live-action YUV (`yuv420p` and `yuv444p10le`), native in-memory `FFV1` beats `libzxdec` in both file size (`19.4%–21.9%` smaller) and decode speed (`1.21x–1.57x` faster at 16T). On the tiny 3-frame `96x64` fixture, native `FFV1` decodes faster (`0.508 ms` vs `0.696 ms` at 16T, `1.039 ms` vs `1.544 ms` at 1T), while `ZXV1` stores a smaller file (`13,647 B` vs `37,904 B`).
- **Zero-proprietary-tool build & reproduction:** See [`repro_fair_cpp/README.md`](../repro_fair_cpp/README.md) (`bench_exr_vs_zxf` and `bench_ffv1_vs_zxv1` include built-in open-source exporters to derive bit-exact OpenEXR and FFV1 baselines directly from public `.zxf` / `.zxv1` files).

---

## 2. `3.005 GB` Industrial 3D CT (`.z3` vs `Zarr 3.4.2` `Blosc1`) & Signed `int16` (`0x101`) Scaling

**Units.** 1 MB = 10^6 B (1,000,000 bytes). 1 MiB/s = 2^20 B/s (1,048,576 bytes per second). For decoded throughput use raw MB × 1,000,000 ÷ 1,048,576 ÷ elapsed seconds. Rounded values may differ slightly. For the volume tests both reopening and reusing the handle use a warm OS page cache.

- **Dataset & cache state:** Public industrial lithium-battery CT `Li_Fe_S2` (Zenodo `17010124`, CC BY 4.0), `1,152 x 1,142 x 1,142 uint16` (`3,004,793,856 B = 3,004.79 MB = 3.005 GB` raw voxels across `1,152` source TIFFs totaling `3.01 GB`, authoritative **decoded raw-voxel SHA-256** `5429b807b0552468b58ef0fd41940f91872c9f571735bffaebf4ed68a45adfd7`, distinct from the **compressed `.z3` download SHA-256** `dd6cb1554694c098da600d4d8ecce10f194d858a5bf9dfc07d9504dc708166ad` listed in `SHA256SUMS.txt` / `PUBLIC_RELEASE_SHA256SUMS.txt`). All Section 2 timings run on **Windows 11 under warm OS page cache** (per-round SHA-256) — "Fresh-Handle" rows measure re-opening handles under warm OS page cache, not unbuffered cold physical disk I/O (see Section 4.1 for unbuffered `FILE_FLAG_NO_BUFFERING` cold-disk tests).
- **Zarr 3 stack & fair synchronous comparison:** `zarr 3.4.2` + `numcodecs 0.17.1` + `Blosc 1.21.7.dev` (**Blosc1 C library**, `blosc2` Python package not installed and not claimed, `blosc.use_threads = False`, Zarr worker pool locked to `16`). In addition to standard sequential Zarr 3 indexing, Section 2.2 evaluates a fair **synchronous optimized Zarr 3 path** (preallocated output buffer, persistent `async_array` handle, 16-worker `ThreadPoolExecutor`, and internal `FusedCodecPipeline.read_sync` bypassing Python `asyncio` event-loop overhead), cutting Zarr 3 ROI latency roughly in half.
- **Direct open-source decode reproduction:** Download [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) (`1.912 GB`, permanent `v2.1.0` sample link, and verify its compressed file SHA-256 `dd6cb1554694c098da600d4d8ecce10f194d858a5bf9dfc07d9504dc708166ad` first) and pass the authoritative decoded raw-voxel SHA-256 to `--verify-sha256` (or pass `--self-check-only` when testing arbitrary user-supplied files without a manifest or expected decoded digest):

```bash
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

# Verify against the authoritative decoded raw-voxel SHA-256 (3,004,793,856 B)
./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 \
  --expected-sha256 5429b807b0552468b58ef0fd41940f91872c9f571735bffaebf4ed68a45adfd7 \
  /path/to/ZX-Codec-Battery-CT-Full.z3

# Arbitrary user-supplied file without an external manifest or expected decoded digest:
./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 --self-check-only /path/to/custom.z3
```

### 2.1 Full-Volume Write, Decode, and Orthogonal Slicing (`16T`, Warm OS Page Cache, P50)

| Config (`16T`, `3,004.79 MB` raw) | Files | Size (Ratio) | E2E Disk Write (RAM-to-Zarr / Peak RAM) | Full Read Fresh / Hot (`MiB/s`) | Slices XY (Fresh / Hot) | Slices XZ (Fresh / Hot) | Slices YZ (Fresh / Hot) |
| :--- | ---: | :--- | :--- | ---: | :--- | :--- | :--- |
| **ZXV3D B48 (`.z3`)** | **1** | **1,911.92 MB** (`1.57x`) | `5,801.6 ms` (stream / **23.81 MiB**) | `1,172.1` / **762.3 ms** (**3,759**) | `3.22` / **1.68 ms** | `35.61` / **29.36 ms** | `40.41` / **31.83 ms** |
| **ZXV3D B64 (`.z3`)** | **1** | **1,894.05 MB** (`1.59x`) | `5,817.2 ms` (stream / **26.30 MiB**) | `1,325.4` / **762.9 ms** (**3,756**) | `2.78` / **1.69 ms** | `46.23` / `39.79 ms` | `49.84` / `41.79 ms` |
| Zarr 3 Sharded Blosc1 Zstd3 Shuffle | 82 | `2,049.30 MB` (`1.47x`) | `3,170.3 ms` (`2,302.8 ms` / full RAM) | `1,556.0` / `1,368.7 ms` (`2,094`) | `25.00` / `24.56 ms` | `92.79` / `93.35 ms` | `88.01` / `89.82 ms` |
| Zarr 3 Sharded Blosc1 Zstd3 Bitshuf | 82 | `2,046.64 MB` (`1.47x`) | `2,799.8 ms` (`2,202.8 ms` / full RAM) | `1,539.2` / `1,364.1 ms` (`2,101`) | `25.04` / `23.57 ms` | `92.46` / `90.16 ms` | `84.27` / `84.07 ms` |
| Zarr 3 Sharded Blosc1 LZ4 Shuffle | 82 | `2,539.07 MB` (`1.18x`) | **2,337.9 ms** (`1,563.4 ms` / full RAM) | `1,541.6` / `1,361.1 ms` (`2,105`) | `25.87` / `24.53 ms` | `91.31` / `90.28 ms` | `87.09` / `90.62 ms` |
| Zarr 3 Sharded FineChunk Zstd3 | 451 | `2,046.03 MB` (`1.47x`) | `6,290.8 ms` (`5,667.0 ms` / full RAM) | `3,523.3` / `3,341.3 ms` (`858`) | `42.45` / `43.89 ms` | `168.83` / `174.98 ms` | `160.91` / `162.68 ms` |
| Zarr 3 Unsharded Blosc1 Zstd3 | 2,917 | `2,049.22 MB` (`1.47x`) | `3,131.7 ms` (`2,518.6 ms` / full RAM) | **984.9** / `892.8 ms` (`3,210`) | `24.74` / `23.82 ms` | `94.90` / `100.72 ms` | `99.28` / `97.68 ms` |

### 2.2 `16 x 96^3` Training Patch ROI Sampling (Standard Sequential vs Synchronous Zarr 3 Pipeline & Overlapping ROI)

| Config (`16T`) | Random `16x96^3` Fresh P50 | Random `16x96^3` Standard Hot P50 | Random `16x96^3` Sync-Pipeline P50 / P99 (`patches/s`) | Overlapping `16x96^3` Hot / Sync P50 / P99 (`patches/s`) |
| :--- | ---: | ---: | ---: | ---: |
| **ZXV3D B48 (`.z3`, `v2.2.0`)** | **20.63 ms** (`775.7 p/s`) | **14.10 / 14.25 ms** (**1,134.7 p/s**) | Same native C11 prealloc batch API | **3.19 / 3.25 ms** (**5,012.9 p/s**, `4.49x` vs post-`v2.1.1` main snapshot `c4bf3169` `14.34 ms`) |
| **ZXV3D B64 (`.z3`, `v2.2.0`)** | `21.74 ms` (`735.9 p/s`) | `16.27 / 16.34 ms` (`983.3 p/s`) | Same native C11 prealloc batch API | **4.12 / 4.25 ms** (`3,880.8 p/s`) |
| Zarr 3 Sharded Zstd3 Shuffle | `85.72 ms` | `70.62 ms` (B48 `5.01x`) | `38.80 / 39.82 ms` (`412.4 p/s`, B48 **`2.75x`**) | `40.18 / 42.15 ms` (`398.2 p/s`, B48 **`12.60x`**) |
| Zarr 3 Sharded Zstd3 Bitshuf | `84.86 ms` | `76.11 ms` (B48 `5.40x`) | `37.35 / 37.99 ms` (`428.4 p/s`, B48 **`2.65x`**) | `36.36 / 37.50 ms` (`440.1 p/s`, B48 **`11.40x`**) |
| Zarr 3 Sharded LZ4 Shuffle | `83.92 ms` | `69.67 ms` (B48 `4.94x`) | `36.53 / 38.15 ms` (`437.9 p/s`, B48 **`2.59x`**) | `35.87 / 36.81 ms` (`446.0 p/s`, B48 **`11.24x`**) |
| Zarr 3 Sharded FineChunk Zstd3 | `124.75 ms` | `99.35 ms` (B48 `7.05x`) | `41.89 / 45.05 ms` (`382.0 p/s`, B48 **`2.97x`**) | `47.02 / 50.95 ms` (`340.3 p/s`, B48 **`14.74x`**) |
| Zarr 3 Unsharded Zstd3 (`2,917` files) | `68.84 ms` | `55.06 ms` (B48 `3.90x`) | `30.56 / 32.62 ms` (`523.6 p/s`, B48 **`2.17x`**) | `32.92 / 34.53 ms` (`486.0 p/s`, B48 **`10.32x`**) |

- **Allocation & scheduling boundary disclosures (Section 2.1–2.2):**
  1. **Hot orthogonal slices (`Slices XY / XZ / YZ Hot`):** In [`repro/bench_zarr3_ct3d.py`](../repro/bench_zarr3_ct3d.py), `libzxdec` writes into a reused preallocated slice buffer (`hot_handle_reuse`), whereas Zarr 3 indexes `az[b]` and allocates a fresh output array per round (`hot_handle_alloc`). Both sides preallocate on hot full-volume reads.
  2. **Random `16 x 96^3` ROI scheduling:** The `14.10` vs `70.62 ms` (`5.01x`) ratio compares one native C11 batch read against 16 sequential Python Zarr 3 indexing calls (`hot_sequential_alloc`). Against the synchronous 16-worker Zarr 3 pipeline (`FusedCodecPipeline.read_sync` with preallocated output), the same sharded Zstd3 Shuffle layout takes `38.80 ms` (`2.75x`) and the unsharded layout takes `30.56 ms` (`2.17x`). Do not attribute batch-scheduling overhead solely to entropy decoding.
- **Core `libzxdec 2.2.0` 1T vs 16T full-volume decode scaling on 16 physical cores:** `ZXV3D B48` scales **`15.11x`** (`11,521.9 ms` at 1T to **`762.3 ms`** at 16T, **`3,759 MiB/s`**). `ZXV3D B64` scales **`15.18x`** (`11,584.8 ms` at 1T to **`762.9 ms`** at 16T, **`3,756 MiB/s`**).
- **Where Zarr 3 wins (disclosed side by side):**
  1. **End-to-end write throughput:** 4 of the 5 tested Zarr 3 configurations write faster (`2,337.9–3,170.3 ms` E2E, `1,563.4–2,518.6 ms` RAM-to-Zarr) by holding the full `3.005 GB` volume in RAM, whereas `FineChunk` (`6,290.8 ms` E2E / `5,667.0 ms` RAM-to-Zarr) is slower than `.z3` streaming encode (`5,801.6 ms` `B48` / `5,817.2 ms` `B64` inside **`23.81–26.30 MiB`** peak RAM).
  2. **Fresh-open full-volume read on unsharded stores:** Unsharded `2,917`-file Zarr 3 edges `.z3` on fresh-open full-volume read (`984.9 ms` vs `.z3` B48 `1,172.1 ms` and B64 `1,325.4 ms`), while hot-handle full-volume decode favors `.z3` (`762.3 / 762.9 ms` vs `892.8 ms`).
- **Scope disclaimer:** `.z3` is a general-purpose lossless volumetric storage engine for industrial and research data and is **not intended for clinical or diagnostic medical use**.

### 2.3 New in `v2.2.0`: Signed `int16` (`0x101`) 16T Brick Pool & `uint16` Regression Check (Win11 MSVC)

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Dataset / Version / Threads | Size | Full Hot P50 / P99 (`MiB/s`) | XY Mid | XZ Mid | YZ Mid | `64^3` ROI | `batch12` ROI |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **Signed `int16 0x101` (`583x512x512`) · `v2.2.0` `1T`** | `97.43 MB` | `1,012.88 / 1,035.59 ms` (`288`) | `1.774 ms` | `40.06 ms` | `105.16 ms` | `4.331 ms` | `6.858 ms` |
| **Signed `int16 0x101` (`583x512x512`) · `v2.2.0` `4T`** | `97.43 MB` | `249.69 / 249.97 ms` (`1,167`, `4.06x`) | `0.585 ms` | `10.24 ms` | `26.65 ms` | `1.245 ms` | `2.114 ms` |
| **Signed `int16 0x101` (`583x512x512`) · `v2.2.0` `16T`** | `97.43 MB` | **65.71 / 66.04 ms** (**4,436**, **`15.41x`** vs 1T) | `0.695 ms` | **3.29 ms** | **7.24 ms** | **0.945 ms** | **1.099 ms** |
| Bentheimer `uint16` (`675^3`) · post-`v2.1.1` main snapshot `c4bf3169` `16T` | `378.70 MB` | `161.37 / 162.01 ms` (`3,635`) | `0.923 ms` | `3.73 ms` | `11.62 ms` | `0.722 ms` | — |
| **Bentheimer `uint16` (`675^3`) · `v2.2.0` `16T`** | `378.70 MB` | **154.93 / 155.96 ms** (**3,786**, `1.04x`) | `0.933 ms` | **1.90 ms** (`1.96x`) | `11.45 ms` | `0.857 ms` | — |

### 2.4 Exact Zarr 3 Configuration Matrix and Baseline Reproduction Script

All five `Zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev` (Blosc1 C library, `blosc.use_threads = False`) rows in Sections 2.1–2.2 use the exact shard/chunk shapes below:

| Row Name in Sections 2.1–2.2 | `shards` `(Z, Y, X)` | `chunks` `(Z, Y, X)` | `BloscCodec` Parameters | Stored Files |
| :--- | :--- | :--- | :--- |---:|
| `Zarr3_Sharded_Blosc1_Zstd3_Shuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `82` |
| `Zarr3_Sharded_Blosc1_Zstd3_Bitshuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="bitshuffle", typesize=2` | `82` |
| `Zarr3_Sharded_Blosc1_LZ4_Shuffle` | `(128, 512, 512)` | `(32, 128, 128)` | `cname="lz4", clevel=3, shuffle="shuffle", typesize=2` | `82` |
| `Zarr3_Sharded_FineChunk_Blosc1_Zstd3` | `(64, 256, 256)` | `(16, 64, 64)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `451` |
| `Zarr3_Unsharded_Blosc1_Zstd3` | `None` (unsharded) | `(32, 128, 128)` | `cname="zstd", clevel=3, shuffle="shuffle", typesize=2` | `2,917` |

- **Locked Zarr 3 worker pool (`--threads 16`)**: `numcodecs.blosc.use_threads = False` and `zarr.config.set({"async.concurrency": 16, "threading.max_workers": 16, "codec_pipeline.max_workers": 16})`.
- **Deterministic query schedule (`np.random.default_rng(20261217)`)**: orthogonal slices `XY` (`z = 576`), `XZ` (`y = 571`), `YZ` (`x = 571`), plus 16 random `96 x 96 x 96` cubic ROIs (and, in the extended benchmark harness used for Section 2.2, 16 clustered overlapping `96 x 96 x 96` ROIs plus a synchronous `FusedCodecPipeline.read_sync` path). Every timed round is readback-verified with standard SHA-256 outside the timer.
- **Public reproduction script**: [`repro/bench_zarr3_ct3d.py`](../repro/bench_zarr3_ct3d.py) reproduces all 5 Zarr 3 configurations, orthogonal slices, standard random ROI reads, the synchronous `FusedCodecPipeline.read_sync` worker pool, the deterministic overlapping `16×` ROI schedule, symmetric cold-handle controls, and per-round SHA-256 verification (with optional side-by-side `libzxdec` timing via `--z3-file` and `--libzxdec`).

```bash
pip install "zarr==3.4.2" "numcodecs>=0.15" numpy tifffile

# Quick synthetic smoke check (5 baseline Zarr 3 configs + standard random ROIs)
python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3

# Real CT side-by-side baseline comparison with Apache-2.0 libzxdec
python repro/bench_zarr3_ct3d.py \
  --tiff-zip /path/to/Li_Fe_S2_full-battery_recon.zip \
  --z3-file /path/to/ZX-Codec-Battery-CT-Full.z3 \
  --libzxdec /path/to/zxdec.dll \
  --threads 16 --rounds 3
```

---

## 3. Windows 11 All-6-Format Native Suite & `v2.2.0` Upgrades (`Zstd 1.6.0`)

The tables in this section report the full 6-format Windows 11 cleanroom suite (Ryzen 9 9950X3D, MSVC `19.51`, warm OS cache, idle host `0.6%–5.2%` CPU, **`libzxdec 2.2.0`** + vendored **Zstd `1.6.0`**). Cross-tool rows in Sections 3.3 and 3.6 explicitly state their I/O and allocation boundaries, so treat Section 1 (`repro_fair_cpp/`) as the authoritative same-process C++ head-to-head comparison for OpenEXR and FFV1.

### 3.1 Hardware, Standalone Source Tree Snapshot, and Timing Boundaries

- **Primary desktop host:** AMD Ryzen 9 9950X3D (16C/32T, benchmarked at `1T` and `16T`), `30.99 GiB` usable RAM, Windows 11 Pro (`10.0.26300`), MSVC `19.51.36260.0` (`/O2 /std:c++20`), warm OS page cache.
- **Standalone pure-decoder tree (`v2.2.1`):** `libzxdec/` contains **`216` files / `4.05 MB`** (`4,052,225 B` in Git LF tree: `170` first-party files, `36` vendored decode-only files with `Zstd 1.6.0` + `LZ4 1.12.0`, and `10` fixture files), exporting **`47` C11 ABI 1 functions** (`0` encoder symbols, `0` static third-party symbol leaks verified on Linux `nm` and Windows `dumpbin`).
- **macOS ARM64 & NEON:** The [macOS workflow](../.github/workflows/ci-macos.yml) configures Apple Silicon builds, CTest, and `Mach-O` export and static symbol-leak gates to run on GitHub Actions upon push. Bare-metal Apple Silicon throughput has not been published yet.
- **Offline Exporter size (`R_exit`):** Portable Windows archive `2.37 MiB` (unpacked `4.57 MiB`), portable Linux archive `2.38 MiB` (unpacked `4.98 MiB`).
- **Units.** 1 MB = 10^6 B (1,000,000 bytes). 1 MiB/s = 2^20 B/s (1,048,576 bytes per second). For decoded throughput use raw MB × 1,000,000 ÷ 1,048,576 ÷ elapsed seconds. Rounded values may differ slightly. 1 GB = 10^9 bytes. Peak working set uses binary MiB.

### 3.2 Multi-Channel Float HDR (`.zxf`, `libzxdec 2.2.0` Decode + In-Memory Fast Encode + CLI Encode)

The `.zxf` files use the public `ZXF2` single-stream profile and passed per-round `diff=0` verification. In Section 1, the 4K 14-channel image took 14.07 ms with a reused handle (21,363 MiB/s) and 100.37 ms fresh open at 16T. ZIP took 70.89 and 174.48 ms respectively, PIZ 82.92 and 201.58 ms.

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Dataset (Raw Size) | Tier | Stored Size (Bytes) | Decode 1T P50 / P99 (`MiB/s`) | Decode 16T P50 / P99 (`MiB/s`) | In-Mem Encode 16T P50 (`MiB/s`) | CLI `zxihdr` 16T P50 |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: |
| 16K 3ch FP32 (`1,610.61 MB`) | Fast | `287.49 MB` (`287,487,675`) | `736.68 / 739.17 ms` (`2,085`) | **67.47 / 70.68 ms** (**22,764**) | `307.29 ms` (`4,999`) | `4,833.06 ms` |
| 16K 3ch FP32 (`1,610.61 MB`) | Compact | `283.53 MB` (`283,528,576`) | `691.84 / 692.59 ms` (`2,220`) | `73.33 / 74.14 ms` (`20,947`) | `2,188.05 ms` (`702`) | `6,618.12 ms` |
| 4K 19ch Optics (`464.49 MB`) | Fast | `176.48 MB` (`176,477,524`) | `168.55 / 169.11 ms` (`2,628`) | `18.22 / 18.89 ms` (`24,317`) | `69.24 ms` (`6,397`) | `2,529.89 ms` |
| 4K 19ch Optics (`464.49 MB`) | Compact | `164.80 MB` (`164,797,575`) | `162.49 / 167.22 ms` (`2,726`) | **17.79 / 17.84 ms** (**24,901**) | `332.34 ms` (`1,333`) | `2,773.88 ms` |
| 4K 19ch Optics (`464.49 MB`) | Fast-Mem L1 / T19 | `176.48` / `183.25 MB` | `169.50` / `167.77 ms` | `18.21` / `18.15 ms` (`24,403`) | **35.03 ms** (`12,645`) / **28.12 ms** (**15,754**) | `2,544.01` / `2,554.36 ms` |
| 8K 3ch FP32 (`402.65 MB`) | Fast | `66.85 MB` (`66,851,193`) | `191.64 / 191.89 ms` (`2,004`) | `16.80 / 16.92 ms` (`22,859`) | `75.14 ms` (`5,111`) | `1,230.27 ms` |
| 8K 3ch FP32 (`402.65 MB`) | Compact | `64.22 MB` (`64,217,726`) | `169.74 / 171.02 ms` (`2,262`) | **16.36 / 16.93 ms** (**23,473**) | `539.92 ms` (`711`) | `1,663.26 ms` |
| 8K 3ch FP32 (`402.65 MB`) | Fast-Mem L1 / T19 | `67.60` / `77.17 MB` | `194.15` / `223.37 ms` | `17.04` / `18.81 ms` | **32.84 ms** (`11,695`) / **28.98 ms** (**13,250**) | `1,223.47` / `1,227.12 ms` |
| 4K 14ch *Lone Monk* (`315.19 MB`) | Fast | `166.80 MB` (`166,795,537`) | `165.77 / 165.81 ms` (`1,813`) | `15.04 / 15.17 ms` (`19,980`) | `64.67 ms` (`4,648`) | `2,453.34 ms` |
| 4K 14ch *Lone Monk* (`315.19 MB`) | Compact | `160.21 MB` (`160,211,256`) | `125.16 / 125.35 ms` (`2,402`) | **13.53 / 14.29 ms** (**22,223**) | `363.21 ms` (`828`) | `2,799.60 ms` |
| 4K 14ch *Lone Monk* (`315.19 MB`) | Fast-Mem L1 / T19 | **158.47** / `166.47 MB` | `159.44` / `160.01 ms` | `14.71` / `14.66 ms` (`20,503`) | **32.23 ms** (`9,327`) / **27.19 ms** (**11,057**) | `2,339.96` / `2,044.49 ms` |
| 4K 14ch *Lone Monk* Public Pack | Fixed `v2.1.0` sample | `162.99 MB` (`162,989,873`) | `154.75 / 186.52 ms` (`1,942`) | `16.17 / 16.63 ms` (`18,592`) | — | — |

*Note:* CLI `zxihdr` encode timings spend the majority of wall time parsing the source OpenEXR from disk, while core in-memory encode throughput is reported in the `In-Mem Encode` column (with Fast-Mem L1/T19 respecting the `256 MiB` single-frame budget cap and cleanly rejecting the `287 MB` 16K output).

### 3.3 4K 16-Bit Straight-Alpha Video (`.zxv1`, Separating CN/EU Default vs US FTO-Gated Builds)

Pixel format: `3840x2160` RGBA16 (`gbrap16le`, `8 B/px`, straight alpha). Every 120-frame run passed `diff=0` verification and preserved all **`526,625,052`** non-zero RGB pixels beneath `alpha == 0`.

> **Regional Build Boundary Disclosure (`ZX_US_SAFE_FTO`):** The proprietary `.zxv1` encoder supports two compile-time compliance profiles. The **CN/EU default profile (`ZX_US_SAFE_FTO=OFF`)** encodes `120f` CG straight-alpha at up to `10.08x` (`790.02 MB`) and decodes at **`251.44–291.96 fps`** (`15,911–18,475 MiB/s` at 16T). The **US FTO-gated profile (`ZX_US_SAFE_FTO=ON`)** disables 16-bit byte-row packing and falls back to vertical prediction: encoding is faster (`59.52–75.91 fps`), but 4-plane 16-bit decoding falls back off the 3-plane fast path to **`46.86–47.41 fps`** at 16T (`5.3x–6.2x` slower than CN/EU default). Both profiles are reported separately below and must never be conflated.

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Profile / Clip | Build Profile (`ZX_US_SAFE_FTO`) | Stored Size (Ratio) | 16T Disk Encode P50 (`fps` / `MiB/s`) | Peak RAM | Decode 16T P50 / P99 (`fps` / `MiB/s`) | Decode 1T (`fps`) |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: |
| 120f `camera` (`7,962.62 MB` raw) | **CN/EU Default (`OFF`)** | `1,054.51 MB` (`7.55x`) | `2,590.38 ms` (`46.33 fps` / `2,932`) | `128.76 MiB` | `477.26 / 485.44 ms` (**251.44 fps** / `15,911`) | `28.40 fps` |
| 120f `cg_alpha_fast` | **CN/EU Default (`OFF`)** | `867.89 MB` (`9.17x`) | `2,057.33 ms` (`58.33 fps` / `3,691`) | `129.09 MiB` | `419.16 / 426.09 ms` (**286.28 fps** / `18,116`) | `28.98 fps` |
| 120f `cg_alpha_compact` | **CN/EU Default (`OFF`)** | **790.02 MB** (**10.08x**) | `2,098.35 ms` (`57.19 fps` / `3,619`) | `131.21 MiB` | **411.02 / 424.58 ms** (**291.96 fps** / **18,475**) | **31.31 fps** |
| 120f `camera` | US FTO-Gated (`ON`) | `1,032.59 MB` (`7.71x`) | `1,700.67 ms` (`70.56 fps` / `4,465`) | `141.64 MiB` | `2,531.03 / 2,552.91 ms` (`47.41 fps` / `3,000`) | `3.37 fps` (30f) |
| 120f `cg_alpha_fast` | US FTO-Gated (`ON`) | `859.39 MB` (`9.27x`) | `1,580.79 ms` (`75.91 fps` / `4,804`) | `140.18 MiB` | `2,547.96 / 2,551.29 ms` (`47.10 fps` / `2,980`) | `3.38 fps` (30f) |
| 120f `cg_alpha_compact` | US FTO-Gated (`ON`) | `854.51 MB` (`9.32x`) | `2,016.27 ms` (`59.52 fps` / `3,766`) | `142.87 MiB` | `2,560.66 / 2,617.16 ms` (`46.86 fps` / `2,966`) | `3.35 fps` (30f) |
| 120f Public Master (`vi2_liquid_glass`) | Published bitstream | `1,059.93 MB` (`7.51x`) | — | — | `476.73 / 488.12 ms` (**251.71 fps** / `15,929`) | `29.68 fps` |
| 30f Standalone Clip (`camera`, `1,990.66 MB`) | CN/EU Default (`OFF`) | `261.74 MB` (`7.61x`) | — | — | `145.90 / 147.04 ms` (`205.62 fps` / `13,012`) | `28.92 fps` |
| 30f Standalone Clip (`camera`) | US FTO-Gated (`ON`) | `256.23 MB` (`7.77x`) | — | — | `669.70 / 759.89 ms` (`44.80 fps` / `2,835`) | `3.37 fps` |
| 30f Reference · FFmpeg `9.1` FFV1 v3 CLI* | External CLI (`-f null -`) | `226.55 MB` (`8.79x`) | — | — | `1,316.14 / 1,318.13 ms` (`22.79 fps` / `1,442`) | — |

*\*Cross-tool note: the Win11 FFmpeg `9.1` row includes CLI process spawn and MKV demux (`FFV1` is `13.4%` smaller than standalone 30f `ZXV1`). See Section 1 for zero-spawn in-memory `libavcodec` C API timings (`8.49x` tight / `8.17x` raw `AVFrame` at 16T).*

### 3.4 5-Layer 4K 16-Bit Display P3 (`.zxil`)

Dataset: `3840x2160 x 5 layers x 4 channels uint16` (`331.78 MB` raw, `496 B` Display P3 ICC profile, public whitelist modes only).

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Operation / Mode | Stored Size (Ratio) | 16T Encode P50 (`MiB/s`) | Decode 1T P50 (`MiB/s`) | Decode 16T P50 / P99 (`MiB/s`) |
| :--- | :--- | ---: | ---: | ---: |
| **Full 5-Layer Decode (Compact, no preview)** | **36.09 MB** (`9.19x`) | `279.67 ms` (`1,131`) | `193.91 ms` (`1,632`) | **28.99 ms** (**10,914**) |
| **Full 5-Layer Decode (Fast, no preview)** | **37.46 MB** (`8.86x`) | `132.91 ms` (`2,381`) | `189.55 ms` (`1,669`) | **28.11 ms** (**11,255**) |
| **Full 5-Layer Decode (Pro Sample w/ preview)** | `76.08 MB` | — | `194.07 ms` (`1,630`) | `29.22 ms` (`10,827`) |
| **`512x512` ROI · Layer 0 (dense, `2.00 MiB`)** | Same `36.09 MB` file | — | `1.476 / 1.501 ms` | **1.466 / 1.566 ms** |
| **`512x512` ROI · Layer 2 (sparse, `2.00 MiB`)** | Same `36.09 MB` file | — | `0.0349 / 0.0493 ms` | **0.0348 / 0.0513 ms** (`34.8 µs`) |

### 3.5 Camera Bayer RAW (`.zxraw`)

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Camera Sensor & Tier | Raw Sensor Size | Stored Size (Ratio vs Sensor) | 16T Encode P50 / P99 (`MiB/s`) | Decode 1T P50 / P99 (`MiB/s`) | Decode 16T P50 / P99 (`MiB/s`) |
| :--- | ---: | :--- | ---: | ---: | ---: |
| **Sigma fp L 61MP · Fast** | `120.99 MB` (`120,992,768 B`) | **72.17 MB** (`1.68x`) | `286.32 / 309.44 ms` (`403`) | `60.61 / 61.17 ms` (`1,904`) | **16.13 / 17.04 ms** (**7,153**) |
| **Sigma fp L 61MP · Compact** | `120.99 MB` (`120,992,768 B`) | **60.37 MB** (`2.00x`) | `613.65 / 617.64 ms` (`188`) | `1,105.44 / 1,110.83 ms` (`104`) | `92.44 / 92.99 ms` (`1,248`) |
| **Leica SL2 47MP · Fast** | `94.89 MB` (`94,887,936 B`) | **66.88 MB** (`1.42x`) | `252.42 / 258.56 ms` (`359`) | `51.62 / 53.71 ms` (`1,753`) | **12.82 / 13.00 ms** (**7,059**) |
| **Leica SL2 47MP · Compact** | `94.89 MB` (`94,887,936 B`) | **52.09 MB** (`1.82x`) | `505.51 / 515.99 ms` (`179`) | `938.30 / 941.22 ms` (`96`) | `78.22 / 78.82 ms` (`1,157`) |

### 3.6 Single-Layer Stills (`.zxi` vs `libjxl 0.13.0` & `R_ref` C99 Scalar — 47MP 16-Bit Regression Resolved)

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Image & Format | Raw Size | Stored Size (Ratio) | 16T Encode P50 (`MiB/s`) | Decode 1T P50 / P99 (`MiB/s`) | Decode 16T P50 / P99 (`MiB/s`) | Same-Host `R_ref` C99 1T & Notes |
| :--- | ---: | :--- | ---: | ---: | ---: | :--- |
| **10K Carina Nebula RGB8 · ZXI Fast** | `173.73 MB` | **50.02 MB** (`3.47x`) | `80.43 ms` (`2,060`) | `320.46 / 320.64 ms` (`517`) | **47.09 / 47.63 ms** (**3,518**) | `R_ref` 1T `1,484.99 ms` (`112 MiB/s`, `libzxdec` **`4.63x`** at 1T) |
| **10K Carina Nebula RGB8 · ZXI Compact** | `173.73 MB` | **48.77 MB** (`3.56x`) | `673.03 ms` (`246`) | `786.43 / 809.67 ms` (`211`) | `148.43 / 153.47 ms` (`1,116`) | — |
| 10K Carina Nebula · `libjxl 0.13.0` e1* | `173.73 MB` | `58.05 MB` (`2.99x`) | — | — | `98.82 / 102.28 ms` in-mem (`1,677`), CLI `247.36 ms` | ZXI Fast 16T is **`2.10x`** faster and `13.8%` smaller |
| 10K Carina Nebula · `libjxl 0.13.0` e7* | `173.73 MB` | **41.31 MB** (`4.21x`) | — | — | `417.77 / 435.79 ms` in-mem (`397`), CLI `553.90 ms` | ZXI Fast 16T is **`8.87x`** faster (`libjxl e7` is **`17.4%`** smaller) |
| **47MP Leica SL2 RGB16 · ZXI Fast** | `282.63 MB` | `199.42 MB` (`1.42x`) | `103.98 ms` (`2,592`) | **114.36 / 114.65 ms** (**2,357**) | **41.52 / 41.79 ms** (**6,491**, 4T `42.02 ms`) | **Regression resolved:** `R_ref` 1T `306.57 ms` (`879 MiB/s`, `libzxdec` **`2.68x`** faster at 1T) |
| **47MP Leica SL2 RGB16 · ZXI Compact** | `282.63 MB` | `186.93 MB` (`1.51x`) | `637.18 ms` (`423`) | `1,230.08 / 1,235.36 ms` (`219`) | `114.09 / 114.95 ms` (`2,363`) | `10.78x` 16T scaling |

*Resolution note:* Earlier `v2.1.0` recordings showed `libzxdec` 1T running at `0.64x` relative to `R_ref` C99 on `Leica_SL2_47MP_RGB16` Fast. In `v2.2.0` (Zstd `1.6.0`), eliminating intermediate staging lifts 1T to **`114.36 ms`** (`2.68x` faster than `R_ref`'s `306.57 ms`) and 16T to **`41.52 ms`** (**`6,491 MiB/s`**).

### 3.7 `v2.2.0` Streaming, ROI & Batch Anchor-Reuse Verification vs Post-`v2.1.1` Main Snapshot `c4bf3169` (WSL2 GCC `13.3.0`, `diff=0`)

- **`.zxv1` `1.06 GB` Callback Streaming Open + Frame 0 (4T isolated child process):**
  - Open latency P50: `345.269 ms` → **`0.0205 ms`** (**`16,842x`**), bytes read on open: `1,059,931,712 B` → **`4,112 B`** (`-99.9996%`).
  - Open + Frame 0 total P50: `360.52 ms` → **`16.49 ms`** (**`21.86x`**), total bytes read: `-99.19%` (`8,638,198 B`).
  - Process peak RSS (`VmHWM`) P50: `1,115.51 MiB` → **`117.52 MiB`** (**`-89.46%`**).
- **`.zxf` Multi-Plane Batch Shared-Anchor Reuse:**
  - 4K 14ch *Lone Monk* full 16T: `43.80 ms` → **`15.51 ms`** (**`2.82x`**), overlap 16T: `54.25 ms` → **`16.51 ms`** (**`3.29x`**), 1T: **`2.03x`**.
  - 4K 19ch Optics full 16T: `53.38 ms` → **`18.51 ms`** (**`2.88x`**), overlap 16T: `52.99 ms` → **`19.29 ms`** (**`2.75x`**), 1T: **`2.17x`**.
- **`.zxraw` Strip-Clipped ROI Decoding:**
  - `4048x3036` sensor: `roi64` `4T` `53.77` → **`4.44 ms`** (**`12.12x`**), `1T` `227.16` → **`8.34 ms`** (**`27.24x`**), `roi7x5` `4T` **`12.49x`**, `1T` **`54.73x`**, full-frame `1.00x` zero regression.
- **`.zxil` / `.zxi` Small-ROI Tightening & `.z3` Brick Deduplication:**
  - Small `.zxil` ROIs accelerate `6.48x–12.44x` at 16T (`ZXIL 7-layer 19x14 ROI` `2.45` → `0.38 ms`, `sample 7x8 ROI` `0.31` → `0.025 ms`), while `ZXIL 7-layer L3 full 16T` trades `-4.6%` (`83.33` vs `79.45 ms`, `+4.8%` faster at 1T).
  - Overlapping `.z3` batch ROIs cut callback invocations `-83.3%` (`48` → `8` reads) and callback bytes `-77.3%` to `-86.0%`, achieving **`4.49x`** on real `16x96^3` battery CT overlaps (`3.19` vs `14.34 ms`) and `3.07x–6.37x` at 1T. *(Tiny-payload note: on an extreme `7.3 KB` 8-box overlap fixture where 1T completes in `0.0083 ms`, forcing 4T incurs thread-dispatch overhead `0.339 ms` vs `0.193 ms`.)*

### 3.8 Public 4K Sample Pack vs Benchmark Dual-Track Accounting (`ZX-Codec-4K-Pro-Samples.zip`)

Two files inside the optional `1.43 GB` public sample pack (`ZX-Codec-4K-Pro-Samples.zip`) intentionally differ in file size from the standalone benchmark files in Section 3 while decoding bit-identically:

1. **`04_The_Lone_Monk_14ch.zxf`**: The member inside `ZX-Codec-4K-Pro-Samples.zip` is **`162.99 MB`** (`162,989,873 B`), encoded with anchor-free unified single-stream (`layout=1`) for maximum public-profile simplicity (matching the file used in Section 1 `repro_fair_cpp/`), compared with **`160.21 MB`** for the default anchored Compact benchmark file in Section 3.2. Decoded floating-point pixels are bit-identical.
2. **`03_Carina_5_Layers_P3.zxil`**: The member inside `ZX-Codec-4K-Pro-Samples.zip` is **`76.08 MB`** (`76,076,440 B`), consisting of **`36.08 MB`** (`36,083,468 B`) of 5-layer payload, **`39.99 MB`** (`39,986,410 B`) of full-resolution 16-bit Composite preview page plus 4-level pyramid for instant viewer browsing, and `6,562 B` of container directory and metadata. By contrast, **`36.09 MB`** (`36,089,045 B`) in Section 3.4 is the standalone 5-layer benchmark file without an embedded Composite preview page.

---

<a id="storage-tiers"></a>

## 4. Extended Historical Workloads (`v2.0.0 / v2.0.1` Reference Archive)

The tables in Section 4 preserve prior `v2.0.0 / v2.0.1` multi-tier physical storage, cloud NVIDIA A100 GPU DataLoader, and 19-camera Bayer DNG suites recorded before the `v2.1.0` `libzxdec` standalone split. They are retained separately for architectural reference and are not mixed with the `v2.2.0` 16T cleanroom numbers above.

### 4.1 Cold reads on four drives (`v2.0.0`, Win32 `FILE_FLAG_NO_BUFFERING`)

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. Disk rates use bytes transferred divided by 1,048,576 and by elapsed seconds.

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

### 4.3 19-Camera Multi-Brand Bayer DNG Suite (`v2.0.0 / v2.0.1`)

Suite: 19 camera DNGs (`832.32 MB` original DNGs / `1,247.3 MiB` raw sensor across Canon, Leica, Hasselblad, Pentax, Ricoh, Sigma, and Blackmagic, 5 uncompressed + 14 pre-compressed source DNGs):

1 MB = 10^6 B. 1 MiB/s = 2^20 B/s. For throughput, divide the uncompressed byte count by 1,048,576 and by elapsed seconds.

| Format / Mode | Stored Size (MB) | Saved vs Orig DNG | Notes |
| :--- | ---: | ---: | :--- |
| Original DNG Baseline | `832.32` | `0.0%` | 5 uncompressed + 14 pre-compressed DNGs |
| **ZXRAW Compact Auto (`v2.0.1`)** | **474.03** | **43.0%** | `19/19` bit-exact sensor pixels, `5/19` uncompressed DNG SHA-256 exact (encode `7,981.0 ms`, decode `2,009.2 ms`) |
| **ZXRAW Fast Auto (`v2.0.1`)** | **672.91** | **19.15%** | `19/19` bit-exact sensor pixels, `5/19` uncompressed DNG SHA-256 exact (encode `3,866.5 ms`, decode `1,478.6 ms`, Python `read_raw` `318.9 ms` / `3,911.5 MiB/s`) |
| libjxl e7 (4-plane / 1-plane sensor, in-memory) | `477.58` / `571.75` | `42.6%` / `31.3%` | Sensor pixels only (no DNG tags), encode `33.8 s` / `18.6 s` |
| TIFF Zstd Sensor (warm disk) | `795.77` | `4.4%` | Sensor pixels only (no DNG tags) |

---

## 5. Fuzzing Accounting (By Target) and High-Load Stability Verification

The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. Of 24,080,075,808 C99 executions, 23,563,312,749 were header or framing probes. The other 516,763,059 covered full-image, region and callback tests. Only the full-image group targeted a complete image (110,796,143 executions).

See the [C99 counts](c99-fuzz-summary.md) and [six-format results](libzxdec-fuzz-summary.md). Zero recorded crashes describes these runs only. Historical results are separate from CI job counts.

| Verification Target | License / Scope | Campaigns & Breakdown | Total Executions | Observed Crashes |
| :--- | :--- | :--- | ---: | :---: |
| **Historical public `libzxdec` 6-format SIMD run (`libzxdec/`)** | Apache-2.0 | Public WSL2 Clang-18 `ASan + UBSan + LSan` `libFuzzer` across all 6 formats (`zxi`, `zxf`, `zxraw`, `zxil`, `zxv1`, `zxv3d`), edge coverage `2,698 -> 5,137` (`+90.4%`), `5,419` minimized inputs (not distributed) ([`libzxdec-fuzz-summary.md`](libzxdec-fuzz-summary.md)) | **287.05 million** (`287,053,606`) | **0** |
| **Public ZXI C99 Reference Decoder (`reference/zxi_c99`)** | Apache-2.0 | Audited Windows MSVC ASan + WSL2 Clang ASan/UBSan/LSan + extended same-source MSVC ASan (`516.8M` deep full/ROI/Zstd decodes + `23.56B` header probes, 97.85% of executions) | **24.08 billion** (`24,080,075,808`) | **0** |
| **Proprietary 5-Engine SIMD Decoders** | Proprietary (internal record, not externally reproducible) | Offline WSL2 Clang 18 ASan/UBSan/LSan across ZXI/ZXIL, ZXF, ZXV3D, ZXRAW, ZXV1 + `3,120 / 3,120` malformed corpus replays | **36.71 million** (`36,713,565`) + `3,120` replays | **0** |
| **Standalone `libzxdec` C11 ABI Gate** | Apache-2.0 | Full CTest conformance across all 6 formats (including signed `int16 0x101`), scalar fallback parity, malformed/rejected non-public profile negative tests, and 50-cycle Windows dynamic load/unload checks | Continuous CTest pass | **0** |

### 5.1 High-Load Contention & Desktop Interactive Reference (`v2.0.0` Stress Probes)

| Stress Conditions (Ryzen 9 9950X3D, Win11) | Workload | Loaded Result | Gate Outcome |
| :--- | :--- | :--- | :--- |
| 22 background CPU workers (`88.0%` CPU P50) | 3.01 GB CT `96^3 x 32` ROI (`ZXV3D B48` vs `Zarr 3 LZ4 / Zstd`) | **`697.9 p/s`** (`78.4%` of `890.27 p/s` idle ref) vs `113.7` / `115.8 p/s` (`47.4%–50.0%`) | `0` faults |
| 12 CPU workers + `10 GiB` RAM + disk read | 3.01 GB CT streaming encode (`B48`) & 47MP RAW `read_raw` | CT peak **`28.95 MiB`** (`~1%` of volume), RAW `read_raw` P99 **`143.3 ms`** | `0 OOM`, bit-exact |
| 16+ background CPU workers (`54%–82.5%` CPU) | `ZXPlayer` 2 clips x `60.2 s` (`1,446` `WM_NULL` probes) & `ZXViewer` 3D 60x scroll | Player Hover/Seek P99 `0.62 / 1.37 ms`, Viewer 3D P99 **`1.13 ms`** | **`0 / 1,446`** over `33.33 ms`, `0` UI stalls |
