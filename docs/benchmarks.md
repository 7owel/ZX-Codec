# ZX-Codec v2.0.0 Benchmarks and Methodology

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.**  
All desktop multi-format and cold-storage tables below are recomputed directly from three-round raw trial arrays (P50 median) recorded on the codec-frozen v2.0.0 candidate build (`81785b1d`), and Section 5 high-load stress metrics (reporting P99 latency where noted) were recorded on candidate build (`2e0b6cfd`). Subsequent final release packaging updated only desktop installer/viewer UI, trilingual license notices, and packaging metadata without modifying core codec algorithms.

> **10-Second Self-Contained Local Verification (Zero Large Downloads):** After `pip install zx-codec numpy`, run `python samples/benchmark_quick.py` ([source](../samples/benchmark_quick.py)) to measure byte sizes, encode/decode medians, pure-noise anti-expansion, `alpha == 0` hidden RGB integrity, and optional `--c99-bin` cross-implementation decode parity directly on your own CPU. For the full public C99 reference decoder fuzzing audit and 24-hour stress reproduction commands, see [docs/c99-fuzz-summary.md](c99-fuzz-summary.md).

---

## 1. Desktop Test Environment and Cache Boundaries

- **Host hardware:** AMD Ryzen 9 9950X3D (16 cores / 32 threads), 32 GB RAM (30.99 GiB usable), NVIDIA GeForce RTX 5080 (driver 621.47, CUDA 13.5), Windows 11.
- **Idle-host telemetry:** Background CPU utilization measured `1.3%–2.0%` across the full multi-format suite (`0.6%–4.2%` across the four-tier storage matrix) with idle GPU.
- **Physical storage drives tested (`1,024 MiB` unbuffered sequential probe, 3-round P50):**

| Drive | Storage tier | Model | Raw seq read | Raw seq write |
| :---: | :--- | :--- | ---: | ---: |
| `C:` | PCIe 5.0 NVMe SSD | Lexar SSD ARES PRO 1TB | 8,420.5 MiB/s | 6,261.2 MiB/s |
| `D:` | PCIe 4.0 NVMe SSD | CF700 1TB | 3,115.5 MiB/s | 2,810.5 MiB/s |
| `F:` | PCIe 3.0 NVMe SSD | GLOWAY Basic2TNVMe-M.2/80 | 2,486.7 MiB/s | 2,042.5 MiB/s |
| `G:` | SATA III 7200 RPM HDD | ST3000DM008-2DM166 | 110.9 MiB/s | 91.8 MiB/s |

- **Strict cache boundary separation:**
  - **Warm OS page cache (`warm_cache`):** Section 2 multi-format tables write and read real files on `D:` NVMe SSD without purging the Windows page cache (with in-memory buffer codecs explicitly noted in clinical/RAW suites).
  - **Cold physical disk (`cold_disk`):** Section 3 four-tier matrix copies canonical files to a fresh path on each physical drive via Win32 `FILE_FLAG_NO_BUFFERING`, bypassing the Windows OS page cache before each timed read-plus-decode round. Encodes flush every written file inside the timed window with `FlushFileBuffers`.
- **Verified hardware test platforms (aligned with the multi-backend architecture diagram):**
  - **Windows desktop primary rig (AMD Ryzen 9 9950X3D + NVIDIA GeForce RTX 5080):** Multi-format public suite (Section 2), ComfyUI workflow export benchmarks (Section 2.6), four-tier physical storage cold-read matrix (Section 3), and high-load contention / UI endurance verification (Section 5).
  - **Windows secondary AMD GPU rig (AMD Ryzen 7 9700X + AMD Radeon RX 9070 XT, Windows 11):** Verified installation flow, core 3D pipeline, and zero-residue uninstall on an early pre-seal installer candidate (`6241d5b0`).
  - **Linux cloud NVIDIA A100 node (NVIDIA A100-SXM4-40GB + 12 vCPU Intel Xeon):** Real 10K Carina Nebula and 4K 10-bit *Cave Lion* PyTorch `ConvNeXt-Large` DataLoader benchmarks (Section 4).
  - **Linux cloud NVIDIA Blackwell G4 node (NVIDIA RTX PRO 6000 Blackwell Server Edition + 48 vCPU AMD EPYC, CUDA 13.0, PyTorch `2.14.1+cu130`):** Full Linux `manylinux_2_28_x86_64` wheel test suite (`75/75` passed), runtime AVX-512/AVX2 SIMD dispatch check, and CUDA pinned async host-to-device transfer verification.
  - **Additional PyTorch device adapters (ROCm, Intel XPU, Apple MPS, Ascend, Hygon, Moore Threads, Cambricon, Enflame):** Shipped as unit-tested device-dispatch interfaces in the Python SDK and not yet benchmarked on physical hardware.

---

## 2. Multi-Format Public Suite (Warm OS Page Cache, 3-Round P50)

### 2.1 16K & 8K 32-Bit Float HDRI (`autoshop_01_16k` & `studio_small_09_8k`, 32T)

| Dataset / Format | Stored size (MB) | Space saved | Ratio | Encode P50 (ms) | Decode P50 (ms) | Effective decode (MiB/s) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **16K · ZXF Compact** | **288.38** | **82.1%** | **5.59×** | **1,166.8** | **84.7** | **18,134.6** |
| **16K · ZXF Fast** | **312.94** | **80.6%** | **5.15×** | **259.9** | **93.7** | **16,385.0** |
| 16K · OpenEXR PIZ | 306.23 | 81.0% | 5.26× | 313.2 | 239.7 | 6,407.8 |
| 16K · OpenEXR ZIP | 344.52 | 78.6% | 4.67× | 403.5 | 205.9 | 7,458.4 |
| 16K · OpenEXR ZIPS | 356.21 | 77.9% | 4.52× | 473.2 | 255.0 | 6,023.6 |
| 16K · OpenEXR HTJ2K256 | 985.23 | 38.8% | 1.63× | 984.9 | 1,027.2 | 1,495.3 |
| 16K · OpenEXR RLE | 1,610.74 | 0.0% | 1.00× | 490.1 | 375.0 | 4,095.5 |
| 16K · OpenEXR NONE | 1,610.74 | 0.0% | 1.00× | 434.4 | 559.4 | 2,746.0 |
| **8K · ZXF Compact** | **66.79** | **83.4%** | **6.03×** | **300.1** | **22.9** | **16,748.2** |
| **8K · ZXF Fast** | **74.06** | **81.6%** | **5.44×** | **69.9** | **24.1** | **15,923.8** |
| 8K · OpenEXR PIZ | 69.76 | 82.7% | 5.77× | 86.2 | 55.9 | 6,868.5 |
| 8K · OpenEXR ZIP | 86.68 | 78.5% | 4.65× | 99.6 | 48.7 | 7,886.6 |

