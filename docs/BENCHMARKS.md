# ZX-Codec v0.7.0 Full Benchmarks

[English Home](../README.md) · [Simplified Chinese](BENCHMARKS.zh-CN.md) · [Verification Guide](TESTING.md) · [v0.7.0 Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0)

Testbed: Windows 11 x64 (AMD Ryzen 9 9950X3D, 16C/32T, NVIDIA GeForce RTX 5080, driver 621.24) and an Android 17 smartphone (Snapdragon `arm64-v8a`). All formal runs executed serially on idle hardware; pixel fidelity, complete file size, and wait time are reported separately.

---

## 1. Creator Host Plug-ins & Windows GPU Desktop Suite (`v0.7.0`)

<p align="center">
  <img src="../assets/v070-creator-suite.en.png" alt="ZX-Codec v0.7.0 Creator Host Plug-ins and Windows GPU Suite Overview" width="920" />
</p>

### 1.1 Adobe Photoshop 2026 (`27.4.0` · `ZXI.8bi 0.5.2`) & Layered `ZXIL`

<p align="center">
  <img src="../assets/photoshop-motion.en.webp" alt="Adobe Photoshop 2026 201.3 MP Lossless Save Race" width="880" />
</p>

- **201.3 MP Flat Photo Save & Reopen Inside Photoshop 27.4.0 (`12288 × 16384` RGB 8-bit Display P3, Full 632 B ICC Preserved, Same Session)**:

| Format | Photoshop Save | Photoshop Reopen | Exact Bytes | Size (MB) | Comparison |
| :--- | ---: | ---: | ---: | ---: | :--- |
| **ZXI Fast (0.5.2)** | **1.41 s** | **0.88 s** | 101,551,823 B | **101.55 MB** | -43.4% vs PNG |
| **ZXI Compact (0.5.2)** | **1.59 s** | **0.85 s** | 101,530,322 B | **101.53 MB** | -43.4% vs PNG / -46.6% vs TIFF ZIP |
| Built-in PNG (with ICC) | 13.91 s | 1.70 s | 179,442,863 B | 179.44 MB | Host baseline |
| Built-in TIFF ZIP | 41.26 s | 1.87 s | 190,122,068 B | 190.12 MB | Host baseline |

- **Layered & Flat `FP32` Host Verification**: `ZXI.8bi 0.5.2` passes fresh-process reopen checks in `Photoshop 27.4.0` across 8/16-bit two-level nested layer groups, lock flags, hidden-layer visibility/offsets, all 23 standard blend modes, and flat `32-bit` float `ZXF2` (matching all `FP32` words and 628 B ICC byte-for-byte).
- **Six Multi-Layer Workfiles (Formal CPU-Exclusive 3-Run Medians: `ZXIL Fast / Compact / High / Tight PSD or PSB ZIP`)**:

| Layered Project | Save Time (s) | Full Reopen (ms) | Center 1024² ROI (ms) | Complete Size (MB) |
| :--- | ---: | ---: | ---: | ---: |
| Photography U8 | **0.045** / 0.223 / **0.054** / 0.254 | **5.3** / 10.6 / 15.0 / 48.3 | **1.63** / 3.70 / 4.32 / 30.22 | 9.94 / 8.93 / **6.68** / 8.67 |
| Photography U16 | **0.073** / 0.283 / **0.275** / 0.447 | **9.4** / 15.7 / 23.7 / 96.6 | **2.35** / 3.57 / 8.39 / 63.97 | 33.41 / 30.74 / **20.89** / 27.42 |
| 4K Composite U8 | **0.173** / 0.368 / 0.332 / 0.188 | **29.3** / 36.4 / 113.6 / 202.7 | **1.80** / 4.03 / 9.73 / 59.02 | 3.86 / 2.54 / **1.62** / 1.67 |
| 4K Composite U16 | **0.275** / 0.652 / 0.787 / 0.635 | **55.4** / 59.0 / 81.1 / 329.9 | **3.35** / 3.42 / 9.00 / 96.57 | 8.64 / 6.70 / **5.10** / 5.13 |
| 8K Composite U8 | 0.644 / 1.247 / 0.842 / **0.643** | **105.5** / 137.7 / 364.1 / 670.8 | **1.64** / 3.71 / 5.62 / 214.24 | 9.82 / 6.26 / **4.24** / 5.10 |
| 8K Composite U16 | **1.259** / 2.697 / 2.764 / 2.221 | **193.5** / 210.2 / 344.1 / 1,330.8 | **3.49** / 3.51 / 10.06 / 388.47 | 25.12 / 19.62 / **11.26** / 15.52 |

