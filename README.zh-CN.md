<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/brand/zx-mark-light.svg">
    <img src="assets/v10/brand/zx-mark-dark.svg" alt="ZX-Codec 官方图形标识" width="76" height="76">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong> ·
  <a href="docs/specs/">格式规范</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">发行版下载</a> ·
  <a href="docs/benchmarks.md">完整基准</a> ·
  <a href="docs/licensing-and-exit.md">许可与离线导出</a>
</p>

<p align="center" class="zx-badges-row">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=182032&color=2563EB" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=182032&color=3B82F6&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/verify-wheels.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/verify-wheels.yml?style=flat&logo=githubactions&logoColor=white&label=Wheels&labelColor=182032&color=059669" alt="Wheels CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-rref.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-rref.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzzing&labelColor=182032&color=059669" alt="Scheduled Fuzzing" height="20"></a>
  <a href="docs/licensing-and-exit.md"><img src="https://img.shields.io/badge/Specs%20%26%20C99-Apache--2.0-6366F1?style=flat&logo=apache&logoColor=white&labelColor=182032" alt="Specs and C99 Apache-2.0" height="20"></a>
</p>

> **许可边界**：格式规范、测试向量、C99 参考解码器（`reference/zxi_c99`）与生态适配脚本（`ComfyUI-ZX-Codec`、`zx-mcp`、`samples/benchmark_quick.py`）按 **Apache-2.0** 开源，预编译 Windows 桌面套件、7 款自研宿主插件、独立离线导出器与多核 SIMD Python 轮子按免费闭源（**Freeware**）分发，详见 [许可与离线导出](docs/licensing-and-exit.md)。

**面向高分辨影像、透明通道视频与三维体数据的离线无损编解码器与桌面工具套件。**

ZX-Codec 提供完全离线运行的无损编解码格式，覆盖高分辨摄影、16 位多图层设计稿、相机 RAW、标准与 16 位直通透明视频、32 位浮点 HDR 以及工业和医学三维体数据。所有通道均保持数学逐位无损（完整保留完全透明像素下的 RGB 数据），并随发行版提供 Windows 桌面套件、7 款自研创作宿主插件、Python SDK 以及 Windows / Linux 双端免安装全系 6 格式独立离线导出工具。

- **16K 32 位浮点 HDRI 解码 84.7 ms**，比 OpenEXR PIZ 快 **2.83 倍**，体积更小 5.8%
- **4K 16 位透明视频解码 334.2 ms**，比 FFV1 快 **6.13 倍**，完整保留透明像素下的 RGB 原始位
- **单文件三维体数据快速切面**：3.01 GB 工业 CT 合并为单个 1.91 GB `.z3` 文件后，PCIe 5.0 冠状面冷读 P50 仅 **29.3 ms**（依靠三维分块按需切面布局比遍历 1,152 份独立 TIFF 文件快 **26.4 倍**，同口径三维分块对照 Zarr 3 快 **4.4×–4.7×**），流式编码峰值内存仅 **28.95 MiB**，临床多卷同样支持免整卷解压按需读取切面
- **公开 C99 参考解码器 240.80 亿次**（[同源码分账摘要](docs/c99-fuzz-summary.md)：5.168 亿次深解码 ＋ 235.63 亿次帧头探测）与 **专有 SIMD 引擎 3,671 万次**模糊测试均保持 **0 崩溃**

