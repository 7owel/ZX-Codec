<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/brand/zx-mark-light.svg">
    <img src="assets/v210/brand/zx-mark-dark.svg" alt="ZX-Codec 官方图形标识" width="76" height="76">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong> ·
  <a href="#libzxdec-全-6-格式原生解码实测">实测基准</a> ·
  <a href="#快速上手编译与集成-libzxdec">libzxdec</a> ·
  <a href="#301-gb-工业-3d-ctz3-对比-zarr-3-分片-blosc1">3D CT 评估</a> ·
  <a href="COMMERCIAL.md">商业授权</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">发行版下载</a>
</p>

<p align="center">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=090D16&color=357FFF&cacheSeconds=3600" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=090D16&color=4148E3&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/libzxdec-Apache--2.0-B4FF39?style=flat&logo=apache&logoColor=white&labelColor=090D16&cacheSeconds=3600" alt="libzxdec Apache-2.0" height="20"></a>
  <a href="libzxdec/include/zxdec/zxdec.h"><img src="https://img.shields.io/badge/C%2B%2B20-C11%20ABI%201-4F46E5?style=flat&labelColor=090D16&cacheSeconds=3600" alt="C++20 C11 ABI 1" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/ci-cross-platform.yml?style=flat&logo=githubactions&logoColor=white&label=CI&labelColor=090D16&color=469AFF&cacheSeconds=3600" alt="Cross-Platform CI" height="20"></a>
</p>

**面向全系 6 大逐位无损格式的 Apache-2.0 多核 C++20 开源纯解码库（`libzxdec`），直通 OpenImageIO 与 FFmpeg（`--enable-version3`），覆盖影视 16K HDR、16 位直通透明视频与单文件工业 3D CT。**

ZX-Codec 将开源多核运行时 SIMD 解码库（`libzxdec`）及公开格式规范，与纯原生 Windows 桌面套件、5 款洁净原生宿主插件、Python SDK、完整 3.01 GB 公开 3D CT 体数据样片以及永久免费独立离线导出器组合为完整工具链。其中通过 `libzxdec` 读取全 6 种公开格式永久按 Apache-2.0 开源免费，预编译桌面套件、编码器与插件另按免费专有软件（`EULA-2026.12-v6`）及商业授权分轨提供。全通道保持数学逐位无损，100% 留存完全透明像素（`alpha == 0`）下的隐藏 RGB 数据，避免后期叠加辉光或模糊产生黑边。

- **开源多核读库 `libzxdec`（Apache-2.0）**：内置 AVX2 / AVX-512 / PCLMUL / ARM64 NEON 运行时调度与稳定 C11 ABI + C++20 RAII。16 线程原生解码 16K 浮点 HDRI 达 **17,344 MiB/s**（`88.56 ms`），4K 19 通道浮点 HDR 达 **17,190 MiB/s**（`25.77 ms`，同 16T 快 OpenEXR 3.5.5 HTJ2K256 **7.22x**，计时边界见下表），4K 14 通道浮点达 **15,140 MiB/s**（`19.85 ms`），4K 16 位直通透明视频达 **235.58 fps**（120 帧，`14,908 MiB/s`，30 帧母带达 **202.87 fps**，对照 FFmpeg 9.1 FFV1 16T CLI 为 `18.13 fps`），3.01 GB 3D CT 16 线程扩展达 **14.91x**。
- **纯原生桌面套件与 5 款洁净宿主插件**：提供 Windows 资源管理器原生缩略图、Win32 + D3D11 看图器、支持一键零重编码 `.mov` 换壳的播放器，以及 **Adobe Photoshop（`ZXI.8bi`）、DaVinci Resolve（`ZXV1.dvcp`）、Blender、Cinema 4D、Windows QuickLook** 原生接入。
- **单文件工业 3D CT 引擎（`.z3`）**：将 3.01 GB 工业锂电池 CT 体数据（`1,152 × 1,142 × 1,142 uint16`，Zenodo `17010124`）收拢为 **1 个 `1.912 GB` 单文件**（对比 `Zarr 3 Blosc1` 标准分片 82 文件、细块分片 451 文件或无分片 2,917 文件），热切面达 **2.18 / 30.10 / 32.34 ms**，冠状面冷切提速 **2.61x–2.75x**，`16 × 96³` ROI 热读 **601.3 块/s**，流式编码峰值内存仅 **23.81 MiB**。
- **百亿次模糊测试与零格式锁定**：公开 C99 参考解码器累计 **240.80 亿次**（含 5.168 亿次深解码与 235.63 亿次帧头探测，详见 [docs/c99-fuzz-summary.md](docs/c99-fuzz-summary.md) 与 [fuzz_repro_kit/](fuzz_repro_kit/)）与专有 5 引擎编解码 SIMD 套件 3,671 万次测试均保持 **0 崩溃**，配合开源 `libzxdec` 与 Windows / Linux 双端永久免费离线导出器保障存量档案随时无损导回。

