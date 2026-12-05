# 格式规范、参考源码与仓库目录

[中文首页](../README.zh-CN.md) · [English](#english) · [验证说明](TESTING.zh-CN.md) · [完整实测表](BENCHMARKS.zh-CN.md) · [更新日志](../CHANGELOG.md)

## 仓库目录结构

- `README.zh-CN.md` / `README.md` — 项目定位、双通道快速安装、双层实测总览与 `v0.7.0` 下载入口
- `docs/TESTING*.md` 与 `docs/BENCHMARKS*.md` — 安装与命令行验证说明与完整实测表
- `docs/specs/` — 公开码流格式规范（中英双语）
- `docs/demo/` — 浏览器端 **ZX Studio 2.3**（Wasm）与 2.01 亿像素等比例耗时演示页
- `reference/zxi-strip/` — 跨平台 `ZXI` 条带无损 C++17 CMake 参考实现（Windows / Linux / macOS 三平台 CI 自动编译校验）
- `reference/ffmpeg/` — 面向 `FFmpeg 8.0.1` 的原生解复用与编解码桥接补丁说明
- `samples/` — `ZXI` / `ZXIL` / `ZXV1` 标准一致性测试向量与零依赖校验脚本（CI 自动核验）

## 格式规范

| 格式家族 | 规范文档 |
| --- | --- |
| `ZXI` 无损图像与 `ZXIL` 多层工作稿 | [中文](specs/SPEC-ZXI-ZXIL.zh-CN.md) · [English](specs/SPEC-ZXI-ZXIL.md) |
| `ZXV1` 全帧内剪辑与调色中间编码 | [中文](specs/SPEC-ZXV1.zh-CN.md) · [English](specs/SPEC-ZXV1.md) |
| `ZX-Photo` 有损自然摄影 | [中文](specs/SPEC-ZX-Photo.zh-CN.md) · [English](specs/SPEC-ZX-Photo.md) |

## 参考实现、样件校验与许可

- **跨平台参考源码**：[`reference/zxi-strip/`](../reference/zxi-strip/README.md) 提供独立可编译的 `ZXI` 无损条带编解码 CMake 工程与逐位回归测试；[`reference/ffmpeg/`](../reference/ffmpeg/README.md) 提供 `FFmpeg 8.0.1` 集成补丁。
- **公开样件与自动化 CI**：[`samples/`](../samples/README.md) 由 [Verify samples](../.github/workflows/verify-samples.yml) 自动校验；跨平台编译由 [ZXI cross-platform CI](../.github/workflows/ci-cross-platform.yml) 自动执行。
- **许可与分发范围**：详见 [分发与许可说明](distribution.md)。每个 Release 发行包均内置与实际链接对象一致的第三方许可原文。
- **问题反馈与学术引用**：请通过 [Issues](https://github.com/7owel/ZX-Codec/issues) 提交系统环境、版本号与复现步骤；引用元数据见 [CITATION.cff](../CITATION.cff)。

---

<a id="english"></a>

## English

[English Home](../README.md) · [Chinese Home](../README.zh-CN.md) · [Verification Guide](TESTING.md) · [Benchmarks](BENCHMARKS.md) · [Changelog](../CHANGELOG.md)

### Repository Layout

- `README.md` / `README.zh-CN.md` — Project overview, Quick Install channels, two-tier benchmarks, and `v0.7.0` downloads
- `docs/TESTING*.md` and `docs/BENCHMARKS*.md` — CLI verification guide and full benchmark tables
- `docs/specs/` — Bilingual bitstream format specifications
- `docs/demo/` — Browser **ZX Studio 2.3** (Wasm) and proportional 201 MP timing demo
- `reference/zxi-strip/` — Cross-platform `ZXI` lossless strip C++17 CMake reference implementation (tested across Windows, Linux, and macOS in CI)
- `reference/ffmpeg/` — Clean integration patch and notes for `FFmpeg 8.0.1`
- `samples/` — `ZXI` / `ZXIL` / `ZXV1` conformance test vectors and stdlib verifier (checked in CI)

### Format Specifications

| Format Family | Specification |
| --- | --- |
| `ZXI` lossless images and `ZXIL` layered workfiles | [English](specs/SPEC-ZXI-ZXIL.md) · [Chinese](specs/SPEC-ZXI-ZXIL.zh-CN.md) |
| `ZXV1` all-intra editing and grading intermediates | [English](specs/SPEC-ZXV1.md) · [Chinese](specs/SPEC-ZXV1.zh-CN.md) |
| `ZX-Photo` lossy photography | [English](specs/SPEC-ZX-Photo.md) · [Chinese](specs/SPEC-ZX-Photo.zh-CN.md) |

### Reference Code, Vectors, and Licensing

- **Reference source**: [`reference/zxi-strip/`](../reference/zxi-strip/README.md) provides a standalone cross-platform CMake build and bit-exact roundtrip test; [`reference/ffmpeg/`](../reference/ffmpeg/README.md) provides the `FFmpeg 8.0.1` integration patch.
- **Vectors and CI**: [`samples/`](../samples/README.md) is verified automatically by [Verify samples](../.github/workflows/verify-samples.yml); multi-OS C++ builds run in [ZXI cross-platform CI](../.github/workflows/ci-cross-platform.yml).
- **Licensing**: See [Distribution and Licensing](distribution.md#english). Every release archive bundles the third-party license texts matching its linked components.
- **Feedback and Citation**: Report issues via [Issues](https://github.com/7owel/ZX-Codec/issues) with package version, OS, and reproduction steps. See [CITATION.cff](../CITATION.cff) for citation metadata.
