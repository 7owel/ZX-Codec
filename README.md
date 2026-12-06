<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="80" />
  <h1>ZX-Codec 1.0</h1>
  <p>All-intra lossless image and video engine for PyTorch multimodal/robotics training and high-resolution creative workflows.</p>
  <p>
    <a href="README.zh-CN.md"><strong>简体中文</strong></a> ·
    <a href="#quick-install"><strong>Quick Install</strong></a> ·
    <a href="#overview">Benchmark Summary</a> ·
    <a href="#python">Python &amp; PyTorch</a> ·
    <a href="#creator">Creative Plug-ins &amp; Desktop</a> ·
    <a href="#downloads">Downloads</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">Browser Demo (ZX Studio 2.4)</a> ·
    <a href="docs/TECHNICAL_REPORT.md">Technical Report</a> ·
    <a href="docs/BENCHMARKS.md">Full Benchmarks</a>
  </p>
  <p>
    <a href="https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0"><img src="https://img.shields.io/badge/Release-v1.0.0-2EA043?style=flat&logo=github&logoColor=white&labelColor=334155" alt="GitHub Release v1.0.0" /></a>
    <a href="https://pypi.org/project/zx-codec/1.0.0/"><img src="https://img.shields.io/badge/PyPI-zx--codec_1.0.0-006DAD?style=flat&logo=pypi&logoColor=white&labelColor=334155" alt="PyPI zx-codec 1.0.0" /></a>
    <a href="#python"><img src="https://img.shields.io/badge/Platforms-Win_%7C_Linux_x64_%7C_ARM64_%7C_macOS-0284C7?style=flat&logo=python&logoColor=white&labelColor=334155" alt="4-Arch Wheels" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/Specs_%26_Ref-Apache_2.0-D97706?style=flat&logo=apache&logoColor=white&labelColor=334155" alt="Apache-2.0" /></a>
    <a href="https://7owel.github.io/ZX-Codec/demo/"><img src="https://img.shields.io/badge/WebAssembly-ZX_Studio_2.4-654FF0?style=flat&logo=webassembly&logoColor=white&labelColor=334155" alt="ZX Studio 2.4" /></a>
  </p>
</div>

> **Scope & third-party plug-in notice:** ZX-Codec is an **all-intra lossless working format** (similar in role to OpenEXR, TIFF, and all-intra mezzanine video) for local workstations and GPU training clusters. It does not replace lossy web delivery formats such as JPEG, WebP, or AVIF. All host plug-ins below (Photoshop, After Effects, Premiere Pro, Media Encoder, Lightroom Classic, DaVinci Resolve, Blender, Cinema 4D, and ComfyUI) are **unofficial third-party community plug-ins** built against public SDKs and OpenImageIO, with no affiliation or endorsement from Adobe, Blackmagic Design, Blender Foundation, or Maxon.

---

<a id="quick-install"></a>

## Quick Install (`v1.0.0`)

**Option A · Paste into Claude Code, Cursor, Codex, Antigravity, or any local coding agent (recommended — auto-detects your installed creative apps):**

```text
Install ZX-Codec v1.0.0 on this Windows x64 machine. Download zx-install-all-windows-x64.zip and SHA256SUMS.txt from https://github.com/7owel/ZX-Codec/releases/download/v1.0.0, verify the matching SHA-256 entry before extracting. Run Install-ZX-All.cmd -Plan first to detect compatible Photoshop, Premiere Pro, After Effects, Lightroom Classic, Cinema 4D, DaVinci Resolve, Blender, QuickLook, and Python installations. Ask me to close any running host apps before continuing. Then run Install-ZX-All.cmd -WithShowcase -ChooseDefaults to install applicable components, register ZX Viewer and ZX Player, and download verified samples. Report what was installed and where samples are stored. Leave Windows elevation prompts, existing default-app changes, and the final QuickLook step for my confirmation.
```

