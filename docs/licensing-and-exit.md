# Licensing and Offline Export Scope

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.** (`帧象（无锡）科技有限公司`)  
Copyright © 2026 ZhenXiang (Wuxi) Technology Co., Ltd. All rights reserved.

ZX-Codec separates open-source reference components from its proprietary freeware desktop suite and commercial licensing tier.

---

## 1. Open-Source Components (Apache-2.0 / Component Licenses)

- The public single-threaded scalar C99 reference decoder (`reference/zxi_c99`), public format specifications, test vectors, and public fuzzing reproduction kit (`fuzz_repro_kit/`) are published under their respective open-source licenses (such as **Apache-2.0**).
- Separately marked open-source host bridge modules (such as the Blender GPL-3.0 bridge) remain governed strictly by their own open-source licenses. Rights and obligations do not cross-extend between open-source projects and proprietary binaries.

---

## 2. Proprietary Freeware Desktop Suite & Wheels

The Windows desktop suite (`ZX-Codec-Setup-2.0.0-win-x64.exe`), bundled proprietary host plug-ins, prebuilt Python wheels, and standalone offline exporter are distributed as **proprietary freeware** under the *ZX-Codec Community Freeware License Agreement*:

- **Windows desktop installer (`ZX-Codec-Setup-2.0.0-win-x64.exe`):** Bundles full Simplified Chinese, Traditional Chinese, and English license texts (`ZX-Community-Freeware-LICENSE*.txt`).
- **Standalone offline exporter (`ZX-Codec-Exporter-2.0.0-win-x64.zip` and `ZX-Codec-Exporter-2.0.0-linux-x86_64.tar.gz`):** Portable single-binary read-only exporter for Windows x64 and Linux x86-64 (`glibc >= 2.28`), bundling Simplified Chinese, Traditional Chinese, and English license texts (`ZX-Community-Freeware-LICENSE*.txt`), `SUPPORTED-FORMATS.md`, `THIRD_PARTY_NOTICES.txt`, and `SHA256SUMS.txt`.
- **Prebuilt Python wheels (`win_amd64` and `manylinux_2_28_x86_64`):** Both wheels bundle bilingual Simplified Chinese (`LICENSE.txt`) and English (`LICENSE.en.txt`) license texts under `*.dist-info/licenses/`, published by **ZhenXiang (Wuxi) Technology Co., Ltd.**

### Permitted Free Uses
- **Personal and independent creators:** Free single-machine installation for learning, creative production, post-production, single-machine batch processing of your own projects, and delivering commercial or non-commercial creative works to clients or the public.
- **Education, academic research, and evaluation:** Free for classroom teaching, non-commercial academic research, and single-machine internal non-production technical evaluation by organizations.
- **Zero telemetry and local offline operation:** Core features operate completely offline locally without uploading your files or usage telemetry.

### Uses Requiring a Written Commercial License
A separate written commercial license is required for industrial production lines, optical / X-ray / CT inspection pipelines, enterprise automated batch archiving, OEM pre-installation or bundling, commercial third-party transcoding or hosting services, commercial multi-core SDK integration, or redistribution of proprietary binaries.

### Intended Use Boundary
ZX-Codec is a general-purpose lossless coding and storage engine. It is not a certified medical device and must not be used directly for clinical diagnosis or safety-critical systems.

---

## 3. Perpetual Free Offline Export (`ZX-Codec-Exporter`)

`ZX-Codec-Exporter-2.0.0-win-x64.zip` (`2.28 MiB`) and `ZX-Codec-Exporter-2.0.0-linux-x86_64.tar.gz` (`2.29 MiB`) are provided free of charge so anyone lawfully holding their own historical ZX-Codec archives can read and export all 6 ZX formats locally offline at any time, via either the native trilingual GUI (English / 简体 / 繁體) or headless `--cli` batch mode, without installing the desktop suite or maintaining an active commercial license.

### Verified Recovery Scope (`SUPPORTED-FORMATS.md`)
Each format below is verified for bit-exact pixel, voxel, or sensor recovery with clear format boundaries (this product includes DNG technology under license by Adobe):

| Format | Target Output | Bit-Exact Recovery & Scope Boundary |
| :--- | :--- | :--- |
| **`.zxi`** (single-layer still) | `PNG` / `TIFF` | Bit-exact 8/16-bit Gray, RGB, and RGBA (preserving RGB under transparent pixels, ICC, and DPI). Original pre-compression container bytes are not guaranteed. |
| **`.zxil`** (multi-layer still) | Per-layer `PNG` / `TIFF` folder + `manifest.json` | Exports every layer bit-exact with per-layer SHA-256 (half-float layers widen losslessly to 32-bit float TIFF). Host blend-mode project trees (such as PSD adjustment layers or masks) are not reconstructed. |
| **`.zxf`** (float / multi-channel HDR) | `OpenEXR (.exr)` / `32-bit Float TIFF` | EXR preserves all channels and attributes (BF16 widens losslessly to FLOAT). 32f TIFF exports the primary image channels and rejects UINT layouts that cannot be represented losslessly. |
| **`.zxraw`** (camera RAW) | Standard Adobe `DNG (.dng)` | Exact container mode (`--preserve-exact-container`) verifies CRC-32 to restore the original DNG byte for byte. Standard mode rebuilds standard DNG with bit-exact 10/12/14/16-bit sensor pixels without guaranteeing proprietary vendor MakerNote reproduction. |
| **`.zxv1`** (lossless video) | Lossless `MOV` or `PNG` / `TIFF` frame stack + `WAV` + `manifest.json` | Compatible pixel layouts (`yuv420p` even dims, `yuv422p`/`yuv422p10le` even width, `yuv444p`, `gbrp10le`, Gray/GBR/straight-alpha GBRA) write directly to lossless MOV. Other layouts and premultiplied alpha export as lossless frame stacks plus raw planes and manifests, without NLE timelines. |
| **`.z3`** (3D volume) | `TIFF` / `RAW` Z-slice folder + `manifest.json` | Streams 16-bit single-channel Z slices with per-slice and full-volume SHA-256 manifests. Not a clinical hospital DICOM pipeline. |

- By default the exporter never overwrites existing output files, performs zero network calls, and contains no encoder or write-path code.
- The standalone offline exporter is licensed strictly for local offline reading and export of your own archives, not for encoding, automated commercial pipeline integration, or third-party commercial services.

---

## 4. Commercial Inquiries and Official Contact

- **Licensor:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)
- **Commercial licensing, OEM integration, industrial pipelines & hardware co-validation:** [business@zxcodec.com](mailto:business@zxcodec.com)
- **License texts:** The Windows desktop installer and standalone offline exporters bundle Simplified Chinese, Traditional Chinese, and English license texts (`ZX-Community-Freeware-LICENSE*.txt`), while the Python wheels bundle Simplified Chinese and English license texts (`*.dist-info/licenses/`). For licensing inquiries, contact [business@zxcodec.com](mailto:business@zxcodec.com) directly.
- **Website:** [https://zxcodec.com](https://zxcodec.com)
- **Public repository:** [https://github.com/7owel/ZX-Codec](https://github.com/7owel/ZX-Codec)
