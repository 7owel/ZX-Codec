<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="80" />
  <h1>ZX-Codec 1.0</h1>
  <p>All-intra image and video engine for PyTorch multimodal/robotics training and high-resolution creative workflows (lossless stills/HDR/RAW/16-bit Alpha plus near-lossless grading profiles).</p>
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
    <a href="https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1"><img src="https://img.shields.io/badge/Release-v1.0.1-2EA043?style=flat&logo=github&logoColor=white&labelColor=334155" alt="GitHub Release v1.0.1" /></a>
    <a href="https://pypi.org/project/zx-codec/1.0.1/"><img src="https://img.shields.io/badge/PyPI-zx--codec_1.0.1-006DAD?style=flat&logo=pypi&logoColor=white&labelColor=334155" alt="PyPI zx-codec 1.0.1" /></a>
    <a href="#python"><img src="https://img.shields.io/badge/Platforms-Win_%7C_Linux_x64_%7C_ARM64_%7C_macOS-0284C7?style=flat&logo=python&logoColor=white&labelColor=334155" alt="4-Platform Wheels (x86-64 + ARM64)" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/Specs_%26_Ref-Apache_2.0-D97706?style=flat&logo=apache&logoColor=white&labelColor=334155" alt="Apache-2.0" /></a>
    <a href="https://7owel.github.io/ZX-Codec/demo/"><img src="https://img.shields.io/badge/WebAssembly-ZX_Studio_2.4-654FF0?style=flat&logo=webassembly&logoColor=white&labelColor=334155" alt="ZX Studio 2.4" /></a>
  </p>
</div>

> **Scope & third-party plug-in notice:** ZX-Codec provides **lossless image, multichannel float HDR, camera RAW, and 16-bit Straight Alpha working formats** (`ZXI`, `ZXIL`, `ZXF2`, `ZX-RAW`, `ZXV1` lossless/Straight16) plus near-lossless all-intra grading (`Grade444`) and lossy `ZX-Photo` desktop previews for local workstations and GPU training clusters. It does not replace lossy web delivery formats such as JPEG, WebP, or AVIF. All host plug-ins below (Photoshop, After Effects, Premiere Pro, Media Encoder, Lightroom Classic, DaVinci Resolve, Blender, Cinema 4D, and ComfyUI) are **unofficial third-party community plug-ins** built against public SDKs and OpenImageIO, with no affiliation or endorsement from Adobe, Blackmagic Design, Blender Foundation, or Maxon.

---

<a id="quick-install"></a>

## Quick Install (`v1.0.1`)

**Option A · Paste into Claude Code, Cursor, Codex, Antigravity, or any local coding agent (recommended — auto-detects your installed creative apps):**

```text
Install ZX-Codec v1.0.1 on this Windows x64 machine. Browse https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1 and download https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip and https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt, then verify the matching SHA-256 entry before extracting. Run Install-ZX-All.cmd -Plan first to detect compatible Photoshop, Premiere Pro, After Effects, Lightroom Classic, Cinema 4D, DaVinci Resolve, Blender, QuickLook, and Python installations. Ask me to close any running host apps before continuing. Then run Install-ZX-All.cmd -WithShowcase -ChooseDefaults to install applicable components, register ZX Viewer and ZX Player, and download verified samples. Report what was installed and where samples are stored. Leave Windows elevation prompts, existing default-app changes, and the final QuickLook step for my confirmation.
```

**Option B · One-line Python / PyTorch prebuilt wheel (4 platform/architecture targets: Windows x64 / Linux x86-64 / Linux ARM64 / macOS Apple Silicon):**

```sh
pip install zx-codec==1.0.1
```

**Option C · Windows All-in-One ZIP or single-line PowerShell setup:**
Download [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip) (verify against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt), extract, and run **`Install-ZX-All.cmd`**; includes `Update-ZX.cmd` and `Uninstall-ZX-All.cmd`), or close running host apps and run in PowerShell (automatically removes its temporary folder when finished):