**Option B · One-line Python / PyTorch prebuilt wheel (Windows x64 / Linux x86-64 / Linux ARM64 / macOS Apple Silicon):**

```sh
pip install zx-codec==1.0.0
```

**Option C · Windows All-in-One ZIP or single-line PowerShell setup:**
Download [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-install-all-windows-x64.zip) (verify against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/SHA256SUMS.txt), extract, and run **`Install-ZX-All.cmd`**; includes `Update-ZX.cmd` and `Uninstall-ZX-All.cmd`), or close running host apps and run in PowerShell:

```powershell
$ErrorActionPreference='Stop'; $zxBase='https://github.com/7owel/ZX-Codec/releases/download/v1.0.0'; $zxName='zx-install-all-windows-x64.zip'; $zxWork=Join-Path ([IO.Path]::GetTempPath()) ('zx-v1.0.0-'+[guid]::NewGuid().ToString('N')); New-Item -ItemType Directory -Path $zxWork | Out-Null; $zxManifest=Join-Path $zxWork 'SHA256SUMS.txt'; $zxZip=Join-Path $zxWork $zxName; Invoke-WebRequest -UseBasicParsing "$zxBase/SHA256SUMS.txt" -OutFile $zxManifest; Invoke-WebRequest -UseBasicParsing "$zxBase/$zxName" -OutFile $zxZip; $zxPattern='^([0-9A-Fa-f]{64})\s+\*?'+[regex]::Escape($zxName)+'$'; $zxLines=@(Get-Content -LiteralPath $zxManifest | Where-Object { $_ -match $zxPattern }); if ($zxLines.Count -ne 1 -or (Get-FileHash -LiteralPath $zxZip -Algorithm SHA256).Hash -ine ($zxLines[0] -split '\s+',2)[0]) { throw 'Setup ZIP checksum verification failed.' }; $zxSetup=Join-Path $zxWork 'setup'; Expand-Archive -LiteralPath $zxZip -DestinationPath $zxSetup; & (Join-Path $zxSetup 'Install-ZX-All.cmd') -WithShowcase; if ($LASTEXITCODE -ne 0) { throw 'Setup reported an incomplete step.' }
```

---

<a id="overview"></a>

## Benchmark Summary (`v1.0.0`)

Prebuilt Python wheels (`pip install zx-codec==1.0.0`) passed multi-process decoding and x64 baseline-dispatch tests on **Apple M2 Pro**, **Arm Neoverse-N2**, **AMD EPYC 7763**, and **Intel Xeon Platinum 8573C**. Every training comparison below verified identical stepwise losses across loaders.

| Workload & Hardware | ZX-Codec `1.0.0` | Baselines | Result |
| :--- | :--- | :--- | :--- |
| **Cloud A100-40GB** · 4K 11-ch Depth+Normal crops (8T) | `ZXF2` **345.1 crops/s** | OpenEXR ZIP `35.0` · Zstd `112.5` crops/s | **9.9× faster (ZIP) · 3.1× (Zstd)** |
| **Cloud A100-40GB** · 2-cam 4K video training (100 steps) | `ZXV1` **11.50 steps/s** | NVDEC `1.05` · PyAV 4T `0.44` steps/s | **10.9× faster (NVDEC) · 26.4× (PyAV)** |
| **Live TLS 1.3 HTTP 206** · HF robot clip / CDN Depth Z | `262.1 KB` / **4 GETs** (`128.9 KB`) | Full file `5.22 MB` / `1.34 MB` | **-94.98% / -90.4% bytes (bit-exact)** |
| **Local RTX 5080 (ViT-B/16)** · 4K 11-ch 3D float (48 steps) | `ZXF2` **83.62 ms/step** (`171.6 MB`) | OpenEXR `188.29 ms` (`681.2 MB`) · Zarr `365.05 ms` | **2.25×–6.79× faster · -74.8% vs EXR** |
| **Local RTX 5080 (ViT-B/16)** · 201.3 MP `512²` crops (64 steps) | `Fast` **54.88** · `Compact` **59.90 ms/step** (`152.8 MB`) | `tifffile` `60.56` · C `libtiff` `63.38` · PNG `2,199.6 ms` | **Ahead of `libtiff` (40.1× vs PNG) · `Compact` -45.2%** |
| **Local RTX 5080 (ALOHA 4-cam, 2,800f)** · Seek & 4K train | **0.88 ms** seek · 3-view 4K **98.58 ms/step** | HEVC `2.75 ms` · NVDEC `38.48 ms` (4K `1,696.8 ms/step`) | **3.1×–43.8× seek · 17.2× faster 4K train** |
| **Photoshop 2026 (3rd-party plug-in)** · 201.3 MP P3 photo | `ZXI Fast` **0.93 s** save · **0.66 s** open (`101.55 MB`) | PNG-6 `13.78 s` (`179.4 MB`) · TIFF ZIP `41.06 s` (`190.1 MB`) | **14.8×–44.2× faster save · -43.4% to -46.6%** |
| **AE / PR / Resolve / Blender / Lightroom (3rd-party)** | 4K 120f write **0.61–1.17 s** · Blender Z **4.14 ms** | EXR ZIP `43.49 ms` (`59.0 MB`) · Uncompressed DNG `6.29 MB` | **10.5× faster Z read · -78.6% raw archive** |

