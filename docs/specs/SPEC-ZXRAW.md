# ZXRAW — Bit-Level Specification v1.0

English normative text · Apache-2.0

This product includes DNG technology under license by Adobe.
Adobe’s public DNG Specification Patent License requires this attribution. It implies no Adobe endorsement, certification or partnership.
For the scope of optional DNG companion interoperability and the exclusion of other file formats, see [NOTICE](../../NOTICE).

This document specifies the public `ZXRW` (v1, v2, and v3) lossless camera sensor RAW format decoded by the Apache-2.0 standalone library `libzxdec`, including container framing, ADC code maps, whitelisted strip decoding modes, optional DNG companion metadata, linearization, black/white normalization, and RGB8 preview rendering. File extensions are advisory, and compliant readers identify the format by header signature.

## 1. Scope, Public Whitelist, and Conventions

Byte offsets start at zero. Multi-byte integers in `ZXRW` headers, maps, strip indices, and entropy streams are little-endian. Signed integers use two's complement. In formulas `ceilDiv(a, b) = (a + b - 1) // b`, `unfold(u) = (u >> 1) XOR -(u & 1)`, `med(a, b, c) = a + b - clamp(c, min(a, b), max(a, b))`, and `bw(0) = 0`, `bw(n) = 1 + floor(log2(n))` for `n > 0`.

Sample coordinates `(x, y, c)` have phase index:

```text
phase(x, y, c) = (y & 1) * 2 + (x & 1)   if bayer == 1
               = c                       if bayer == 0
```

All dimensions MUST satisfy `w > 0`, `h > 0`, `1 <= ch <= 4`, and `w * h * ch <= 2^30`. When `bayer == 1`, `ch` MUST equal `1`, and `cfa[0..3]` (top-left, top-right, bottom-left, bottom-right) MUST be a valid 2x2 RGB Bayer permutation containing one `0` (Red), two `1` (Green) on opposite diagonals (`(cfa[0] == 1) == (cfa[3] == 1)`), and one `2` (Blue).

### 1.1 Public strip modes and sensor rectangles

In `libzxdec` 2.2.0, a null region or `(0, 0, w, h)` selects the full sensor. A partial rectangle `(x, y, width, height)` MUST be nonempty and inside the original sensor bounds. Both reads return original sensor codes, before orientation, linearization or demosaicing. Bayer phase uses absolute sensor coordinates.

The archive index is validated at open. A full read MUST check every strip mode against the version and sensor layout before writing any output. A partial read checks and decodes only intersecting strips. An excluded mode (`0`, `9`, or `12`) in any checked strip returns `ZXDEC_ERR_UNSUPPORTED`. A successful crop does not validate other strip payloads.

- `zxdec_raw_read_u16()` packs rows tightly. Its capacity MUST be at least `width * height * ch` **uint16_t elements**.
- `zxdec_read_image()` takes capacity and row stride in **bytes**. Zero selects `tight = width * ch * 2`. An explicit stride MUST be at least `tight`. The minimum capacity is `(height - 1) * effective_stride + tight`. Row padding is left untouched.
- `zxdec_raw_linearize_u16()` applies the optional LUT separately. A callback failure reading the companion metadata or LUT returns `ZXDEC_ERR_IO` at open. Legacy v1 `flags == 2` has no metadata extraction or calibrated preview (`has_preview = 0`).

### 1.2 Container Integrity

`ZXRW` contains no built-in sensor-strip CRC. Structural framing, strip extents, rANS terminal states, and companion DNG tag bounds are strictly validated. For long-term archival verification against storage bit-flips, pair `.zxraw` archives with external SHA-256 manifests or checksummed filesystems.

## 2. File Header (80 Bytes Fixed)

| Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | 4 bytes | `5a 58 52 57` (ASCII `ZXRW`) |
| 4 | u16 | Format version: `1`, `2`, or `3` |
| 6 | u16 | Header byte length, MUST be `80` |
| 8 | u32 | Sensor width `w` |
| 12 | u32 | Sensor height `h` |
| 16 | u8 | Channels `ch` (`1..4`, MUST be `1` when `bayer == 1`) |
| 17 | u8 | Sensor bit depth `bits` (`1..16`) |
| 18 | u8 | Bayer flag `bayer` (`0` = LinearRaw / multi-channel, `1` = 2x2 Bayer CFA) |
| 19 | u8 | Preset indicator `preset` (`0` or `1`) |
| 20 | 4 × u8 | `cfa[0..3]` (`0 = R`, `1 = G`, `2 = B` in 2x2 raster order) |
| 24 | u16 | Nominal strip height `strip`, MUST be `32` or `64` |
| 26 | u16 | `black_hint`, predictor context black-level reference |
| 28 | u32 | Strip count `N`, MUST equal `ceilDiv(h, strip)` |
| 32 | u32 | Map block length `map_size`, `<= 80 + 4 * (7 + 131,072)` |
| 36 | u64 | `meta_size` (MUST be `0` in v3, where metadata length is `file_size - meta_at`) |
| 44 | u64 | `meta_raw` (MUST be `0` in v3, in v1/v2 `<= original + 8 + 8 * (original // 9 + 1)`) |
| 52 | u64 | `payload`, total byte length of all `N` strips |
| 60 | u64 | `original`, original DNG byte size (`<= UINT32_MAX`, MUST be `0` in v3) |
| 68 | u32 | Header `black` level field |
| 72 | u32 | Header `white` level field |
| 76 | u32 | `flags` (`0..2` in v1/v2, MUST be `0` in v3) |

## 3. Section Order, ADC Code Maps, and Strip Directory

Let `index_bytes = 80 + map_size + 4 * N`. File layout depends on `version`:

- **v1 and v2**: `[80B Header] [map_size Map Block] [4*N Strip Lengths] [meta_size Metadata Block] [payload Strip Data]`. The strip payloads MUST end strictly at `file_size`.
- **v3**: `[80B Header] [map_size Map Block] [4*N Strip Lengths] [payload Strip Data] [Optional Trailing DNG Companion]`. Here `meta_at = index_bytes + payload` and `meta_size = file_size - meta_at` (zero bytes for a sensor-only stream).

### 3.1 Map Block and `COL1` Color Descriptor

In **v2**, the final `80` bytes of the map block MUST be a `COL1` color descriptor (`map_size >= 80`), and the first `map_size - 80` bytes hold the 4 ADC maps. In **v1** and **v3**, all `map_size` bytes hold the 4 ADC maps.

`COL1` descriptor layout (80 bytes):

| Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u32 | Magic `0x314C4F43` (ASCII `COL1`) |
| 4 | u32 | EXIF orientation (`1..8`) |
| 8 | u32 | `valid` flag (`0` or `1`) |
| 12 | 4 × f32 | Per-phase `black[0..3]` (finite IEEE binary32) |
| 28 | 4 × f32 | Per-phase `white[0..3]` (finite, `white[i] > black[i]` when `valid == 1`) |
| 44 | 9 × f32 | 3x3 camera-to-linear-sRGB `matrix[0..8]` (finite, invertible if `valid == 1`, otherwise treated as `valid = 0`) |

### 3.2 Four-Phase ADC Code Maps

The ADC map section contains exactly 4 sequential `CodeMap` records (for phases `0..3`), consuming the ADC map bytes with zero trailing data:

| Relative Offset | Type | Field and Constraint |
|---:|---|---|
| 0 | u16 | `base` |
| 2 | u8 | `shift` (`0..15`) |
| 3 | u32 | `n`, sparse entry count (`0..65,536`) |
| 7 | `n` × u16 | Strictly increasing `values[0 .. n - 1]` |

After a strip decoder reconstructs ranked unsigned 16-bit code `r` at `(x, y, c)` with phase `p = phase(x, y, c)`, the raw sensor sample is restored as:

```text
if maps[p].n == 0:
    raw = maps[p].base + (r << maps[p].shift)   (MUST be <= 65535)
else:
    require r < maps[p].n
    raw = maps[p].values[r]
```

### 3.3 Strip Directory

Immediately after the map block are `N` little-endian `u32` strip byte lengths. Every strip length MUST be nonzero, and the sum of all `N` strip lengths MUST equal `payload`. Strip `i` covers `rows = min(strip, h - i * strip)` rows starting at sensor row `i * strip`.

