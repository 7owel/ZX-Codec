# ZX-Codec 路线图 · Roadmap

[中文首页](README.zh-CN.md) · [English](#english) · [完整实测表](docs/BENCHMARKS.zh-CN.md) · [浏览器工作室 2.3](https://7owel.github.io/ZX-Codec/demo/)

## 现行基线（`v0.7.0`）

- **聚焦六格式与单一可复现主干**：覆盖平面与多图层无损图像（`ZXI` / `ZXIL`）、多通道浮点渲染板（`ZXF2`）、相机 Bayer RAW（`ZX-RAW`）、全帧内 10/16 位专业视频（`ZXV1`）以及实验室有损自然摄影（`ZX-Photo`），不新增第 7 种格式。
- **全生态多核与显卡加速闭环**：由统一 CMake 主干交付 Photoshop `ZXI.8bi 0.5.2`（支持两级图层组、23 种混合模式与平面 `FP32`）、DaVinci Resolve Studio `ZXV1.dvcp 0.5.4`（全核单遍导出与 16-bit Straight Alpha）、Blender 5.2.3 `ZXF 0.5.3`（32 线程写端）、Windows `Desktop Suite 2.2.0`（全核 WIC + D3D11/D2D 看图器 + `QuickLook 2.2.0`）、`ZX Player 2.2.0`（默认优先 D3D11 色彩转换和渲染）、`Core SDK 2.3`、`pyzx 0.5.0` 多模态数据引擎及浏览器 `ZX Studio 2.3`。

## 下一阶段工程重点

1. **DaVinci Resolve 时间线多轨道实时回放与跨平台构建**：补充 Resolve Studio 21.2 多轨并发时间线回放与随机拖帧宿主实测，并推进 Linux `x86_64` / `aarch64` Python `manylinux` Wheel 打包与原生运行验证。
2. **Photoshop 复杂非破坏属性互操作评估**：在保持 `.psd` / `.psb` 母版定位清晰的前提下，评估图层蒙版与基础通道元数据在 `ZXIL` 中的可选保留方式。
3. **`ZXF2` 高噪颗粒板写端优化**：在保持按需单通道读取优势的基础上，进一步缩短 2K/4K 重度胶片颗粒浮点板的编码耗时。
4. **`ZX-Photo` 低码率与暗场渐变研究**：在保持高速解码与历史码流兼容的前提下，改进 `< 0.35 bpp` 低码率与暗部平滑渐变表现。
5. **明确保持冻结项**：长 GOP 帧间分发视频（`ZXV2`）继续保持冻结，不纳入发行计划。

---

<a id="english"></a>

## English

[English Home](README.md) · [Chinese Home](README.zh-CN.md) · [Full Benchmarks](docs/BENCHMARKS.md) · [ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)

### Current Baseline (`v0.7.0`)

- **Focused Six-Format Architecture**: Covers flat and layered lossless workfiles (`ZXI` / `ZXIL`), multichannel floating-point render passes (`ZXF2`), camera Bayer RAW (`ZX-RAW`), all-intra 10/16-bit video (`ZXV1`), and lab lossy photography (`ZX-Photo`). No seventh format is planned.
- **Multicore & GPU-Accelerated Ecosystem**: Cold-built from a single canonical CMake tree shipping Photoshop `ZXI.8bi 0.5.2` (two-level layer groups, 23 blend modes, flat `FP32`), DaVinci Resolve Studio `ZXV1.dvcp 0.5.4` (multicore single-pass export & 16-bit Straight Alpha), Blender 5.2.3 `ZXF 0.5.3` (32-thread writes), Windows `Desktop Suite 2.2.0` (multicore WIC + D3D11/D2D Viewer + `QuickLook 2.2.0`), `ZX Player 2.2.0` (default D3D11 playback), `Core SDK 2.3`, the `pyzx 0.5.0` multimodal data engine, and browser `ZX Studio 2.3`.

### Next Engineering Milestones

1. **DaVinci Resolve Multi-Stream Timeline & Linux Packaging**: Expand host timeline scrub/multi-stream measurements inside Resolve Studio 21.2 and package native Linux `x86_64` / `aarch64` `pyzx` wheels.
2. **Photoshop Mask Metadata Evaluation**: Evaluate optional layer-mask preservation in `ZXIL` while keeping `.psd` / `.psb` masters recommended for procedural adjustments and live text.
3. **`ZXF2` Heavy-Grain Write Throughput**: Trim write latency on heavy film-grain floating-point plates while preserving fast single-AOV selective reads.
4. **`ZX-Photo` Low-Bitrate & Dark-Gradient Research**: Improve `< 0.35 bpp` structural smoothness and dark gradients while keeping fast resident decoding and backward compatibility.
5. **Frozen Scope**: Long-GOP inter-frame distribution video (`ZXV2`) remains frozen outside releases.