```powershell
$ErrorActionPreference='Stop'; $zxBase='https://github.com/7owel/ZX-Codec/releases/download/v1.0.1'; $zxName='zx-install-all-windows-x64.zip'; $zxWork=Join-Path ([IO.Path]::GetTempPath()) ('zx-v1.0.1-'+[guid]::NewGuid().ToString('N')); New-Item -ItemType Directory -Path $zxWork | Out-Null; try { $zxManifest=Join-Path $zxWork 'SHA256SUMS.txt'; $zxZip=Join-Path $zxWork $zxName; Invoke-WebRequest -UseBasicParsing "$zxBase/SHA256SUMS.txt" -OutFile $zxManifest; Invoke-WebRequest -UseBasicParsing "$zxBase/$zxName" -OutFile $zxZip; $zxPattern='^([0-9A-Fa-f]{64})\s+\*?'+[regex]::Escape($zxName)+'$'; $zxLines=@(Get-Content -LiteralPath $zxManifest | Where-Object { $_ -match $zxPattern }); if ($zxLines.Count -ne 1 -or (Get-FileHash -LiteralPath $zxZip -Algorithm SHA256).Hash -ine ($zxLines[0] -split '\s+',2)[0]) { throw 'Setup ZIP checksum verification failed.' }; $zxSetup=Join-Path $zxWork 'setup'; Expand-Archive -LiteralPath $zxZip -DestinationPath $zxSetup; & (Join-Path $zxSetup 'Install-ZX-All.cmd') -WithShowcase; if ($LASTEXITCODE -ne 0) { throw 'Setup reported an incomplete step.' } } finally { if (Test-Path -LiteralPath $zxWork) { Remove-Item -LiteralPath $zxWork -Recurse -Force -ErrorAction SilentlyContinue } }
```

---

<a id="overview"></a>

## Benchmark Summary

Sealed native libraries for all four platform/architecture targets (`pip install zx-codec==1.0.1`) passed multi-process decoding and x64 baseline-dispatch checks in pre-release private hosted validation on **Apple M2 Pro**, **Arm Neoverse-N2**, **AMD EPYC 7763**, and **Intel Xeon Platinum 8573C** (and run publicly via `.github/workflows/verify-wheels.yml` on release). Every training comparison below verified identical stepwise losses across loaders; build versions and caveats are stated per row.

| Workload, Hardware & Measured Build | ZX-Codec | Listed Baselines | Measured Comparison |
| :--- | :--- | :--- | :--- |
| **Cloud A100-40GB** · 4K 11-ch Depth+Normal crops, 8T *(historical `0.6.0` wheel)* | `ZXF2` **345.1 crops/s** (`1T: 99.2`) | EXR ZIP `35.0` · Zstd `112.5` · `1T NPY 869.2` | **9.9× vs ZIP · 3.1× vs Zstd** *(1T NPY faster)* |
| **Cloud A100-40GB** · 2-cam synthetic 4K training, 100 steps *(historical `0.6.0` wheel)* | `ZXV1` **11.50 steps/s** | Host-routed NVDEC `1.05` · PyAV 4T `0.44` steps/s | **10.9× vs NVDEC · 26.4× vs PyAV 4T** |
| **Live TLS 1.3 HTTP 206** · GitHub CDN `ZXF2 v2` companion *(`1.0.0`, 2 URL API calls + 4 GETs)* | Depth Z **128.9 KB** · 4-ch `677.8 KB` | Full `ZXF2` `1.34 MB` (`425,984` / `1,703,936` FP32) | **-90.4% bytes for Depth Z (bit-exact)** |
| **Live TLS 1.3 HTTP 206** · Hugging Face robot MP4 *(`0.8.0`, probe + 4 slices)* | `262.1 KB` (`2.72 s` strict) | Full MP4 `5.22 MB` (`2.17 s` single GET) | **-94.98% payload** *(full GET faster on small file)* |
| **Local RTX 5080 (ViT-B/16)** · 4K 11-ch 3D float, 48 steps *(`1.0.0` runtime)* | `ZXF2` **83.62 ms/step** (`171.6 MB`) | Native EXR `188.29 ms` (`681.2 MB`) · Zarr `365.05 ms` · WebDataset* `567.58 ms` | **2.25× EXR · 4.37× Zarr · 6.79× WebDataset\*** |
| **Local RTX 5080 (ViT-B/16)** · 201.3 MP `8×512²` crops, 64 steps *(`1.0.0` runtime)* | `Fast` **54.88** · `Compact` **59.90 ms/step** (`152.8 MB`) | `tifffile` `60.56` · C `libtiff` `63.38` · PNG `2,199.6 ms` | **Ahead of `libtiff` (40.1× PNG) · `Compact` -45.2%** |
| **Local RTX 5080 (Physical ALOHA)** · 4-cam `640×480`, 2,800f, 525 steps *(`1.0.0` runtime)* | Seek **0.88 ms** · Train **33.25 s** | HEVC PyAV `2.75 ms / 32.59 s` · AV1 `1.68 ms / 32.23 s` · NVDEC `38.48 ms / 109.75 s` | **1.9×–43.8× seek · 3.30× train vs NVDEC** |
| **Local RTX 5080 (3-View Synthetic 4K)** · 120f/view pan, 48 steps *(`1.0.0` runtime)* | `ZXV1` **98.58 ms/step** (`121.7 cam-fps`) | PyAV GOP1 `636.98 ms/step` · Host-routed NVDEC `1,696.78 ms/step` | **6.46× vs PyAV · 17.21× vs host NVDEC** |
| **Photoshop 2026 (3rd-party `ZXI.8bi`)** · 201.3 MP P3 flat photo *(`1.0.0` host build)* | `ZXI Fast` **0.93 s** save · **0.66 s** open (`101.55 MB`) | PNG-6 `13.78 s` (`179.4 MB`) · TIFF ZIP `41.06 s` (`190.1 MB`) | **14.8×–44.2× faster save · -43.4% to -46.6%** |
| **Resolve SDK / Blender / Lightroom (3rd-party)** · separate verified scopes | Resolve SDK 4K 120f **0.61–1.17 s** · Blender Z **4.14 ms** *(pre-1.0)* | EXR ZIP `43.49 ms` · Uncompressed DNG `6.29 MB` -> `1.35 MB` | **197.6 fps SDK write · 10.5× Z · -78.6% raw** |