<p align="center">
  <img src="assets/v210/demos/demo1-desktop-all-formats-zh.webp" alt="ZX-Codec v2.1.0 桌面全格式实机演示：Windows 资源管理器原生缩略图、4K 1:1 像素核查、5 层 16 位 P3、10 通道浮点 HDR、47MP RAW、16 位直通透明视频与 3D 工业 CT 三轴切面" width="100%">
</p>

---

## `libzxdec` 全 6 格式原生解码实测

以下数据全部来自 **`v2.1.0` 单遍独占净空实测**，使用独立编译的 `zxdec-bench`（`libzxdec 2.1.0`，`C11 ABI 1`，`simd_caps=0x3f`），运行于 **AMD Ryzen 9 9950X3D（16 核 32 线程，32 GB 内存，Windows 11）** 热页缓存环境，每项取 3 轮中位数并逐轮执行 FIPS 180-4 SHA-256 核验。编码档位名称全局统一为 **极速 (Fast) / 均衡 (Balanced) / 高压缩 (Compact)**。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/libzxdec-6format-throughput-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/libzxdec-6format-throughput-zh-light.svg">
    <img src="assets/v210/libzxdec-6format-throughput-zh-dark.svg" alt="libzxdec 2.1.0 全 6 格式 16T 原生解码吞吐、1T 扩展与 OpenEXR、FFV1、libjxl 对照图" width="100%">
  </picture>
</p>

| 格式与真实测试素材 | 压缩体积（压缩比） | `libzxdec` 1T P50 | `libzxdec` 16T P50（扩展比） | 主要对照与说明（未注明均为 16T） |
| :--- | :--- | ---: | ---: | :--- |
| **ZXF · 16K 3 通道 FP32 HDRI**<br>`1,610.61 MB` 原始（`layout=1` 极速） | **287.49 MB**<br>（`5.60x`） | 812.22 ms<br>`1,891 MiB/s` | **88.56 ms**（`9.17x`）<br>**`17,344 MiB/s`** | 高压缩：`283.53 MB`（`5.68x`），16T `97.89 ms`（`15,690 MiB/s`） |
| **ZXF · 4K 19 通道浮点**<br>`464.49 MB` 原始（`layout=1` 高压缩） | **164.80 MB**<br>（`2.82x`） | 172.68 ms<br>`2,565 MiB/s` | **25.77 ms**（`6.70x`）<br>**`17,190 MiB/s`** | OpenEXR 3.5.5 ZIP*：`80.28 ms`（`246.75 MB`）<br>PIZ*：`117.08 ms`（`242.14 MB`）· HTJ2K256*：`186.01 ms`（**快 7.22x**） |
| **ZXF · 8K 3 通道 FP32 HDRI**<br>`402.65 MB` 原始（`layout=1` 极速） | **66.85 MB**<br>（`6.02x`） | 211.01 ms<br>`1,820 MiB/s` | **22.38 ms**（`9.43x`）<br>**`17,162 MiB/s`** | OpenEXR 3.5.5 ZIP*：`36.44 ms`（`86.68 MB`）· PIZ*：`54.15 ms`（`69.76 MB`）<br>高压缩：`64.22 MB`（`6.27x`），16T `23.49 ms`（`16,349 MiB/s`） |
| **ZXF · 4K 14 通道 *The Lone Monk***<br>`315.19 MB` 原始（`layout=1` 高压缩） | **160.21 MB**<br>（`1.97x`） | 135.36 ms<br>`2,221 MiB/s` | **19.85 ms**（`6.82x`）<br>**`15,140 MiB/s`** | 统一单流（0 孤立单字节 Zstd 块），极速档 `166.80 MB` / `21.66 ms` |
| **ZXV1 · 4K 16 位直通透明 120 帧**<br>`7,962.62 MB` 原始（`gbrap16le`） | **1,054.51 MB**<br>（`7.55x`） | 4,092.72 ms<br>`29.32 fps` | **509.38 ms**（`8.03x`）<br>**`235.58 fps`** · `14,908 MiB/s` | 100% 留存 5.266 亿透明区隐藏 RGB，16T 编码 `1,450.0 ms`（`82.76 fps`） |
| **ZXV1 · 4K 16 位透明 30 帧对照**<br>`1,990.66 MB` 原始（`gbrap16le`） | **261.74 MB**<br>（`7.61x`） | 1,032.68 ms<br>`29.05 fps` | **147.88 ms**（`6.98x`）<br>**`202.87 fps`** · `12,838 MiB/s` | FFmpeg 9.1 FFV1 v3 CLI*：`1,654.50 ms`（`18.13 fps`，`228.62 MB`，体积小 12.7%） |
| **ZXIL · 4K 5 层 16 位 P3**<br>`331.78 MB` 原始（公开白名单） | **36.09 MB**<br>（`9.19x`） | 194.13 ms<br>`1,630 MiB/s` | **35.19 ms**（`5.52x`）<br>**`8,993 MiB/s`** | `512×512` ROI：Layer 0 `1.53 ms`（16T），稀疏 Layer 2 `0.062 ms`（1T） |
| **ZXRAW · 61MP / 47MP Bayer**<br>适马 fp L / 徕卡 SL2（极速） | **72.17 / 66.88 MB**<br>（`1.68x / 1.42x`） | 78.32 / 69.30 ms<br>`1,473 / 1,306` | **15.68 / 13.21 ms**<br>**`7,358 / 6,851 MiB/s`** | 高压缩：`60.37 / 52.09 MB`（`2.00x / 1.82x`），16T `92.51 / 78.35 ms`（扩展 `12.02x / 11.84x`） |
| **ZXV3D · 3.005 GB 原始体素 CT**<br>`1,152×1,142×1,142`（B64 / B48） | **1.894 / 1.912 GB**<br>（`1.59x / 1.57x`） | 11.66 / 11.62 s<br>`246 / 247` | **781.8 / 797.5 ms**<br>**`3,665 / 3,593 MiB/s`** | 3.005 GB 原始体素（3.01 GB TIFF 栈）16 线程扩展达 **14.91x / 14.57x** |
| **ZXI · 10K 8 位星云图**<br>`173.73 MB` 原始（极速） | **50.02 MB**<br>（`3.47x`） | 387.21 ms<br>`428 MiB/s` | **86.98 ms**（`4.45x`）<br>**`1,905 MiB/s`** | `libjxl` e1 内存：`110.05 ms`（`1,505 MiB/s`，`58.05 MB`）· e7：`461.32 ms`（`41.31 MB`）<br>16T 极速编码 `84.75 ms` · `R_ref` 1T：`1,486.45 ms` |
| **ZXI · 47MP 16 位静图**<br>`282.63 MB` 原始（极速） | **199.42 MB**<br>（`1.42x`） | 495.69 ms*<br>`544 MiB/s` | **272.74 ms**（`1.82x`）<br>**`988 MiB/s`** | `R_ref` C99 标量 1T：`317.92 ms`（`848 MiB/s`）<br>高压缩 16T：`286.30 ms`（`186.93 MB`，扩展 `5.13x`） |

