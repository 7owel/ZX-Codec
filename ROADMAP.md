# ZX-Codec Roadmap · 演进路线

[README](README.md) · [简体中文](README.zh-CN.md) · [Changelog](CHANGELOG.md)

## Current v2.1.1 Baseline · 当前 v2.1.1 基线

- **English**: `v2.1.1` builds on the standalone Apache-2.0 multi-core C++20 pure decoder library (`libzxdec/`) covering all 6 public ZX formats with runtime AVX2/AVX-512/NEON dispatch, locked C11 ABI 1, `LZ4 v1.12.0`, CMake `install()`/`find_package`/`pkg-config`, zero static vendored symbol leaks (`Linux nm = 0`, `Windows dumpbin = 0`), full 6-format bit-level specifications (`docs/specs/` + `verify_specs.py`), symmetric pure C++ OpenEXR/FFV1 reproduction (`repro_fair_cpp/`), continuous 6-format `libzxdec` fuzzing CI (`287.05M` zero-crash runs in `docs/libzxdec-fuzz-summary.md`), and zero-compile 60-second `zxdec-bench` kits alongside prebuilt Python wheels (`win_amd64` + `manylinux_2_28_x86_64`), the Windows x64 desktop suite installer with 5 clean native host plug-ins (Adobe Photoshop `ZXI.8bi`, DaVinci Resolve `ZXV1.dvcp`, Blender, Cinema 4D, and QuickLook), standalone zero-dependency offline exporters, and the C99 reference decoder (`reference/zxi_c99/`).
- **中文**：`v2.1.1` 在独立 Apache-2.0 多核 C++20 全 6 格式纯解码库（`libzxdec/`，运行时 AVX2/AVX-512/NEON 分发与稳定 C11 ABI 1）基础上，完成 `LZ4 v1.12.0` 升级、CMake `install()`/`find_package`/`pkg-config` 集成、双平台静态库零符号泄漏（Linux `nm = 0`、Windows `dumpbin = 0`）、全部 6 格式位级规范与校验器（`docs/specs/` 与 `verify_specs.py`）、对称纯 C++ OpenEXR/FFV1 基准套件（`repro_fair_cpp/`）、持续 6 格式 `libzxdec` Fuzz CI（`2.87` 亿次零崩溃，见 `docs/libzxdec-fuzz-summary.md`）以及双端 60 秒免编译 `zxdec-bench` 复现包，并同步提供 Windows/Linux 双平台 Python 预编译包、搭载 5 款清白原生宿主插件的 Windows x64 桌面套件安装器、双端零依赖离线导出器与 C99 纯标量参考解码器（`reference/zxi_c99/`）。

## In Progress & Planned · 后续规划

- **macOS & ARM64 Targets · macOS 与 ARM64 平台**: Native Apple Silicon (`macosx_11_0_arm64`) and Linux ARM64 (`manylinux_2_28_aarch64`) wheels, desktop packages, and hardware-verified NEON test matrices are under development.
- **OpenImageIO & FFmpeg Ecosystem · OpenImageIO 与 FFmpeg 生态适配**: Upstream-clean integration paths built directly on Apache-2.0 `libzxdec` (`examples/oiio_contract_adapter.hpp` and `examples/ffmpeg_contract_adapter.hpp`) for OpenImageIO plugins and FFmpeg (`--enable-version3`).
- **Intra-Frame & Inter-Frame Evolution · 帧内与帧间压缩演进**: Continued compression efficiency and decode throughput improvements across still imagery, multi-channel float HDR, 3D volumes, and video workflows.
- **Extended Hardware & Cloud Verification · 更多硬件与云端复测**: Broader physical host matrices, long-duration multi-camera endurance runs, and additional cloud GPU training benchmarks.
