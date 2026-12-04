# ZX-Codec v0.6.1 Full Benchmarks

[English Home](../README.md) · [中文测试数据](BENCHMARKS.zh-CN.md) · [Verification Guide](TESTING.md) · [v0.6.1 Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1)

Testbed: Windows 11 x64 (AMD Ryzen 9 9950X3D) with standard OS file cache. All formal timing runs executed serially on pinned physical cores during idle CPU-exclusive windows. Pixel fidelity, complete file size, and wait time are reported separately.

---

## 1. Photoshop Real-Host and `ZXI` / `ZXIL v2` Tile Pyramid

![ZX v0.6.1 Photoshop Lossless Save and 201.3 MP Tile Pyramid](../assets/v061-photoshop-layered.en.png)

### 1.1 Adobe Photoshop 27.4.0 Host Runs and 4-Core CLI Throughput

- **Layered and Flat Roundtrips (`ZXI.8bi 0.5.1`)**: Opened a `547 × 317` 5-layer 16-bit Display P3 `ZXIL` in `Photoshop 27.4.0`, toggled a hidden layer, moved another, saved a `463,813 B` copy, closed, and reopened—layer order, bounds, visibility, four base blend modes, opacity, and the Display P3 profile all matched (current `.zxil` targets unlocked raster pixel layers; keep `.psd` masters for masks, adjustment layers, smart objects, live text, or layer groups). Verified flat roundtrips on `50.3 MP` RGB16 and `201.3 MP` RGB8 photos.
- **201.3 MP Flat Photo Save and Reopen Inside Photoshop 27.4.0 (`12288 × 16384` RGB8, Full ICC Preserved)**:

| Format | Photoshop Save | Photoshop Reopen | Close | File Size | vs Uncompressed TIFF |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **ZXI Fast (0.5.1)** | **1.35 s** | **924.1 ms** | 122.8 ms | **101.52 MB** (-43.6% vs PNG) | 16.8% |
| **ZXI Compact (0.5.1)** | **3.28 s** | **773.6 ms** | 129.5 ms | **101.50 MB** (-43.6% vs PNG) | 16.8% |
| PNG (Level 6) | 13.12 s | 1.66 s | 121.0 ms | 180.11 MB | 29.8% |
| TIFF ZIP | 40.86 s | 1.47 s | 120.8 ms | 179.40 MB | 29.7% |
| Uncompressed TIFF | 239.0 ms | 645.1 ms | 123.0 ms | 604.01 MB | 100.0% |

- **Flat `ZXI` 4-Core CPU-Exclusive CLI Throughput**: `50.3 MP` RGB8 `Compact` (`27.80 MB`) saves in **0.17 s** and reads in **0.10 s** (`Fast` save **0.14 s**); `201.3 MP` RGB8 `Compact` (`101.87 MB`) saves in **0.78 s** and reads in **0.37 s** (`Fast` save **0.52 s**).

### 1.2 `ZXIL v2` Tile Pyramid Read and Write (vs LibTIFF 4.7.1, CPU-Exclusive)

| Workfile (with 632 B Display P3 ICC) | Preset / Peer | File Size | 4T Full Write | 1T Hot 1024² ROI | 4T Hot 1024² ROI | 4T Full Reopen |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: |
| **201.3 MP RGB8 Sunset** | **ZXIL Compact** | **152.80 MB** (-41.2%) | **1.09 s** | **13.98 ms** | **4.56 ms** | **339.6 ms** |
| | **ZXIL Fast** | 201.36 MB | — | **4.20 ms** | **0.71 ms** | **95.7 ms** |
| | LibTIFF 4.7.1 Zstd-9 | 259.92 MB | — | 7.24 ms | 2.20 ms | 188.9 ms |
| | LibTIFF 4.7.1 Zlib-6 | 276.30 MB | — | 17.72 ms | 5.62 ms | 372.6 ms |
| **50.3 MP 16-bit P3** | **ZXIL Compact / Fast** | **259.99 / 284.69 MB** | — | — | **3.28 / 1.46 ms** | <sub>2K preview 21.6 / 20.0 ms</sub> |
| | LibTIFF 4.7.1 Zstd-9 | 317.47 MB | — | — | 5.72 ms | <sub>2K preview 25.0 ms</sub> |
| **4K 2-Layer 16-bit P3** | **ZXIL Compact / Fast** | **115.34 / 118.67 MB** | — | — | **2.88 / 1.55 ms** | <sub>2K preview 20.2 / 19.9 ms</sub> |
| | LibTIFF 4.7.1 Zstd-9 | 142.86 MB | — | — | 5.36 ms | <sub>2K preview 25.4 ms</sub> |

---

## 2. `ZXF2 0.5.3` Multichannel Float Passes and Blender 5.2.3 (vs OpenEXR 3.4)

![ZX v0.6.1 ZXF2 0.5.3 Parallel HDR I/O and Blender 5.2.3 AOVs](../assets/v061-hdr-blender.en.png)

4 pinned physical cores, 10 AB/BA alternating pairs per plate and peer (CPU-exclusive medians). Smaller than all four lossless OpenEXR modes (`ZIP` / `PIZ` / `HTJ2K32` / `HTJ2K256`) across 12 plates (`48/48`, including 2 blind plates) and faster to read in all 12 cells:

| Render Plate | Codec | File Size | 4T Single R | 4T Beauty | 4T All Channels | 4T Write-to-Close |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: |
| **4K 11-Ch Mixed Plate** | **ZXF2 0.5.3** | **41.11 MB** | **7.72 ms** | **21.53 ms** | **53.72 ms** | **230.79 ms** (standalone 227.76) |
| | Blender OIIO ZIP | 59.00 MB | 67.79 ms | 76.92 ms | 114.32 ms | 308.89 ms |
| | OpenEXR 3.4.3 ZIP | 59.00 MB | 60.90 ms | 66.41 ms | 95.91 ms | 287.68 ms |
| | Blender OIIO PIZ | 69.32 MB | 166.88 ms | 174.19 ms | 209.50 ms | 443.99 ms |
| | Blender OIIO HTJ2K256 | 41.39 MB | 179.37 ms | 182.04 ms | 221.89 ms | 432.83 ms |
| **2K Film Grain Plate** | **ZXF2 0.5.3** | **8.57 MB** | **3.98 ms** | **3.51 ms** | **3.36 ms** | 47.76 ms |
| | Blender OIIO ZIP | 9.16 MB | 6.16 ms | 6.73 ms | 6.68 ms | **37.80 ms** |
| **Cycles 19-Ch Blind Plate** | **ZXF2 0.5.3** | **3.14 MB** | **0.87 ms** | **0.97 ms** | **3.78 ms** | 26.04 ms |
| | Blender OIIO ZIP | 5.01 MB | 5.28 ms | 5.16 ms | 5.97 ms | **25.32 ms** |
| **Cryptomatte ID Plate** | **ZXF2 0.5.3** | **0.11 MB** | **0.41 ms** | **0.51 ms** | **0.65 ms** | 3.68 ms |
| | Blender OIIO ZIP | 0.16 MB | 0.84 ms | 0.85 ms | 0.84 ms | **3.34 ms** |

---

## 3. `ZX-RAW` Camera Bayer Archiving and `ZXV1` All-Intra Video

![ZX v0.6.1 Lossless Bayer RAW Archive and Windows All-Intra Video](../assets/v061-raw-video.en.png)

### 3.1 `ZX-RAW` (13 Primary + 4 Blind Cameras · CPU-Exclusive)

Smaller than 4-phase JPEG XL `0.13.0 e7` across all `17/17` tested camera DNGs, reconstructing Bayer CFA values and camera metadata bit-for-bit:

| Method (Sum of 13 Primary Per-Image Medians) | Pure Bayer Size | 1T Encode | 1T Decode | 4T Encode | 4T Decode |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **ZX-RAW Compact** | **125.26 MB** (-5.62% vs e7) | 48.35 s | **3.24 s** | **12.71 s** | **0.91 s** (4.45× faster) |
| JPEG XL 0.13.0 e7 (4-phase) | 132.72 MB | 63.98 s | 13.21 s | 19.80 s | 4.05 s |
| **ZX-RAW Fast** | 185.46 MB | **0.55 s** | **0.22 s** | **0.16 s** | **0.10 s** |
| JPEG XL 0.13.0 e2 (4-phase) | 142.51 MB | 5.13 s | 3.06 s | 1.95 s | 0.88 s |

Half-res upright RGB preview across five 50.3 MP cameras: `37.55–52.96 ms` (1T), **`9.67–13.61 ms`** (4T).

### 3.2 `ZXV1 Grade 4:4:4` vs Software ProRes 4444 (5 × 4K 10-bit Clips · CPU-Exclusive 5-Run Medians)

> **Benchmark Premise**: All CLI timings below compare Windows 11 x64 CPU software codecs (`FFmpeg prores_ks`, matched 10-bit `4:4:4` sampling) and do not represent Apple Silicon hardware ProRes Media Engine speed.

| 4K 10-bit 120-Frame Clip | ZXV1 Grade Size | ProRes 4444 Size | 4T SW Encode (ZX / ProRes) | 4T SW Decode (ZX / ProRes) | 1T Cold Seek (ZX / ProRes) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| 4K Studio Grade A | **610.90 MB** (-11.8%) | 693.01 MB | **2.75 s** / 23.10 s | **1.46 s** / 2.77 s | **39.26 ms** / 249.51 ms |
| 4K Camera Clip B | **608.46 MB** (-12.4%) | 694.66 MB | **6.23 s** / 34.98 s | **1.61 s** / 3.03 s | **38.38 ms** / 267.86 ms |
| 4K HLG Outdoor | **534.00 MB** (-7.5%) | 577.49 MB | **6.16 s** / 31.75 s | **1.60 s** / 2.69 s | **38.30 ms** / 238.89 ms |
| 4K Motion Sequence (blind) | **616.74 MB** (-9.5%) | 681.46 MB | **6.11 s** / 86.04 s | **1.61 s** / 3.04 s | **38.40 ms** / 275.03 ms |
| 4K HDR Sequence (blind) | **528.47 MB** (-15.3%) | 623.68 MB | **6.10 s** / 32.52 s | **1.59 s** / 2.70 s | **37.94 ms** / 253.75 ms |
| **5-Clip Total** | **2,898.57 MB** (**-11.4%**) | 3,270.30 MB | — | — | **6.2×–7.2× faster** |

---

## 5. `ZX-Photo` Lossy Photography (Experimental Module)

![ZX-Photo 4× Nearest-Neighbor Pixel Crop Comparison (Source / ZX-Photo / Same-Budget JPEG XL)](../assets/zx-photo-compare.en.png)

- **Resident In-Memory Decode (78-Slot CPU-Exclusive 15-Run Medians)**: Faster than `libjxl 0.13.0 e7` across `10/10` 1T anchors, `18/18` 4T slots, and `9/9` 1T held-out points (e.g., `0.75 bpp` 1T decode: 4K HLG `54.36` vs `91.10 ms`; Display P3 `16.68` vs `29.92 ms`).
- **Active Research**: Dark smooth gradients and `< 0.35 bpp` ultra-low bitrates remain under experimental iteration.