> **Technical Report & Interactive Demos:** [ZX Codec 1.0 Technical Report (English PDF)](docs/ZX-Codec-1.0-Technical-Report.pdf) · [Web Edition](https://7owel.github.io/ZX-Codec/report/) · [Chinese PDF Edition](docs/ZX-Codec-1.0-Technical-Report.zh-CN.pdf) · [Open ZX Studio 2.4](https://7owel.github.io/ZX-Codec/demo/) · [Photoshop 201.3 MP Timing Demo](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html)

---

<a id="python"></a>

## Python & PyTorch Data Engine

Prebuilt native C++20 wheels are available for **Windows x64, Linux x86-64, Linux ARM64, and macOS Apple Silicon** with zero static TLS conflicts, decoding directly into aligned NumPy arrays and PyTorch tensors:

```sh
pip install zx-codec==1.0.0
```

<p align="center">
  <img src="assets/v100-pypi-motion.en.webp" alt="PyPI zx-codec 1.0.0 HTTPS 206 Selective Range Slicing and 4-Camera Pinned GPU Ring Showcase" width="960" />
</p>

<p align="center">
  <img src="assets/v100-pypi-ai-engine.en.png" alt="ZX-Codec v1.0.0 4-Arch PyPI and Multimodal Training Data Engine Benchmarks" width="960" />
</p>

```python
import zxcodec as zx
from zxcodec import torch_io

# Read a single FP32 pass without decoding the remaining 10 channels
depth_z = zx.read_hdr("passes_4k_11ch.zxf", channels=["Z"], threads=4)["Z"]

# Read a 512x512 crop directly from a 201.3 MP image without full-canvas decode
patch = zx.read_roi("sunset_201mp.zxil", 1024, 2048, 512, 512)

# Fetch selected float passes over HTTPS 206 in 4 range requests
with zx.open_zxf_companion(cdn_zxf_url) as remote_hdr:
    rgbd = remote_hdr.read_channels(["Z", "N.X", "N.Y", "N.Z"])

# Multi-camera video prefetcher using a reusable pinned-memory ring buffer
dataset = torch_io.MultiCameraVideoDataset(
    {"high": "cam_high.zxv1", "low": "cam_low.zxv1", "left": "left.zxv1", "right": "right.zxv1"},
    workers=16,
)
with torch_io.PinnedVideoPrefetcher(dataset, batch_size=4, device="cuda") as loader:
    for batch in loader:
        pass
```

- **Physical ALOHA 4-Camera Robotics (`1.0.0` wheel)**: All 2,800 frames (8,400 planes) across four cameras matched byte for byte. On RTX 5080, median synchronized 4-camera random seek took **0.88 ms** with `ZXV1`, **2.75 ms** with lossless all-intra `HEVC PyAV`, **1.68 ms** with lossy `AV1 PyAV`, and **38.48 ms** with host-routed `NVDEC`. Across 525 ViT-B/16 action-regression steps, `ZXV1` finished in **33.25 s** (`0` new pinned allocations in epochs 2–3) vs **109.75 s** for `NVDEC` (matching CPU `PyAV` at `32.59 s` where `640×480` compute dominates).
- **Live Public TLS 1.3 HTTPS `206` Slicing (`1.0.0`)**: Cold reads of depth, three normals, or all four from a `ZXF2 v2` companion on GitHub's release CDN each issued **4 HTTPS GETs** (`128.9 KB`, `550.0 KB`, and `677.8 KB` vs `1.34 MB` full file — **-90.4%** for Depth Z), matching all `1,703,936` FP32 values bit for bit. Four slices plus probe on a Hugging Face robot video saved **94.98%** of payload bytes (in that single small-file run, full GET took `2.17 s` vs `2.72 s` ranged including redirects).
- **Local RTX 5080 Training Arenas (`zx-codec 1.0.0`)**: ViT-B/16 runs matched every stepwise loss (`diff = 0.0`). On 4K 11-ch float plates, `ZXF2` reached **83.62 ms/step** (vs OpenEXR **188.29 ms**, Zarr **365.05 ms**, WebDataset **567.58 ms**); on 201.3 MP `8×512²` random crops, `ZXIL Fast` took **54.88 ms/step** and `Compact` **59.90 ms/step** (ahead of `tifffile` **60.56 ms**, C `libtiff` **63.38 ms**, and full `PNG` **2,199.61 ms**); on three-view 4K video, `ZXV1` took **98.58 ms/step** (vs `PyAV GOP1` **636.98 ms** and host-routed `NVDEC GOP1` **1,696.78 ms**).
- **Cloud A100 Throughput & Trade-offs**: On a shared A100-40GB at 8 threads, `ZXF2` delivered **345.09 crops/s** for 4K Depth+Normals (vs OpenEXR ZIP **34.96** and Zstd **112.51**; at 1 thread, uncompressed `NPY` led at `869.20` vs `99.16`). On two-view 4K 100-step training, `ZXV1` reached **11.50 steps/s** (vs host-routed `NVDEC` **1.05** and `PyAV 4T` **0.44**). On mixed-size 4-thread cloud crops, native `libtiff` (`647.55 crops/s`) led generic `ZXIL` (`465.51`), while the dedicated 8-crop batch API reached `731.25 / 1,066.70 crops/s` (4/8T) on `224²` coordinates.

---

<a id="creator"></a>

## Creative Host Plug-ins & Windows Desktop Tools

<p align="center">
  <img src="assets/v100-creator-motion.en.webp" alt="Photoshop 2026 201.3 MP Save Timing and 4K Straight Alpha I/O Showcase" width="960" />
</p>

<p align="center">
  <img src="assets/v100-creator-suite.en.png" alt="ZX-Codec v1.0.0 Creative Host Plug-ins and Desktop GPU Suite Overview" width="960" />
</p>

- **Supported Hosts & Desktop Integration**: The All-in-One setup detects compatible installations of **Photoshop (2023+), After Effects, Premiere Pro, Media Encoder, Lightroom Classic, DaVinci Resolve (18+), Blender (4.2+), Cinema 4D (2025/2026), QuickLook, and Python**, registers the bilingual **`ZX Viewer`** and **`ZX Player`** (technical HUD hidden by default; toggle with `I` or right-click), and adds Explorer right-click converters (`.zxraw -> .dng` for Camera Raw, `.zxv1 -> ProRes 4444 .mov` for CapCut/NLEs).

- **Python / PyTorch (PyPI `1.0.0`)**: `pip install zx-codec==1.0.0`

- **Extensions & package manifests**: [ComfyUI Nodes](ComfyUI-ZX-Codec/) · [Blender Extension Repo](extensions/index.json) · [WinGet Manifest](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/7owel.ZXCodec.installer.yaml) · [Scoop Manifest](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-codec.scoop.json)

- **Photoshop 2026 (`ZXI.8bi 1.0.0`)**: On one `201.3 MP` (`12288 × 16384` RGB8 Display P3, exact 632 B ICC) photograph in-host, `ZXI Fast` saved in **0.93 s** (`101.55 MB`, reopen **0.66 s**) and `ZXI Compact` in **1.01 s** (`101.53 MB`, reopen **0.66 s**), compared with built-in `PNG-6` at **13.78 s** (`179.44 MB`) and `TIFF ZIP` at **41.06 s** (`190.12 MB`). Multi-layer `ZXIL High` occupied `513.5 KB` on a 5-layer 16-bit file vs `5.70 MB` for `PSD` (**-91.0%**; `PSD` saved faster at `95 ms` vs `652 ms`), and `218.49 MB` on an `8K` 7-layer 16-bit file vs `367.78 MB` for `PSD` (**-40.6%**; `PSD` saved faster at `5.83 s` vs `7.98 s`).
- **AE / PR / Resolve & 3D/Photo Hosts (`1.0.0`)**: Writing 120 preloaded 4K frames through the Resolve SDK took **607.39 ms** (`Edit 4:2:2`, `197.6 fps`), **902.75 ms** (`Grade 4:4:4`), and **1,173.13 ms** (16-bit `Straight Alpha` preserving hidden RGB). After Effects 2025 passed live 7-asset import and Straight Alpha + 24-bit stereo PCM verification; Blender 4.2–5.3 `.zxf` read single-channel `Depth Z` in **4.14 ms** (vs `43.49 ms` for OpenEXR ZIP); Lightroom Classic `.zxraw` shrank uncompressed camera DNGs by **78.6%** (byte-exact), while compressed camera DNGs preserved all sensor values and metadata by default (`+7.36%` size; use `--preserve-exact-container` for original file bytes).
- **Bilingual Desktop Suite & ZX Studio 2.4**: `ZX Viewer` (**0.38 ms** median D3D11 zoom frame on 201.3 MP) and `ZX Player` hide the technical HUD by default, auto-select English or Simplified Chinese from OS locale, and provide right-click update checks; `ZX Studio 2.4` runs in-browser via WebAssembly with HDR channel, tile-pyramid, byte-shuffle, and residual inspection.

<a id="downloads"></a>

### Individual Downloads (`v1.0.0`)

> Verify binary downloads against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/SHA256SUMS.txt). Host-specific steps are covered in the [Verification Guide](docs/TESTING.md).

