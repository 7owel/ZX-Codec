# ZX v1.0.0 安装与验证

[English](TESTING.md) · [下载表](../README.zh-CN.md#downloads) · [实测](BENCHMARKS.zh-CN.md)

1. 在[同一版发行页](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0)下载所需文件和 `SHA256SUMS.txt`。在 PowerShell 里用 `Get-FileHash -Algorithm SHA256` 读取下载文件的校验值，与清单里同名的一行核对。
2. 解压 Windows 包，按随包说明安装。安装插件前先关闭对应的创作软件。支持的 Windows Blender 版本也可以使用扩展目录。浏览器可直接打开 [ZX Studio 2.4](../demo/)。
3. 在公开仓库根目录用 Python 3.14 或更高版本运行 `python -B samples/verify_samples.py`。程序会核验两份 ZXI、分层 ZXIL 及带透明通道的 ZXV1 参考文件。

每次发布时，`verify-wheels.yml` 会在 GitHub 托管的 Windows x64、Linux x64、Linux ARM64 和 macOS Apple Silicon 机器上自动安装并验证各自的 wheel。

[参考实现](../reference/zxi-strip/README.zh-CN.md) · [分发与许可](distribution.zh-CN.md)

从解压的 Windows 总安装包运行 `Install-ZX-All.cmd -Plan` 可查看适用宿主。用 `Update-ZX.cmd -CheckOnly` 查询更新，运行 `Update-ZX.cmd` 启动更新，运行 `Uninstall-ZX-All.cmd` 卸载。传入 `-RemovePython` 可一并卸载 Python 包。详见[宿主与云机实测](BENCHMARKS.zh-CN.md)。
