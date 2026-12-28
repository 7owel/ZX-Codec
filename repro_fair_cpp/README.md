# Symmetric Pure C++ Fair Benchmark Suite (`repro_fair_cpp`)

Apache-2.0 · Zero Proprietary Dependencies

This standalone CMake suite addresses cross-language and process-spawn timing asymmetry by benchmarking **Apache-2.0 `libzxdec`** head-to-head against native C++ **OpenEXR** (`Imf::InputFile` + global thread pool) and native C **FFmpeg `libavcodec`** (`avcodec_send_packet` / `avcodec_receive_frame`) inside the same C++20 process, under identical memory/buffer boundaries, identical thread counts, and per-round FIPS 180-4 SHA-256 bit-exact parity checks.

## 1. Symmetry Guarantees

### 1.1 OpenEXR C++ vs `libzxdec` ZXF (`bench_exr_vs_zxf`)

- **Identical memory input boundary**: Both codecs read from preloaded RAM buffers (`MemoryIStream` implementing `Imf::IStream::readMemoryMapped()` vs `zxdec_open_memory()`), eliminating disk I/O variance.
- **Identical thread budget**: `Imf::setGlobalThreadCount(threads)` and `Imf::InputFile(stream, threads)` match `zxdec_hdr_read_channels(..., threads)`.
- **Identical planar output buffer**: Both decode directly into identical contiguous channel-planar buffers (OpenEXR `Imf::FrameBuffer` slices point directly to the same per-channel byte offsets, zero intermediate conversion).
- **Two explicit timing boundaries reported side by side**:
  1. **`mem_prealloc_reuse`** (warm core decode): handle opened once, output buffer preallocated and warmed up, measuring P50 and P99 over `iters` rounds plus first-touch `cold_ms`.
  2. **`mem_fresh_open_alloc`** (cold open + fresh allocation): fresh memory handle open + fresh `std::vector<uint8_t>` allocation (including OS first-touch page faults) + decode + close on every round.
- **Bit-exact gate**: Every round computes standard FIPS 180-4 SHA-256 outside the timer and fails immediately if `sha256(OpenEXR) != sha256(libzxdec)`.

### 1.2 FFmpeg `libavcodec` C API vs `libzxdec` ZXV1 (`bench_ffv1_vs_zxv1`)

- **Zero CLI spawn and zero demux noise**: All FFV1 `AVPacket` payloads are demuxed via `libavformat` and preloaded into RAM before timing starts. `ZXV1` is preloaded via `zxdec_open_memory()`.
- **Identical thread budget**: `AVCodecContext::thread_count = threads` with `FF_THREAD_FRAME | FF_THREAD_SLICE` vs `zxdec_video_batch_create(threads)` (or 1T frame loop).
- **Two FFmpeg C API timing tiers reported side by side**:
  1. **`mem_packet_reuse_tight_copy`**: Decodes all preloaded `AVPacket`s into a preallocated tight planar output buffer matching `libzxdec` byte-for-byte, verified with FIPS 180-4 SHA-256 on every round.
  2. **`mem_packet_reuse_raw_avframe`**: Pure `avcodec_send_packet` + `avcodec_receive_frame` loop with **zero planar copy** out of `AVFrame`, giving FFmpeg the fastest possible lower bound.
- **Bit-exact gate**: Hard fails if `sha256(FFmpeg_tight) != sha256(libzxdec)` (verifying every plane including hidden RGB beneath `alpha == 0`).

## 2. Build & Reproduce (Linux / WSL2 / macOS)

### Prerequisites (Ubuntu / Debian)

```bash
sudo apt-get update
sudo apt-get install -y cmake g++ pkg-config libopenexr-dev libavcodec-dev libavformat-dev libavutil-dev
```

### Build Against Standalone Apache-2.0 `libzxdec`

```bash
cmake -S repro_fair_cpp -B /tmp/zx_fair_cpp_build \
      -DCMAKE_BUILD_TYPE=Release \
      -DZXDEC_SOURCE_DIR=/path/to/ZX-Codec-Public/libzxdec
cmake --build /tmp/zx_fair_cpp_build --parallel $(nproc)
```

### Reproduce With Zero Proprietary Tools

Both executables include built-in open-source exporters (`--export-exr-from-zxf` and `--export-raw-from-zxv1`) so any third party can derive bit-exact OpenEXR ZIP/PIZ and FFV1 MKV baselines directly from public `.zxf` and `.zxv1` files:

