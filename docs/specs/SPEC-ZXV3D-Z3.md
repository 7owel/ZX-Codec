# ZXV3D (.z3) — 16-bit volume specification

English normative text · Apache-2.0 · v2.2.0

This document specifies the single-file lossless 16-bit 3D volumetric format `ZXV3D` (`.z3` / `.zxv3d`, magic `ZXD3` or `ZXV3DZXD3`) decoded by the Apache-2.0 standalone library `libzxdec`. It covers four unsigned layouts (`kind 1..4`) and signed B48 (`kind 1`), two-level brick/slice indexing, mandatory layered IEEE 802.3 CRC-32 integrity checks, 4-lane rANS slice decoding, orthogonal slicing (XY, XZ, YZ), and 3D ROI extraction.

> The examples cover industrial inspection and scientific research. The codec is a general-purpose storage tool with no medical-device certification. See [scope and licensing](../SUPPORTED-FORMATS.md) for the distinction between the open-source decoder and the proprietary exporter.

## 1. Scope, Public Whitelist, and Conventions

Byte offsets start at zero. Multi-byte integers are little-endian. Signed integers use two's complement. In formulas `ceilDiv(a, b) = (a + b - 1) // b`, `med(w, n, nw) = clamp(w + n - nw, min(w, n), max(w, n))`, and `bw(0) = 0`, `bw(x) = 1 + floor(log2(x))` for `x > 0`.

Voxels are 16-bit integers (`uint16_t` or `int16_t`) stored little-endian indexed in `(z, y, x)` order (`z` slowest, `x` fastest). Every offset, count, extent, and multiplication MUST be bounds-checked before allocation or memory access.

### 1.1 Sample and layout tags

| `kind` | Public Profile Name | Brick Size `(D x H x W)` | Entropy Model Scope | Inter-Slice Root Prediction |
|---:|---|---|---|---|
| `1` | `B48` (`ZXDEC_VOL_KIND_B48`) | `8 x 48 x 48` | Shared per brick | Disabled (`root` flag MUST be `0`) |
| `2` | `B64` (`ZXDEC_VOL_KIND_B64`) | `8 x 64 x 64` | Shared per brick | Disabled (`root` flag MUST be `0`) |
| `3` | `B48solo` (`ZXDEC_VOL_KIND_B48SOLO`) | `8 x 48 x 48` | Independent per slice | Disabled (`root` flag MUST be `0`) |
| `4` | `B48root` (`ZXDEC_VOL_KIND_B48ROOT`) | `8 x 48 x 48` | Shared per brick | Optional per brick (slice `s > 0` predicted from slice `0`) |

The 32-bit little-endian tag at payload offset 20 combines the sample type and layout. Compare the entire value, including upper bits.

| Exact file tag | Sample type in `zxdec_info` | Layout in `zxdec_volume_info.kind` |
| --- | --- | --- |
| `0x001`, `0x002`, `0x003`, `0x004` | `ZXDEC_SAMPLE_U16` (2) | 1, 2, 3 or 4 respectively |
| `0x101` | `ZXDEC_SAMPLE_I16` (6) | 1 (B48) |

On a recognized ZXD3 stream with a complete type field, any other tag MUST return `ZXDEC_ERR_UNSUPPORTED` before allocating a reader, accessing the directories or checking dimensions or CRCs. A truncated type field is incomplete, not a new profile. A decoder MUST NOT mask away unknown bits or reinterpret signed values as unsigned.

### 1.2 Built-In Layered IEEE 802.3 CRC-32 Integrity

Unlike stateless 2D formats, `.z3` enforces **mandatory three-tier CRC-32 verification** using the standard reflected IEEE 802.3 polynomial `0xEDB88320` (initial state `0xFFFFFFFF`, final bitwise invert `~state`):

1. **Header + L1 Brick Index CRC (`header_crc`)**:
   ```text
   join_crc(id, frame, l2) = CRC32(le32(id) || frame || l2)
   header_crc              = join_crc(0x3344585A, payload[0..27], L1_directory_bytes)
   ```
