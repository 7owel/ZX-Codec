# 更新日志 · Changelog

[中文首页](README.zh-CN.md) · [English Home](README.md) · [v0.6.1 发行页](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1) · [格式规范与参考源码](docs/public-updates.md)

## v0.6.1（2026-12-04）· 唯一主干工程构建、多核无损写端大幅提速与全仓规范化发布

### 中文摘要

- **唯一主干可重编构建与全仓净化**：
  - 全部 7 个 Windows x64 发行包、`pyzx-0.4.0` Wheel 与浏览器 `ZX Studio 2.3`（单体 `zx_studio.wasm`）统一由单一 CMake 主干源码树冷启动联编产出，附完整 `SHA256SUMS.txt`、零 TLS 动态库校验与按包匹配的第三方许可原文。
  - 仓库结构整理为清晰的 `docs/`（双语实测、试用指南、6 份码流规范与免安装网页工作室）、`reference/`（跨平台 `zxi-strip` C++17 CMake 参考实现与 `FFmpeg 8.0.1` 集成补丁）与 `samples/`（4 份标准一致性向量与零依赖校验脚本）。
- **核心无损写端与宿主组件升级（空机物理核独占实测）**：
  - **Photoshop 与两亿像素大图（`ZXI` / `ZXIL v2`）**：`201.3 MP` RGB8 平面 `ZXI Compact` 4 核保存耗时从 `2.79 s` 降至 **`0.78 s`**（`50.3 MP` 从 `0.78 s` 降至 **`0.17 s`**）；`201.3 MP` `ZXIL v2 Compact` 金字塔（`152.80 MB`，比 LibTIFF Zstd-9 小 `41.2%`）4 核完整写入从 `5.66 s` 降至 **`1.09 s`**（快 **`5.18×`**），4 核 `1024²` 热视口 `4.56 ms`（`Fast` `0.71 ms`）。`ZXI.8bi 0.5.1` 支持 `Photoshop 27.4.0` 单层与 16 位 P3 栅格多图层往返。
  - **Blender 多通道浮点渲染（`ZXF2 0.5.3`）**：4K 11 通道混合渲染板（`41.11 MB`，比 EXR ZIP 小 `30.3%`）4 核完整写入从 `386.3 ms` 缩短至 **`230.79 ms`**，同步快于 Blender OIIO ZIP（`308.89 ms`）与独立 OpenEXR 3.4.3 ZIP（`227.76` vs `287.68 ms`），11 通道全读快 **`2.13×`**（单通道 `R` 快 **`8.78×`**）。
  - **相机 Bayer 无损归档（`ZX-RAW`）**：主测 13 款与新增 4 款跨品牌留出相机共 **`17/17`** 逐张小于四相位 JPEG XL `0.13.0 e7`，主测集 4 核解码快 **`4.45×`**（`0.91` vs `4.05 s`）。
  - **Windows 全帧内视频与工具链（`ZXV1` + `Resolve 0.5.3` + `ZX Player 2.2`）**：升级 `ZXV1.dvcp 0.5.3`（合入 `Edit 4:2:2` 锁页平面缓冲复用与 16 位 Straight Alpha 自动识别）、独立播放器 `ZX Player 2.2`、`pyzx 0.4.0` 与 `FFmpeg 8.0.1` 补丁；明确标注命令行 ProRes 对照项为 Windows CPU 软件版 `FFmpeg prores_ks`。

### English Summary

- **Single-Source Reproducible Build and Clean Repository Layout**:
  - All seven Windows x64 archives, the `pyzx-0.4.0` wheel, and browser `ZX Studio 2.3` (`zx_studio.wasm`) are cold-built from a single canonical CMake tree with `SHA256SUMS.txt`, zero-TLS DLL verification, and per-package third-party license notices.
  - Reorganized the public repository around `docs/` (bilingual benchmarks, quickstart, six bitstream specs, and Web Studio), `reference/` (cross-platform `zxi-strip` C++17 CMake reference and `FFmpeg 8.0.1` patch), and `samples/` (four conformance vectors and Python stdlib verifier).
- **Lossless Write Speedups and Host Package Updates (CPU-Exclusive Formal Runs)**:
  - **Photoshop and 201 MP Workfiles (`ZXI` / `ZXIL v2`)**: 4-core CLI `ZXI Compact` save drops `2.79 → 0.78 s` on `201.3 MP` RGB8 (`0.78 → 0.17 s` on `50.3 MP`); 4-core full write on the `152.80 MB` `201.3 MP` `ZXIL v2 Compact` pyramid (`-41.2%` vs LibTIFF Zstd-9) drops `5.66 → 1.09 s` (**`5.18×`** faster) with `4.56 ms` (`Compact`) / `0.71 ms` (`Fast`) 4T `1024²` hot ROI reads.
  - **Blender Multichannel Float Passes (`ZXF2 0.5.3`)**: Cuts 4-core full write on the 4K 11-channel mixed plate (`41.11 MB`, `-30.3%` vs EXR ZIP) from `386.3 ms` to **`230.79 ms`**, beating both Blender OIIO ZIP (`308.89 ms`) and standalone OpenEXR 3.4.3 ZIP (`227.76` vs `287.68 ms`), alongside **`2.13×`** faster 11-channel reads (**`8.78×`** on single `R`).
  - **Camera Bayer Archiving (`ZX-RAW`)**: Smaller than 4-phase JPEG XL `0.13.0 e7` across **`17/17`** cameras (13 primary + 4 unseen models) with **`4.45×`** faster 4T decoding (`0.91` vs `4.05 s`).
  - **Windows All-Intra Video (`ZXV1` + `Resolve 0.5.3` + `ZX Player 2.2`)**: Ships `ZXV1.dvcp 0.5.3` (pinned-buffer `Edit 4:2:2` plane reuse and automatic 16-bit Straight Alpha), `ZX Player 2.2`, `pyzx 0.4.0`, and the `FFmpeg 8.0.1` integration patch, with explicit Windows CPU software (`FFmpeg prores_ks`) benchmark premise notes.
