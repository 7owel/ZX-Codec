# ZX-Codec v1.0.0 · 正式版发行说明 / Official Release Notes

## 中文发行说明

ZX-Codec 1.0.0 正式版统一交付四平台 PyPI 原生轮子（Windows x64、Linux x86-64、Linux ARM64、macOS Apple Silicon）与 Windows 9 大创作软件社区插件（新增 After Effects / Premiere Pro / Media Encoder、Lightroom Classic、Cinema 4D 及资源管理器右键转换菜单），全线支持中英文自适应与一键检查更新/卸载。

- **全渠道统一版本号**：`v1.0.0`（PyPI：`pip install zx-codec==1.0.0`；全部附件请对照 `SHA256SUMS.txt` 校验 SHA-256）
- **在线免安装体验**：https://7owel.github.io/ZX-Codec/demo/ · [Photoshop 两亿像素竞速演示页](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.html)
- **技术白皮书**：[中文高清 PDF](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/ZX-Codec-1.0-Technical-Report.zh-CN.pdf) · [网页直读](https://7owel.github.io/ZX-Codec/report/zh.html)

### 核心更新与实测亮点
- **实拍 ALOHA 四机位机器人长片（`1.0.0` 正式轮子）**：四台相机共 2,800 帧（8,400 个平面）解码逐字节一致。RTX 5080 上四机位同步随机寻帧中位数为 `ZXV1` **0.88 ms**、无损全关键帧 `HEVC PyAV` **2.75 ms**、有损原片 `AV1 PyAV` **1.68 ms**、经主存 `NVDEC` **38.48 ms**；525 步回归训练耗时为 `ZXV1` **33.25 s**（第 2、3 轮新增锁页内存分配为 `0`），对比 `NVDEC` **109.75 s**（`640×480` 小分辨率下与 CPU `PyAV` `32.59 s` 处于同量级）。
- **公网 TLS 1.3 HTTPS `206` 分段直读（`1.0.0`）**：从 GitHub 附件 CDN 冷读 `ZXF2 v2` 伴随索引，单取深度、三路法线或四路合读均仅发 **4 次 HTTPS GET**（分别传 `128.9 KB`、`550.0 KB`、`677.8 KB`，对比原件 `1.34 MB` 深度单读省流 **90.4%**），合读所得 `1,703,936` 个 FP32 值逐位一致；Hugging Face 实拍视频四切片读取省流 **94.98%**（该单次短片因含探测跳转，整包下载总耗时 `2.17 s` 短于分段 `2.72 s`）。
- **本地 RTX 5080 三大训练场（`zx-codec 1.0.0`）**：ViT-B/16 训练每步 Loss 与基线逐项零误差。4K 11 通道三维浮点训练 `ZXF2` 为 **83.62 ms/步**（对比 OpenEXR **188.29 ms**、Zarr **365.05 ms**、WebDataset **567.58 ms**）；201.3 MP 八块 `512²` 随机裁块训练 `ZXIL Fast` 为 **54.88 ms/步**、`Compact` 为 **59.90 ms/步**（快于 `tifffile` **60.56 ms**、原生 `libtiff` **63.38 ms** 与整图 `PNG` **2,199.61 ms**）；三视角 4K 视频训练 `ZXV1` 为 **98.58 ms/步**（对比 `PyAV GOP1` **636.98 ms**、经主存 `NVDEC GOP1` **1,696.78 ms**）。
- **云端 A100 吞吐与边界对照**：共享 A100-40GB 上，8 线程单抽 4K 11 通道深度+法线 `ZXF2` 达 **345.09 块/秒**（对比 OpenEXR ZIP **34.96**、Zstd **112.51**；单线程下未压缩 `NPY` 为 `869.20` 高于 `ZXF2` `99.16`）。两路 4K 视频训练 100 步 `ZXV1` 达 **11.50 步/秒**（对比经主存 `NVDEC` **1.05**、`PyAV 4T` **0.44**）。在云端普通混合尺寸 4 线程裁块中，原生 `libtiff`（`647.55 块/秒`）高于通用 `ZXIL`（`465.51`），专用八裁批量接口在另一组 `224²` 坐标上达 `731.25 / 1,066.70 块/秒`（4/8 线程）。
- **Photoshop 2026（`ZXI.8bi 1.0.0`）**：同一张 `201.3 MP`（`12288 × 16384` RGB8 Display P3，632 B ICC 逐位一致）实拍图真机保存，`ZXI Fast` 用 **0.93 s**（`101.55 MB`，重开 **0.66 s**）、`ZXI Compact` 用 **1.01 s**（`101.53 MB`，重开 **0.66 s**），对比内置 `PNG-6` **13.78 s**（`179.44 MB`）与 `TIFF ZIP` **41.06 s**（`190.12 MB`）。多图层 `ZXIL High` 在五层 16 位工程上占 `513.5 KB`（对比 `PSD` `5.70 MB`，省 **91.0%**；`PSD` 保存 `95 ms` 快于 `ZXIL` `652 ms`），在 `8K` 七层 16 位工程上占 `218.49 MB`（对比 `PSD` `367.78 MB`，省 **40.6%**；`PSD` 保存 `5.83 s` 快于 `ZXIL High` `7.98 s`）。
- **AE / PR / 达芬奇与三维/摄影宿主（`1.0.0`）**：达芬奇插件 SDK 写出 120 帧 4K 素材，`Edit 4:2:2` 用 **607.39 ms**（`197.6 fps`）、`Grade 4:4:4` 用 **902.75 ms**、16 位 `Straight Alpha` 用 **1,173.13 ms**（保留全透明像素下的原始 RGB）。After Effects 2025 真机通过 7 类素材（含双声道 24-bit 无损 PCM 与 Straight Alpha）导入及实时回放核验；Blender 4.2–5.3 多通道 `.zxf` 单读深度 `Z` 中位 **4.14 ms**（对比 OpenEXR ZIP `43.49 ms`）；Lightroom Classic `.zxraw` 对未压缩相机 DNG 缩小 **78.6%**（逐字节还原），对已压缩 DNG 默认保留全部感光值与元数据（体积 `+7.36%`，需原文件字节时加 `--preserve-exact-container`）。
- **双语桌面套件与 ZX Studio 2.4**：`ZX Viewer`（201.3 MP D3D11 缩放帧中位 **0.38 ms**）与 `ZX Player` 默认隐藏左上角技术信息栏，按系统语言自动切换简体中文与英文，并内置右键检查更新入口；浏览器端 `ZX Studio 2.4` 提供免安装 HDR 通道、瓦片金字塔、浮点字节重排与预测残差可视化。

### 适用边界与说明
- **工程与分发边界**：Photoshop 多图层 `ZXIL` 无损保留栅格像素、两级图层组、显隐偏移与 23 种混合模式，含可编辑文字层、蒙版、调整图层或智能对象的活工程请继续保存 `.psd` / `.psb`；无损全帧内视频相比有损 AV1/MP4 占用更多磁盘，面向高精度后期合成与模型训练。
- 四个 1.0.0 封存 wheel 均在对应架构的 GitHub 托管云机（运行批次 47610080626）上实装通过：macos-15（Apple M2 Pro，38 过 / 2 跳过 CUDA）、ubuntu-24.04-arm（Arm Neoverse-N2，38 过 / 2 跳过）、ubuntu-latest（AMD EPYC 7763，38 过 / 2 跳过）及 windows-latest（Intel Xeon Platinum 8573C，37 过 / 3 跳过含 fork），四端均通过四进程并发解码，两台 x64 同时通过基础指令集回退模式。
- Photoshop 2026（27.4）、After Effects 2025、DaVinci Resolve 21.2、Blender 5.2、Windows Viewer/Player 及右键菜单均已在 Windows 11 真机完成实装与读写/回放验证。Premiere Pro / Media Encoder 共用同一套已过 50 轮加载压力测试的 MediaCore 插件；Lightroom Classic（ZX.lrplugin）通过四色域 8/16 位像素与相机 DNG（11.90 MB 已压缩 DNG 归档 12.78 MB、6.29 MB 未压缩 DNG 缩至 1.35 MB，1,258 万感光值一致）台架核验；Cinema 4D 2026 插件已实装并通过 RGBA8/16 与 8 通道 FP32 原生往返测试（受限于本机无商业许可证未做 GUI 内点击）。所有宿主插件均为非官方第三方社区实现。
- 全部训练排名仅计逐步 Loss 完全一致的路径。详见[完整实测数据](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/BENCHMARKS.zh-CN.md)与[《技术白皮书》](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/TECHNICAL_REPORT.zh-CN.md)。

### 发行资产清单（27 件）
| 适用软件 / 场景 | 组件 | 文件名 |
| --- | --- | --- |
| Windows x64 一键总安装 | All-in-One Setup | `zx-install-all-windows-x64.zip` |
| **开箱演示样片包** | Showcase Samples | `zx-showcase-samples.zip` |
| **Windows 看图与缩略图** | Desktop Suite 1.0.0 | `zx-desktop-suite-windows-x64.zip` |
| **Windows 独立视频播放器** | ZX Player 1.0.0 | `zx-player-windows-x64.zip` |
| **QuickLook 空格一键预览** | QuickLook 1.0.0 | `QuickLook.Plugin.ZX.qlplugin` |
| Adobe Photoshop（2023+） | ZXI.8bi 1.0.0 | `photoshop-zxi-windows-x64.zip` |
| DaVinci Resolve（18+） | ZXV1.dvcp 1.0.0 | `davinci-resolve-zxv1-windows-x64.zip` |
| Blender（OIIO 独立包） | ZXF 1.0.0 | `blender-zxf-windows-x64.zip` |
| **命令行工具与 C 开发包** | Core SDK 1.0.0 | `zx-core-sdk-windows-x64.zip` |
| **浏览器离线工作室** | ZX Studio | `zx-studio-wasm-2.4.zip` |
| After Effects / Premiere Pro | MediaCore & AEIO 1.0.0 | `adobe-video-zx-windows-x64.zip` |
| Lightroom Classic | ZX.lrplugin 1.0.0 | `lightroom-zx-plugin.zip` |
| Cinema 4D（2025/2026） | C4D Adapter 1.0.0 | `cinema4d-zx-windows-x64.zip` |
| ComfyUI | ComfyUI Nodes 1.0.0 | `ComfyUI-ZX-Codec.zip` |
| Blender 4.2–5.3+ 扩展包 | Blender Extension 1.0.0 | `zx_codec-1.0.0-windows-x64.zip` |
| 云端 A100 复现实验本 | Jupyter Notebook | `ZX-A100-Industry-Benchmark-v1.ipynb` |
| Python Wheel · Windows x64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-win_amd64.whl` |
| Python Wheel · Linux x86-64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-manylinux_2_28_x86_64.whl` |
| Python Wheel · Linux ARM64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-manylinux_2_28_aarch64.whl` |
| Python Wheel · macOS ARM64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-macosx_11_0_arm64.whl` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.installer.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.locale.en-US.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.locale.zh-CN.yaml` |
| 自托管分发清单 | Scoop | `zx-codec.scoop.json` |
| 自托管分发清单 | Blender | `blender-extensions-index.json` |
| 完整性校验表 | SHA-256 | `SHA256SUMS.txt` |

---

## English Release Notes

ZX-Codec 1.0.0 delivers unified four-platform PyPI wheels (Windows x64, Linux x86-64, Linux ARM64, macOS Apple Silicon) alongside Windows creative host plug-ins (adding After Effects / Premiere Pro / Media Encoder, Lightroom Classic, Cinema 4D, and Explorer right-click converters), automatic English/Chinese UI, and one-click update and uninstall tools.

- **Unified release version**: `v1.0.0` (PyPI: `pip install zx-codec==1.0.0`; verify all downloads against `SHA256SUMS.txt`)
- **Zero-install browser demos**: https://7owel.github.io/ZX-Codec/demo/ · [Photoshop 201.3 MP Spring Race Demo](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html)
- **Technical Report**: [English PDF](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/ZX-Codec-1.0-Technical-Report.pdf) · [Read Online](https://7owel.github.io/ZX-Codec/report/)

### Highlights & Verified Measurements
- **Physical ALOHA 4-Camera Robotics (`1.0.0` wheel)**: All 2,800 frames (8,400 planes) across four cameras matched byte for byte. On RTX 5080, median synchronized 4-camera random seek took **0.88 ms** with `ZXV1`, **2.75 ms** with lossless all-intra `HEVC PyAV`, **1.68 ms** with lossy `AV1 PyAV`, and **38.48 ms** with host-routed `NVDEC`. Across 525 ViT-B/16 action-regression steps, `ZXV1` finished in **33.25 s** (`0` new pinned allocations in epochs 2–3) vs **109.75 s** for `NVDEC` (matching CPU `PyAV` at `32.59 s` where `640×480` compute dominates).
- **Live Public TLS 1.3 HTTPS `206` Slicing (`1.0.0`)**: Cold reads of depth, three normals, or all four from a `ZXF2 v2` companion on GitHub's release CDN each issued **4 HTTPS GETs** (`128.9 KB`, `550.0 KB`, and `677.8 KB` vs `1.34 MB` full file — **-90.4%** for Depth Z), matching all `1,703,936` FP32 values bit for bit. Four slices plus probe on a Hugging Face robot video saved **94.98%** of payload bytes (in that single small-file run, full GET took `2.17 s` vs `2.72 s` ranged including redirects).
- **Local RTX 5080 Training Arenas (`zx-codec 1.0.0`)**: ViT-B/16 runs matched every stepwise loss (`diff = 0.0`). On 4K 11-ch float plates, `ZXF2` reached **83.62 ms/step** (vs OpenEXR **188.29 ms**, Zarr **365.05 ms**, WebDataset **567.58 ms**); on 201.3 MP `8×512²` random crops, `ZXIL Fast` took **54.88 ms/step** and `Compact` **59.90 ms/step** (ahead of `tifffile` **60.56 ms**, C `libtiff` **63.38 ms**, and full `PNG` **2,199.61 ms**); on three-view 4K video, `ZXV1` took **98.58 ms/step** (vs `PyAV GOP1` **636.98 ms** and host-routed `NVDEC GOP1` **1,696.78 ms**).
- **Cloud A100 Throughput & Trade-offs**: On a shared A100-40GB at 8 threads, `ZXF2` delivered **345.09 crops/s** for 4K Depth+Normals (vs OpenEXR ZIP **34.96** and Zstd **112.51**; at 1 thread, uncompressed `NPY` led at `869.20` vs `99.16`). On two-view 4K 100-step training, `ZXV1` reached **11.50 steps/s** (vs host-routed `NVDEC` **1.05** and `PyAV 4T` **0.44**). On mixed-size 4-thread cloud crops, native `libtiff` (`647.55 crops/s`) led generic `ZXIL` (`465.51`), while the dedicated 8-crop batch API reached `731.25 / 1,066.70 crops/s` (4/8T) on `224²` coordinates.
- **Photoshop 2026 (`ZXI.8bi 1.0.0`)**: On one `201.3 MP` (`12288 × 16384` RGB8 Display P3, exact 632 B ICC) photograph in-host, `ZXI Fast` saved in **0.93 s** (`101.55 MB`, reopen **0.66 s**) and `ZXI Compact` in **1.01 s** (`101.53 MB`, reopen **0.66 s**), compared with built-in `PNG-6` at **13.78 s** (`179.44 MB`) and `TIFF ZIP` at **41.06 s** (`190.12 MB`). Multi-layer `ZXIL High` occupied `513.5 KB` on a 5-layer 16-bit file vs `5.70 MB` for `PSD` (**-91.0%**; `PSD` saved faster at `95 ms` vs `652 ms`), and `218.49 MB` on an `8K` 7-layer 16-bit file vs `367.78 MB` for `PSD` (**-40.6%**; `PSD` saved faster at `5.83 s` vs `7.98 s`).
- **AE / PR / Resolve & 3D/Photo Hosts (`1.0.0`)**: Writing 120 preloaded 4K frames through the Resolve SDK took **607.39 ms** (`Edit 4:2:2`, `197.6 fps`), **902.75 ms** (`Grade 4:4:4`), and **1,173.13 ms** (16-bit `Straight Alpha` preserving hidden RGB). After Effects 2025 passed live 7-asset import and Straight Alpha + 24-bit stereo PCM verification; Blender 4.2–5.3 `.zxf` read single-channel `Depth Z` in **4.14 ms** (vs `43.49 ms` for OpenEXR ZIP); Lightroom Classic `.zxraw` shrank uncompressed camera DNGs by **78.6%** (byte-exact), while compressed camera DNGs preserved all sensor values and metadata by default (`+7.36%` size; use `--preserve-exact-container` for original file bytes).
- **Bilingual Desktop Suite & ZX Studio 2.4**: `ZX Viewer` (**0.38 ms** median D3D11 zoom frame on 201.3 MP) and `ZX Player` hide the technical HUD by default, auto-select English or Simplified Chinese from OS locale, and provide right-click update checks; `ZX Studio 2.4` runs in-browser via WebAssembly with HDR channel, tile-pyramid, byte-shuffle, and residual inspection.

### Scope & Boundaries
- **Workflow boundaries**: Multi-layer `ZXIL` preserves raster pixels, two-level layer groups, offsets, visibility, and 23 blend modes; keep `.psd` / `.psb` for live editable text, vector masks, adjustment layers, or smart objects. All-intra lossless video uses more storage than lossy AV1/MP4 and targets internal compositing and training pipelines.
- All four sealed 1.0.0 wheels installed and passed on architecture-matched GitHub-hosted runners (run 47610080626): Apple M2 Pro on macos-15 (38 passed, 2 CUDA skipped), Arm Neoverse-N2 on ubuntu-24.04-arm (38/2), AMD EPYC 7763 on ubuntu-latest (38/2), and Intel Xeon Platinum 8573C on windows-latest (37/3 including fork). All four passed four-process concurrent decoding, and both x64 runners also passed baseline instruction fallback.
- Photoshop 2026 (27.4), After Effects 2025, DaVinci Resolve 21.2, Blender 5.2, Windows Viewer/Player, and Explorer shell verbs were installed and verified live on Windows 11. Premiere Pro and Media Encoder share the same MediaCore plug-ins verified across 50 load/unload churn cycles; Lightroom Classic (ZX.lrplugin) passed 8/16-bit 4-colorspace ICC round-trips and camera DNG archiving (6.29 MB uncompressed DNG -> 1.35 MB, -78.61%, 12.58M sensor values exact; 11.90 MB compressed DNG -> 12.78 MB); Cinema 4D 2026 was installed and passed native RGBA8/16 and 8-channel FP32 round-trips (in-GUI click testing skipped without an active commercial license). All host integrations are unofficial third-party community plug-ins.
- Ranked training tables include only stepwise loss-verified paths. See [Full Benchmarks](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/BENCHMARKS.md) and the [Technical Report](https://github.com/7owel/ZX-Codec/blob/v1.0.0/docs/TECHNICAL_REPORT.md).

### Release Assets (27 Files)
| Software / Use Case | Component | File |
| --- | --- | --- |
| Windows x64 All-in-One Setup | All-in-One Setup | `zx-install-all-windows-x64.zip` |
| **Showcase Samples Pack** | Showcase Samples | `zx-showcase-samples.zip` |
| **Windows Viewer & Explorer Thumbnails** | Desktop Suite 1.0.0 | `zx-desktop-suite-windows-x64.zip` |
| **Windows Standalone Video Player** | ZX Player 1.0.0 | `zx-player-windows-x64.zip` |
| **QuickLook Spacebar Preview** | QuickLook 1.0.0 | `QuickLook.Plugin.ZX.qlplugin` |
| Adobe Photoshop (2023+) | ZXI.8bi 1.0.0 | `photoshop-zxi-windows-x64.zip` |
| DaVinci Resolve (18+) | ZXV1.dvcp 1.0.0 | `davinci-resolve-zxv1-windows-x64.zip` |
| Blender (OIIO standalone) | ZXF 1.0.0 | `blender-zxf-windows-x64.zip` |
| **CLI Tools & C SDK** | Core SDK 1.0.0 | `zx-core-sdk-windows-x64.zip` |
| **Offline Browser Studio** | ZX Studio | `zx-studio-wasm-2.4.zip` |
| After Effects & Premiere Pro | MediaCore & AEIO 1.0.0 | `adobe-video-zx-windows-x64.zip` |
| Lightroom Classic | ZX.lrplugin 1.0.0 | `lightroom-zx-plugin.zip` |
| Cinema 4D (2025/2026) | C4D Adapter 1.0.0 | `cinema4d-zx-windows-x64.zip` |
| ComfyUI | ComfyUI Nodes 1.0.0 | `ComfyUI-ZX-Codec.zip` |
| Blender 4.2–5.3+ Extension | Blender Extension 1.0.0 | `zx_codec-1.0.0-windows-x64.zip` |
| Cloud A100 Benchmark Notebook | Jupyter Notebook | `ZX-A100-Industry-Benchmark-v1.ipynb` |
| Python Wheel · Windows x64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-win_amd64.whl` |
| Python Wheel · Linux x86-64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-manylinux_2_28_x86_64.whl` |
| Python Wheel · Linux ARM64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-manylinux_2_28_aarch64.whl` |
| Python Wheel · macOS ARM64 | zx-codec 1.0.0 | `zx_codec-1.0.0-py3-none-macosx_11_0_arm64.whl` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.installer.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.locale.en-US.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.locale.zh-CN.yaml` |
| Self-hosted manifest | Scoop | `zx-codec.scoop.json` |
| Self-hosted manifest | Blender | `blender-extensions-index.json` |
| Checksums | SHA-256 | `SHA256SUMS.txt` |
