<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="76" />
  <h1>ZX-Codec</h1>
  <p>插进 Photoshop · DaVinci Resolve · Blender · Windows 的全核与显卡加速无损图像/帧内视频套件，同时提供面向 PyTorch 多模态训练的按需解码与零拷贝借用数据引擎（<code>pyzx 0.5.0</code>）</p>
  <p>
    <a href="README.md">English</a> ·
    <a href="#quick-install">快速安装</a> ·
    <a href="#downloads">按软件下载</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">在线试用（ZX Studio）</a> ·
    <a href="docs/BENCHMARKS.zh-CN.md">完整实测表</a> ·
    <a href="docs/TESTING.zh-CN.md">验证指南</a>
  </p>
</div>

<a id="quick-install"></a>

## 快速安装

[下载 Windows x64 总安装包](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-install-all-windows-x64.zip)。对照校验表核对后解压，双击 `Install-ZX-All.cmd`。

**方式 A · 把这段话复制给 Claude Code、Cursor、Codex、Antigravity 或其他本地 Agent。**

```text
请在这台 Windows x64 电脑上安装 ZX-Codec v0.7.0。从 https://github.com/7owel/ZX-Codec/releases/download/v0.7.0 下载 zx-install-all-windows-x64.zip 和 SHA256SUMS.txt，核对 ZIP 的同名 SHA-256 条目后再解压。先运行 Install-ZX-All.cmd -Plan 识别兼容的 Photoshop、达芬奇、Blender、QuickLook 和 Python。宿主还开着时先请我退出。再运行 Install-ZX-All.cmd -WithShowcase -ChooseDefaults，安装适用的组件，关联 ZX 看图和播放器并下载经过校验的样件。告诉我哪些装好了，样件存在哪里。Windows 权限、已有默认应用的改动和 QuickLook 最后一步由我确认。
```

**方式 B · 用 PowerShell 安装。** 先退出需要更新插件的宿主，再复制这一行。

```powershell
$ErrorActionPreference='Stop'; $zxBase='https://github.com/7owel/ZX-Codec/releases/download/v0.7.0'; $zxName='zx-install-all-windows-x64.zip'; $zxWork=Join-Path ([IO.Path]::GetTempPath()) ('zx-v0.7.0-'+[guid]::NewGuid().ToString('N')); New-Item -ItemType Directory -Path $zxWork | Out-Null; $zxManifest=Join-Path $zxWork 'SHA256SUMS.txt'; $zxZip=Join-Path $zxWork $zxName; Invoke-WebRequest -UseBasicParsing "$zxBase/SHA256SUMS.txt" -OutFile $zxManifest; Invoke-WebRequest -UseBasicParsing "$zxBase/$zxName" -OutFile $zxZip; $zxPattern='^([0-9A-Fa-f]{64})\s+\*?'+[regex]::Escape($zxName)+'$'; $zxLines=@(Get-Content -LiteralPath $zxManifest | Where-Object { $_ -match $zxPattern }); if ($zxLines.Count -ne 1 -or (Get-FileHash -LiteralPath $zxZip -Algorithm SHA256).Hash -ine ($zxLines[0] -split '\s+',2)[0]) { throw 'Setup ZIP checksum verification failed.' }; $zxSetup=Join-Path $zxWork 'setup'; Expand-Archive -LiteralPath $zxZip -DestinationPath $zxSetup; & (Join-Path $zxSetup 'Install-ZX-All.cmd') -WithShowcase; if ($LASTEXITCODE -ne 0) { throw 'Setup reported an incomplete step.' }
```

加 `-Plan` 可查看本机适用组件，加 `-ChooseDefaults` 可打开 Windows 默认应用设置。更新前请把 Photoshop Plug-Ins 中旧的 `ZXI-*.8bi` 移出。Blender 启动器与 QuickLook 安装见[安装说明](docs/TESTING.zh-CN.md)。

<a id="downloads"></a>

### 按软件单独下载（`v0.7.0`）

> 桌面看图套件（`Desktop Suite`）、独立播放器（`ZX Player`）与离线网页包（`ZX Studio`）内部均自带 `samples/` 真图与真视频示例（含透明通道与双声轨），装完双击即可试看；如需完整 2 亿像素实拍、三维多通道与 4K 4:4:4 实拍，可额外下载 `zx-showcase-samples.zip`。全部二进制包请对照 [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/SHA256SUMS.txt) 校验。

