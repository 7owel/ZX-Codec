# ZX-Codec supported formats, recovery and C ABI compatibility

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)  
**Scope.** ZX-Codec `v2.2.2` documents the Apache-2.0 decoder (`libzxdec 2.2.x`, C11 ABI 1) and recovery with the standalone proprietary exporter under `EULA-2026.12-v7` §2.4. For earlier releases, follow the matrix and license supplied with that release.

**Mandatory Notice:** This product includes DNG technology under license by Adobe. See the [Adobe DNG Specification Patent License](https://helpx.adobe.com/camera-raw/digital-negative.html). Its Essential Claims grant for DNG-compliant reading and writing excludes “(c) the implementation of file formats other than DNG”. The `.zxraw` format itself is outside this grant.

Adobe’s public DNG Specification Patent License requires this attribution. It implies no Adobe endorsement, certification or partnership.

---

## 1. Six-Format Support Matrix: `libzxdec` (Apache-2.0) vs `ZX-Codec-Exporter` (Offline Exit)

The open-source decoder supports embedding in commercial products, paid services, cloud APIs and read-side conversion under Apache-2.0. `ZX-Codec-Exporter` is a separate proprietary desktop/CLI tool for permanently free offline recovery of **your own lawful archives**, including supported historical `v2.0.x` `.zxf` and `ZXF1` files. `EULA-2026.12-v7` §2.4 excludes third-party paid processing with that tool. The restriction applies only to the proprietary exporter. See [the licensing guide](../COMMERCIAL.md).

| Format | Extension(s) | `libzxdec` (Apache-2.0 Open Decoder) Whitelist & Limits | `ZX-Codec-Exporter` (Free Offline Exit Tool) Export Targets & Recovery Guarantees |
| :--- | :--- | :--- | :--- |
| **ZXI** | `.zxi` | `ZXI27S` supports 8/16-bit RGB and RGBA and 16-bit Gray. Standalone `ZXTI` supports 8-bit RGB. 10/12-bit values use `D=16` storage, with `valid_bits` for Gray display windows. Native `D=10` (`rgb10.zxi`) returns `ZXDEC_ERR_UNSUPPORTED` in `libzxdec` and is decoded by [the C99 reference](../reference/zxi_c99/). Preserves RGB beneath `alpha == 0`, ICC and applicable display metadata. Supports ROI. | **PNG / TIFF**: bit-exact 8/16-bit pixels (including hidden RGB under `alpha == 0`), dimensions, channel order, bit depth, ICC, DPI, and display metadata. Does not guarantee byte-identical original pre-compression source container. |
| **ZXIL** | `.zxil` | `ZXIL` v1, v2, and v2.2 layered tiled documents. Compile-time public tile whitelist: modes `0..2`, `8..11`, `16`, `32..36`, and `45` (one-hop cross-page exact tile copy), mipmap pyramids, ICC, CICP/window, edit tree, ROI. Legacy grouped modes (`20/21/22`) and non-public v2.3 tile modes return `ZXDEC_ERR_UNSUPPORTED`. | **Per-layer PNG / TIFF directory + `manifest.json`**: decodes every layer independently and records dimensions, offsets, bit depth, channels, and per-layer SHA-256. Half-float layers widen to 32-bit float TIFF. Does not export host-specific non-destructive adjustment/mask effect trees (such as PSD adjustment graphs). |
| **ZXF** | `.zxf` | **`ZXF2` unified public profile**: `HALF` (FP16), `FLOAT` (FP32), and `UINT` (UINT32) channels, `kind = 0` constant, `kind = 2` UINT dictionary, `kind = 3` anchored (`submode 0, 5..14`), `kind = 4` fused planes, `kind = 7` single-stream (`layout 0/1/2`, including `MICRO1024`), channel selection, ROI, plane batching with shared-anchor reuse, and EXR attributes. **Rejects with `ZXDEC_ERR_UNSUPPORTED`**: legacy `ZXF1` (at `open()`), non-public 16-bit low-precision float (`type = 3` at `open()`, `kind = 6` at `read()`), zero-order float prediction (at `read()`), and legacy `v2.0.x` isolated per-plane coding (`kind = 1`, `kind = 3 submode 1..4`) **at `read()` time** so `zxdec_open_callbacks()` preserves zero-preread streaming without pre-scanning stripes. Note: C11 ABI 1 binary compatibility guarantees stable `libzxdec` symbols and struct layouts across `2.x`, which is distinct from the `v2.1.0+` unified single-stream `.zxf` wire whitelist that excludes direct reading of historical `v2.0.x` isolated per-plane payloads. | **OpenEXR (`.exr`) / 32-bit float TIFF (`.tiff`)**: supports **both `ZXF2` and historical `ZXF1` / `v2.0.x` `.zxf` archives**. Full multi-channel recovery (RGBZ, UINT, and multi-AOV archives) uses **OpenEXR** (`--hdr-format exr`), preserving all channels (`HALF`/`FLOAT`/`UINT`, widening legacy low-precision float channels to standard `FLOAT`), data/display windows, and EXR attributes bit-exact. 32-bit float TIFF (`--hdr-format tiff32f`) covers **primary Gray/RGB/RGBA channels only** as IEEE 754 `float32` (`SampleFormat = 3`), refusing unrepresentable `UINT` channels and refusing to silently drop extra channels (such as `Z` or auxiliary AOVs) unless explicitly allowed. |
| **ZXRAW** | `.zxraw` | `ZXRW` v1/v2/v3 lossless Bayer and LinearRaw sensor frames: whitelisted strip modes `1..8`, `10`, `11`, `13`, full-frame and rectangular `uint16_t` sensor reads (only intersecting strips are decoded), DNG linearization LUT (`zxdec_raw_linearize_u16`), and calibrated Half / Malvar RGB8 previews. **Rejects with `ZXDEC_ERR_UNSUPPORTED`**: legacy strip modes `0` (Rice), `9` (Group) and `12` (PatchedGroup). | **Standard Adobe DNG (`.dng`)**: archives created with exact-container preservation restore the **byte-for-byte identical original DNG** after CRC-32 check. Standard archives decode all 10/12/14/16-bit sensor pixels bit-exact into an uncompressed standard DNG with core exposure/color metadata (does not guarantee byte-identical camera vendor private MakerNotes or embedded thumbnails). |
| **ZXV1** | `.zxv1`, `.mov` | `ZXV1INT` and QuickTime MOV containers, `ZIF1`/`ZIF2`/`ZIF3` all-intra frames (8/10/12/16-bit GBR/GBRA/YUV/YUVA, preserving RGB under `alpha == 0`), stateless packet decode, random-access frame decode, multi-core batch decode, mastering timecode/reel, and 16/24-bit interleaved PCM tracks. Native `ZXV1INT` can stream through random-access callbacks beyond 2 GiB. MOV callbacks retain a 2 GiB buffering limit. | **Uncompressed MOV or frame sequence (PNG / TIFF + `.raw` planes + WAV + `manifest.json`)**: reversible MOV layouts are listed in §1.1 below. Sequence export writes per-frame PTS, duration, color metadata, alpha mode, and pixel SHA-256. Does not export NLE edit timelines. |
| **ZXV3D** | `.z3`, `.zxv3d` | Single-file industrial and research volumes. Unsigned 16-bit tags `1..4` select B48, B64, B48solo or B48root. Signed 16-bit tag `0x101` selects B48. Supports full, XY/XZ/YZ and batched ROI reads with three levels of CRC-32. | **Unsigned 16-bit TIFF / RAW Z slices and `manifest.json`** with per-slice and volume hashes for supported archives. Check signed-format support in the specific exporter package before relying on it. External scanner calibration and DICOM interchange are outside this matrix. |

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
- ZX-Codec is designed for general-purpose storage. The `.z3` examples concern industrial inspection and research. These tools are not registered, filed or certified medical devices. For ZhenXiang’s separately distributed proprietary software, direct use for clinical diagnosis or clinical decision support and use in safety-critical systems are excluded under EULA §4.3. Apache-2.0 imposes no field-of-use restrictions on the separately licensed open-source works. The warranty disclaimer and limitation of liability in [Apache-2.0 Sections 7 and 8](https://www.apache.org/licenses/LICENSE-2.0) apply, including the exceptions where applicable law requires otherwise or the parties agree otherwise in writing. Each party remains responsible for its own obligations under applicable law.

---

## 2. Versioning the C interface

The `libzxdec` **frozen C ABI v1 (47 exported symbols)** is documented in [zxdec.h](../libzxdec/include/zxdec/zxdec.h), the [Windows export table](../libzxdec/exports/libzxdec.def) and the [Linux version script](../libzxdec/exports/libzxdec.map). The library retains `SOVERSION 1` and `zxdec_abi_version() == 1`. Version 2.2.0 keeps all 44 previous functions and adds only `zxdec_volume_read_full_typed`, `zxdec_volume_read_slice_typed` and `zxdec_volume_read_rois_typed`. The new functions require a 2.2.0 or later runtime.

| Version Component | Macro / Symbol | Compatibility Guarantee |
| :--- | :--- | :--- |
| **Patch (`2.2.x`)** | `ZXDEC_VERSION_PATCH` | Bug fixes, security updates (including vendored decode-only dependency updates), and internal performance optimizations only. **100% forward and backward ABI compatible** within the same minor release. |
| **Minor (`2.x.0`)** | `ZXDEC_VERSION_MINOR` | May add new exported functions, new enum values, or support for newly standardized public modes. **MUST NOT** remove or alter existing function signatures, **MUST NOT** reorder, shrink, or break the binary layout of existing public structs, and **MUST keep `ZXDEC_ABI_VERSION == 1` and `SOVERSION 1`**. Binaries linked against `2.1.0` run unmodified against `2.x.0`. |
| **Major (`3.0.0+`)** | `ZXDEC_VERSION_MAJOR` & `ZXDEC_ABI_VERSION` | Incremented **only** when breaking binary compatibility is unavoidable (removing/changing an exported function signature, changing an existing struct's binary layout, or breaking a documented ABI contract). Both `ZXDEC_ABI_VERSION` and shared library `SOVERSION` increment together. |

### 2.1 Memory Ownership & Thread-Safety Summary

- `zxdec_open_memory()` borrows `[data, data + size)` zero-copy where supported. Callers MUST keep that buffer allocated and unmodified until `zxdec_close()` returns.
- `zxdec_open_callbacks()` borrows `user_data` and `read_at` until `zxdec_close()` returns. `libzxdec` internally serializes `read_at` calls per reader.
- Borrowed pointers returned by `zxdec_get_icc()`, `zxdec_get_exr_attributes()`, `zxdec_get_edit_tree()`, `zxdec_layer_info.name`, and `zxdec_hdr_channel.name` remain valid and immutable until `zxdec_close(reader)`.
- Separate reader handles can be used concurrently. Serialize calls on each reader, including batch submissions. A reader may appear more than once in a single batch. The decoder may parallelize work inside that call. Wait for every operation using the reader before closing it.
- `zxdec_last_error()` returns a thread-local NUL-terminated UTF-8 string valid until the next `zxdec_*` call on the same thread (implemented via FLS/pthread key with zero static Windows PE TLS directories).

---

## 3. Complete `zxdec_status` Error Code Mapping

Every fallible C11 entry point returns `zxdec_status` (`int32_t`) and updates `zxdec_last_error()` on the calling thread (`""` on `ZXDEC_OK`).

| Enum Constant | Value | `zxdec_status_string()` | When Returned | Caller Guidance |
| :--- |---:|---|---|---|
| `ZXDEC_OK` | `0` | `"ok"` | Operation succeeded | Proceed normally |
| `ZXDEC_ERR_INVALID_ARGUMENT` | `1` | `"invalid argument"` | NULL required pointer, empty path, out-of-bounds region/stride/thread count, mismatched batch geometry, or invalid preview mode | Fix caller arguments |
| `ZXDEC_ERR_UNSUPPORTED` | `2` | `"unsupported format or feature"` | Unknown signature, API called on wrong format, or non-public/excluded profile (`ZXF1`, `v2.0.x` isolated `.zxf`, `ZXF` `type=3`/`kind=6`, `ZXIL` non-whitelist modes, `ZXRAW` modes `0/9/12`, `ZXV3D` tags outside `1..4` and `0x101`, or a volume sample-type mismatch) | Check the sample type, select a supported profile or use the matching exporter for your own legacy archives |
| `ZXDEC_ERR_CORRUPT` | `3` | `"corrupt or malformed bitstream"` | Truncated stream, invalid header/directory bounds, failed Zstandard/rANS decode, terminal state mismatch, or failed CRC-32 check (`.z3` / checksummed `.zxil`) | Treat input file as damaged and reject |
| `ZXDEC_ERR_IO` | `4` | `"I/O error"` | File open/seek/read failure or non-zero return value from `zxdec_read_at_fn` callback | Retry I/O or surface OS/storage error |
| `ZXDEC_ERR_OUT_OF_MEMORY` | `5` | `"out of memory"` | Host allocator exhaustion (`std::bad_alloc`) or memory-budget cap exceeded | Reduce concurrency or free host memory |
| `ZXDEC_ERR_BUFFER_TOO_SMALL` | `6` | `"output buffer too small"` | Caller-supplied output buffer capacity is smaller than required for the requested image, layer, LUT, PCM range, or batch | Query dimensions/size APIs and reallocate |
| `ZXDEC_ERR_NOT_FOUND` | `7` | `"requested item not found"` | Layer index, mip level, HDR channel index, or video PCM track index out of range | Check counts in `zxdec_info` / mastering info |
| `ZXDEC_ERR_INTERNAL` | `8` | `"internal decoder error"` | Unexpected internal invariant violation | Report bug with `zxdec_last_error()` and reproducer |

> **Volume Buffer-Size Compatibility Note:** On `libzxdec 2.1.1+`, the original unsigned volume read APIs (`zxdec_volume_read_full()`, `zxdec_volume_read_rois()`, and `zxdec_volume_read_slice()`) consistently accept `dst_bytes >= required_bytes` (writing only the required prefix) and return `ZXDEC_ERR_BUFFER_TOO_SMALL` when the supplied buffer is smaller than required, matching `zxdec_read_image()`, `zxdec_read_layer()`, `zxdec_hdr_read_channels()`, `zxdec_raw_read_u16()`, and `zxdec_video_read_frame()`. *(Historical `v2.1.0` note: `libzxdec 2.1.0` required exact `dst_bytes == exact_required_bytes` on `zxdec_volume_read_full()` and `zxdec_volume_read_rois()` and surfaced size mismatches as `ZXDEC_ERR_CORRUPT`. Passing exact `required_bytes` works uniformly across both `2.1.0` and `2.1.1+`.)*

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
- For video pixels above 8 bits, packet, frame and batch destinations MUST be 2-byte aligned. With more than one such frame, the effective byte stride MUST also be even. Invalid alignment or stride returns `ZXDEC_ERR_INVALID_ARGUMENT` before any batch frame is decoded. PCM uses a separate byte layout.
- **Minimum required `dst_bytes`** for `item_count >= 1`: `effective_stride * (item_count - 1) + frame_bytes`.

### 4.3 Planar HDR, RAW, and Volume Reads

The HDR channel and plane-batch functions use planar buffers. For RAW, `zxdec_raw_read_u16` takes a count of tightly packed sensor **elements**. A rectangle selects the original sensor coordinates before orientation, linearization or demosaicing. Use `zxdec_read_image` for padded output rows, with a **byte** capacity. `zxdec_raw_read_preview_rgb8` produces a full-frame RGB8 preview.

For `.z3`, read `sample_type` via `zxdec_get_info`. The typed functions accept `ZXDEC_SAMPLE_U16` (2) or `ZXDEC_SAMPLE_I16` (6) and a capacity in **bytes**. Each voxel occupies two native-endian bytes, with no bias or rescaling. `zxdec_volume_info.kind` remains a layout ID, including 1 for both signed and unsigned B48. Legacy `uint16_t*` calls on signed input and mismatched typed calls return `ZXDEC_ERR_UNSUPPORTED` before capacity checks or destination writes. Short matching buffers return `ZXDEC_ERR_BUFFER_TOO_SMALL`.

Full volumes and each ROI use Z, Y, X order with X fastest. Batches share intersecting brick work and preserve request order, overlaps and duplicates. XY, XZ and YZ return YX, ZX and ZY respectively. A successful operation writes just the required prefix. After a decode failure discard the output.

---

## 5. Built-In Checksums and Storage-Layer Integrity Guide

ZX-Codec makes explicit engineering trade-offs between per-block checksum overhead and zero-copy throughput:

| Format | Built-In Container / Payload Checksum | Behavior on Silent Storage Bit-Flip Inside Pixel Payload |
| :--- | :--- | :--- |
| **`.z3` (`ZXV3D`)** | Header and L1, accessed brick metadata and L2, then decoded slice payloads, using CRC-32/ISO-HDLC | A checksum mismatch returns `ZXDEC_ERR_CORRUPT`. Partial reads do not validate unvisited payloads. |
| **`.zxil` v2.2** | **Optional CRC-32** when header flag bit 2 (`flags & 4`) is set (covers metadata block and every tile payload) | When checksum flag is set, corrupted metadata or tiles fail with `ZXDEC_ERR_CORRUPT`. When unset, pixel payload bit-flips may decode without error |
| **`.zxi`, `.zxil` v1, `.zxf`, `.zxv1`, `.zxraw`** | **None built into standard container or pixel/sensor-strip payloads** (dictionary-free Zstandard frames omit optional Zstd content checksums. For `.zxraw`, standard sensor-strip payloads carry no per-strip CRC, whereas `ZX-Codec-Exporter` exact-container restoration verifies whole-file CRC-32 on the restored original DNG) | Structural corruption, invalid rANS endpoints, and Zstd framing errors return `ZXDEC_ERR_CORRUPT`, **however a silent bit-flip inside literal or valid entropy bytes can succeed (`ZXDEC_OK`) with altered pixel values** |

### Recommended Production Integrity Practice

1. **Cold & Archival Storage**: Always pair `.zxi`, `.zxil`, `.zxf`, `.zxv1`, and `.zxraw` archives with detached SHA-256 manifests (`sha256sum` / `Get-FileHash`) or store them on end-to-end checksummed filesystems and object stores (ZFS, Btrfs, ReFS integrity streams, or S3/GCS SHA-256 object checksums).
2. **Decode Parity Checks**: Use `zxdec-bench --verify-sha256` to compute standard SHA-256 digests of decoded pixel buffers for pipeline regression and transfer verification.
3. **Roadmap**: Optional per-stripe / container `CRC32C` or `xxHash64` verification flags for 2D/HDR/video containers are tracked for evaluation in the `v2.2` design cycle.

---

## 6. Related Specifications & Legal References

- Bit-level wire specifications (Apache-2.0): [`docs/specs/README.md`](specs/README.md)
- Public C11 header: [`libzxdec/include/zxdec/zxdec.h`](../libzxdec/include/zxdec/zxdec.h)
- Community Freeware & Evaluation EULA (`EULA-2026.12-v7`): [`docs/licenses/LICENSE-FREEWARE-EULA.en.txt`](licenses/LICENSE-FREEWARE-EULA.en.txt)
- Commercial licensing & enterprise SDK: [`COMMERCIAL.md`](../COMMERCIAL.md)