### 2.2 4K 16-Bit Straight-Alpha Video (`Liquid_Glass_4K30_30f_Alpha16`, 30 frames video-only, `1,990.66 MB` raw)

| Format | Stored size (MB) | Ratio | Encode P50 (ms) | Decode P50 (ms) | Bit-exact | `alpha == 0` RGB exact | Notes |
| :--- | ---: | ---: | ---: | ---: | :---: | :---: | :--- |
| **ZXV1 Native Lossless** | **261.74** | **7.61×** | **424.2** | **334.2** | Yes | 100.0% | Pure mathematical lossless |
| **ZXV1 MOV Lossless** | **261.74** | **7.61×** | **397.8** | **335.5** | Yes | 100.0% | Zero-copy MOV rewrap for Resolve |
| FFV1 v3 MKV Lossless | 228.62 | 8.71× | 1,405.8 | 2,049.6 | Yes | 100.0% | Pure mathematical lossless |
| 16-bit PNG Sequence | 448.94 | 4.43× | 1,033.4 | 1,106.2 | Yes | 100.0% | Pure mathematical lossless |
| Uncompressed NUT Raw | 1,990.66 | 1.00× | 696.7 | 780.1 | Yes | 100.0% | Uncompressed baseline |
| Apple ProRes 4444 MOV | 151.11 | 13.17× | 1,762.1 | 935.8 | — | — | Visually lossless editing reference |

### 2.3 5-Layer 4K Display P3 (`331.78 MB` raw), 4K RGBA16 (`66.36 MB`), and 10K RGB8 (`173.73 MB`)

| Dataset / Format | Stored size (MB) | Ratio | Encode P50 (ms) | Decode P50 (ms) | Effective decode (MiB/s) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **5-Layer P3 · ZXIL Compact (32T)** | **21.07** | **15.74×** | **173.1** | **44.3** | **7,145.2** |
| **5-Layer P3 · ZXIL Fast (32T)** | **23.67** | **14.01×** | **90.3** | **42.9** | **7,369.0** |
| 5-Layer P3 · TIFF Zstd L3 (5-page) | 62.12 | 5.34× | 99.7 | 109.0 | 2,901.8 |
| 5-Layer P3 · PNG 16-bit (5 files) | 32.56 | 10.19× | 3,274.6 | 385.8 | 820.0 |
| **4K RGBA16 · ZXI Fast (32T)** | **29.99** | **2.21×** | **30.9** | **14.0** | **4,522.6** |
| **4K RGBA16 · ZXI Compact (32T)** | **28.20** | **2.35×** | **239.1** | **25.0** | **2,534.7** |
| 4K RGBA16 · TIFF Uncompressed | 66.36 | 1.00× | 35.6 | 12.3 | 5,145.4 |
| 4K RGBA16 · TIFF Zstd L3 | 44.95 | 1.48× | 37.4 | 30.2 | 2,094.5 |
| 4K RGBA16 · libjxl Lossless e7 | 23.96 | 2.77× | 1,278.3 | 85.3 | 741.5 |
| **10K RGB8 · ZXI Fast (32T)** | **50.02** | **3.47×** | **155.1** | **32.8** | **5,053.5** |
| 10K RGB8 · TIFF Uncompressed | 173.73 | 1.00× | 109.2 | 32.4 | 5,117.0 |
| 10K RGB8 · TIFF Zstd L3 | 113.31 | 1.53× | 71.0 | 65.1 | 2,543.9 |
| 10K RGB8 · libjxl Lossless e1 | 58.05 | 2.99× | 166.0 | 93.2 | 1,777.0 |
| 10K RGB8 · libjxl Lossless e7 | 41.31 | 4.21× | 2,251.3 | 343.5 | 482.4 |

### 2.4 19 Multi-Brand Camera Bayer DNGs (`832.32 MB` original DNGs / `1,247.3 MiB` raw sensor)

