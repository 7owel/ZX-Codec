# ZXI Striped Lossless Reference (`zxi-strip`)

[中文说明](#中文说明) · [Format Spec](../../docs/specs/SPEC-ZXI-ZXIL.md)

Standalone cross-platform C++20 CMake reference implementation for striped lossless `ZXI` (`ZXI27S`) encoding, region-of-interest (ROI) decoding, and sample/ICC verification. Tested automatically in GitHub Actions across Windows x64, Ubuntu x64, and macOS ARM64.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The test suite generates 8-, 10-, and 16-bit RGB and RGBA TIFF inputs, verifies bit-exact full-image and cross-stripe ROI roundtrips, preserves hidden RGB values under zero alpha, and checks all host-supported SIMD paths (`scalar`, `avx2`, `avx512bw`).

---

## 中文说明

独立跨平台 C++20 CMake 无损条带 `ZXI`（`ZXI27S`）参考实现，包含编码、局部矩形（ROI）按需解码及像素与 ICC 逐字节校验，由 GitHub Actions 在 Windows x64、Ubuntu x64 与 macOS ARM64 上自动编译测试。
