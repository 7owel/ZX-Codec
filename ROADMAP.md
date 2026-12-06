# ZX roadmap · 后续验证

[v1.0.0](README.md) · [简体中文](README.zh-CN.md)

All four 1.0.0 release wheels passed on architecture-matched hosted runners (Apple M2 Pro, Arm Neoverse-N2, AMD EPYC 7763, and Intel Xeon Platinum 8573C). The Windows 1.0.0 ZXF2 reader fetched depth and normals from a GitHub asset CDN in four TLS 1.3 HTTPS 206 range requests and matched every float bit. Local Windows 11 + RTX 5080 verification covered Photoshop 2026, After Effects 2025, DaVinci Resolve 21.2, Blender 5.2/5.3, ALOHA four-camera seek and training, and three ViT-B/16 training arenas using the 1.0.0 release binaries.

四个 1.0.0 发行 wheel 已在对应架构的云机（Apple M2 Pro、Arm Neoverse-N2、AMD EPYC 7763 与 Intel Xeon Platinum 8573C）上通过验证。Windows 1.0.0 从 GitHub 附件 CDN 通过四次 TLS 1.3 HTTPS 206 分段请求读齐 ZXF2 深度和法线，全部浮点值逐位一致。本机 Windows 11 + RTX 5080 已用 1.0.0 正式运行件完成 Photoshop 2026、After Effects 2025、DaVinci Resolve 21.2、Blender 5.2/5.3、ALOHA 四机位寻帧与训练以及三大 ViT-B/16 训练场实测。

Authenticated private S3 billing invoices, multi-hour 4K camera-array endurance runs, macOS Lightroom Classic host runs, and physical SSE2-only legacy CPUs remain future verification items.

带鉴权的私有 S3 实际账单、连续数小时的多机位 4K 原片长跑、macOS 端 Lightroom Classic 宿主实操及仅支持 SSE2 的旧款物理 CPU 仍留待后续验证。

[Measurements](docs/BENCHMARKS.md) · [实测与适用范围](docs/BENCHMARKS.zh-CN.md)