### 1.2 DaVinci Resolve Studio `21.2` (`ZXV1.dvcp 0.5.4`) Export & File Sizes

- **Plug-in SDK 21.2.1.7 Multicore Single-Pass Export (`3840 × 2160` · 30 fps · 120 Frames, Byte-Identical Output vs `0.5.3`)**:

| Export Profile | Prior `0.5.3` Median | `0.5.4` Median | `0.5.4` Range | Complete File Size | Speedup |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **ZXV1 Edit 4:2:2 (10-bit)** | 8.017 s | **0.992 s** | 0.986–0.998 s | 407,803,796 B (407.80 MB) | **8.08×** |
| **ZXV1 Grade 4:4:4 (10-bit)** | 8.620 s | **1.855 s** | 1.724–1.986 s | 539,743,877 B (539.74 MB) | **4.65×** |
| **ZXV1 16-bit Straight Alpha (Lossless)** | 8.114 s | **2.397 s** | 2.391–2.402 s | 424,859,392 B (424.86 MB) | **3.39×** |

The current timing and file-size table is from the SDK harness. A same-cut Resolve Deliver comparison for plug-in 0.5.4 is pending.

### 1.3 Blender `5.2.3 LTS` (`ZXF2 0.5.3`) Multichannel Float Passes

- **pyzx Selective `FP32` Depth `Z` Read on a 4K 11-Channel Mixed `FP16/FP32/UINT32` Plate (Fresh Process, 1 Warmup + 7 Runs)**:

| Format | Exact Bytes | Size (MB) | Depth `Z` Read (P50 / P95 ms) | Relative Speed |
| :--- | ---: | ---: | ---: | ---: |
| **ZXF2 0.5.3** | **41,109,683 B** | **41.11 MB** | **4.14 / 4.52 ms** | **10.5× faster vs EXR ZIP** |
| OpenEXR ZIP | 58,996,988 B | 59.00 MB | 43.49 / 43.69 ms | 1.00× |
| OpenEXR Zstd | 51,662,823 B | 51.66 MB | 58.90 / 59.13 ms | 1.35× slower |
| OpenEXR HTJ2K32 | 42,635,226 B | 42.64 MB | 57.43 / 58.46 ms | 1.32× slower |
| OpenEXR HTJ2K256 | 41,387,023 B | 41.39 MB | 75.20 / 76.40 ms | 1.73× slower |

- **Blender 5.2.3 with OIIO 3.1**: Full-plate write dropped from `241.38 ms` (4 threads) to **111.66 ms** (32 threads, **2.16×** faster, byte-identical `41,109,847 B` output). In fixed-core size comparisons, `ZXF2` was smaller in all 48 comparisons against four lossless OpenEXR modes across 12 plates. In a separate four-plate test, median reads were faster in all 12 channel cases against each of the two ZIP implementations.

### 1.4 Windows Multicore WIC, D3D11 Viewer & D3D11 Player

