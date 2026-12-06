# ZX roadmap · 后续验证

[v1.0.1](README.md) · [简体中文](README.zh-CN.md)

Sealed native libraries for all four platform/architecture targets (Windows x64, Linux x86-64, Linux ARM64, macOS Apple Silicon; reused byte-for-byte in `1.0.1`) passed pre-release private hosted validation on Apple M2 Pro, Arm Neoverse-N2, AMD EPYC 7763, and Intel Xeon Platinum 8573C, and are verified publicly via `.github/workflows/verify-wheels.yml` on release or manual dispatch. On Windows, the 1.0.0 ZXF2 reader fetched depth and normals from a GitHub asset CDN in four TLS 1.3 HTTPS 206 range requests (after two signed-URL API calls) and matched every float bit. Local Windows 11 + RTX 5080 verification covered Photoshop 2026, After Effects 2025 (7-fixture import and template enumeration), DaVinci Resolve 21.2 (SDK preloaded 4K writes and MOV import), Blender 5.2/5.3 headless AOV reads, ALOHA four-camera seek and training, three ViT-B/16 training arenas, and 40/40 ComfyUI offline tests (including RTX 5080 CUDA round-trips) with the `1.0.1` Core SDK FFmpeg bridge libraries.

四个平台/架构组合的封存原生库（Windows x64、Linux x86-64、Linux ARM64、macOS Apple Silicon；`1.0.1` 轮子逐字节沿用）已在发布前私有云主机验收中于 Apple M2 Pro、Arm Neoverse-N2、AMD EPYC 7763 与 Intel Xeon Platinum 8573C 全部通过，公仓正式发布或手动触发时由 `.github/workflows/verify-wheels.yml` 自动复验。Windows 1.0.0 经两次签名地址 API 解析后，从 GitHub 附件 CDN 通过四次 TLS 1.3 HTTPS 206 读齐 ZXF2 深度和法线，全部浮点值逐位一致。本机 Windows 11 + RTX 5080 已完成 Photoshop 2026、After Effects 2025（7 类导入与模板枚举）、DaVinci Resolve 21.2（SDK 预载 4K 写出与 MOV 导入）、Blender 5.2/5.3 无头多通道读取、ALOHA 四机位寻帧与训练、三大 ViT-B/16 训练场及 `1.0.1` Core SDK FFmpeg 桥接库与 ComfyUI 40/40 离线实测（含 RTX 5080 CUDA 往返）。

A same-protocol `1.0.x` cloud A100 re-run (replacing the historical `0.6.0` reference figures), After Effects dual-PCM/live-playback automation, authenticated private S3 billing invoices, multi-hour 4K camera-array endurance runs, macOS Lightroom Classic host runs, and physical SSE2-only legacy CPUs remain future verification items.

采用 `1.0.x` 正式轮子的同协议云端 A100 复测（替代历史 `0.6.0` 参考数）、After Effects 双轨 PCM/实时回放自动核验、带鉴权的私有 S3 实际账单、连续数小时的多机位 4K 原片长跑、macOS 端 Lightroom Classic 宿主实操及仅支持 SSE2 的旧款物理 CPU 仍留待后续验证。

[Measurements](docs/BENCHMARKS.md) · [实测与适用范围](docs/BENCHMARKS.zh-CN.md)