2. **Brick Metadata + L2 Slice Index CRC (`brick_crc`)**:
   ```text
   brick_crc(brick_id)     = join_crc(brick_id, brick_body[0 .. 2 + meta_len - 1], brick_l2_bytes)
   ```
3. **Per-Slice Payload CRC (`slice_crc`)**:
   ```text
   slice_crc(brick_id, s, raw_slice) = CRC32(le64(brick_id) || le32(s) || le32(len(raw_slice)) || raw_slice)
   ```

Any CRC mismatch MUST immediately fail parsing or decoding with `ZXDEC_ERR_CORRUPT`.

## 2. Container Framing, 32-Byte Header, and Two-Level Directories

### 2.1 Optional 5-Byte Outer Prefix

If the file has at least `5` bytes and bytes `0..4` equal ASCII `ZXV3D` (`5a 58 56 33 44`), set `prefix_offset = 5` and `payload_length = file_size - 5`. Otherwise set `prefix_offset = 0` and `payload_length = file_size`. All offsets in the remainder of this specification are relative to `prefix_offset`.

### 2.2 Fixed 32-Byte Header

| Payload Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u32 | Magic `0x3344585A` (ASCII `ZXD3`) |
| 4 | u32 | Format version, MUST be `0x00030302` |
| 8 | u32 | Volume `depth` (`Z`), `1 <= Z <= 65,536` |
| 12 | u32 | Volume `height` (`Y`), `1 <= Y <= 65,536` |
| 16 | u32 | Volume `width` (`X`), `1 <= X <= 65,536` |
| 20 | u32 | Exact sample and layout tag from §1.1 |
| 24 | u32 | `brick_count`, MUST equal computed `count` below |
| 28 | u32 | `header_crc`, verified over header bytes `0..27` and the full L1 directory |

Total uncompressed voxel bytes MUST satisfy `Z * Y * X * 2 <= 64 GiB`.

### 2.3 Brick Grid Geometry

Let `G = 8` (`kGroupDepth`) and spatial brick edge `E = 64` if `kind == 2` else `48`:

```text
nx        = ceilDiv(X, E)
ny        = ceilDiv(Y, E)
per       = nx * ny
nz_groups = ceilDiv(Z, 8)
count     = per * nz_groups    (MUST satisfy count <= 16,777,216)
```

Brick `id` (`0 <= id < count`) decomposes into grid coordinates and clipped spatial extents:

```text
gz = id // per,          rem = id % per
gy = rem // nx,          gx  = rem % nx
z0 = gz * 8,             d   = min(8, Z - z0)
y0 = gy * E,             h   = min(E, Y - y0)
x0 = gx * E,             w   = min(E, X - x0)
```

### 2.4 L1 Brick Directory and L2 Slice Directory

Define the three container section offsets (relative to `prefix_offset`):

```text
L1_offset   = 32
L2_offset   = 32 + 16 * count
data_offset = L2_offset + 7 * per * Z
```

Require `data_offset <= payload_length`.

#### L1 Brick Directory (`16 * count` bytes at `L1_offset`)

Entry `id` (`0 <= id < count`) is 16 bytes:

| Entry Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u64 | Brick body `offset` relative to `prefix_offset` |
| 8 | u32 | Brick body `length` (`6 <= length < 16,777,216`) |
| 12 | u32 | Reserved. Write zero. The signed profile requires zero. Legacy unsigned readers ignore the value. The field is always covered by `header_crc`. |

Entries MUST be strictly contiguous starting at `data_offset` (`offset[0] == data_offset`, `offset[i] == offset[i - 1] + length[i - 1]`) and MUST terminate strictly at `payload_length`.

#### L2 Slice Directory (`7 * per * Z` bytes at `L2_offset`)

Brick `id` owns `d` consecutive 7-byte slice descriptors (`7 * d` bytes) located at:

```text
l2_offset(id) = L2_offset + 7 * (z0 * per + (id % per) * d)
```

Each 7-byte descriptor for slice `s` (`0 <= s < d`) stores:

