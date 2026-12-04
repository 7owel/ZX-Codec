<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="76" />
  <h1>ZX-Codec</h1>
  <p>Lossless image and all-intra video codecs and host plug-ins for Photoshop, Blender, and DaVinci Resolve</p>
  <p>
    <a href="README.zh-CN.md">简体中文</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">Web Demo (ZX Studio)</a> ·
    <a href="#downloads">Downloads</a> ·
    <a href="docs/TESTING.md">Verification Guide</a> ·
    <a href="docs/BENCHMARKS.md">Benchmarks</a> ·
    <a href="docs/public-updates.md#english">Specs and Reference Source</a>
  </p>
</div>

## Overview

ZX-Codec is a self-contained suite of local image/video formats and production plug-ins (Windows x64, `AVX2/F16C`) built to reduce save, open, and scrub wait times and shrink workfile storage:

- **`ZXI` / `ZXIL` (Photoshop 2026)**: Flat and raster-layered lossless images. Saves a `201.3 MP` photo in **1.35 s** (vs 13.12 s for PNG and 40.86 s for TIFF ZIP) at **43.6% smaller** size than PNG, with `512 × 512` tile pyramids for region-of-interest decoding.
- **`ZXF` (Blender 5.2)**: Multichannel `FP16 / FP32 / UINT32` lossless render passes. **30.3% smaller** than OpenEXR ZIP on 4K 11-channel plates, **2.13× faster** full 4-core reads (**8.78×** on single channel `R`), and **230.8 ms** 4-core writes (vs 308.9 ms for EXR ZIP).
- **`ZX-RAW` (CLI / SDK / Desktop Viewer)**: Lossless camera Bayer DNG archiving. Smaller than 4-phase JPEG XL `e7` across all 17 tested camera models with **4.45× faster** 4-core decoding.
- **`ZXV1` (DaVinci Resolve 21.2 / FFmpeg 8.0 / Standalone Player)**: Windows all-intra 10-bit `4:2:2` / `4:4:4` and lossless 16-bit Straight Alpha video intermediates.

<p align="center">
  <img src="assets/photoshop-motion.en.webp" alt="Photoshop 2026 201.3 MP lossless save comparison" width="860" />
</p>

<p align="center">
  <sub><a href="https://7owel.github.io/ZX-Codec/demo/">Try in browser (ZX Studio 2.3)</a> · <a href="https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html">Interactive save, reopen, and size view</a></sub>
</p>

## Downloads (`v0.6.1` · Windows x64)

<a name="downloads"></a>

All archives, the Python wheel, and [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/SHA256SUMS.txt) are available on **[v0.6.1 Releases](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1)**:

| Host / Use Case | Package | Version and Contents |
| --- | --- | --- |
| **Adobe Photoshop 2026** | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/photoshop-zxi-windows-x64.zip) | `ZXI.8bi 0.5.1`: flat `ZXI` and raster-layer `ZXIL` I/O, sample, and JSX scripts |
| **Blender 5.2.3** | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/blender-zxf-windows-x64.zip) | `ZXF 0.5.3`: Compositor `Node` menu multichannel float pass import/export |
| **DaVinci Resolve Studio 21.2** | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/davinci-resolve-zxv1-windows-x64.zip) | `ZXV1.dvcp 0.5.3`: 4-profile ZX MOV import, auto 16-bit Straight Alpha, native `.zxv1` export |
| **Standalone Video Player** | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-player-windows-x64.zip) | `ZX Player 2.2`: `.zxv1` / `.mov` playback, multi-track PCM switch, 4 alpha modes |
| **Windows Explorer and QuickLook** | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-desktop-suite-windows-x64.zip) | `Desktop Suite 2.2`: standalone viewer, WIC Explorer thumbnails, and QuickLook plug-in |
| **CLI Tools and C SDK** | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-core-sdk-windows-x64.zip) | `Core SDK 2.3`: `zx`, `zxi-tile`, `zxihdr`, `zxraw`, `zxv1`, and `zphoto` CLIs plus C libs |
| **Python / NumPy Bindings** | [`pyzx-0.4.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/pyzx-0.4.0-py3-none-win_amd64.whl) | `pyzx 0.4.0`: direct NumPy read/write for tiles, HDR passes, RAW, and video (Python 3.10+) |

## Benchmark Summary

Measured on Windows 11 x64 (AMD Ryzen 9 9950X3D) on idle pinned physical cores. Detailed per-sample tables and charts are in **[Full Benchmarks](docs/BENCHMARKS.md)**.

| Workflow and Input | ZX-Codec | Baseline Peer |
| --- | --- | --- |
| **Photoshop Flat Lossless** (`201.3 MP` RGB8, full ICC) | `ZXI Fast`: **101.52 MB** · Save **1.35 s** / Reopen **924 ms** | PNG: **180.11 MB** · Save 13.12 s / Reopen 1.66 s<br>TIFF ZIP: **179.40 MB** · Save 40.86 s / Reopen 1.47 s |
| **201.3 MP Tile Pyramid** (`12288×16384` RGB8, 4 cores) | `ZXIL Compact`: **152.80 MB** · Write **1.09 s** · `1024²` ROI **4.56 ms** (`Fast` **0.71 ms**) | LibTIFF 4.7.1 Zstd-9: **259.92 MB** · ROI 2.20 ms<br>LibTIFF 4.7.1 Zlib-6: **276.30 MB** · ROI 5.62 ms |
| **Multichannel Float Passes** (`4K` 11-ch FP16/32, 4 cores) | `ZXF2 0.5.3`: **41.11 MB** · Single `R` **7.72 ms** · Full read **53.72 ms** · Write **230.8 ms** | OpenEXR ZIP (Blender OIIO): **59.00 MB** · `R` 67.79 ms · Full read 114.32 ms · Write 308.9 ms |
| **Camera Bayer RAW** (13 primary DNGs, 4 cores) | `ZX-RAW Compact`: **125.26 MB** pure Bayer · Decode **0.91 s** (17/17 smaller incl. 4 blind models) | 4-phase JPEG XL `0.13.0 e7`: **132.72 MB** · Decode 4.05 s |
| **4K 10-bit All-Intra Video** (5 × 120-frame `4:4:4` clips) | `ZXV1 Grade`: **2,898.6 MB** · 4T encode **2.75–6.23 s** · 1T cold seek **38–39 ms** | Software ProRes 4444 (`prores_ks`): **3,270.3 MB** · Encode 23.1–86.0 s · Seek 239–275 ms |

## Scope and Limitations

- **Photoshop `.zxil` Layer Scope**: Plug-in `0.5.1` reads and writes unlocked raster pixel layers and four blend modes (`Normal` / `Multiply` / `Screen` / `Overlay`); keep `.psd` / `.psb` masters alongside `.zxil` for layer masks, adjustment layers, smart objects, live text, or layer groups.
- **Video Premise and Resolve Export**: ProRes timings above compare Windows x64 CPU software codecs (`FFmpeg prores_ks`) and do not represent Apple Silicon hardware ProRes Media Engine speed. Because Resolve’s built-in QuickTime writer restricts private video FourCCs, export native `.zxv1` in Deliver and remux losslessly to `.mov` via `zxv1.exe mux-mov`.
- **Experimental Modules**: `zx-core-sdk` includes the experimental lossy photography CLI `zphoto.exe` (see [Full Benchmarks §5](docs/BENCHMARKS.md#5-zx-photo-lossy-photography-experimental-module)); long-GOP inter-frame video remains frozen outside releases.

## License and Documentation

- Reference code under [`reference/`](reference/) (cross-platform `zxi-strip` CMake implementation and `FFmpeg 8.0.1` patch) and [`samples/`](samples/) is licensed under [Apache-2.0](LICENSE); prebuilt release archives bundle per-component third-party notices (see [Distribution and Licensing](docs/distribution.md#english)).
- Documentation: [Verification Guide](docs/TESTING.md) · [Full Benchmarks](docs/BENCHMARKS.md) · [Specs and Repository Layout](docs/public-updates.md#english) · [Roadmap](ROADMAP.md#english) · [Changelog](CHANGELOG.md) · [Issues](https://github.com/7owel/ZX-Codec/issues)
