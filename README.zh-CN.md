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

**`libzxdec` 是永久 Apache-2.0 开源的多核 C++20 纯解码库（本仓不含编码器），并公开全部 6 种高比特深度无损格式的比特级规范**，覆盖多通道浮点 HDR（`.zxf`）、16 位直通透明视频（`.zxv1`）、16 位多层 P3（`.zxil`）、相机 RAW（`.zxraw`）、无损静图（`.zxi`）与单文件三维工业 CT 体数据（`.z3`）。

**编码器、桌面套件与宿主插件为独立分发的专有软件**，个人、独立自由职业者与非商业高校科研永久免费读写，企业享 30 天单机隔离非生产评估（详见 [`EULA-2026.12-v6`](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)），正式企业生产须按 [`COMMERCIAL.md`](COMMERCIAL.md) 取得付费书面授权，现在即可通过 `pip install zx-codec` 生成测试文件并用开源 `libzxdec` 本地验证逐像素无损往返。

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

免编译 Windows/Linux 单文件 `zxdec-bench` 验证包与可选母带样片位于 [最新发行版](https://github.com/7owel/ZX-Codec/releases/latest)，浏览器零上传 WASM 逐像素验真见 [zxcodec.com/?lang=zh](https://zxcodec.com/?lang=zh)。

<p align="center">
  <img src="assets/demos/demo1-desktop-all-formats-zh.webp" alt="ZX-Codec 桌面全格式实机演示：资源管理器缩略图、4K 1:1 看图、16 位 P3 多图层、多通道浮点 HDR、47MP RAW、16 位直通透明视频与 3D 工业 CT 三轴切面" width="100%">
</p>

## 实测基准：对称纯 C++20 与 3D CT

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/libzxdec-6format-throughput-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/libzxdec-6format-throughput-zh-light.svg">
    <img src="assets/charts/libzxdec-6format-throughput-zh-dark.svg" alt="libzxdec 全 6 格式 16T 原生解码吞吐与对称纯 C++ OpenEXR、FFV1、libjxl 对照图" width="100%">
  </picture>
</p>

### 一、对称纯 C++20 公平实测（`repro_fair_cpp/`，同进程紧致路径逐轮 SHA-256）

`libzxdec`、原生 C++ **OpenEXR 3.1.5**（`Imf::InputFile`）与原生 C **FFmpeg `libavcodec 60.31.102`**（预加载内存 `AVPacket`）在**同一 C++20 进程**内于 **AMD Ryzen 9 9950X3D（WSL2 Ubuntu 24.04，GCC `13.3.0`）** 正面对测，统一线程预算并在全部紧致输出路径逐轮执行 FIPS 180-4 SHA-256 核验（零拷贝原生 `AVFrame` 为免拷贝且免逐轮哈希的理论下界对照）。[`repro_fair_cpp/README.md`](repro_fair_cpp/README.md) 中的原始 JSON 录于 `libzxdec 2.1.0`（内置 `Zstd 1.5.7`），`main` 后续已将随附 `Zstd` 升至 `1.6.0` 修复 CVE，本批实测未在 `1.6.0` 下重跑。

| 素材与对称计时边界 | `libzxdec` P50（吞吐） | 原生 C/C++ 基线 P50 | 倍率与取舍说明 |
| :--- | ---: | ---: | :--- |
| **4K 14 通道 *The Lone Monk*（`315.19 MB`）** · 16T 复用缓冲 | **15.47 ms**（`19,432 MiB/s`） | EXR ZIP `71.95 ms` · PIZ `89.30 ms` | 快 ZIP **`4.65x`** · 快 PIZ **`5.77x`**（`162.99` 对 `206.7 / 202.5 MB`） |
| **4K 14 通道 *The Lone Monk*** · 16T 全冷开 + 新分配 + 析构 | **104.41 ms**（`2,879 MiB/s`） | EXR ZIP `173.08 ms` · PIZ `200.21 ms` | 快 ZIP **`1.66x`** · 快 PIZ **`1.92x`**（双方同含 `~89–111 ms` fresh 对 reuse 总差额，含打开、分配、缺页与关闭） |
| **4K 14 通道 *The Lone Monk*** · 1T 复用 / 1T 冷开 | **157.14** / **245.06 ms** | ZIP `884.86 / 973.65` · PIZ `900.76 / 1,000.62` | 复用 **`5.63x / 5.73x`** · 冷开 **`3.97x / 4.08x`** |
| **4K 16 位直通透明 30 帧（`1,990.66 MB`，`gbrap16le`）** · 16T | **137.70 ms**（**`217.9 fps`**） | FFV1 紧致 `1,046.44` · 零拷贝 `1,032.35 ms` | 紧致 **`7.60x`**（逐轮 SHA-256） · 零拷贝 **`7.50x`**（免拷贝且免逐轮哈希下界） · 100% 留存隐藏 RGB · 30 帧体积 FFV1 小 `12.7%` |
| **4K 16 位直通透明 30 帧** · 1T 内存 `libavcodec` | **875.47 ms**（`34.3 fps`） | FFV1 紧致 `12,553.28` · 零拷贝 `12,533.62 ms` | 紧致 **`14.34x`**（逐轮 SHA-256） · 零拷贝 **`14.32x`**（免逐轮哈希下界） |
| **1080p 10 位 4:4:4 机器人 60 帧（`yuv444p10le`，`746.50 MB`）** · 16T | `694.53 ms`（`86.4 fps`，`106.7 MB`） | **FFV1** 紧致 **`443.95 ms`**（`83.3 MB`） | **`0.64x` — FFV1 领先**（快 `1.56x`，体积小 `21.9%`） |
| **1080p 8 位 4:2:0 行车记录 180 帧（`yuv420p`，`559.87 MB`）** · 16T | `829.51 ms`（`217.0 fps`，`174.1 MB`） | **FFV1** 紧致 **`688.81 ms`**（`140.3 MB`） | **`0.83x` — FFV1 领先**（快 `1.20x`，体积小 `19.4%`） |

*跨工具 Win11 全 6 格式表、已知 47MP 16 位 `.zxi` 1T 慢于 C99 标量（`0.64x`）记录、四档冷盘矩阵、A100 PyTorch 加载与 19 相机 DNG 实测单列于 [`docs/benchmarks.md`](docs/benchmarks.md)（编码档位全局统一为 **极速 (Fast) / 均衡 (Balanced) / 高压缩 (Compact)**）。*

### 二、3.01 GB 工业 3D CT：单文件 `.z3` 对比 `Zarr 3 分片 (Blosc1)`

同机 **Ryzen 9 9950X3D（16 线程，Win11 热页缓存，3 轮 P50，逐轮 SHA-256）** 实测 `Li_Fe_S2` 工业锂电池 CT（`1,152 × 1,142 × 1,142 uint16`，原始体素 `3,004.79 MB`，Zenodo `17010124`）。Zarr 3 采用 `zarr 3.4.2` + `numcodecs.blosc 1.21.7.dev`（**Blosc1 C 库**，未安装亦不宣称 `blosc2`）。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-light.svg">
    <img src="assets/charts/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg" alt="3.01 GB 工业 3D CT 单文件 .z3 对比 Zarr 3 分片 Blosc1 对照图" width="100%">
  </picture>
</p>

| 格式配置（16T · 原始 `3,004.79 MB`） | 文件数 | 体积（压缩比） | 端到端写 | 全卷读（重开 / 热） | 重开句柄切面 XY / XZ / YZ (ms) | 热 `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: |
| **ZXV3D B48（`.z3`）** | **1** | **1.912 GB**（`1.57x`） | **1,683.0 ms** | `1,097.2` / **796.6 ms** | **4.0 / 36.7 / 41.9** | **26.6 ms**（**601.3 块/s**） |
| **ZXV3D B64（`.z3`）** | **1** | **1.894 GB**（`1.59x`） | **1,738.8 ms** | `1,084.3` / **783.1 ms** | **3.3 / 48.3 / 52.4** | **28.3 ms**（**565.9 块/s**） |
| Zarr 3 分片 Blosc1 Zstd3 Shuffle | 82 | `2.049 GB`（`1.47x`） | `3,122.0 ms` | `1,606.4` / `1,406.7 ms` | `26.8 / 101.0 / 95.8` | `74.7 ms`（`214.3 块/s`） |
| Zarr 3 分片 Blosc1 Zstd3 Bitshuf | 82 | `2.047 GB`（`1.47x`） | `2,865.8 ms` | `1,578.9` / `1,415.5 ms` | `25.7 / 96.0 / 89.9` | `76.5 ms`（`209.2 块/s`） |
| Zarr 3 分片 Blosc1 LZ4 Shuffle | 82 | `2.539 GB`（`1.18x`） | `2,366.9 ms`* | `1,583.4` / `1,400.1 ms` | `26.9 / 96.7 / 90.1` | `74.2 ms`（`215.5 块/s`） |
| Zarr 3 细块分片 Blosc1 Zstd3 | 451 | `2.046 GB`（`1.47x`） | `6,599.8 ms` | `3,689.4` / `3,530.0 ms` | `48.1 / 178.5 / 175.7` | `109.2 ms`（`146.6 块/s`） |
| Zarr 3 无分片 Blosc1 Zstd3 | 2,917 | `2.049 GB`（`1.47x`） | `3,163.0 ms` | **1,060.5** / `937.8 ms` | `28.1 / 97.0 / 112.8` | `57.2 ms`（`279.8 块/s`） |

- **取舍与内存边界**：热页缓存下 `.z3` B48 热句柄切面达 **2.18 / 30.10 / 32.34 ms**（Zarr 分片 Bitshuffle 为 `24.72 / 95.83 / 86.50 ms`），流式编码峰值内存仅 **23.81–27.22 MiB**。无分片 2,917 文件 Zarr 全卷重开读略快（`1,060.5` 对 `1,084.3 / 1,097.2 ms`），`*`LZ4 纯内存写（`1,620.4 ms`，不含读源盘）略快但同口径磁盘端到端写为 `2,366.9 ms`（对比 `.z3` B48 `1,683.0 ms`）且体积大 `+32.8%`。
- **一键复现**：可从 [Releases](https://github.com/7owel/ZX-Codec/releases/latest) 下载 `ZX-Codec-Battery-CT-Full.z3`（`1.912 GB`）实测，或运行 `python repro/bench_zarr3_ct3d.py --synthetic 128x128x128 --threads 8 --rounds 3`。

## 工程集成、桌面生态与审计明细

- **C11 / C++20 读库（`libzxdec/`）**：导出 `44` 个锁定 C11 ABI 1 符号（`zxdec/zxdec.h`）与 C++20 RAII 封装，支持标准 CMake `find_package(libzxdec CONFIG REQUIRED)` 与 `pkg-config`，静态库零第三方符号泄漏（Linux `nm = 0`、Windows `dumpbin = 0`）。完整状态码、步长与校验和边界见 [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md)。
- **OpenImageIO / FFmpeg 参考契约适配器**：`libzxdec/examples/oiio_contract_adapter.cpp` 与 `ffmpeg_contract_adapter.cpp` 为参考契约示例（非上游已合并集成）。上游 FFmpeg 链接 Apache-2.0 `libzxdec` **必须**启用 `--enable-version3`。
- **独立规范校验与模糊测试审计**：[`docs/specs/verify_specs.py`](docs/specs/verify_specs.py)（1,282 行，零 `libzxdec` 调用）对 3 种格式的 4 份公开样例（`sample.zxf` 调标准 Zstd、`sample.zxraw` 纯 Python、`sample.zxv3d` B48 与 `sample_b48root.zxv3d` B48root 纯 Python 加三级 CRC-32）执行全量独立像素/体素解码并逐字节校验 SHA-256，配合独立 C99 参考解码器 `reference/zxi_c99`（`ZXI`），6 种公开格式中已有 4 种具备不依赖 `libzxdec` 的独立参考解码校验，`ZXIL` 与 `ZXV1` 由 `libzxdec` SIMD 与纯标量 CTest 双路 SHA-256 断言验证。代码审计、`2.87 亿次` `libzxdec` / `240.8 亿次` C99 模糊测试与样片包说明见 [`docs/FUZZING-AND-AUDIT.md`](docs/FUZZING-AND-AUDIT.md)。
- **桌面套件与宿主生态**：Windows x64 安装包含看图器、播放器（一键无损重封装 `.mov`）、**4 款原生创意宿主插件**（Adobe Photoshop `ZXI.8bi`、DaVinci Resolve `ZXV1.dvcp`、Blender、Cinema 4D）＋ **Windows 资源管理器/QuickLook 集成**，另附 Windows/Linux x86-64 免安装离线导出器（`R_exit`）及 `win_amd64` / `manylinux_2_28_x86_64` Python 轮子。现役 `macos-15` ARM64 CI 已覆盖 `reference/zxi_c99` 与 C++20 `libzxdec`（GitHub `macos-15` 苹果硅环境 `8/8` CTest、安装/`pkg-config` 联动与 `nm` 零符号泄漏门禁全过，真机 ARM64/NEON 吞吐实测待后续补齐）。

## 许可边界、合规声明与历史兼容

| 组件层级 | 适用协议 | 授权范围与必载义务 |
| :--- | :--- | :--- |
| **开源纯解码层**<br>`libzxdec`、C99 参考、6 规范与向量 | **Apache-2.0**<br>（[LICENSE](LICENSE) · [NOTICE](NOTICE)） | 全球个人、开源项目与商业企业永久免费商用与源码编译全 6 公开格式（零编码器、**物理剥离 `ZX-N1-BF16`**，FFmpeg 集成**必须启用 `--enable-version3`**）。 |
| **预编译免费专有软件**<br>桌面套件、4 款宿主插件、系统集成、PyPI 轮子 | **免费专有软件**<br>（[EULA-2026.12-v6](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)） | 向**纯自然人 / 独立自由职业者**（EULA §2.1，2 台直接受控设备内）及**非商业学校、高校与科研机构**（EULA §2.2）提供全 6 格式永久免费读写。 |
| **注册企业/组织生产与商业 SDK**<br>全 6 格式（**含 8 位 `.zxi`**）、`ZX-N1-BF16` | **30 日评估 / 付费书面授权**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 不论规模享 1 次 **30 日单机隔离非生产评估**（多机 PoC 见 `COMMERCIAL.md §4`）。**使用专有编码器/工具正式生产全 6 格式（明确包含 8 位 `.zxi`）及商业 SDK / `ZX-N1-BF16` 须付费书面授权。** |
| **永久免费独立离线导出器（`R_exit`）**<br>Win x64 / Linux x86-64 绿色单文件 | **免费专有软件**<br>（EULA §2.4 · [SUPPORTED-FORMATS.md](docs/SUPPORTED-FORMATS.md)） | 永久免费纯离线导回 PNG、TIFF、OpenEXR、DNG、MOV 或切片（含旧版 `v2.0.x` `.zxf` 归档，免激活、零遥测）。 |

> **必载法务与合规说明：**
> 1. **非临床医疗声明**：`.z3` 及全系 ZX-Codec 软件属通用无损编解码器，**非注册或认证医疗器械，严禁直接用于临床诊断或安全攸关系统**（`EULA §4.3`）。
> 2. **Adobe 视频插件说明**：Adobe Photoshop（`ZXI.8bi`）保持完整支持。Premiere Pro / After Effects / Media Encoder 三款视频插件自 `v2.1.0` 起因 Adobe 开发者条款 §6.17 / §6.12 停止分发，详见 [`docs/ADOBE-VIDEO-PLUGINS-NOTICE.md`](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)。
> 3. **Adobe DNG 规范专利声明边界（零 Adobe DNG SDK 代码）**：`libzxdec` 整棵源码树**不含任何 Adobe DNG SDK 源码或二进制文件**，自有代码全部按 **Apache-2.0** 开源（并仅打包 `NOTICE` 列明的 4 项 MIT/BSD/CC0 纯解码第三方库）。文中「This product includes DNG technology under license by Adobe.」系依据 Adobe 单独公开发布的全球免版税《Digital Negative (DNG) 规范专利许可》所作规范合规署名，仅用于覆盖 `.zxraw` 伴生 DNG 元数据（如线性化表标签）的洁净室解析，不修改 Apache-2.0 条款。企业商用集成 Apache-2.0 `libzxdec` 解码 `.zxraw` 时，**无需另行与 Adobe 签约或支付版税**，只需在分发涉及 DNG 规范兼容功能的产品源码与文档中保留该署名并遵守 Adobe 公开的 DNG 规范专利许可条件（含针对 DNG 读写的防御性撤回条款，且帧象依 Apache-2.0 第 7 条不对第三方专利作担保）。
> 4. **旧版 `v2.0.x` `.zxf` 兼容说明**：Apache-2.0 开源库 `libzxdec` 实现自 `v2.1.0` 起的统一公开 `ZXF2` 解码规范，遇到旧版隔离平面等被排除的 `v2.0.x` 布局时会明确返回 `ZXDEC_ERR_UNSUPPORTED`。所有合法持有的历史 `v2.0.x` `.zxf` 归档均可通过永久免费的独立离线工具 **ZX-Codec Exporter**（Windows/Linux 免激活无联网）及桌面 Viewer 本地逐比特无损导回为完整多通道 **OpenEXR**（或仅面向主灰度/RGB/RGBA 通道的 **32 位浮点 TIFF**，拒绝无法表示的 `UINT` 通道，详见 [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md)）。

---

**发布主体**：帧象（无锡）科技有限公司 / ZhenXiang (Wuxi) Technology Co., Ltd. · This product includes DNG technology under license by Adobe.  
[中文官网](https://zxcodec.com/?lang=zh) · [格式规范](docs/specs/README.md) · [支持格式与 ABI](docs/SUPPORTED-FORMATS.md) · [完整基准](docs/benchmarks.md) · [模糊测试与审计](docs/FUZZING-AND-AUDIT.md) · [Adobe 插件说明](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md) · [商业授权](COMMERCIAL.md) · [专利政策](docs/legal/patent-policy.md) · [样片署名](CREDITS.md) · [business@zxcodec.com](mailto:business@zxcodec.com) · [legal@zxcodec.com](mailto:legal@zxcodec.com)