| Software / Use Case | Component | Direct Download | Notes |
| --- | --- | --- | --- |
| Windows x64 All-in-One Setup | All-in-One Setup | [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-install-all-windows-x64.zip) | Auto-detect compatible hosts and install plug-ins, viewer/player, and update/uninstall scripts. |
| **Showcase Samples Pack** | Showcase Samples | [`zx-showcase-samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-showcase-samples.zip) | Sample media for the desktop viewer and host plug-ins. |
| **Windows Viewer & Explorer Thumbnails** | Desktop Suite 1.0.0 | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-desktop-suite-windows-x64.zip) | D3D11/D2D bilingual viewer, WIC thumbnails, and Explorer shell converters. |
| **Windows Standalone Video Player** | ZX Player 1.0.0 | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-player-windows-x64.zip) | D3D11 GPU-accelerated .zxv1 / .mov player with clean HUD and 16-bit Alpha. |
| **QuickLook Spacebar Preview** | QuickLook 1.0.0 | [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/QuickLook.Plugin.ZX.qlplugin) | Press Space on this file while QuickLook is running to install; supports high-res preview and rotation |
| Adobe Photoshop (2023+) | ZXI.8bi 1.0.0 | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/photoshop-zxi-windows-x64.zip) | Third-party plug-in for flat ZXI, planar FP32 ZXF2, and multi-layer ZXIL. |
| DaVinci Resolve (18+) | ZXV1.dvcp 1.0.0 | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/davinci-resolve-zxv1-windows-x64.zip) | Read ZX MOV and write native Edit 4:2:2, Grade 4:4:4, and 16-bit Straight Alpha. |
| Blender (OIIO standalone) | ZXF 1.0.0 | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/blender-zxf-windows-x64.zip) | Multi-channel float .zxf compositor and image I/O bundle. |
| **CLI Tools & C SDK** | Core SDK 1.0.0 | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-core-sdk-windows-x64.zip) | `zx.exe`, `zxi-tile.exe`, `zxihdr.exe`, `zxraw.exe`, `zxv1.exe`, plus C ABI headers and libraries |
| **Offline Browser Studio** | ZX Studio | [`zx-studio-wasm-2.4.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-studio-wasm-2.4.zip) | Local WebAssembly image comparison, pixel loupe, HDR channels, and layer preview |
| After Effects & Premiere Pro | MediaCore & AEIO 1.0.0 | [`adobe-video-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/adobe-video-zx-windows-x64.zip) | Native 4K ZXV1 import/export (16-bit Straight Alpha + dual PCM) and 201 MP stills. |
| Lightroom Classic | ZX.lrplugin 1.0.0 | [`lightroom-zx-plugin.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/lightroom-zx-plugin.zip) | Color-managed export and lossless .zxraw <-> .dng raw archive round-trips. |
| Cinema 4D (2025/2026) | C4D Adapter 1.0.0 | [`cinema4d-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/cinema4d-zx-windows-x64.zip) | Windows image and multi-channel float adapter. |
| ComfyUI | ComfyUI Nodes 1.0.0 | [`ComfyUI-ZX-Codec.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/ComfyUI-ZX-Codec.zip) | 8 custom nodes for local I/O, layered PS, Blender HDR, and remote reads. |
| Blender 4.2–5.3+ Extension | Blender Extension 1.0.0 | [`zx_codec-1.0.0-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx_codec-1.0.0-windows-x64.zip) | Install from disk; Blender 4.2+ image I/O and 5.2/5.3 compositor AOV passes. |
| Cloud A100 Benchmark Notebook | Jupyter Notebook | [`ZX-A100-Industry-Benchmark-v1.ipynb`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/ZX-A100-Industry-Benchmark-v1.ipynb) | Reproduce cloud benchmarks with the matching Linux x86-64 wheel. |
| Python Wheel · Windows x64 | zx-codec 1.0.0 | [`zx_codec-1.0.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx_codec-1.0.0-py3-none-win_amd64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.0). |
| Python Wheel · Linux x86-64 | zx-codec 1.0.0 | [`zx_codec-1.0.0-py3-none-manylinux_2_28_x86_64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx_codec-1.0.0-py3-none-manylinux_2_28_x86_64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.0). |
| Python Wheel · Linux ARM64 | zx-codec 1.0.0 | [`zx_codec-1.0.0-py3-none-manylinux_2_28_aarch64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx_codec-1.0.0-py3-none-manylinux_2_28_aarch64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.0). |
| Python Wheel · macOS ARM64 | zx-codec 1.0.0 | [`zx_codec-1.0.0-py3-none-macosx_11_0_arm64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx_codec-1.0.0-py3-none-macosx_11_0_arm64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.0). |
| Checksums | SHA-256 | [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/SHA256SUMS.txt) | SHA-256 digests for all 26 release attachments. |

<details>
<summary>Package manager & extension index metadata files (WinGet / Scoop / Blender, 6 files)</summary>

[`7owel.ZXCodec.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/7owel.ZXCodec.yaml) · [`7owel.ZXCodec.installer.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/7owel.ZXCodec.installer.yaml) · [`7owel.ZXCodec.locale.en-US.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/7owel.ZXCodec.locale.en-US.yaml) · [`7owel.ZXCodec.locale.zh-CN.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/7owel.ZXCodec.locale.zh-CN.yaml) · [`zx-codec.scoop.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/zx-codec.scoop.json) · [`blender-extensions-index.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.0/blender-extensions-index.json)

</details>

---

## Licensing, Scope Boundaries & Runtime Requirements

- **Open-Core Licensing**: Bilingual format specifications, conformance vectors, the C++20 strip reference ([`reference/zxi-strip`](reference/zxi-strip/README.md)), the FFmpeg 8.0.1 bridge ([`reference/ffmpeg`](reference/ffmpeg/README.md)), and benchmark scripts are released under **[Apache-2.0](LICENSE)**. Prebuilt four-platform Python wheels and all desktop/creator plug-ins are free to download; the multicore SIMD production encoder trunk remains closed-source.
- **Workflow boundaries**: Multi-layer `ZXIL` preserves raster pixels, two-level layer groups, offsets, visibility, and 23 blend modes; keep `.psd` / `.psb` for live editable text, vector masks, adjustment layers, or smart objects. All-intra lossless video uses more storage than lossy AV1/MP4 and targets internal compositing and training pipelines.
- All four sealed 1.0.0 wheels installed and passed on architecture-matched GitHub-hosted runners (run 47610080626): Apple M2 Pro on macos-15 (38 passed, 2 CUDA skipped), Arm Neoverse-N2 on ubuntu-24.04-arm (38/2), AMD EPYC 7763 on ubuntu-latest (38/2), and Intel Xeon Platinum 8573C on windows-latest (37/3 including fork). All four passed four-process concurrent decoding, and both x64 runners also passed baseline instruction fallback.
- Photoshop 2026 (27.4), After Effects 2025, DaVinci Resolve 21.2, Blender 5.2, Windows Viewer/Player, and Explorer shell verbs were installed and verified live on Windows 11. Premiere Pro and Media Encoder share the same MediaCore plug-ins verified across 50 load/unload churn cycles; Lightroom Classic (ZX.lrplugin) passed 8/16-bit 4-colorspace ICC round-trips and camera DNG archiving (6.29 MB uncompressed DNG -> 1.35 MB, -78.61%, 12.58M sensor values exact; 11.90 MB compressed DNG -> 12.78 MB); Cinema 4D 2026 was installed and passed native RGBA8/16 and 8-channel FP32 round-trips (in-GUI click testing skipped without an active commercial license). All host integrations are unofficial third-party community plug-ins.
- Ranked training tables include only stepwise loss-verified paths. See [Full Benchmarks](docs/BENCHMARKS.md) and the [Technical Report](docs/TECHNICAL_REPORT.md).

<details>
<summary>Hardware requirements, test conditions, and repository guide</summary>

- **Runtime environment**: Windows 10 / 11 x64 (desktop apps prefer native Direct3D 11 across NVIDIA, AMD, and Intel GPUs with automatic CPU fallback); Python package requires Python 3.10+ and NumPy 1.24+.
- **Test platform**: Windows 11 x64 (AMD Ryzen 9 9950X3D, 16C/32T, NVIDIA GeForce RTX 5080); CLI ProRes baselines use CPU-only `FFmpeg prores_ks` on the same machine and do not represent Apple Silicon hardware media-engine timings.
- **Documentation**: [Technical Report](docs/TECHNICAL_REPORT.md) · [Full Benchmarks](docs/BENCHMARKS.md) · [Installation & Verification](docs/TESTING.md) · [Format Specs & Reference Code](docs/public-updates.md) · [Distribution & Notices](docs/distribution.md) · [Roadmap](ROADMAP.md) · [Changelog](CHANGELOG.md) · [Issues](https://github.com/7owel/ZX-Codec/issues)

</details>