*\*WebDataset HDR step writes, reads, and deletes a temporary EXR file per step. `1.0.1` Python wheels reuse the byte-identical `1.0.0` native libraries. Full conditions and unfavorable cases are in [docs/BENCHMARKS.md](docs/BENCHMARKS.md).*

> **Technical Report & Interactive Demos:** [ZX Codec 1.0 Technical Report (English PDF)](docs/ZX-Codec-1.0-Technical-Report.pdf) · [Web Edition](https://7owel.github.io/ZX-Codec/report/) · [Chinese PDF Edition](docs/ZX-Codec-1.0-Technical-Report.zh-CN.pdf) · [Open ZX Studio 2.4](https://7owel.github.io/ZX-Codec/demo/) · [Photoshop 201.3 MP Save Timing Replay](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html)

---

<a id="python"></a>

## Python & PyTorch Data Engine

Prebuilt native C++20 wheels are available for **Windows x64, Linux x86-64, Linux ARM64, and macOS Apple Silicon** (4 platform/architecture targets across x86-64 and ARM64) with zero static TLS conflicts, decoding directly into aligned NumPy arrays and PyTorch CPU/pinned tensors:

```sh
pip install zx-codec==1.0.1
```

<p align="center">
  <img src="assets/v100-pypi-motion.en.webp" alt="PyPI zx-codec 1.0.1 HTTPS 206 Selective Range Slicing and 4-Camera Pinned Ring Buffer Showcase" width="960" />
</p>

<p align="center">
  <img src="assets/v100-pypi-ai-engine.en.png" alt="ZX-Codec v1.0.1 4-Platform PyPI and Multimodal Training Data Engine Benchmarks" width="960" />
</p>

```python
import zxcodec as zx
from zxcodec import torch_io

# Read a single FP32 pass without decoding the remaining 10 channels
depth_z = zx.read_hdr("passes_4k_11ch.zxf", channels=["Z"], threads=4)["Z"]

# Read a 512x512 crop directly from a 201.3 MP image without full-canvas decode
patch = zx.read_roi("sunset_201mp.zxil", 1024, 2048, 512, 512)

# Fetch selected float passes from a ZXF2 v2 companion over HTTPS 206 in 4 range requests
with zx.open_zxf_companion(companion_url) as reader:
    depth_normals = reader.read(["Z", "N.X", "N.Y", "N.Z"])

# Multi-camera video prefetcher using a reusable pinned host ring buffer + async CUDA copy
dataset = torch_io.MultiCameraVideoDataset(
    {"high": "cam_high.zxv1", "low": "cam_low.zxv1", "left": "left.zxv1", "right": "right.zxv1"},
    workers=16,
)
with torch_io.PinnedVideoPrefetcher(dataset, batch_size=4, device="cuda") as loader:
    for batch in loader:
        pass
```

- **Physical ALOHA 4-Camera Robotics (640 × 480, `1.0.0` wheel)**: All 2,800 frames (8,400 planes) across four cameras matched the source AV1 decoded planes byte for byte. On RTX 5080, warm-cache median synchronized 4-camera random seek took **0.88 ms** (`0.879 ms`) with `ZXV1`, **2.75 ms** with lossless all-intra `HEVC PyAV`, **1.68 ms** with lossy `AV1 PyAV`, and **38.48 ms** with host-routed `NVDEC`. Across 525 ViT-B/16 action-regression steps, `ZXV1` finished in **33.25 s** (`0` new pinned host allocations in epochs 2–3, with async H2D copies to CUDA) vs **109.75 s** for `NVDEC` (matching CPU `PyAV` at `32.59 s` / `32.23 s` where `640×480` compute dominates).
- **Live Public TLS 1.3 HTTPS `206` Slicing (two separate tests)**: (1) On `1.0.0` after 2 signed-URL API calls, cold reads from a `ZXF2 v2` companion on GitHub's release CDN each issued **4 HTTP 206 GETs** (Depth Z `128.9 KB` for `425,984` exact FP32 values, **-90.4%** vs `1.34 MB` original; 3 normals `550.0 KB` / `1,277,952` values; all 4 `677.8 KB` / `1,703,936` values). (2) On `0.8.0`, 1-byte probe plus four slices on a Hugging Face robot clip saved **94.98%** of payload bytes (`262.1 KB` vs `5.22 MB`; on that small file with redirects, strict ranged took `2.718 s` vs `2.173 s` full GET).
- **Local RTX 5080 Training Arenas (`1.0.0` wheel; native lib unchanged in `1.0.1`)**: ViT-B/16 runs matched every stepwise loss (`diff = 0.0`). On 4K 11-ch float plates, `ZXF2` reached **83.62 ms/step** (`2.25×` vs native OpenEXR **188.29 ms**, `4.37×` vs Zarr **365.05 ms**, `6.79×` vs temp-file WebDataset adapter **567.58 ms**); on 201.3 MP `8×512²` random crops, `ZXIL Fast` took **54.88 ms/step** and `Compact` **59.90 ms/step** (ahead of `tifffile` **60.56 ms**, C `libtiff` **63.38 ms**, and full `PNG` **2,199.61 ms**); on three-view synthetic 4K pan video, `ZXV1` took **98.58 ms/step** (`6.46×` vs `PyAV GOP1` **636.98 ms**, `17.21×` vs host-routed `NVDEC GOP1` **1,696.78 ms**).
- **Cloud A100 Historical Throughput & Trade-offs (historical `0.6.0` wheel)**: On a shared A100-40GB at 8 threads, `ZXF2` delivered **345.09 crops/s** for 4K Depth+Normals (vs OpenEXR ZIP **34.96** and Zstd **112.51**; at 1 thread, uncompressed `NPY` led at `869.20` vs `99.16`). On two-view synthetic 4K 100-step training, `ZXV1` reached **11.50 steps/s** (vs host-routed `NVDEC` **1.05** and `PyAV 4T` **0.44**). On mixed-size 4-thread cloud crops, native `libtiff` (`647.55 crops/s`) led generic `ZXIL` (`465.51`), while the dedicated 8-crop batch API reached `731.25 / 1,066.70 crops/s` (4/8T) on `224²` coordinates. Note: measured on the historical `0.6.0` Linux build; a same-protocol `1.0.x` A100 re-run is pending.

---

<a id="creator"></a>

## Creative Host Plug-ins & Windows Desktop Tools

<p align="center">
  <img src="assets/v100-creator-motion.en.webp" alt="Photoshop 2026 201.3 MP Verified Save Timing Replay and DaVinci Resolve SDK 4K Alpha Showcase" width="960" />
</p>

<p align="center">
  <img src="assets/v100-creator-suite.en.png" alt="ZX-Codec v1.0.1 Creative Host Plug-ins and Desktop GPU Suite Overview" width="960" />
</p>

- **Supported Hosts & Desktop Integration**: The All-in-One setup detects compatible installations of **Photoshop (2023+), After Effects, Premiere Pro, Media Encoder, Lightroom Classic, DaVinci Resolve (18+), Blender (4.2+ extension; standalone OIIO sandbox for Blender 5.2), Cinema 4D (2025/2026), QuickLook, and Python**, registers the bilingual **`ZX Viewer`** and **`ZX Player`** (technical HUD hidden by default; toggle with `I` or right-click), and adds Explorer right-click converters (`.zxraw -> .dng` for Camera Raw, `.zxv1 -> ProRes 4444 .mov` requiring FFmpeg with `prores_ks` on `PATH`).

- **Python / PyTorch (PyPI `1.0.1`)**: `pip install zx-codec==1.0.1`

- **Extensions & package manifests**: [ComfyUI Nodes](ComfyUI-ZX-Codec/) · [Blender Extension Repo](extensions/index.json) · [WinGet Manifest](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.installer.yaml) · [Scoop Manifest](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-codec.scoop.json)

- **Photoshop 2026 (`ZXI.8bi 1.0.0` host build)**: On one `201.3 MP` (`12288 × 16384` RGB8 Display P3, exact 632 B ICC) photograph in-host, `ZXI Fast` saved in **0.93 s** (`101.55 MB`, reopen **0.66 s**) and `ZXI Compact` in **1.01 s** (`101.53 MB`, reopen **0.66 s**), compared with built-in `PNG-6` at **13.78 s** (`179.44 MB`) and `TIFF ZIP` at **41.06 s** (`190.12 MB`). Multi-layer `ZXIL High` occupied `513.5 KB` on a 5-layer 16-bit file vs `5.70 MB` for `PSD` (**-91.0%**; `PSD` saved faster at `95 ms` vs `652 ms`), and `218.49 MB` on an `8K` 7-layer 16-bit file vs `367.78 MB` for `PSD` (**-40.6%**; `PSD` saved faster at `5.83 s` vs `7.98 s`).
- **Resolve SDK Preloaded Writes, AE 2025 & 3D/Photo Hosts (by verified scope)**: Writing 120 preloaded 4K frames through the Resolve `1.0.0` SDK took **607.39 ms** (`Edit 4:2:2`, `197.6 fps`), **902.75 ms** (`Grade 4:4:4`), and **1,173.13 ms** (16-bit `Straight Alpha` preserving hidden RGB). After Effects 2025 passed live 7-fixture import (including a 1080p 30 fps 60-frame Straight Alpha clip and single 24-bit stereo PCM track) and render-template enumeration; Blender 5.2/5.3 read all 11 channels in headless sessions (historical pre-1.0 `Depth Z` read **4.14 ms** vs `43.49 ms` for OpenEXR ZIP); Lightroom Classic test rig shrank uncompressed camera DNGs by **78.6%** (byte-exact; compressed DNGs preserve all sensor values/tags at `+7.36%`, or use `--preserve-exact-container` for original bytes); Cinema 4D 2026 passed native adapter round-trips.
- **Bilingual Desktop Suite, Safe Maintenance & ZX Studio 2.4**: `ZX Viewer` (**0.38 ms** historical pre-1.0 median D3D11 zoom frame on 201.3 MP) and `ZX Player` hide the technical HUD by default and auto-select English or Simplified Chinese from OS locale. `v1.0.1` adds hash-verified uninstall protection (preserving independent installs and user-added files), scope-preserving updater with incomplete-component retry, and `ZX Studio 2.4` HDR alpha mode controls, JPEG sRGB disclosure, and clean error state reset.

<a id="downloads"></a>

### Individual Downloads (`v1.0.1`)

> Verify binary downloads against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt) (Windows binaries are currently unsigned; macOS ARM64 binaries are ad-hoc signed). Host-specific steps are covered in the [Verification Guide](docs/TESTING.md).