| 适用软件 / 场景 | 版本组件 | 直接下载 | 说明 |
| --- | --- | --- | --- |
| **开箱演示样片包** | Showcase Samples | [`zx-showcase-samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-showcase-samples.zip) | 正向高像素实拍、三维多通道 `.zxf`、广色域分层 `.zxil` 与 4K 4:4:4 `.zxv1` |
| **Windows 看图与资源管理器缩略图** | Desktop Suite `2.2.0` | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-desktop-suite-windows-x64.zip) | D3D11/D2D 显卡看图器 + 全核 WIC 缩略图 + QuickLook 插件（内置五份样图） |
| **Windows 独立视频播放器** | ZX Player `2.2.0` | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-player-windows-x64.zip) | 默认优先 D3D11 显卡色彩转换和渲染 `.zxv1` / `.mov`（支持 12/16-bit Alpha 与 CPU 回退） |
| **QuickLook 空格一键预览** | QuickLook Plug-in `2.2.0` | [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/QuickLook.Plugin.ZX.qlplugin) | QuickLook 运行时选中本文件按空格即可安装，支持 4096 px 高清预览与 `R` 键旋转 |
| **Adobe Photoshop 2026（`27.4`）** | `ZXI.8bi 0.5.2` | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/photoshop-zxi-windows-x64.zip) | 单层 `ZXI` / 平面 `FP32 ZXF2` 与多图层 `ZXIL` 读写（附五层 P3 样件与自检脚本） |
| **DaVinci Resolve Studio `21.2`** | `ZXV1.dvcp 0.5.4` | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/davinci-resolve-zxv1-windows-x64.zip) | 读取 ZX `.mov`，全核导出原生 `.zxv1`（`Edit 4:2:2`、`Grade 4:4:4`、16-bit Straight Alpha） |
| **Blender `5.2.3 LTS`** | `ZXF 0.5.3` | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/blender-zxf-windows-x64.zip) | 基于宿主 OIIO 3.1 的 32 线程多通道浮点 `.zxf` 合成器读写插件 |
| **Python `3.10+` / PyTorch 数据引擎** | `pyzx 0.5.0` | [`pyzx-0.5.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/pyzx-0.5.0-py3-none-win_amd64.whl) | 按需抽帧、单抽浮点通道、大图局部裁块与零拷贝内存借用 NumPy 读写 |
| **命令行工具与 C 开发包** | Core SDK `2.3` | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-core-sdk-windows-x64.zip) | `zx.exe` / `zxi-tile.exe` / `zxihdr.exe` / `zxraw.exe` / `zxv1.exe` 及 C ABI v2 头文件与库 |
| **浏览器离线工作室** | ZX Studio `2.3` | [`zx-studio-wasm-2.3.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-studio-wasm-2.3.zip) | 本地 WebAssembly 图像比对、像素放大镜、HDR 通道与图层预览（内置 `samples/`） |

---

## 第一层实测：宿主创作软件、桌面显卡管线与移动端真机

<p align="center">
  <img src="assets/v070-creator-suite.zh-CN.png" alt="ZX-Codec v0.7.0 创作软件插件与桌面显卡加速实测总览" width="960" />
</p>

<p align="center">
  <img src="assets/photoshop-motion.zh-CN.webp" alt="Photoshop 2026 保存两亿像素照片的实测对照" width="960" />
</p>

<p align="center">
  <sub><a href="https://7owel.github.io/ZX-Codec/demo/">浏览器免安装试用 ZX Studio 2.3</a> · <a href="https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.html">查看 Photoshop 2.01 亿像素等比例计时交互页</a></sub>
</p>

- **Photoshop 2026（`27.4.0` · `ZXI.8bi 0.5.2`）**：同一张 `201.3 MP`（`12288 × 16384` RGB8 Display P3，保留完整 632 B ICC）实拍城市落日照片同会话真机保存，`ZXI Fast` **1.41 s**（`101.55 MB`）、`ZXI Compact` **1.59 s**（`101.53 MB`，重开 **0.85 s**），对比内置 PNG **13.91 s**（`179.44 MB`）与 TIFF ZIP **41.26 s**（`190.12 MB`），体积分别缩小 **43.4%** 与 **46.6%**。多图层 `ZXIL High` 在全部 6 组 8/16 位工程上均小于紧框 PSD/PSB ZIP（`1024²` 视口读取快 **6×–38×**），并支持两级图层组、23 种标准混合模式与平面 `FP32` 浮点读写。
- **DaVinci Resolve Studio `21.2`（`ZXV1.dvcp 0.5.4`）**：UHD `3840 × 2160` 120 帧序列插件 SDK 全核导出耗时由旧版 `8.02–8.62 s` 降至 `Edit 4:2:2` **0.99 s**（快 **8.1×**）、`Grade 4:4:4` **1.86 s**（快 **4.6×**）、16-bit 无损直通 Straight Alpha **2.40 s**（快 **3.4×**）。
- **Blender `5.2.3 LTS`（`ZXF2 0.5.3`）**：4K 11 通道混合 `FP16/FP32/UINT32` 渲染板完整体积 **41.11 MB**（比 OpenEXR ZIP `59.00 MB` 小 **30.3%**，12 块板 48 组无损 EXR 对照全部更小）；另用 pyzx 按需读取 `FP32` 深度 `Z` 通道中位 **4.14 ms**（OpenEXR ZIP 需解共享条带耗时 `43.49 ms`，快 **10.5×**）；32 线程全板写入由 `241.4 ms` 缩短至 **111.7 ms**（快 **2.16×**）。
- **Windows 全核 WIC 与 D3D11 显卡看图/播放（`Desktop 2.2` & `Player 2.2`）**：`ZX Viewer` 启用 D3D11 + Direct2D 硬件瓦片渲染后，`201.3 MP` 大图交互缩放中位帧耗时由 CPU GDI 的 `10.76 ms` 降至 **0.38 ms**（应用处理与提交吞吐每秒 1,474 帧，内存工作集峰值由 `698 MiB` 降至 **238 MiB**；首次开窗显图 `262 ms`）；Windows WIC 解码器全核读取 `201.3 MP` 整图 **171.8 ms**（快 **7.8×**），首次局部裁块 **2.83 ms**（快 **467×**）；`ZX Player` 在 D3D11 下播放 4K/30 12-bit Straight Alpha 中位 **6.13 ms**（`Edit 4:2:2` `6.77 ms`、`Grade 4:4:4 HLG` `8.56 ms`），全程零掉帧。
- **Android 17 真机（Snapdragon `arm64-v8a` NEON）**：手机均衡模式（电池 95%，34.2 °C）下对 `12.66 MP`（`4144 × 3056` RGB8，含完整 sRGB ICC）实拍图做 6 轮交叉顺序实测，`ZXI` 保存（含 `fsync` 落盘）中位 **72.6 ms**、完整 Bitmap 重开 **83.8 ms**、体积 **27.00 MB**，快于移动端无损 `libjxl` 快档（保存 `129.9 ms`、重开 `120.3 ms`、`27.54 MB`）。

---

## 第二层实测：AI 多模态数据引擎（`pyzx 0.5.0`）与同核算法基准

<p align="center">
  <img src="assets/v070-ai-multimodal.zh-CN.png" alt="pyzx 0.5.0 AI 多模态训练与按需数据底座实测" width="960" />
</p>

`pyzx 0.5.0` 直接在进程内解码至自然对齐的连续 NumPy / PyTorch CPU 张量，不经过外部子进程或磁盘临时文件：

```python
import pyzx

planes = pyzx.read_video_frame("clip_4k10b.zxv1", 30, threads=4)
depth_z = pyzx.read_hdr("passes_4k.zxf", channels=["Z"], threads=4)["Z"]
patch = pyzx.read_roi("sunset_201mp.zxil", 1024, 2048, 512, 512)
stream = pyzx.encode_zxi(patch, preset="fast", threads=4)
rebuilt = pyzx.decode_zxi(stream, threads=4)
```

- [pyzx 数据读取实测](docs/BENCHMARKS.zh-CN.md) 包含 4K 随机抽帧、两亿像素裁块及 4K 深度通道，逐项保留读取字节数或完整文件体积。
- **固定物理核同条件算法对比**（完整长表见 **[docs/BENCHMARKS.zh-CN.md](docs/BENCHMARKS.zh-CN.md)**）：
  - **`ZX-RAW` 相机 Bayer 无损归档**：13 款主测相机 + 4 款跨品牌盲测相机共 **17/17** 体积小于四相位 `JPEG XL 0.13.0 e7`，13 个主测样本的四核解码快 **4.45×**（`0.91 s` vs `4.05 s`）。
  - **`ZXV1 Grade 4:4:4` 纯 CPU 软件对照**：5 段 4K 10-bit 实拍序列合计比 `FFmpeg prores_ks` ProRes 4444 小 **11.4%**，单核冷寻帧快 **6.2×–7.2×**。

---

## 格式适用边界与运行环境

- **Photoshop 多图层边界**：`ZXIL` 支持多图层栅格像素、两级图层组、图层锁定状态、显隐偏移及 23 种标准混合模式无损往返；包含图层蒙版、调整图层、智能对象或可编辑文字层的工程，请继续保留 `.psd` / `.psb` 母版。
- **视频封装与工作流**：DaVinci Resolve 交付页直接写出原生 `.zxv1` 全帧内码流，可通过 Core SDK 中的 `zxv1.exe mux-mov` 无重编码零损封装为 QuickTime `.mov` 供时间线回读，长 GOP 帧间分发不在本项目范围内。

<details>
<summary>硬件要求、测试工况与仓库导航</summary>

- **运行环境**：Windows 10 / 11 x64，CPU 支持 `AVX2` 与 `F16C`；`ZX Viewer` 与 `ZX Player` 默认优先启用系统原生 `Direct3D 11`（兼容 NVIDIA / AMD / Intel 核显，无显卡环境自动回退 CPU 路径）。`pyzx 0.5.0` 需 Python `3.10+` 与 NumPy `1.24+`。
- **测试平台声明**：桌面端基准在 Windows 11 x64（AMD Ryzen 9 9950X3D，16 核 32 线程，NVIDIA GeForce RTX 5080）上测得；命令行 ProRes 对照项为同机纯 CPU `FFmpeg prores_ks` 软件编解码，不代表配备专用硬件媒体引擎的 Apple Silicon 平台耗时。
- **文档与规范导航**：[完整实测数据](docs/BENCHMARKS.zh-CN.md) · [安装与命令行验证](docs/TESTING.zh-CN.md) · [格式规范与参考源码](docs/public-updates.md) · [分发与第三方许可](docs/distribution.md) · [路线图](ROADMAP.md) · [更新日志](CHANGELOG.md) · [问题反馈](https://github.com/7owel/ZX-Codec/issues)

</details>
