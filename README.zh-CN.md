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
  <a href="#实测基准对称纯-c20-与-3d-ct">实测基准</a> ·
  <a href="docs/specs/README.md">格式规范</a> ·
  <a href="COMMERCIAL.md">商业授权</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">发行版下载</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=090D16&color=4148E3&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-libzxdec.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-libzxdec.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzz%20CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="libzxdec 持续模糊测试 CI" height="20"></a>
</p>

**`libzxdec` 是永久 Apache-2.0 开源的多核 C++20 纯解码库（本仓不含编码器），并公开全部 6 种高比特深度无损格式的比特级规范**，覆盖多通道浮点 HDR（`.zxf`）、16 位直通透明视频（`.zxv1`）、16 位多层 P3（`.zxil`）、相机 RAW（`.zxraw`）、无损静图（`.zxi`）与面向工业与科研的单文件三维体数据（`.z3`）。

**ZX-Codec `v2.2.1`（`libzxdec 2.2.1`，C11 ABI 1，内置 Zstd `1.6.0`）** 在 `v2.2.0` 基础上合入三项纯读加速（以下均为分项回移非独占开发对照数据，C11 ABI 1 与码流格式保持不变）：16 位 3/4 平面 `ZIF1` 视频 4K16 合成单包解码 `7.90–9.54×`、`.z3` 电池 CT 斜向切片前缀早停与 PCLMUL 在 1T/4T 共 28 项对照中提速 `1.76–2.87×`（1T `1.84–2.87×`，4T `1.76–2.85×`）、`.zxil` 5 层全读 1T 4 通道交织 `2.27×`，以及 `.zxraw` 模式 5 全图 1T 解码 `1.47×`（47MP 全图 1T `1.16×`）。同时延续 `v2.2.0` 在原有无符号 16 位体数据基础上新增有符号 16 位 B48 读取（`0x101`），并带来大体积 `.zxv1` 随机流式回调、`.zxraw` 条带级 ROI 裁剪解码、三维重叠 ROI 砖去重、`.zxf` 批选面共享锚点复用，同时彻底修复此前 47MP 16 位 `.zxi` 单线程偏慢问题。徽章、下载地址和 `pip install zx-codec` 指向已发布的软件包，适用许可与支持格式请以相应版本的随附文件为准。

**编码器、桌面套件与宿主插件为独立分发的专有软件。** 符合条件的个人、独立自由职业者与非商业教学科研用户可免费使用，不含 EULA §4.1(3)–(5) 特别受限商业用途。企业依 §2.3 享有一次免费的 30 天单机隔离非生产评估，正式生产须事先取得付费书面授权。详见 [EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt) 与[商业授权说明](COMMERCIAL.md)。

## 快速上手

```bash
# 编译与测试（全 6 格式 + SHA-256 样片校验）Apache-2.0 libzxdec（CMake >= 3.20，单配置 shell）
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json --dir libzxdec/tests/fixtures
```

```bash
# 零 libzxdec 独立 Python 规范解码校验（ZXF2 需 Python 3.14+ 或可用 Python/系统 Zstd 后端）
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures

# 本地 Python 往返编解码快速复现（预编译免费专有轮子，Win/Linux x86-64）
pip install zx-codec numpy && python samples/benchmark_quick.py
```