前往 [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 下载最新 Windows 安装程序，或将下方提示词直接发给你的 AI Agent 工具（Antigravity / Claude Code / Codex / WorkBuddy 等）自动完成下载、校验与配置：

```text
分析 https://github.com/7owel/ZX-Codec 并帮我安装配置最新版 ZX-Codec。
```

---

## 桌面套件与 7 款自研创作宿主插件

安装桌面套件后，ZX 文件在 Windows 资源管理器中会直接显示缩略图与色深属性，右键菜单支持调用看图器或播放器打开，按空格可通过 QuickLook 预览。内置看图器支持 1:1 像素核查、5 层 16 位 Display P3 图层切换、10 通道浮点 HDR 检视、47MP 相机 RAW 线性曝光（未压缩原 DNG 样片支持一键逐字节导回），以及三维 CT 三轴正交切片浏览。

<p align="center">
  <img src="assets/v10/demo1-desktop-all-formats-zh.webp" alt="ZX-Codec 桌面套件：高分辨摄影、多图层 P3、多通道浮点 HDR、47MP RAW、16 位透明视频与三维 CT 三轴切片浏览" width="100%">
</p>

### Windows 安装器内置组件与 7 款自研宿主插件

| 模块 | 支持功能与文件格式 | 支持平台 |
| :--- | :--- | :---: |
| **Windows 缩略图与属性页** | `.zxi` / `.zxil` / `.zxf` / `.zxraw` / `.zxv1` 原生缩略图与尺寸色深属性 | Windows x64 |
| **右键菜单与 QuickLook** | 右键用看图器或播放器打开（含 `.mov`），空格快速预览图像与视频 | Windows x64 |
| **ZX-Codec 看图器** | 高分辨图像、多图层 P3、浮点 HDR、47MP RAW（未压缩原 DNG 一键逐字节导回）、3D CT 三轴切片 | Windows x64 |
| **ZX-Codec 播放器** | 标准与 16 位直通透明视频、棋盘格透明预览、顶栏一键无损重封装 `.mov` | Windows x64 |
| **Adobe Photoshop（2023+）** | 原生打开与保存 `.zxi` / `.zxil` 多图层 / `.zxf` 浮点图，保留 16 位广色域 | Windows x64 |
| **DaVinci Resolve（v18+）** | 导入无损重封装 `.mov` 与导出 ZXV1 16 位直通透明无损母带 | Windows x64 |
| **Premiere Pro / After Effects / Media Encoder** | 3 款 Adobe 视频宿主原生读写 `.zxv1` 与 `.mov` 无损透明视频，替代庞大图像序列 | Windows x64 |
| **Blender（4.2–5.x）** | 导入加载 Beauty 主画面并保留原 `.zxf` 其余通道，导出支持多通道 32 位浮点 `.zxf` 渲染输出 | Windows x64 |
| **Cinema 4D（2025+）** | 原生读写 `.zxi` 与多通道 32 位浮点 `.zxf` 贴图及渲染输出 | Windows x64 |

安装程序会自动识别本机已安装的上述 7 款创作软件（Photoshop、DaVinci Resolve、Premiere Pro、After Effects、Media Encoder、Blender、Cinema 4D）以及 QuickLook，一次勾选即可完成配置。**关于 `.mov` 无损重封装**：Premiere Pro 与 After Effects 可原生直接导入 `.zxv1`，DaVinci Resolve 限制自定义视频扩展名，因此 ZX-Codec 播放器顶部工具栏提供一键无损重封装为 `.mov` 的功能（不重新编码、0 画质损失）以直接导入达芬奇。

**独立开发包与开源生态扩展**（不随 Windows 桌面安装器捆绑，按需单独安装）：

- **Python SDK（`zxcodec`）** — 支持 **Windows x64 / Linux x86-64**，提供多核数组、多图层、浮点 HDR、相机 RAW、三维体块与视频直读接口
- **ComfyUI 节点扩展（`ComfyUI-ZX-Codec`）** — 随公开代码仓库提供的独立开源节点扩展，配合 Python SDK 放入 `ComfyUI/custom_nodes/` 即可在工作流中读写 ZX 图像、图层、HDR 与无损视频，无需额外命令行程序。`ZXSaveImage`（16 位 `.zxi`）与 `ZXSaveResolveVideo`（默认 `straight_16_rgba` 真 16 位 `gbrap16le` `.zxv1` / `.mov`，另含 8 位与 10 位档）均完整保留 `alpha == 0` 下的隐藏 RGB。在 RTX 5080 实测中，单容器 / 多核批量导出相对逐文件写入 16 位 PNG 序列提速 **34.5×–56.0×**（SeedVR2 `40.5×–56.0×`，Wan 2.1 Alpha `34.5×`，属于容器结构与批量写入访问模式差异叠加编解码速度的端到端结果，详表见 [docs/benchmarks.md](docs/benchmarks.md)），同时避免默认 WebP 导出破坏完全透明区隐藏 RGB

<p align="center">
  <img src="assets/v10/demo2-installer-7hosts-zh.webp" alt="ZX-Codec 安装程序自动识别 7 款创作软件与桌面多格式工作流演示" width="100%">
</p>

---

## 多场景基准测试

以下基准在 AMD Ryzen 9 9950X3D（Windows 11）上单遍连续完成，每组取三次运行的中位数，详细硬件参数、编码/解码完整分档取舍、后台占用与全部次要档位数据见 [docs/benchmarks.md](docs/benchmarks.md)。

**10 秒一键本机验真（无需下载大样片）：** 安装 `pip install zx-codec numpy` 后直接运行 [`python samples/benchmark_quick.py`](samples/benchmark_quick.py)，即可在自己机器上同口径实测压缩体积、编码与解码耗时、纯随机噪声防膨胀、`alpha == 0` 隐藏 RGB 保留，以及可选 `--c99-bin` 的 C99 参考解码器跨实现逐位一致校验。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/pareto-hdr-master-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/pareto-hdr-master-zh-light.svg">
    <img src="assets/v10/pareto-hdr-master-zh-dark.svg" alt="16K 32 位浮点 HDRI 高压缩帕累托核心区主图与多数据集实测摘要" width="100%">
  </picture>
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/pareto-video-clinical-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/pareto-video-clinical-zh-light.svg">
    <img src="assets/v10/pareto-video-clinical-zh-dark.svg" alt="4K 16 位透明视频与 4 卷临床 3D CT/MRI 数学无损帕累托对比图" width="100%">
  </picture>
</p>

| 测试场景 | 原始 (MB) | ZX-Codec 无损 | 主要对照格式 | 核心差距 |
| :--- | ---: | :--- | :--- | :--- |
| **16K 32 位浮点 HDRI** | 1,610.6 | ZXF Compact<br>**288.4 MB**<br>解码 **84.7 ms** | OpenEXR PIZ<br>306.2 MB<br>解码 239.7 ms | 体积小 5.8%<br>解码快 **2.83 倍** |
| **8K 32 位浮点 HDRI** | 402.7 | ZXF Compact<br>**66.8 MB**<br>解码 **22.9 ms** | OpenEXR PIZ<br>69.8 MB<br>解码 55.9 ms | 体积小 4.3%<br>解码快 **2.44 倍** |
| **4K 16 位透明视频**<br>（30 帧） | 1,990.7 | ZXV1 Native<br>**261.7 MB**<br>解码 **334.2 ms** | FFV1 v3 MKV<br>228.6 MB<br>解码 2,049.6 ms | 解码快 **6.13 倍**、编码快 3.31 倍<br>（FFV1 体积小 12.7%） |
| **5 层 4K Display P3**<br>（16 位） | 331.8 | ZXIL Compact<br>**21.1 MB**<br>解码 **44.3 ms** | 5 张 16 位 PNG<br>32.6 MB<br>解码 385.8 ms | 比 PNG 小 35%<br>解码快 **8.7 倍** |
| **19 份相机 DNG**<br>多品牌实拍 | 832.3 | ZXRAW Compact<br>**474.0 MB**<br>编码 **10.0 s** | libjxl e7（4 平面）<br>477.6 MB<br>编码 33.8 s | 较原 DNG 省 **43.0%**<br>比 JXL e7 更小且编码快 **3.37 倍** |
| **4 卷临床 CT/MRI**<br>16 位 · 3,693 层切片 | 2,149.2 | ZXV3D B48（48³ 分块）<br>**520.4 MB**<br>解码 **557.5 ms** | Zarr3：637.6MB（1,032ms）<br>JPEG-LS：493.0MB（1,061.8ms） | 单文件省 18.4%（比 Zarr）/ 27.5%（比 NIfTI）<br>解码快 JPEG-LS **1.90 倍** / JPEG 2000 **10.89 倍**（NIfTI 4,542ms） |
| **10K 星云图**<br>8 位 RGB | 173.7 | ZXI Fast<br>**50.0 MB**<br>解码 **32.8 ms** | TIFF Zstd：113.3MB（65.1ms）<br>libjxl e7：41.3MB（343.5ms） | 持平未压缩 TIFF（32.4ms）<br>比 TIFF Zstd 快 **2.0 倍** |

*注：桌面测试环境为 AMD Ryzen 9 9950X3D（16 核 32 线程）、32 GB 内存、Windows 11（后台 CPU 占用 1.3%–2.0%），视频行均为严格数学逐位无损格式对照，各档位完整编码与解码耗时（含 ZXF Compact 编码偏慢与 ZXF Fast 编码更快、以及单文件多图层 ZXIL 对比 5 份独立 PNG16 的容器形态差异）均在 [docs/benchmarks.md](docs/benchmarks.md) 并列披露。19 份多品牌真实相机 DNG 原片含自有实拍与佳能、徕卡、哈苏、宾得、理光、适马、BMPCC 等公开原片：**默认压缩模式（`ZXRAW Compact` / `Fast`）**实现 **19/19 相机原始传感器像素逐位无损**（Fast 档 Python `read_raw` 达 5,175 MiB/s），仅对 **5/19 未压缩原 DNG** 恢复原容器逐字节一致（另 14/19 已预压缩原 DNG 会剥离内嵌预览图并重建精简单 RAW IFD）。另设 **`ExactNoExpand` 归档模式**（对应离线基准命令行 `--compact --preserve-exact-container --no-expand`），是通过**原样保留 14/19 已预压缩原 DNG 容器字节（`originalRetained=true`，并非重编码压缩）**实现 19/19 整文件 SHA-256 一致，且**独立 `zxraw.exe` 暂未包含在 7 件公开基础发行包内**。*

---

## 云端 A100 GPU 训练数据加载实测（真实 10K 星云图 ＋ 4K 10 位动画片段）

在高分辨率视觉与视频训练中，CPU 解压开销常会拖慢数据读取或造成云端 GPU 空等。我们在独立的 Linux 云端 NVIDIA A100-SXM4-40GB（12 vCPU）节点上，使用 Linux x86-64 预编译 `.whl`（兼容 Ubuntu 20.04+ 等主流发行版）运行 **PyTorch `ConvNeXt-Large`（BF16 + TF32）数据加载管线实测**，分别在真实 10K 船底座星云图随机裁块（对比 8 工作线程原生多文件目录 `Zarr 3.4.2 LocalStore`）与真实 4K 10 位 4:2:2 动画片段（*Cave Lion*，CC BY 4.0）随机寻帧（含全帧内 `keyint=1` 与常规 GOP `keyint=24`）场景下进行对照：

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/gpu-training-dual-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/gpu-training-dual-zh-light.svg">
    <img src="assets/v10/gpu-training-dual-zh-dark.svg" alt="NVIDIA A100 云端 GPU 真实 10K 星云图随机裁块与真实 4K 10 位动画片段（Cave Lion）全帧内及 GOP 随机寻帧数据加载对比图" width="100%">
  </picture>
</p>

| 测试素材 | 加载后端 | 体积 / 文件 | 吞吐 | GPU<br>均 / 中 | 实测结论 |
| :--- | :--- | ---: | ---: | ---: | :--- |
| **10K 星云图**<br>A100 · 512 块 | **ZXIL v2.0.1**<br>Compact · `tile=512` · 8T | **62.49 MB**<br>**1 文件** (2.78×) | CPU **881.82/s**<br>端到端 **126.65/s** | **100.0% / 100.0%**<br>占上限 **99.0%** | 较 Zstd3 小 **30.8%** · 纯读 **2.49×**<br>较 LZ4 小 **56.2%** · 纯读 **2.34×** |
| **10K 星云图**<br>A100 · 512 块 | Zarr LocalStore<br>Blosc-Zstd3 (8w) | 90.30 MB<br>241 文件 (1.92×) | CPU 353.45/s<br>端到端 125.02/s | 98.1% / 100.0%<br>占上限 97.7% | 热缓存单卡端到端跑满<br>512/512 逐位 `diff=0` |
| **10K 星云图**<br>A100 · 512 块 | Zarr LocalStore<br>Blosc-LZ4 (8w) | 142.78 MB<br>241 文件 (1.22×) | CPU 377.40/s<br>端到端 125.22/s | 97.13% / 100.0%<br>占上限 97.9% | 2.28 倍体积（241 文件）<br>512/512 逐位 `diff=0` |
| **4K 全帧内**<br>A100 · 192 帧 | **ZXV1 v2**<br>全帧内无损 (8w) | **230.50 MB**<br>编 **0.469s** | **95.49 fps**<br>总耗时 **2.01s** | **91.6% / 95.0%**<br>占上限 **88.5%** | 24/24 全 I 帧 · `diff=0`<br>289.7 W · 峰值 97.0% |
| **4K 全帧内**<br>A100 · 192 帧 | PyAV HEVC<br>无损 · `keyint=1` · 16T | 232.36 MB<br>编 34.24s | 3.96 fps<br>总耗时 48.46s | 5.17% / 0.0%<br>占上限 3.7% | **ZXV1 快 24.11×** · 编码 **73.0×**<br>体积更小 · `diff=0.0` |
| **4K 全帧内**<br>A100 · 192 帧 | PyAV HEVC<br>有损 · `crf=18` · `keyint=1` | 21.25 MB<br>编 23.91s | 15.54 fps<br>总耗时 12.35s | 17.79% / 17.0%<br>占上限 14.4% | **ZXV1 无损快 6.14×**<br>有损 `diff=92` · 42.76dB |
| **4K GOP**<br>同源 GOP 批次 | PyAV HEVC<br>有损 · `crf=18` · `keyint=24` | 13.99 MB<br>编 11.06s | 2.51 fps<br>总耗时 76.39s | 3.39% / 0.0%<br>占上限 2.3% | **ZXV1 无损快 38.5×**<br>有损 `diff=144` · 42.83dB |
| **4K GOP**<br>同源 GOP 批次 | PyAV HEVC<br>无损 · `keyint=24` · 16T | 224.06 MB<br>编 18.63s | 0.51 fps<br>总耗时 374.69s | 0.61% / 0.0%<br>占上限 0.5% | **ZXV1 快 188.7×** · 总耗时比<br>同为逐位无损 `diff=0` |

*注：运行于 NVIDIA A100-40GB（12 vCPU）、PyTorch `2.14.1+cu130`（`ConvNeXt-Large` BF16+TF32），无损项全量 `diff=0`。10K 星云图行实测于与 `v2.0.1` 终盘码流零漂移等价的 Linux 轮子：较 `v2.0.0` 提升的 `+54.1%` 仅属纯 CPU 随机裁块解码吞吐而非端到端训练提速，本地热缓存下各后端均已跑满单卡 127.96 算力上限（`97.7%–99.2%`），同场加测的 `ZXIL v2.0.1 Fast` 档为 `63.06 MB`、编 `0.268 s`、纯读 `1,215.56/s`（3 轮 P50 `1,282.57/s` / 较 Zstd3 快 `3.44×`）、端到端 `126.92/s`（`99.2%`）。A100 硬件解码器（NVDEC）不支持 4:2:2 10-bit 及无损 HEVC，因此高精度 4K 测项须由 CPU 解码。主对比口径为同属全帧内（`keyint=1`）的三行硬数（`ZXV1` `230.50 MB` / 编 `0.469 s` / 跑 `2.01 s`，对比无损全帧内 HEVC `232.36 MB` / 编 `34.24 s` / 跑 `48.46 s` 快 `24.11×`，对比有损 `crf=18` 全帧内快 `6.14×`）。下方两行 `keyint=24` 常规 GOP 参考对照（`38.5×` 与 `188.7×`，按同源序列常规 GOP 批次 ZXV1 基线 `96.68 fps / 1.986 s` 计算，跨批波动 `1.2%`）反映的是**全帧内随机直读与长 GOP 帧间依赖 CPU 软解的容器结构及访问模式差异**，而非单纯压缩算法倍数，详表见 [docs/benchmarks.md](docs/benchmarks.md#gpu-data-loading)。*

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/multi-backend-ecosystem-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/multi-backend-ecosystem-zh-light.svg">
    <img src="assets/v10/multi-backend-ecosystem-zh-dark.svg" alt="ZX-Codec 纯 CPU 多核零显存解码架构：解耦硬件解码器，对接 CUDA、ROCm、XPU、MPS 与主流国产 AI 算力芯片的 PyTorch 训练管线" width="100%">
  </picture>
</p>

**跨算力后端的纯 CPU 零显存解码架构：** ZX-Codec 全程在多核 CPU 侧完成无损解码，不占用显存且不绑定 NVDEC 硬件解码器，目前已在 NVIDIA CUDA、AMD Radeon（Windows）与 x86-64 CPU 上完成真机实测。Python SDK 已内置面向 ROCm、Intel XPU、Apple MPS 以及昇腾、海光、摩尔线程、寒武纪、燧原等后端的 PyTorch 设备适配接口并通过单元测试，欢迎各硬件与智算团队联系 [business@zxcodec.com](mailto:business@zxcodec.com) 开展联合真机验证。

---

## 跨四档物理硬盘冷盘读取与单文件毫秒级 3D CT 切面

实际生产素材常存放在冷盘或大容量机械归档盘中。我们在同一台工作站实测了 4 块物理硬盘（PCIe 5.0 / 4.0 / 3.0 NVMe 与 SATA 7200 RPM 机械硬盘），每轮开始前通过 `FILE_FLAG_NO_BUFFERING` 写入绕过系统页缓存，测量完整的冷盘读取加解码耗时：

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/storage-4tier-cold-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/storage-4tier-cold-zh-light.svg">
    <img src="assets/v10/storage-4tier-cold-zh-dark.svg" alt="PCIe 5.0 到 7200 RPM 机械硬盘四档物理存储冷盘体积与读取耗时对比图" width="100%">
  </picture>
</p>

- **存储带宽越低，压缩带来的冷读收益越大**：10K 图像从 173.7 MB 压缩至 50.0 MB（减小 71%），相对未压缩 TIFF 的冷读速度优势从 PCIe 5.0 的 **1.64 倍** 扩大到机械硬盘的 **3.83 倍**（0.47 s 对 1.81 s）。16K 浮点 HDRI 在 PCIe 5.0 冷盘读取仅需 **107.9 ms**，比未压缩 EXR NONE 快 **33.8 倍**。
- **三档 NVMe 固态盘上 4K 透明视频读取大幅领先对照**：4K 16 位透明视频在三档 NVMe 盘的冷读耗时稳定在 **251–264 ms**，比 FFV1 v3 快 **6.39–6.64 倍**（采用逐帧流式读取测试程序，同程序热读 232.3 ms，与上方主表全帧缓冲解码 ZXV1 MOV 335.5 ms / Native 334.2 ms 测试方式不同）。在 110.9 MiB/s 的机械硬盘上，ZX 冷读 2.77 s 比未压缩 NUT 快 **5.96 倍**，体积更小的 FFV1 为 2.55 s。
- **`.z3` 单文件免整卷解压直接切面**：3.01 GB 工业锂电池 CT 从 1,152 份零散 TIFF 合并为单个 **1.91 GB**（减小 36%）三维分块 `.z3` 文件后，可按需读取目标切面——PCIe 5.0 冠状面冷读 P50 从 773.8 ms 降至 **29.3 ms**（相对遍历 1,152 份独立 2D TIFF 文件快 **26.4 倍**，该倍数源于单文件三维分块容器结构与按需切面访问模式差异，而非单纯压缩算法倍数，例如 Z 轴连续的 XY 轴向切面仍由原始 TIFF 领先 `1.9 ms` 对 `7.7 ms`）。在同为三维分块的同口径对照中，`.z3` 比 Zarr 3 冠状面冷读快 **4.4×–4.7×**、`96³` 三维训练裁块达 **591.8 块/s**（比 Zarr3 LZ4 快 **4.04 倍**、比 Zstd 快 **3.47 倍**），四档硬盘整卷冷读均领先原目录（机械硬盘由 45.43 s 降至 **16.00 s**，快 **2.84 倍**）。临床 4 卷 3,693 层 16 位体数据（原始 2,149.2 MB → 单文件 `.z3` 合计 520.4 MB）采用相同三维分块布局，无需像 NIfTI（整卷解压 4,542 ms）那样展开全卷（属容器访问模式差异，仅作通用底层数学无损存储引擎，非认证医疗诊断器械）。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/ct-3d-cutaway-zh-dark.webp">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/ct-3d-cutaway-zh-light.webp">
    <img src="assets/v10/ct-3d-cutaway-zh-dark.webp" alt="工业锂电池 3D CT 单文件三维分块结构、正交三轴立体剖切与三方冷切耗时对比图" width="100%">
  </picture>
</p>

| 存储格式（PCIe 5.0 冷盘） | 文件数 | 体积 | XY 轴向 | XZ 冠状 | YZ 矢状 | `96³×16` 训练块 |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **单文件 ZX `.z3`**<br>ZXV3D B48 | **1** | **1.91 GB** | **7.7 ms** | **29.3 ms**<br>快 26.4× | **79.3 ms**<br>快 14.7× | **27.0 ms**<br>**591.8 块/s** |
| Zarr 3 Zstd<br>`32×128×128` | 2,917 | 2.05 GB | 34.1 ms | 128.4 ms<br>慢 4.4× | 140.8 ms<br>慢 1.8× | 93.7 ms<br>170.7 块/s |
| Zarr 3 LZ4<br>`32×128×128` | 2,917 | 2.54 GB | 46.5 ms | 137.9 ms<br>慢 4.7× | 156.8 ms<br>慢 2.0× | 109.2 ms<br>146.5 块/s |
| 原始 TIFF 序列<br>未压缩 | 1,152 | 3.01 GB | 1.9 ms<br>Z 连续 | 773.8 ms<br>慢 26.4× | 1,162.1 ms<br>慢 14.7× | 1,139.8 ms<br>14.0 块/s |

---

## 稳定性 / 低内存 / 高负载实测

面对损坏码流、内存受限与满载 CPU，底层编解码器需要保持不崩溃、不发生内存溢出且桌面交互响应稳定。公开参考解码器与专有 SIMD 引擎的测试结果分别统计如下，全部测试均保持 0 崩溃：

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/fuzz-stability-overview-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/fuzz-stability-overview-zh-light.svg">
    <img src="assets/v10/fuzz-stability-overview-zh-dark.svg" alt="ZX-Codec 安全防崩溃（240.80 亿次模糊测试）与低内存高负载稳定双板块总览图" width="100%">
  </picture>
</p>

| 测试项 | 测试范围与压力条件 | 实测结果 | 故障数 |
| :--- | :--- | :--- | :---: |
| **公开 C99 参考解码器模糊测试** | [`reference/zxi_c99`](reference/zxi_c99)（Apache-2.0，`zx_zxi_ref.c` SHA-256 `4e3f9a74...`，见 [`fuzz_repro_kit/`](fuzz_repro_kit/)），Win MSVC ASan ＋ WSL2 Clang ASan/UBSan/LSan | 累计 **240.80 亿次**（含全量/ROI/Zstd 深解码 **5.168 亿次**、头部与封装探测 235.63 亿次） | **0 崩溃** |
| **5 引擎专有 SIMD**<br>**模糊测试** | ZXI / ZXIL、ZXF、ZXV3D、ZXRAW、ZXV1，Clang 18 ASan + UBSan + LSan | **3,671 万次**模糊测试 ＋ **3,120 / 3,120** 畸形语料回归全通 | **0 崩溃** |
| **3.01 GB 三维流式**<br>**内存上限** | 10 GiB 额外内存压力（整机峰占 26.67 GiB）＋ 873.4 MiB/s 并发读盘 ＋ 12 个后台 CPU 负载线程（整机 CPU P50 62.4%） | 3.01 GB CT 流式编码工作集峰值内存仅 **28.95 MiB**（约占整卷 1%），47MP RAW 读取 P99 143.3ms | **0 OOM** |
| **88% CPU 满载**<br>**吞吐保持** | 22 个单线程后台 CPU 负载持续运行（整机 CPU P50 88.0%） | 3.01 GB CT 96³ 热读保持 **78.4%** 吞吐（697.9 块/s，Zarr 为 47.4%–50.0%） | **0 异常** |
| **高负载桌面**<br>**界面响应** | 16 个后台 CPU 负载线程下，ZX-Codec 播放器对两部短片各进行 60.2 秒 20 Hz 悬停预览与快速拖拽，每部采集 1,446 次 `WM_NULL` 消息泵主线程响应探针 | 主线程响应超 33.33 ms 均为 **0 / 1,446 次**，看图器 3D 三轴 60 次滚轮切层 P99 **1.13 ms** | **0 界面假死 / 0 响应超时** |

完整同源码 240.80 亿次分账构成（5.168 亿次深解码 ＋ 235.63 亿次帧头探测）、6 个公开 harness、892 份精简语料分布及单条 24 小时自主加压复现命令见 [公开 C99 模糊测试分账摘要](docs/c99-fuzz-summary.md)，仓库同时内置 [公开模糊测试复现包](fuzz_repro_kit/README.md)，并随仓配置了 [跨平台 CI](https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml) 与 [Linux 定期模糊测试](https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-rref.yml)。

---

## Python SDK 快速上手

Python SDK 提供 **Windows x64** 与 **Linux x86-64（兼容 Ubuntu 20.04+ 等主流发行版，预编译 `.whl`）** 双平台包。可直接通过 PyPI 安装，也可以从 [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 下载对应平台的 `.whl` 文件本地离线安装：

```bash
# 直接通过 PyPI 安装
pip install zx-codec

# 若国内镜像在新版刚发布时出现同步延迟或 403，可直接指定官方源安装
pip install -i https://pypi.org/simple zx-codec

# 或从 GitHub Releases 下载对应平台的 .whl 离线安装
pip install ./zx_codec-<version>-py3-none-win_amd64.whl
```

部分图像处理流程在保存透明素材时可能默认清空完全透明像素（`alpha == 0`）下的 RGB 数值，导致后期合成边缘溢色或视觉模型特征受损。`zxcodec` 默认按直通透明逐位保留全部 16 位通道，并原生提供多图层、浮点 HDR、RAW 与三维体块读取接口：

```python
import numpy as np
import zxcodec as zx

# 构造完全透明区域（alpha == 0）仍携带有效 RGB 的 16 位素材
pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
zx.write_zxi("straight_alpha_check.zxi", pixels, alpha="straight")

# 回读并逐位核验全部通道完全一致
restored = zx.read("straight_alpha_check.zxi")
np.testing.assert_array_equal(restored, pixels, strict=True)
```

如需在 10 秒内免下载大样片完成本机体积、编解码耗时、纯随机噪声防膨胀、`alpha == 0` 隐藏 RGB 与可选 `--c99-bin` 跨实现一致实测，可直接运行 [`python samples/benchmark_quick.py`](samples/benchmark_quick.py)。

*开发者附注：仓库内另自带独立的 `zx-mcp` 本地只读检查脚本，供需要接入本地 MCP 客户端的开发者按需启用。*

---

## 永久免费独立离线导出与样片体验

### 永久免费离线导出工具（无格式锁定）

即使不再使用桌面套件，已有归档文件仍可随时纯离线无损导出。我们在 [Releases](https://github.com/7owel/ZX-Codec/releases/latest) 单独提供绿色单文件双端离线导出工具 `ZX-Codec-Exporter-*-win-x64.zip`（**2.28 MiB**）与 `ZX-Codec-Exporter-*-linux-x86_64.tar.gz`（**2.29 MiB**）：**永久免费、无需安装主程序、无需联网、无需验证授权**，任何时候离线解压即可运行。工具内置原生深色三语界面（简体 / 繁體 / English）与 `--cli` 无头命令行双模，拖入文件或整目录即可将全系 6 大格式（`.zxi` / `.zxil` / `.zxf` / `.zxraw` / `.zxv1` / `.z3`）原地批量无损导回标准 PNG、TIFF、OpenEXR、Adobe DNG、无损 MOV 或逐帧/切片序列并附 SHA-256 校验清单（详见 [许可与离线导出说明](docs/licensing-and-exit.md)）。

<p align="center">
  <img src="assets/v10/demo3-offline-export-dragdrop-zh.webp" alt="免安装主程序，使用 Windows 与 Linux 双端三语独立离线导出工具批量将全系 6 大 ZX 格式原地无损导回通用行业格式" width="100%">
</p>

### 随包内置 7 份体验样片

Windows 安装器自带 7 份覆盖全部 6 种扩展名的体验样片（安装器按所选界面语言落地对应中文或英文样片文件名），装完即可在资源管理器与看图器中直接打开验证：

| 样片名称与文件 | 对照 (MB) | ZX (MB) | 内容与格式说明 |
| :--- | ---: | ---: | :--- |
| **旋转玻璃穹顶（4K 建筑摄影）**<br>`01_旋转玻璃穹顶_4K.zxi` | 33.18<br>（RGB8） | 11.70 | 2880 × 3840 · 8 位 sRGB 原创建筑摄影 |
| **五层广色域设计稿（1080p）**<br>`02_五层广色域设计稿_1080p.zxil` | 99.53<br>（RGBA16×6） | 18.84 | 5 层 16 位 Display P3 分层设计稿与合成预览 |
| **孤僧多通道光影（1080p HDR）**<br>`03_孤僧多通道光影_1080p.zxf` | 82.94<br>（FP32×10） | 40.65 | 10 个 32 位浮点通道（合成、镜面反射 Glossy Direct、法线、深度） |
| **徕卡 SL2 47MP 相机原片**<br>`04_徕卡SL2_47MP原片.zxraw` | 88.96<br>（DNG） | 52.09 | 8424 × 5632 · 14 位未压缩原 DNG，支持一键逐字节导回原 DNG |
| **洞狮动画短片（1080p）**<br>`05_洞狮电影短片_1080p.zxv1` | 74.94<br>（YUV+PCM） | 34.18 | 1080p24 · 24 帧 · 8 位 4:2:0 ＋ 24 位无损 PCM 音频 |
| **液态光学透明母带（1080p）**<br>`06_液态光学透明母带_1080p.zxv1` | 497.95<br>（RGBA16+PCM） | 62.73 | 1080p30 · 30 帧 · 16 位直通透明通道 ＋ PCM 音频 |
| **工业锂电池 CT 三维预览卷**<br>`07_工业锂电池CT.z3` | 26.62<br>（UInt16） | 19.86 | 152 × 152 × 576 · 16 位工业 CT 三轴预览体数据 |

### 4K 专业母带样片包（1.43 GB，可选下载）

为方便摄影、后期、三维渲染与科研用户直接拿全画幅真实母带验证极限压缩比与解码速度，我们在 [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 单独提供了 `ZX-Codec-4K-Pro-Samples.zip`（1.43 GB / 1.33 GiB），内含 8 份覆盖 10K 星云、1.2 亿像素卫星、5 层 P3、14 通道 HDR、47MP RAW、4K 10 位动画片段、16 位直通透明母带（`07_Liquid_Glass_Alpha_1080p30.mov`）与胸部 CT 的专业测试母带：

| 样片文件名 | 大小 (MiB) | 内容与格式说明 |
| :--- | ---: | :--- |
| `01_Carina_10K.zxi` | 46.52 | 10K 船底座星云高分辨图像（8 位 RGB，NASA/ESA/CSA/STScI CC BY 4.0） |
| `02_Tokyo_Bay_120MP.zxi` | 178.14 | 1.2 亿像素东京湾 Sentinel-2 遥感卫星原图（8 位 RGB） |
| `03_Carina_5_Layers_P3.zxil` | 76.33 | 5 层 16 位 Display P3 广色域高分辨分层设计稿 |
| `04_The_Lone_Monk_14ch.zxf` | 149.93 | *The Lone Monk* 14 通道 FP16 / FP32 光追多通道 HDR（Blender CC BY 4.0） |
| `05_Leica_SL2_47MP.zxraw` | 49.68 | 47MP 14 位全画幅未压缩源 RAW（支持一键逐字节导回脱敏原 DNG） |
| `06_Cave_Lion_4K_24fps.zxv1` | 676.37 | 4K 10 位 4:2:2 动画片段（*Cave Lion*，24 fps × 72 帧 ＋ 48 kHz 立体声 PCM） |
| `07_Liquid_Glass_Alpha_1080p30.mov` | 119.96 | 1080p30 60 帧 16 位直通透明母带（ZXV1 无损封装 `.mov` ＋ 24 位 PCM） |
| `08_Chest_CT.z3` | 66.83 | 389 层 16 位匿名胸部 CT 三维体数据（NIH/NCI IDC CC BY 4.0，仅供技术演示） |

**独立全尺寸工业 CT 单文件（可选下载）**：如需直接体验完整分辨率工业三维体数据，可在 [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 单独下载 `ZX-Codec-Battery-CT-Full.z3`（**1.78 GiB / 1.91 GB**，完整 `1,152 × 1,142 × 1,142` 16 位原始分辨率，数据源 Zenodo `17010124` CC BY 4.0，低于 GitHub 2 GiB 单文件上限），在内置看图器中双击即可体验约 0.4 秒快开与毫秒级三轴正交切面。

---

## 后续开发计划

- **macOS 原生桌面与插件套件**：推进 macOS 原生看图器、播放器与主流创作软件插件
- **Linux 桌面与命令行工具**：完善 Linux 桌面端与批处理工具链，扩展 ARM64 预编译包
- **OpenImageIO（OIIO）独立读取插件**：接入影视后期与渲染管线的多通道浮点和高位深流程
- **多模态 AI 训练数据加载器**：完善面向高分辨图像、三维体数据与多视角视频的零拷贝 PyTorch 读取接口
- **下一代压缩算法研究**：继续研发更高压缩率的帧内、帧间与视觉无损编码方法

---

## 相关项目与参考链接

以下开源项目、行业标准、创作宿主软件与公开数据源在基准对照、生态集成或样片构建中被引用，特此致谢并附上官方主页：

**编解码与格式标准**

- [OpenEXR](https://openexr.com/) — Academy Software Foundation 高动态范围多通道浮点图像标准
- [OpenJPH](https://github.com/aous72/OpenJPH) — HTJ2K（High-Throughput JPEG 2000）开源高速实现
- [JPEG XL (`libjxl`)](https://github.com/libjxl/libjxl) — JPEG XL 图像编解码器官方参考实现
- [FFmpeg / FFV1](https://ffmpeg.org/) — 开源多媒体处理框架与 FFV1 无损视频编码器
- [Zarr](https://zarr.dev/) — 面向科学计算与三维体数据的分块压缩多维数组格式
- [Blosc2](https://www.blosc.org/) — 高性能分块数据元压缩引擎（配合 [Zstandard](https://github.com/facebook/zstd) 与 [LZ4](https://github.com/lz4/lz4)）
- [CharLS (JPEG-LS)](https://github.com/team-charls/charls) — JPEG-LS 无损与近无损图像编码参考实现
- [OpenJPEG (JPEG 2000)](https://www.openjpeg.org/) — 开源 JPEG 2000 编解码库
- [LibTIFF](https://libtiff.gitlab.io/libtiff/) — TIFF 图像格式标准参考库
- [libpng](https://github.com/pnggroup/libpng) — PNG 无损图像格式官方参考库
- [WebP (`libwebp`)](https://developers.google.com/speed/webp) — Web 图像与动图编码库
- [Adobe DNG](https://helpx.adobe.com/camera-raw/digital-negative.html) — 开放的数码相机 RAW 归档规范
- [NIfTI](https://nifti.nimh.nih.gov/) — 医学与神经影像三维体数据开放格式
- [OpenImageIO (OIIO)](https://github.com/AcademySoftwareFoundation/OpenImageIO) — 影视后期与视觉特效标准图像读写库

**AI、科学计算与桌面生态**

- [PyTorch](https://pytorch.org/) — 开源深度学习与张量计算框架
- [NumPy](https://numpy.org/) — Python 科学计算基础多维数组库
- [PyAV](https://pyav.basswood-io.com/) — FFmpeg 的 Pythonic 绑定库
- [napari](https://napari.org/) — Python 多维科学图像与三维体数据检视器
- [ComfyUI](https://github.com/comfyanonymous/ComfyUI) — 节点式生成影像工作流引擎
- [QuickLook](https://github.com/QL-Win/QuickLook) — Windows 空格键即时文件预览工具
- [Model Context Protocol (MCP)](https://modelcontextprotocol.io/) — 面向 AI Agent 的开放本地上下文协议

**支持接入的创作宿主软件**

- [Adobe Photoshop](https://www.adobe.com/products/photoshop.html) · [Adobe Premiere Pro](https://www.adobe.com/products/premiere.html) · [Adobe After Effects](https://www.adobe.com/products/aftereffects.html) · [Adobe Media Encoder](https://www.adobe.com/products/media-encoder.html)
- [DaVinci Resolve](https://www.blackmagicdesign.com/products/davinciresolve) · [Blender](https://www.blender.org/) · [Cinema 4D](https://www.maxon.net/en/cinema-4d)

**公开样片与基准数据源**

- [NASA / ESA Webb (`weic2205a`)](https://esawebb.org/images/weic2205a/) — 船底座星云 10K 与 4K 高分辨图像（CC BY 4.0）
- [Poly Haven](https://polyhaven.com/) — 16K `autoshop_01` 与 8K `studio_small_09` 浮点 HDRI 实测母带（CC0 1.0）
- [Blender Demo Files & Open Movies](https://www.blender.org/download/demo-files/) — *The Lone Monk* 多通道 HDR 与 *Cave Lion* 4K 10 位动画片段（CC BY 4.0）
- [Copernicus Sentinel-2](https://dataspace.copernicus.eu/) — 1.2 亿像素东京湾遥感卫星原图
- [raw.pixls.us](https://raw.pixls.us/) — 徕卡 SL2 47MP 及多品牌公开相机 DNG 原片库（CC0 1.0）
- [The Cancer Imaging Archive (TCIA)](https://www.cancerimagingarchive.net/) 与 [NIH/NCI IDC](https://portal.imaging.datacommons.cancer.gov/) — 公开匿名临床 CT / MRI 三维体数据（CC BY 4.0）
- [Battery Imaging Library / Zenodo](https://doi.org/10.5281/zenodo.17010124) — `Li_Fe_S2` 工业锂电池三维 CT 体数据（CC BY 4.0）

---

*完整分档汇总表、四盘冷读矩阵、硬件测试环境、全部发行包 SHA-256 校验值与样片版权署名请参阅：*  
[格式规范](docs/specs/) · [完整基准与方法论](docs/benchmarks.md) · [GitHub Releases（含全部 SHA-256 校验值）](https://github.com/7owel/ZX-Codec/releases/latest) · [许可协议与离线导出](docs/licensing-and-exit.md) · [样片来源与开源署名](CREDITS.md) · 商业授权与 OEM 合作：[business@zxcodec.com](mailto:business@zxcodec.com)