```bash
export LD_LIBRARY_PATH="/tmp/zx_fair_cpp_build/libzxdec_build:${LD_LIBRARY_PATH:-}"

# 1. HDR: Derive bit-exact ZIP and PIZ OpenEXR from a public .zxf and run symmetric 16T bench
/tmp/zx_fair_cpp_build/bench_exr_vs_zxf --export-exr-from-zxf 04_The_Lone_Monk_14ch.zxf /tmp/monk_zip.exr --compression zip --threads 16
/tmp/zx_fair_cpp_build/bench_exr_vs_zxf --export-exr-from-zxf 04_The_Lone_Monk_14ch.zxf /tmp/monk_piz.exr --compression piz --threads 16
/tmp/zx_fair_cpp_build/bench_exr_vs_zxf \
  --zxf 04_The_Lone_Monk_14ch.zxf \
  --exr ZIP=/tmp/monk_zip.exr \
  --exr PIZ=/tmp/monk_piz.exr \
  --threads 16 --warmup 2 --iters 15 --out-json /tmp/hdr_fair_16T.json

# 2. Video: Derive bit-exact FFV1 v3 MKV from a public .zxv1 and run symmetric 16T bench
/tmp/zx_fair_cpp_build/bench_ffv1_vs_zxv1 --export-raw-from-zxv1 sample.zxv1 /tmp/sample.raw --threads 4
ffmpeg -y -f rawvideo -pixel_format gbrap -video_size 96x64 -framerate 24 -i /tmp/sample.raw \
       -c:v ffv1 -level 3 -g 1 -slices 4 /tmp/sample_ffv1.mkv
/tmp/zx_fair_cpp_build/bench_ffv1_vs_zxv1 \
  --zxv1 sample.zxv1 --ffv1 /tmp/sample_ffv1.mkv \
  --threads 16 --warmup 2 --iters 21 --out-json /tmp/video_fair_16T.json
```

## 3. Verified Reference Results (`v2.2.0` + `Zstd 1.6.0`, WSL2 Ubuntu 24.04, Ryzen 9 9950X3D)

Environment: Idle AMD Ryzen 9 9950X3D (16C/32T), Linux `6.18.58.1-microsoft-standard-WSL2` (local ext4 staging), GCC `13.3.0` (`-O3`), **`libzxdec 2.2.0`** (`C11 ABI 1`, `simd_caps=0x3f`, vendored **`Zstd 1.6.0`**), `OpenEXR 3.1.5`, `FFmpeg Lavc60.31.102`. All 12 raw JSON records are archived under [`results/`](results/). Every dataset passed per-round FIPS 180-4 SHA-256 bit-exact parity (`BIT-EXACT OK`).

### 3.1 Native C++ OpenEXR 3.1.5 vs `libzxdec 2.2.0` ZXF

| Dataset (Raw Size) | Threads | Codec | Stored Size (Ratio) | Prealloc Reuse P50 / P99 (MiB/s) | Fresh Open+Alloc P50 | `libzxdec` Speedup (Reuse / Fresh) |
| :--- |---:|---|---:|---:|---:|---:|
| **4K 14ch *The Lone Monk*** (`315.19 MB`, `9xFP16 + 5xFP32`) | 1T | **`libzxdec` ZXF** | **162.99 MB** (`1.93x`) | **130.24** / `132.37 ms` (`2,308`) | **218.13 ms** | `1.00x` / `1.00x` |
| 4K 14ch *The Lone Monk* | 1T | OpenEXR 3.1.5 ZIP | `206.69 MB` (`1.52x`) | `880.18` / `891.12 ms` (`342`) | `974.53 ms` | **`6.76x`** / `4.47x` |
| 4K 14ch *The Lone Monk* | 1T | OpenEXR 3.1.5 PIZ | `202.45 MB` (`1.56x`) | `901.46` / `913.96 ms` (`333`) | `994.09 ms` | **`6.92x`** / `4.56x` |
| **4K 14ch *The Lone Monk*** (`315.19 MB`) | 16T | **`libzxdec` ZXF** | **162.99 MB** (`1.93x`) | **14.07** / `15.07 ms` (**`21,363`**) | **100.37 ms** | `1.00x` / `1.00x` |
| 4K 14ch *The Lone Monk* | 16T | OpenEXR 3.1.5 ZIP | `206.69 MB` (`1.52x`) | `70.89` / `75.41 ms` (`4,240`) | `174.48 ms` | **`5.04x`** / `1.74x` |
| 4K 14ch *The Lone Monk* | 16T | OpenEXR 3.1.5 PIZ | `202.45 MB` (`1.56x`) | `82.92` / `94.41 ms` (`3,625`) | `201.58 ms` | **`5.89x`** / `2.01x` |
| Repo Fixture `sample.zxf` (`96x64 5ch`, `73.7 KB`) | 1T | **`libzxdec` ZXF** vs ZIP / PIZ | `2.3 KB` vs `6.9` / `12.1 KB` | **`0.019`** vs `0.217` / `0.085 ms` | **`0.031`** vs `0.227` / `0.279 ms` | **`11.55x`** ZIP / **`4.52x`** PIZ |
| Repo Fixture `sample.zxf` (`96x64 5ch`, `73.7 KB`) | 16T | `libzxdec` ZXF vs ZIP / PIZ | `2.3 KB` vs `6.9` / `12.1 KB` | `0.116` vs **`0.059`** / **`0.083 ms`** | **`0.110`** vs `0.134` / `0.284 ms` | `0.51x` ZIP / `0.72x` PIZ (pool overhead > 73 KB work) |

