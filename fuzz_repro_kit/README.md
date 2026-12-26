# ZX-Codec Public Fuzzing Reproduction Kit

This kit contains only Apache-2.0 licensed fuzzing harnesses, strict zero-skip corpus replayers, and seed inputs for ZX-Codec's open-source decoders. No proprietary SDK code, encoder code, or unreleased internal files are included.

## 1. Production C++20 SIMD 6-Format Decoder (`libzxdec`)

See [`libzxdec/README.md`](libzxdec/README.md) for the multi-format libFuzzer harness covering all six public ZX formats (`ZXI`, `ZXIL`, `ZXF2`, `ZXV1`, `ZXRAW`, `ZXV3D`), metadata queries, ROI/stride boundaries, and stateless packet decode under Clang `ASan + full UBSan + LSan`:

```bash
chmod +x libzxdec/repro_libzxdec_clang.sh
./libzxdec/repro_libzxdec_clang.sh ../libzxdec 30
```

## 2. Single-Threaded C99 Reference Decoder (`reference/zxi_c99`)

### Prerequisites (Linux x86_64 / ARM64)
- `clang` with `libFuzzer`, `ASan`, and `UBSan` runtimes (`sudo apt-get install clang libzstd-dev`)
- Public `reference/zxi_c99/` directory containing `zx_zxi_ref.c` and `zx_zxi_ref.h`

### One-Command Replay + Smoke Fuzz (ASan + full UBSan + LSan)
```bash
chmod +x repro_linux_clang.sh
./repro_linux_clang.sh ../reference/zxi_c99 10
```

Set the second argument to `0` for strict zero-skip corpus replay only. Any ASan, LSan, or UBSan violation aborts immediately (`-fno-sanitize-recover=all`, `halt_on_error=1`) with a non-zero exit code.
