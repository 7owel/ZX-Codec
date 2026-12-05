<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="76" />
  <h1>ZX-Codec</h1>
  <p>Multicore and GPU-accelerated lossless image &amp; all-intra video suite for Photoshop, DaVinci Resolve, Blender, and Windows — paired with an on-demand, borrowed-buffer data engine (<code>pyzx 0.5.0</code>) for PyTorch multimodal training</p>
  <p>
    <a href="README.zh-CN.md"><strong>简体中文</strong></a> ·
    <a href="#quick-install">Quick Install</a> ·
    <a href="#downloads">Downloads</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">Web Demo (ZX Studio)</a> ·
    <a href="docs/BENCHMARKS.md">Benchmarks</a> ·
    <a href="docs/TESTING.md">Verification Guide</a>
  </p>
</div>

<a id="quick-install"></a>

## Quick Install

[Download the Windows x64 setup kit](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-install-all-windows-x64.zip). Verify it against the published checksum, extract it, then double-click `Install-ZX-All.cmd`.

**Option A. Copy into Claude Code, Cursor, Codex, Antigravity, or another local agent.**

```text
Install ZX-Codec v0.7.0 on this Windows x64 PC. Download zx-install-all-windows-x64.zip and SHA256SUMS.txt from https://github.com/7owel/ZX-Codec/releases/download/v0.7.0. Verify the ZIP against its exact checksum entry before extracting it. Run Install-ZX-All.cmd -Plan to detect compatible Photoshop, DaVinci Resolve, Blender, QuickLook and Python. Have me close any open host before updating its plug-in. Run Install-ZX-All.cmd -WithShowcase -ChooseDefaults to install the detected components, register ZX Viewer and Player, and download the verified showcase. Tell me what installed and where the showcase is. Leave Windows UAC, any existing default app changes and the final QuickLook confirmation to me.
```

**Option B. Install from PowerShell.** Close the host apps you want to update, then run this line.

```powershell
$ErrorActionPreference='Stop'; $zxBase='https://github.com/7owel/ZX-Codec/releases/download/v0.7.0'; $zxName='zx-install-all-windows-x64.zip'; $zxWork=Join-Path ([IO.Path]::GetTempPath()) ('zx-v0.7.0-'+[guid]::NewGuid().ToString('N')); New-Item -ItemType Directory -Path $zxWork | Out-Null; $zxManifest=Join-Path $zxWork 'SHA256SUMS.txt'; $zxZip=Join-Path $zxWork $zxName; Invoke-WebRequest -UseBasicParsing "$zxBase/SHA256SUMS.txt" -OutFile $zxManifest; Invoke-WebRequest -UseBasicParsing "$zxBase/$zxName" -OutFile $zxZip; $zxPattern='^([0-9A-Fa-f]{64})\s+\*?'+[regex]::Escape($zxName)+'$'; $zxLines=@(Get-Content -LiteralPath $zxManifest | Where-Object { $_ -match $zxPattern }); if ($zxLines.Count -ne 1 -or (Get-FileHash -LiteralPath $zxZip -Algorithm SHA256).Hash -ine ($zxLines[0] -split '\s+',2)[0]) { throw 'Setup ZIP checksum verification failed.' }; $zxSetup=Join-Path $zxWork 'setup'; Expand-Archive -LiteralPath $zxZip -DestinationPath $zxSetup; & (Join-Path $zxSetup 'Install-ZX-All.cmd') -WithShowcase; if ($LASTEXITCODE -ne 0) { throw 'Setup reported an incomplete step.' }
```

Use `-Plan` to preview setup or `-ChooseDefaults` to open Windows Default apps. Move any older `ZXI-*.8bi` outside Photoshop’s Plug-Ins folder before updating. See the [setup guide](docs/TESTING.md#1-windows-setup-kit) for the Blender launcher and QuickLook installation.

<a id="downloads"></a>

### Individual Downloads (`v0.7.0`)

> `Desktop Suite`, `ZX Player`, and `ZX Studio` all bundle a `samples/` directory with ready-to-open photos and videos (including Straight Alpha and dual PCM audio) so you can double-click test files immediately after setup. Grab `zx-showcase-samples.zip` for full 201 MP photography, multichannel 3D passes, and a 4K 4:4:4 video clip. Verify archives against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/SHA256SUMS.txt).

