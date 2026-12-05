# CLI Verification and Host Setup (`ZX-Codec v0.7.0`)

[English Home](../README.md) · [Simplified Chinese](TESTING.zh-CN.md) · [Full Benchmarks](BENCHMARKS.md) · [v0.7.0 Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0)

## 1. Conformance Vector Check (Python Standard Library)

From a repository checkout, verify all four public conformance vectors (`ZXI` 8/16-bit lossless, `ZXV1` 12-bit all-intra video, and `ZXIL` 4-layer workfile) with zero third-party packages:

```powershell
python samples/verify_samples.py
```

It prints `OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) verified.` and exits with code `0`.

## 2. Windows CLI & `pyzx 0.5.0` Check (No Host Plug-in Required)

Runs directly on Windows x64 CPUs with `AVX2` and `F16C`:

1. Verify against [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/SHA256SUMS.txt) and extract [Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-core-sdk-windows-x64.zip).
2. Save [layer-study.zxil](https://raw.githubusercontent.com/7owel/ZX-Codec/main/samples/vectors/layer-study.zxil) into the extracted folder and run in PowerShell:

```powershell
& .\zx.exe info .\layer-study.zxil
& .\zx.exe verify .\layer-study.zxil
```

- `info` prints the `640 × 400` `ZXIL` header, four layer records, and embedded preview metadata.
- `verify` prints `{"verified":true}` and exits with code `0`.
- For Python / PyTorch pipelines, download [`pyzx-0.5.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/pyzx-0.5.0-py3-none-win_amd64.whl) and run `pip install pyzx-0.5.0-py3-none-win_amd64.whl` (requires Python `3.10+` and NumPy `1.24+`).

You can also inspect `.zxi`, `.zxil`, `.zxf`, `.zxraw`, and `.zxp` files locally in **[ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)**.

## 3. Desktop Suite & Host Plug-in Setup

Close Photoshop, Blender, or DaVinci Resolve before installing its plug-in:

- **Desktop Suite & Video Player** — Extract [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-desktop-suite-windows-x64.zip) (`2.2.0`, includes 6 `samples/`) and run `Install-ZXDesktop.cmd` to register the D3D11/D2D Viewer and multicore WIC Explorer thumbnails (`Choose-ZXDesktopDefaults.cmd` opens Windows Default Apps). Extract [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-player-windows-x64.zip) (`2.2.0`) for D3D11-accelerated `.zxv1` / `.mov` playback (pass `--renderer=cpu` to force CPU rendering).
- **QuickLook Spacebar Plug-in** — With QuickLook running, select [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/QuickLook.Plugin.ZX.qlplugin) (`2.2.0`) in Explorer, press Space, click Install, and restart QuickLook for 4096 px zoomable previews and `R`-key rotation.
- **Adobe Photoshop 2026 (`27.4.0`)** — Extract [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/photoshop-zxi-windows-x64.zip) (`ZXI.8bi 0.5.2`) and run `Install.cmd -TargetRoot "<Photoshop Plug-Ins folder>"` for flat `ZXI`, flat `FP32 ZXF2`, and raster-layered `ZXIL` I/O (keep `.psd` / `.psb` masters for masks, adjustment layers, smart objects, or live text).
- **DaVinci Resolve Studio `21.2`** — Extract [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/davinci-resolve-zxv1-windows-x64.zip) (`ZXV1.dvcp 0.5.4`) and run `Install-ResolvePlugin.cmd` to import ZX `.mov` clips or multicore-export native `.zxv1` (including 16-bit Straight Alpha) from Deliver.
- **Blender `5.2.3 LTS`** — Extract [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/blender-zxf-windows-x64.zip) (`ZXF 0.5.3`) and run `Install-BlenderZXF.cmd` to set up multichannel float `.zxf` Compositor I/O in an isolated directory.
