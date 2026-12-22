# ZX-Codec Roadmap · 演进路线

[README](README.md) · [简体中文](README.zh-CN.md) · [Changelog](CHANGELOG.md)

## Current v2.0.0 Baseline · 当前 v2.0.0 基线

- **English**: `v2.0.0` ships prebuilt Python wheels for Windows x64 (`win_amd64`) and Linux x86-64 (`manylinux_2_28_x86_64`), the Windows x64 desktop suite installer with 7 creative host plug-ins, standalone zero-dependency offline exporters for Windows x64 and Linux x86-64, the Apache-2.0 pure-scalar C99 reference decoder (`reference/zxi_c99/`), reproducible fuzzing corpus (`fuzz_repro_kit/`), and the local stdio MCP adapter (`zx-mcp/`). Release wheel installation and public API isolation are verified automatically via `.github/workflows/verify-wheels.yml`.
- **中文**：`v2.0.0` 正式提供 Windows x64（`win_amd64`）与 Linux x86-64（`manylinux_2_28_x86_64`）双平台 Python 预编译包、覆盖 7 款创意宿主的 Windows x64 桌面套件安装器、Windows x64 与 Linux x86-64 零依赖独立离线导出器、Apache-2.0 纯标量 C99 参考解码器（`reference/zxi_c99/`）、可复现模糊测试集（`fuzz_repro_kit/`）与本地 stdio MCP 适配器（`zx-mcp/`）。pip 安装与公开接口边界由 `.github/workflows/verify-wheels.yml` 自动校验。

## In Progress & Planned · 后续规划

- **macOS & ARM64 Targets · macOS 与 ARM64 平台**：Native Apple Silicon (`macosx_11_0_arm64`) and Linux ARM64 (`manylinux_2_28_aarch64`) wheels and desktop packages are under development.
- **OpenImageIO & FFmpeg Ecosystem · OpenImageIO 与 FFmpeg 生态适配**：Clean integration paths for OpenImageIO plug-ins and updated FFmpeg bridge support for ZX-Codec `v2.0.0` are planned after the `v2.0.0` baseline stabilizes.
- **Intra-Frame & Inter-Frame Evolution · 帧内与帧间压缩演进**：Continued compression efficiency and decode throughput improvements across still imagery, multi-channel float HDR, 3D volumes, and video workflows.
- **Extended Hardware & Cloud Verification · 更多硬件与云端复测**：Broader physical host matrices, long-duration multi-camera endurance runs, and additional cloud GPU training benchmarks.
