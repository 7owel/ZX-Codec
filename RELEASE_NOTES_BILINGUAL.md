# ZX-Codec v1.0.1 · 正式版发行说明 / Official Release Notes

## 中文发行说明

ZX-Codec 1.0.1 统一交付四平台/架构组合（Windows x64、Linux x86-64、Linux ARM64、macOS Apple Silicon）PyPI 原生轮子与 Windows 创作软件社区插件（覆盖 Photoshop、After Effects / Premiere Pro / Media Encoder、DaVinci Resolve、Blender、Lightroom Classic、Cinema 4D、QuickLook 及资源管理器右键转换菜单），全线支持中英文自适应与按安装范围精准更新/安全卸载。

- **全渠道统一版本号**：`v1.0.1`（PyPI：`pip install zx-codec==1.0.1`；全部附件请对照 `SHA256SUMS.txt` 校验 SHA-256）
- **在线免安装体验**：https://7owel.github.io/ZX-Codec/demo/ · [Photoshop 两亿像素实测保存回放页](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.html)
- **技术白皮书**：[中文高清 PDF](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/ZX-Codec-1.0-Technical-Report.zh-CN.pdf) · [网页直读](https://7owel.github.io/ZX-Codec/report/zh.html)

### 核心更新与实测亮点
- **实拍 ALOHA 四机位机器人长片（640 × 480，`1.0.0` 正式轮子）**：四台相机共 2,800 帧（8,400 个平面）对照原 AV1 解码平面逐字节一致。RTX 5080 热缓存四机位同步随机寻帧中位数为 `ZXV1` **0.88 ms**（`0.879 ms`）、无损全关键帧 `HEVC PyAV` **2.75 ms**、有损原片 `AV1 PyAV` **1.68 ms**、经主存 `NVDEC` **38.48 ms**；525 步回归训练耗时为 `ZXV1` **33.25 s**（第 2、3 轮新增锁页主存分配为 `0`，经异步 H2D 复制送往 GPU），对比 `NVDEC` **109.75 s**（`640×480` 小分辨率下与 CPU `PyAV` `32.59 s` / `32.23 s` 处于同量级）。
- **公网 TLS 1.3 HTTPS `206` 分段直读（两组独立测试分列）**：① `1.0.0` 客户端经 2 次签名地址 API 解析后，从 GitHub 附件 CDN 冷读 `ZXF2 v2` 伴随索引均仅发 **4 次 HTTP 206**（深度 Z 传 `128.9 KB` 精确还原 `425,984` 个 FP32 值、较原件 `1.34 MB` 省流 **90.4%**；三路法线传 `550.0 KB` / `1,277,952` 值；四路合读传 `677.8 KB` / `1,703,936` 值）；② `0.8.0` 客户端从 Hugging Face 实拍视频读取 1 B 探测加四段切片省流 **94.98%**（`262.1 KB` vs `5.22 MB`；该单次小文件含跳转，严格分段耗时 `2.718 s` vs 整包下载 `2.173 s`）。
- **本地 RTX 5080 三大训练场（`1.0.0` 正式轮子，1.0.1 原生库一致）**：ViT-B/16 训练每步 Loss 与基线逐项零误差。4K 11 通道三维浮点训练 `ZXF2` 为 **83.62 ms/步**（对比原生 OpenEXR **188.29 ms** 快 `2.25×`、Zarr **365.05 ms** 快 `4.37×`、WebDataset 含临时 EXR 落盘适配器 **567.58 ms** 快 `6.79×`）；201.3 MP 八块 `512²` 随机裁块训练 `ZXIL Fast` 为 **54.88 ms/步**、`Compact` 为 **59.90 ms/步**（快于 `tifffile` **60.56 ms**、原生 `libtiff` **63.38 ms** 与整图 `PNG` **2,199.61 ms**）；三视角合成 4K 平移视频训练 `ZXV1` 为 **98.58 ms/步**（对比 `PyAV GOP1` **636.98 ms** 快 `6.46×`、经主存 `NVDEC GOP1` **1,696.78 ms** 快 `17.21×`）。
- **云端 A100 历史工况与边界对照（历史 `0.6.0` 轮子参考）**：共享 A100-40GB 上，8 线程单抽 4K 11 通道深度+法线 `ZXF2` 达 **345.09 块/秒**（对比 OpenEXR ZIP **34.96**、Zstd **112.51**；单线程下未压缩 `NPY` 为 `869.20` 高于 `ZXF2` `99.16`）。两路 4K 合成视频训练 100 步 `ZXV1` 达 **11.50 步/秒**（对比经主存 `NVDEC` **1.05**、`PyAV 4T` **0.44**）。在云端普通混合尺寸 4 线程裁块中，原生 `libtiff`（`647.55 块/秒`）高于通用 `ZXIL`（`465.51`），专用八裁批量接口在另一组 `224²` 坐标上达 `731.25 / 1,066.70 块/秒`（4/8 线程）。注：该组数据采自历史 0.6.0 构建，`1.0.x` 同协议 A100 复测待补。
- **Photoshop 2026（`ZXI.8bi 1.0.0` 宿主构建）**：同一张 `201.3 MP`（`12288 × 16384` RGB8 Display P3，632 B ICC 逐位一致）实拍图真机保存，`ZXI Fast` 用 **0.93 s**（`101.55 MB`，重开 **0.66 s**）、`ZXI Compact` 用 **1.01 s**（`101.53 MB`，重开 **0.66 s**），对比内置 `PNG-6` **13.78 s**（`179.44 MB`）与 `TIFF ZIP` **41.06 s**（`190.12 MB`）。多图层 `ZXIL High` 在五层 16 位工程上占 `513.5 KB`（对比 `PSD` `5.70 MB`，省 **91.0%**；`PSD` 保存 `95 ms` 快于 `ZXIL` `652 ms`），在 `8K` 七层 16 位工程上占 `218.49 MB`（对比 `PSD` `367.78 MB`，省 **40.6%**；`PSD` 保存 `5.83 s` 快于 `ZXIL High` `7.98 s`）。
- **达芬奇 SDK 预载写出、AE 2025 与三维/摄影宿主（按验证动作分列）**：达芬奇 `1.0.0` 插件 SDK 预载 120 帧 4K 写出，`Edit 4:2:2` 用 **607.39 ms**（`197.6 fps`）、`Grade 4:4:4` 用 **902.75 ms**、16 位 `Straight Alpha` 用 **1,173.13 ms**（保留全透明像素下的隐藏 RGB）。After Effects 2025 真机通过 7 类样件（含 1080p 30 fps 60 帧透明样本与单条 24-bit 立体声 PCM）导入与渲染模板枚举；Blender 5.2/5.3 无头会话读齐 11 通道（历史预发布构建单读深度 `Z` 中位 **4.14 ms**，对比 OpenEXR ZIP `43.49 ms`）；Lightroom Classic 台架将未压缩相机 DNG 缩小 **78.6%**（逐字节还原；已压缩 DNG 默认保留全部感光值与元数据，体积 `+7.36%`，需原字节加 `--preserve-exact-container`）；Cinema 4D 2026 验证原生适配器往返。
- **双语桌面套件、安全维护脚本与 ZX Studio 2.4**：`ZX Viewer`（历史预发布构建测得 201.3 MP D3D11 缩放帧中位 **0.38 ms**）与 `ZX Player` 默认隐藏左上角技术信息栏，按系统语言自动切换中英文。`v1.0.1` 升级了逐文件哈希卸载保护（保留独立安装与用户自添文件）、单装更新保态与失败重试，以及浏览器端 `ZX Studio 2.4`（新增 HDR 透明模式切换、JPEG sRGB 基准说明与异常状态重置）。

### 适用边界与说明
- **工程与分发边界**：Photoshop 多图层 `ZXIL` 无损保留栅格像素、两级图层组、显隐偏移与 23 种混合模式，含可编辑文字层、蒙版、调整图层或智能对象的活工程请继续保存 `.psd` / `.psb`；无损全帧内视频相比有损 AV1/MP4 占用更多磁盘，面向高精度后期合成与模型训练。
- 四个平台/架构组合的封存原生库（1.0.1 轮子逐字节沿用同一原生库，仅更新打包元数据与说明）已在发布前私有 GitHub 托管云机验收批次（非公仓公开链接）全部实装通过：macos-15（Apple M2 Pro，38 过 / 2 跳过 CUDA）、ubuntu-24.04-arm（Arm Neoverse-N2，38 过 / 2 跳过）、ubuntu-latest（AMD EPYC 7763，38 过 / 2 跳过）及 windows-latest（Intel Xeon Platinum 8573C，37 过 / 3 跳过含 fork），四端均通过四进程并发解码，两台 x64 同时通过基础指令集回退模式。公仓 `.github/workflows/verify-wheels.yml` 在正式 Release 发布或手动触发时于对应四端自动复验。
- Photoshop 2026（27.4）、After Effects 2025（7 类导入与模板枚举）、DaVinci Resolve 21.2（SDK 预载写出与 MOV 导入）、Blender 5.2/5.3（无头多通道读取）、Windows Viewer/Player 及右键菜单均已在 Windows 11 完成验证。Premiere Pro / Media Encoder 共用同一套已过 50 轮加载压力测试的 MediaCore 插件；Lightroom Classic（ZX.lrplugin）通过测试台架完成四色域 8/16 位像素与相机 DNG 核验（6.29 MB 未压缩 DNG 缩至 1.35 MB 省 78.6%、1,258 万感光值一致；11.90 MB 已压缩 DNG 归档 12.78 MB）；Cinema 4D 2026 通过原生适配器 RGBA8/16 与 8 通道 FP32 往返测试（受限于本机无商业许可证未做 GUI 内点击）。所有宿主插件均为非官方第三方社区实现。
- 全部训练排名仅计逐步 Loss 完全一致的路径。详见[完整实测数据](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/BENCHMARKS.zh-CN.md)与[《技术白皮书》](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/TECHNICAL_REPORT.zh-CN.md)。

### 发行资产清单（27 件）
| 适用软件 / 场景 | 组件 | 文件名 |
| --- | --- | --- |
| Windows x64 一键总安装 | All-in-One Setup | `zx-install-all-windows-x64.zip` |
| **开箱演示样片包** | Showcase Samples | `zx-showcase-samples.zip` |
| **Windows 看图与缩略图** | Desktop Suite 1.0.1 | `zx-desktop-suite-windows-x64.zip` |
| **Windows 独立视频播放器** | ZX Player 1.0.1 | `zx-player-windows-x64.zip` |
| **QuickLook 空格一键预览** | QuickLook 1.0.1 | `QuickLook.Plugin.ZX.qlplugin` |
| Adobe Photoshop（2023+） | ZXI.8bi 1.0.1 | `photoshop-zxi-windows-x64.zip` |
| DaVinci Resolve（18+） | ZXV1.dvcp 1.0.1 | `davinci-resolve-zxv1-windows-x64.zip` |
| Blender（OIIO 独立包） | ZXF 1.0.1 | `blender-zxf-windows-x64.zip` |
| **命令行工具与 C 开发包** | Core SDK 1.0.1 | `zx-core-sdk-windows-x64.zip` |
| **浏览器离线工作室** | ZX Studio | `zx-studio-wasm-2.4.zip` |
| After Effects / Premiere Pro | MediaCore & AEIO 1.0.1 | `adobe-video-zx-windows-x64.zip` |
| Lightroom Classic | ZX.lrplugin 1.0.1 | `lightroom-zx-plugin.zip` |
| Cinema 4D（2025/2026） | C4D Adapter 1.0.1 | `cinema4d-zx-windows-x64.zip` |
| ComfyUI | ComfyUI Nodes 1.0.1 | `ComfyUI-ZX-Codec.zip` |
| Blender 4.2–5.3+ 扩展包 | Blender Extension 1.0.1 | `zx_codec-1.0.1-windows-x64.zip` |
| 云端 A100 复现实验本 | Jupyter Notebook | `ZX-A100-Industry-Benchmark-v1.ipynb` |
| Python Wheel · Windows x64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-win_amd64.whl` |
| Python Wheel · Linux x86-64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl` |
| Python Wheel · Linux ARM64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl` |
| Python Wheel · macOS ARM64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.installer.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.locale.en-US.yaml` |
| 自托管分发清单 | WinGet | `7owel.ZXCodec.locale.zh-CN.yaml` |
| 自托管分发清单 | Scoop | `zx-codec.scoop.json` |
| 自托管分发清单 | Blender | `blender-extensions-index.json` |
| 完整性校验表 | SHA-256 | `SHA256SUMS.txt` |

---

## English Release Notes

ZX-Codec 1.0.1 delivers unified PyPI wheels across four platform/architecture targets (Windows x64, Linux x86-64, Linux ARM64, macOS Apple Silicon) alongside Windows creative host plug-ins (Photoshop, After Effects / Premiere Pro / Media Encoder, DaVinci Resolve, Blender, Lightroom Classic, Cinema 4D, QuickLook, and Explorer right-click converters), automatic English/Chinese UI, and scoped update and safe uninstall tools.

- **Unified release version**: `v1.0.1` (PyPI: `pip install zx-codec==1.0.1`; verify all downloads against `SHA256SUMS.txt`)
- **Zero-install browser demos**: https://7owel.github.io/ZX-Codec/demo/ · [Photoshop 201.3 MP Save Timing Replay](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.en.html)
- **Technical Report**: [English PDF](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/ZX-Codec-1.0-Technical-Report.pdf) · [Read Online](https://7owel.github.io/ZX-Codec/report/)

### Highlights & Verified Measurements
- **Physical ALOHA 4-Camera Robotics (640 × 480, `1.0.0` wheel)**: All 2,800 frames (8,400 planes) across four cameras matched the source AV1 decoded planes byte for byte. On RTX 5080, warm-cache median synchronized 4-camera random seek took **0.88 ms** (`0.879 ms`) with `ZXV1`, **2.75 ms** with lossless all-intra `HEVC PyAV`, **1.68 ms** with lossy `AV1 PyAV`, and **38.48 ms** with host-routed `NVDEC`. Across 525 ViT-B/16 action-regression steps, `ZXV1` finished in **33.25 s** (`0` new pinned host allocations in epochs 2–3, with async H2D copies to CUDA) vs **109.75 s** for `NVDEC` (matching CPU `PyAV` at `32.59 s` / `32.23 s` where `640×480` compute dominates).
- **Live Public TLS 1.3 HTTPS `206` Slicing (two separate tests)**: (1) On `1.0.0` after 2 signed-URL API calls, cold reads from a `ZXF2 v2` companion on GitHub's release CDN each issued **4 HTTP 206 GETs** (Depth Z `128.9 KB` for `425,984` exact FP32 values, **-90.4%** vs `1.34 MB` original; 3 normals `550.0 KB` / `1,277,952` values; all 4 `677.8 KB` / `1,703,936` values). (2) On `0.8.0`, 1-byte probe plus four slices on a Hugging Face robot clip saved **94.98%** of payload bytes (`262.1 KB` vs `5.22 MB`; on that small file with redirects, strict ranged took `2.718 s` vs `2.173 s` full GET).
- **Local RTX 5080 Training Arenas (`1.0.0` wheel; native lib unchanged in `1.0.1`)**: ViT-B/16 runs matched every stepwise loss (`diff = 0.0`). On 4K 11-ch float plates, `ZXF2` reached **83.62 ms/step** (`2.25×` vs native OpenEXR **188.29 ms**, `4.37×` vs Zarr **365.05 ms**, `6.79×` vs temp-file WebDataset adapter **567.58 ms**); on 201.3 MP `8×512²` random crops, `ZXIL Fast` took **54.88 ms/step** and `Compact` **59.90 ms/step** (ahead of `tifffile` **60.56 ms**, C `libtiff` **63.38 ms**, and full `PNG` **2,199.61 ms**); on three-view synthetic 4K pan video, `ZXV1` took **98.58 ms/step** (`6.46×` vs `PyAV GOP1` **636.98 ms**, `17.21×` vs host-routed `NVDEC GOP1` **1,696.78 ms**).
- **Cloud A100 Historical Throughput & Trade-offs (historical `0.6.0` wheel)**: On a shared A100-40GB at 8 threads, `ZXF2` delivered **345.09 crops/s** for 4K Depth+Normals (vs OpenEXR ZIP **34.96** and Zstd **112.51**; at 1 thread, uncompressed `NPY` led at `869.20` vs `99.16`). On two-view synthetic 4K 100-step training, `ZXV1` reached **11.50 steps/s** (vs host-routed `NVDEC` **1.05** and `PyAV 4T` **0.44**). On mixed-size 4-thread cloud crops, native `libtiff` (`647.55 crops/s`) led generic `ZXIL` (`465.51`), while the dedicated 8-crop batch API reached `731.25 / 1,066.70 crops/s` (4/8T) on `224²` coordinates. Note: measured on the historical `0.6.0` Linux build; a same-protocol `1.0.x` A100 re-run is pending.
- **Photoshop 2026 (`ZXI.8bi 1.0.0` host build)**: On one `201.3 MP` (`12288 × 16384` RGB8 Display P3, exact 632 B ICC) photograph in-host, `ZXI Fast` saved in **0.93 s** (`101.55 MB`, reopen **0.66 s**) and `ZXI Compact` in **1.01 s** (`101.53 MB`, reopen **0.66 s**), compared with built-in `PNG-6` at **13.78 s** (`179.44 MB`) and `TIFF ZIP` at **41.06 s** (`190.12 MB`). Multi-layer `ZXIL High` occupied `513.5 KB` on a 5-layer 16-bit file vs `5.70 MB` for `PSD` (**-91.0%**; `PSD` saved faster at `95 ms` vs `652 ms`), and `218.49 MB` on an `8K` 7-layer 16-bit file vs `367.78 MB` for `PSD` (**-40.6%**; `PSD` saved faster at `5.83 s` vs `7.98 s`).
- **Resolve SDK Preloaded Writes, AE 2025 & 3D/Photo Hosts (by verified scope)**: Writing 120 preloaded 4K frames through the Resolve `1.0.0` SDK took **607.39 ms** (`Edit 4:2:2`, `197.6 fps`), **902.75 ms** (`Grade 4:4:4`), and **1,173.13 ms** (16-bit `Straight Alpha` preserving hidden RGB). After Effects 2025 passed live 7-fixture import (including a 1080p 30 fps 60-frame Straight Alpha clip and single 24-bit stereo PCM track) and render-template enumeration; Blender 5.2/5.3 read all 11 channels in headless sessions (historical pre-1.0 `Depth Z` read **4.14 ms** vs `43.49 ms` for OpenEXR ZIP); Lightroom Classic test rig shrank uncompressed camera DNGs by **78.6%** (byte-exact; compressed DNGs preserve all sensor values/tags at `+7.36%`, or use `--preserve-exact-container` for original bytes); Cinema 4D 2026 passed native adapter round-trips.
- **Bilingual Desktop Suite, Safe Maintenance & ZX Studio 2.4**: `ZX Viewer` (**0.38 ms** historical pre-1.0 median D3D11 zoom frame on 201.3 MP) and `ZX Player` hide the technical HUD by default and auto-select English or Simplified Chinese from OS locale. `v1.0.1` adds hash-verified uninstall protection (preserving independent installs and user-added files), scope-preserving updater with incomplete-component retry, and `ZX Studio 2.4` HDR alpha mode controls, JPEG sRGB disclosure, and clean error state reset.

### Scope & Boundaries
- **Workflow boundaries**: Multi-layer `ZXIL` preserves raster pixels, two-level layer groups, offsets, visibility, and 23 blend modes; keep `.psd` / `.psb` for live editable text, vector masks, adjustment layers, or smart objects. All-intra lossless video uses more storage than lossy AV1/MP4 and targets internal compositing and training pipelines.
- The sealed native libraries for all four platform/architecture targets (reused byte-for-byte in 1.0.1 wheels with updated package metadata and docs) passed pre-release private GitHub-hosted runner validation (not a public Actions URL): Apple M2 Pro on macos-15 (38 passed, 2 CUDA skipped), Arm Neoverse-N2 on ubuntu-24.04-arm (38/2), AMD EPYC 7763 on ubuntu-latest (38/2), and Intel Xeon Platinum 8573C on windows-latest (37/3 including fork). All four passed four-process concurrent decoding, and both x64 runners also passed baseline instruction fallback. The public `.github/workflows/verify-wheels.yml` workflow verifies released wheels on `release.published` or manual dispatch.
- Photoshop 2026 (27.4), After Effects 2025 (7-fixture import and template enumeration), DaVinci Resolve 21.2 (SDK preloaded writes and MOV import), Blender 5.2/5.3 (headless multi-channel reads), Windows Viewer/Player, and Explorer shell verbs were verified on Windows 11. Premiere Pro and Media Encoder share the same MediaCore plug-ins verified across 50 load/unload churn cycles; Lightroom Classic (ZX.lrplugin) passed test-rig 8/16-bit 4-colorspace ICC round-trips and camera DNG archiving (6.29 MB uncompressed DNG -> 1.35 MB, -78.6%, 12.58M sensor values exact; 11.90 MB compressed DNG -> 12.78 MB); Cinema 4D 2026 passed native adapter RGBA8/16 and 8-channel FP32 round-trips (in-GUI click testing skipped without an active commercial license). All host integrations are unofficial third-party community plug-ins.
- Ranked training tables include only stepwise loss-verified paths. See [Full Benchmarks](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/BENCHMARKS.md) and the [Technical Report](https://github.com/7owel/ZX-Codec/blob/v1.0.1/docs/TECHNICAL_REPORT.md).

### Release Assets (27 Files)
| Software / Use Case | Component | File |
| --- | --- | --- |
| Windows x64 All-in-One Setup | All-in-One Setup | `zx-install-all-windows-x64.zip` |
| **Showcase Samples Pack** | Showcase Samples | `zx-showcase-samples.zip` |
| **Windows Viewer & Explorer Thumbnails** | Desktop Suite 1.0.1 | `zx-desktop-suite-windows-x64.zip` |
| **Windows Standalone Video Player** | ZX Player 1.0.1 | `zx-player-windows-x64.zip` |
| **QuickLook Spacebar Preview** | QuickLook 1.0.1 | `QuickLook.Plugin.ZX.qlplugin` |
| Adobe Photoshop (2023+) | ZXI.8bi 1.0.1 | `photoshop-zxi-windows-x64.zip` |
| DaVinci Resolve (18+) | ZXV1.dvcp 1.0.1 | `davinci-resolve-zxv1-windows-x64.zip` |
| Blender (OIIO standalone) | ZXF 1.0.1 | `blender-zxf-windows-x64.zip` |
| **CLI Tools & C SDK** | Core SDK 1.0.1 | `zx-core-sdk-windows-x64.zip` |
| **Offline Browser Studio** | ZX Studio | `zx-studio-wasm-2.4.zip` |
| After Effects & Premiere Pro | MediaCore & AEIO 1.0.1 | `adobe-video-zx-windows-x64.zip` |
| Lightroom Classic | ZX.lrplugin 1.0.1 | `lightroom-zx-plugin.zip` |
| Cinema 4D (2025/2026) | C4D Adapter 1.0.1 | `cinema4d-zx-windows-x64.zip` |
| ComfyUI | ComfyUI Nodes 1.0.1 | `ComfyUI-ZX-Codec.zip` |
| Blender 4.2–5.3+ Extension | Blender Extension 1.0.1 | `zx_codec-1.0.1-windows-x64.zip` |
| Cloud A100 Benchmark Notebook | Jupyter Notebook | `ZX-A100-Industry-Benchmark-v1.ipynb` |
| Python Wheel · Windows x64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-win_amd64.whl` |
| Python Wheel · Linux x86-64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl` |
| Python Wheel · Linux ARM64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl` |
| Python Wheel · macOS ARM64 | zx-codec 1.0.1 | `zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.installer.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.locale.en-US.yaml` |
| Self-hosted manifest | WinGet | `7owel.ZXCodec.locale.zh-CN.yaml` |
| Self-hosted manifest | Scoop | `zx-codec.scoop.json` |
| Self-hosted manifest | Blender | `blender-extensions-index.json` |
| Checksums | SHA-256 | `SHA256SUMS.txt` |
