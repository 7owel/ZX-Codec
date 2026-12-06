# ZXI Striped Lossless Reference (`zxi-strip`)

[简体中文](README.zh-CN.md) · [Format Spec](../../docs/specs/SPEC-ZXI-ZXIL.md)

Standalone cross-platform C++20 CMake reference implementation for striped lossless `ZXI` (`ZXI27S`) encoding, region-of-interest (ROI) decoding, and sample/ICC verification. Tested automatically in GitHub Actions across Windows x64, Ubuntu x64, and macOS ARM64.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The test suite generates 8-, 10-, and 16-bit RGB and RGBA TIFF inputs, verifies bit-exact full-image and cross-stripe ROI roundtrips, preserves hidden RGB values under zero alpha, and checks all host-supported SIMD paths (`scalar`, `avx2`, `avx512bw`).
