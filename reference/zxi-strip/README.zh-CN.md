[English](README.md)


## 中文说明

独立跨平台 C++20 CMake 无损条带 `ZXI`（`ZXI27S`）参考实现，包含编码、局部矩形（ROI）按需解码及像素与 ICC 逐字节校验，由 GitHub Actions 在 Windows x64、Ubuntu x64 与 macOS ARM64 上自动编译测试。

**支持的 `ZXI27S` 条带族**：
- **Family `0`**：高位深 rANS 条带（8 / 10 / 16 位 RGB / RGBA 编解码）。
- **Family `1`**：`TW2` 8 位 RGB 条带（编解码，覆盖 scalar / AVX2 / AVX-512）。
- **Family `3`（tag `0`）**：无压缩字面 8 位 RGB / RGBA 条带（解码；直接互通 `samples/vectors/minimum.zxi`）。

Family `3` 的压缩子模式（tag `1`/`2`/`4`/`5`/`T`）与 16 位 Family `2` 需由完整编译版引擎（`zx` / `zx-codec`）处理。编解码双方均严格执行规范上限（单边不超过 `300,000` 像素，单条带解压不超过 `1 GiB`）。
