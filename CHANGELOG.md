# ZX-Codec Change History · 版本记录

## v2.0.0

- **GitHub Release**: [v2.0.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.0.0) · [v2.0.0 PyPI](https://pypi.org/project/zx-codec/2.0.0/)
- **English**: Unified Windows desktop suite installer (`ZX-Codec-Setup-2.0.0-win-x64.exe`), standalone zero-dependency offline exporter (`ZX-Codec-Exporter` for Windows x64 and Linux x86-64), dual-platform Python wheels (`win_amd64` and `manylinux_2_28_x86_64`), Apache-2.0 pure-scalar C99 reference decoder (`reference/zxi_c99/`) with reproducible ASan/UBSan/LSan fuzz kit (`fuzz_repro_kit/`), and Apache-2.0 local stdio MCP adapter (`zx-mcp/`). Published by ZhenXiang (Wuxi) Technology Co., Ltd.
- **中文**：整合版 Windows 桌面套件安装器（`ZX-Codec-Setup-2.0.0-win-x64.exe`）、零外部依赖独立离线导出器（Windows x64 与 Linux x86-64）、双平台 Python 预编译包（`win_amd64` 与 `manylinux_2_28_x86_64`）、Apache-2.0 纯标量 C99 参考解码器（`reference/zxi_c99/`）及可复现模糊测试包（`fuzz_repro_kit/`），并附带 Apache-2.0 本地 stdio MCP 适配器（`zx-mcp/`）。由帧象（无锡）科技有限公司发布。

## v1.0.1

- [v1.0.1 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1) · [v1.0.1 PyPI](https://pypi.org/project/zx-codec/1.0.1/)

## v1.0.0

- [v1.0.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0) · [v1.0.0 PyPI](https://pypi.org/project/zx-codec/1.0.0/)

---

## Archived pre-1.0 engineering milestones · 历史工程记录（旧 Release 已归档）

> Note: Pre-1.0 GitHub Releases (`v0.7.0`, `v0.6.1`) have been archived. Historical Python references to `pyzx 0.5.0` refer to the legacy ZX-Codec wheel prior to renaming the distribution to `zx-codec` (import `zxcodec`), distinct from the quantum-computing `pyzx` package on PyPI.
>
> 说明：1.0 之前的旧 Release（`v0.7.0`、`v0.6.1`）已归档。历史记录中的 `pyzx 0.5.0` 指更名前的 ZX-Codec 早期 Python 预编译包，现行发布包统一为 `zx-codec`（导入名 `zxcodec`），与 PyPI 同名量子计算包无关。

### v0.7.0 (archived pre-1.0)

- **中文**：Windows 总安装包引入宿主识别、官方图标与资源管理器刷新。Photoshop ZXI 0.5.2 支持两级栅格组、23 种混合模式与 FP32 平面重开。达芬奇 ZXV1 0.5.4 新增帧内并行与顺序单遍写出。Blender ZXF 0.5.3 新增多通道并行写入。Viewer/Player 启用 D3D11/Direct2D。旧 `pyzx 0.5.0` 原型验证四物理核热页缓存 CPU 数组/张量读取（该期历史基线不直接等同于现行基准表）。
- **English**: Introduced Windows host auto-detection, icons, and Explorer refresh. Photoshop ZXI 0.5.2 added two-level raster groups, 23 blend modes, and FP32 reopen. Resolve ZXV1 0.5.4 added frame-parallel encoding. Blender ZXF 0.5.3 added parallel multi-channel writes. Viewer/Player moved to D3D11/Direct2D. The legacy `pyzx 0.5.0` prototype measured four-core warm-cache CPU array/tensor reads (archived baseline).

### v0.6.1 (archived pre-1.0)

- **中文**：建立单一 CMake 主干冷启动构建与 `docs/`、`reference/`、`samples/` 公开仓库结构，完成早期 `ZXIL v2 Compact` 两亿像素 4 核写入、`ZXF2` 4K 11 通道 4 核读写与 `ZX-RAW` 17 款相机 Bayer 无损对比基线。
- **English**: Established the unified CMake cold-build layout and public `docs/`, `reference/`, and `samples/` tree alongside initial `ZXIL v2 Compact`, `ZXF2`, and 17-camera `ZX-RAW` Bayer baselines.