## 4. Auxiliary Section Decompression (`expand`)

Several strip headers and metadata sections use `expand(stream, expected_size)`:

1. **Legacy RFC 8878 Zstandard frame**: If the first 4 bytes are `28 b5 2f fd`, decode one dictionary-free Zstandard frame (frame header descriptor low 5 bits MUST be zero, meaning no dictionary ID, no content checksum, no reserved bits) producing exactly `expected_size` bytes.
2. **Native `ZT` container**: Otherwise, bytes `0..1` MUST be ASCII `ZT` (`5a 54`), followed by `u8 method`:
   - `method = 0`: Uncompressed literal bytes of exact length `expected_size`, zero trailing bytes.
   - `method = 1`: Lightweight LZ byte stream loop until `stream` ends, outputting exactly `expected_size` bytes:
     - Read `u8 tag`.
     - If `tag < 128`: copy `n = tag + 1` (`1..128`) literal bytes from the stream.
     - If `tag >= 128`: read `u16 dist` (`1 <= dist <= written`), copy `n = tag - 125` (`3..130`) bytes from `out[written - dist]` forward (byte-wise overlap supported when `dist < n`).

## 5. Strip Framing, Entropy Coding, and Whitelisted Modes

Byte 0 of each strip is `u8 mode`, followed by mode-specific payload. Public modes are `1..8` in v1 and `1..8, 10, 11, 13` in v2/v3, subject to the layout requirements below. Apart from the excluded modes in §1.1, an unknown mode or one incompatible with the version or layout returns `ZXDEC_ERR_CORRUPT`.

| `mode` | Name | Status in `libzxdec` | Summary |
|---:|---|---|---|
| `0` | Rice | `ZXDEC_ERR_UNSUPPORTED` | Excluded legacy mode |
| `1` | `Independent` | Supported | Same-phase MED + 4-lane rANS, flat phase context (`ph * 27`) |
| `2` | `Guided` | Supported | 2-pass green-guided Bayer prediction + 4-lane rANS, flat phase context |
| `3` | `IndependentContext` | Supported | Mode 1 + 27-state light/gradient context per phase |
| `4` | `GuidedContext` | Supported | Mode 2 + 27-state light/gradient context per phase |
| `5` | `SplitZstd` | Supported | `expand()` split low/high folded vertical deltas (`stride = w * ch * (bayer ? 2 : 1)`) |
| `6` | `Absolute` | Supported (Bayer) | 4-phase absolute-value rANS over 10-bit symbols `0..1023` |
| `7` | `LocalFit` | Supported (Bayer) | 256-col cell quantized 9-feature integer regression (2-pass) + rANS |
| `8` | `TwoGreen` | Supported (Bayer) | Mode 7 with separated 2-green passes and diagonal green guides (3-pass) |
| `9` | Group | `ZXDEC_ERR_UNSUPPORTED` | Excluded legacy grouped mode |
| `10` | `NoiseFit` | Supported (Bayer) | Mode 7 + per-strip noise floor and per-cell green gains |
| `11` | `Lifted` | Supported (Bayer) | 4-phase checkerboard lifting (`d = 4, 2, 1`) with green guides + rANS |
| `12` | PatchedGroup | `ZXDEC_ERR_UNSUPPORTED` | Excluded legacy grouped mode |
| `13` | `TileLanes` | Supported (Bayer, `w % 2048 == 0`) | 256-col 8-tile SIMD-aligned regression + block-scaled 4-lane rANS |

### 5.1 Shared 4-Lane rANS Stream (`RansReader`, Modes `1..4, 7, 8, 10, 11`)

Parameters: `ALPHABET = 112`, `CONTEXTS = 108`, `SCALE = 12`, `TOTAL = 4096`, `RANS_L = 2^23`.

Token mapping for symbol `s` (`0 <= s < 112`):

```text
if s < 16:
    extra_bits(s) = 0
    base(s)       = s
else:
    extra_bits(s) = 1 + (s - 16) // 8
    base(s)       = (8 + ((s - 16) % 8)) << extra_bits(s)
```

