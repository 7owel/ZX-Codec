<div align="center">
  <img src="assets/zx-codec-mark.svg" alt="ZX-Codec" width="80" />
  <h1>ZX-Codec 1.0</h1>
  <p>面向 PyTorch 多模态/具身机器人训练与高分辨率后期工作流的全帧内图像与视频引擎（无损静态/HDR/RAW/16-bit Alpha 及近无损调色档）。</p>
  <p>
    <a href="README.md"><strong>English</strong></a> ·
    <a href="#quick-install"><strong>快速安装</strong></a> ·
    <a href="#overview">实测概览</a> ·
    <a href="#python">Python 与训练读取</a> ·
    <a href="#creator">创作软件与桌面工具</a> ·
    <a href="#downloads">分包下载</a> ·
    <a href="https://7owel.github.io/ZX-Codec/demo/">在线演示（ZX Studio 2.4）</a> ·
    <a href="docs/TECHNICAL_REPORT.zh-CN.md">技术白皮书</a> ·
    <a href="docs/BENCHMARKS.zh-CN.md">完整实测表</a>
  </p>
  <p>
    <a href="https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1"><img src="https://img.shields.io/badge/正式版-v1.0.1-2EA043?style=flat&logo=github&logoColor=white&labelColor=334155" alt="GitHub Release v1.0.1" /></a>
    <a href="https://pypi.org/project/zx-codec/1.0.1/"><img src="https://img.shields.io/badge/PyPI-zx--codec_1.0.1-006DAD?style=flat&logo=pypi&logoColor=white&labelColor=334155" alt="PyPI zx-codec 1.0.1" /></a>
    <a href="#python"><img src="https://img.shields.io/badge/支持平台-Win_%7C_Linux_x64_%7C_ARM64_%7C_macOS-0284C7?style=flat&logo=python&logoColor=white&labelColor=334155" alt="4-Platform Wheels (x86-64 + ARM64)" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/规范与参考码-Apache_2.0-D97706?style=flat&logo=apache&logoColor=white&labelColor=334155" alt="Apache-2.0" /></a>
    <a href="https://7owel.github.io/ZX-Codec/demo/"><img src="https://img.shields.io/badge/WebAssembly-ZX_Studio_2.4-654FF0?style=flat&logo=webassembly&logoColor=white&labelColor=334155" alt="ZX Studio 2.4" /></a>
  </p>
</div>

> **适用定位与第三方插件说明**：ZX-Codec 提供面向本地工作站与 GPU 训练集群的**无损图像、多通道浮点 HDR、相机 RAW 与 16 位直通透明工作格式**（`ZXI`、`ZXIL`、`ZXF2`、`ZX-RAW`、`ZXV1` 无损/Straight16），同时配套近无损全帧内调色档（`Grade444`）与桌面选片用的有损 `ZX-Photo`，不用于替代网页端有损分发的 JPG、WebP 或 AVIF。仓库提供的 Photoshop、After Effects、Premiere Pro、Media Encoder、Lightroom Classic、DaVinci Resolve、Blender、Cinema 4D 与 ComfyUI 插件均基于公开 SDK 或 OpenImageIO 独立开发，属于**非官方第三方社区插件**，与各软件厂商无官方授权或隶属关系。

---

<a id="quick-install"></a>

## 快速安装（`v1.0.1`）

**方式 A · 复制这段话发给 Claude Code、Cursor、Codex、Antigravity 等本地 AI Agent（推荐新手，自动识别电脑上的创作软件并装好）：**

```text
请在这台 Windows x64 电脑上安装 ZX-Codec v1.0.1。打开 https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1 并下载 https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip 和 https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt，核对 ZIP 的同名 SHA-256 条目后再解压。先运行 Install-ZX-All.cmd -Plan 识别兼容的 Photoshop、Premiere Pro、After Effects、Lightroom Classic、Cinema 4D、达芬奇、Blender、QuickLook 和 Python。宿主还开着时先请我退出。再运行 Install-ZX-All.cmd -WithShowcase -ChooseDefaults，安装适用的组件，关联 ZX 看图和播放器并下载经过校验的样件。告诉我哪些装好了，样件存在哪里。Windows 权限、已有默认应用的改动和 QuickLook 最后一步由我确认。
```

