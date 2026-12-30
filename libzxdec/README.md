# libzxdec

High-speed, multi-core, runtime-SIMD C++20 pure decoder library with a stable C11 ABI (`zxdec/zxdec.h`) and header-only C++20 RAII wrapper (`zxdec/zxdec.hpp`) for the six public ZX formats:

- **ZXI** — `ZXI27S` reads 8/16-bit RGB or RGBA and 16-bit Gray. Standalone `ZXTI` reads 8-bit RGB. Store 10/12-bit values in 16-bit channels. The Gray display window can declare `valid_bits` of 10 or 12. Native `D=10` (e.g. `rgb10.zxi`) returns `ZXDEC_ERR_UNSUPPORTED` here and is decoded by [the C99 reference](../reference/zxi_c99/). Supports ROI, ICC and applicable display metadata.
- **ZXIL** (`ZXIL` v1, v2, v2.2) — Layered tiled images (public whitelist modes `0..2`, `8..11`, `16`, `32..36`, and `45` exact cross-page copy), mipmap pyramids, ICC, CICP/window, edit tree, ROI
- **ZXF** (`ZXF2`, legacy `ZXF1` returns `ZXDEC_ERR_UNSUPPORTED`) — Multi-channel HDR/EXR-compatible `HALF` (FP16), `FLOAT` (FP32), and `UINT` (UINT32) images, channel selection, plane batching with shared-anchor reuse, ancillary EXR attributes
- **ZXV1** (`ZXV1` / QuickTime MOV) — Lossless broadcast/VFX video frames & containers (stateless packet decode, container random access, multi-core batch decode, mastering timecode/reel, interleaved PCM). Native `ZXV1INT` callbacks can access clips larger than 2 GiB. The MOV callback path still buffers the container and has a 2 GiB limit.
- **ZXRAW** (`ZXRW` v1/v2/v3) — Full-frame or rectangular sensor reads, optional DNG linearization table and Half/Malvar RGB8 preview. Full reads preflight all strip modes. Crops check and decode only intersecting strips, using original sensor coordinates before orientation or linearization.
- **ZXV3D** (`.z3` / `.zxv3d`) — Single-file industrial and research volumes. Unsigned 16-bit B48, B64, B48solo and B48root, plus signed 16-bit B48. Overlapping ROIs share brick decoding. Memory and mapped-file reads dispatch the requested bricks in one parallel pass. Callback reads reuse workers across batches within a call and stage at most 8 MiB of brick data at a time.

## Design Guarantees

- **Pure Decoder Only**: Zero encoder code or compression symbols (including zero `ZSTD_compress*` and zero `LZ4_compress*`).
- **Compile-Time Public Whitelist**: Non-public layouts, legacy grouped modes (`ZXIL 20/21/22`, `ZXRAW 0/9/12`), 16-bit low-precision float single-stream channels, and unsupported `ZXV3D` sample/layout combinations return `ZXDEC_ERR_UNSUPPORTED`.
- **RAW capacity**. Supply at least `width * height * channels` tightly packed **elements** to `zxdec_raw_read_u16`. For padded rows, `zxdec_read_image` takes **bytes**. A zero stride selects `tight = width * channels * 2`. Otherwise supply a stride of at least `tight` and capacity of at least `(height - 1) * stride + tight`.
- **Runtime SIMD Dispatch**: Supports AVX2, AVX-512, PCLMUL, and ARM64 NEON with automatic runtime detection and `ZX_FORCE_SIMD=scalar` fallback parity.
- The **frozen C ABI v1 (47 exported symbols)** is declared in [zxdec.h](include/zxdec/zxdec.h) and listed in the Windows [export table](exports/libzxdec.def) and Linux [version script](exports/libzxdec.map). The example adapters demonstrate the OpenImageIO and FFmpeg API contracts.
- **Windows DLL**. The reader does not require a static PE TLS directory or network imports.

## Reading signed and unsigned volumes in 2.2.0

ABI 1 retains all 44 earlier C11 entry points, their signatures and the existing structure layouts. Three additional functions accept a sample type and a destination measured in bytes.

| Function | Output order |
| --- | --- |
| `zxdec_volume_read_full_typed` | Z, Y, X with X fastest |
| `zxdec_volume_read_slice_typed` | XY returns Y, X. XZ returns Z, X. YZ returns Z, Y. |
| `zxdec_volume_read_rois_typed` | Contiguous Z, Y, X blocks in request order, including overlaps and duplicates |

First call `zxdec_get_info`. Pass its `sample_type` unchanged, either `ZXDEC_SAMPLE_U16` (2) or `ZXDEC_SAMPLE_I16` (6). Both use two native-endian bytes per sample. Signed values are two’s complement without a display transform or offset. The file tag `0x101` selects signed B48. `zxdec_volume_info.kind` remains 1 for both B48 sample types.

The original `uint16_t*` functions accept only unsigned volumes. A type mismatch returns `ZXDEC_ERR_UNSUPPORTED` before touching the destination. For a matching type, short capacity returns `ZXDEC_ERR_BUFFER_TOO_SMALL`. Bytes beyond the output region are unchanged on success. Discard the buffer after a decode failure. A caller using new functions needs 2.2.0 or later at runtime.

## Licensing & Ecosystem Compatibility

- **Apache License 2.0**: `libzxdec` is licensed under the Apache License, Version 2.0 (see `LICENSE` and `NOTICE`).
- **[FFmpeg integration](https://ffmpeg.org/doxygen/trunk/md_LICENSE.html) (`--enable-version3` Required)**: The Apache License 2.0 is **incompatible** with FFmpeg's default `LGPL-2.1` and `GPL-2` configurations. Upstream FFmpeg builds that link `libzxdec` **must** enable `--enable-version3` (selecting `LGPL-3.0` or `GPL-3.0`).
- **Adobe DNG Technology** (zero Adobe DNG SDK code, see [NOTICE](NOTICE)): This product includes DNG technology under license by Adobe. The [Adobe patent license](https://helpx.adobe.com/camera-raw/digital-negative.html) applies to DNG-compliant reading or writing and excludes implementations of other formats, including `.zxraw` itself.

  Adobe’s public DNG Specification Patent License requires this attribution. It implies no Adobe endorsement, certification or partnership.

## Build (Standalone)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

To build against system libzstd, liblz4 and SIMDe instead of the vendored `third_party/` copies, configure with `-DZXDEC_USE_SYSTEM_DEPS=ON` (this enables `-DZXDEC_USE_SYSTEM_ZSTD=ON -DZXDEC_USE_SYSTEM_LZ4=ON`, requires external `simde/x86/avx2.h`, `zstd.h`, `lz4.h`, and external `libzstd`/`liblz4` libraries without falling back to `third_party/`, and skips building the vendored entropy object). Individual overrides `-DZXDEC_USE_SYSTEM_ZSTD=ON` and `-DZXDEC_USE_SYSTEM_LZ4=ON` remain available. Set `CMAKE_PREFIX_PATH` or `ZXDEC_SIMDE_DIR` if system headers or libraries are outside standard include/library search paths. System builds use the versions supplied by the platform. The default (`-DZXDEC_USE_SYSTEM_DEPS=OFF`) build includes the vendored 1.6.0 Zstd and 1.12.0 LZ4 decompressors.

## CLI Benchmark & Verification Tool

```bash
./build/zxdec-bench --threads 1 --iters 5 --verify-sha256 --dir tests/fixtures
./build/zxdec-bench --threads 4 --iters 5 --verify-sha256 --dir tests/fixtures
```
