# ZX-Codec Supported Formats, Recovery Matrix, and `libzxdec` C11 ABI Contract

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)  
**Scope:** Normative public format matrix referenced by `EULA-2026.12-v6` Section 2.4 (offline archive recovery), covering both the **Apache-2.0 open-source pure decoder (`libzxdec 2.1.x`, C11 ABI 1)** and the **standalone free offline exit tool (`ZX-Codec-Exporter`)**.  
**Mandatory Notice:** This product includes DNG technology under license by Adobe.

---

## 1. Six-Format Support Matrix: `libzxdec` (Apache-2.0) vs `ZX-Codec-Exporter` (Offline Exit)

Both tools are **pure read-only decoders** with zero encoder symbols and zero network access. `libzxdec` is the Apache-2.0 C++20/C11 library for embedding in open-source and commercial software (such as OpenImageIO, FFmpeg, and custom pipelines). `ZX-Codec-Exporter` is the standalone zero-install desktop/CLI recovery executable provided under `EULA-2026.12-v6` Section 2.4 so users can always export their own lawful archives back to standard open formats offline—including historical `v2.0.x` `.zxf` and `ZXF1` archives.

| Format | Extension(s) | `libzxdec` (Apache-2.0 Open Decoder) Whitelist & Limits | `ZX-Codec-Exporter` (Free Offline Exit Tool) Export Targets & Recovery Guarantees |
| :--- | :--- | :--- | :--- |
| **ZXI** | `.zxi` | `ZXI27S` and standalone `ZXTI`. 8/10/16-bit lossless Gray/RGB/RGBA (preserves RGB beneath `alpha == 0`), ICC, CICP/display window, ROI decode. | **PNG / TIFF**: bit-exact 8/16-bit pixels (including hidden RGB under `alpha == 0`), dimensions, channel order, bit depth, ICC, DPI, and display metadata. Does not guarantee byte-identical original pre-compression source container. |
| **ZXIL** | `.zxil` | `ZXIL` v1, v2, and v2.2 layered tiled documents. Compile-time public tile whitelist: modes `0..2`, `8..11`, `16`, `32..36`, and `45` (one-hop cross-page exact tile copy), mipmap pyramids, ICC, CICP/window, edit tree, ROI. Legacy grouped modes (`20/21/22`) and non-public v2.3 tile modes return `ZXDEC_ERR_UNSUPPORTED`. | **Per-layer PNG / TIFF directory + `manifest.json`**: decodes every layer independently and records dimensions, offsets, bit depth, channels, and per-layer SHA-256. Half-float layers widen to 32-bit float TIFF. Does not export host-specific non-destructive adjustment/mask effect trees (such as PSD adjustment graphs). |
| **ZXF** | `.zxf` | **`ZXF2` unified public profile**: `HALF` (FP16), `FLOAT` (FP32), and `UINT` (UINT32) channels, `kind = 0` constant, `kind = 2` UINT dictionary, `kind = 3` anchored (`submode 0, 5..14`), `kind = 4` fused planes, `kind = 7` single-stream (`layout 0/1/2`, including `MICRO1024`), channel selection, ROI, plane batching, and EXR attributes. **Rejects with `ZXDEC_ERR_UNSUPPORTED`**: legacy `ZXF1`, `v2.0.x` isolated per-plane coding (`kind = 1`, `kind = 3 submode 1..4`), zero-order float prediction, and non-public 16-bit low-precision float (`type = 3`, `kind = 6`). | **OpenEXR (`.exr`) / 32-bit float TIFF (`.tiff`)**: supports **both `ZXF2` and historical `ZXF1` / `v2.0.x` `.zxf` archives**. EXR export preserves all channels (`HALF`/`FLOAT`/`UINT`, widening legacy low-precision float channels to standard `FLOAT`), data/display windows, and EXR attributes bit-exact. 32-bit float TIFF exports primary Gray/RGB/RGBA channels as IEEE 754 `float32` (`SampleFormat = 3`) and refuses unrepresentable `UINT` channels. |
| **ZXRAW** | `.zxraw` | `ZXRW` v1/v2/v3 lossless Bayer and LinearRaw sensor frames: whitelisted strip modes `1..8`, `10`, `11`, `13`, full-frame `uint16_t` sensor decode, DNG linearization LUT (`zxdec_raw_linearize_u16`), and calibrated Half / Malvar RGB8 previews. **Rejects with `ZXDEC_ERR_UNSUPPORTED`**: legacy strip modes `0` (Rice), `9` (Group), `12` (PatchedGroup), and partial sub-rectangle crops. | **Standard Adobe DNG (`.dng`)**: archives created with exact-container preservation restore the **byte-for-byte identical original DNG** after CRC-32 check. Standard archives decode all 10/12/14/16-bit sensor pixels bit-exact into an uncompressed standard DNG with core exposure/color metadata (does not guarantee byte-identical camera vendor private MakerNotes or embedded thumbnails). |
| **ZXV1** | `.zxv1`, `.mov` | `ZXV1INT` and QuickTime MOV containers, `ZIF1`/`ZIF2`/`ZIF3` all-intra frames (8/10/12/16-bit GBR/GBRA/YUV/YUVA, preserving RGB under `alpha == 0`), stateless packet decode, random-access frame decode, multi-core batch decode, mastering timecode/reel, and 16/24-bit interleaved PCM tracks. | **Uncompressed MOV or frame sequence (PNG / TIFF + `.raw` planes + WAV + `manifest.json`)**: reversible MOV layouts are listed in §1.1 below. Sequence export writes per-frame PTS, duration, color metadata, alpha mode, and pixel SHA-256. Does not export NLE edit timelines. |
| **ZXV3D** | `.z3`, `.zxv3d` | `ZXD3` / `ZXV3DZXD3` 16-bit unsigned single-file 3D volumes, public brick layouts **`kind 1..4`** (`B48`, `B64`, `B48solo`, `B48root`), 3-tier CRC-32 integrity checks, XY/XZ/YZ orthogonal slicing, 3D ROI batches, and full-volume decode. Non-public layouts (`kind 0`, `5..7`) return `ZXDEC_ERR_UNSUPPORTED`. | **TIFF / RAW Z-slice directory + `manifest.json`**: streams all 16-bit single-channel Z slices after brick-level and slice-level CRC-32 checks, writing per-slice `sha256`, `file_sha256`, and whole-volume `volume_sha256`. Excludes external scanner calibration not stored in the file and **excludes clinical DICOM** (not a medical device tool). |

