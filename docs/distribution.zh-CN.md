# 分发与许可 · Distribution and licensing

本页明确 ZX-Codec `v1.0.1` 四类交付物的适用许可、再分发与签名校验状态：

1. **公开规范、参考实现与脚本（Apache-2.0）**：双语位级格式规范（`docs/specs/`）、公开测试向量与校验脚本（`samples/`）、跨平台条带参考实现（[`reference/zxi-strip`](../reference/zxi-strip/README.zh-CN.md)）、FFmpeg 8.0.1 集成补丁（[`reference/ffmpeg`](../reference/ffmpeg/README.zh-CN.md)）及 ComfyUI 节点脚本均采用仓库根目录的 [Apache-2.0 许可](../LICENSE)。
2. **预编译原生二进制与插件（闭源免费使用）**：四平台 Python 轮子（`zx-codec`）、Core SDK、桌面工具（`ZX Viewer`、`ZX Player`、QuickLook 插件）及创作宿主第三方社区插件以闭源预编译二进制形式提供。个人、学术及商业创作/训练工作流可免费下载与使用；在完整保留原始安装包、`THIRD_PARTY_NOTICES.txt` 与全部第三方许可文件的前提下允许未修改原包再分发；生产编码引擎源码及相关商业二次封装权益由版权方（Xie Zheng / 7owel）保留。
3. **第三方开源组件与宿主 SDK 声明**：各压缩包内均随附与实际链接组件一致的 `THIRD_PARTY_NOTICES.txt` 及上游原始许可文本（含 Zstandard、libdeflate、LZ4、SIMDe 与对应宿主 SDK 声明）。
4. **演示样片（`zx-showcase-samples.zip`）**：仅限用于评估、学习与本机功能验收；软件许可不单独授予样片媒体的商业再授权。
5. **完整性校验与代码签名状态**：当前 Windows 可执行件与 DLL 不含 Authenticode 商业代码签名，macOS ARM64 二进制采用 ad-hoc 签名（未做 Apple 公证）。请一律使用对应版本发行页的 `SHA256SUMS.txt` 逐件核验摘要。

[English](distribution.md)
