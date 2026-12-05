# 安装与命令行验证说明（ZX-Codec v0.7.0）

[中文首页](../README.zh-CN.md) · [English](TESTING.md) · [完整测试数据](BENCHMARKS.zh-CN.md) · [v0.7.0 发行页](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0)

## 1. 标准测试向量校验（Python 标准库）

无需安装第三方依赖，在仓库根目录直接校验 4 份公开一致性样件（`ZXI` 8/16 位无损、`ZXV1` 12 位全帧内视频与 `ZXIL` 四层工作稿）：

```powershell
python samples/verify_samples.py
```

输出 `OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) verified.` 且退出码为 `0` 表示通过。

## 2. Windows 命令行与 `pyzx 0.5.0` 校验（无需安装宿主插件）

适用于支持 `AVX2` 与 `F16C` 的 Windows x64 电脑：

1. 下载并核对 [`SHA256SUMS.txt`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/SHA256SUMS.txt)，解压 [Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-core-sdk-windows-x64.zip)。
2. 将公开四图层样件 [layer-study.zxil](https://raw.githubusercontent.com/7owel/ZX-Codec/main/samples/vectors/layer-study.zxil) 保存到解压目录并运行：

```powershell
& .\zx.exe info .\layer-study.zxil
& .\zx.exe verify .\layer-study.zxil
```

- `info` 输出 `640 × 400` `ZXIL` 图层信息与内嵌预览元数据；
- `verify` 输出 `{"verified":true}` 且退出码为 `0`。
- 如需安装 Python 数据引擎，下载 [`pyzx-0.5.0-py3-none-win_amd64.whl`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/pyzx-0.5.0-py3-none-win_amd64.whl) 后执行 `pip install pyzx-0.5.0-py3-none-win_amd64.whl`（需 Python `3.10+` 与 NumPy `1.24+`）。

也可直接在浏览器打开 **[ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)** 本地预览 `.zxi`、`.zxil`、`.zxf`、`.zxraw` 与 `.zxp` 文件。

## 3. 创作软件插件与桌面套件安装

安装或卸载宿主插件前请先退出对应软件，按各压缩包内说明执行：

- **桌面看图与独立播放器** — 解压 [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-desktop-suite-windows-x64.zip)（`2.2.0`，内置五份开箱样图）运行 `Install-ZXDesktop.cmd` 注册 D3D11/D2D 看图器与全核 WIC 缩略图（运行 `Choose-ZXDesktopDefaults.cmd` 可打开系统默认应用设置）；解压 [`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/zx-player-windows-x64.zip)（`2.2.0`）使用 D3D11 显卡加速播放 `.zxv1` / `.mov`（传入 `--renderer=cpu` 可强制 CPU 渲染）。
- **QuickLook 空格预览** — 在 QuickLook 运行状态下选中 [`QuickLook.Plugin.ZX.qlplugin`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/QuickLook.Plugin.ZX.qlplugin)（`2.2.0`）按空格键点击安装并重启 QuickLook，支持 4096 px 高清缩放与 `R` 键旋转。
- **Adobe Photoshop 2026（`27.4.0`）** — 解压 [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/photoshop-zxi-windows-x64.zip)（`ZXI.8bi 0.5.2`），运行 `Install.cmd -TargetRoot "<Photoshop Plug-Ins 目录>"` 读写单层 `ZXI`、平面 `FP32 ZXF2` 与多图层 `ZXIL`（含蒙版、调整层、智能对象或可编辑文字层的工程请保留 `.psd` / `.psb` 母版）。
- **DaVinci Resolve Studio `21.2`** — 解压 [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/davinci-resolve-zxv1-windows-x64.zip)（`ZXV1.dvcp 0.5.4`），运行 `Install-ResolvePlugin.cmd` 读取 ZX `.mov` 或在交付页全核导出原生 `.zxv1`（含 16-bit Straight Alpha）。
- **Blender `5.2.3 LTS`** — 解压 [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.7.0/blender-zxf-windows-x64.zip)（`ZXF 0.5.3`），运行 `Install-BlenderZXF.cmd` 安装至独立沙箱目录后在合成器读写多通道浮点 `.zxf`。
