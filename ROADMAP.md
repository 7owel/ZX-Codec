# ZX-Codec Roadmap · 演进路线

[README](README.md) · [简体中文](README.zh-CN.md) · [Changelog](CHANGELOG.md)

## Current v2.2.2 Baseline · 当前 v2.2.2 基线

- **English**. The six-format Apache-2.0 decoder keeps C11 ABI 1 unchanged in `v2.2.2` (no new C functions added over `v2.2.0`, which introduced the three typed read functions for signed and unsigned 16-bit volumes, upgraded vendored Zstandard to `1.6.0`, and improved strip and tile reads, shared HDR anchors, and native video callbacks). The Windows suite has 4 native creative host plug-ins (Photoshop, DaVinci Resolve, Blender and Cinema 4D) plus Windows Shell and QuickLook integration. See the [changelog](CHANGELOG.md) for version-specific scope.
- **中文**。Apache-2.0 开源读库在 `v2.2.2` 保持 6 种格式与 C11 ABI 1 接口集不变（本版相对 `v2.2.0` 无新增 C 函数，支持有符号和无符号 16 位体数据的 3 个带样本类型读取函数首发于 `v2.2.0`，该版同时将内嵌 Zstandard 升级至 `1.6.0`，并改进条带与图块选区读取、HDR 锚点复用与原生视频回调）。Windows 套件包含 Photoshop、DaVinci Resolve、Blender、Cinema 4D 共 4 款原生创意宿主插件，另有 Windows 外壳和 QuickLook 集成。各版本范围见[变更记录](CHANGELOG.md)。

## In Progress & Planned · 后续规划

- **macOS & ARM64 Targets · macOS 与 ARM64 平台**: Native Apple Silicon (`macosx_11_0_arm64`) and Linux ARM64 (`manylinux_2_28_aarch64`) wheels, desktop packages, and hardware-verified NEON test matrices are under development.
- **OpenImageIO & FFmpeg Ecosystem · OpenImageIO 与 FFmpeg 生态适配**: Upstream-clean integration paths built directly on Apache-2.0 `libzxdec` (`examples/oiio_contract_adapter.hpp` and `examples/ffmpeg_contract_adapter.hpp`) for OpenImageIO plugins and FFmpeg (`--enable-version3`).
- **Intra-Frame & Inter-Frame Evolution · 帧内与帧间压缩演进**: Continued compression efficiency and decode throughput improvements across still imagery, multi-channel float HDR, 3D volumes, and video workflows.
- **Extended Hardware & Cloud Verification · 更多硬件与云端复测**: Broader physical host matrices, long-duration multi-camera endurance runs, and additional cloud GPU training benchmarks.
