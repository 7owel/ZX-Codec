# CLI Verification and Host Setup (`ZX-Codec v0.6.1`)

[English Home](../README.md) · [简体中文](TESTING.zh-CN.md) · [Full Benchmarks](BENCHMARKS.md) · [v0.6.1 Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1)

## 1. Conformance Vector Check (Python 3.14+ Standard Library)

From a repository checkout, verify all four public conformance vectors (`ZXI` 8/16-bit lossless, `ZXV1` 12-bit all-intra video, and `ZXIL` 4-layer workfile) with zero third-party packages:

```powershell
python samples/verify_samples.py
```

It prints `OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) verified.` and exits with code `0`.

## 2. Windows CLI Check (No Host Plug-in Install)

Runs directly from the extracted folder on Windows x64 CPUs with `AVX2` and `F16C`:

1. Download and extract [Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-core-sdk-windows-x64.zip).
2. Save [layer-study.zxil](https://raw.githubusercontent.com/7owel/ZX-Codec/main/samples/vectors/layer-study.zxil) into the extracted folder.
3. Run in PowerShell:

```powershell
& .\zx.exe info .\layer-study.zxil
& .\zx.exe verify .\layer-study.zxil
```

- `info` prints the `640 × 400` `ZXIL` header, four layer records, and embedded preview metadata.
- `verify` prints `{"verified":true}` and exits with code `0`.

You can also inspect `.zxi`, `.zxil`, `.zxf`, `.zxraw`, and `.zxp` files locally in **[ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)**.

## 3. Host Plug-in Setup

Close Photoshop, Blender, or DaVinci Resolve before running each installer:

- **Adobe Photoshop 2026 (`27.4.0`)** — Extract [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/photoshop-zxi-windows-x64.zip) (`ZXI.8bi 0.5.1`) and run `Install.cmd -TargetRoot "<Photoshop Plug-Ins folder>"` (keep `.psd` masters for masks, adjustments, live text, or layer groups).
- **Blender 5.2.3** — Extract [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/blender-zxf-windows-x64.zip) (`ZXF 0.5.3`) and install into a dedicated sandbox directory to import/export multichannel `.zxf` passes from the Compositor `Node` menu.
- **DaVinci Resolve Studio 21.2** — Extract [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/davinci-resolve-zxv1-windows-x64.zip) (`ZXV1.dvcp 0.5.3`) and run `Install-ResolvePlugin.cmd` to import ZX `.mov` clips or export native `.zxv1` from Deliver.
- **Desktop Preview and Video Player** — [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-desktop-suite-windows-x64.zip) (`2.2`) provides the viewer, WIC thumbnails, and QuickLook plug-in; [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-player-windows-x64.zip) (`2.2`) plays `.zxv1` and `.mov` clips directly.