### 1.1 `ZX-Codec-Exporter` Lossless Video Recovery Layouts (`.zxv1`)

| Source Pixel Layout | Reversible MOV Codec Tag | Sequence Fallback Requirement |
| :--- | :--- | :--- |
| `yuv420p` (even width and height) | `yuv4` | Optional |
| `yuv422p` / `yuv422p10le` (even width) | `2vuy` / `v210` | Optional |
| `yuv444p` | `v308` | Optional |
| `gbrp10le` | `r210` | Optional |
| Gray, GBR, straight-alpha GBRA (8/10/12/16-bit, excluding above) | Sequence only | Lossless PNG frames (10/12-bit left-shifted to 16-bit, right-shift by `16 - depth` on restore) |
| Other YUV, all YUVA, premultiplied or unspecified alpha | Sequence only (refused for MOV) | Writes bit-exact per-frame planar `.raw` + `manifest.json` alongside preview PNG/TIFF |

MOV export rejects negative PTS, negative audio start offsets, zero frame duration, and values exceeding classic QuickTime sample-table or 32-bit RIFF WAV limits (audio is never silently truncated).

### 1.2 Offline Exporter Safe Write Policy & Scope Disclaimer

- By default, `ZX-Codec-Exporter` never silently overwrites existing files or directories (auto-suffixing unless `--overwrite` is explicitly passed in CLI mode), commits single files atomically, and backs up replaced directories to `.previous` before commit.
- Neither `libzxdec` nor `ZX-Codec-Exporter` is a registered, filed, or certified medical device, and neither may be used directly for clinical diagnosis or safety-critical systems.

