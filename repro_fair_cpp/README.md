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

## 3. Verified Reference Results (WSL2 Ubuntu 24.04, Ryzen 9 9950X3D)

Environment: AMD Ryzen 9 9950X3D (16C/32T), Linux `6.18.58.1-microsoft-standard-WSL2`, GCC `13.3.0`, `libzxdec 2.1.0` (`simd_caps=0x3f`), `OpenEXR 3.1.5`, `FFmpeg Lavc60.31.102`. All raw JSON records are archived under [`results/`](results/). Every dataset passed per-round FIPS 180-4 SHA-256 bit-exact parity (`BIT-EXACT OK`).

### 3.1 Native C++ OpenEXR 3.1.5 vs `libzxdec 2.1.0` ZXF

| Dataset (Raw Size) | Threads | Codec | Stored Size (Ratio) | Prealloc Reuse P50 / P99 (MiB/s) | Fresh Open+Alloc P50 | `libzxdec` Speedup (Reuse / Fresh) |
| :--- |---:|---|---:|---:|---:|---:|
| **4K 14ch *The Lone Monk*** (`315.19 MB`, `9xFP16 + 5xFP32`) | 1T | **`libzxdec` ZXF** | **162.99 MB** (`1.93x`) | **157.14** / `159.61 ms` (`1,913`) | **245.06 ms** | `1.00x` / `1.00x` |
| 4K 14ch *The Lone Monk* | 1T | OpenEXR 3.1.5 ZIP | `206.69 MB` (`1.52x`) | `884.86` / `893.96 ms` (`340`) | `973.65 ms` | **`5.63x`** / `3.97x` |
| 4K 14ch *The Lone Monk* | 1T | OpenEXR 3.1.5 PIZ | `202.45 MB` (`1.56x`) | `900.76` / `908.52 ms` (`334`) | `1,000.62 ms` | **`5.73x`** / `4.08x` |
| **4K 14ch *The Lone Monk*** (`315.19 MB`) | 16T | **`libzxdec` ZXF** | **162.99 MB** (`1.93x`) | **15.47** / `15.99 ms` (**`19,432`**) | **104.41 ms** | `1.00x` / `1.00x` |
| 4K 14ch *The Lone Monk* | 16T | OpenEXR 3.1.5 ZIP | `206.69 MB` (`1.52x`) | `71.95` / `76.50 ms` (`4,178`) | `173.08 ms` | **`4.65x`** / `1.66x` |
| 4K 14ch *The Lone Monk* | 16T | OpenEXR 3.1.5 PIZ | `202.45 MB` (`1.56x`) | `89.30` / `96.01 ms` (`3,366`) | `200.21 ms` | **`5.77x`** / `1.92x` |
| Repo Fixture `sample.zxf` (`96x64 5ch`, `73.7 KB`) | 1T | **`libzxdec` ZXF** vs ZIP / PIZ | `2.3 KB` vs `6.9` / `12.1 KB` | **`0.013`** vs `0.222` / `0.090 ms` | **`0.026`** vs `0.229` / `0.276 ms` | **`17.62x`** ZIP / **`7.15x`** PIZ |
| Repo Fixture `sample.zxf` (`96x64 5ch`, `73.7 KB`) | 16T | `libzxdec` ZXF vs ZIP / PIZ | `2.3 KB` vs `6.9` / `12.1 KB` | `0.111` vs **`0.060`** / **`0.086 ms`** | **`0.104`** vs `0.137` / `0.332 ms` | `0.54x` ZIP / `0.77x` PIZ (pool overhead > 73 KB work) |

*Key finding:* Under strict symmetric preallocated buffer reuse on 4K 14-channel production HDR, `libzxdec` achieves **`4.65x` vs native C++ OpenEXR ZIP** and **`5.77x` vs PIZ** at 16T (`19,432` vs `4,178` / `3,366 MiB/s`). Under symmetric fresh allocation (both including handle open, buffer allocation, decode, and handle close/destructor inside the timed window), first-touch OS page faults over `315 MB` add `~89–111 ms` to both codecs (`104.41` vs `173.08` / `200.21 ms`, yielding `1.66x` / `1.92x`), confirming why preallocated reuse and fresh allocation must always be reported separately. *(Version size note: WSL2 OpenEXR `3.1.5` ZIP writes `206.69 MB` here, whereas Windows OpenEXR `3.5.5` ZIP in `docs/benchmarks.md` Section 3.2 writes `203.83 MB` due to OpenEXR/deflate library version differences, decoding bit-identically.)*

