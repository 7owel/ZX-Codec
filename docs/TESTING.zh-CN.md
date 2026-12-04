# 安装与命令行验证说明（ZX-Codec v0.6.1）

[中文首页](../README.zh-CN.md) · [English](TESTING.md) · [完整测试数据](BENCHMARKS.zh-CN.md) · [v0.6.1 发行页](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1)

## 1. 标准测试向量校验（Python 3.14+ 标准库）

无需安装第三方依赖，在仓库根目录直接校验 4 份公开一致性样件（`ZXI` 8/16 位无损、`ZXV1` 12 位全帧内视频与 `ZXIL` 四层工作稿）：

```powershell
python samples/verify_samples.py
```

输出 `OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) verified.` 且退出码为 `0` 表示通过。

## 2. Windows 命令行工具校验（无需安装宿主插件）

适用于支持 `AVX2` 与 `F16C` 的 Windows x64 电脑：

1. 下载并解压 [Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-core-sdk-windows-x64.zip)。
2. 将公开四图层样件 [layer-study.zxil](https://raw.githubusercontent.com/7owel/ZX-Codec/main/samples/vectors/layer-study.zxil) 保存到解压目录。
3. 在该目录运行：

```powershell
& .\zx.exe info .\layer-study.zxil
& .\zx.exe verify .\layer-study.zxil
```

- `info` 输出 `640 × 400` `ZXIL` 图层信息与内嵌预览元数据；
- `verify` 输出 `{"verified":true}` 且退出码为 `0`。

也可直接在浏览器打开 **[ZX Studio 2.3](https://7owel.github.io/ZX-Codec/demo/)** 本地预览 `.zxi`、`.zxil`、`.zxf`、`.zxraw` 与 `.zxp` 文件。

## 3. 创作软件插件安装

安装或卸载插件前请先退出对应宿主软件，按压缩包内说明执行：

- **Adobe Photoshop 2026（`27.4.0`）** — 解压 [`photoshop-zxi-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/photoshop-zxi-windows-x64.zip)（`ZXI.8bi 0.5.1`），运行 `Install.cmd -TargetRoot "<Photoshop Plug-Ins 目录>"`（含蒙版、调整层、文字层或图层组的工程请保留 `.psd` 母版）。
- **Blender 5.2.3** — 解压 [`blender-zxf-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/blender-zxf-windows-x64.zip)（`ZXF 0.5.3`），按包内说明指向独立目录安装后在合成器 `Node` 菜单导入/导出 `.zxf`。
- **DaVinci Resolve Studio 21.2** — 解压 [`davinci-resolve-zxv1-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/davinci-resolve-zxv1-windows-x64.zip)（`ZXV1.dvcp 0.5.3`），运行 `Install-ResolvePlugin.cmd` 导入 ZX `.mov` 或在交付页导出原生 `.zxv1`。
- **桌面看图与独立播放器** — [`zx-desktop-suite-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-desktop-suite-windows-x64.zip)（`2.2`）提供看图器、WIC 缩略图与 QuickLook 插件；[`zx-player-windows-x64.zip`](https://github.com/7owel/ZX-Codec/releases/download/v0.6.1/zx-player-windows-x64.zip)（`2.2`）支持直接播放 `.zxv1` / `.mov`。