**方式 B · Python / PyTorch 用户一行安装预编译轮子（四平台/架构组合：Windows x64 / Linux x86-64 / Linux ARM64 / macOS Apple Silicon）：**

```sh
pip install zx-codec==1.0.1
```

**方式 C · Windows 总安装包或 PowerShell 命令安装：**
下载 [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip)（对照 [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt) 校验后解压双击 **`Install-ZX-All.cmd`**；包内含范围保态升级 `Update-ZX.cmd` 与哈希保护卸载 `Uninstall-ZX-All.cmd`），或先关闭待更新的创作软件后在 PowerShell 运行（结束时自动清理本次创建的临时目录）：

```powershell
$ErrorActionPreference='Stop'; $zxBase='https://github.com/7owel/ZX-Codec/releases/download/v1.0.1'; $zxName='zx-install-all-windows-x64.zip'; $zxWork=Join-Path ([IO.Path]::GetTempPath()) ('zx-v1.0.1-'+[guid]::NewGuid().ToString('N')); New-Item -ItemType Directory -Path $zxWork | Out-Null; try { $zxManifest=Join-Path $zxWork 'SHA256SUMS.txt'; $zxZip=Join-Path $zxWork $zxName; Invoke-WebRequest -UseBasicParsing "$zxBase/SHA256SUMS.txt" -OutFile $zxManifest; Invoke-WebRequest -UseBasicParsing "$zxBase/$zxName" -OutFile $zxZip; $zxPattern='^([0-9A-Fa-f]{64})\s+\*?'+[regex]::Escape($zxName)+'$'; $zxLines=@(Get-Content -LiteralPath $zxManifest | Where-Object { $_ -match $zxPattern }); if ($zxLines.Count -ne 1 -or (Get-FileHash -LiteralPath $zxZip -Algorithm SHA256).Hash -ine ($zxLines[0] -split '\s+',2)[0]) { throw 'Setup ZIP checksum verification failed.' }; $zxSetup=Join-Path $zxWork 'setup'; Expand-Archive -LiteralPath $zxZip -DestinationPath $zxSetup; & (Join-Path $zxSetup 'Install-ZX-All.cmd') -WithShowcase; if ($LASTEXITCODE -ne 0) { throw 'Setup reported an incomplete step.' } } finally { if (Test-Path -LiteralPath $zxWork) { Remove-Item -LiteralPath $zxWork -Recurse -Force -ErrorAction SilentlyContinue } }
```

---

<a id="overview"></a>

## 实测概览

四平台/架构组合的封存原生库（`pip install zx-codec==1.0.1`）已在发布前私有云主机验收中于 **Apple M2 Pro、Arm Neoverse-N2、AMD EPYC 7763、Intel Xeon Platinum 8573C** 通过多进程解码与 x64 基线指令回退验证（正式 Release 另由公仓 `.github/workflows/verify-wheels.yml` 自动复验）；表中训练对照项的逐步损失（Loss）完全一致，每行均标明实际测得的构建版本与前提条件。