- **Windows WIC & `ZX Viewer 2.2` (`201.3 MP` RGB8 `ZXI` Photo, Unoccluded Window)**:
  - **WIC Multicore Decode**: Full image `1,335.59 ms` → **171.80 ms** (**7.77×** faster); 256 px thumbnail (with init) `1,356.10 ms` → **188.00 ms**; first local ROI `1,321.80 ms` → **2.83 ms** (**467×** faster); 4K `ZXF2` / `ZX-Photo` full decodes take **59.78 ms** / **31.60 ms**.
  - **ZX Viewer D3D11 + Direct2D Interactive Zoom**: Across 120 zoom frames, median frame processing drops from `10.761 ms` (`92.9 fps`, CPU GDI) to **0.381 ms** (`P95 2.66 ms`, **1,474.5 fps** submission rate), cutting peak working set from `698.4 MiB` to **237.9 MiB** (~`43.0 MiB` VRAM); initial open-to-display is `197 ms` (CPU) vs `262 ms` (D3D11).
- **`ZX Player 2.2` 4K/30 fps Playback (RTX 5080, 192 Paired Frames per Path, Request to DXGI Present)**:

| 4K 30 fps Stream | CPU Path P50 / P95 / Max (ms) | D3D11 GPU Path P50 / P95 / Max (ms) | Dropped / Late |
| :--- | ---: | ---: | ---: |
| `Edit 4:2:2` 10-bit SDR | 8.38 / 9.72 / 10.35 | **6.77 / 7.78 / 8.79** | **0 / 0** |
| `Grade 4:4:4` 10-bit HLG | 9.71 / 11.10 / 12.26 | **8.56 / 10.27 / 11.49** | **0 / 0** |
| `Alpha 4:4:4:4` 12-bit Straight | 7.80 / 8.91 / 9.85 | **6.13 / 7.22 / 8.27** | **0 / 0** |

---

## 2. Multimodal AI Data Engine (`pyzx 0.5.0` · 4 Pinned Physical Cores)

<p align="center">
  <img src="../assets/v070-ai-multimodal.en.png" alt="pyzx 0.5.0 Multimodal AI Training and On-Demand Data Engine Benchmarks" width="920" />
</p>

Measured on 4 pinned physical cores (`0x55`) with warm OS page cache, timing complete in-process delivery of contiguous aligned NumPy / PyTorch CPU tensors (bit-exact verification outside timed intervals):

| AI Data Workflow | Format / Tool | Stored Size | Latency / Throughput | Key Finding |
| :--- | :--- | ---: | ---: | :--- |
| **4K 10-bit Video Random Seek** (96f clip, 18 indices × 3 runs) | **ZXV1 All-Intra Lossless** | 754.44 MB | **P50 9.30 ms** / P95 9.90 ms | **206.5×** faster vs Lossless HEVC (a separate serial run measured 9.42 vs 1,948.92 ms) |
| | HEVC Lossless (`GOP 32`) | 509.36 MB | P50 1,920.60 ms / P95 2,473.42 ms | Median 24 frames returned to the application |
| | HEVC Lossy `CRF18` (`GOP 32`) | 3.43 MB | P50 94.92 ms / P95 140.78 ms | Lossy; still 10.2× slower random seek |
| **4K 11-Ch Selective Depth `Z`** | **ZXF2 Compact** | **41.11 MB** | **Z only 4.26 ms** (`3.29 ms` in-RAM) / All **26.27 ms** | **10.36×** faster Z read vs EXR ZIP, -30.3% size |
| | OpenEXR 3.5.5 ZIP | 59.00 MB | Z only 44.12 ms / All 53.82 ms | Inflates shared interleaved stripes |
| | Single Uncompressed `.npy` | 248.83 MB | Z only 12.26 ms / All 40.22 ms | **6.05×** larger on disk |
| **201.3 MP PyTorch Random Crop** (DataLoader to CHW tensor) | **ZXIL Compact** | **152.80 MB** | `512²` **5.75 ms** (**442.9 KB** read) · Thumb **0.52 ms** | **46.1%** fewer bytes read vs TIFF; `+12.4 MiB` RSS |
| | Tiled TIFF Zstd-3 (`512²`) | 278.81 MB | `512²` 3.43 ms (821.9 KB read) · Thumb 1.07 ms | Full file 82.5% larger than ZXIL |
| | Flat PNG (Level 1) | 293.14 MB | `512²` 2,298.53 ms (293.1 MB read) · Thumb 3,440.7 ms | **400×** slower; `+1,929.7 MiB` RSS spike |
| **Lossless Photo Dataset** (6 real photos) | **ZXI Fast** | **20.88 MB** | Mem Enc **21.55** / Dec **55.38 img/s** | **-31.6%** vs PNG (six-photo sample), **21.3×** faster enc vs WebP |
| | OpenCV 5.1 PNG Default | 30.54 MB | Mem Enc 16.33 / Dec 34.25 img/s | File I/O 15.35 / 26.46 img/s |
| | Pillow 13.0 Lossless WebP | 21.28 MB | Mem Enc 1.01 / Dec 18.65 img/s | Write-bottlenecked |
| **4K GUI Agent Screenshot** (`3840 × 2160` RGBA) | **ZXI Fast** | **2.41 MB** | Mem Enc **85.71 ms** / Dec **25.63 ms** | **-46.9%** vs OpenCV PNG (`4.53 MB`), **2.89×** faster decode |

