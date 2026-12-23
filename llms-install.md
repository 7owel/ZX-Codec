# Installing ZX-Codec v2.0.1 with an AI Agent

This guide helps AI Agents (Antigravity, Claude Code, Codex, etc.) download, checksum-verify, install, and self-test **ZX-Codec v2.0.1** published by **ZhenXiang (Wuxi) Technology Co., Ltd.**

## 1. Release v2.0.1 Assets and Expected SHA-256 Checksums

Always download from the versioned `v2.0.1` release tag and verify the SHA-256 digest before executing or installing any file.

| Component | Target | Download URL | Expected Size | Expected SHA-256 |
| :--- | :--- | :--- | ---: | :--- |
| Windows Desktop Suite | Windows x64 | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/ZX-Codec-Setup-2.0.1-win-x64.exe` | 269,316,096 B | `53af93adee0b93d446eeae83a74660ddbdef99c01f5025b4c322ebc046893948` |
| Standalone Offline Exporter (Windows) | Windows x64 | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/ZX-Codec-Exporter-2.0.1-win-x64.zip` | 2,393,820 B | `2c43ca81e12cd433898a00da4f4f4375205e29ad9a6459f98219222a2524fa2f` |
| Standalone Offline Exporter (Linux) | Linux x86-64 (Ubuntu 20.04+ / `glibc >= 2.28`) | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/ZX-Codec-Exporter-2.0.1-linux-x86_64.tar.gz` | 2,398,215 B | `38057161e9615b2f161c7158e863abf167d0444ae4677965014003c3453b4c74` |
| Python Wheel (Windows) | Windows x64, Python 3.10+ | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/zx_codec-2.0.1-py3-none-win_amd64.whl` | 4,073,295 B | `89b4e58b413bd2fd7067f01f62771577203add646fe9095e1c807e98df315b56` |
| Python Wheel (Linux) | Linux x86-64 (Ubuntu 20.04+ / `glibc >= 2.28`), Python 3.10+ | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/zx_codec-2.0.1-py3-none-manylinux_2_28_x86_64.whl` | 4,317,630 B | `e6198c7cb3c00da7b5d4e769a9659d9f8471669546a1755b30cfc1f96b4e900a` |
| 4K Pro Samples | Cross-platform | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/ZX-Codec-4K-Pro-Samples.zip` | 1,430,009,531 B | `7730ec25090aeada2e310ef11f7708e8bb342f8b546aaa6794c892c99ee5f316` |
| Full Industrial CT Volume | Cross-platform (`1,152×1,142×1,142` 16-bit `.z3`) | `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/ZX-Codec-Battery-CT-Full.z3` | 1,911,919,596 B | `dd6cb1554694c098da600d4d8ecce10f194d858a5bf9dfc07d9504dc708166ad` |

*Runtime note: The Python SDK wheels require 64-bit Python 3.10+ (`Requires-Python: >=3.10`), while `zx-mcp` and `ComfyUI-ZX-Codec` recommend Python 3.11+. The release also uploads a public checksum manifest at `https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/SHA256SUMS.txt` covering strictly the 7 public release assets listed in the table above.*

## 2. Install the Python SDK (Dual Path)

### Path A: PyPI

```bash
python -m pip install "zx-codec==2.0.1" numpy
```

*Mirror note: If a regional or domestic PyPI mirror lags behind right after a new release or returns HTTP `403`, pass `-i https://pypi.org/simple` to install directly from official PyPI (`python -m pip install -i https://pypi.org/simple "zx-codec==2.0.1" numpy`).*

### Path B: Direct GitHub Releases `.whl` with SHA-256 Verification (Offline / Air-Gapped Ready)

#### Windows x64 (PowerShell)

```powershell
$url = "https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/zx_codec-2.0.1-py3-none-win_amd64.whl"
$whl = "zx_codec-2.0.1-py3-none-win_amd64.whl"
Invoke-WebRequest -Uri $url -OutFile $whl
$hash = (Get-FileHash -Algorithm SHA256 $whl).Hash.ToLowerInvariant()
if ($hash -ne "89b4e58b413bd2fd7067f01f62771577203add646fe9095e1c807e98df315b56") { throw "SHA-256 mismatch" }
python -m pip install $whl numpy
```

#### Linux x86-64 (Ubuntu 20.04+ / `glibc >= 2.28`)

```bash
set -euo pipefail
curl -fLO https://github.com/7owel/ZX-Codec/releases/download/v2.0.1/zx_codec-2.0.1-py3-none-manylinux_2_28_x86_64.whl && \
echo "e6198c7cb3c00da7b5d4e769a9659d9f8471669546a1755b30cfc1f96b4e900a  zx_codec-2.0.1-py3-none-manylinux_2_28_x86_64.whl" | sha256sum -c - && \
python3 -m pip install ./zx_codec-2.0.1-py3-none-manylinux_2_28_x86_64.whl numpy
```

## 3. Bit-Exact Straight-Alpha Self-Check & 10-Second Local Benchmark

```python
import numpy as np
import zxcodec as zx
pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
zx.write_zxi("check.zxi", pixels, alpha="straight")
np.testing.assert_array_equal(zx.read("check.zxi"), pixels, strict=True)
```

For a broader 10-second local check with zero large asset downloads (covering byte sizes, encode/decode latencies, incompressible pure-noise anti-expansion, `alpha == 0` RGB preservation, and optional `--c99-bin` cross-implementation decode parity), run [`samples/benchmark_quick.py`](samples/benchmark_quick.py):

```bash
python samples/benchmark_quick.py --json quick_bench.json
```

## 4. Install the Windows Desktop Suite

Verify the SHA-256 checksum of `ZX-Codec-Setup-2.0.1-win-x64.exe` before running it, and review [Licensing and offline export](docs/licensing-and-exit.md) along with the bundled license text inside the installer. Run the verified installer interactively to configure Windows thumbnails, QuickLook, the 7 first-party creative host plug-ins, and the 7 bundled samples.

## 5. Connect Local `zx-mcp`

To let a local MCP client inspect ZX-Codec files inside an explicit media folder:

1. Ensure Python 3.11+, `numpy`, `Pillow`, the matching `v2.0.1` Python wheel, and the Windows desktop suite (`zx.exe`) are installed.
2. From the cloned [public GitHub repository (`zx-mcp/`)](zx-mcp) (`zx-mcp/server.py` is distributed with the public GitHub repository and is not bundled inside the Windows desktop installer), start the stdio MCP server with explicit read-only media root and preview output directories:

```powershell
python zx-mcp/server.py --zx "<ZX_INSTALL_DIR>/bin/zx.exe" --root "<MEDIA_DIR>" --out "<OUTPUT_DIR>"
```

Only grant `--root` access to the media folder you intend your assistant to inspect.
