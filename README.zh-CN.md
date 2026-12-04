<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="76" />
  <h1>ZX-Codec</h1>
  <p>面向 Photoshop、Blender 与 DaVinci Resolve 的无损图像与全帧内视频编解码工具集</p>
  <p>
    <a href="README.md">English</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">在线演示 (ZX Studio)</a> ·
    <a href="#downloads">下载安装</a> ·
    <a href="docs/TESTING.zh-CN.md">验证说明</a> ·
    <a href="docs/BENCHMARKS.zh-CN.md">完整测试数据</a> ·
    <a href="docs/public-updates.md">格式规范与参考源码</a>
  </p>
</div>

## 简介

ZX-Codec 是一组自包含的本地图像与视频格式及宿主插件（Windows x64，`AVX2/F16C`），用于缩短超大尺寸修图、多通道三维合成与全帧内剪辑的读写等待并减小工程文件体积：

- **`ZXI` / `ZXIL`（Photoshop 2026）**：单层与栅格多图层无损图像。`2.01 亿像素`照片保存耗时 **1.35 秒**（内置 PNG 13.12 秒、TIFF ZIP 40.86 秒），体积比 PNG 小 **43.6%**；支持 `512 × 512` 瓦片金字塔按需局部读取。
- **`ZXF`（Blender 5.2）**：多通道 `FP16 / FP32 / UINT32` 无损渲染层。4K 11 通道文件比 OpenEXR ZIP 小 **30.3%**，4 核全读快 **2.13×**，单通道按需读取快 **8.78×**，写入耗时 **230.8 ms**（EXR ZIP 308.9 ms）。
- **`ZX-RAW`（命令行 / SDK / 桌面看图）**：相机 Bayer DNG 感光数据无损归档。实测 17 款手机与单反体积均小于四相位 JPEG XL `e7`，4 核解包快 **4.45×**。
- **`ZXV1`（DaVinci Resolve 21.2 / FFmpeg 8.0 / 独立播放器）**：Windows 全帧内 10-bit `4:2:2` / `4:4:4` 与 16-bit 无损 Straight Alpha 视频中间片。

<p align="center">
  <img src="assets/photoshop-motion.zh-CN.webp" alt="Photoshop 2026 2.01 亿像素无损保存耗时对比" width="860" />
</p>

<p align="center">
  <sub><a href="https://7owel.github.io/ZX-Codec/demo/">免安装网页端试用（ZX Studio 2.3）</a> · <a href="https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.html">交互式耗时与体积视图</a></sub>
</p>

## 下载与安装（v0.6.1 · Windows x64）

<a name="downloads"></a>

全部安装包、Python Wheel 与 [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/SHA256SUMS.txt) 均在 **[v0.6.1 Releases](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1)** 提供：

