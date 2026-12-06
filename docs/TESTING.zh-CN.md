# ZX v1.0.1 安装与验证

[English](TESTING.md) · [下载表](../README.zh-CN.md#downloads) · [实测](BENCHMARKS.zh-CN.md)

1. **先校验 SHA-256**：在[同一版发行页](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1)下载所需文件和 `SHA256SUMS.txt`。在 PowerShell 运行 `Get-FileHash -Algorithm SHA256 <文件名>`，与清单同名条目逐字核对（当前 Windows 可执行件/DLL 未附商业 Authenticode 代码签名，macOS ARM64 二进制为 ad-hoc 签名）。
2. **安装 Windows 组件**：解压后按随包 `README.zh-CN.md` 操作，安装或更新插件前请先关闭对应的创作软件。
   - **Blender 分工**：Blender 4.2+ 请优先安装扩展包（`zx_codec-1.0.1-windows-x64.zip`）或通过[扩展目录](../extensions/README.zh-CN.md)在线添加；独立的 OIIO 沙箱包（`blender-zxf-windows-x64.zip`）仅面向 Blender 5.2，且依赖宿主对应的 OpenImageIO DLL、Python 3.12+ 与 MSVC 运行库。
   - **右键转 ProRes 4444**：资源管理器右键将 `.zxv1` 转为 ProRes 4444 `.mov` 时，需要 `PATH` 中已安装带 `prores_ks` 编码器的 `ffmpeg`。
   - **浏览器在线演示**：直接打开 [ZX Studio 2.4（GitHub Pages 在线版）](https://7owel.github.io/ZX-Codec/demo/)，或解压 `zx-studio-wasm-2.4.zip` 运行 `python -B serve.py`。
3. **核验公开一致性样件**：在公开仓库根目录使用 **Python 3.14+**（内置标准库 `compression.zstd`），或在 Python 3.10–3.13 中安装 `zstandard` 后运行 `python -B samples/verify_samples.py`。编译 [`reference/zxi-strip`](../reference/zxi-strip/README.zh-CN.md) 后可加 `--cli <zxi_strip路径>` 执行跨实现逐像素解码与异常码流拦截验证。
4. **Python 轮子**：在线直接执行 `pip install zx-codec==1.0.1`（需 Python 3.10+ 与 `numpy>=1.24`）。Windows 总包离线安装要求目标解释器已具备 `pip` 与 `numpy>=1.24`（或显式加 `-OnlinePythonDeps` 允许联机拉取依赖）。

公仓 `.github/workflows/verify-wheels.yml` 会在正式 Release 发布或手动触发时，在 GitHub 托管的 Windows x64、Linux x86-64、Linux ARM64 和 macOS Apple Silicon 机器上自动安装并验证四个轮子。

[参考实现](../reference/zxi-strip/README.zh-CN.md) · [分发与许可](distribution.zh-CN.md)

从解压的 Windows 总安装包运行 `Install-ZX-All.cmd -Plan` 可查看适用宿主。用 `Update-ZX.cmd -CheckOnly` 查询更新，运行 `Update-ZX.cmd` 启动更新，运行 `Uninstall-ZX-All.cmd` 卸载。传入 `-RemovePython` 可一并卸载 Python 包。详见[宿主与云机实测](BENCHMARKS.zh-CN.md)。
