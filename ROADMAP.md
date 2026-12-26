# ZX-Codec Roadmap · 演进路线

[README](README.md) · [简体中文](README.zh-CN.md) · [Changelog](CHANGELOG.md)

## Current v2.1.0 Baseline · 当前 v2.1.0 基线

- **English**: `v2.1.0` introduces the standalone Apache-2.0 multi-core C++20 pure decoder library (`libzxdec/`) covering all 6 public ZX formats with runtime AVX2/AVX-512/NEON dispatch and a locked C11 ABI, alongside prebuilt Python wheels for Windows x64 (`win_amd64`) and Linux x86-64 (`manylinux_2_28_x86_64`), the Windows x64 desktop suite installer with 5 clean native host plug-ins (Adobe Photoshop `ZXI.8bi`, DaVinci Resolve `ZXV1.dvcp`, Blender, Cinema 4D, and QuickLook), standalone zero-dependency offline exporters for Windows x64 and Linux x86-64, the public `ZX-Codec-Battery-CT-Full.z3` 3D volume sample verifiable directly with `libzxdec` (`zxdec-bench` CLI for full-volume decode benchmarks and the public C11 API for 3-axis slice and 3D ROI reads, full benchmark tables in `docs/benchmarks.md`), the Apache-2.0 pure-scalar C99 reference decoder (`reference/zxi_c99/`), and the reproducible fuzzing corpus (`fuzz_repro_kit/`). Release wheel installation and public API isolation are verified automatically via `.github/workflows/verify-wheels.yml`.
- **中文**：`v2.1.0` 正式开源 Apache-2.0 多核 C++20 全 6 格式纯解码库（`libzxdec/`，具备运行时 AVX2/AVX-512/NEON 分发与稳定 C11 ABI），并同步提供 Windows x64（`win_amd64`）与 Linux x86-64（`manylinux_2_28_x86_64`）双平台 Python 预编译包、搭载 5 款清白原生宿主插件（Adobe Photoshop `ZXI.8bi`、DaVinci Resolve `ZXV1.dvcp`、Blender、Cinema 4D 与 QuickLook）的 Windows x64 桌面套件安装器、Windows x64 与 Linux x86-64 零依赖独立离线导出器、公开 3D CT 体数据样片 `ZX-Codec-Battery-CT-Full.z3`（可直接通过开源 `libzxdec` 的 `zxdec-bench` 命令行验证全卷解码性能，并通过公开 C11 API 验证三轴切片与 3D ROI 随机读取，完整基准数据见 `docs/benchmarks.md`）、Apache-2.0 纯标量 C99 参考解码器（`reference/zxi_c99/`）与可复现模糊测试集（`fuzz_repro_kit/`）。pip 安装与公开接口边界由 `.github/workflows/verify-wheels.yml` 自动校验。

## In Progress & Planned · 后续规划

- **macOS & ARM64 Targets · macOS 与 ARM64 平台**: Native Apple Silicon (`macosx_11_0_arm64`) and Linux ARM64 (`manylinux_2_28_aarch64`) wheels, desktop packages, and hardware-verified NEON test matrices are under development.
- **OpenImageIO & FFmpeg Ecosystem · OpenImageIO 与 FFmpeg 生态适配**: Upstream-clean integration paths built directly on Apache-2.0 `libzxdec` (`examples/oiio_contract_adapter.hpp` and `examples/ffmpeg_contract_adapter.hpp`) for OpenImageIO plugins and FFmpeg (`--enable-version3`).
- **Intra-Frame & Inter-Frame Evolution · 帧内与帧间压缩演进**: Continued compression efficiency and decode throughput improvements across still imagery, multi-channel float HDR, 3D volumes, and video workflows.
- **Extended Hardware & Cloud Verification · 更多硬件与云端复测**: Broader physical host matrices, long-duration multi-camera endurance runs, and additional cloud GPU training benchmarks.