**测试口径与边界披露：**
- **计时边界差异**：`libzxdec`（`zxdec-bench`）打开一次句柄并复用输出缓冲（测核心解码）。`*`OpenEXR 3.5.5（Python 绑定）每轮包含重开文件与新建 NumPy 数组分配。`*`FFmpeg 9.1 FFV1 包含 CLI 进程启动与 MKV 解复用并输出至 `-f null -`（无损 SHA-256 已另行通过全量 rawvideo 解码单次核验）。`libjxl` 表中为内存解码（`imagecodecs`，含新缓冲分配），`djxl` CLI 落盘 PPM 在 16T 下为 `271.18 ms`（e1）与 `590.36 ms`（e7）。
- **单线程慢项披露**：47MP 16 位 RGB 极速档（`Leica_SL2_47MP_RGB16`）下，`libzxdec` 1T（`495.69 ms`）慢于 `R_ref` C99 标量 1T（`317.92 ms`，`0.64x`），16T（`272.74 ms`）较 `R_ref` 1T 快 `1.17x`。
- **完整历史场景**：四档物理硬盘冷盘矩阵（PCIe 5.0 NVMe 至 7200 RPM 机械盘）、云端 NVIDIA A100 PyTorch 数据加载及 19 份多品牌 DNG 实测详载于 [docs/benchmarks.md](docs/benchmarks.md)。

---

## 快速上手：编译与集成 `libzxdec`

`libzxdec` 是独立的 Apache-2.0 C++20 多核纯解码库，覆盖全部 6 种公开格式：`.zxi`、`.zxil`、`.zxf`（`HALF` / `FLOAT` / `UINT`）、`.zxraw`、`.zxv1` 与 `.z3`（`kind 1..4`），提供锁定 C11 ABI（`zxdec/zxdec.h`）与零开销 C++20 RAII 头文件封装（`zxdec/zxdec.hpp`）。

```bash
# 独立编译 libzxdec 并运行 CTest（C11 ABI、全 6 格式、标量回退、OIIO 与 FFmpeg 契约测试）
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 运行随附基准工具并逐轮校验 SHA-256
./build/zxdec-bench --threads 16 --iters 5 --verify-sha256 --dir libzxdec/tests/fixtures
```

### 极简 C11 ABI 调用（`zxdec/zxdec.h`）

```c
#include "zxdec/zxdec.h"

zxdec_reader *reader = NULL;
zxdec_info info = {0};
if (zxdec_open_file(path, &reader) == ZXDEC_OK && zxdec_get_info(reader, &info) == ZXDEC_OK) {
    size_t bpp = (info.sample_type == ZXDEC_SAMPLE_U16) ? 2u : 1u;
    size_t row_stride = (size_t)info.width * info.channels * bpp;
    void *pixels = malloc(row_stride * info.height);
    if (pixels) {
        zxdec_read_image(reader, NULL, pixels, row_stride * info.height, row_stride, 4u);
        free(pixels);
    }
    zxdec_close(reader);
}
```