| 测试场景、硬件与实测构建 | ZX-Codec | 对照基线 | 实测对比 |
| :--- | :--- | :--- | :--- |
| **云端 A100-40GB** · 4K 11 通道单读深度+法线（8 线程，*历史 `0.6.0` 轮子*） | `ZXF2` **345.1 块/秒**（`1T: 99.2`） | EXR ZIP `35.0` · Zstd `112.5` · `1T NPY 869.2` | **快 9.9×（ZIP）· 3.1×（Zstd）**（*单核 NPY 更快*） |
| **云端 A100-40GB** · 双路 4K 合成视频训练 100 步（*历史 `0.6.0` 轮子*） | `ZXV1` **11.50 步/秒** | 经主存 NVDEC `1.05` · PyAV 4T `0.44` 步/秒 | **快 10.9×（NVDEC）· 26.4×（PyAV 4T）** |
| **公网 TLS 1.3 HTTP 206** · GitHub CDN `ZXF2 v2` 伴随件（*`1.0.0`，2 次地址 API + 4 次 GET*） | 深度 Z **128.9 KB** · 四通道 `677.8 KB` | 原件 `1.34 MB`（`425,984` / `1,703,936` FP32） | **单读深度 Z 省流 90.4%（逐位一致）** |
| **公网 TLS 1.3 HTTP 206** · Hugging Face 实拍 MP4（*`0.8.0`，探测 + 4 段切片*） | `262.1 KB`（严格 `2.72 s`） | 整包 MP4 `5.22 MB`（整下 `2.17 s`） | **省流 94.98%**（*该小文件整下更快*） |
| **本地 RTX 5080（ViT-B/16）** · 4K 11 通道三维浮点 48 步（*`1.0.0` 运行件*） | `ZXF2` **83.62 ms/步**（`171.6 MB`） | 原生 EXR `188.29 ms`（`681.2 MB`）· Zarr `365.05 ms` · WebDataset* `567.58 ms` | **快 EXR 2.25× · Zarr 4.37× · WebDataset\* 6.79×** |
| **本地 RTX 5080（ViT-B/16）** · 2.01 亿像素随机 `8×512²` 裁块 64 步（*`1.0.0` 运行件*） | `Fast` **54.88** · `Compact` **59.90 ms/步**（`152.8 MB`） | `tifffile` `60.56` · C `libtiff` `63.38` · PNG `2,199.6 ms` | **快于 `libtiff`（快 PNG 40.1×）· `Compact` 小 45.2%** |
| **本地 RTX 5080（实拍 ALOHA）** · 四机位 `640×480` 2,800 帧 525 步（*`1.0.0` 运行件*） | 寻帧 **0.88 ms** · 训练 **33.25 s** | HEVC PyAV `2.75 ms / 32.59 s` · AV1 `1.68 ms / 32.23 s` · NVDEC `38.48 ms / 109.75 s` | **寻帧快 1.9×–43.8× · 训练快 NVDEC 3.30×** |
| **本地 RTX 5080（三视角合成 4K）** · 每路 120 帧平移 48 步（*`1.0.0` 运行件*） | `ZXV1` **98.58 ms/步**（`121.7 机位帧/秒`） | PyAV GOP1 `636.98 ms/步` · 经主存 NVDEC `1,696.78 ms/步` | **快 PyAV 6.46× · 快经主存 NVDEC 17.21×** |
| **Photoshop 2026（第三方 `ZXI.8bi`）** · 2.01 亿像素 P3 单层实拍（*`1.0.0` 宿主构建*） | `ZXI Fast` 保存 **0.93 s** · 重开 **0.66 s**（`101.55 MB`） | PNG-6 `13.78 s`（`179.4 MB`）· TIFF ZIP `41.06 s`（`190.1 MB`） | **保存快 14.8×–44.2× · 小 43.4%–46.6%** |
| **达芬奇 SDK / Blender / Lightroom（第三方）** · 各宿主实测动作分列 | 达芬奇 SDK 4K 120 帧 **0.61–1.17 s** · Blender Z **4.14 ms**（*历史预发布*） | EXR ZIP `43.49 ms` · 未压缩 DNG `6.29 MB` -> `1.35 MB` | **SDK 197.6 fps · 单读 Z 10.5× · 未压 DNG -78.6%** |

*\*WebDataset 适配器在计时步内含整份 EXR 写入临时文件、读取后删除的磁盘往返。`1.0.1` Python 轮子逐字节沿用 `1.0.0` 原生库。完整工况与不占优反例见 [docs/BENCHMARKS.zh-CN.md](docs/BENCHMARKS.zh-CN.md)。*

