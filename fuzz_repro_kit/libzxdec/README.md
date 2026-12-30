# Public `libzxdec` (C++20 Multi-Core SIMD 6-Format Decoder) Fuzzing Kit

This directory provides an Apache-2.0 `libFuzzer` harness (`fuzz_libzxdec_all6.cpp`) and one-command Linux Clang `ASan + UBSan + LSan` runner (`repro_libzxdec_clang.sh`) targeting the production `libzxdec` C++20 SIMD decoder across all six public ZX formats:

- **ZXI**: `zxdec_probe_bytes`, `zxdec_open_memory`, metadata getters, full-image decode, and ROI + padded `row_stride` decode
- **ZXIL**: multi-layer, mipmap level size, and padded-stride decode
- **ZXF2**: multi-channel HDR `HALF`/`FLOAT`/`UINT` decode
- **ZXV1**: container frame decode, mastering metadata, and stateless `zxdec_video_decode_packet`
- **ZXRAW**: full-frame `u16` decode, linearization table query, and Half/Malvar RGB8 preview
- **ZXV3D**: `XY`/`XZ`/`YZ` orthogonal slice decode and full-volume decode with oversized output buffer validation

## One-Command Replay + Smoke Fuzz (ASan + full UBSan + LSan)

```bash
chmod +x fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh
./fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh ./libzxdec 30
```

Pass `0` as the second argument for fixture-only strict replay without mutation. Any ASan, LSan, or UBSan violation terminates immediately (`-fno-sanitize-recover=all`, `halt_on_error=1`) with a non-zero exit code.

The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. See the [six-format summary](../../docs/libzxdec-fuzz-summary.md) for this run and the [C99 breakdown](../../docs/c99-fuzz-summary.md) for header probe counts.