---

## 3. Fixed-Core Codec Baselines & Android 17 ARM64 Hardware

<p align="center">
  <img src="../assets/v070-core-codecs.en.png" alt="ZX-Codec v0.7.0 Fixed-Core Codec Baselines and Android Hardware" width="920" />
</p>

### 3.1 `ZX-RAW` Camera Bayer Lossless Archive (13 Primary + 4 Unseen Cameras)

Smaller than 4-phase `JPEG XL 0.13.0 e7` across all `17/17` tested camera DNGs, reconstructing Bayer CFA values and camera metadata bit-for-bit:

| Method (Sum of 13 Primary Per-Image Medians) | Pure Bayer Size | 1T Encode | 1T Decode | 4T Encode | 4T Decode |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **ZX-RAW Compact** | **125.26 MB** (-5.62% vs e7) | 48.35 s | **3.24 s** | **12.71 s** | **0.91 s** (4.45× faster) |
| JPEG XL 0.13.0 e7 (4-phase) | 132.72 MB | 63.98 s | 13.21 s | 19.80 s | 4.05 s |
| **ZX-RAW Fast** | 185.46 MB | **0.55 s** | **0.22 s** | **0.16 s** | **0.10 s** |
| JPEG XL 0.13.0 e2 (4-phase) | 142.51 MB | 5.13 s | 3.06 s | 1.95 s | 0.88 s |

Half-resolution upright RGB preview across five 50.3 MP cameras: `37.55–52.96 ms` (1T), **`9.67–13.61 ms`** (4T).

### 3.2 `ZXIL v2` Tile Pyramid Read & Write (vs LibTIFF 4.7.1, 4-Core Exclusive)

| Workfile (with 632 B Display P3 ICC) | Preset / Peer | File Size | 4T Full Write | 1T Hot 1024² ROI | 4T Hot 1024² ROI | 4T Full Reopen |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: |
| **201.3 MP RGB8 Sunset Architecture** | **ZXIL Compact** | **152.80 MB** (-41.2%) | **1.09 s** | **13.98 ms** | **4.56 ms** | **339.6 ms** |
| | **ZXIL Fast** | 201.36 MB | — | **4.20 ms** | **0.71 ms** | **95.7 ms** |
| | LibTIFF 4.7.1 Zstd-9 | 259.92 MB | — | 7.24 ms | 2.20 ms | 188.9 ms |
| | LibTIFF 4.7.1 Zlib-6 | 276.30 MB | — | 17.72 ms | 5.62 ms | 372.6 ms |
| **50.3 MP 16-bit P3** | **ZXIL Compact / Fast** | **259.99 / 284.69 MB** | — | — | **3.28 / 1.46 ms** | <sub>2K preview 21.6 / 20.0 ms</sub> |
| | LibTIFF 4.7.1 Zstd-9 | 317.47 MB | — | — | 5.72 ms | <sub>2K preview 25.0 ms</sub> |