> **技术报告与在线演示**：[《ZX Codec 1.0 技术白皮书（中文 PDF）》](docs/ZX-Codec-1.0-Technical-Report.zh-CN.pdf) · [网页版阅读](https://7owel.github.io/ZX-Codec/report/zh.html) · [English Technical Report (PDF)](docs/ZX-Codec-1.0-Technical-Report.pdf) · [浏览器打开 ZX Studio 2.4](https://7owel.github.io/ZX-Codec/demo/) · [Photoshop 2.01 亿像素实测保存回放页](https://7owel.github.io/ZX-Codec/demo/photoshop-201mp.html)

---

<a id="python"></a>

## Python 与 PyTorch 数据引擎

提供 **Windows x64、Linux x86-64、Linux ARM64、macOS Apple Silicon** 四平台/架构组合预编译轮子，安装无需本地 C++ 编译器，直接在进程内解码为连续对齐的 NumPy 数组或 PyTorch CPU/锁页张量：

```sh
pip install zx-codec==1.0.1
```

<p align="center">
  <img src="assets/v100-pypi-motion.zh-CN.webp" alt="PyPI zx-codec 1.0.1 公网 HTTPS 206 分段读取与四机位锁页内存环动态演示" width="960" />
</p>

<p align="center">
  <img src="assets/v100-pypi-ai-engine.zh-CN.png" alt="ZX-Codec v1.0.1 四平台 PyPI 与多模态训练数据引擎实测" width="960" />
</p>

```python
import zxcodec as zx
from zxcodec import torch_io

# 按需读取单个 FP32 浮点通道，跳过其余 10 个渲染层
depth_z = zx.read_hdr("passes_4k_11ch.zxf", channels=["Z"], threads=4)["Z"]

# 从 2.01 亿像素图像直接读取 512x512 局部区域，无需整图解码
patch = zx.read_roi("sunset_201mp.zxil", 1024, 2048, 512, 512)

# 通过 4 次 HTTPS 206 分段请求从 ZXF2 v2 伴随文件拉取指定浮点通道
with zx.open_zxf_companion(companion_url) as reader:
    depth_normals = reader.read(["Z", "N.X", "N.Y", "N.Z"])

# 多机位视频主存锁页内存环预取，经异步 H2D 复制送往 CUDA 训练
dataset = torch_io.MultiCameraVideoDataset(
    {"high": "cam_high.zxv1", "low": "cam_low.zxv1", "left": "left.zxv1", "right": "right.zxv1"},
    workers=16,
)
with torch_io.PinnedVideoPrefetcher(dataset, batch_size=4, device="cuda") as loader:
    for batch in loader:
        pass
```

- **实拍 ALOHA 四机位机器人长片（640 × 480，`1.0.0` 正式轮子）**：四台相机共 2,800 帧（8,400 个平面）对照原 AV1 解码平面逐字节一致。RTX 5080 热缓存四机位同步随机寻帧中位数为 `ZXV1` **0.88 ms**（`0.879 ms`）、无损全关键帧 `HEVC PyAV` **2.75 ms**、有损原片 `AV1 PyAV` **1.68 ms**、经主存 `NVDEC` **38.48 ms**；525 步回归训练耗时为 `ZXV1` **33.25 s**（第 2、3 轮新增锁页主存分配为 `0`，经异步 H2D 复制送往 GPU），对比 `NVDEC` **109.75 s**（`640×480` 小分辨率下与 CPU `PyAV` `32.59 s` / `32.23 s` 处于同量级）。
- **公网 TLS 1.3 HTTPS `206` 分段直读（两组独立测试分列）**：① `1.0.0` 客户端经 2 次签名地址 API 解析后，从 GitHub 附件 CDN 冷读 `ZXF2 v2` 伴随索引均仅发 **4 次 HTTP 206**（深度 Z 传 `128.9 KB` 精确还原 `425,984` 个 FP32 值、较原件 `1.34 MB` 省流 **90.4%**；三路法线传 `550.0 KB` / `1,277,952` 值；四路合读传 `677.8 KB` / `1,703,936` 值）；② `0.8.0` 客户端从 Hugging Face 实拍视频读取 1 B 探测加四段切片省流 **94.98%**（`262.1 KB` vs `5.22 MB`；该单次小文件含跳转，严格分段耗时 `2.718 s` vs 整包下载 `2.173 s`）。
- **本地 RTX 5080 三大训练场（`1.0.0` 正式轮子，1.0.1 原生库一致）**：ViT-B/16 训练每步 Loss 与基线逐项零误差。4K 11 通道三维浮点训练 `ZXF2` 为 **83.62 ms/步**（对比原生 OpenEXR **188.29 ms** 快 `2.25×`、Zarr **365.05 ms** 快 `4.37×`、WebDataset 含临时 EXR 落盘适配器 **567.58 ms** 快 `6.79×`）；201.3 MP 八块 `512²` 随机裁块训练 `ZXIL Fast` 为 **54.88 ms/步**、`Compact` 为 **59.90 ms/步**（快于 `tifffile` **60.56 ms**、原生 `libtiff` **63.38 ms** 与整图 `PNG` **2,199.61 ms**）；三视角合成 4K 平移视频训练 `ZXV1` 为 **98.58 ms/步**（对比 `PyAV GOP1` **636.98 ms** 快 `6.46×`、经主存 `NVDEC GOP1` **1,696.78 ms** 快 `17.21×`）。
- **云端 A100 历史工况与边界对照（历史 `0.6.0` 轮子参考）**：共享 A100-40GB 上，8 线程单抽 4K 11 通道深度+法线 `ZXF2` 达 **345.09 块/秒**（对比 OpenEXR ZIP **34.96**、Zstd **112.51**；单线程下未压缩 `NPY` 为 `869.20` 高于 `ZXF2` `99.16`）。两路 4K 合成视频训练 100 步 `ZXV1` 达 **11.50 步/秒**（对比经主存 `NVDEC` **1.05**、`PyAV 4T` **0.44**）。在云端普通混合尺寸 4 线程裁块中，原生 `libtiff`（`647.55 块/秒`）高于通用 `ZXIL`（`465.51`），专用八裁批量接口在另一组 `224²` 坐标上达 `731.25 / 1,066.70 块/秒`（4/8 线程）。注：该组数据采自历史 0.6.0 构建，`1.0.x` 同协议 A100 复测待补。

---

<a id="creator"></a>

## 创作软件插件与 Windows 桌面工具

<p align="center">
  <img src="assets/v100-creator-motion.zh-CN.webp" alt="Photoshop 2026 两亿像素实测保存回放与达芬奇 SDK 4K 透明写出展示" width="960" />
</p>

<p align="center">
  <img src="assets/v100-creator-suite.zh-CN.png" alt="ZX-Codec v1.0.1 创作软件插件与桌面显卡加速实测总览" width="960" />
</p>

- **支持宿主与桌面集成**：一键总安装包自动检测本机兼容的 **Photoshop（2023+）、After Effects、Premiere Pro、Media Encoder、Lightroom Classic、DaVinci Resolve（18+）、Blender（4.2+ 扩展；5.2 独立 OIIO 沙箱）、Cinema 4D（2025/2026）、QuickLook 与 Python**，安装双语自适应的 **`ZX Viewer`** 与 **`ZX Player`**（左上角技术信息栏默认隐藏，可按 `I` 或右键呼出），并注册资源管理器右键转换菜单（`.zxraw -> .dng` 供 Camera Raw 读取、`.zxv1 -> ProRes 4444 .mov` 需在 `PATH` 中安装含 `prores_ks` 编码器的 FFmpeg）。

- **Python / PyTorch（PyPI 统一版 `1.0.1`）**：`pip install zx-codec==1.0.1`

- **扩展与包管理器入口**：[ComfyUI 节点目录](ComfyUI-ZX-Codec/) · [Blender 扩展源](extensions/index.json) · [WinGet 清单](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.installer.yaml) · [Scoop 清单](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-codec.scoop.json)

- **Photoshop 2026（`ZXI.8bi 1.0.0` 宿主构建）**：同一张 `201.3 MP`（`12288 × 16384` RGB8 Display P3，632 B ICC 逐位一致）实拍图真机保存，`ZXI Fast` 用 **0.93 s**（`101.55 MB`，重开 **0.66 s**）、`ZXI Compact` 用 **1.01 s**（`101.53 MB`，重开 **0.66 s**），对比内置 `PNG-6` **13.78 s**（`179.44 MB`）与 `TIFF ZIP` **41.06 s**（`190.12 MB`）。多图层 `ZXIL High` 在五层 16 位工程上占 `513.5 KB`（对比 `PSD` `5.70 MB`，省 **91.0%**；`PSD` 保存 `95 ms` 快于 `ZXIL` `652 ms`），在 `8K` 七层 16 位工程上占 `218.49 MB`（对比 `PSD` `367.78 MB`，省 **40.6%**；`PSD` 保存 `5.83 s` 快于 `ZXIL High` `7.98 s`）。
- **达芬奇 SDK 预载写出、AE 2025 与三维/摄影宿主（按验证动作分列）**：达芬奇 `1.0.0` 插件 SDK 预载 120 帧 4K 写出，`Edit 4:2:2` 用 **607.39 ms**（`197.6 fps`）、`Grade 4:4:4` 用 **902.75 ms**、16 位 `Straight Alpha` 用 **1,173.13 ms**（保留全透明像素下的隐藏 RGB）。After Effects 2025 真机通过 7 类样件（含 1080p 30 fps 60 帧透明样本与单条 24-bit 立体声 PCM）导入与渲染模板枚举；Blender 5.2/5.3 无头会话读齐 11 通道（历史预发布构建单读深度 `Z` 中位 **4.14 ms**，对比 OpenEXR ZIP `43.49 ms`）；Lightroom Classic 台架将未压缩相机 DNG 缩小 **78.6%**（逐字节还原；已压缩 DNG 默认保留全部感光值与元数据，体积 `+7.36%`，需原字节加 `--preserve-exact-container`）；Cinema 4D 2026 验证原生适配器往返。
- **双语桌面套件、安全维护脚本与 ZX Studio 2.4**：`ZX Viewer`（历史预发布构建测得 201.3 MP D3D11 缩放帧中位 **0.38 ms**）与 `ZX Player` 默认隐藏左上角技术信息栏，按系统语言自动切换中英文。`v1.0.1` 升级了逐文件哈希卸载保护（保留独立安装与用户自添文件）、单装更新保态与失败重试，以及浏览器端 `ZX Studio 2.4`（新增 HDR 透明模式切换、JPEG sRGB 基准说明与异常状态重置）。

<a id="downloads"></a>

### 分包下载（`v1.0.1`）

> 请对照 [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt) 校验 SHA-256（当前 Windows 二进制未附 Authenticode 商业代码签名，macOS ARM64 为 ad-hoc 签名）。分软件安装说明见[验证指南](docs/TESTING.zh-CN.md)。

| 适用软件 / 场景 | 组件 | 直接下载 | 说明 |
| --- | --- | --- | --- |
| Windows x64 一键总安装 | All-in-One Setup | [`zx-install-all-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-install-all-windows-x64.zip) | 自动识别本机兼容软件并安装插件、看图/播放器与安全更新卸载脚本。 |
| **开箱演示样片包** | Showcase Samples | [`zx-showcase-samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-showcase-samples.zip) | 桌面查看器与创作软件插件的测试样片。 |
| **Windows 看图与缩略图** | Desktop Suite 1.0.1 | [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-desktop-suite-windows-x64.zip) | D3D11/D2D 中英双语看图器、每用户 WIC 缩略图与右键转换工具（ProRes 转换需 PATH 中装有含 prores_ks 的 FFmpeg）。 |
| **Windows 独立视频播放器** | ZX Player 1.0.1 | [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-player-windows-x64.zip) | D3D11 显卡加速 .zxv1 / .mov 独立播放器（默认隐藏参数框，支持 16-bit Alpha）。 |
| **QuickLook 空格一键预览** | QuickLook 1.0.1 | [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/QuickLook.Plugin.ZX.qlplugin) | QuickLook 运行时选中本文件按空格即可安装，支持高清预览与旋转 |
| Adobe Photoshop（2023+） | ZXI.8bi 1.0.1 | [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/photoshop-zxi-windows-x64.zip) | 单层 ZXI、平面 FP32 ZXF2 与多图层 ZXIL 第三方读写插件。 |
| DaVinci Resolve（18+） | ZXV1.dvcp 1.0.1 | [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/davinci-resolve-zxv1-windows-x64.zip) | 读取 ZX MOV，原生写出 Edit 4:2:2、Grade 4:4:4 与 16-bit Straight Alpha。 |
| Blender（OIIO 独立包） | ZXF 1.0.1 | [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/blender-zxf-windows-x64.zip) | 多通道浮点 .zxf 合成器与图像读写组件（需匹配宿主 OIIO DLL 与 MSVC 运行库）。 |
| **命令行工具与 C 开发包** | Core SDK 1.0.1 | [`zx-core-sdk-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-core-sdk-windows-x64.zip) | 六格式命令行工具、C/C++ ABI 库及 FFmpeg 8.0.1 桥接库（zxv1_capi / zx_ffhdr / zx-ffphoto 与三份头文件）。 |
| **浏览器离线工作室** | ZX Studio | [`zx-studio-wasm-2.4.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-studio-wasm-2.4.zip) | 本地 WebAssembly 图像比对、像素放大镜、HDR 通道与图层预览 |
| After Effects / Premiere Pro | MediaCore & AEIO 1.0.1 | [`adobe-video-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/adobe-video-zx-windows-x64.zip) | 原生导入/导出 ZXV1（支持 16-bit 透明通道与 24-bit PCM 音轨）及 2 亿像素静图。 |
| Lightroom Classic | ZX.lrplugin 1.0.1 | [`lightroom-zx-plugin.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/lightroom-zx-plugin.zip) | 色彩空间管理导出与 .zxraw <-> .dng 相机原片无损归档还原。 |
| Cinema 4D（2025/2026） | C4D Adapter 1.0.1 | [`cinema4d-zx-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/cinema4d-zx-windows-x64.zip) | Windows 图像与多通道浮点读写插件。 |
| ComfyUI | ComfyUI Nodes 1.0.1 | [`ComfyUI-ZX-Codec.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/ComfyUI-ZX-Codec.zip) | 8 个本地读写与公网按需读取节点（含多张批次保存与离线测试套件）。 |
| Blender 4.2–5.3+ 扩展包 | Blender Extension 1.0.1 | [`zx_codec-1.0.1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-windows-x64.zip) | 直接拖入或从磁盘安装；4.2+ 支持图像读写，5.2/5.3 支持合成器多通道。 |
| 云端 A100 复现实验本 | Jupyter Notebook | [`ZX-A100-Industry-Benchmark-v1.ipynb`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/ZX-A100-Industry-Benchmark-v1.ipynb) | 搭配同版本 Linux x86-64 wheel 复现云端多模态基准。 |
| Python Wheel · Windows x64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-win_amd64.whl) | 预编译原生轮子（也可直接 pip install zx-codec==1.0.1）。 |
| Python Wheel · Linux x86-64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-manylinux_2_28_x86_64.whl) | 预编译原生轮子（也可直接 pip install zx-codec==1.0.1）。 |
| Python Wheel · Linux ARM64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-manylinux_2_28_aarch64.whl) | 预编译原生轮子（也可直接 pip install zx-codec==1.0.1）。 |
| Python Wheel · macOS ARM64 | zx-codec 1.0.1 | [`zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx_codec-1.0.1-py3-none-macosx_11_0_arm64.whl) | 预编译原生轮子（也可直接 pip install zx-codec==1.0.1）。 |
| 完整性校验表 | SHA-256 | [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/SHA256SUMS.txt) | 全部 26 件二进制包与附件的 SHA-256 摘要。 |

<details>
<summary>包管理器与扩展源元数据附件（WinGet / Scoop / Blender 索引，共 6 份）</summary>

[`7owel.ZXCodec.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.yaml) · [`7owel.ZXCodec.installer.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.installer.yaml) · [`7owel.ZXCodec.locale.en-US.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.locale.en-US.yaml) · [`7owel.ZXCodec.locale.zh-CN.yaml`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/7owel.ZXCodec.locale.zh-CN.yaml) · [`zx-codec.scoop.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/zx-codec.scoop.json) · [`blender-extensions-index.json`](https://github.com/7owel/ZX-Codec/releases/download/v1.0.1/blender-extensions-index.json)

</details>

---

## 开放许可、适用边界与运行环境

- **许可结构（Open-Core）**：双语格式规范、测试向量、跨平台 C++20 条带参考实现（[`reference/zxi-strip`](reference/zxi-strip/README.zh-CN.md)）、FFmpeg 8.0.1 补丁（[`reference/ffmpeg`](reference/ffmpeg/README.zh-CN.md)）及公开脚本采用 **[Apache-2.0](LICENSE)** 许可；四平台 Python 轮子与全部桌面/创作插件以闭源二进制形式免费提供下载与使用，详细二进制、样片与第三方许可条款见[分发与第三方许可](docs/distribution.zh-CN.md)。
- **工程与分发边界**：Photoshop 多图层 `ZXIL` 无损保留栅格像素、两级图层组、显隐偏移与 23 种混合模式，含可编辑文字层、蒙版、调整图层或智能对象的活工程请继续保存 `.psd` / `.psb`；无损全帧内视频相比有损 AV1/MP4 占用更多磁盘，面向高精度后期合成与模型训练。
- 四个平台/架构组合的封存原生库（1.0.1 轮子逐字节沿用同一原生库，仅更新打包元数据与说明）已在发布前私有 GitHub 托管云机验收批次（非公仓公开链接）全部实装通过：macos-15（Apple M2 Pro，38 过 / 2 跳过 CUDA）、ubuntu-24.04-arm（Arm Neoverse-N2，38 过 / 2 跳过）、ubuntu-latest（AMD EPYC 7763，38 过 / 2 跳过）及 windows-latest（Intel Xeon Platinum 8573C，37 过 / 3 跳过含 fork），四端均通过四进程并发解码，两台 x64 同时通过基础指令集回退模式。公仓 `.github/workflows/verify-wheels.yml` 在正式 Release 发布或手动触发时于对应四端自动复验。
- Photoshop 2026（27.4）、After Effects 2025（7 类导入与模板枚举）、DaVinci Resolve 21.2（SDK 预载写出与 MOV 导入）、Blender 5.2/5.3（无头多通道读取）、Windows Viewer/Player 及右键菜单均已在 Windows 11 完成验证。Premiere Pro / Media Encoder 共用同一套已过 50 轮加载压力测试的 MediaCore 插件；Lightroom Classic（ZX.lrplugin）通过测试台架完成四色域 8/16 位像素与相机 DNG 核验（6.29 MB 未压缩 DNG 缩至 1.35 MB 省 78.6%、1,258 万感光值一致；11.90 MB 已压缩 DNG 归档 12.78 MB）；Cinema 4D 2026 通过原生适配器 RGBA8/16 与 8 通道 FP32 往返测试（受限于本机无商业许可证未做 GUI 内点击）。所有宿主插件均为非官方第三方社区实现。
- 全部训练排名仅计逐步 Loss 完全一致的路径。详见[完整实测数据](docs/BENCHMARKS.zh-CN.md)与[《技术白皮书》](docs/TECHNICAL_REPORT.zh-CN.md)。

<details>
<summary>硬件要求、测试环境与文档索引</summary>

- **运行环境**：Windows 10 / 11 x64（桌面套件优先使用原生 Direct3D 11，兼容 NVIDIA / AMD / Intel 核显并支持无显卡 CPU 回退）；Python 包支持 Python 3.10+ 与 NumPy 1.24+。
- **测试平台说明**：Windows 11 x64（AMD Ryzen 9 9950X3D，16 核 32 线程，NVIDIA GeForce RTX 5080）；命令行 ProRes 对照项为同机纯 CPU `FFmpeg prores_ks` 软件编解码，不代表配备硬件媒体引擎的 Apple Silicon 耗时。
- **仓库导航**：[技术白皮书](docs/TECHNICAL_REPORT.zh-CN.md) · [完整实测数据](docs/BENCHMARKS.zh-CN.md) · [安装与验证指南](docs/TESTING.zh-CN.md) · [格式规范与参考源码](docs/public-updates.zh-CN.md) · [分发与第三方许可](docs/distribution.zh-CN.md) · [路线图](ROADMAP.md) · [版本记录](CHANGELOG.md) · [问题反馈](https://github.com/7owel/ZX-Codec/issues)

</details>