| 适用软件 / 场景 | 下载包 | 版本与功能 |
| --- | --- | --- |
| **Adobe Photoshop 2026** | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/photoshop-zxi-windows-x64.zip) | `ZXI.8bi 0.5.1`：平面 `ZXI` 与栅格多图层 `ZXIL` 读写，附样件与脚本 |
| **Blender 5.2.3** | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/blender-zxf-windows-x64.zip) | `ZXF 0.5.3`：合成器菜单导入/导出多通道浮点渲染层，支持单通道跳解 |
| **DaVinci Resolve Studio 21.2** | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/davinci-resolve-zxv1-windows-x64.zip) | `ZXV1.dvcp 0.5.3`：导入四档 ZX MOV、自动识别 16 位 Straight Alpha、导出 `.zxv1` |
| **独立视频播放器** | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-player-windows-x64.zip) | `ZX Player 2.2`：播放 `.zxv1` / `.mov`、多路 PCM 音轨切换与四种 Alpha 预览 |
| **Windows 缩略图与看图** | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-desktop-suite-windows-x64.zip) | `Desktop Suite 2.2`：独立看图器、资源管理器 WIC 缩略图与 QuickLook 插件 |
| **命令行工具与 C SDK** | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-core-sdk-windows-x64.zip) | `Core SDK 2.3`：`zx` / `zxi-tile` / `zxihdr` / `zxraw` / `zxv1` / `zphoto` CLI 与 C 库 |
| **Python / NumPy 绑定** | [`pyzx-0.4.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/pyzx-0.4.0-py3-none-win_amd64.whl) | `pyzx 0.4.0`：直接读写瓦片选区、HDR 通道、RAW 与视频帧（Python 3.10+） |

## 实测数据摘要

测试平台为 Windows 11 x64（AMD Ryzen 9 9950X3D），空机绑定物理核测得。分项表格与图表见 **[完整测试数据](docs/BENCHMARKS.zh-CN.md)**。

| 场景与测试样本 | ZX-Codec 结果 | 同输入对照基准 |
| --- | --- | --- |
| **Photoshop 单层无损**（`201.3 MP` RGB8，含 ICC） | `ZXI Fast`：**101.52 MB** · 保存 **1.35 s** / 重开 **924 ms** | PNG：**180.11 MB** · 保存 13.12 s / 重开 1.66 s<br>TIFF ZIP：**179.40 MB** · 保存 40.86 s / 重开 1.47 s |
| **两亿像素瓦片金字塔**（`201.3 MP` RGB8，4 核） | `ZXIL Compact`：**152.80 MB** · 写入 **1.09 s** · `1024²` 视口 **4.56 ms**（`Fast` **0.71 ms**） | LibTIFF 4.7.1 Zstd-9：**259.92 MB** · 视口 2.20 ms<br>LibTIFF 4.7.1 Zlib-6：**276.30 MB** · 视口 5.62 ms |
| **多通道浮点渲染层**（`4K` 11 通道 FP16/32，4 核） | `ZXF2 0.5.3`：**41.11 MB** · 单读 R **7.72 ms** · 全读 **53.72 ms** · 写 **230.8 ms** | OpenEXR ZIP（Blender OIIO）：**59.00 MB** · 单读 R 67.79 ms · 全读 114.32 ms · 写 308.9 ms |
| **相机 Bayer RAW 归档**（13 款主测 DNG，4 核） | `ZX-RAW Compact`：纯 Bayer **125.26 MB** · 解包 **0.91 s**（含 4 款盲测共 17/17 更小） | 四相位 JPEG XL `0.13.0 e7`：**132.72 MB** · 解包 4.05 s |
| **4K 10-bit 全帧内调色片**（5 段 120 帧 `4:4:4`） | `ZXV1 Grade`：合计 **2,898.6 MB** · 4T 编码 **2.75–6.23 s** · 1T 冷寻帧 **38–39 ms** | 软件版 ProRes 4444（`prores_ks`）：**3,270.3 MB** · 编码 23.1–86.0 s · 寻帧 239–275 ms |

## 已知限制与说明

- **Photoshop `.zxil` 图层范围**：当前 `0.5.1` 插件读写未锁定的纯栅格像素图层与 4 种基础混合模式（`Normal` / `Multiply` / `Screen` / `Overlay`）；包含图层蒙版、调整图层、智能对象、活文字或图层组的工程请同时保留 `.psd` / `.psb` 母版。
- **视频测试前提与导出方式**：上表 ProRes 耗时均在 Windows x64 纯 CPU 下对照 `FFmpeg prores_ks` 软件实现测得，不代表配备专用 ProRes 硬件媒体引擎的 Apple Silicon Mac 表现。受限于 Resolve 内置 QuickTime 写入器对私有 FourCC 的限制，交付导出请选原生 `.zxv1`，再用 `zxv1.exe mux-mov` 无损封装为 `.mov`。
- **实验性功能**：`zx-core-sdk` 内附实验性有损自然摄影工具 `zphoto.exe`（详见 [完整测试数据](docs/BENCHMARKS.zh-CN.md#5-zx-photo-有损自然摄影实验模块)）；长 GOP 帧间视频保持冻结未纳入发行包。

## 许可与延伸文档

- 仓库内 [`reference/`](reference/)（跨平台 `zxi-strip` CMake 参考实现与 `FFmpeg 8.0.1` 补丁）及 [`samples/`](samples/) 采用 [Apache-2.0](LICENSE) 许可；每个预编译发行包均内置对应组件的第三方许可原文（详见 [分发与许可说明](docs/distribution.md)）。
- 文档索引：[验证说明](docs/TESTING.zh-CN.md) · [完整测试数据](docs/BENCHMARKS.zh-CN.md) · [格式规范与目录](docs/public-updates.md) · [路线图](ROADMAP.md) · [更新日志](CHANGELOG.md) · [问题反馈 (Issues)](https://github.com/7owel/ZX-Codec/issues)