### 3.3 Android 17 ARM64 NEON Real-Device Run (Snapdragon · Balanced Mode)

Measured on an Android 17 smartphone (`arm64-v8a`, 95% battery, `34.2 °C`, user-selected Balanced mode) across six alternating runs on a `12.66 MP` (`4144 × 3056` RGB8, 588 B sRGB ICC) photograph. Save includes writing the file, `fsync` and close. Reopen reconstructs the complete `Bitmap` and original ICC.

| Mobile Codec | Save + fsync Median | Full Reopen Median | Exact Bytes | Fidelity |
| :--- | ---: | ---: | ---: | :--- |
| **ZXI ARM64 NEON** | **72.59 ms** | **83.75 ms** | **27,001,757 B** (27.00 MB) | 0 RGB mismatches · exact ICC |
| Mobile `libjxl` Lossless Fast | 129.94 ms | 120.31 ms | 27,542,308 B (27.54 MB) | 0 RGB mismatches · exact ICC |

### 3.4 `ZXV1 Grade 4:4:4` vs Software ProRes 4444 (5 × 4K 10-bit Clips · CPU-Exclusive)

> **Benchmark Premise**: All CLI timings below compare Windows 11 x64 CPU software codecs (`FFmpeg prores_ks`, matched 10-bit `4:4:4` sampling) and do not represent Apple Silicon hardware ProRes Media Engine speed.

| 4K 10-bit 120-Frame Sequence | ZXV1 Grade Size | ProRes 4444 Size | 4T SW Encode (ZX / ProRes) | 4T SW Decode (ZX / ProRes) | 1T Cold Seek (ZX / ProRes) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| 4K Studio Sequence A | **610.90 MB** (-11.8%) | 693.01 MB | **2.75 s** / 23.10 s | **1.46 s** / 2.77 s | **39.26 ms** / 249.51 ms |
| 4K Camera Sequence B | **608.46 MB** (-12.4%) | 694.66 MB | **6.23 s** / 34.98 s | **1.61 s** / 3.03 s | **38.38 ms** / 267.86 ms |
| 4K HLG Outdoor Sequence | **534.00 MB** (-7.5%) | 577.49 MB | **6.16 s** / 31.75 s | **1.60 s** / 2.69 s | **38.30 ms** / 238.89 ms |
| 4K Motion Blind Sequence | **616.74 MB** (-9.5%) | 681.46 MB | **6.11 s** / 86.04 s | **1.61 s** / 3.04 s | **38.40 ms** / 275.03 ms |
| 4K HDR Blind Sequence | **528.47 MB** (-15.3%) | 623.68 MB | **6.10 s** / 32.52 s | **1.59 s** / 2.70 s | **37.94 ms** / 253.75 ms |
| **5-Clip Total** | **2,898.57 MB** (**-11.4%**) | 3,270.30 MB | — | — | **6.2×–7.2× faster** |

---

## 4. `ZX-Photo` Lossy Photography (Experimental Module)

![ZX-Photo 4× Nearest-Neighbor Pixel Crop Comparison (Source / ZX-Photo / Same-Budget JPEG XL)](../assets/zx-photo-compare.en.png)

- **Resident In-Memory Decode (78-Slot CPU-Exclusive 15-Run Medians)**: Faster than `libjxl 0.13.0 e7` across `10/10` 1T anchors, `18/18` 4T slots, and `9/9` 1T blind points (e.g., `0.75 bpp` 1T decode: 4K HLG `54.36` vs `91.10 ms`; Display P3 `16.68` vs `29.92 ms`); Windows WIC decodes a full 4K `ZX-Photo` image in **31.60 ms**.
- **Active Research**: Dark smooth gradients and `< 0.35 bpp` ultra-low bitrates remain under experimental iteration.
