# ZXF2 HDR — Bit-Level Specification v1.0

English normative text · Apache-2.0

This document specifies the public `ZXF2` multi-channel floating-point and unsigned-integer HDR raster format decoded by the Apache-2.0 standalone library `libzxdec`. File extensions are advisory, and compliant readers identify the wire syntax by header signature.

## 1. Scope, Public Whitelist, and Conventions

Byte offsets start at zero. All multi-byte integer and IEEE 754 floating-point values are little-endian. Signed integers use two's complement. In formulas `ceilDiv(a, b) = (a + b - 1) // b`, and arithmetic on unsigned `W`-bit values wraps modulo `2^W` (`W = 16` for `HALF`, `W = 32` for `FLOAT` and `UINT`).

Zigzag unfolding on an unsigned `W`-bit integer `a` is defined as:

```text
unzig_W(a) = (a >> 1) XOR (0 - (a & 1))   mod 2^W
```

For floating-point channels (`HALF` binary16 and `FLOAT` binary32), let `S = 1 << (W - 1)`. The bijective order-preserving integer mapping `key_W` and its exact bit-for-bit inverse `unkey_W` are:

```text
key_W(a)   = (~a)       if (a & S) != 0 else (a XOR S)
unkey_W(a) = (a XOR S)  if (a & S) != 0 else (~a)
```

This bijection preserves every bit pattern losslessly, including negative zero, subnormal numbers, infinities, and quiet or signaling NaN payloads.

Every offset, count, extent, and allocation product MUST be range-checked before reading or allocating memory. Where standard Zstandard frames are referenced, each payload is a single dictionary-free RFC 8878 frame with known content size.

### 1.1 Public Decoder Whitelist and Explicit `ZXDEC_ERR_UNSUPPORTED` Cases

`libzxdec` implements the public `ZXF2` decoding profile and MUST reject the following non-public or legacy constructs with `ZXDEC_ERR_UNSUPPORTED`:

- **Legacy `ZXF1` container signature** (`5a 58 46 31` at offset 0, rejected at `open()`). Historical `ZXF1` archives remain recoverable offline via `ZX-Codec-Exporter` to OpenEXR (`--hdr-format exr`).
- **Channel type `3`** (non-public 16-bit low-precision float channel type, rejected at `open()`) and **channel packet `kind = 6`** (rejected at `read()`).
- **Legacy `v2.0.x` per-plane isolated coding**: `kind = 1` and anchored `kind = 3` with `submode` in `1..4`. Because `ZXF2` headers do not pre-declare per-stripe packet kinds and `zxdec_open_callbacks()` avoids pre-scanning stripes (preserving zero-preread streaming), these excluded packets are rejected with `ZXDEC_ERR_UNSUPPORTED` at `read()` time. C11 ABI 1 binary compatibility covers `libzxdec` library symbols and struct layouts across `2.x`, separately from this `v2.1.0+` unified single-stream wire whitelist. Historical `v2.0.x` `.zxf` archives remain recoverable offline via `ZX-Codec-Exporter`: use **OpenEXR** (`--hdr-format exr`) for complete multi-channel recovery (RGBZ, UINT, and AOVs), while 32-bit float TIFF (`--hdr-format tiff32f`) applies to primary Gray/RGB/RGBA channels only.
- **Zero-order floating-point prediction**: any floating-point channel (`HALF` or `FLOAT`) coded with `predictor = 0` under `kind = 4`, `kind = 7` (`layout = 0` or `1`), or anchored `kind = 3` (`submode = 5`), rejected at `read()`.

### 1.2 Container Integrity

`ZXF2` contains no built-in container or stripe CRC. Readers validate structural extents, Zstandard framing, and exact byte consumption. For archival integrity against silent storage bit-flips, store external SHA-256 manifests (for example via `zxdec-bench --verify-sha256`) or rely on checksummed storage layers (ZFS, Btrfs, or object-store checksums).

## 2. File Header, Channel Table, EXR Attributes, and Stripe Directory

A `ZXF2` file consists of four consecutive top-level regions with zero inter-region padding: the 48-byte fixed header, the variable-length channel table, the ancillary EXR attribute block, the stripe directory, and finally the stripe payloads ending strictly at EOF.

### 2.1 Fixed 48-Byte Header

| Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | 4 bytes | `5a 58 46 32` (ASCII `ZXF2`). ASCII `ZXF1` MUST return `ZXDEC_ERR_UNSUPPORTED` |
| 4 | u16 | Format version, MUST be `2` |
| 6 | u16 | Nominal rows per stripe `S`, MUST be `32` |
| 8 | i32 | Data window width `w`, `1 <= w <= 1,048,576` |
| 12 | i32 | Data window height `h`, `1 <= h <= 1,048,576` |
| 16 | i32 | Data window origin `data_x` (`data_x + w - 1 <= INT32_MAX`) |
| 20 | i32 | Data window origin `data_y` (`data_y + h - 1 <= INT32_MAX`) |
| 24 | i32 | Display window origin `display_x` |
| 28 | i32 | Display window origin `display_y` |
| 32 | i32 | Display window width `display_w`, `display_w > 0` (`display_x + display_w - 1 <= INT32_MAX`) |
| 36 | i32 | Display window height `display_h`, `display_h > 0` (`display_y + display_h - 1 <= INT32_MAX`) |
| 40 | u32 | Channel count `C`, `1 <= C <= 65,535` and `C <= (file_size - 48) // 4` |
| 44 | u32 | Ancillary EXR attribute byte length `A`, `0 <= A <= 16,777,216` |

Global geometry limits enforced after parsing channels:

- Total pixel samples across all channels: `w * h * C <= 2^33` (and MUST fit `size_t`).
- Maximum samples in one stripe across all channels: `w * min(h, 32) * C <= 2^28`.

### 2.2 Channel Table

Immediately after offset 48, `C` variable-length channel descriptors appear in channel index order `0 .. C - 1`.

| Relative Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u8 | `name_len`, `1 <= name_len <= 255` |
| 1 | u8 | `p_linear`, `0` or `1` (OpenEXR perceptual-linearity hint) |
| 2 | u8 | Channel sample type: `0 = UINT` (`u32`, 4 B), `1 = HALF` (IEEE binary16, 2 B), `2 = FLOAT` (IEEE binary32, 4 B). Type `3` MUST return `ZXDEC_ERR_UNSUPPORTED`. Values `> 3` are corrupt |
| 3 | `name_len` bytes | Non-empty channel name without NUL bytes, unique across all `C` channels |

Let `unit(c)` be `2` when `type(c) == 1` (`HALF`), and `4` when `type(c)` is `0` (`UINT`) or `2` (`FLOAT`).

### 2.3 Ancillary EXR Attribute Block

Immediately after the channel table are `A` bytes of serialized OpenEXR-style header attributes. The block is a tightly packed sequence of zero or more records consuming all `A` bytes exactly:

| Field | Wire Encoding |
|---|---|
| Attribute name | 1 to 255 non-NUL bytes followed by `0x00`, unique within the block |
| Attribute type | 1 to 255 non-NUL bytes followed by `0x00` |
| Value byte length | `u32` `n`, `n <= 16,777,216` and remaining bytes `>= n` |
| Value payload | `n` raw bytes |

#### Depth-1 Cross-Channel Anchor Attribute

A `ZXF2` stream may carry one optional attribute whose type string is `"bytes"` and whose name string is the concatenation of prefix `"__zx_"` and suffix `"anchor_v1"`. When present:

1. Its payload length MUST equal `2 * C` bytes, interpreted as `C` little-endian `u16` anchor indices `anchor[0 .. C - 1]`.
2. `0xFFFF` denotes an independent (root) channel.
3. Any index `a != 0xFFFF` MUST satisfy `a < C`, `a != c`, `anchor[a] == 0xFFFF` (strict depth-1 dependency, no chains or cycles), and `unit(a) == unit(c)` (same sample byte width as its anchor).
4. After extraction, the decoder strips this internal attribute from the attribute buffer exposed via `zxdec_get_exr_attributes()`.

### 2.4 Stripe Directory

Let `N = ceilDiv(h, 32)`. Immediately after the attribute block are `N` 12-byte directory entries (`12 * N` bytes total). Let `data_start` be the byte offset immediately after the directory.

| Entry Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u64 | Absolute byte offset of stripe `b` in the file |
| 8 | u32 | Byte length of stripe `b` |

For stripe `b` (`0 <= b < N`), let `rows = min(32, h - 32 * b)`. Define per-channel and per-stripe upper bounds:

```text
packet_limit(c, rows) = 4099 + 2 * w * rows * unit(c)
stripe_limit(rows)    = sum_{c = 0 .. C - 1} (4 + packet_limit(c, rows))
```