Wire framing of `RansReader`:

1. `u32 table_raw_bytes` (`<= 108 * (1 + 3 * 112)`), `u32 table_packed_bytes`, followed by `table_packed_bytes` decompressed via `expand()` to `table_raw_bytes`.
2. Inside the decompressed model table, 108 contexts appear in order `c = 0..107`. Each context starts with `u8 count`. If `count == 0`, the context is inactive (selecting it is an error). Otherwise read `count` pairs of `(u8 sym < 112, u16 freq > 0)` with distinct symbols summing to `4096`.
3. `u32 extra_len`, followed by `extra_len` bytes of LSB-first packed extra bits.
4. `4 × u32` initial rANS states (`states[0..3]`, each `>= 2^23`).
5. Remaining bytes form the shared byte renormalization stream.

To decode event `e` in context `c`: select lane `x = states[e & 3]`, `at = x & 4095`, look up symbol `s` covering slot `at`, update `x = freq[c][s] * (x >> 12) + at - start[c][s]`, while `x < 2^23` set `x = (x << 8) | next_byte`. Value is `s` if `s < 16`, else `base(s) + read_lsb_bits(extra_bits(s))`. At end of strip, all 4 states MUST equal `2^23`, the rANS byte stream MUST be exhausted, and the extra bit-reader MUST have zero unread non-zero bits (`< 8` zero pad bits left).

### 5.2 Modes `1..4`: Causal MED and Green-Guided Prediction

Let `step = 2` for Bayer and `1` otherwise. In `Independent` (`1, 3`), a single raster pass predicts each sample from same-phase neighbors `(l, u, ul)` using `med(l, u, ul)` (substituting `u` when `x < step`, `l` when `y < step`, `0` at origin).

In `Guided` (`2, 4`) on Bayer strips, pass 0 decodes all Green samples (`cfa == 1`): for `y > 0`, diagonal gradient weights `gl, gr` blend `nw, ne` into `diagonal`, and `p = (3 * diagonal + med_p + 2) // 4` when `y >= 2` (else `diagonal`). Pass 1 decodes Red and Blue samples using the 4-neighbor rounded average of decoded surrounding Greens as `base`, predicting the residual plane `a[i] - base` with `med(l, u, ul)`.

Predicted value is `prediction = clamp(p + base, 0, 65535)`. Context index is `ph * 27` for modes `1, 2`. For modes `3, 4`, add `light * 9 + grad`, where:

```text
activity = (|l - ul| + |u - ul| + err_left + err_above + 2) // 4
grad     = min(8, bw(activity))
level    = max(0, prediction - black_hint)
light    = 0 if level < 32 else (1 if level < 256 else 2)
```

Reconstruct `a[i] = (prediction + unfold(v)) mod 2^16`.

### 5.3 Mode `5`: Split Byte-Plane Vertical Delta (`SplitZstd`)

Decompress payload via `expand(body, 2 * n)`. Let `stride = w * ch * (2 if bayer else 1)`. For `i = 0 .. n - 1`, form folded 16-bit residual `z = bits[i] | (bits[n + i] << 8)` and reconstruct `a[i] = (unfold(z) + (a[i - stride] if i >= stride else 0)) mod 2^16`.

### 5.4 Mode `6`: 4-Phase Absolute rANS (`Absolute`, Bayer Only)

Wire layout: `u32 tab_len`, `tab_len` bytes decompressed via `expand()` to `4 * 1024 * 2 = 8192` bytes (four 1024-entry `u16` frequency tables, each summing to `4096`), `4 × u32` initial rANS states (`>= 2^23`), and byte renormalization stream. Decodes `n` samples directly in raster order using phase table `phase(x, y, 0)` and lane `i & 3`, requiring all states to terminate at `2^23`.

### 5.5 Modes `7, 8, 10`: Local Cell Integer Regression (`LocalFit`, `TwoGreen`, `NoiseFit`)

Bayer only. Strip columns are partitioned into `cells = ceilDiv(w, 256)` cells (`count = 4 * cells` phase-cell groups).