*Suite composition: 10 original captures plus 9 public multi-brand camera DNGs from [raw.pixls.us](https://raw.pixls.us/) covering Canon, Leica, Hasselblad, Pentax, Ricoh, Sigma, and Blackmagic (BMPCC).*

| Format | I/O Scope | Stored size (MB) | Saved vs orig DNG | Encode P50 (ms) | Decode P50 (ms) | Notes |
| :--- | :--- | ---: | ---: | ---: | ---: | :--- |
| Original DNG Baseline | Baseline | 832.32 | 0.0% | — | — | 5 uncompressed + 14 pre-compressed DNGs |
| **ZXRAW Compact Auto** | Warm disk | **474.03** | **43.0%** | **10,042.5** | **2,030.7** | 19/19 sensor exact, 5/19 uncomp DNG SHA-256 exact, 14/19 pre-comp strip previews |
| **ZXRAW Fast Auto** | Warm disk | **591.56** | **28.9%** | **1,890.9** | **1,109.1** | 19/19 sensor exact, 5/19 uncomp DNG exact, Python `read_raw` `241.0 ms` (`5,174.8 MiB/s`) |
| **ZXRAW Compact ExactNoExpand** | Warm disk | **695.35** | **16.5%** | **10,571.2** | **576.5** | 19/19 full-file DNG SHA-256 exact (5/19 uncompressed re-encoded, 14/19 pre-comp container bytes retained verbatim via `originalRetained=true`, 0% expansion) |
| libjxl e7 (4-plane sensor) | In-memory | 477.58 | 42.6% | 33,812.4 | 2,751.7 | Sensor pixels only (no DNG tags) |
| libjxl e7 (1-plane sensor) | In-memory | 571.75 | 31.3% | 18,591.2 | 1,510.1 | Sensor pixels only (no DNG tags) |
| TIFF Zstd Sensor | Warm disk | 795.77 | 4.4% | 960.1 | 572.6 | Sensor pixels only (no DNG tags) |

*Dual-mode container note: Default compression mode (`ZXRAW Compact` / `Fast`) re-encodes sensor planes for **19/19 bit-exact Bayer sensor pixels** and restores byte-exact original containers on the **5/19 uncompressed source DNGs** (including the bundled Leica SL2 sample), while stripping embedded camera previews and rebuilding a compact single RAW IFD on the 14/19 pre-compressed source DNGs. Separately, `ExactNoExpand` archival mode (`--compact --preserve-exact-container --no-expand` in the offline benchmark CLI) achieves **19/19 full-file original DNG SHA-256 parity by retaining the 14/19 pre-compressed source container bytes verbatim (`originalRetained=true`, not via re-encoded byte-exact compression)** without writing an expanded copy, and standalone `zxraw.exe` is not currently included in the 7 public base release assets. In `v2.0.1`, `ZXRAW Compact Auto` remains byte-identical at `474.03 MB` (encode P50 `7,981.0 ms`, decode `2,009.2 ms`), while `ZXRAW Fast Auto` updates to `672.91 MB` (`-19.15%` vs original DNG, encode `3,866.5 ms`, decode `1,478.6 ms`, Python `read_raw` `318.9 ms` / `3,911.5 MiB/s`, still `19/19` bit-exact sensor pixels and `5/19` uncompressed DNG SHA-256 parity).*

### 2.5 4-Volume Clinical 3D CT & MRI Aggregate (3,693 Slices, `2,149.16 MB` Raw 16-Bit Voxels, No DICOM Headers)

| Format | I/O Scope | 4-Vol size (MB) | Space saved | Ratio | Encode sum (ms) | Decode sum (ms) | Effective decode (MiB/s) |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **ZXV3D B48 Public** | Warm disk | **520.39** | **75.8%** | **4.13×** | **856.2** | **557.5** | **3,676.2** |
| **ZXV3D B64 Public** | Warm disk | **508.63** | **76.3%** | **4.23×** | **857.7** | **562.8** | **3,641.7** |
| JPEG-LS 16-bit (per slice) | In-memory | 493.01 | 77.1% | 4.36× | 936.2 | 1,061.8 | 1,930.3 |
| libjxl e3 (per slice) | In-memory | 539.85 | 74.9% | 3.98× | 7,103.8 | 3,672.9 | 558.0 |
| Zarr3 Zstd (`32×128×128`) | Warm disk | 637.61 | 70.3% | 3.37× | 2,041.3 | 1,031.7 | 1,986.7 |
| JPEG 2000 (per slice) | In-memory | 706.91 | 67.1% | 3.04× | 6,624.6 | 6,073.4 | 337.5 |
| NIfTI `.nii.gz` | Warm disk | 717.93 | 66.6% | 2.99× | 20,916.6 | 4,542.3 | 451.2 |
| TIFF Zstd3 Multi-Page | Warm disk | 775.82 | 63.9% | 2.77× | 1,617.8 | 991.5 | 2,067.2 |
| HTJ2K 16-bit (per slice) | In-memory | 826.08 | 61.6% | 2.60× | 952.4 | 1,051.1 | 1,950.0 |

*Note: `B48` and `B64` denote `48³` and `64³` 3D tile dimensions.*

### 2.6 ComfyUI Workflow Export Benchmarks (RTX 5080, Windows 11)

Measured on the Windows desktop rig (AMD Ryzen 9 9950X3D + NVIDIA GeForce RTX 5080, 1 warmup plus 3 timed rounds P50) comparing `ComfyUI-ZX-Codec` output nodes against 16-bit PNG sequence export and default `SaveAnimatedWEBP` lossless export:

| Workflow / Model Output | ZX Node & Output Format | Baseline Compared | Measured Speedup | Verified Scope Notes |
| :--- | :--- | :--- | ---: | :--- |
| **SeedVR2 3B Int8** (`1080p × 17` frames) | `ZXSaveImage` (`.zxi`, `0.548 s`) / `ZXSaveResolveVideo` (`.mov`, `0.757 s`) | 16-bit PNG sequence (`30.638 s`) | **40.5×–56.0×** (`40.46×` / `55.95×`) | Full 16-bit (`uint16`, 0–65535) bit-exact round-trip, `0.0 MiB` VRAM delta |
| **Wan 2.1 Alpha 14B** (`33` frames RGBA, vs PNG16) | `ZXSaveResolveVideo` (16-bit straight-alpha `.mov`, `0.287 s`) | 16-bit PNG sequence (`9.889 s`) | **34.5×** (`34.46×`) | `0.0 MiB` VRAM delta, bit-exact 16-bit straight-alpha (`max_abs_err = 0`) |
| **Wan 2.1 Alpha 14B** (`33` frames RGBA, vs animated WebP) | `ZXSaveResolveVideo` (16-bit straight-alpha `.mov`, `0.287 s`) | `SaveAnimatedWEBP` lossless (`6.596 s`, Pillow default) | **23.0×** (`22.98×`) | Avoids Pillow default WebP clearing RGB under `alpha == 0`, `0.0 MiB` VRAM delta |

*Node precision & access-mode note: Both `ZXSaveImage` (16-bit `uint16` `.zxi` sequences) and `ZXSaveResolveVideo` (default `straight_16_rgba` profile encoding 16-bit `gbrap16le` / `gbrp16le` directly via `zxcodec.write_video` with pure-Python `.mov` wrapping, alongside `straight_8_rgba` and 10-bit `lossless_intermediate`) preserve RGB beneath `alpha == 0` with no external CLI binary required. The `34.5×–56.0×` speedup against 16-bit PNG sequences reflects end-to-end **multi-core batched / single-container video export vs per-file 16-bit PNG writes** (container layout and write access-mode difference alongside codec throughput), rather than a pure single-frame compression-algorithm ratio.*

---

<a id="storage-tiers"></a>

## 3. Four-Tier Physical Storage Cold-Read Matrix (All 4 Core Chart Workloads + 4K RGBA16)

### 3.1 10K RGB8 Image Cold / Warm Read (`Carina_10K_RGB8`, `173.73 MB` raw)

| Format | Size (MB) | PCIe 5.0 cold / warm | PCIe 4.0 cold / warm | PCIe 3.0 cold / warm | 7200 RPM HDD cold / warm | PCIe 5.0 / HDD cold MiB/s |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **ZXI Fast (32T)** | **50.02** | **33.8 / 33.4 ms** | **36.4 / 33.1 ms** | **41.0 / 34.0 ms** | **470.9 / 33.4 ms** | **4,905.7 / 351.9** |
| libjxl Lossless e1 | 58.05 | 117.8 / 109.3 ms | 129.4 / 110.1 ms | 140.1 / 109.2 ms | 837.3 / 107.9 ms | 1,406.4 / 197.9 |
| PNG Default L6 | 62.57 | 445.1 / 434.0 ms | 458.1 / 433.6 ms | 466.6 / 435.5 ms | 1,020.1 / 433.7 ms | 372.2 / 162.4 |
| TIFF Uncompressed | 173.73 | 55.4 / 28.7 ms | 86.7 / 29.8 ms | 118.4 / 28.6 ms | 1,805.6 / 28.9 ms | 2,989.2 / 91.8 |
| BMP Uncompressed | 173.73 | 196.6 / 171.2 ms | 226.6 / 168.8 ms | 261.2 / 171.0 ms | 1,809.4 / 168.8 ms | 842.6 / 91.6 |

### 3.2 16K 32-Bit Float HDRI Cold / Warm Read (`autoshop_01_16k`, `1,610.61 MB` raw, 32T)

| Format | Size (MB) | PCIe 5.0 cold / warm | PCIe 4.0 cold / warm | PCIe 3.0 cold / warm | 7200 RPM HDD cold / warm | PCIe 5.0 / HDD cold MiB/s |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **ZXF Compact** | **288.38** | **107.9 / 96.3 ms** | **142.5 / 97.6 ms** | **164.6 / 97.5 ms** | **2,551.6 / 100.8 ms** | **14,235.6 / 602.0** |
| **ZXF Fast** | **312.94** | **114.4 / 100.8 ms** | **160.3 / 100.7 ms** | **178.8 / 101.0 ms** | **2,717.9 / 102.4 ms** | **13,425.4 / 565.1** |
| OpenEXR PIZ | 306.23 | 240.4 / 230.5 ms | 251.8 / 237.7 ms | 319.4 / 235.3 ms | 3,184.8 / 241.8 ms | 6,389.4 / 482.3 |
| OpenEXR ZIP | 344.52 | 251.1 / 161.4 ms | 309.7 / 161.5 ms | 393.3 / 166.3 ms | 3,101.7 / 163.8 ms | 6,118.1 / 495.2 |
| OpenEXR HTJ2K256 | 985.23 | 694.9 / 744.1 ms | 810.8 / 751.9 ms | 977.0 / 710.0 ms | 9,110.4 / 732.6 ms | 2,210.5 / 168.6 |
| OpenEXR NONE | 1,610.74 | 3,646.3 / 512.8 ms | 4,168.3 / 519.4 ms | 7,642.3 / 509.0 ms | 14,047.5 / 502.7 ms | 421.3 / 109.3 |

### 3.3 4K 16-Bit Alpha Video Cold / Warm Read (`Liquid_Glass_4K30_30f_Alpha16`, `1,990.66 MB` raw)

| Format | Size (MB) | PCIe 5.0 cold / warm | PCIe 4.0 cold / warm | PCIe 3.0 cold / warm | 7200 RPM HDD cold / warm | PCIe 5.0 / HDD cold MiB/s |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **ZXV1 MOV Lossless** | **261.74** | **251.4 / 232.3 ms** | **258.1 / 235.4 ms** | **264.4 / 237.9 ms** | **2,772.4 / 227.2 ms** | **7,552.0 / 684.8** |
| FFV1 v3 MKV Lossless | 228.62 | 1,669.8 / 1,672.9 ms | 1,678.3 / 1,669.5 ms | 1,689.6 / 1,669.4 ms | 2,547.2 / 1,668.4 ms | 1,137.0 / 745.3 |
| 16-bit PNG Sequence | 448.94 | 659.2 / 661.0 ms | 681.0 / 656.7 ms | 744.7 / 664.1 ms | 5,097.1 / 663.2 ms | 2,880.0 / 372.5 |
| Uncompressed NUT Raw | 1,990.66 | 662.3 / 380.4 ms | 1,005.0 / 373.5 ms | 1,451.8 / 368.8 ms | 16,528.8 / 373.3 ms | 2,866.4 / 114.9 |

*Note: Section 3.3 measures `ZXV1 MOV Lossless` using a streaming frame-by-frame reader (`232.3 ms` warm vs `251.4–264.4 ms` cold on NVMe), which differs in both container and read mode from the Section 2.2 full-frame buffered decode timings (`335.5 ms` for `ZXV1 MOV Lossless`, `334.2 ms` for `ZXV1 Native Lossless`).*

### 3.4 3.01 GB Industrial Battery CT (`Li_Fe_S2`, `1,152 × 1,142 × 1,142 uint16`)

| Format | Files | Size (GB) | PCIe 5.0 / 4.0 / 3.0 / HDD full cold (MiB/s) | HDD full cold P50 | PCIe 5.0 cold XY / XZ / YZ (ms) | PCIe 5.0 cold `96³ × 16` ROI |
| :--- | ---: | ---: | :--- | ---: | :--- | ---: |
| **ZXV3D B48** | **1** | **1.91** | **2,751.1 / 2,382.2 / 1,925.1 / 179.1** | **16.00 s** | **7.7 / 29.3 / 79.3** | **27.0 ms (591.8 p/s)** |
| Zarr 3 Zstd (`32×128×128`) | 2,917 | 2.05 | 2,002.9 / 2,068.6 / 1,878.8 / 122.3 | 23.43 s | 34.1 / 128.4 / 140.8 | 93.7 ms (170.7 p/s) |
| Zarr 3 LZ4 (`32×128×128`) | 2,917 | 2.54 | 1,815.9 / 2,100.9 / 1,765.8 / 104.9 | 27.31 s | 46.5 / 137.9 / 156.8 | 109.2 ms (146.5 p/s) |
| Original TIFF Stack | 1,152 | 3.01 | 2,493.2 / 1,678.9 / 1,268.7 / 63.1 | 45.43 s | 1.9 / 773.8 / 1,162.1 | 1,139.8 ms (14.0 p/s) |

### 3.5 4K 16-Bit RGBA Still Cold / Warm Read (`Carina_4K_RGBA16`, `66.36 MB` raw)

| Format | Size (MB) | PCIe 5.0 cold / warm | PCIe 4.0 cold / warm | PCIe 3.0 cold / warm | 7200 RPM HDD cold / warm | PCIe 5.0 / HDD cold MiB/s |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **ZXI Fast (32T)** | **29.99** | **20.5 / 14.5 ms** | **24.8 / 14.3 ms** | **27.6 / 13.7 ms** | **472.6 / 14.3 ms** | **3,089.8 / 133.9** |
| **ZXI Compact (32T)** | **28.20** | **28.2 / 23.6 ms** | **31.5 / 23.1 ms** | **34.1 / 23.2 ms** | **314.6 / 23.9 ms** | **2,243.7 / 201.2** |
| TIFF Uncompressed | 66.36 | 23.0 / 10.3 ms | 34.4 / 11.1 ms | 46.7 / 11.2 ms | 755.8 / 11.6 ms | 2,757.4 / 83.7 |
| TIFF Zstd L3 | 44.95 | 35.1 / 28.1 ms | 45.5 / 28.8 ms | 60.1 / 29.0 ms | 597.4 / 30.9 ms | 1,801.7 / 105.9 |
| libjxl Lossless e1 | 31.27 | 30.5 / 24.1 ms | 37.6 / 27.2 ms | 43.4 / 26.5 ms | 435.5 / 25.6 ms | 2,073.2 / 145.3 |
| libjxl Lossless e7 | 23.96 | 90.2 / 84.5 ms | 96.4 / 82.7 ms | 100.0 / 92.3 ms | 298.8 / 83.0 ms | 701.9 / 211.8 |
| PNG Default L6 | 32.50 | 226.2 / 218.9 ms | 230.3 / 214.9 ms | 458.8 / 261.3 ms | 684.7 / 214.4 ms | 279.7 / 92.4 |

### 3.6 Four-Tier Matrix Cross-Drive Speedup Summary

| Workload & Comparison | `G:` 7200 RPM HDD cold | `F:` PCIe 3.0 NVMe cold | `C:` PCIe 5.0 NVMe cold |
| :--- | :--- | :--- | :--- |
| 10K 8-bit still (`ZXI Fast` vs `TIFF Uncompressed`) | **3.83×** (`470.9` vs `1,805.6 ms`) | **2.89×** (`41.0` vs `118.4 ms`) | **1.64×** (`33.8` vs `55.4 ms`) |
| 16K float32 HDRI (`ZXF Compact` vs `EXR NONE` / `PIZ`) | **5.51×** NONE / **1.25×** PIZ | **46.44×** NONE / **1.94×** PIZ | **33.79×** NONE / **2.23×** PIZ |
| 4K 16-bit alpha video (`ZXV1 MOV` vs `NUT` / `FFV1`) | **5.96×** NUT / **0.92×** FFV1 | **5.49×** NUT / **6.39×** FFV1 | **2.63×** NUT / **6.64×** FFV1 |
| 3.01 GB CT full volume (`ZXV3D B48` vs `TIFF` / `Zarr3 LZ4`) | **2.84×** TIFF / **1.71×** Zarr | **1.52×** TIFF / **1.09×** Zarr | **1.10×** TIFF / **1.52×** Zarr |
| 3.01 GB CT `96³ × 16` ROI (`ZXV3D B48` vs `TIFF` / `Zarr3 LZ4`) | **11.84×** TIFF / **0.98×** Zarr | **37.61×** TIFF / **2.92×** Zarr | **42.16×** TIFF / **4.04×** Zarr |
| 4K 16-bit RGBA still (`ZXI Fast` vs `TIFF Uncompressed`) | **1.60×** (`472.6` vs `755.8 ms`) | **1.70×** (`27.6` vs `46.7 ms`) | **1.12×** (`20.5` vs `23.0 ms`) |

*Physical boundary & access-mode notes: Original uncompressed TIFF stacks are contiguous along the Z axis and lead single XY axial cold slice reads (`1.9 ms` vs `7.7 ms` on PCIe 5.0). The large cross-axis and ROI ratios of single-file `.z3` against 1,152 separate uncompressed TIFF files (`26.4×` XZ, `14.7×` YZ, `42.16×` `96³ × 16` ROI on PCIe 5.0) primarily reflect **single-file 3D-tiled container layout and partial-axis access mode vs 2D file-per-slice cold-disk traversal**, rather than pure compression-algorithm speedup. For same-access-mode 3D-tiled storage, compare `ZXV3D B48` directly against `Zarr 3` (`4.4×–4.7×` on coronal slices and `3.47×–4.04×` on `96³ × 16` ROI on PCIe 5.0) alongside the full-volume cold-read figures across all four drives. On the 7200 RPM spinning HDD, Zarr 3 measured faster than ZXV3D on cold YZ slices and 16-patch local reads, and the smaller FFV1 file finished slightly ahead of ZXV1 on HDD (`2.55 s` vs `2.77 s`).*

---

<a id="gpu-data-loading"></a>

## 4. Cloud A100 GPU DataLoader Benchmarks (Real 10K Nebula Crops & Real 4K 10-Bit Animation Clip)

### 4.1 A100 Real 10K Nebula Random Crops (512 Verified Crops, 8-Worker `LocalStore` Zarr)

- **Real source image:** Public `01_Carina_10K.zxi` (NASA/ESA/CSA/STScI Webb Carina Nebula, CC BY 4.0, SHA-256 `424352e3547c5907...`), `10000 × 5791 × 3 uint8` (8-bit RGB, `173.73 MB` uncompressed raw pixels, `synthetic_content: false`). All four compared storage artifacts (`ZXIL v2.0.1 Compact`, `ZXIL v2.0.1 Fast`, `Zarr Blosc-Zstd3`, `Zarr Blosc-LZ4`) were encoded on-cloud from the exact same decoded pixel array.
- **Node & stack:** NVIDIA A100-SXM4-40GB (40,960 MiB VRAM, driver `580.82.07`, CUDA `13.0`), 12 vCPU Intel Xeon @ 2.20 GHz, PyTorch `2.14.1+cu130`, `zxcodec 2.0.1` (measured on Linux `manylinux_2_28_x86_64` wheel SHA-256 `ae4bb698bcd3ce46ac29250b86f8e7c610c81a234052fdcd8bf5e7a44a739bc1`, bitstream-identical with zero drift to the final sealed `v2.0.1` release: both `ZXIL Compact` `62,491,851 B` SHA-256 `921ff2d2760dbaa6...` and `ZXIL Fast` `63,059,145 B` SHA-256 `e0d5544c17f1a174...` match local Windows verification byte for byte), `zarr 3.4.2`, `numcodecs 0.17.1`, `blosc2 4.17.0`.
- **Test & full verification protocol:** `ConvNeXt-Large` (BF16 + TF32, `384 × 384`, `batch_size = 32`), 16 measured steps × 32 random `512 × 512` crops = **512 unique random coordinates** (`rng_seed = 20261222`, schedule SHA-256 `216b6f64aaa692f5...`, exact coordinate schedule reused verbatim from `v2.0.0`). Zarr uses native chunked directory storage `zarr.storage.LocalStore` (`chunks=(512, 512, 3)`, never single-threaded `ZipStore`) with 8 concurrent Python workers (`blosc_nthreads = 1` to avoid oversubscription), sharing an identical 2-slot pinned async H2D ring with `ZXIL`. Outside the timed loop, **all 512 crops on every backend verified `max_abs_diff == 0`**.

| Reader / Reference (`173.73 MB` raw) | Stored size (Files / Ratio) | Encode | 512-Crop Verification | Pure CPU Decode (512 crops / 3-run P50) | E2E Wall / Throughput (% ceiling) | GPU Util (Mean / Med / Peak) | Power (Mean / Peak) |
| :--- | :--- | ---: | :---: | :--- | :--- | :---: | :---: |
| **Compute ceiling (`b=32`)** | Resident GPU tensor (no I/O) | — | — | — | `4.00 s` / `127.96 /s` (`100%`) | `99.94% / 100.0% / 100.0%` | `334.4 W / 373.6 W` |
| **`ZXIL v2.0.1 Compact`** (`tile=512`, 8T) | **`62.49 MB`** (**1 file** · `2.78×`) | `1.738 s` | **`512/512, diff=0`** | **`881.82 crops/s`** (`0.581 s` / P50 `788.54`) | **`4.04 s` / `126.65 /s` (`99.0%`)** | **`100.0% / 100.0% / 100.0%`** | **`335.9 W / 372.3 W`** |
| **`ZXIL v2.0.1 Fast`** (`tile=512`, 8T) | **`63.06 MB`** (**1 file** · `2.76×`) | **`0.268 s`** | **`512/512, diff=0`** | **`1,215.56 crops/s`** (`0.421 s` / P50 `1,282.57`) | **`4.03 s` / `126.92 /s` (`99.2%`)** | **`99.5% / 100.0% / 100.0%`** | **`328.5 W / 374.2 W`** |
| **`Zarr 3.4.2 LocalStore` Blosc-Zstd3** (8w) | `90.30 MB` (241 files · `1.92×`) | `0.628 s` | `512/512, diff=0` | `353.45 crops/s` (`1.449 s` / P50 `362.09`) | `4.10 s` / `125.02 /s` (`97.7%`) | `98.1% / 100.0% / 100.0%` | `331.3 W / 376.0 W` |
| **`Zarr 3.4.2 LocalStore` Blosc-LZ4** (8w) | `142.78 MB` (241 files · `1.22×`) | `0.270 s` | `512/512, diff=0` | `377.40 crops/s` (`1.357 s` / P50 `380.90`) | `4.09 s` / `125.22 /s` (`97.9%`) | `97.13% / 100.0% / 100.0%` | `333.9 W / 378.0 W` |

*Warm-cache note: With Zarr configured using native multi-file directory `LocalStore`, 8 workers, and 2-slot pinned async prefetch under warm local OS page cache, pure CPU crop decoding across all four backends (`353.45–1,215.56 crops/s`) exceeds the single-GPU A100 heavy `ConvNeXt-Large` (`b=32`) compute ceiling (`127.96 samples/s`), so all four saturate the single GPU (`97.7%–99.2%`, E2E `126.65 / 126.92` vs `125.02 / 125.22 crops/s`, `~1.01×`). The `+54.1%` throughput increase of `ZXIL v2.0.1 Compact` over `v2.0.0` (`881.82` vs `572.18 crops/s`) is strictly pure CPU crop-decode throughput rather than end-to-end single-GPU training speedup. Directly measured advantages of `ZXIL v2.0.1 Compact` in this run are single-file storage (**1 file vs 241 files**), **30.8% smaller storage than Zarr Blosc-Zstd3** (`1.445×` ratio) and **56.2% smaller than Zarr Blosc-LZ4** (`2.285×` ratio), plus **2.49× faster pure CPU crop decoding than Zstd3** and **2.34× faster than LZ4**, while `ZXIL v2.0.1 Fast` (`63.06 MB`, encode `0.268 s`) reaches **1,215.56 crops/s** (3-run P50 **1,282.57 crops/s**, **3.44×** vs Zstd3 and **3.22×** vs LZ4). As expected architectural benefits derived from single-file layout and higher CPU decode headroom (not directly measured in this single-GPU warm-cache table), `ZXIL` avoids multi-file directory overhead and leaves greater CPU and I/O margin on multi-GPU nodes, lighter backbones, or cold/object storage.*

### 4.2 A100 Real 4K 10-Bit 4:2:2 Animation Clip Random Seek (*Cave Lion*, CC BY 4.0 — All-Intra & GOP)

- **Source clip:** Blender Open Movies *Cave Lion* (CC BY 4.0, `06_Cave_Lion_4K_24fps.zxv1`, `3840 × 2160 yuv422p10le`, 24 frames, `796.26 MB` uncompressed raw, `synthetic_content: false`, source slice SHA-256 `881ce6989c53855e...`). All compared files were encoded on-cloud from the exact same 24 decoded frames.
- **Node & stack:** NVIDIA A100-SXM4-40GB (40,960 MiB VRAM, driver `580.82.07`, CUDA `13.0`), 12 vCPU Intel Xeon @ 2.20 GHz, PyTorch `2.14.1+cu130`, PyAV `19.1.0`, `zxcodec 2.0.0` (pre-seal A100 test wheel SHA-256 `c47817e736dc490b08dcc651e5658a94d38ae85f4117a0821f8c9ccd9d16b986`, byte-identical Python sources and `pyzx_core.so` SHA-256 `f799b26d2faa6610d70c1f6bb58314fbf95fdcb18557d1dda7d523a73c9c9d29` to the released wheel `77c70561365c61112c3934d3a84d37d8b57f1a00552fff349cd6321fd19f3046`).
- **Test protocol:** `ConvNeXt-Large` (BF16 + TF32, `384 × 384`, `batch_size = 8`), identical 24-step (192-frame) random seek schedule (`rng_seed = 20261222`, SHA-256 `8ce2c834...`, 3 warmup steps) and identical GPU `yuv422p10le -> bilinear resize(384,384) -> BT.709 TV RGB -> BF16` conversion. ZXV1 ran 8 decode workers while PyAV ran 8 persistent `av.open()` workers × 2 FFmpeg threads (16 decode threads), both with 2-slot pinned async H2D prefetch. Both `HEVC All-Intra` (`keyint=1`) baselines verified `24/24` all-intra keyframes, and RGB BF16 tensor parity between `ZXV1` and lossless `PyAV HEVC All-Intra` verified max abs diff = `0.0`.

| Reader / Reference (All-Intra same-run + prior GOP ref) | Concurrency & Prefetch | Stored Size / Encode | Pixel `max_diff` | Wall Time (192f) | Throughput (% ceiling) | GPU Util (Mean / Med / Peak) | Power (Mean / Peak) | Relative to `ZXV1` |
| :--- | :--- | :--- | :---: | ---: | ---: | :---: | :---: | :--- |
| **Compute ceiling (`b=8`, All-Intra run)** | Resident GPU tensor (no I/O) | `796.26 MB` raw | — | `1.78 s` | `107.95 fps` (`100%`) | `97.92% / 100.0% / 100.0%` | `302.9 W / 323.4 W` | Same-run ceiling (`b=8`) |
| **`ZXV1 v2.0.0` All-Intra Lossless** | `8w` + 2-slot pinned async H2D | **`230.50 MB`** (`3.45×`, enc **`0.469 s`**) | **`0`** (24/24 I) | **`2.01 s`** | **`95.49 fps` (`88.5%`)** | **`91.60% / 95.0% / 97.0%`** | **`289.7 W / 319.0 W`** | **Baseline (`1.00×`)** |
| **`PyAV HEVC All-Intra` Lossless (`keyint=1`)** | `8w × 2T (16T)` + 2-slot pinned H2D | `232.36 MB` (`3.43×`, enc `34.24 s`) | **`0`** (24/24 I) | `48.46 s` | `3.96 fps` (`3.7%`) | `5.17% / 0.0% / 55.0%` | `66.3 W / 181.5 W` | **`ZXV1` is `24.11×` faster & `73.0×` faster encode** |
| **`PyAV HEVC All-Intra` Lossy (`crf=18, keyint=1`)** | `8w × 2T (16T)` + 2-slot pinned H2D | `21.25 MB` (`37.47×`, enc `23.91 s`) | `92` (`42.76 dB`) | `12.35 s` | `15.54 fps` (`14.4%`) | `17.79% / 17.0% / 55.0%` | `95.6 W / 277.5 W` | **`ZXV1` lossless is `6.14×` faster** |
| *Prior ref: `ZXV1 v2.0.0` anchor (`b=8` ceiling `107.87` / `b=64` `133.88`)* | *`8w` + 2-slot pinned async H2D* | *`230.50 MB` (`3.45×`, enc `0.729 s`)* | *`0` (exact)* | *`1.99 s`* | *`96.68 fps` (`89.6%`)* | *`92.93% / 96.0% / 100.0%`* | *`274.7 W / 309.4 W`* | *Prior-run anchor (`1.2%` cross-run delta)* |
| *Prior ref: `PyAV HEVC GOP` Lossless (`keyint=24`)* | *`8w × 2T (16T)` + 2-slot pinned H2D* | *`224.06 MB` (`3.55×`, enc `18.63 s`)* | *`0` (1/24 I)* | *`374.69 s`* | *`0.51 fps` (`0.5%`)* | *`0.61% / 0.0% / 58.0%`* | *`52.1 W / 171.0 W`* | ***`ZXV1` is `188.7×` (`188.67×`) faster (wall ratio)*** |
| *Prior ref: `PyAV HEVC GOP` Lossy (`crf=18, keyint=24`)* | *`8w × 2T (16T)` + 2-slot pinned H2D* | *`13.99 MB` (`56.91×`, enc `11.06 s`)* | *`144` (`42.83 dB`)* | *`76.39 s`* | *`2.51 fps` (`2.3%`)* | *`3.39% / 0.0% / 59.0%`* | *`59.0 W / 168.6 W`* | ***`ZXV1` lossless is `38.5×` (`38.46×`) faster*** |

*Hardware, access-mode & cross-run note: NVIDIA A100 hardware NVDEC does not support 4:2:2 10-bit (`yuv422p10le`) or lossless HEVC decoding, so high-precision 10-bit 4:2:2 training workloads must decode on CPU. The primary apples-to-apples comparisons are the All-Intra (`keyint=1`, 24/24 intra frames) rows where inter-frame GOP seek overhead is eliminated completely: lossless `ZXV1` (`230.50 MB`, encode `0.469 s`, wall `2.01 s`) runs `24.11×` faster than lossless all-intra HEVC (`232.36 MB`, encode `34.24 s`, wall `48.46 s`, `73.0×` faster encode) and `6.14×` faster than lossy `CRF=18` all-intra HEVC (`21.25 MB`, encode `23.91 s`, wall `12.35 s`). The prior-run `keyint=24` GOP rows (`188.7×` / `38.5×`, using the exact same 24-frame slice and random seek schedule against the same-batch `ZXV1` anchor `96.68 fps / 1.986 s`, `1.2%` run-to-run variance) reflect **All-Intra direct frame indexing vs inter-frame GOP dependency CPU decode (container and access-mode difference)** rather than pure compression-algorithm speedup.*

---

## 5. Fuzzing & High-Load Contention Verification

Full exact-source accounting for the 24.08 billion public C99 reference fuzz executions (97.85% header/framing probes + 516.8 million deep full/ROI/Zstd decodes), all 6 published harnesses, 892 minimized corpus file counts, and independent 24-hour local reproduction commands are documented in [Public C99 Reference Decoder Offline Fuzzing Summary](c99-fuzz-summary.md).

| Scope | License | Campaigns | Total executions | Observed crashes |
| :--- | :--- | :--- | ---: | :---: |
| **Public ZXI C99 Reference Decoder — Audited Baseline** (`reference/zxi_c99`) | Apache-2.0 | Audited Windows MSVC ASan (`~10.17B`, round sum) + WSL2 Clang ASan/UBSan/LSan (`2.47B`, exact) | **~12.64 billion** (`12,635,980,854`) | **0** |
| **Public ZXI C99 Reference Decoder — Exact-Source Combined** (`reference/zxi_c99`) | Apache-2.0 | Audited baseline + same-source (`zx_zxi_ref.c` SHA-256 `4e3f9a74...`) extended Windows MSVC ASan run (`11.44B`), `516.8M` deep full/ROI/Zstd decode + `23.56B` header probes | **~24.08 billion** (`24,080,075,808`) | **0** |
| **Proprietary 5-Engine SIMD Decoders** (reported separately) | Proprietary | Offline WSL2 Clang 18 ASan/UBSan/LSan across ZXI/ZXIL, ZXF, ZXV3D, ZXRAW, ZXV1 + 3,120-file malformed regression replay | **36.71 million** (`36,713,565`) + 3,120 replays | **0** |
| **High-Load Contention & UI Endurance** | Desktop | Separate contention runs (Section 5.1 below): 22-worker `88%` CPU CT `96³` ROI (`697.9 p/s`, `78.4%` retained vs `890.27 p/s` idle ref), 12-worker mixed `10 GiB` RAM / disk stress CT encode (`28.95 MiB` peak) & 47MP RAW `read_raw` P99 `143.3 ms`, 16-worker `ZXPlayer` 2 clips × `60.2 s` (`0 / 1,446` `WM_NULL` `> 33.33 ms` per clip), `ZXViewer` 3D 60× scroll P99 `1.13 ms` | Full pass | **0 UI stalls / 0 response timeouts / 0 OOM** |

### 5.1 High-Load Contention & Desktop Interactive Reference Table

To keep denominators explicit, each stress scenario below ran as an independent probe on AMD Ryzen 9 9950X3D (16C/32T, 32 GB RAM, Windows 11):

| Scenario & Stress Conditions | Workload / Format | Loaded Measured Result | Unloaded Reference Baseline | Retention / Pass Gate |
| :--- | :--- | :--- | :--- | :--- |
| **22 Background CPU Workers** (`88.0%` host CPU P50) | 3.01 GB CT `96³×32` ROI · `ZXV3D B48` | **`697.9 patches/s`** (P50 `1.29 ms`, P99 `3.91 ms`) | `890.27 patches/s` (same-build idle probe) | **`78.4%` retained**, `0` faults |
| **22 Background CPU Workers** (`88.0%` host CPU P50) | 3.01 GB CT `96³×32` ROI · `Zarr 3 LZ4` | `113.7 patches/s` (P50 `8.85 ms`, P99 `26.04 ms`) | `239.65 patches/s` (same-build idle probe) | `47.4%` retained |
| **22 Background CPU Workers** (`88.0%` host CPU P50) | 3.01 GB CT `96³×32` ROI · `Zarr 3 Zstd` | `115.8 patches/s` (P50 `9.51 ms`, P99 `11.51 ms`) | `231.64 patches/s` (same-build idle probe) | `50.0%` retained |
| **12 CPU Workers + 10 GiB RAM + Disk Read** (`62.4%` CPU P50, `26.67 GiB` peak RAM, `873.4 MiB/s` disk) | 3.01 GB CT streaming encode (`ZXV3D B48`) | Peak working set **`28.95 MiB`** (`~1%` of volume, P50 `3,463.2 ms`) | 3.01 GB uncompressed source | `0 OOM`, bit-exact |
| **12 CPU Workers + 10 GiB RAM + Disk Read** (`62.4%` CPU P50, `26.67 GiB` peak RAM, `873.4 MiB/s` disk) | 47MP Leica SL2 `.zxraw` Python `read_raw` | P50 `136.5 ms` / **P99 `143.3 ms`** (CLI DNG export P99 `1,550.5 ms`, `241.03 MiB` peak) | Full 47MP 14-bit sensor decode | `0 OOM`, bit-exact |
| **16 Background CPU Workers** (`54.2%` host CPU P50) | `ZXPlayer` 2 clips × `60.2 s` (`20 Hz` hover + seek) | `1,446` `WM_NULL` UI probes/clip: Hover P99 `0.62 / 0.50 ms`, Seek P99 `1.19 / 1.37 ms` | `33.33 ms` frame-budget threshold | **`0 / 1,446`** over `33.33 ms`, `0` stalls |
| **16+ Background CPU Workers** (`82.5%` host CPU P50) | `ZXViewer` 3D `.z3` 60× wheel scroll + 3-axis cuts | UI response P50 `0.11 ms` / **P99 `1.13 ms`** / Max `1.50 ms` | `33.33 ms` frame-budget threshold | `0` over `33.33 ms`, `0` stalls |
| **Interactive Desktop Open** (Windows 11 NVMe) | `ZX-Codec-Battery-CT-Full.z3` (`1.91 GB`, `1,152³`-scale) | **`~0.4 s`** viewer open (header/index + initial center slice, no full-volume decode) | PCIe 5.0 cold slices `XY 7.7 / XZ 29.3 / YZ 79.3 ms` (Section 3.4) | Interactive direct open |
