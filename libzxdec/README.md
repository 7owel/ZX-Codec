# libzxdec

High-speed, multi-core, runtime-SIMD C++20 pure decoder library with a stable C11 ABI (`zxdec/zxdec.h`) and header-only C++20 RAII wrapper (`zxdec/zxdec.hpp`) for the six public ZX formats:

- **ZXI** (`ZXI27S` / `ZXTI`) — Still lossless RGB/RGBA/Gray 8-bit & 16-bit images, ICC, CICP/display window, ROI
- **ZXIL** (`ZXIL` v1, v2, v2.2) — Layered tiled images (public whitelist modes `0..2`, `8..11`, `16`, `32..36`, and `45` exact cross-page copy), mipmap pyramids, ICC, CICP/window, edit tree, ROI
- **ZXF** (`ZXF2`, legacy `ZXF1` returns `ZXDEC_ERR_UNSUPPORTED`) — Multi-channel HDR/EXR-compatible `HALF` (FP16), `FLOAT` (FP32), and `UINT` (UINT32) images, channel selection, plane batching, ancillary EXR attributes
- **ZXV1** (`ZXV1` / QuickTime MOV) — Lossless broadcast/VFX video frames & containers (stateless packet decode, container random access, multi-core batch decode, mastering timecode/reel, interleaved PCM)
- **ZXRAW** (`ZXRW` v1/v2/v3) — Lossless camera sensor RAW (full-frame `u16` decode, DNG linearization table, and Half/Malvar RGB8 preview, while partial sub-rectangle crops and legacy modes `0/9/12` return `ZXDEC_ERR_UNSUPPORTED`)
- **ZXV3D** (`ZXD3`, public profiles `B48`/`B64`/`B48solo`/`B48root`, `kind 1..4`) — Lossless 16-bit 3D CT volumetric decode (ROI batch, XY/XZ/YZ slices, full volume, CRC32 integrity verification)

## Design Guarantees

- **Pure Decoder Only**: Zero encoder code or compression symbols (including zero `ZSTD_compress*` and zero `LZ4_compress*`).
- **Compile-Time Public Whitelist**: Non-public layouts, legacy grouped modes (`ZXIL 20/21/22`, `ZXRAW 0/9/12`), `ZXRAW` partial sub-rectangle cropping, 16-bit low-precision float single-stream channels, and non-public `ZXV3D` layouts (`kind 0`, `5..7`) are physically excluded at compile time and return `ZXDEC_ERR_UNSUPPORTED`.
- **Runtime SIMD Dispatch**: Supports AVX2, AVX-512, PCLMUL, and ARM64 NEON with automatic runtime detection and `ZX_FORCE_SIMD=scalar` fallback parity.
- **Stable C11 ABI**: Locked via `exports/libzxdec.def` (Windows) and `exports/libzxdec.map` (POSIX) for direct OpenImageIO (`ImageInput`) and FFmpeg (`AVCodec`/`AVFormat`) integration.
- **Zero PE TLS & Zero Network Imports**: Safe for dynamic plugin loading in DCC/VFX/broadcast hosts.

## Licensing & Ecosystem Compatibility

- **Apache License 2.0**: `libzxdec` is licensed under the Apache License, Version 2.0 (see `LICENSE` and `NOTICE`).
- **FFmpeg Integration (`--enable-version3` Required)**: The Apache License 2.0 is **incompatible** with FFmpeg's default `LGPL-2.1` and `GPL-2` configurations. Upstream FFmpeg builds that link `libzxdec` **must** enable `--enable-version3` (selecting `LGPL-3.0` or `GPL-3.0`).
- **Adobe DNG Technology** (zero Adobe DNG SDK code, see [NOTICE](NOTICE)): This product includes DNG technology under license by Adobe.

## Build (Standalone)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## CLI Benchmark & Verification Tool

```bash
./build/zxdec-bench --threads 1 --iters 5 --verify-sha256 --dir tests/fixtures
./build/zxdec-bench --threads 4 --iters 5 --verify-sha256 --dir tests/fixtures
```