### 3.2 Native C FFmpeg `libavcodec 60.31.102` vs `libzxdec 2.1.0` ZXV1

| Clip (Raw Size) | Threads | Codec | File Size | Mem Packet Reuse P50 / P99 | FPS (MiB/s) | `libzxdec` Speedup |
| :--- |---:|---|---:|---:|---:|---:|
| **4K 16-bit Straight-Alpha 30f** (`3840x2160 gbrap16le`, `1,990.66 MB`) | 1T | **`libzxdec` ZXV1** | *30f slice of 120f master* | **875.47** / `883.41 ms` | **34.27 fps** (`2,169`) | `1.00x` |
| 4K 16-bit Straight-Alpha 30f | 1T | FFmpeg FFV1 (tight / raw `AVFrame`) | `226.55 MB` (`8.79x`) | `12,553.28` / `12,533.62 ms` | `2.39 fps` (`151`) | **`14.34x`** / **`14.32x`** |
| **4K 16-bit Straight-Alpha 30f** (`1,990.66 MB`) | 16T | **`libzxdec` ZXV1** | *30f slice of 120f master* | **137.70** / `142.89 ms` | **217.86 fps** (**`13,787`**) | `1.00x` |
| 4K 16-bit Straight-Alpha 30f | 16T | FFmpeg FFV1 (tight / raw `AVFrame`) | `226.55 MB` (`8.79x`) | `1,046.44` / `1,032.35 ms` | `28.67` / `29.06 fps` (`1,814`) | **`7.60x`** / **`7.50x`** |
| 1080p 10-bit 4:4:4 Robotics 60f (`yuv444p10le`, `746.50 MB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `106.74` vs **`83.32 MB`** | `694.53` vs **`443.95`** / **`443.49 ms`** | `86.39` vs **`135.15 fps`** | **`0.64x`** (FFV1 faster & 21.9% smaller) |
| 1080p 8-bit 4:2:0 Dashcam 180f (`yuv420p`, `559.87 MB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | `174.09` vs **`140.27 MB`** | `829.51` vs **`688.81`** / **`697.90 ms`** | `217.00` vs **`261.32 fps`** | **`0.83x`** (FFV1 faster & 19.4% smaller) |
| Repo Fixture `sample.zxv1` (`96x64 gbrap 3f`, `73.7 KB`) | 16T | `libzxdec` ZXV1 vs **FFV1** (tight / raw) | **`13.6 KB`** vs `37.9 KB` | `0.666` vs **`0.536`** / **`0.515 ms`** | `4,502` vs `5,601 fps` | `0.80x` / `0.77x` (tiny 3-frame fixture) |

*Key finding (workload specialization disclosed plainly):*
- On **4K 16-bit straight-alpha VFX/compositing masters (`gbrap16le`)**, removing all FFmpeg CLI spawn and MKV demux overhead still leaves `libzxdec` **`7.60x` faster at 16T (`7.50x` even against zero-copy raw `AVFrame` receive)** and **`14.34x` faster at 1T**. *(Note: This in-memory speed run times the first 30 frames of the 120-frame ZXV1 master, so `ratio` is marked `null` / non-comparable in the JSON. Standalone 30-frame file sizes are compared on identical frame counts in `docs/benchmarks.md` Section 3.3, where Windows FFmpeg `9.1` FFV1 v3 is `228.62 MB` vs ZXV1 `261.74 MB`, making FFV1 `12.7%` smaller. The `226.55 MB` FFV1 MKV above was encoded and muxed by WSL2 Ubuntu 24.04 `libavcodec 60.31.102` from the same bit-exact 30-frame raw stream, accounting for the `2.07 MB` encoder/muxer version delta.)*
- On **standard 8-bit/10-bit live-action YUV clips (`yuv420p` and `yuv444p10le`)**, native in-memory `libavcodec` FFV1 beats `libzxdec` in both file size (`19%–22%` smaller) and 16T decode speed (`1.20x–1.56x` faster). Use `ZXV1` where 16-bit RGBA/straight-alpha throughput or random-access editing dominates, and use `FFV1` for standard 8/10-bit YUV archival. *(Per-round FIPS 180-4 SHA-256 verification covers every tight-output decode path, whereas the zero-copy raw `AVFrame` lower-bound control omits per-round planar copy and hashing by design.)*
