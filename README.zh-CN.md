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
  <a href="https://pypi.org/project/pyzxdec/0.2.0/">pyzxdec 0.2.0 · Apache-2.0</a> · <a href="https://pypi.org/project/zx-codec/2.2.2/">zx-codec 2.2.2 · EULA v7</a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec 持续模糊测试 CI" height="20"></a>
</p>

`libzxdec` 是支持六种无损格式的 C++20 解码库。本仓提供读库、[码流规范](docs/specs/README.md)及静图、图层、浮点 HDR、相机 RAW、视频和三维体数据的测试文件。编码器另行分发。

ZX-Codec 面向多通道浮点 HDR、三维体数据、16 位直通透明视频和相机 RAW。管线里反复读取占用时间多时，可试作本地缓存或工作存储。保留原件及适合素材的 OpenEXR、TIFF 或 Zarr 母版。网页交付继续用 PNG、JPEG 或 WebP。单机计时不能说明生态覆盖面。切换交换格式前，先验证接收方的软件能否读回。

**Python 只读。** [pyzxdec 0.2.0](https://pypi.org/project/pyzxdec/0.2.0/) 内含 `libzxdec 2.2.0`，采用 Apache-2.0 许可，不含编码器。本仓[原生源码](libzxdec/README.md)为 `2.2.2`（C11 ABI 1）。开发阶段的分项测试见[版本记录](CHANGELOG.md)。

**Python 读写。** [zx-codec 2.2.2](https://pypi.org/project/zx-codec/2.2.2/) 是专有包，不提供 CT 写入。该包、桌面工具和插件适用 [EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)。个人、自由职业者和教学科研用户的免费使用条件见 §2.1–2.2，排除情形见 §4.1(3)–(5)。另见[评估与生产授权](COMMERCIAL.md)。

Apache-2.0 解码器可从公开源码构建并核对解码样本。编码器闭源，只能用获授权的版本检查输出。符合条件的用户可按协议免费使用单机工具，商业 SDK 另行签约。一次往返只验证所用文件和版本，不能审计闭源编码实现。

## 快速上手

```bash
# 编译与测试（全 6 格式 + SHA-256 样片校验）Apache-2.0 libzxdec（CMake >= 3.20，单配置 shell）
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json --dir libzxdec/tests/fixtures
```

装 Python 只读包请运行 `python -m pip install pyzxdec==0.2.0`。两个 Python 包均提供 Windows 和 Linux（manylinux_2_28）的 x86-64 轮子。以下检查从仓库根目录运行。

```bash
# 零 libzxdec 独立 Python 规范解码校验（ZXF2 需 Python 3.14+ 或可用 Python/系统 Zstd 后端）
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures

# 可选的专有写端往返测试（EULA v7）
python -m pip install zx-codec==2.2.2 numpy
python samples/benchmark_quick.py
```

免编译 Windows/Linux 单文件 `zxdec-bench` 验证包位于 [最新发行版](https://github.com/7owel/ZX-Codec/releases/latest)，可选全分辨率大样片包（[`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) 与 [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)）沿用 `v2.1.0` 固定直链免重传，浏览器零上传 WASM 逐像素验真见 [zxcodec.com/demo/?lang=zh](https://zxcodec.com/demo/?lang=zh)。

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

`libzxdec 2.2.0`（内置 `Zstd 1.6.0`）、原生 C++ **OpenEXR 3.1.5**（`Imf::InputFile`）与原生 C **FFmpeg `libavcodec 60.31.102`**（预加载内存 `AVPacket`）在**同一 C++20 进程**内于空机 **AMD Ryzen 9 9950X3D（WSL2 Ubuntu 24.04，GCC `13.3.0`）** 正面对测，统一线程预算并在全部紧致输出路径逐轮执行 标准 SHA-256 核验（零拷贝原生 `AVFrame` 为免拷贝且免逐轮哈希的理论下界对照）。12 组原始 JSON 复现细节见 [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md)。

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

- 六格式 libzxdec 历史测试共执行 287,053,606 次，覆盖完整解码等路径，未单列成功完成完整解码的次数。5,419 份精简输入未随仓分发。公开的 892 份属于另一套 C99 测试。C99 的 24,080,075,808 次执行中，23,563,312,749 次为帧头或封装探测。另 516,763,059 次包括全图、局部区域及回调测试，其中全图测试入口执行 110,796,143 次。
- **Windows x64。** 桌面套件含看图器、播放器和由 ZX-Codec 提供的四款插件，适配 Photoshop（`ZXI.8bi`）、DaVinci Resolve（`ZXV1.dvcp`）、Blender 和 Cinema 4D。Windows 外壳和 QuickLook 集成另计。宿主名称只说明兼容性。独立离线导出器提供 Windows 和 Linux x86-64 版。[macOS 工作流](.github/workflows/ci-macos.yml)用于构建和测试。

## 许可边界、合规声明与历史兼容

| 组件层级 | 适用协议 | 授权范围与必载义务 |
| :--- | :--- | :--- |
| **开源纯解码层**<br>`pyzxdec 0.2.0` / `libzxdec`、C99 参考、6 规范与向量 | **Apache-2.0**<br>（[LICENSE](LICENSE) · [NOTICE](NOTICE)） | 全球个人、开源项目及企业均可永久免费使用 `libzxdec`（已公开的 6 种格式范围）、`reference/zxi_c99`（支持的栅格子集）和公开规范，含商业产品、付费 SaaS、云端 API 与收费纯解码或读出转换服务。不含编码器及 `ZX-N1-BF16`。第三方与下游许可另行适用，包括 FFmpeg 的 `--enable-version3` 和 DNG 规范兼容功能的 Adobe 署名要求。 |
| **预编译免费专有软件**<br>桌面套件、4 款宿主插件、系统集成、`zx-codec 2.2.2` | **免费专有软件**<br>（[EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)） | 符合条件的自然人、独立自由职业者（EULA §2.1，最多 2 台本人直接控制的设备）与非商业学校、高校、科研机构（EULA §2.2）可免费使用相应软件包支持的格式，不含 EULA §4.1(3)–(5) 特别受限商业用途。 |
| **注册企业/组织生产与商业 SDK**<br>全 6 格式（**含 8 位 `.zxi`**）、`ZX-N1-BF16` | **30 日评估 / 付费书面授权**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 依 EULA §2.3，每个关联集团或无所属集团的单一被许可人，每个大版本系列享一次免费 **30 个自然日单机隔离非生产评估**。使用专有组件正式商业生产须**事先取得付费书面授权**。商业 SDK 需另行签约，多机验证见 `COMMERCIAL.md` §4。 |
| **永久免费独立离线导出器（`R_exit`）**<br>Win x64 / Linux x86-64 绿色单文件 | **免费专有软件**<br>（EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)） | 永久免费离线导回**自有合法档案**为 PNG、TIFF、OpenEXR、DNG、MOV 或切片，含旧版 `v2.0.x` `.zxf` 归档。免激活、零遥测，不得用于面向第三方的收费加工服务。 |

> **必载法务与合规说明：**
> 1. **工业与科研用途边界**。ZX-Codec 是通用存储工具，`.z3` 示例面向工业检测与科研。相关工具并非经注册、备案或认证的医疗器械。帧象另行分发的专有软件依 EULA 第 4.3 条，不得直接用于临床诊断或临床辅助决策，亦不得用于安全攸关系统。Apache-2.0 对独立开源发布的作品不附加使用领域限制。开源作品适用 [Apache-2.0 第 7、8 条](https://www.apache.org/licenses/LICENSE-2.0)规定的担保排除和责任限制，包括适用法律另有要求或各方另有书面约定时的例外。各方依法承担各自适用的合规义务。
> 2. **Adobe 视频插件。** 考虑 Adobe 开发者条款第 6.17 条的地域限制，我们自 v2.1.0 起主动停止分发 Premiere Pro、After Effects 和 Media Encoder 插件。Adobe 没有要求下架。Photoshop 插件（`ZXI.8bi`）按独立协议保留。详见[地域范围和交换方式](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)。
> 3. **This product includes DNG technology under license by Adobe.** 这句英文是 Adobe 公开、免版税的 [DNG 规范专利许可](https://helpx.adobe.com/camera-raw/digital-negative.html)要求在源码和文档中保留的署名。符合条件的实现者无需申请或审核即可使用该许可。帧象（无锡）科技有限公司与 Adobe 无关联或合作关系，未获 Adobe 赞助、认证或背书。产品不含 Adobe DNG SDK 源码或二进制文件。授权只涉及按 DNG 规范读写所必需的专利权利要求，第 (c) 项明确排除其他文件格式的实现。它不覆盖 `.zxraw` 格式本身，也不改变 `libzxdec` 的 Apache-2.0 许可。 分发 DNG 相关功能时请保留署名。详见[元数据、撤回和担保条款](COMMERCIAL.md)。
> 4. **旧版 `v2.0.x` `.zxf` 兼容说明**：Apache-2.0 开源库 `libzxdec` 实现自 `v2.1.0` 起的统一公开 `ZXF2` 解码规范，遇到旧版隔离平面等被排除的 `v2.0.x` 布局时会明确返回 `ZXDEC_ERR_UNSUPPORTED`。旧版 `v2.0.x` `.zxf` 的自有合法档案可依 EULA §2.4 用独立的 **ZX-Codec Exporter** 永久免费离线恢复。桌面 Viewer 仍适用其相应许可。导出器可还原完整多通道 **OpenEXR**，或将主灰度/RGB/RGBA 通道导出为 **32 位浮点 TIFF**，拒绝无法表示的 `UINT` 通道，详见[支持格式](docs/SUPPORTED-FORMATS.md)。

---

**发布主体**：帧象（无锡）科技有限公司 / ZhenXiang (Wuxi) Technology Co., Ltd. · DNG 规范署名 · This product includes DNG technology under license by Adobe.

该署名是 Adobe 公开 DNG 规范专利许可要求的合规标注，不代表 Adobe 官方背书、认证或合作。
[中文官网](https://zxcodec.com/?lang=zh) · [格式规范](docs/specs/README.md) · [支持格式与 ABI](docs/SUPPORTED-FORMATS.md) · [完整基准](docs/benchmarks.md) · [模糊测试与审计](docs/FUZZING-AND-AUDIT.md) · [Adobe 插件说明](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [商业授权](COMMERCIAL.md) · [专利政策](docs/legal/patent-policy.md) · [样片署名](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