| Descriptor Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u24 (3 bytes LE) | `end_pos`: byte offset inside brick `id` where slice `s` payload ends |
| 3 | u32 | `slice_crc`: `slice_crc(id, s, brick_body[start_s .. end_pos - 1])` |

Let `end[0] = meta_len + 6` and `end[s + 1] = end_pos(s)`. Entries MUST satisfy `end[s] < end[s + 1] <= brick_len` for every `s`, and `end[d] == brick_len`.

## 3. Brick Body and 12-Context rANS Model

Each brick body at `[offset[id], offset[id] + length[id])` has the following framing:

| Relative Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u16 | `meta_len` (MUST be `>= 5` and `<= brick_len - 6`) |
| 2 | `meta_len` bytes | `meta_view`: 5-byte domain header + optional shared rANS model |
| `2 + meta_len` | u32 | `brick_crc` = `join_crc(id, brick_body[0 .. 2 + meta_len - 1], brick_l2_bytes)` |
| `6 + meta_len` | variable | `d` consecutive slice payloads delimited by L2 `end[s]` |

### 3.1 Brick Domain Header (First 5 Bytes of `meta_view`)

| Meta Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u16 or i16 | `lo`, the minimum voxel value for a modeled brick. Interpret as two’s complement for `0x101`. |
| 2 | u16 | `k_minus_1`: domain cardinality `k = k_minus_1 + 1` (`1..65,536`) |
| 4 | u8 | `flags`. Check the signed literal case first. Otherwise `shift = flags & 15` and `root = (flags & 16) != 0`. |

**Signed literal brick.** Only `0x101` permits `flags == 32`. The metadata MUST consist of exactly five bytes `00 00 00 00 20`. Each of the `d` slices MUST contain exactly `2 * w * h` bytes, using the clipped brick dimensions, little-endian signed two’s-complement samples in row-major order with X fastest. Check all plane lengths and verify each requested slice CRC before copying. This case has neither a constant marker nor an entropy model, even though the stored `k_minus_1` is zero. No other combination with bit 5 set is valid.

**Modeled and constant bricks** follow these constraints.

- `flags < 32`. The signed B48 profile permits only `0..15` in this branch.
- If `root` is set, require `kind == 4` (`B48root`) and `d > 1`.
- Compute the upper bound with a wide intermediate. Require `lo + (k - 1) * 2^shift <= 65535` for unsigned samples or `<= 32767` for signed samples. `k` may be 65536.

Let `model_bytes = meta_view[5 .. meta_len - 1]`.

- **Constant brick (`k == 1`)**. Fill with `lo` in the declared sample type and verify every slice CRC in this brick. Signed constants require `flags == 0`, no model bytes and one byte `00` per slice. Readers preserve legacy unsigned constant-payload compatibility.
- **Shared model (`kind in {1, 2, 4}` and `k > 1`)**: `model_bytes` MUST decode cleanly into one 12-context `RansTable` with zero trailing bytes, shared by all `d` slices in the brick.
- **Solo per-slice model (`kind == 3` and `k > 1`)**: `model_bytes` MUST be empty. Instead, each slice payload begins with its own serialized 12-context `RansTable` immediately preceding the slice rANS stream.

### 3.2 12-Context rANS Model Serialization

Parameters: `kPower = 8`, `kSlots = 256`, `kContexts = 12`, `kNorm = 65,536`.

Contexts `c = 0 .. 11` are serialized sequentially:

1. Read a 40-bit little-endian active-symbol bitmask (`u32 low` + `u8 high`, bits `0..39`). If `mask == 0`, context `c` is inactive (selecting it during slice decode is an error).
2. For each set bit index `j` in ascending order:
   - If `j` is NOT the highest set bit, read a variable-length frequency `f` by reading `u8 b0`. If `b0 < 128`, set `f = b0`. Otherwise read `u8 b1` (`1 <= b1 < 32`) and set `f = (b0 & 127) | (b1 << 7)`.
   - If `j` IS the highest set bit, set `f = 256 - base`.
   - Require `1 <= f <= 256 - base`, assign slots `[base, base + f)` to symbol `j`, and advance `base += f`.
