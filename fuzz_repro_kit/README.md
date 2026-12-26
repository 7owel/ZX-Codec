# ZX-Codec C99 Reference Decoder (reference/zxi_c99) Public Fuzzing Reproduction Kit

This kit contains only Apache-2.0 licensed harnesses, strict zero-skip corpus replayers, and the minimized seed corpus for the public single-threaded scalar C99 reference decoder `zx_zxi_ref.c`. No proprietary SDK code, encoder code, or unreleased internal files are included.

## Prerequisites (Linux x86_64 / ARM64)
- `clang` with `libFuzzer`, `ASan`, and `UBSan` runtimes (`sudo apt-get install clang libzstd-dev`)
- Public `reference/zxi_c99/` directory containing `zx_zxi_ref.c` and `zx_zxi_ref.h`

## One-Command Replay + Smoke Fuzz (ASan + full UBSan + LSan)
```bash
chmod +x repro_linux_clang.sh
./repro_linux_clang.sh /path/to/reference/zxi_c99 10
```

Set the second argument to `0` for strict zero-skip corpus replay only. Any ASan, LSan, or UBSan violation aborts immediately (`-fno-sanitize-recover=all`, `halt_on_error=1`) with a non-zero exit code.
