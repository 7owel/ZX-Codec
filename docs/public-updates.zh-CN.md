# 格式规范、参考源码与仓库目录

[中文首页](../README.zh-CN.md) · [English](public-updates.md) · [验证说明](TESTING.zh-CN.md) · [完整实测表](BENCHMARKS.zh-CN.md) · [更新日志](../CHANGELOG.md)

## 仓库目录结构

- `README.zh-CN.md` / `README.md` — 项目定位、快速安装入口、分工况实测总览与 `v1.0.1` 下载入口
- `docs/TESTING*.md` 与 `docs/BENCHMARKS*.md` — 安装与验证说明、完整实测表及边界披露
- `docs/specs/` — 公开码流格式规范（中英双语，含 `ZXIL v2` 分块多图层规范）
- `docs/demo/` — 浏览器端 **ZX Studio 2.4**（WebAssembly）与 Photoshop 两亿像素实测保存回放页
- `reference/zxi-strip/` — 跨平台 `ZXI` 条带无损 C++20 CMake 参考实现（与 `samples/vectors/minimum.zxi` 及 `minimum16.zxi` 互通，Windows / Linux / macOS 三平台 CI 自动编译校验）
- `reference/ffmpeg/` — 面向 `FFmpeg 8.0.1` 的原生编解码/封装补丁与桥接头文件（配套 `v1.0.1 Core SDK`）
- `samples/` — `ZXI` / `ZXIL` / `ZXV1` 标准一致性测试向量与零依赖校验脚本（CI 自动核验）

## 格式规范

| 格式家族 | 规范文档 |
| --- | --- |
| `ZXI` 无损图像与 `ZXIL` 多层工作稿 | [简体中文](specs/SPEC-ZXI-ZXIL.zh-CN.md) · [English](specs/SPEC-ZXI-ZXIL.md) |
| `ZXV1` 全帧内剪辑与调色中间编码 | [简体中文](specs/SPEC-ZXV1.zh-CN.md) · [English](specs/SPEC-ZXV1.md) |
| `ZX-Photo` 有损自然摄影 | [简体中文](specs/SPEC-ZX-Photo.zh-CN.md) · [English](specs/SPEC-ZX-Photo.md) |

## 参考实现、样件校验与许可

- **跨平台参考源码**：[`reference/zxi-strip/`](../reference/zxi-strip/README.zh-CN.md) 提供独立可编译的 `ZXI` 无损条带编解码 CMake 工程、逐位回归与公开向量互通测试；[`reference/ffmpeg/`](../reference/ffmpeg/README.zh-CN.md) 提供 `FFmpeg 8.0.1` 集成补丁与三份 C ABI 头文件。
- **公开样件与自动化 CI**：[`samples/`](../samples/README.zh-CN.md) 由 [Verify samples](../.github/workflows/verify-samples.yml) 自动校验；跨平台编译由 [ZXI cross-platform CI](../.github/workflows/ci-cross-platform.yml) 自动执行。
- **许可与分发范围**：详见 [分发与许可说明](distribution.zh-CN.md)。每个 Release 发行包均内置与实际链接对象一致的第三方许可原文。
- **问题反馈与学术引用**：请通过 [Issues](https://github.com/7owel/ZX-Codec/issues) 提交系统环境、版本号与复现步骤；引用元数据见 [CITATION.cff](../CITATION.cff)。

---

Premiere Pro / After Effects 视频插件、Lightroom Classic 摄影插件及 Cinema 4D 图像适配器可从[下载表](../README.zh-CN.md#downloads)取得。

[English](public-updates.md)