<details>
<summary>展开完整带溢出防线与错误处理的生产级 C11 示例（U8 / U16 <code>.zxi</code>）</summary>

```c
#include "zxdec/zxdec.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    zxdec_reader *reader = NULL;
    if (zxdec_open_file(argv[1], &reader) != ZXDEC_OK) {
        fprintf(stderr, "open failed: %s\n", zxdec_last_error());
        return 1;
    }

    zxdec_info info = {0};
    if (zxdec_get_info(reader, &info) != ZXDEC_OK) {
        fprintf(stderr, "get_info failed: %s\n", zxdec_last_error());
        zxdec_close(reader);
        return 1;
    }
    if (info.format != ZXDEC_FORMAT_ZXI ||
        (info.sample_type != ZXDEC_SAMPLE_U8 && info.sample_type != ZXDEC_SAMPLE_U16)) {
        fprintf(stderr, "expected U8 or U16 .zxi input\n");
        zxdec_close(reader);
        return 1;
    }

    size_t sample_bytes = (info.sample_type == ZXDEC_SAMPLE_U16) ? 2u : 1u;
    if (info.width == 0 || info.height == 0 || info.channels == 0 ||
        (size_t)info.width > SIZE_MAX / info.channels / sample_bytes) {
        zxdec_close(reader);
        return 1;
    }
    size_t row_stride = (size_t)info.width * info.channels * sample_bytes;
    if ((size_t)info.height > SIZE_MAX / row_stride) {
        zxdec_close(reader);
        return 1;
    }
    size_t dst_bytes = row_stride * info.height;
    void *pixels = malloc(dst_bytes);
    if (!pixels) {
        zxdec_close(reader);
        return 1;
    }

    zxdec_status st = zxdec_read_image(reader, NULL, pixels, dst_bytes, row_stride, 4u);
    if (st != ZXDEC_OK) fprintf(stderr, "decode failed: %s\n", zxdec_last_error());

    free(pixels);
    zxdec_close(reader);
    return st == ZXDEC_OK ? 0 : 1;
}
```

</details>

- **OpenImageIO（`ImageInput`）**：参考适配器位于 `libzxdec/examples/oiio_contract_adapter.cpp`，原生映射 `.zxi`、`.zxil` 多子图与金字塔、`.zxf` 多通道 FP16/FP32/UINT32 以及 `.zxraw` 全幅传感器解码。
- **FFmpeg（`AVCodec` / `AVFormat`）**：参考适配器位于 `libzxdec/examples/ffmpeg_contract_adapter.cpp`，支持无状态包解码、容器随机寻帧、多核批量解码、母带时码与 PCM 音频读取。**许可兼容性提示**：Apache-2.0 与 FFmpeg 默认 `LGPL-2.1` / `GPL-2` 不兼容，上游 FFmpeg 链接 `libzxdec` 时**必须**启用 `--enable-version3`（切换至 `LGPL-3.0` 或 `GPL-3.0`）。
- **ZXRAW 相机 DNG 线性化支持**：`libzxdec` 支持解码 `.zxraw` Bayer 传感器帧及 DNG 线性化表元数据。This product includes DNG technology under license by Adobe.

---

## 3.01 GB 工业 3D CT：`.z3` 对比 `Zarr 3 分片 (Blosc1)`

在同机 16 线程（`v2.1.0` 独占净空实测，Ryzen 9 9950X3D，Windows 11 热页缓存，3 轮 P50，逐轮 FIPS SHA-256 核验）下，使用完整工业锂电池 CT 数据（`Li_Fe_S2`，1,152 份源 TIFF 栈 `3.01 GB`，原始体素 `3.005 GB` / `3,004.79 MB`，`1,152 × 1,142 × 1,142 uint16`），将单文件 `.z3`（`B48`、`B64`）与 5 组 `Zarr 3.4.2` 分片/无分片配置正面对照。实测环境中 Zarr 3 底层压缩后端为 **`numcodecs.blosc 1.21.7.dev`（Blosc1 C 库，未安装亦不宣称 Blosc2）**。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/ct3d-z3-vs-zarr3-blosc1-zh-light.svg">
    <img src="assets/v210/ct3d-z3-vs-zarr3-blosc1-zh-dark.svg" alt="3.01 GB 工业 3D CT 单文件 .z3 对比 Zarr 3 Sharding Blosc1 文件数、体积、三轴切面、ROI 与全卷读写对比图" width="100%">
  </picture>
</p>