3. Symbol `j` (`0..39`) defines bypass bit width `bw` and prefix `pfx`:
   ```text
   if j < 16:  bw = 0,                      pfx = j
   else:       bw = 3 + ((j - 16) >> 1),    pfx = 2 + (j & 1)
   ```

## 4. Slice Bitstream and Voxel Reconstruction

For a nonconstant modeled brick, after verifying `slice_crc` (and parsing the per-slice `RansTable` when `kind == 3`), a slice payload MUST contain at least `30` bytes:

| Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | 4 × u32 | Initial rANS states `states[0..3]`, each MUST be `>= 65,536` |
| 16 | u16 | `bypass_bits` (`<= 14 * w * h`), `bypass_len = ceilDiv(bypass_bits, 8)` |
| 18 | `rans_len` bytes | Even-length stream of 16-bit LE rANS renormalization words (`rans_len = remaining - bypass_len - 12`, `rans_len >= 0`, `rans_len % 2 == 0`) |
| `18 + rans_len` | `bypass_len` bytes | LSB-first packed bypass bits. Unused high bits of the last byte (`bypass_bits % 8 != 0`) MUST be zero |
| `end - 12` | 12 bytes | Zero guard trailer (all 12 bytes MUST be `0x00`) |

### 4.1 4-Lane rANS Decoding and Spatial / Inter-Slice Reconstruction

Initialize `prev[0..w-1] = 0` and error magnitude row `err[-1..w] = 0` (borders padded with 0). For each row `y = 0 .. rows_needed - 1` (partial-row queries such as XZ slices or ROIs may stop after row `y0 + ny - 1`):

1. **Entropy pass across `x = 0 .. w - 1`**:
   - Maintain `enw` (`0` at `x = 0`, updated to previous `err[x]` before overwriting `err[x]`).
   - Context bucket: `c = min(11, bw((4 * err[x] + enw + err[x + 1]) >> 2))`, requiring context `c` to be active.
   - Select lane `st = states[(y * w + x) & 3]`, `slot = st & 255`, look up `(base, freq, bw, pfx)` in `table[c][slot]`.
   - Advance state: `st = (st >> 8) * freq + slot - base`. If `st < 65,536`, read next little-endian `u16` from the rANS cursor and set `st = (st << 16) | word`.
   - Read `bw` bypass bits LSB-first from the bypass stream starting at bit offset `pos`, advancing `pos += bw`.
   - Reconstruct folded residual `z = (pfx << bw) | bypass_val` (MUST satisfy `cursor <= bypass_start`, `pos <= bypass_bits`, and `z < k`).
   - Unfold: `delta[x] = (z >> 1) XOR -(z & 1)`. Update `err[x] = (z + 1) // 2`.
2. **Spatial MED pass across `x = 0 .. w - 1`**:
   - Initialize `nw = prev[0]`, `west = prev[0]`.
   - For each `x`:
     - `north = prev[x]`, `pred = med(west, north, nw)`.
     - Modular wrap into `[0, k)`: `a = pred + delta[x]`, `v = a + k` if `a < 0` else (`a - k` if `a >= k` else `a`).
     - Update `nw = north`, `west = prev[x] = v`.
     - If `root == true` and `s > 0`, let `anchor_idx = (anchor[y * w + x] - lo) >> shift` and set `res = (v + anchor_idx) mod k`. Otherwise set `res = v`.
     - The output voxel is `lo + res * 2^shift` in the declared 16-bit type. Signed samples use no offset, normalization, windowing or unit conversion.

When decoding a full slice (`rows_needed == h`), the decoder MUST additionally verify exact stream termination: `cursor == bypass_start`, `pos == bypass_bits`, and `states[0..3] == 65,536`.

## 5. Orthogonal Slicing and 3D ROI Access Semantics

Use `zxdec_get_info` to inspect `sample_type`. The 2.2.0 functions `zxdec_volume_read_full_typed`, `zxdec_volume_read_rois_typed` and `zxdec_volume_read_slice_typed` accept the declared sample type and a byte capacity. Output uses native byte order on the host. Passing a mismatched sample type or calling a legacy unsigned read function on a signed volume returns `ZXDEC_ERR_UNSUPPORTED` without writing the destination.

