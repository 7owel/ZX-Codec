# ZX-Codec 1.0 技术白皮书

[返回中文首页](../README.zh-CN.md) · [完整实测表](BENCHMARKS.zh-CN.md) · [English](TECHNICAL_REPORT.md)

本报告系统阐述 ZX-Codec 1.0 格式家族（无损工作格式 `ZXI`、`ZXIL`、`ZXF2`、`ZX-RAW`、`ZXV1 Straight16`，以及近无损 `Grade444` 与有损选片 `ZX-Photo`）的容器字节布局、预测与分块索引机制、`companion v2` 公网 HTTPS `206` 分段读取协议、主存锁页双缓冲预取设计，以及在四个平台/架构组合、历史 `0.6.0` 云端 A100 参考工况与本地 RTX 5080 / 创作宿主上的实测数据与不占优边界。

- **下载中文排版 PDF（4 页 A4）**：[ZX-Codec-1.0-Technical-Report.zh-CN.pdf](ZX-Codec-1.0-Technical-Report.zh-CN.pdf)
- **在线网页直读版（中文）**：[https://7owel.github.io/ZX-Codec/report/zh.html](https://7owel.github.io/ZX-Codec/report/zh.html)
- **下载英文排版 PDF（4 页 A4）**：[ZX-Codec-1.0-Technical-Report.pdf](ZX-Codec-1.0-Technical-Report.pdf)
- **在线网页直读版（英文）**：[https://7owel.github.io/ZX-Codec/report/](https://7owel.github.io/ZX-Codec/report/)

如需在学术论文或工程报告中引用本项目，请参考仓库根目录的 [`CITATION.cff`](../CITATION.cff)（版本 `v1.0.1`）。