| 格式配置（16T · 原始 `3,004.79 MB`） | 文件数 | 体积（压缩比） | 端到端写 | 全卷读<br>（重开 / 热句柄） | 冷句柄切面<br>XY / XZ / YZ (ms) | 热 `16×96³` ROI |
| :--- | ---: | :--- | ---: | ---: | :--- | ---: |
| **ZXV3D B48（`.z3`）** | **1** | **1.912 GB**（`1.57x`） | **1,683.0 ms** | 1,097.2 / **796.6 ms** | **4.0 / 36.7 / 41.9** | **26.6 ms**（**601.3 块/s**） |
| **ZXV3D B64（`.z3`）** | **1** | **1.894 GB**（`1.59x`） | **1,738.8 ms** | 1,084.3 / **783.1 ms** | **3.3 / 48.3 / 52.4** | **28.3 ms**（**565.9 块/s**） |
| Zarr 3 分片 Blosc1 Zstd3 Shuffle | 82 | 2.049 GB（`1.47x`） | 3,122.0 ms | 1,606.4 / 1,406.7 ms | 26.8 / 101.0 / 95.8 | 74.7 ms（214.3 块/s） |
| Zarr 3 分片 Blosc1 Zstd3 Bitshuf | 82 | 2.047 GB（`1.47x`） | 2,865.8 ms | 1,578.9 / 1,415.5 ms | 25.7 / 96.0 / 89.9 | 76.5 ms（209.2 块/s） |
| Zarr 3 分片 Blosc1 LZ4 Shuffle | 82 | 2.539 GB（`1.18x`） | 2,366.9 ms* | 1,583.4 / 1,400.1 ms | 26.9 / 96.7 / 90.1 | 74.2 ms（215.5 块/s） |
| Zarr 3 细块分片 Blosc1 Zstd3 | 451 | 2.046 GB（`1.47x`） | 6,599.8 ms | 3,689.4 / 3,530.0 ms | 48.1 / 178.5 / 175.7 | 109.2 ms（146.6 块/s） |
| Zarr 3 无分片 Blosc1 Zstd3 | 2,917 | 2.049 GB（`1.47x`） | 3,163.0 ms | **1,060.5** / 937.8 ms | 28.1 / 97.0 / 112.8 | 57.2 ms（279.8 块/s） |

- **取舍与边界并列披露**：热句柄正交切面中，ZX B48 达 **2.18 / 30.10 / 32.34 ms**（对照 Zarr 3 分片 Bitshuffle `24.72 / 95.83 / 86.50 ms`）。2,917 文件无分片 Zarr 全卷重开分配读（`1,060.5 ms`）略快于 ZX 重开读（`1,084.3 / 1,097.2 ms`），热句柄全卷读仍由 ZX 领先（`783.1 / 796.6 ms` 对 `937.8 ms`），且 ZX 在全部正交切面与三维 ROI 项上全面领先。`*`Zarr 3 分片 LZ4 仅内存写（`1,620.4 ms`，不含读取磁盘原始体数据）略快于 ZX 端到端写（`1,683.0 ms`），但体积大 **32.8%**（`2.539 GB` 对 `1.912 GB`）且端到端写更慢（`2,366.9 ms`）。
- **低内存与适用声明**：ZX 流式编码峰值工作集仅 **23.81–27.22 MiB**。`.z3` 为面向工业 CT 与科研三维体数据的通用底层无损存储引擎，不作临床医疗诊断用途。

### 本地直测公开 3D CT 样片（`libzxdec` + `ZX-Codec-Battery-CT-Full.z3`）