Stripe extents MUST be strictly contiguous starting at `data_start`, each length MUST satisfy `5 * C <= length <= stripe_limit(rows)`, and the final stripe MUST end strictly at `file_size`.

## 3. Stripe Framing and Channel Packet Syntax

Each stripe `b` contains `C` consecutive length-prefixed channel packets in index order `0 .. C - 1`:

```text
for c in 0 .. C - 1:
    u32  packet_length           (1 <= packet_length <= packet_limit(c, rows))
    u8   payload[packet_length]
```

The `C` packets MUST consume the stripe byte length exactly. When decoding a subset of channels or a sub-rectangle ROI, a reader may skip unselected independent channels, provided that any anchor channel `anchor[c]` required by a selected dependent channel `c` is decoded first.

Byte 0 of each channel packet payload is `u8 kind`, followed by kind-specific data that MUST consume `packet_length` bytes with zero trailing bytes. Let `n = w * rows` samples and `raw_bytes = n * unit(c)`.

| `kind` | Name | Status in `libzxdec` | Payload Following `kind` |
|---:|---|---|---|
| `0` | Constant fill | Supported | `u16` (`unit = 2`) or `u32` (`unit = 4`) repeated across all `n` samples |
| `1` | Legacy per-plane isolated Zstd | `ZXDEC_ERR_UNSUPPORTED` | `v2.0.x` isolated byte-plane blocks (readable by offline Exporter) |
| `2` | UINT32 ID dictionary | Supported (`UINT` only) | Dictionary + run-length rank stream (§3.1) |
| `3` | Depth-1 anchored channel | Whitelisted submodes (§3.2) | `u8 submode`, `u16 ref_channel`, then submode payload |
| `4` | Magicless fused byte-planes | Supported | `u8 predictor` (`0..3`), magicless Zstandard stream (§3.3) |
| `6` | Non-public 16-bit low-precision float | `ZXDEC_ERR_UNSUPPORTED` | Excluded from `libzxdec` |
| `7` | Unified single-stream (`v2.1.0` primary) | Supported | `u8 flags`, single-stream payload (§3.4) |

Any other `kind` value is invalid and MUST be rejected as `ZXDEC_ERR_CORRUPT`.

### 3.1 `kind = 2`: UINT32 ID Dictionary and RLE

Legal only when `type(c) == 0` (`UINT`, 4 bytes per sample). Uses unsigned 7-bit LEB128 varints (at most 5 bytes, fifth byte `< 16`):

1. `u16 dict_count` (`1 <= dict_count <= 2048`).
2. `dict_count` varints `d[0 .. dict_count - 1]`. Reconstruct strictly increasing 32-bit dictionary values: `dict[0] = d[0]`, and for `k >= 1`, require `d[k] >= 1` and `d[k] <= UINT32_MAX - dict[k - 1]`, setting `dict[k] = dict[k - 1] + d[k]`.
3. Starting with `rank = 0` and sample index `i = 0`, repeat until `i == n`:
   - Read varint `run_len` (`1 <= run_len <= n - i`).
   - Read varint `rank_delta_folded`, update `rank = (rank + unzig_32(rank_delta_folded)) mod 2^32`, require `rank < dict_count`.
   - Write `dict[rank]` (little-endian `u32`) for `run_len` consecutive samples and advance `i += run_len`.

### 3.2 `kind = 3`: Depth-1 Anchored Channel

Read `u8 submode` (`0..14`) and `u16 ref`. The reader MUST verify that a decoded `root` buffer exists for this channel and `ref == anchor[c]`.

| `submode` | Behavior |
|---:|---|
| `0` | Exact copy of `root` (`raw_bytes` bytes, no trailing payload) |
| `1..4` | Legacy per-plane isolated anchored coding -> MUST return `ZXDEC_ERR_UNSUPPORTED` |
| `5..8` | Magicless fused planes (§3.3) with `predictor = submode - 5` and anchor `root` |
| `9..11` | Unified single-stream planar (§3.4, `layout = 0`) with `predictor = submode - 8` (`1..3`) and anchor `root` |
| `12..14` | Unified single-stream `MICRO1024` (§3.4, `layout = 1`) with `predictor = submode - 11` (`1..3`) and anchor `root` |

### 3.3 `kind = 4`: Magicless Fused Byte-Planes

Read `u8 predictor` (`0..3`). If `type(c) != UINT` and `predictor == 0`, return `ZXDEC_ERR_UNSUPPORTED`. Require `n <= 65,536`.