免编译 Windows/Linux 单文件 `zxdec-bench` 验证包位于 [最新发行版](https://github.com/7owel/ZX-Codec/releases/latest)，可选全分辨率大样片包（[`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) 与 [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)）沿用 `v2.1.0` 固定直链免重传，浏览器零上传 WASM 逐像素验真见 [zxcodec.com/?lang=zh](https://zxcodec.com/?lang=zh)。

<p align="center">
  <img src="assets/demos/zx-codec-v220-showcase.webp" alt="ZX-Codec 桌面实机演示：Windows 资源管理器原生缩略图、4K 16 位直通透明视频播放与 3D 工业 CT 三轴正交切面" width="100%">
</p>

## 实测基准：对称纯 C++20 与 3D CT

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-zh-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-zh-dark.svg" alt="libzxdec 2.2.0 全 6 格式 16T 原生解码吞吐与对称纯 C++ OpenEXR、FFV1、libjxl 对照图" width="100%">
  </picture>
</p>

### 一、对称纯 C++20 公平实测（`repro_fair_cpp/`，同进程紧致路径逐轮 SHA-256）

`libzxdec 2.2.0`（内置 `Zstd 1.6.0`）、原生 C++ **OpenEXR 3.1.5**（`Imf::InputFile`）与原生 C **FFmpeg `libavcodec 60.31.102`**（预加载内存 `AVPacket`）在**同一 C++20 进程**内于空机 **AMD Ryzen 9 9950X3D（WSL2 Ubuntu 24.04，GCC `13.3.0`）** 正面对测，统一线程预算并在全部紧致输出路径逐轮执行 FIPS 180-4 SHA-256 核验（零拷贝原生 `AVFrame` 为免拷贝且免逐轮哈希的理论下界对照）。12 组原始 JSON 复现细节见 [`repro_fair_cpp/README.md`](repro_fair_cpp/README.md)。

| 素材与对称计时边界 | `libzxdec 2.2.0` P50（吞吐） | 原生 C/C++ 基线 P50 | 倍率与取舍说明 |
| :--- | ---: | ---: | :--- |
| **4K 14 通道 *The Lone Monk*（`315.19 MB`）** · 16T 复用缓冲 | **14.07 ms**（`21,363 MiB/s`） | EXR ZIP `70.89 ms` · PIZ `82.92 ms` | 快 ZIP **`5.04x`** · 快 PIZ **`5.89x`**（`162.99` 对 `206.7 / 202.5 MB`） |
| **4K 14 通道 *The Lone Monk*** · 16T 全冷开 + 新分配 + 析构 | **100.37 ms**（`2,995 MiB/s`） | EXR ZIP `174.48 ms` · PIZ `201.58 ms` | 快 ZIP **`1.74x`** · 快 PIZ **`2.01x`**（双方同含 `~86–119 ms` fresh 对 reuse 总差额，含打开、分配、缺页与关闭） |
| **4K 14 通道 *The Lone Monk*** · 1T 复用 / 1T 冷开 | **130.24** / **218.13 ms** | ZIP `880.18 / 974.53` · PIZ `901.46 / 994.09` | 复用 **`6.76x / 6.92x`** · 冷开 **`4.47x / 4.56x`** |
| **4K 16 位直通透明 30 帧（`1,990.66 MB`，`gbrap16le`）** · 16T | **128.98 ms**（**`232.60 fps`**） | FFV1 紧致 `1,094.62` · 零拷贝 `1,053.29 ms` | 紧致 **`8.49x`**（逐轮 SHA-256） · 零拷贝 **`8.17x`**（免拷贝下界） · 100% 留存隐藏 RGB · 30 帧体积 FFV1 小 `13.4%` |
| **4K 16 位直通透明 30 帧** · 1T 内存 `libavcodec` | **755.14 ms**（`39.73 fps`） | FFV1 紧致 `12,438.52` · 零拷贝 `12,298.35 ms` | 紧致 **`16.47x`**（逐轮 SHA-256） · 零拷贝 **`16.29x`**（免逐轮哈希下界） |
| **1080p 10 位 4:4:4 机器人 60 帧（`yuv444p10le`，`746.50 MB`）** · 16T | `666.10 ms`（`90.08 fps`，`106.7 MB`） | **FFV1** 紧致 **`424.12 ms`**（`83.3 MB`） | **`0.64x` — FFV1 领先**（快 `1.57x`，体积小 `21.9%`） |
| **1080p 8 位 4:2:0 行车记录 180 帧（`yuv420p`，`559.87 MB`）** · 16T | `797.86 ms`（`225.60 fps`，`174.1 MB`） | **FFV1** 紧致 **`658.70 ms`**（`140.3 MB`） | **`0.83x` — FFV1 领先**（快 `1.21x`，体积小 `19.4%`） |

*完整 Win11 全 6 格式实测（含已修复的 47MP 16 位 `.zxi`：1T `114.36 ms` 快 C99 标量 `2.68x`、16T `41.52 ms` / `6,491 MiB/s`、`.zxv1` 区域编译边界、流式回调与有符号 `int16` 3D 扩展）、历史四档冷盘矩阵、A100 PyTorch 加载与 19 相机 DNG 实测单列于 [`docs/benchmarks.md`](docs/benchmarks.md)（编码档位全局统一为 **极速 (Fast) / 均衡 (Balanced) / 高压缩 (Compact)**）。*

### 二、3.01 GB 工业 3D CT：单文件 `.z3` 对比 `Zarr 3 分片 (Blosc1)`

同机空机 **Ryzen 9 9950X3D（16 线程，Win11 热页缓存，逐轮 SHA-256）** 实测 `Li_Fe_S2` 工业锂电池 CT（`1,152 × 1,142 × 1,142 uint16`，原始体素 `3,004.79 MB`，Zenodo `17010124`）。Zarr 3 采用 `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev`（**Blosc1 C 库**，未安装亦不宣称 `blosc2`），并同步测出标准顺序路径与绕开 Python `asyncio` 事件循环的 16 线程同步 `FusedCodecPipeline` 公平优化路径。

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

- **取舍、内存与有符号 `int16` 扩展**：热页缓存下 `.z3` B48 全卷热解达 **3,759 MiB/s**（16T 扩展 **`15.11x`**），随机 `16×96³` ROI 较标准分片 Zarr 3 快 **`5.01x`**（`14.10` 对 `70.62 ms`），即使对比 16 线程同步优化后的分片 Zarr 3（`38.80 ms`）仍快 **`2.75x`**，重叠 ROI 经砖去重达 **`3.19 ms`**（`5,012.9 块/s`，较同步分片 Zarr 3 快 **`12.60x`**）。新增有符号 16 位 B48（`0x101`，`583×512×512`）16T 热解仅 **`65.71 ms`**（**`4,436 MiB/s`**，`15.41x` 扩展）。**Zarr 3 胜出项透明并列**：5 种测试 Zarr 3 配置中有 4 种端到端写盘更快（`2,337.9–3,170.3 ms`，以整卷 `3.005 GB` 驻留内存换取，而细块分片 `FineChunk` 为 `6,290.8 ms` 慢于 `.z3` 流式写 `5,801.6 ms` B48 / `5,817.2 ms` B64 且 `.z3` 峰值内存仅 **`23.81–26.30 MiB`**），无分片 2,917 文件 Zarr 3 首次重开全读略快（`984.9` 对 `1,172.1 ms`，热句柄全读仍为 `.z3` 以 `762.3` 对 `892.8 ms` 领先）。
- **基础复现**：可从 `v2.1.0` 固定直链下载 [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3)（`1.912 GB`）直接实测 `libzxdec`，或运行 `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3` 复现 5 种基础 Zarr 3 配置与标准随机 ROI 读测（实测对比 `.z3` 时请将 `--synthetic 128x128x128` 替换为 `--tiff-zip <路径> --z3-file <路径> --libzxdec <路径>`，完整独立命令见 [`docs/benchmarks.md`](docs/benchmarks.md) 第 2.4 节，公开脚本覆盖标准顺序 Zarr 3 索引与随机 ROI，不含额外同步 `read_sync` 管线与重叠 ROI 调度）。

## 工程集成、桌面生态与审计明细

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/open-decoder-architecture-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/open-decoder-architecture-zh-light.svg">
    <img src="assets/charts/open-decoder-architecture-zh-dark.svg" alt="libzxdec 2.2.0 开源纯解码架构、47 函数 C11 ABI 1 与双轨许可边界" width="100%">
  </picture>
</p>

- **C11 / C++20 读库（`libzxdec/`，`215` 文件 / `4.01 MB`）**。ABI 1 共 **47 个函数**（`0` 编码符号，Linux `nm` 与 Windows `dumpbin` 实测静态符号零泄漏，macOS ARM64 `Mach-O` 符号零泄漏门禁已配置于 [macOS 工作流](.github/workflows/ci-macos.yml) 随推送验证），保留已有 44 个入口，新增 3 个 `zxdec_volume_read_*_typed` 函数以支持有符号 16 位（`0x101`）体数据。分配体数据缓冲区前请先读取 `zxdec_get_info` 返回的 `sample_type`。详见 [C11 头文件](libzxdec/include/zxdec/zxdec.h)、[C++20 封装](libzxdec/include/zxdec/zxdec.hpp)及[支持格式与缓冲区说明](docs/SUPPORTED-FORMATS.md)。支持 `find_package(libzxdec CONFIG REQUIRED)` 和 `pkg-config`。
- **OpenImageIO / FFmpeg 参考契约适配器**：`libzxdec/examples/oiio_contract_adapter.cpp` 与 `ffmpeg_contract_adapter.cpp` 为参考契约示例（非上游已合并集成）。[上游 FFmpeg](https://ffmpeg.org/doxygen/trunk/md_LICENSE.html) 链接 Apache-2.0 `libzxdec` **必须**启用 `--enable-version3`。
- **独立规范校验与模糊测试审计**：[`docs/specs/verify_specs.py`](docs/specs/verify_specs.py)（零 `libzxdec` 调用）对 3 种格式的 4 份公开样例（`sample.zxf` 调标准 Zstd、`sample.zxraw` 纯 Python、无符号 `sample.zxv3d` B48 与 `sample_b48root.zxv3d` B48root 纯 Python 加三级 CRC-32）执行全量独立像素/体素解码并逐字节校验 SHA-256，配合独立 C99 参考解码器 `reference/zxi_c99`（`ZXI`），6 种公开格式中已有 4 种具备不依赖 `libzxdec` 的独立参考解码校验，`ZXIL` 与 `ZXV1` 由 `libzxdec` SIMD 与纯标量 CTest 双路 SHA-256 断言验证。历史版本的代码审计、模糊测试及样例范围见 [`docs/FUZZING-AND-AUDIT.md`](docs/FUZZING-AND-AUDIT.md)。
- **桌面套件与宿主生态**：Windows x64 安装包含看图器、播放器（一键无损重封装 `.mov`）、**4 款原生创意宿主插件**（Adobe Photoshop `ZXI.8bi`、DaVinci Resolve `ZXV1.dvcp`、Blender、Cinema 4D）＋ **Windows 资源管理器/QuickLook 集成**，另附 Windows/Linux x86-64 免安装离线导出器（`R_exit`）及 `win_amd64` / `manylinux_2_28_x86_64` Python 轮子。Apple Silicon 编译与测试项目见 [macOS 工作流](.github/workflows/ci-macos.yml)。

## 许可边界、合规声明与历史兼容

| 组件层级 | 适用协议 | 授权范围与必载义务 |
| :--- | :--- | :--- |
| **开源纯解码层**<br>`libzxdec`、C99 参考、6 规范与向量 | **Apache-2.0**<br>（[LICENSE](LICENSE) · [NOTICE](NOTICE)） | 全球个人、开源项目及企业均可永久免费使用 `libzxdec`（已公开的 6 种格式范围）、`reference/zxi_c99`（支持的栅格子集）和公开规范，含商业产品、付费 SaaS、云端 API 与收费纯解码或读出转换服务。不含编码器及 `ZX-N1-BF16`。第三方与下游许可另行适用，包括 FFmpeg 的 `--enable-version3` 和 DNG 规范兼容功能的 Adobe 署名要求。 |
| **预编译免费专有软件**<br>桌面套件、4 款宿主插件、系统集成、PyPI 轮子 | **免费专有软件**<br>（[EULA-2026.12-v7](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)） | 符合条件的自然人、独立自由职业者（EULA §2.1，最多 2 台本人直接控制的设备）与非商业学校、高校、科研机构（EULA §2.2）可免费使用相应软件包支持的格式，不含 EULA §4.1(3)–(5) 特别受限商业用途。 |
| **注册企业/组织生产与商业 SDK**<br>全 6 格式（**含 8 位 `.zxi`**）、`ZX-N1-BF16` | **30 日评估 / 付费书面授权**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 企业与组织依 EULA §2.3 享 1 次免费的 **30 日单机隔离非生产评估**。使用专有组件正式商业生产须**事先取得付费书面授权**。商业 SDK 需另行签约，多机验证见 `COMMERCIAL.md` §4。 |
| **永久免费独立离线导出器（`R_exit`）**<br>Win x64 / Linux x86-64 绿色单文件 | **免费专有软件**<br>（EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)） | 永久免费离线导回**自有合法档案**为 PNG、TIFF、OpenEXR、DNG、MOV 或切片，含旧版 `v2.0.x` `.zxf` 归档。免激活、零遥测，不得用于面向第三方的收费加工服务。 |

> **必载法务与合规说明：**
> 1. **工业与科研用途边界**。ZX-Codec 是通用存储工具，`.z3` 示例面向工业检测与科研。相关工具并非经注册、备案或认证的医疗器械。帧象另行分发的专有软件依 EULA 第 4.3 条，不得直接用于临床诊断或临床辅助决策，亦不得用于安全攸关系统。Apache-2.0 对独立开源发布的作品不附加使用领域限制。开源作品适用 [Apache-2.0 第 7、8 条](https://www.apache.org/licenses/LICENSE-2.0)规定的担保排除和责任限制，包括适用法律另有要求或各方另有书面约定时的例外。各方依法承担各自适用的合规义务。
> 2. **Adobe 视频插件说明**：Adobe Photoshop（`ZXI.8bi`）保持完整支持。Premiere Pro / After Effects / Media Encoder 三款视频插件自 `v2.1.0` 起因 Adobe 开发者条款 §6.17 / §6.12 停止分发，详见 [`docs/ADOBE-VIDEO-PLUGINS-NOTICE.md`](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)。
> 3. **Adobe DNG 署名**。`libzxdec` 不含 Adobe DNG SDK 源码或二进制文件，帧象与 Adobe 无关联关系，亦未获其背书或认证。分发 DNG 规范兼容功能时，须在源码与文档保留署名 “This product includes DNG technology under license by Adobe.” [Adobe DNG 规范专利许可](https://helpx.adobe.com/camera-raw/digital-negative.html) 仅覆盖符合 DNG 规范读写所需的必要权利要求，明确排除第 (c) 项所述的其他文件格式实现，`.zxraw` 格式本身不在该授权范围内。元数据互操作、防御性撤回条款和担保范围见[许可说明](COMMERCIAL.md)。
> 4. **旧版 `v2.0.x` `.zxf` 兼容说明**：Apache-2.0 开源库 `libzxdec` 实现自 `v2.1.0` 起的统一公开 `ZXF2` 解码规范，遇到旧版隔离平面等被排除的 `v2.0.x` 布局时会明确返回 `ZXDEC_ERR_UNSUPPORTED`。旧版 `v2.0.x` `.zxf` 的自有合法档案可依 EULA §2.4 用独立的 **ZX-Codec Exporter** 永久免费离线恢复。桌面 Viewer 仍适用其相应许可。导出器可还原完整多通道 **OpenEXR**，或将主灰度/RGB/RGBA 通道导出为 **32 位浮点 TIFF**，拒绝无法表示的 `UINT` 通道，详见[支持格式](docs/SUPPORTED-FORMATS.md)。

---

**发布主体**：帧象（无锡）科技有限公司 / ZhenXiang (Wuxi) Technology Co., Ltd. · This product includes DNG technology under license by Adobe.  
[中文官网](https://zxcodec.com/?lang=zh) · [格式规范](docs/specs/README.md) · [支持格式与 ABI](docs/SUPPORTED-FORMATS.md) · [完整基准](docs/benchmarks.md) · [模糊测试与审计](docs/FUZZING-AND-AUDIT.md) · [Adobe 插件说明](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [商业授权](COMMERCIAL.md) · [专利政策](docs/legal/patent-policy.md) · [样片署名](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