可从 [Releases](https://github.com/7owel/ZX-Codec/releases/latest) 直接下载完整 `1.912 GB` 公开锂电池 CT 体数据样片 `ZX-Codec-Battery-CT-Full.z3`（Zenodo `17010124`），在 ZX-Codec 看图器中交互浏览三轴切面，或直接调用开源 `zxdec-bench` 在本机实测多核全卷逐位无损解码（完整 Zarr 3 Blosc1 基准方法与对照细节见 [docs/benchmarks.md](docs/benchmarks.md)）：

```bash
# 使用开源 zxdec-bench 在 16 线程下直测公开 3.005 GB 锂电池 CT 样片全卷解码与 SHA-256 校验
./build/zxdec-bench --threads 16 --iters 3 --verify-sha256 /path/to/ZX-Codec-Battery-CT-Full.z3
```

---

## 桌面套件、5 款原生宿主插件、Python SDK 与永久离线导出器

[GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 与 [PyPI](https://pypi.org/project/zx-codec/) 提供预编译免费专有软件安装包与轮子，面向创作工作站与 Python 数据管线开箱即用。

<p align="center">
  <img src="assets/v210/demos/demo2-5hosts-studio-zh.webp" alt="ZX-Codec v2.1.0 5 大洁净原生创作宿主生态、Adobe Photoshop 原生 ZXIL 无损保存弹窗与 16 位透明视频和 10 通道浮点 HDR 双联实机演示" width="100%">
</p>

| 组件模块 | 支持功能与文件格式 | 平台 |
| :--- | :--- | :---: |
| **Windows 资源管理器外壳** | 资源管理器缩略图、色深属性页与右键菜单集成 | Windows x64 |
| **Windows QuickLook 插件** | 空格快速预览静图、多通道浮点 HDR 与相机 RAW 母带 | Windows x64 |
| **ZX-Codec 看图器** | 高分辨静图、16 位 P3 多图层、多通道浮点 HDR、47MP RAW（未压缩原 DNG 一键逐字节导回）、3D CT 三轴浏览 | Windows x64 |
| **ZX-Codec 播放器** | 标准与 16 位直通透明视频、棋盘格预览、顶栏一键无损重封装 `.mov` 导入达芬奇 | Windows x64 |
| **Adobe Photoshop（`ZXI.8bi`）** | 原生读写 `.zxi`、多图层 `.zxil` 与 32 位浮点 `.zxf`，保留 16 位广色域（2023+） | Windows x64 |
| **DaVinci Resolve（`ZXV1.dvcp`）** | 原生 OFX IO 视频读写插件与无损 `.mov` 换壳，支持 16 位直通透明无损母带（v18+） | Windows x64 |
| **Blender（4.2–5.x）与 Cinema 4D（2025/2026）** | 多通道 32 位浮点 `.zxf`（C4D 同时支持 `.zxi`）贴图与渲染输出 | Windows x64 |
| **永久免费独立离线导出器** | Windows（下载压缩包 `2.36 MiB`，解压程序 `4.56 MiB`）与 Linux（下载压缩包 `2.37 MiB`，解压程序 `4.96 MiB`）免安装工具，三语界面 + `--cli` 全 6 格式导回与 SHA-256 清单 | Win x64 / Linux x86-64 |

> **关于自 `v2.1.0` 起移除 Adobe 视频宿主插件的说明**
>
> 自 `v2.1.0` 版本起，ZX-Codec 公开安装包与发行包不再包含面向 **Adobe Premiere Pro、After Effects 及 Media Encoder** 的原生插件（原 `ZXMediaCore.prm`、`ZXMediaCoreExport.prm` 与 `ZX_AEIO.aex`）。
>
> 作出这一调整完全出于对第三方 SDK 许可协议边界的严格尊重与公司自身知识产权合规管理。上述视频宿主开发工具包适用 **Adobe Developer Terms of Use（2024 年 6 月 18 日更新版）**，该条款第 6.17 条（Regional Service Limitations）规定，未经 Adobe 特别授权，不得在包括中国大陆在内的受限地区使用相关开发工具，亦不得向受限地区用户提供对应开发者软件。同时，该条款第 6.12 条（Non-Blocking of Adobe Development）包含覆盖整个开发者软件的宽泛知识产权不主张约定，且该约定在协议终止后仍持续有效。为避免触碰第三方区域许可限制并审慎保护帧象自主核心编解码知识产权，我们决定自 `v2.1.0` 起停止分发上述 3 款 Adobe 视频插件。
>
> **完整保留的原生宿主与替代工作流**：
> - **Adobe Photoshop 原生插件（`ZXI.8bi`）完整保留**：Adobe Photoshop SDK 适用其独立的《Adobe Photoshop SDK License Agreement》，不含上述中国大陆地域限制条款，且其专利不主张范围仅限于该 SDK 本身及其修改。
> - **其余原生创作宿主与工具链完整保留**：**DaVinci Resolve** 原生视频读写插件（`ZXV1.dvcp`）、**Blender** 插件、**Cinema 4D** 插件、独立 **ZX-Codec 播放器与看图器**、开源纯解码库 **`libzxdec`**（Apache-2.0）以及免费独立离线导出工具 **ZX-Codec Exporter**（支持一键无损导出或重封装标准 `.mov`、PNG / TIFF 序列与 OpenEXR，无缝衔接各类后期软件）均保持完整支持。

### Python SDK 快速上手与本机一键复现校验

```bash
pip install zx-codec
```

```python
import numpy as np
import zxcodec as zx

# 构造完全透明像素（alpha == 0）下携带有效 RGB 的 16 位 RGBA 数据
pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
zx.write_zxi("straight_alpha_check.zxi", pixels, alpha="straight")
restored = zx.read("straight_alpha_check.zxi")
np.testing.assert_array_equal(restored, pixels, strict=True)
```

**本机一键复现校验（无需下载大样片）：** 安装 `pip install zx-codec numpy` 后运行 [`python samples/benchmark_quick.py`](samples/benchmark_quick.py)，即可在本机直接实测压缩体积、编解码耗时、纯随机噪声防膨胀、`alpha == 0` 隐藏 RGB 保留，以及可选 `--c99-bin` 跨实现逐位一致校验。

*外部生态说明：`ComfyUI-ZX-Codec` 节点扩展与 `zx-mcp` 本地只读检查脚本已拆离至独立生态仓库维护，不再混入核心编解码仓库。*

---

## 架构与双许可边界

ZX-Codec 将开源读库（`Apache-2.0`）与预编译免费专有软件及商业企业 SDK（`EULA-2026.12-v6` 与 `COMMERCIAL.md`）按源码与许可清晰分层。专有编码器、私有高压缩模块以及面向 AI 推理的 16 位低精度浮点解码模块（`ZX-N1-BF16`）均独立于 `libzxdec` 开源代码之外。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v210/v210-open-decoder-architecture-zh-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v210/v210-open-decoder-architecture-zh-light.svg">
    <img src="assets/v210/v210-open-decoder-architecture-zh-dark.svg" alt="ZX-Codec v2.1.0 开源读库 libzxdec 与专有写端商业许可物理分层架构图" width="100%">
  </picture>
</p>

| 组件层级 | 适用协议 | 授权范围与商业口径 |
| :--- | :--- | :--- |
| **开源纯解码层**<br>`libzxdec`、`reference/zxi_c99`、规范、测试向量 | **Apache-2.0**<br>（[LICENSE](LICENSE) · [NOTICE](NOTICE)） | 全球个人、开源项目与商业公司永久免费商用与源码编译全 6 公开格式（FFmpeg 集成须启用 `--enable-version3`）。物理剥离 `ZX-N1-BF16`。 |
| **预编译免费专有软件**<br>桌面套件、5 款原生宿主插件、Python 轮子 | **免费专有软件**<br>（[EULA-2026.12-v6](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)） | 仅向**纯自然人 / 独立自由职业者**（一般非受托使用限本人直接控制的不超过 2 台设备，委托商单交成品须符合 EULA 第 2.1 条独立创作交付条款并在自有且直接控制的设备上执行，不含纯代转码或付费数据处理）及**依法设立的学校、高校与非营利科研机构**（非商业教学与学术研究）提供免费生产使用。 |
| **注册商业公司、个体工商户及其他组织**<br>（不论人数、营收与规模） | **30 日评估 / 书面授权**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 每个关联集团或单一主体每个大版本享 1 次 **30 个自然日** 单机隔离非生产技术评估（评估产出禁入生产）。**使用预编译专有写端或工具正式生产全 6 格式**（明确包含 8 位无损 `.zxi`）一律须书面商业授权，小微企业可洽谈轻量商业授权档（通过 Apache-2.0 `libzxdec` 纯解码永久免费）。 |
| **永久免费独立离线导出器（`R_exit`）**<br>Windows x64 与 Linux x86-64 绿色单文件 | **免费专有软件**<br>（EULA 第 2.4 条） | 永久免费用于合法归档的纯离线无损导回（PNG / TIFF / OpenEXR / DNG / MOV / 序列），免装主程序、免联网、免激活。 |
| **商业企业 SDK**<br>多核 C/C++ 编码 SDK、高密度私有模块、`ZX-N1-BF16` | **付费书面商业协议**<br>（[COMMERCIAL.md](COMMERCIAL.md)） | 离线 `.zxlic` 商业授权、OEM 软硬预装、工业产线与多用户集群管线、企业支持，联络 [business@zxcodec.com](mailto:business@zxcodec.com)。 |

完整法务文本请参阅 [COMMERCIAL.md](COMMERCIAL.md)、[docs/legal/patent-policy.md](docs/legal/patent-policy.md) 与 [docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)。

> **历史 `.zxf` 档案兼容与离线导出说明**：开源纯解码库 `libzxdec`（Apache-2.0）遵循 `v2.1.0` 起公开记录的统一单流解码规范，面向 `v2.1.0` 及后续版本生成的 `.zxf` 浮点 HDR 文件与兼容单流格式提供完整无损解码支持。针对 `v2.0.x` 早期版本生成的采用旧版编码布局的 `.zxf` 文件，`libzxdec` 会明确返回不支持状态码（`ZXDEC_ERR_UNSUPPORTED`）。您合法持有的全部 `v2.0.x` 历史 `.zxf` 档案，仍可随时通过免费独立离线导出工具 **ZX-Codec Exporter**（Windows / Linux 免安装运行，零网络访问）或桌面端看图器进行本地离线、逐位无损读取并导出为标准 OpenEXR 或 32 位浮点 TIFF 文件。

---

## 仓库结构、代码审计指标与可选母带样片包

```text
ZX-Codec/
├── LICENSE             # Apache License 2.0 正本（libzxdec、C99 参考与规范）
├── NOTICE              # 第三方与组件署名声明
├── COMMERCIAL.md       # 商业授权、30 日评估与企业 SDK 说明
├── CMakeLists.txt      # 根目录统一构建入口（libzxdec + reference/zxi_c99）
├── libzxdec/           # 独立 Apache-2.0 全 6 格式纯解码库 + OIIO/FFmpeg 示例
├── reference/zxi_c99/  # 极简 C99 标量参考解码器与一致性测试向量
├── samples/            # benchmark_quick.py 与本地校验脚本
├── fuzz_repro_kit/     # 4 个 C99 模糊测试入口 + 2 个辅助工具（回放/种子）+ 892 份语料
└── docs/               # specs/、benchmarks.md、legal/patent-policy.md、licenses/
```

- **独立纯解码代码审计指标**：`libzxdec/` 独立代码树共 `197` 文件 / `3.70 MB`（其中第一方自有 `152` 文件、`21,995` 行），锁定 `44` 个 C11 ABI 导出符号，零 `ZSTD_compress*` 与 `LZ4_compress*` 编码符号，零 PE TLS，零网络导入。
- **高强度安全验证**：公开 C99 参考解码器累计 **240.80 亿次**（含 `5.168 亿次` 深解码 + `235.63 亿次` 帧头探测，详见 [docs/c99-fuzz-summary.md](docs/c99-fuzz-summary.md) 与 [fuzz_repro_kit/README.md](fuzz_repro_kit/README.md)）与专有 5 引擎 SIMD 模糊测试 **3,671 万次** + `3,120 / 3,120` 畸形语料回归均保持 **0 崩溃**。
- **可选全画幅母带样片包（[GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest)）**：
  - `ZX-Codec-4K-Pro-Samples.zip`（`1.43 GB`）：内含 8 份专业母带，覆盖 10K 船底座星云、1.2 亿像素东京湾卫星、`v2.1.0` 洁净白名单 5 层 16 位 P3（`03_Carina_5_Layers_P3.zxil`，经 `libzxdec` 24/24 页实测通过）、14 通道 *The Lone Monk* 浮点 HDR、47MP 徕卡 SL2 RAW、4K 10 位 *Cave Lion*、16 位直通透明 `.mov` 与匿名胸部 CT。*（样片包注记：公开包内成员 `04_The_Lone_Monk_14ch.zxf` 采用无锚单流为 `162.99 MB`，对照上表默认含锚基准为 `160.21 MB`，逐位解码完全一致。`03_Carina_5_Layers_P3.zxil` 实发文件总计 `76.08 MB`，由 5 图层净载荷 `36.08 MB`、全分辨率 16 位混合合成预览页及其 4 级金字塔 `39.99 MB` 与容器元数据构成，上表 `36.09 MB` 为不含合成预览页的独立基准文件体积。）*
  - `ZX-Codec-Battery-CT-Full.z3`（`1.78 GiB / 1.912 GB`）：完整 `1,152 × 1,142 × 1,142` 16 位工业锂电池 CT 体数据（Zenodo `17010124`，CC BY 4.0），供看图器与 `libzxdec` 直接实测。

---

## 相关项目与公开数据源

**编解码与行业标准**：[OpenImageIO](https://github.com/AcademySoftwareFoundation/OpenImageIO) · [FFmpeg / FFV1](https://ffmpeg.org/) · [OpenEXR](https://openexr.com/) · [JPEG XL (`libjxl`)](https://github.com/libjxl/libjxl) · [Zarr](https://zarr.dev/) · [Blosc / numcodecs](https://www.blosc.org/) · [Zstandard](https://github.com/facebook/zstd) · [LZ4](https://github.com/lz4/lz4) · [Adobe DNG](https://helpx.adobe.com/camera-raw/digital-negative.html) · [CharLS](https://github.com/team-charls/charls) · [OpenJPH](https://github.com/aous72/OpenJPH) · [LibTIFF](https://libtiff.gitlab.io/libtiff/)

**公开样片与基准数据源**：[NASA / ESA Webb (`weic2205a`, CC BY 4.0)](https://esawebb.org/images/weic2205a/) · [Poly Haven HDRI (CC0)](https://polyhaven.com/) · [Blender 开源样片与短片 (CC BY 4.0)](https://www.blender.org/download/demo-files/) · [Copernicus Sentinel-2](https://dataspace.copernicus.eu/) · [raw.pixls.us (CC0)](https://raw.pixls.us/) · [TCIA](https://www.cancerimagingarchive.net/) 与 [NIH/NCI IDC](https://portal.imaging.datacommons.cancer.gov/) · [Battery Imaging Library / Zenodo `17010124` (CC BY 4.0)](https://doi.org/10.5281/zenodo.17010124)

---

**发布主体**：帧象（无锡）科技有限公司 / ZhenXiang (Wuxi) Technology Co., Ltd.  
This product includes DNG technology under license by Adobe.  
[格式规范](docs/specs/) · [完整基准与方法论](docs/benchmarks.md) · [商业授权说明](COMMERCIAL.md) · [专利许可政策](docs/legal/patent-policy.md) · [样片来源署名](CREDITS.md) · 商业与 OEM 合作：[business@zxcodec.com](mailto:business@zxcodec.com) · 法务：[legal@zxcodec.com](mailto:legal@zxcodec.com)