| Software / Use Case | Component | Direct Download | Notes |
| --- | --- | --- | --- |
| Windows x64 All-in-One Setup | All-in-One Setup | [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip) | Auto-detect compatible hosts and install plug-ins, viewer/player, and scoped update/uninstall scripts. |
| **Showcase Samples Pack** | Showcase Samples | [`zx-showcase-samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-showcase-samples.zip) | Sample media for the desktop viewer and host plug-ins. |
| **Windows Viewer & Explorer Thumbnails** | Desktop Suite 1.0.1 | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-desktop-suite-windows-x64.zip) | D3D11/D2D bilingual viewer, per-user WIC thumbnails, and Explorer shell converters (ProRes export requires FFmpeg with prores_ks on PATH). |
| **Windows Standalone Video Player** | ZX Player 1.0.1 | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-player-windows-x64.zip) | D3D11 GPU-accelerated .zxv1 / .mov player with clean HUD and 16-bit Alpha. |
| **QuickLook Spacebar Preview** | QuickLook 1.0.1 | [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/QuickLook.Plugin.ZX.qlplugin) | Press Space on this file while QuickLook is running to install; supports high-res preview and rotation |
| Adobe Photoshop (2023+) | ZXI.8bi 1.0.1 | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/photoshop-zxi-windows-x64.zip) | Third-party plug-in for flat ZXI, planar FP32 ZXF2, and multi-layer ZXIL. |
| DaVinci Resolve (18+) | ZXV1.dvcp 1.0.1 | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/davinci-resolve-zxv1-windows-x64.zip) | Read ZX MOV and write native Edit 4:2:2, Grade 4:4:4, and 16-bit Straight Alpha. |
| Blender (OIIO standalone) | ZXF 1.0.1 | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/blender-zxf-windows-x64.zip) | Multi-channel float .zxf compositor and image I/O bundle (requires matching host OIIO DLLs and MSVC runtime). |
| **CLI Tools & C SDK** | Core SDK 1.0.1 | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-core-sdk-windows-x64.zip) | Six-format CLIs, C/C++ ABI libs, and FFmpeg 8.0.1 bridge libraries (zxv1_capi / zx_ffhdr / zx-ffphoto + 3 headers). |
| **Offline Browser Studio** | ZX Studio | [`zx-studio-wasm-2.4.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-studio-wasm-2.4.zip) | Local WebAssembly image comparison, pixel loupe, HDR channels, and layer preview |
| After Effects & Premiere Pro | MediaCore & AEIO 1.0.1 | [`adobe-video-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/adobe-video-zx-windows-x64.zip) | Native ZXV1 import/export (16-bit Straight Alpha + 24-bit PCM audio) and 201 MP stills. |
| Lightroom Classic | ZX.lrplugin 1.0.1 | [`lightroom-zx-plugin.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/lightroom-zx-plugin.zip) | Color-managed export and lossless .zxraw <-> .dng raw archive round-trips. |
| Cinema 4D (2025/2026) | C4D Adapter 1.0.1 | [`cinema4d-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/cinema4d-zx-windows-x64.zip) | Windows image and multi-channel float adapter. |
| ComfyUI | ComfyUI Nodes 1.0.1 | [`ComfyUI-ZX-Codec.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/ComfyUI-ZX-Codec.zip) | 8 custom nodes for local I/O, layered PS, Blender HDR batches, and remote reads. |
| Blender 4.2–5.3+ Extension | Blender Extension 1.0.1 | [`zx_codec-1.0.1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-windows-x64.zip) | Install from disk; Blender 4.2+ image I/O and 5.2/5.3 compositor AOV passes. |
| Cloud A100 Benchmark Notebook | Jupyter Notebook | [`ZX-A100-Industry-Benchmark-v1.ipynb`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/ZX-A100-Industry-Benchmark-v1.ipynb) | Reproduce cloud benchmarks with the matching Linux x86-64 wheel. |
| Python Wheel · Windows x64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-win_amd64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.1). |
| Python Wheel · Linux x86-64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.1). |
| Python Wheel · Linux ARM64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.1). |
| Python Wheel · macOS ARM64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl) | Prebuilt native wheel (or install directly via pip install zx-codec==1.0.1). |
| Checksums | SHA-256 | [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt) | SHA-256 digests for all 26 release attachments. |

<details>
<summary>Package manager & extension index metadata files (WinGet / Scoop / Blender, 6 files)</summary>

[`7owel.ZXCodec.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.yaml) · [`7owel.ZXCodec.installer.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.installer.yaml) · [`7owel.ZXCodec.locale.en-US.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.locale.en-US.yaml) · [`7owel.ZXCodec.locale.zh-CN.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.locale.zh-CN.yaml) · [`zx-codec.scoop.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-codec.scoop.json) · [`blender-extensions-index.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/blender-extensions-index.json)

</details>

---

## Licensing, Scope Boundaries & Runtime Requirements

- **Open-Core Licensing**: Bilingual format specifications, conformance vectors, the C++20 strip reference ([`reference/zxi-strip`](reference/zxi-strip/README.md)), the FFmpeg 8.0.1 bridge ([`reference/ffmpeg`](reference/ffmpeg/README.md)), and public scripts are released under **[Apache-2.0](LICENSE)**. Prebuilt four-platform Python wheels and all desktop/creator plug-ins are free to download and use as closed-source binaries; see [Distribution & Licensing](docs/distribution.md) for binary, showcase media, and third-party terms.
- **Workflow boundaries**: Multi-layer `ZXIL` preserves raster pixels, two-level layer groups, offsets, visibility, and 23 blend modes; keep `.psd` / `.psb` for live editable text, vector masks, adjustment layers, or smart objects. All-intra lossless video uses more storage than lossy AV1/MP4 and targets internal compositing and training pipelines.
- The sealed native libraries for all four platform/architecture targets (reused byte-for-byte in 1.0.1 wheels with updated package metadata and docs) passed pre-release private GitHub-hosted runner validation (not a public Actions URL): Apple M2 Pro on macos-15 (38 passed, 2 CUDA skipped), Arm Neoverse-N2 on ubuntu-24.04-arm (38/2), AMD EPYC 7763 on ubuntu-latest (38/2), and Intel Xeon Platinum 8573C on windows-latest (37/3 including fork). All four passed four-process concurrent decoding, and both x64 runners also passed baseline instruction fallback. The public `.github/workflows/verify-wheels.yml` workflow verifies released wheels on `release.published` or manual dispatch.
- Photoshop 2026 (27.4), After Effects 2025 (7-fixture import and template enumeration), DaVinci Resolve 21.2 (SDK preloaded writes and MOV import), Blender 5.2/5.3 (headless multi-channel reads), Windows Viewer/Player, and Explorer shell verbs were verified on Windows 11. Premiere Pro and Media Encoder share the same MediaCore plug-ins verified across 50 load/unload churn cycles; Lightroom Classic (ZX.lrplugin) passed test-rig 8/16-bit 4-colorspace ICC round-trips and camera DNG archiving (6.29 MB uncompressed DNG -> 1.35 MB, -78.6%, 12.58M sensor values exact; 11.90 MB compressed DNG -> 12.78 MB); Cinema 4D 2026 passed native adapter RGBA8/16 and 8-channel FP32 round-trips (in-GUI click testing skipped without an active commercial license). All host integrations are unofficial third-party community plug-ins.
- Ranked training tables include only stepwise loss-verified paths. See [Full Benchmarks](docs/BENCHMARKS.md) and the [Technical Report](docs/TECHNICAL_REPORT.md).

<details>
<summary>Hardware requirements, test conditions, and repository guide</summary>

- **Runtime environment**: Windows 10 / 11 x64 (desktop apps prefer native Direct3D 11 across NVIDIA, AMD, and Intel GPUs with automatic CPU fallback); Python package requires Python 3.10+ and NumPy 1.24+.
- **Test platform**: Windows 11 x64 (AMD Ryzen 9 9950X3D, 16C/32T, NVIDIA GeForce RTX 5080); CLI ProRes baselines use CPU-only `FFmpeg prores_ks` on the same machine and do not represent Apple Silicon hardware media-engine timings.
- **Documentation**: [Technical Report](docs/TECHNICAL_REPORT.md) · [Full Benchmarks](docs/BENCHMARKS.md) · [Installation & Verification](docs/TESTING.md) · [Format Specs & Reference Code](docs/public-updates.md) · [Distribution & Notices](docs/distribution.md) · [Roadmap](ROADMAP.md) · [Changelog](CHANGELOG.md) · [Issues](https://github.com/7owel/ZX-Codec/issues)

</details>