---

## 2. `libzxdec` C11 ABI 1 Compatibility & Versioning Commitment

`libzxdec` exposes a pure C11 binary interface in `include/zxdec/zxdec.h`, locked to **44 exported symbols** via `exports/libzxdec.def` (Windows) and `exports/libzxdec.map` (POSIX), with shared library `SOVERSION 1` and `zxdec_abi_version() == 1`.

| Version Component | Macro / Symbol | Compatibility Guarantee |
| :--- | :--- | :--- |
| **Patch (`2.1.x`)** | `ZXDEC_VERSION_PATCH` | Bug fixes, security updates (including vendored decode-only dependency updates), and internal performance optimizations only. **100% forward and backward ABI compatible** within the same minor release. |
| **Minor (`2.x.0`)** | `ZXDEC_VERSION_MINOR` | May add new exported functions, new enum values, or support for newly standardized public modes. **MUST NOT** remove or alter existing function signatures, **MUST NOT** reorder, shrink, or break the binary layout of existing public structs, and **MUST keep `ZXDEC_ABI_VERSION == 1` and `SOVERSION 1`**. Binaries linked against `2.1.0` run unmodified against `2.x.0`. |
| **Major (`3.0.0+`)** | `ZXDEC_VERSION_MAJOR` & `ZXDEC_ABI_VERSION` | Incremented **only** when breaking binary compatibility is unavoidable (removing/changing an exported function signature, changing an existing struct's binary layout, or breaking a documented ABI contract). Both `ZXDEC_ABI_VERSION` and shared library `SOVERSION` increment together. |

### 2.1 Memory Ownership & Thread-Safety Summary

- `zxdec_open_memory()` borrows `[data, data + size)` zero-copy where supported. Callers MUST keep that buffer allocated and unmodified until `zxdec_close()` returns.
- `zxdec_open_callbacks()` borrows `user_data` and `read_at` until `zxdec_close()` returns. `libzxdec` internally serializes `read_at` calls per reader.
- Borrowed pointers returned by `zxdec_get_icc()`, `zxdec_get_exr_attributes()`, `zxdec_get_edit_tree()`, `zxdec_layer_info.name`, and `zxdec_hdr_channel.name` remain valid and immutable until `zxdec_close(reader)`.
- Independent `zxdec_reader` handles are reentrant across threads. Calls on a single `zxdec_reader` handle MUST be serialized by the caller unless using a batch API (`zxdec_video_batch_read` or `zxdec_hdr_read_planes_batch`).
- `zxdec_last_error()` returns a thread-local NUL-terminated UTF-8 string valid until the next `zxdec_*` call on the same thread (implemented via FLS/pthread key with zero static Windows PE TLS directories).

---

## 3. Complete `zxdec_status` Error Code Mapping

Every fallible C11 entry point returns `zxdec_status` (`int32_t`) and updates `zxdec_last_error()` on the calling thread (`""` on `ZXDEC_OK`).

| Enum Constant | Value | `zxdec_status_string()` | When Returned | Caller Guidance |
| :--- |---:|---|---|---|
| `ZXDEC_OK` | `0` | `"ok"` | Operation succeeded | Proceed normally |
| `ZXDEC_ERR_INVALID_ARGUMENT` | `1` | `"invalid argument"` | NULL required pointer, empty path, out-of-bounds region/stride/thread count, mismatched batch geometry, or invalid preview mode | Fix caller arguments |
| `ZXDEC_ERR_UNSUPPORTED` | `2` | `"unsupported format or feature"` | Unknown signature, API called on wrong format, or non-public/excluded profile (`ZXF1`, `v2.0.x` isolated `.zxf`, `ZXF` `type=3`/`kind=6`, `ZXIL` non-whitelist modes, `ZXRAW` modes `0/9/12` or partial crop, `ZXV3D` `kind` outside `1..4`) | Route legacy archives to `ZX-Codec-Exporter` or report unsupported feature |
| `ZXDEC_ERR_CORRUPT` | `3` | `"corrupt or malformed bitstream"` | Truncated stream, invalid header/directory bounds, failed Zstandard/rANS decode, terminal state mismatch, or failed CRC-32 check (`.z3` / checksummed `.zxil`) | Treat input file as damaged and reject |
| `ZXDEC_ERR_IO` | `4` | `"I/O error"` | File open/seek/read failure or non-zero return value from `zxdec_read_at_fn` callback | Retry I/O or surface OS/storage error |
| `ZXDEC_ERR_OUT_OF_MEMORY` | `5` | `"out of memory"` | Host allocator exhaustion (`std::bad_alloc`) or memory-budget cap exceeded | Reduce concurrency or free host memory |
| `ZXDEC_ERR_BUFFER_TOO_SMALL` | `6` | `"output buffer too small"` | Caller-supplied output buffer capacity is smaller than required for the requested image, layer, LUT, PCM range, or batch | Query dimensions/size APIs and reallocate |
| `ZXDEC_ERR_NOT_FOUND` | `7` | `"requested item not found"` | Layer index, mip level, HDR channel index, or video PCM track index out of range | Check counts in `zxdec_info` / mastering info |
| `ZXDEC_ERR_INTERNAL` | `8` | `"internal decoder error"` | Unexpected internal invariant violation | Report bug with `zxdec_last_error()` and reproducer |

> **Volume Buffer-Size Compatibility Note:** On `libzxdec 2.1.1+` (current `main`), all volume read APIs (`zxdec_volume_read_full()`, `zxdec_volume_read_rois()`, and `zxdec_volume_read_slice()`) consistently accept `dst_bytes >= required_bytes` (writing only the required prefix) and return `ZXDEC_ERR_BUFFER_TOO_SMALL` when the supplied buffer is smaller than required, matching `zxdec_read_image()`, `zxdec_read_layer()`, `zxdec_hdr_read_channels()`, `zxdec_raw_read_u16()`, and `zxdec_video_read_frame()`. *(Historical `v2.1.0` note: `libzxdec 2.1.0` required exact `dst_bytes == exact_required_bytes` on `zxdec_volume_read_full()` and `zxdec_volume_read_rois()` and surfaced size mismatches as `ZXDEC_ERR_CORRUPT`. Passing exact `required_bytes` works uniformly across both `2.1.0` and `2.1.1+`.)*

---

## 4. Stride Conventions (`row_stride == 0` and `frame_stride == 0`)

### 4.1 2D Raster and Layer Reads (`zxdec_read_image`, `zxdec_read_layer`)

Let `tight_row = region_width * channels * bytes_per_sample` (where `bytes_per_sample` is `1` for `ZXDEC_SAMPLE_U8` and `2` for `ZXDEC_SAMPLE_U16`).

- **`row_stride == 0` (tight packing)**: Treated as `effective_stride = tight_row` (contiguous scanlines with zero inter-row padding).
- **`row_stride > 0` (explicit strided buffer)**: MUST satisfy `row_stride >= tight_row` (smaller non-zero values return `ZXDEC_ERR_INVALID_ARGUMENT`).
- **Minimum required `dst_bytes`**: `effective_stride * (region_height - 1) + tight_row` (note that trailing padding after the final row is NOT required and padding bytes between `tight_row` and `effective_stride` are never overwritten).

### 4.2 Video Batch Reads (`zxdec_video_batch_read`)

Let `frame_bytes` be the value returned by `zxdec_video_frame_size()`.

- **`frame_stride == 0` (tight packing)**: Treated as `effective_stride = frame_bytes` (frames stored back-to-back).
- **`frame_stride > 0`**: MUST satisfy `frame_stride >= frame_bytes`.
- **Minimum required `dst_bytes`** for `item_count >= 1`: `effective_stride * (item_count - 1) + frame_bytes`.

### 4.3 Planar HDR, RAW, and Volume Reads

`zxdec_hdr_read_channels()`, `zxdec_hdr_read_planes_batch()`, `zxdec_raw_read_u16()`, `zxdec_raw_read_preview_rgb8()`, `zxdec_volume_read_slice()`, `zxdec_volume_read_rois()`, and `zxdec_volume_read_full()` always write tightly packed buffers (channel-planar for `ZXF`, row-major interleaved `uint16_t` or `RGB8` for `ZXRAW`, Z-major `uint16_t` for `ZXV3D`).

---

## 5. Built-In Checksums and Storage-Layer Integrity Guide

ZX-Codec makes explicit engineering trade-offs between per-block checksum overhead and zero-copy throughput:

| Format | Built-In Container / Payload Checksum | Behavior on Silent Storage Bit-Flip Inside Pixel Payload |
| :--- | :--- | :--- |
| **`.z3` (`ZXV3D`)** | **Mandatory 3-tier IEEE 802.3 CRC-32** (header + L1 index, brick metadata + L2 index, every slice payload) | Single-bit corruption is deterministically rejected with `ZXDEC_ERR_CORRUPT` (`0%` silent acceptance) |
| **`.zxil` v2.2** | **Optional CRC-32** when header flag bit 2 (`flags & 4`) is set (covers metadata block and every tile payload) | When checksum flag is set, corrupted metadata or tiles fail with `ZXDEC_ERR_CORRUPT`. When unset, pixel payload bit-flips may decode without error |
| **`.zxi`, `.zxil` v1, `.zxf`, `.zxv1`, `.zxraw`** | **None built into standard container or pixel/sensor-strip payloads** (dictionary-free Zstandard frames omit optional Zstd content checksums. For `.zxraw`, standard sensor-strip payloads carry no per-strip CRC, whereas `ZX-Codec-Exporter` exact-container restoration verifies whole-file CRC-32 on the restored original DNG) | Structural corruption, invalid rANS endpoints, and Zstd framing errors return `ZXDEC_ERR_CORRUPT`, **however a silent bit-flip inside literal or valid entropy bytes can succeed (`ZXDEC_OK`) with altered pixel values** |

### Recommended Production Integrity Practice

1. **Cold & Archival Storage**: Always pair `.zxi`, `.zxil`, `.zxf`, `.zxv1`, and `.zxraw` archives with detached SHA-256 manifests (`sha256sum` / `Get-FileHash`) or store them on end-to-end checksummed filesystems and object stores (ZFS, Btrfs, ReFS integrity streams, or S3/GCS SHA-256 object checksums).
2. **Decode Parity Checks**: Use `zxdec-bench --verify-sha256` to compute standard FIPS 180-4 SHA-256 digests of decoded pixel buffers for pipeline regression and transfer verification.
3. **Roadmap**: Optional per-stripe / container `CRC32C` or `xxHash64` verification flags for 2D/HDR/video containers are tracked for evaluation in the `v2.2` design cycle.

---

## 6. Related Specifications & Legal References

- Bit-level wire specifications (Apache-2.0): [`docs/specs/README.md`](specs/README.md)
- Public C11 header: [`libzxdec/include/zxdec/zxdec.h`](../libzxdec/include/zxdec/zxdec.h)
- Community Freeware & Evaluation EULA (`EULA-2026.12-v6`): [`docs/licenses/LICENSE-FREEWARE-EULA.en.txt`](licenses/LICENSE-FREEWARE-EULA.en.txt)
- Commercial licensing & enterprise SDK: [`COMMERCIAL.md`](../COMMERCIAL.md)