Wire layout: `u32 param_len`, followed by `param_len` bytes decompressed via `expand()` to `count * 9 * 2 + (2 + count * 2 if mode == 10 else 0)` bytes, followed immediately by a `RansReader` stream (§5.1).

- If `mode == 10` (`NoiseFit`): read `u16 noise` (`<= 63`), then `count` `u16` green gains (`<= 1024`). Light threshold is `floor = 16 + 8 * noise` (else `32`).
- Read `count` arrays of 9 signed `i16` coefficients `co[cell * 4 + ph][0..8]`.

Pass structure and guide planes (`guide[0..w*h-1]`):

- **Modes `7, 10` (2 passes)**:
  - **Pass 0 (Green, `cfa[ph] == 1`)**: `guide[i] = 0` (unguided).
  - **Pass 1 (Chroma R/B, `cfa[ph] != 1`)**: For each non-Green sample `(x, y)`, compute the rounded average of all in-bounds 4-axial decoded Green neighbors `(x-1, y)`, `(x+1, y)`, `(x, y-1)`, `(x, y+1)`: `g = (sum + num // 2) // num` (or `0` if `num == 0`). Set `guide[i] = g` for mode `7`, or `guide[i] = (g * gains[(x // 256) * 4 + ph] + 128) // 256` for mode `10`.
- **Mode `8` (`TwoGreen`, 3 passes)**: Let `anchorGreen = 0` if `cfa[0] == 1` else `1`.
  - **Pass 0 (Anchor Green on even rows `y = 0, 2, ...`, `x = anchorGreen, anchorGreen + 2, ...`)**: `guide[i] = 0` (unguided).
  - **Pass 1 (Second Green on odd rows `y = 1, 3, ...`, `x = 1 - anchorGreen, ...`)**: Collect in-bounds diagonal pass-0 Green neighbors `d0 = (x-1, y-1)`, `d1 = (x+1, y-1)`, `d2 = (x-1, y+1)`, `d3 = (x+1, y+1)` and base mean `g = (sum + count // 2) // count` if `count > 0` else `0`. When all 4 diagonal neighbors exist, let `e1 = |d0 - d3|` and `e2 = |d1 - d2|`: if `2 * e1 + 2 < e2` set `g = (2 * g + d0 + d3 + 2) // 4`, and if `2 * e2 + 2 < e1` set `g = (2 * g + d1 + d2 + 2) // 4`. Store `guide[i] = g` (guided pass).
  - **Pass 2 (Chroma R/B)**: Identical 4-axial Green `guide[i]` as mode `7` Pass 1 (guided pass).

Let `dy = 2 * w` and define the residual plane `v[i] = a[i] - guide[i]`. For each sample `(x, y)` (index `i = y * w + x`, phase `ph = phase(x, y, 0)`, coefficient vector `co = co[(x // 256) * 4 + ph]`), compute same-phase neighbors with exact boundary substitutions:

```text
l      = v[i - 2]       if x >= 2           else (v[i - dy] if y >= 2 else 0)
u      = v[i - dy]      if y >= 2           else l
ul     = v[i - dy - 2]  if x >= 2 & y >= 2  else u
ur     = v[i - dy + 2]  if x + 2 < w & y >= 2 else u
l2     = v[i - 4]       if x >= 4           else l
u2     = v[i - 2 * dy]  if y >= 4           else u
target = med(l, u, ul)
```

Define the two pass-dependent auxiliary taps `(n1, n2)` (including exact centering `- target` on unguided passes and boundary fallbacks):

- **Mode `8` Pass 0 (anchor Green, `split == true` and `ph == anchorGreen`)**:
  ```text
  n1 = (v[i - dy - 4]     if y >= 2 & x >= 4      else l) - target
  n2 = (v[i - 2 * dy + 2] if y >= 4 & x + 2 < w   else u) - target
  ```
- **Modes `7, 10` Pass 0 (unsplit Green, `cfa[ph] == 1` and `split == false`)**:
  ```text
  n1 = (a[i - w - 1]      if y >= 1 & x >= 1      else u) - target
  n2 = (a[i - w + 1]      if y >= 1 & x + 1 < w   else u) - target
  ```