The remaining packet bytes form one magicless Zstandard frame (`ZSTD_f_zstd1_magicless`, maximum window log `18`) that MUST decompress to exactly `raw_bytes` bytes and consume all remaining input bytes. The decompressed buffer holds `unit(c)` consecutive byte-planes of length `n` bytes each, ordered from least significant byte (`b = 0`) to most significant byte (`b = unit(c) - 1`). Reconstruct samples via §4.

### 3.4 `kind = 7`: Unified Single-Stream (`MICRO1024`, Planar, and Literal)

Read `u8 flags`, split as:

```text
predictor = flags & 0x0F   (valid 0..3)
layout    = flags >> 4     (valid 0..2)
```

- **`layout = 2` (Literal)**: Only valid without a root anchor. The remaining `raw_bytes` bytes are copied verbatim as row-major little-endian samples.
- **`layout = 0` (Planar Zstd)**: If `type(c) != UINT` and `predictor == 0`, return `ZXDEC_ERR_UNSUPPORTED`. The remaining bytes MUST be one complete standard RFC 8878 Zstandard frame (`ZSTD_findFrameCompressedSize == remaining_bytes`) decompressing to exactly `raw_bytes` bytes organized as `unit(c)` contiguous byte-planes of length `n` (`b = 0 .. unit(c) - 1`). Reconstruct samples via §4.
- **`layout = 1` (`MICRO1024` Micro-Interleaved Zstd)**: Default `v2.1.0` unified single-stream layout. Same `predictor == 0` floating-point restriction and single Zstandard frame validation as `layout = 0`. The decompressed `raw_bytes` buffer is partitioned into consecutive micro-blocks of `cnt = min(1024, n - pos)` samples for `pos = 0, 1024, 2048, ...`. Within each micro-block, the `cnt` bytes of byte-lane `0` appear first, followed by `cnt` bytes of byte-lane `1` (and lanes `2` and `3` for 4-byte types):

```text
in_pos = 0
for pos = 0, 1024, 2048, ... while pos < n:
    cnt = min(1024, n - pos)
    for b = 0 .. unit(c) - 1:
        plane[b][pos .. pos + cnt - 1] = micro[in_pos .. in_pos + cnt - 1]
        in_pos += cnt
```

After unpacking byte-planes, reconstruct samples via §4.

## 4. Inverse Prediction and Sample Reconstruction

Given `unit(c)` decoded byte-planes `plane[0 .. unit - 1]` of length `n = w * rows`, optional `root` buffer of decoded anchor samples, `floating = (type(c) != 0)`, and `predictor` in `0..3` (`bit 0` = horizontal carry, `bit 1` = vertical delta), reconstruct row by row for `y = 0 .. rows - 1`:

```text
maintain prev[0 .. w - 1] (unsigned W-bit)
for y = 0 .. rows - 1:
    carry = 0
    for x = 0 .. w - 1:
        p = y * w + x
        d = sum_{b = 0 .. unit - 1} (plane[b][p] << (8 * b))
        v = unzig_W(d)
        if (predictor & 1) != 0:
            carry = (carry + v) mod 2^W
            v = carry
        if (predictor & 2) != 0:
            if y > 0:
                v = (v + prev[x]) mod 2^W
            prev[x] = v
        if root != NULL:
            base = load_le_W(root[p])
            v = (v + (key_W(base) if floating else base)) mod 2^W
        out[p] = unkey_W(v) if floating else v   (stored little-endian)
```

When decoding a horizontal or vertical sub-rectangle `(x, y, roi_w, roi_h)` via `zxdec_hdr_read_channels()` or `zxdec_hdr_read_planes_batch()`, each intersecting stripe is decoded in full width and cropped to `[x, x + roi_w)` and `[top, top + h)` into planar channel-major output buffers.

## 5. Conformance Vector

The repository bundles [`libzxdec/tests/fixtures/sample.zxf`](../../libzxdec/tests/fixtures/sample.zxf) (`2,344` bytes), a `ZXF2` v2 `96x64` 5-channel image (`R`, `G`, `B`, `A` as `HALF` and `Z` as `FLOAT`, 2 stripes, `8` `kind=7 layout=1 pred=3` `MICRO1024` packets and `2` `kind=0` constant packets) decoding to `73,728` raw planar bytes (`SHA-256 e81fa4a3de70884b9185b33cd972b3b3d27e7e71c52b5b039ff0ee47d8d0c65a`). Independent bit-level header, attribute, stripe directory, and packet verification is provided by `verify_specs.py`.