A batch can decode a shared brick once and scatter samples in request order, preserving duplicates and overlaps. Partial reads check the header and L1, each visited brick’s metadata and L2, and each decoded slice CRC. They do not certify unrelated payloads. Constant bricks and root dependencies follow the additional checks above.

| Query | Bricks Touched | Slices / Rows Decoded per Brick | Output Buffer Layout (`uint16_t` or `int16_t`) |
|---|---|---|---|
| **XY (`ZXDEC_AXIS_XY`, index `z`)** | Single Z-group `gz = z // 8`, all `(gy, gx)` | Slice `s = z - z0` (plus `s = 0` first if `root && s > 0`), all `h` rows | `[Y][X]`, exact minimum `Y * X * 2` bytes (`dst_bytes >= required`) |
| **XZ (`ZXDEC_AXIS_XZ`, index `y`)** | Single Y-band `gy = y // E`, all `(gz, gx)` | All `d` slices, **early row stop at `local_y + 1` rows** (`y - y0 + 1`) | `[Z][X]`, exact minimum `Z * X * 2` bytes (`dst_bytes >= required`) |
| **YZ (`ZXDEC_AXIS_YZ`, index `x`)** | Single X-band `gx = x // E`, all `(gz, gy)` | All `d` slices, all `h` rows, extracting column `local_x = x - x0` | `[Z][Y]`, exact minimum `Z * Y * 2` bytes (`dst_bytes >= required`) |
| **3D ROI Batch (`zxdec_volume_read_rois`)** | Bricks intersecting each `(z, y, x, depth, height, width)` | Slices `z0..z0+nz-1` (plus `s = 0` first if `root && z0 > 0`), **early row stop at `y0 + ny` rows** | Concatenated ROI blocks, each `[depth][height][width]`, exact minimum `sum(depth * height * width * 2)` bytes (`dst_bytes >= required` on `v2.1.1+`) |
| **Full Volume (`zxdec_volume_read_full`)** | All `count` bricks | All `d` slices and `h` rows | `[Z][Y][X]`, exact minimum `Z * Y * X * 2` bytes (`dst_bytes >= required` on `v2.1.1+`) |

*(Note: On `libzxdec 2.1.1+`, `zxdec_volume_read_full()`, `zxdec_volume_read_rois()`, and `zxdec_volume_read_slice()` all accept `dst_bytes >= required_bytes` and return `ZXDEC_ERR_BUFFER_TOO_SMALL` when the buffer is too small. Historical `libzxdec 2.1.0` required exact `dst_bytes == exact_required_bytes` on `zxdec_volume_read_full()` and `zxdec_volume_read_rois()` and reported mismatches as `ZXDEC_ERR_CORRUPT`.)*

## 6. Conformance Vectors

The repository bundles two `16 x 64 x 64` (`131,072` raw bytes, 8 bricks, 64 CRC-32 verified slices) public conformance fixtures that decode bit-identically to the same `uint16_t` volume (`SHA-256 f906c8b1cee3f921122f9ab23e1e14b762d74e89ac541c7f1a12fb5f1cef2e15`):

- [`libzxdec/tests/fixtures/sample.zxv3d`](../../libzxdec/tests/fixtures/sample.zxv3d) (`12,730` bytes, `ZXD3` `kind = 1` `B48`)
- [`libzxdec/tests/fixtures/sample_b48root.zxv3d`](../../libzxdec/tests/fixtures/sample_b48root.zxv3d) (`10,489` bytes, `ZXD3` `kind = 4` `B48root`)

The [independent Python verifier](verify_specs.py) checks the header, both indexes, three CRC-32 tiers and decoded sample hashes. In addition to the two unsigned files, it checks signed B48 (`0x101`) literal, constant and modeled bricks with and without the optional prefix. [The typed API tests](../../libzxdec/tests/test_volume_types.cpp) exercise the matching vectors in the library.
