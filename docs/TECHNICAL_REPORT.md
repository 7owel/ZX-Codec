# ZX-Codec 1.0 Technical Report

[Back to Home](../README.md) · [Full Benchmarks](BENCHMARKS.md) · [简体中文](TECHNICAL_REPORT.zh-CN.md)

This technical report documents the wire layouts, tile/strip indexing, prediction residuals, `companion v2` HTTPS `206` selective range-slicing protocol, and zero-reallocation pinned-memory multi-camera ring buffer across the ZX-Codec 1.0 format family (`ZXI`, `ZXIL`, `ZXF2`, `ZX-RAW`, `ZXV1`), together with controlled benchmarks and unfavorable regimes across four cloud CPU architectures, NVIDIA A100-40GB, RTX 5080, and desktop creative hosts.

- **Download English PDF (4-page A4)**: [ZX-Codec-1.0-Technical-Report.pdf](ZX-Codec-1.0-Technical-Report.pdf)
- **Read Online (English Web Edition)**: [https://7owel.github.io/ZX-Codec/report/](https://7owel.github.io/ZX-Codec/report/)
- **Download Chinese PDF (4-page A4)**: [ZX-Codec-1.0-Technical-Report.zh-CN.pdf](ZX-Codec-1.0-Technical-Report.zh-CN.pdf)
- **Read Online (Chinese Web Edition)**: [https://7owel.github.io/ZX-Codec/report/zh.html](https://7owel.github.io/ZX-Codec/report/zh.html)

For academic or engineering citation metadata, see [`CITATION.cff`](../CITATION.cff) (`v1.0.0`).
