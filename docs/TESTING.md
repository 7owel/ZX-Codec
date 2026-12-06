# Installing and checking ZX v1.0.1

[简体中文](TESTING.zh-CN.md) · [Downloads](../README.md#downloads) · [Measurements](BENCHMARKS.md)

1. **Verify integrity first**: Download your archive and `SHA256SUMS.txt` from the [same release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1). On Windows, run `Get-FileHash -Algorithm SHA256 <file>` and match the digest line for that filename (Windows executables/DLLs are currently unsigned without an Authenticode certificate; macOS ARM64 binaries carry ad-hoc signatures).
2. **Install Windows packages**: Extract the archive and follow its included `README.md`. Close any target creative host before installing or updating its plug-in.
   - **Blender**: For Blender 4.2+, install the Blender Extension (`zx_codec-1.0.1-windows-x64.zip`) from disk or via the [extension catalog](../extensions/README.md). The separate standalone OIIO package (`blender-zxf-windows-x64.zip`) targets Blender 5.2 and requires matching host OpenImageIO DLLs, Python 3.12+, and the Microsoft Visual C++ Redistributable.
   - **Explorer right-click ProRes export**: Converting `.zxv1` to ProRes 4444 `.mov` requires an external `ffmpeg` build with the `prores_ks` encoder available on `PATH`.
   - **Browser demo**: Open [ZX Studio 2.4 (live GitHub Pages)](https://7owel.github.io/ZX-Codec/demo/) directly, or run `python -B serve.py` inside the unpacked `zx-studio-wasm-2.4.zip`.
3. **Verify public conformance vectors**: Using **Python 3.14+** (stdlib `compression.zstd`) — or Python 3.10–3.13 with `pip install zstandard` — at the repository root, run `python -B samples/verify_samples.py`. Pass `--cli <path-to-zxi_strip>` after building [`reference/zxi-strip`](../reference/zxi-strip/README.md) to run cross-implementation decoding and malformed-stream rejection checks.
4. **Python wheels**: Install with `pip install zx-codec==1.0.1` (requires Python 3.10+ and `numpy>=1.24`). Offline All-in-One setup requires `pip` and `numpy>=1.24` already present in the selected interpreter (or pass `-OnlinePythonDeps`).

The public `.github/workflows/verify-wheels.yml` workflow installs and tests all four wheels on GitHub-hosted Windows x64, Linux x86-64, Linux ARM64, and macOS Apple Silicon runners when a Release is published or manually dispatched.

[Reference implementation](../reference/zxi-strip/README.md) · [Distribution and notices](distribution.md#english)

From the extracted Windows kit, run `Install-ZX-All.cmd -Plan` to see applicable hosts. Use `Update-ZX.cmd -CheckOnly` to check availability, `Update-ZX.cmd` to run the updater, and `Uninstall-ZX-All.cmd` to remove installed components. Add `-RemovePython` for Python removal. See the [host and cloud verification details](BENCHMARKS.md).