| Target / Workflow | Component | Direct Download | Notes |
| --- | --- | --- | --- |
| **Showcase Media Pack** | Showcase Samples | [`zx-showcase-samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-showcase-samples.zip) | Upright high-MP photography, 3D float `.zxf`, layered P3 `.zxil`, and 4K 4:4:4 `.zxv1` |
| **Windows Image Viewer & Thumbnails** | Desktop Suite `2.2.0` | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-desktop-suite-windows-x64.zip) | D3D11/D2D Viewer + multicore WIC thumbnails + QuickLook plug-in (includes five samples) |
| **Windows Video Player** | ZX Player `2.2.0` | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-player-windows-x64.zip) | D3D11 auto-accelerated `.zxv1` / `.mov` playback (12/16-bit Straight Alpha & CPU fallback) |
| **QuickLook Spacebar Plug-in** | QuickLook `2.2.0` | [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/QuickLook.Plugin.ZX.qlplugin) | Select in Explorer and press Space with QuickLook running; 4096 px preview + `R` rotate |
| **Adobe Photoshop 2026 (`27.4`)** | `ZXI.8bi 0.5.2` | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/photoshop-zxi-windows-x64.zip) | Flat `ZXI` / flat `FP32 ZXF2` and layered `ZXIL` I/O (includes 5-layer P3 sample & JSX scripts) |
| **DaVinci Resolve Studio `21.2`** | `ZXV1.dvcp 0.5.4` | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/davinci-resolve-zxv1-windows-x64.zip) | Reads ZX `.mov` and multicore-exports native `.zxv1` (`Edit 4:2:2`, `Grade 4:4:4`, 16-bit Alpha) |
| **Blender `5.2.3 LTS`** | `ZXF 0.5.3` | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/blender-zxf-windows-x64.zip) | 32-thread multichannel float `.zxf` Compositor I/O built against Blender's OIIO 3.1 |
| **Python `3.10+` / PyTorch Engine** | `pyzx 0.5.0` | [`pyzx-0.5.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/pyzx-0.5.0-py3-none-win_amd64.whl) | Random video frame seek, selective HDR channel read, tiled ROI crops & borrowed NumPy I/O |
| **CLI Tools & C SDK** | Core SDK `2.3` | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-core-sdk-windows-x64.zip) | `zx.exe`, `zxi-tile.exe`, `zxihdr.exe`, `zxraw.exe`, `zxv1.exe` & C ABI v2 headers/libs |
| **Offline Browser Studio** | ZX Studio `2.3` | [`zx-studio-wasm-2.3.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-studio-wasm-2.3.zip) | Local WebAssembly pixel loupe, AOV viewer, and layer inspector (includes `samples/`) |

---

## Tier 1: Creator Host Plug-ins, GPU Desktop Suite & Mobile Hardware

<p align="center">
  <img src="assets/v070-creator-suite.en.png" alt="ZX-Codec v0.7.0 Creator Host Plug-ins and Windows GPU Suite Overview" width="960" />
</p>

<p align="center">
  <img src="assets/photoshop-motion.en.webp" alt="Photoshop 2026 save comparison on a 201.3 MP photo" width="960" />
</p>

<p align="center">
  <sub><a href="https://7owel.github.io/ZX-Codec/demo/">Try ZX Studio 2.3 in Your Browser</a> · <a href="https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html">Interactive Photoshop 201.3 MP Timing Comparison</a></sub>
</p>

- **Photoshop 2026 (`27.4.0` · `ZXI.8bi 0.5.2`)**: On a single-session real-host save of a `201.3 MP` (`12288 × 16384` RGB8 Display P3, full 632 B ICC preserved) photograph, `ZXI Fast` saves in **1.41 s** (`101.55 MB`) and `ZXI Compact` in **1.59 s** (`101.53 MB`, reopen **0.85 s**), compared to **13.91 s** (`179.44 MB`) for PNG and **41.26 s** (`190.12 MB`) for TIFF ZIP (**43.4%** and **46.6%** smaller). Layered `ZXIL High` is smaller than tight-bounds PSD/PSB ZIP across all **6/6** 8/16-bit test projects (**6×–38×** faster `1024²` viewport reads), preserving two-level layer groups, 23 standard blend modes, and flat `FP32` float roundtrips.
- **DaVinci Resolve Studio `21.2` (`ZXV1.dvcp 0.5.4`)**: Multicore single-pass SDK export on UHD `3840 × 2160` 120-frame sequences drops from `8.02–8.62 s` (`0.5.3`) to **0.99 s** on `Edit 4:2:2` (**8.1×** faster), **1.86 s** on `Grade 4:4:4` (**4.6×** faster), and **2.40 s** on 16-bit lossless Straight Alpha (**3.4×** faster).
- **Blender `5.2.3 LTS` (`ZXF2 0.5.3`)**: Compresses a 4K 11-channel mixed `FP16/FP32/UINT32` VFX render plate to **41.11 MB** (**30.3%** smaller than OpenEXR ZIP at `59.00 MB`, and smaller across all `48/48` lossless EXR cells). In a separate pyzx run, selective `FP32` Depth `Z` read takes **4.14 ms** vs `43.49 ms` for OpenEXR ZIP (**10.5×** faster), while 32-thread full-plate writes drop from `241.4 ms` to **111.7 ms** (**2.16×** faster).
- **Windows Multicore WIC & D3D11 Viewer / Player (`Desktop 2.2` & `Player 2.2`)**: With D3D11 + Direct2D tiled GPU rendering, `ZX Viewer` cuts `201.3 MP` interactive zoom frame median from `10.76 ms` (CPU GDI) to **0.38 ms** (application processing throughput 1,474 frames/s, peak working set cut from `698 MiB` to **238 MiB**; initial window display `262 ms`). Windows WIC decodes the full `201.3 MP` image in **171.8 ms** (**7.8×** faster) and a first local ROI in **2.83 ms** (**467×** faster). `ZX Player` plays 4K/30 12-bit Straight Alpha on D3D11 at **6.13 ms** median (`Edit 4:2:2` `6.77 ms`, `Grade 4:4:4 HLG` `8.56 ms`) with zero dropped frames.
- **Android 17 Real Device (Snapdragon `arm64-v8a` NEON)**: Under Balanced mode (95% battery, 34.2 °C) across 6 alternating runs on a `12.66 MP` (`4144 × 3056` RGB8, full sRGB ICC) photograph, `ZXI` saves (including `fsync`) in **72.6 ms** and reopens to `Bitmap` in **83.8 ms** at **27.00 MB**, outpacing mobile lossless `libjxl` fast (`129.9 ms` save, `120.3 ms` reopen, `27.54 MB`).

---

## Tier 2: Multimodal AI Data Engine (`pyzx 0.5.0`) & Fixed-Core Benchmarks

<p align="center">
  <img src="assets/v070-ai-multimodal.en.png" alt="pyzx 0.5.0 Multimodal AI Training and On-Demand Data Engine Benchmarks" width="960" />
</p>

`pyzx 0.5.0` decodes directly into naturally aligned, contiguous NumPy / PyTorch CPU tensors in-process with zero temporary files or helper subprocesses:

```python
import pyzx

planes = pyzx.read_video_frame("clip_4k10b.zxv1", 30, threads=4)
depth_z = pyzx.read_hdr("passes_4k.zxf", channels=["Z"], threads=4)["Z"]
patch = pyzx.read_roi("sunset_201mp.zxil", 1024, 2048, 512, 512)
stream = pyzx.encode_zxi(patch, preset="fast", threads=4)
rebuilt = pyzx.decode_zxi(stream, threads=4)
```

- [pyzx data access measurements](docs/BENCHMARKS.md) cover random 4K frame access, 201 MP crops and named 4K depth channels. Each comparison retains the measured bytes or file sizes.
- **Fixed-Core Head-to-Head Codec Baselines** (full tables in **[docs/BENCHMARKS.md](docs/BENCHMARKS.md)**):
  - **`ZX-RAW` Camera Bayer Lossless Archive**: Smaller than 4-phase `JPEG XL 0.13.0 e7` across all **17/17** cameras (13 primary + 4 unseen models) and **4.45×** faster 4-core decoding across the 13 primary samples.
  - **`ZXV1 Grade 4:4:4` CPU Software Baseline**: **11.4%** smaller across five 4K 10-bit clips than `FFmpeg prores_ks` ProRes 4444 with **6.2×–7.2×** faster 1T cold frame seeking.

---

## Scope Notes & System Requirements

- **Photoshop Layered Scope**: `ZXIL` preserves raster pixel layers, two-level layer groups, lock states, visibility/offsets, and 23 standard blend modes bit-for-bit. Keep `.psd` or `.psb` masters for documents relying on layer masks, adjustment layers, smart objects, or live editable text.
- **Video Container Workflow**: DaVinci Resolve exports native all-intra `.zxv1` streams from Deliver; run `zxv1.exe mux-mov` from Core SDK to repackage into QuickTime `.mov` without re-encoding. Long-GOP inter-frame distribution codecs are outside the scope of ZX-Codec.

<details>
<summary>Hardware Requirements, Measurement Premises &amp; Repository Links</summary>

- **Runtime Requirements**: Windows 10 / 11 x64 CPU with `AVX2` and `F16C`. `ZX Viewer` and `ZX Player` prefer `Direct3D 11` when available with automatic CPU fallback. `pyzx 0.5.0` requires Python `3.10+` and NumPy `1.24+`.
- **Benchmark Premise**: Desktop benchmarks ran on Windows 11 x64 (AMD Ryzen 9 9950X3D, 16C/32T, NVIDIA GeForce RTX 5080). Command-line ProRes baselines measure Windows CPU software `FFmpeg prores_ks` at matched 10-bit `4:4:4` sampling and do not represent Apple Silicon hardware ProRes Media Engine throughput.
- **Documentation &amp; Specs**: [Full Benchmarks](docs/BENCHMARKS.md) · [Verification &amp; Setup Guide](docs/TESTING.md) · [Specifications &amp; Reference Code](docs/public-updates.md#english) · [Distribution &amp; Licensing](docs/distribution.md#english) · [Roadmap](ROADMAP.md#english) · [Changelog](CHANGELOG.md) · [Issues](https://github.com/7owel/ZX-Codec/issues)

</details>
