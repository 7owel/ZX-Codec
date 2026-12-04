# ZX-Codec 路线图 · Roadmap

[中文首页](README.zh-CN.md) · [English](#english) · [完整实测表](docs/BENCHMARKS.zh-CN.md) · [浏览器工作室 2.3](https://7owel.github.io/ZX-Codec/demo/)

## 现行基线（v0.6.1）

- **聚焦六格式与单一可复现主干**：覆盖平面与多图层无损图像（`ZXI` / `ZXIL`）、多通道浮点渲染板（`ZXF2`）、相机 Bayer RAW（`ZX-RAW`）、全帧内 10/16 位专业视频（`ZXV1`）以及实验室有损自然摄影（`ZX-Photo`），不再新增第 7 种格式。
- **固定七件套与网页工作室 2.3**：由统一 CMake 主干工程构建并交付 Photoshop `ZXI.8bi 0.5.1`、Blender 5.2.3 `ZXF 0.5.3`、DaVinci Resolve Studio `ZXV1.dvcp 0.5.3`、`ZX Player 2.2`、桌面看图套件 `2.2`、`Core SDK 2.3`、`pyzx 0.4.0` 以及浏览器 `ZX Studio 2.3`。
- **写端与读端双线达标**：`ZXIL v2 Compact` 两亿像素 4 核写入缩短至 `1.09 s`（`5.18×`）、平面 `ZXI Compact` 两亿像素 4 核写入缩短至 `0.78 s`；`ZXF2 0.5.3` 4K 11 通道大板 4 核读写双双快于 OpenEXR ZIP；`ZX-RAW` 在 `17/17` 台相机上体积小于四相位 JPEG XL e7。

## 下一阶段工程重点

1. **Photoshop `ZXIL` 深度增强**：落地 `8-bit` 与 `16-bit` 跨层同位残差无损压缩（缩减含合成预览页的多图层体积）、`.8bi` 平面 `32-bit` 浮点读写，以及图层组层级、图层锁定态与更多标准混合模式的无损往返（复杂蒙版与调整层继续推荐保留 `.psd` 母版）。
2. **Windows + 独立显卡真机宿主同台实测**：在 Windows 11 + NVIDIA 独立显卡工作站上开展 DaVinci Resolve Studio 21.2 时间线同台实测（对照 ProRes 422 HQ / 4444 / 4444 XQ 的不掉帧多轨道数、随机拖帧 P50/P95 与导出耗时）。
3. **`ZX Player` 原生显卡显示管线**：将当前 CPU `BGRA` 转换显示升级为原生 `D3D11 / D3D12` GPU 色彩与缩放管线，降低 4K 高位深回放的 CPU 占用。
4. **`ZX-Photo` 低码率与暗场渐变研究**：在保持高速解码与历史码流兼容的前提下，改进 `< 0.35 bpp` 极低码率块效应与暗部平滑渐变表现。
5. **明确保持冻结项**：长 GOP 帧间分发视频（`ZXV2`）继续冻结，不纳入发行计划。

---

## English

[English Home](README.md) · [中文](#zx-codec-路线图--roadmap) · [Full Benchmarks](docs/BENCHMARKS.md) · [ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)

### Current Baseline (`v0.6.1`)

- **Focused Six-Format Architecture**: Covers flat and layered lossless workfiles (`ZXI` / `ZXIL`), multichannel floating-point render passes (`ZXF2`), camera Bayer RAW (`ZX-RAW`), all-intra 10/16-bit video (`ZXV1`), and lab lossy photography (`ZX-Photo`). No seventh format is planned.
- **Unified Seven-Package Build and Web Studio 2.3**: Built from a single canonical CMake source tree shipping Photoshop `ZXI.8bi 0.5.1`, Blender 5.2.3 `ZXF 0.5.3`, DaVinci Resolve Studio `ZXV1.dvcp 0.5.3`, `ZX Player 2.2`, Desktop Suite `2.2`, `Core SDK 2.3`, `pyzx 0.4.0`, and browser `ZX Studio 2.3`.
- **Balanced Read and Write Throughput**: Cuts 201.3 MP 4-core `ZXIL v2 Compact` pyramid writes to `1.09 s` (`5.18×`) and flat `ZXI Compact` writes to `0.78 s`; beats OpenEXR ZIP on both 4-core read and write on 4K 11-channel mixed plates (`ZXF2 0.5.3`); smaller than 4-phase JPEG XL e7 across `17/17` cameras (`ZX-RAW`).

### Next Engineering Milestones

1. **Deeper Photoshop `ZXIL` Support**: Land `8-bit` and `16-bit` single-hop co-located cross-layer residuals, flat `32-bit` float `.8bi` I/O, and lossless preservation of layer groups, lock flags, and extended standard blend modes (while keeping `.psd` masters recommended for masks and live adjustments).
2. **Windows + Discrete GPU Host Benchmarks**: Measure `ZXV1.dvcp` head-to-head against ProRes 422 HQ / 4444 / 4444 XQ inside DaVinci Resolve Studio 21.2 on Windows 11 + discrete NVIDIA GPU (drop-free stream count, random scrub P50/P95, and Deliver render throughput).
3. **Native GPU Display Pipeline in `ZX Player`**: Replace CPU `BGRA` conversion with a native `D3D11 / D3D12` GPU color and scaling pipeline for 4K high-bit-depth playback.
4. **`ZX-Photo` Low-Bitrate and Dark-Gradient Research**: Improve `< 0.35 bpp` structural smoothness and dark gradients while preserving fast resident decoding and full backward compatibility.
5. **Frozen Scope**: Long-GOP inter-frame distribution video (`ZXV2`) remains frozen outside releases.