*Key finding:* Under strict symmetric preallocated buffer reuse on 4K 14-channel production HDR, `libzxdec 2.2.0` (`Zstd 1.6.0`) achieves **`5.04x` vs native C++ OpenEXR ZIP** and **`5.89x` vs PIZ** at 16T (`21,363` vs `4,240` / `3,625 MiB/s`). Under symmetric fresh allocation (both including handle open, buffer allocation, decode, and handle close/destructor inside the timed window), first-touch OS page faults over `315 MB` add `~86–119 ms` to both codecs (`100.37` vs `174.48` / `201.58 ms`, yielding `1.74x` / `2.01x`), confirming why preallocated reuse and fresh allocation must always be reported separately.

### 3.2 Native C FFmpeg `libavcodec 60.31.102` vs `libzxdec 2.2.0` ZXV1

| Clip (Raw Size) | Threads | Codec | File Size | Mem Packet Reuse P50 / P99 | FPS (MiB/s) | `libzxdec` Speedup |
| :--- |---:|---|---:|---:|---:|---:|
| **4K 16-bit Straight-Alpha 30f** (`3840x2160 gbrap16le`, `1,990.66 MB`) | 1T | **`libzxdec` ZXV1** | *30f slice of 120f master* | **755.14** / `757.16 ms` | **39.73 fps** (`2,514`) | `1.00x` |
| 4K 16-bit Straight-Alpha 30f | 1T | FFmpeg FFV1 (tight / raw `AVFrame`) | `226.55 MB` (`8.79x`) | `12,438.52` / `12,298.35 ms` | `2.41` / `2.44 fps` (`153`) | **`16.47x`** / **`16.29x`** |
| **4K 16-bit Straight-Alpha 30f** (`1,990.66 MB`) | 16T | **`libzxdec` ZXV1** | *30f slice of 120f master* | **128.98** / `133.88 ms` | **232.60 fps** (**`14,719`**) | `1.00x` |
| 4K 16-bit Straight-Alpha 30f | 16T | FFmpeg FFV1 (tight / raw `AVFrame`) | `226.55 MB` (`8.79x`) | `1,094.62` / `1,053.29 ms` | `27.41` / `28.48 fps` (`1,734`) | **`8.49x`** / **`8.17x`** |
| 1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `106.74` vs **`83.32 MB`** | `666.10` vs **`424.12`** / **`430.18 ms`** | `90.08` vs **`141.47 fps`** | **`0.64x`** (FFV1 faster & 21.9% smaller) |
| 1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`) | 1T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `106.74` vs **`83.32 MB`** | `9,423.18` vs **`4,728.76`** / **`4,701.56 ms`** | `6.37` vs **`12.69 fps`** | **`0.50x`** (FFV1 faster & 21.9% smaller) |
| 1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `174.09` vs **`140.27 MB`** | `797.86` vs **`658.70`** / **`665.66 ms`** | `225.60` vs **`273.26 fps`** | **`0.83x`** (FFV1 faster & 19.4% smaller) |
| 1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`) | 1T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `174.09` vs **`140.27 MB`** | `11,591.10` vs **`8,620.62`** / **`8,593.83 ms`** | `15.53` vs **`20.88 fps`** | **`0.74x`** (FFV1 faster & 19.4% smaller) |
| Repo Fixture `sample.zxv1` (`96x64 gbrap 3f`, `73.7 KB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | **`13.6 KB`** vs `37.9 KB` | `0.696` vs **`0.508`** / **`0.475 ms`** | `4,312` vs `5,901 fps` | `0.73x` / `0.68x` (tiny 3-frame fixture) |
| Repo Fixture `sample.zxv1` (`96x64 gbrap 3f`, `73.7 KB`) | 1T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | **`13.6 KB`** vs `37.9 KB` | `1.544` vs **`1.039`** / **`1.027 ms`** | `1,943` vs `2,888 fps` | `0.67x` / `0.67x` (tiny 3-frame fixture) |

*Key finding (workload specialization disclosed plainly):*
- On **4K 16-bit straight-alpha VFX/compositing masters (`gbrap16le`)**, removing all FFmpeg CLI spawn and MKV demux overhead still leaves `libzxdec 2.2.0` **`8.49x` faster at 16T (`8.17x` even against zero-copy raw `AVFrame` receive)** and **`16.47x` faster at 1T**. *(Note: This in-memory speed run times the first 30 frames of the `1,059.93 MB` 120-frame ZXV1 master, so `ratio` is marked `null` in the JSON. Standalone 30-frame file sizes are compared on identical frame counts in `docs/benchmarks.md` Section 3.3, where `FFV1` v3 is `226.55 MB` vs `ZXV1` `261.74 MB`, making `FFV1` `13.4%` smaller.)*
- On **standard 8-bit/10-bit live-action YUV clips (`yuv420p` and `yuv444p10le`)**, native in-memory `libavcodec` FFV1 beats `libzxdec` in both file size (`19.4%–21.9%` smaller) and 16T decode speed (`1.21x–1.57x` faster). Use `ZXV1` where 16-bit RGBA/straight-alpha throughput or random-access editing dominates, and use `FFV1` for standard 8/10-bit YUV archival. *(Per-round FIPS 180-4 SHA-256 verification covers every tight-output decode path, whereas the zero-copy raw `AVFrame` lower-bound control omits per-round planar copy and hashing by design.)*
