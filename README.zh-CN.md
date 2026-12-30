<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/brand/zx-mark-light.svg">
    <img src="assets/brand/zx-mark-dark.svg" alt="ZX-Codec 官方图形标识" width="68" height="68">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong> ·
  <a href="https://zxcodec.com/?lang=zh">官网</a> ·
  <a href="#快速上手">快速上手</a> ·
  <a href="#项目方基准测试">实测基准</a> ·
  <a href="docs/specs/README.md">格式规范</a> ·
  <a href="COMMERCIAL.md">商业授权</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">发行版下载</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/pyzxdec/0.2.0/"><img src="https://img.shields.io/badge/pyzxdec-0.2.0-469AFF?style=flat&logo=pypi&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="pyzxdec 0.2.0 on PyPI" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec 持续模糊测试 CI" height="20"></a>
</p>

**高位深图像、视频与三维体数据的无损压缩。**

一张 14 通道 EXR 没什么。等到第一百次打开它，就有点烦了。要是你总在反复读同几帧，或在同一份 CT 体数据里来回切片，可以试试用 ZX 做本地高速工作副本。

**读取 ZX 文件。** [`libzxdec`](libzxdec/README.md) 是 C++20 解码器，提供稳定的 C11 接口（ABI 1）。本仓包含 `2.2.2` 版、六种公开格式的[位级规范](docs/specs/README.md)、测试文件和[实测基准](#项目方基准测试)。解码器按 Apache-2.0 开放，可商用。纯读 Python 包 [`pyzxdec 0.2.0`](https://pypi.org/project/pyzxdec/0.2.0/) 内置 `libzxdec 2.2.0`。版本变化见 [CHANGELOG.md](CHANGELOG.md)。

**编码工具与桌面套件。** 预编译编码包（PyPI [`zx-codec 2.2.2`](https://pypi.org/project/zx-codec/2.2.2/)，支持除 `.z3` 外的公开格式）、Windows 原生看图/播放器与 Photoshop、达芬奇、Blender、Cinema 4D 插件均已在[发行版](https://github.com/7owel/ZX-Codec/releases/latest)提供，个人、独立创作与教学科研免费起步，完整条款见文末[许可与合规](#许可与合规)。

## 快速上手

免编译试读可从[最新发行版](https://github.com/7owel/ZX-Codec/releases/latest)下载 Windows 或 Linux 版 `zxdec-bench`。测试大文件可从 `v2.1.0` 下载 [4K 样片包](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip)或[电池 CT 全卷](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)。

**构建并检查解码器。** 在仓库根目录使用 Bash、C++20 编译器、CMake 3.20 或更新版及单配置生成器。最后一条命令核对样片解码结果的 SHA-256。

```bash
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 \
  --json --dir libzxdec/tests/fixtures
```

**Python 读取。** 两个 Python 包均提供 Windows 和 Linux（`manylinux_2_28`）的 x86-64 安装包。

```bash
python -m pip install pyzxdec==0.2.0
```

**独立核对规范。** 这份 Python 脚本无需安装上述两个包。ZXF2 需要 Python 3.14+ 或 Python、系统提供的 Zstd 后端。

```bash
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures
```

**可选编码与往返测试。** 直接体验样例编码与读回（适用范围见文末[许可与合规](#许可与合规)）：

```bash
python -m pip install zx-codec==2.2.2 numpy
python samples/benchmark_quick.py
```

<p align="center">
  <img src="assets/demos/zx-codec-v220-showcase.webp" alt="ZX-Codec 桌面实机演示：Windows 资源管理器原生缩略图、4K 16 位直通透明视频播放与 3D 工业 CT 三轴正交切面" width="100%">
</p>

## 项目方基准测试

以下是项目方在同一台机器上对 `libzxdec 2.2.0` 的测试。复用句柄（reused handle）时输出缓冲区已分配。每次重新打开（fresh open）计入内存输入的打开、输出分配、解码和关闭。首次写入内存可能触发缺页。两种计时的差值包含多项开销，不能单独算作缺页成本，也不代表硬盘冷读。

> **哪些场景会改变结论。** 4K 14 通道、16 线程下，ZXF 复用句柄和缓冲区用 14.07 毫秒，重新打开并分配内存用 100.37 毫秒，两组输入均在内存。两段 8 位和 10 位 YUV 都是 FFV1 更快、更小。Zarr 3 五组配置中四组写入更快。CT 对照用的是 Blosc1。这套基准还缺 Blosc2、无损 JPEG XL、分块 OpenEXR 和 HTJ2K 同条件对照。请另算 `.zxf` 写入成本和 `ZX_US_SAFE_FTO=ON` 下 16 位透明视频解码降速，两项正在分别攻关。详见[计时范围与构建配置](docs/benchmarks.md)。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-zh-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-zh-dark.svg" alt="libzxdec 2.2.0 全 6 格式 16T 原生解码吞吐与对称纯 C++ OpenEXR、FFV1、libjxl 对照图" width="100%">
  </picture>
</p>

### 一、对称纯 C++20 公平实测（`repro_fair_cpp/`，同进程紧致路径逐轮 SHA-256）

`libzxdec 2.2.0`（内置 `Zstd 1.6.0`）、原生 C++ **OpenEXR 3.1.5**（`Imf::InputFile`）与原生 C **FFmpeg `libavcodec 60.31.102`**（预加载内存 `AVPacket`）在**同一 C++20 进程**内于空机 **AMD Ryzen 9 9950X3D（WSL2 Ubuntu 24.04，GCC `13.3.0`）** 正面对测，统一线程预算并在全部紧致输出路径逐轮执行标准 SHA-256 核验（零拷贝原生 `AVFrame` 为免拷贝且免逐轮哈希的理论下界对照）。12 组原始 JSON 复现细节见 [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md)。

**单位。** 1 MB = 10^6 B（1,000,000 字节）。1 MiB/s = 2^20 B/s（每秒 1,048,576 字节）。解码吞吐量按未压缩数据的 MB 数 × 1,000,000 ÷ 1,048,576 ÷ 实测秒数计算。用表内舍入值复算会有小幅差异。

| 素材与对称计时边界 | `libzxdec 2.2.0` P50（吞吐） | 原生 C/C++ 基线 P50 | 倍率与取舍说明 |
| :--- | ---: | ---: | :--- |
| **4K 14 通道 *The Lone Monk*（`315.19 MB`）** · 16T 复用缓冲 | **14.07 ms** 复用句柄（`21,363 MiB/s`） · 100.37 ms fresh open（重新打开） | EXR ZIP `70.89 ms` · PIZ `82.92 ms` | 快 ZIP **`5.04x`** · 快 PIZ **`5.89x`**（`162.99` 对 `206.7 / 202.5 MB`） |
| **4K 14 通道 *The Lone Monk*** · 16T 内存重新打开 + 新分配 + 析构 | **100.37 ms**（`2,995 MiB/s`） | EXR ZIP `174.48 ms` · PIZ `201.58 ms` | 快 ZIP **`1.74x`** · 快 PIZ **`2.01x`** |
| **4K 14 通道 *The Lone Monk*** · 1T 复用 / 1T 内存重新打开 | **130.24** / **218.13 ms** | ZIP `880.18 / 974.53` · PIZ `901.46 / 994.09` | 复用 **`6.76x / 6.92x`** · 内存重新打开 **`4.47x / 4.56x`** |
| **4K 16 位直通透明 30 帧（`1,990.66 MB`，`gbrap16le`）** · 16T | **128.98 ms**（**`232.60 fps`**） | FFV1 紧致 `1,094.62` · 零拷贝 `1,053.29 ms` | 紧致 **`8.49x`**（逐轮 SHA-256） · 零拷贝 **`8.17x`**（免拷贝下界） · 100% 留存隐藏 RGB · 30 帧体积 FFV1 小 `13.4%` |
| **4K 16 位直通透明 30 帧** · 1T 内存 `libavcodec` | **755.14 ms**（`39.73 fps`） | FFV1 紧致 `12,438.52` · 零拷贝 `12,298.35 ms` | 紧致 **`16.47x`**（逐轮 SHA-256） · 零拷贝 **`16.29x`**（免逐轮哈希下界） |
| **1080p 10 位 4:4:4 机器人 60 帧（`yuv444p10le`，`746.50 MB`）** · 16T | `666.10 ms`（`90.08 fps`，`106.7 MB`） | **FFV1** 紧致 **`424.12 ms`**（`83.3 MB`） | **`0.64x` — FFV1 领先**（快 `1.57x`，体积小 `21.9%`） |
| **1080p 8 位 4:2:0 行车记录 180 帧（`yuv420p`，`559.87 MB`）** · 16T | `797.86 ms`（`225.60 fps`，`174.1 MB`） | **FFV1** 紧致 **`658.70 ms`**（`140.3 MB`） | **`0.83x` — FFV1 领先**（快 `1.21x`，体积小 `19.4%`） |

4K、14 通道、16 线程时，重新打开与复用句柄的中位数之差分别为 ZX 86.30 ms、ZIP 103.59 ms、PIZ 118.66 ms。差值限于本次测试。

*完整 Win11 全 6 格式实测（含已修复的 47MP 16 位 `.zxi`：1T `114.36 ms` 快 C99 标量 `2.68x`、16T `41.52 ms` / `6,491 MiB/s`、`.zxv1` 区域编译边界、流式回调与有符号 `int16` 3D 扩展）、四块硬盘的历史冷读记录、A100 PyTorch 加载与 19 相机 DNG 实测单列于 [`docs/benchmarks.md`](docs/benchmarks.md)（编码档位全局统一为 **极速 (Fast) / 均衡 (Balanced) / 高压缩 (Compact)**）。*

### 二、3.01 GB 工业 3D CT：单文件 `.z3` 对比 `Zarr 3 分片 (Blosc1)`

1 GB = 10^9 B。1 MiB/s = 2^20 B/s。全卷吞吐量按未压缩体素字节数 ÷ 1,048,576 ÷ 实测秒数计算。

同机空机 **Ryzen 9 9950X3D（16 线程，Win11 热页缓存，逐轮 SHA-256）** 实测 `Li_Fe_S2` 工业锂电池 CT（`1,152 × 1,142 × 1,142 uint16`，原始体素 `3,004.79 MB`，Zenodo `17010124`）。Zarr 3 采用 `zarr 3.4.2` + `numcodecs 0.17.1` + `Blosc 1.21.7.dev`（**Blosc1 C 库**，未安装亦不宣称 `blosc2`），并同步测出标准顺序路径与绕开 Python `asyncio` 事件循环的 16 线程同步 `FusedCodecPipeline` 公平优化路径。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-light.svg">
    <img src="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg" alt="3.01 GB 工业 3D CT 单文件 .z3 对比 Zarr 3 分片 Blosc1 对照图（含同步管线与重叠 ROI）" width="100%">
  </picture>
</p>

| 格式配置（16T · 原始 `3,004.79 MB`） | 文件数 | 体积（压缩比） | 端到端写（峰值内存） | 全卷读（重开 / 热） | 热切面 XY / XZ / YZ (ms) | 随机 `16×96³` ROI（标准 / 同步） | 重叠 `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: | ---: |
| **ZXV3D B48（`.z3`）** | **1** | **1.912 GB**（`1.57x`） | `5,801.6 ms`（**23.81 MiB**） | `1,172.1` / **762.3 ms** | **1.68 / 29.36 / 31.83** | **14.10 ms**（**1,134.7 块/s**） | **3.19 ms**（**5,012.9 块/s**） |
| **ZXV3D B64（`.z3`）** | **1** | **1.894 GB**（`1.59x`） | `5,817.2 ms`（**26.30 MiB**） | `1,325.4` / **762.9 ms** | **1.69 / 39.79 / 41.79** | **16.27 ms**（**983.3 块/s**） | **4.12 ms**（**3,880.8 块/s**） |
| Zarr 3 分片 Blosc1 Zstd3 Shuffle | 82 | `2.049 GB`（`1.47x`） | `3,170.3 ms`（全卷驻留 RAM） | `1,556.0` / `1,368.7 ms` | `24.56 / 93.35 / 89.82` | `70.62` / `38.80 ms`（`412.4 块/s`） | `40.18 ms`（`398.2 块/s`） |
| Zarr 3 分片 Blosc1 Zstd3 Bitshuf | 82 | `2.047 GB`（`1.47x`） | `2,799.8 ms`（全卷驻留 RAM） | `1,539.2` / `1,364.1 ms` | `23.57 / 90.16 / 84.07` | `76.11` / `37.35 ms`（`428.4 块/s`） | `36.36 ms`（`440.1 块/s`） |
| Zarr 3 分片 Blosc1 LZ4 Shuffle | 82 | `2.539 GB`（`1.18x`） | **2,337.9 ms**（全卷驻留 RAM） | `1,541.6` / `1,361.1 ms` | `24.53 / 90.28 / 90.62` | `69.67` / `36.53 ms`（`437.9 块/s`） | `35.87 ms`（`446.0 块/s`） |
| Zarr 3 细块分片 Blosc1 Zstd3 | 451 | `2.046 GB`（`1.47x`） | `6,290.8 ms`（全卷驻留 RAM） | `3,523.3` / `3,341.3 ms` | `43.89 / 174.98 / 162.68` | `99.35` / `41.89 ms`（`382.0 块/s`） | `47.02 ms`（`340.3 块/s`） |
| Zarr 3 无分片 Blosc1 Zstd3 | 2,917 | `2.049 GB`（`1.47x`） | `3,131.7 ms`（全卷驻留 RAM） | **984.9** / `892.8 ms` | `23.82 / 100.72 / 97.68` | `55.06` / `30.56 ms`（`523.6 块/s`） | `32.92 ms`（`486.0 块/s`） |

- **热页缓存下读全卷。** 未分片 Zarr 3 重新打开并读完用 984.9 ms，B48 用 1,172.1 ms。复用句柄后，两者分别用 892.8 和 762.3 ms。表中列了五种 Zarr 配置。
- **热切面输出分配与热 ROI 调度边界。** 在三轴热切面列（`XY / XZ / YZ`）中，`libzxdec` 复用预分配的输出切面缓冲（`hot_handle_reuse`），Zarr 3 每轮重新分配输出数组（`hot_handle_alloc`）。在随机 `16×96³` ROI 中，`14.10` 对 `70.62 ms`（`5.01x`）为一次原生 C11 批读对比 16 次顺序 Python Zarr 3 索引，对比 16 线程同步并行 Zarr 3 管线（`FusedCodecPipeline.read_sync`），同分片 Zstd3 Shuffle 为 `38.80 ms`（`2.75x`）、未分片为 `30.56 ms`（`2.17x`），不应将批读调度收益单纯归因于熵解码。
- **取舍、内存与有符号 `int16` 扩展**：热页缓存下 `.z3` B48 全卷热解达 **3,759 MiB/s**（16 物理核，1 到 16 线程，11,521.9 降至 762.3 ms，**`15.11x`**），随机 `16×96³` ROI 较标准分片 Zarr 3 快 **`5.01x`**（`14.10` 对 `70.62 ms`），即使对比 16 线程同步优化后的分片 Zarr 3（`38.80 ms`）仍快 **`2.75x`**，重叠 ROI 经砖去重达 **`3.19 ms`**（`5,012.9 块/s`，较同步分片 Zarr 3 快 **`12.60x`**）。新增有符号 16 位 B48（`0x101`，`583×512×512`）16T 热解仅 **`65.71 ms`**（**`4,436 MiB/s`**，`15.41x` 扩展）。**Zarr 3 胜出项透明并列**：5 种测试 Zarr 3 配置中有 4 种端到端写盘更快（`2,337.9–3,170.3 ms`，以整卷 `3.005 GB` 驻留内存换取，而细块分片 `FineChunk` 为 `6,290.8 ms` 慢于 `.z3` 流式写 `5,801.6 ms` B48 / `5,817.2 ms` B64 且 `.z3` 峰值内存仅 **`23.81–26.30 MiB`**），无分片 2,917 文件 Zarr 3 首次重开全读略快（`984.9` 对 `1,172.1 ms`，热句柄全读仍为 `.z3` 以 `762.3` 对 `892.8 ms` 领先）。
- **基础复现**：可从 `v2.1.0` 固定直链下载 [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)（`1.912 GB`）直接实测 `libzxdec`，或运行 `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3` 复现全部 5 种 Zarr 3 配置、三轴切片、标准随机 ROI、同步 `FusedCodecPipeline.read_sync` 管线、重叠 `16×` ROI 调度及对称冷句柄对照（实测对比 `.z3` 时请将 `--synthetic 128x128x128` 替换为 `--tiff-zip <路径> --z3-file <路径> --libzxdec <路径>`，完整独立命令见 [`docs/benchmarks.md`](docs/benchmarks.md) 第 2.4 节）。

## 工程集成与测试覆盖范围

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/open-decoder-architecture-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/open-decoder-architecture-zh-light.svg">
    <img src="assets/charts/open-decoder-architecture-zh-dark.svg" alt="libzxdec 2.2.0 开源纯解码架构、47 函数 C11 ABI 1 与双轨许可边界" width="100%">
  </picture>
</p>

- **C11 / C++20 读库（`libzxdec/`，`216` 文件 / `4.05 MB`）**。**冻结的 C ABI v1（47 个导出符号）**（`0` 编码符号，Linux `nm` 与 Windows `dumpbin` 实测静态符号零泄漏，macOS ARM64 `Mach-O` 符号零泄漏门禁已配置于 [macOS 工作流](.github/workflows/ci-macos.yml) 随推送验证），保留已有 44 个入口，新增 3 个 `zxdec_volume_read_*_typed` 函数以支持有符号 16 位（`0x101`）体数据。分配体数据缓冲区前请先读取 `zxdec_get_info` 返回的 `sample_type`。详见 [C11 头文件](libzxdec/include/zxdec/zxdec.h)、[C++20 封装](libzxdec/include/zxdec/zxdec.hpp)及[支持格式与缓冲区说明](docs/SUPPORTED-FORMATS.md)。支持 `find_package(libzxdec CONFIG REQUIRED)` 和 `pkg-config`，并可通过 `-DZXDEC_USE_SYSTEM_DEPS=ON` 强制改用系统 `libzstd`、`liblz4` 与 SIMDe 头文件。
- **OpenImageIO / FFmpeg 参考契约适配器**：`libzxdec/examples/oiio_contract_adapter.cpp` 与 `ffmpeg_contract_adapter.cpp` 为参考契约示例（非上游已合并集成）。[上游 FFmpeg](https://ffmpeg.org/doxygen/trunk/md_LICENSE.html) 链接 Apache-2.0 `libzxdec` **必须**启用 `--enable-version3`。
- [Python 规范校验](docs/specs/README.md)不调用 `libzxdec`，检查六种格式的七份清单样例和四份一致性向量。结果限于这些样例。其他测试记录见[历史覆盖范围](docs/FUZZING-AND-AUDIT.md)。
- 六格式 `libzxdec` 历史模糊测试累计执行 287,053,606 次，覆盖完整解码与解析路径（未单列成功完成全图解码的次数，其 5,419 份精简输入未随仓分发）。公开的 892 份语料属于另一套 C99 参考测试（累计 24,080,075,808 次执行，含 23,563,312,749 次帧头封装探测与 516,763,059 次全图、局部区域及回调测试，其中 110,796,143 次执行以全图为测试目标）。
- **Windows x64。** 桌面套件含看图器、播放器和由 ZX-Codec 提供的四款插件，适配 Photoshop（`ZXI.8bi`）、DaVinci Resolve（`ZXV1.dvcp`）、Blender 和 Cinema 4D。Windows 外壳和 QuickLook 集成另计。宿主名称只说明兼容性。独立离线导出器提供 Windows 和 Linux x86-64 版。[macOS 工作流](.github/workflows/ci-macos.yml)用于构建和测试。

## 许可与合规

| 组件层级 | 适用协议 | 可用范围 |
| :--- | :--- | :--- |
| **开源纯解码层**<br>`libzxdec`、`pyzxdec 0.2.0`、C99 参考实现（栅格子集）、6 规范与向量 | **Apache-2.0**<br>（[LICENSE](LICENSE) · [NOTICE](NOTICE)） | Apache-2.0 允许商用，包括云端 API 和收费解码。`libzxdec` 覆盖六个公开解码范围，C99 参考实现仅覆盖部分栅格格式。编码器与 `ZX-N1-BF16` 另计。上游 FFmpeg 链接该库须启用 `--enable-version3`。 |
| **独立写端与桌面套件**<br>桌面套件、4 款宿主插件、系统集成、`zx-codec 2.2.2` | **免费专有软件**<br>（[EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)） | 以个人身份独立开展符合条件的个人项目，最多使用两台直接控制的设备。受托创作须在本人所有并直接控制的设备上独立完成实质创作并交付成品。获认可的学校、高校和非营利科研机构可用于教学及以发表为目的的非商业学术研究。商业研发、收费转码和数据处理服务不在上述免费范围内。完整条件见协议。 |
| **企业评估、生产与商业 SDK**<br>全 6 格式、`ZX-N1-BF16`、OEM 与多机试验 | **30 日评估 / 商业授权**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 每个关联集团或无所属集团的独立被许可人，每个大版本系列可免费评估一次，限一台与生产隔离的内部机器，连续 30 个自然日。评估产物不得投入业务。延期或多机试验须事先取得书面同意。专有工具用于企业生产须事先取得付费书面许可。商业 SDK 另签。 |
| **独立离线导出器（`R_exit`）**<br>Win x64 / Linux x86-64 绿色单文件 | **免费专有软件**<br>（[EULA](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt) · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)） | 个人和机构均可用合法取得的独立导出器免费离线恢复自己合法生成的历史档案，含受支持的旧版 `.zxf`。可恢复内容见对应版本格式表。仅限自有档案恢复，不得编码、接入流水线或提供第三方商业服务。 |

> **必要合规说明：**
> 1. **通用存储工具（非医疗器械）**：ZX-Codec 与 `.z3` 是通用存储工具，均未作为医疗器械注册、备案或认证。专有软件依 EULA 排除临床诊断、临床辅助决策及安全攸关系统用途。Apache-2.0 对开源读库不设使用领域限制，依 [Apache-2.0 第 7、8 条](https://www.apache.org/licenses/LICENSE-2.0)按现状提供。
> 2. **Adobe 视频插件**：鉴于 Adobe 开发者条款，我们从 v2.1.0 起主动停止分发 Premiere Pro、After Effects 与 Media Encoder 三款视频插件。Adobe 未要求下架。Photoshop 插件（`ZXI.8bi`）按独立条款继续提供。详见[插件说明](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)。
> 3. **This product includes DNG technology under license by Adobe.** 该英文署名为 Adobe 公开免版税 [DNG 规范专利许可](https://helpx.adobe.com/camera-raw/digital-negative.html)所要求。帧象（无锡）科技有限公司与 Adobe 无关联、赞助、认证或合作关系，产品不含 Adobe DNG SDK 源码或二进制。该授权仅覆盖符合 DNG 规范的读写（不覆盖 `.zxraw` 本身），不影响 `libzxdec` 的 Apache-2.0 许可。
> 4. **旧版 `v2.0.x` `.zxf` 兼容**：开源 `libzxdec` 实现 `v2.1.0+` 统一 `ZXF2` 规范，遇到已排除的 `v2.0.x` 布局会返回 `ZXDEC_ERR_UNSUPPORTED`。自有合法 `v2.0.x` `.zxf` 档案可通过独立 **ZX-Codec Exporter** 离线恢复为完整多通道 OpenEXR 或主通道 32 位浮点 TIFF，详见[支持格式](docs/SUPPORTED-FORMATS.md)。

---

**发布主体**：帧象（无锡）科技有限公司 / ZhenXiang (Wuxi) Technology Co., Ltd. · This product includes DNG technology under license by Adobe.（依 Adobe 公开 DNG 规范专利许可标注，不代表 Adobe 官方背书或合作）。

[中文官网](https://zxcodec.com/?lang=zh) · [格式规范](docs/specs/README.md) · [支持格式与 ABI](docs/SUPPORTED-FORMATS.md) · [完整基准](docs/benchmarks.md) · [模糊测试与审计](docs/FUZZING-AND-AUDIT.md) · [Adobe 插件说明](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [商业授权](COMMERCIAL.md) · [专利政策](docs/legal/patent-policy.md) · [样片署名](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
