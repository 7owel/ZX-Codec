# Installing and checking ZX v1.0.0

[简体中文](TESTING.zh-CN.md) · [Downloads](../README.md#downloads) · [Measurements](BENCHMARKS.md)

1. Download an archive and `SHA256SUMS.txt` from the [same release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0). On Windows, use `Get-FileHash -Algorithm SHA256` with the downloaded file and compare its value with the line for that filename.
2. Extract the Windows package and follow its included instructions. Close a creator application before installing its plug-in. In Blender, use the extension catalog for the supported Windows versions. For browser use, open [ZX Studio 2.4](../demo/).
3. To check the four public reference files, use Python 3.14 or later at the root of the public repository. Run `python -B samples/verify_samples.py`. The verifier reads both ZXI files, the layered ZXIL document and the straight-alpha ZXV1 frame.

On release, `verify-wheels.yml` automatically installs and tests the four wheels on GitHub-hosted Windows x64, Linux x64, Linux ARM64 and macOS Apple Silicon runners.

[Reference implementation](../reference/zxi-strip/README.md) · [Distribution and notices](distribution.md#english)

From the extracted Windows kit, run `Install-ZX-All.cmd -Plan` to see applicable hosts. Use `Update-ZX.cmd -CheckOnly` to check availability, `Update-ZX.cmd` to run the updater, and `Uninstall-ZX-All.cmd` to remove installed components. Add `-RemovePython` for Python removal. See the [host and cloud verification details](BENCHMARKS.md).