- **Guided passes (chroma R/B pass in modes `7, 8, 10`, and odd-row Green Pass 1 in mode `8`)**:
  ```text
  n1 = (guide[i] - guide[i - 2])  if x >= 2 else 0
  n2 = (guide[i] - guide[i - dy]) if y >= 2 else 0
  ```
  *(Note: guided `n1, n2` are already guide differences and MUST NOT subtract `target`.)*

Form the 9-element signed integer feature vector `f = [l - target, u - target, ul - target, ur - target, l2 - target, u2 - target, n1, n2, 16]` and evaluate the integer prediction using arithmetic right-shift (`>> 8`, i.e., floor division by `256` on signed two's-complement 64-bit sums):

```text
sum64 = 128 + sum_{j=0..8} co[j] * f[j]
p     = clamp(target + (sum64 >> 8) + guide[i], 0, 65535)
```

*(On interior pixels `x >= 4, x + 2 < w, y >= 4`, factoring `center = 256 - sum_{j=0..k-1} co[j]` with `k = 6` on guided passes and `k = 8` on unguided passes produces the algebraically identical `sum64`.)*

Compute `activity = (|l - ul| + |u - ul| + (errors[i - 2] if x >= 2 else 0) + (errors[i - dy] if y >= 2 else 0) + 2) // 4`, `level = max(0, p - black_hint)`, and context `ph * 27 + (0 if level < floor else 9 if level < 8 * floor else 18) + min(8, bw(activity))`. Reconstruct `a[i] = (p + unfold(v_tok)) mod 2^16`, update `v[i] = a[i] - guide[i]`, and record `errors[i] = |a[i] - p|`.

### 5.6 Mode `11`: 4-Phase Checkerboard Lifting (`Lifted`)

Bayer only. Wire layout: 4 records of `(u16 gain <= 1024, u8 noise <= 63)` followed by a `RansReader` stream (§5.1). Phases are decoded sequentially in color order `{first Green, second Green, Red, Blue}`.

For each phase `ph`, dimensions are `pw = (w + 1 - (ph & 1)) // 2`, `ph_h = (h + 1 - (ph >> 1)) // 2`. Phase 0 uses zero `base`, while subsequent phases compute a 4-neighbor guide from previously decoded Greens (diagonal neighbors for the second Green, axial neighbors for R/B) scaled by `(g * gain + 128) // 256`.

Within each phase, decode:

1. Coarse 8x8 anchor grid (`y = 0, 8, ...`, `x = 0, 8, ...`) using `med(l, u, ul)` with activity `(|l - ul| + |u - ul|) // 2`.
2. Refinement steps `d = 4, 2, 1`, each with two sub-passes: pass 0 predicts diagonal centers `(x, y)` from `(±d, ±d)` neighbors, pass 1 predicts axial midpoints from `(±d, 0)` and `(0, ±d)` neighbors. When all 4 neighbors exist, directional edge weighting tilts `p` from `(a0+a1+b0+b1)//4` toward `(3*(a0+a1)+b0+b1+4)//8` if `2*|a0-a1| + 1 + noise < |b0-b1|` (and symmetrically for `b`). Context uses `t = 16 + 8 * noise`.

### 5.7 Mode `13`: 8-Tile SIMD Lanes (`TileLanes`)

Bayer only, requiring `w % 2048 == 0` (`laneWidth = 256`, `tiles = w // 256`, processed in groups of 8 tiles).

Wire layout:

1. `u32 coeff_bytes`, followed by `coeff_bytes` decompressed via `expand()` to `tiles * 4 * 9 * 2` bytes of signed `i16` regression coefficients (4 phases per tile, 9 features each).
2. Block-scaled residual stream (`block_read`, `MODELS = 32`, `ALPHABET = 112`):
   - `u8 part` (MUST be `16`, `32`, or `64`), `block_count = ceilDiv(n, part)`.
   - `u32 table_bytes`, decompressed via `expand()` to `32 * 112 * 2 + block_count` bytes: 32 frequency tables (`u16[112]`, each summing to `0` or `4096`) followed by `block_count` model class bytes (`< 32`, referencing active models).
   - `u32 extra_bytes` + LSB-first extra-bit buffer, `4 × u32` initial rANS states (`>= 2^23`), and byte renormalization stream.
   - Outputs `n` folded residuals partitioned sequentially per tile (`tileSize = 256 * rows` events per tile: pass 0 Greens then pass 1 R/B).

Each tile reconstructs independently with 2-pass local regression (pass 0 Green, pass 1 4-neighbor Green guide + R/B) using the same 9-feature integer predictor as §5.5 (`>> 8` with `+128` rounding). Reconstructed ranked samples MUST satisfy `0 <= value <= 4095`.

## 6. DNG Companion Metadata, Linearization, and RGB8 Preview

### 6.1 Companion Metadata Framing

- **v3 trailing companion (`meta_size > 0`)**:
  - **Indexed `ZM03` envelope**: Begins with ASCII `ZM03` (`5a 4d 30 33`), `u32 original_dng_size`, `u32 hole_count` (`1..262,144`), `hole_count` sorted non-overlapping `(u32 offset, u32 length)` sensor-payload hole descriptors, followed by `original_dng_size - sum(hole_lengths)` concatenated non-CFA DNG bytes.
  - **Plain stripped TIFF/DNG**: Starts with classic TIFF byte-order marker (`II` or `MM`, version `42`), either self-contained before CFA data or with a single sensor gap between byte 8 and `first_ifd`.
- **v1/v2 metadata block**: `flags == 0` stores an uncompressed skeleton envelope (`u32 original_size`, `u32 hole_count`, hole descriptors, non-CFA bytes), `flags == 1` stores it compressed via `expand()`.

### 6.2 Linearization, Black/White Levels, and Preview Pipeline

When parsing a valid DNG companion (classic TIFF, PhotometricInterpretation `32803` CFA or `34892` LinearRaw, 10/12/14/16-bit unsigned):

- **Linearization (Tag `50712`, `LinearizationTable`)**: Optional `SHORT` LUT of `1..65,536` entries (validated not to overlap CFA payload). Applied via `zxdec_raw_linearize_u16()` as `sample = lut[min(sample, len(lut) - 1)]`.
- **Black and White Levels (Tags `50713`, `50714`, `50717`)**: `BlackLevelRepeatDim` (`1x1` or `2x2`) maps `BlackLevel` onto the 4 CFA phases. Default `BlackLevel` is `0` and default `WhiteLevel` is `(1 << bits) - 1`. Normalized linear sensor value per phase `p` is `max(0, v - black[p]) / (white[p] - black[p])`.
- **Color Calibration and Exposure**: Dual-illuminant ColorMatrix (`50721/50722`), CameraCalibration (`50723/50724`), AnalogBalance (`50727`), AsShotNeutral (`50728`), CalibrationIlluminant (`50778/50779`), optional ForwardMatrix (`50964/50965`), Orientation (`274`, `1..8`), and BaselineExposure (`50730 + 51109`, clamped `[-6, +6]` EV) derive the 3x3 linear-sRGB matrix via Bradford chromatic adaptation to D65.
- **RGB8 Previews (`zxdec_raw_read_preview_rgb8`)**: Available when `bayer == 1` and color profile is valid. Applies linearization, black/white normalization, either 2x2 half-resolution demosaic (`ZXDEC_RAW_PREVIEW_HALF`, dimensions `ceilDiv(w, 2) x ceilDiv(h, 2)`) or 5x5 Malvar-He-Cutler demosaic (`ZXDEC_RAW_PREVIEW_MALVAR`, full `w x h`), smooth highlight rolloff onto `AsShotNeutral`, 3x3 color matrix, 8192-entry sRGB transfer LUT, and EXIF orientation transform.

## 7. Conformance Vector

The repository bundles [`libzxdec/tests/fixtures/sample.zxraw`](../../libzxdec/tests/fixtures/sample.zxraw) (`9,142` bytes), a `ZXRW` v3 `128x96` 14-bit RGGB Bayer sensor image decoding to `24,576` raw `uint16_t` bytes (`SHA-256 6d62b420684e5b70d3886db87f059b2f61aaa8c1dbd912138652e91260897241`). Independent bit-level header, map, and strip directory verification is provided by `verify_specs.py`.
