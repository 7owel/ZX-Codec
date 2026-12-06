# ZX change history · 版本记录

## v1.0.1

[Release notes in English and Chinese · 中英发行说明](RELEASE_NOTES_BILINGUAL.md)

## v1.0.0

[v1.0.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0) · [v1.0.0 PyPI](https://pypi.org/project/zx-codec/1.0.0/)

---

## Archived pre-1.0 engineering milestones · 历史工程记录（旧 Release 已归档）

> Note: Pre-1.0 GitHub Releases (`v0.7.0`, `v0.6.1`) have been archived. Historical Python references to `pyzx 0.5.0` refer to the legacy ZX Codec wheel prior to renaming the distribution to `zx-codec` (import `zxcodec`), distinct from the quantum-computing `pyzx` package on PyPI.
>
> 说明：1.0 之前的旧 Release（`v0.7.0`、`v0.6.1`）已归档。历史记录中的 `pyzx 0.5.0` 指更名前的 ZX Codec 早期 Python 轮子；现行发布包统一为 `zx-codec`（导入名 `zxcodec`），与 PyPI 同名量子计算包无关。

### v0.7.0 (archived pre-1.0)

- **中文**：Windows 总安装包引入宿主识别、官方图标与资源管理器刷新；Photoshop ZXI 0.5.2 支持两级栅格组、23 种混合模式与 FP32 平面重开；达芬奇 ZXV1 0.5.4 新增帧内并行与顺序单遍写出；Blender ZXF 0.5.3 新增多通道并行写入；Viewer/Player 启用 D3D11/Direct2D；旧 `pyzx 0.5.0` 原型验证四物理核热页缓存 CPU 数组/张量读取（该期历史基线不直接等同于现行 1.0.x 基准表）。
- **English**: Introduced Windows host auto-detection, icons, and Explorer refresh; Photoshop ZXI 0.5.2 added two-level raster groups, 23 blend modes, and FP32 reopen; Resolve ZXV1 0.5.4 added frame-parallel encoding; Blender ZXF 0.5.3 added parallel multi-channel writes; Viewer/Player moved to D3D11/Direct2D; legacy `pyzx 0.5.0` prototype measured four-core warm-cache CPU array/tensor reads (archived baseline; see `docs/BENCHMARKS.md` for current 1.0.x measurements).

### v0.6.1 (2026-12-04, archived pre-1.0)

- 建立单一 CMake 主干冷启动构建与 `docs/`、`reference/`、`samples/` 公开仓库结构；完成早期 `ZXIL v2 Compact` 两亿像素 4 核写入（`1.09 s`）、`ZXF2` 4K 11 通道 4 核读写与 `ZX-RAW` 17 款相机 Bayer 无损对比基线。
- Established the unified CMake cold-build layout and public `docs/`, `reference/`, and `samples/` tree alongside initial `ZXIL v2 Compact`, `ZXF2`, and 17-camera `ZX-RAW` Bayer baselines.
