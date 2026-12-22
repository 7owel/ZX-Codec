# ZXV1 Intermediate — Bit-Level Specification v1.0

English normative text · [简体中文](SPEC-ZXV1.zh-CN.md)

This specification defines the `ZXV1INT` all-intra video container, the `ZIF1`/`ZIF2`/`ZIF3` frame packet revisions, and the optional mastering tail used by the `ZXV1` v1 codec and C ABI. A clip contains planar sample values and their declared interpretation. Frame prediction state starts anew for every packet. Implementations MUST preserve frame order, signed presentation times, durations and all decoded sample values, including color behind zero alpha.

## 1. Notation and validation

Offsets and lengths are in bytes. Integers wider than one byte are little-endian. Signed integers are two's complement. Array indexes are zero-based, row order is top to bottom. `ceilDiv(a,b)=(a+b−1)//b`. `>>` on a signed integer is arithmetic. For precision `D`, `M=2^D−1`, `modD(v)=v & M`, `unfold(z)=(z>>1) XOR −(z&1)`. Fold is the inverse after interpreting a modulo-D residue as a signed D-bit integer.

Readers MUST bound every directory, allocation and integer product before use, and MUST reject unknown required variants, out-of-file or overlapping extents, impossible sizes and unconsumed bytes in bounded payloads. Each compressed plane contains one dictionary-free Zstandard frame with known content size. Decode the frame as specified by Zstandard (RFC 8878). The file adds no CRC or authentication field. Output pixels are stored as bytes for D=8, otherwise as little-endian u16 with all bits above D zero.

## 2. Clip header and index

| Offset | Type | Field and constraint |
|---:|---|---|
| 0 | 8 bytes | `5a 58 56 31 49 4e 54 00` (`ZXV1INT\0`) |
| 8 | u32 | Header size, 256 |
| 12 | u32 | Index entry size, 32 |
| 16, 20 | u32 each | Width W and height H, 1–16,384 |
| 24, 28 | u32 each | Time base numerator and denominator, both positive |
| 32 | u64 | Frame count N, positive |
| 40 | u64 | Decoded frame byte count, at most 2^30 |
| 48 | u64 | Absolute position of first packet, exactly `256+32*N` |
| 56 | 24 bytes | Pixel format |
| 80 | 24 bytes | Color range |
| 104 | 24 bytes | Color primaries |
| 128 | 24 bytes | Transfer characteristic |
| 152 | 24 bytes | Color matrix |
| 176 | 24 bytes | Chroma location |
| 200 | 24 bytes | Alpha mode |
| 224 | 32 bytes | All zero for video only, or mastering descriptor (§5) |

Text tokens occupy 1–23 bytes from `[A-Za-z0-9_.-]`, then a NUL and enough zeros to fill the field. Color declarations are carried as tokens. Pixel format is `gbrp`, `gbrap`, `yuv420p`, `yuv422p`, `yuv444p`, or the corresponding `yuva` forms. No suffix means 8-bit. Append `10le`, `12le` or `16le` for other depths. GBR plane order is G, B, R, optionally A, all full size. YUV plane order is Y, U, V, optionally A. U/V are full size for 444, `ceilDiv(W,2) × H` for 422, and `ceilDiv(W,2) × ceilDiv(H,2)` for 420. Alpha is full size. The alpha token is `straight`, `premultiplied` or `unknown` with an alpha plane, and `none` or `unknown` without one. The frame byte count is the sum of all plane areas times bytes per sample.

Each index entry at `256+32*i` contains four values.

| Relative offset | Type | Meaning |
|---:|---|---|
| 0 | u64 | Absolute packet start |
| 8 | u64 | Packet byte length, 1 to decoded frame bytes + 65,536 |
| 16 | i64 | PTS in time-base ticks |
| 24 | i64 | Duration in ticks, ≥0 |

The packet starts at the end of the preceding packet, or at the first packet offset for i=0. The last packet ends at EOF or the mastering offset when present. The exact time in seconds for a PTS or duration t is `t*num/den`. The index provides random access within the clip. PTS values can be negative. Duration zero is representable. There is no dependency on a previous video packet.

## 3. Frame packet and plane directory

Offsets 0–3 contain ASCII `ZIF1`, `ZIF2` or `ZIF3`. Offset 4 is the u8 plane count, offset 5 the u8 bit depth, offset 6 the u8 variant, offset 7 zero. Count and depth MUST agree with the clip. The byte at 6 is zero for ZIF1/ZIF2, 1 for ZIF3 graphics, 0 for ZIF3 HLG. Each plane has a 5-byte entry `method:u8, coded_length:u32` starting at byte 8. The nonempty plane payloads follow immediately in directory order. Their lengths MUST consume the packet exactly.

| Method | ZIF1 | ZIF2 | ZIF3 graphics | ZIF3 HLG |
|---:|---|---|---|---|
| 0 | literal | literal | literal | — |
| 1 | vertical | vertical | vertical | — |
| 2 | green difference + vertical | same | same | — |
| 3 | — | weighted gradient | same | — |
| 4 | — | full gradient | same | — |
| 5 | — | sparse high-byte rows | same | — |
| 6 | — | green difference + sparse high-byte rows | same | — |
| 7 | — | — | translated rows | 8×4 tiles, 4 taps |
| 8 | — | — | matte blocks | 4×4 tiles, 5 taps |
| 9 | — | — | — | 4×4 tiles, 5 taps, 16 sections |

Method 0 gives row-major samples verbatim. Methods 2/6 are legal only for B or R of a GBR clip. Decode G first. Methods 3/4 require D=10 and a plane width divisible by 32. Methods 5–8 in the graphics column require D>8. Method 8 in graphics also requires width divisible by 64. The HLG variant requires D=10, no green-difference planes, and every plane width divisible by 16 and height by 4. Each HLG parser dispatches by the individual plane method.

### 3.1 Methods 1 and 2

For each folded residual z, let `T=P(x,y−1)` (zero at row 0). Method 1 reconstructs `modD(T+unfold(z))`. In method 2 add `G(x,y)−G(x,y−1)` to that expression, using zero for the green row −1. The predecessor continues through packed strip boundaries.

Let `S=max(1,floor(131072/planeWidth))`, `R=ceilDiv(planeWidth,8)`. In the decompressed plane data, group rows into S-row strips, clipping the last strip. For a strip of h rows, write D arrays of length `h*R` in ascending bit index. At strip-local row y and coordinate x, bit b of z is bit `x&7` of byte `y*R+(x>>3)` of array b. Each strip has `D*h*R` bytes. In the last byte of a row, bits beyond its final sample are ignored by the reference reader and written as zero.

### 3.2 Methods 3 and 4

Let L be the current row's previous sample or zero at x=0. Let `t=P(x,y−1)−P(x−1,y−1)` with missing neighbors zero. The added predictor is `t` for method 4. For method 3 use `t` at x=0 and `(3*t+2)>>2` elsewhere. Reconstruct `modD(L+predictor+unfold(z))`.

Split each row into blocks of 32, in raster order. The Zstandard output begins with one width byte k (0–10) per block. After the widths are ten bit columns in ascending bit order. For column b, read a u32 for each block with `k>b` in raster order. Bit j is bit b of the j-th residual within that block. A width-zero block carries no words. The expected byte count is `blocks + 4*sum(k)`.

### 3.3 Methods 5 and 6

The Zstandard output is a `ceilDiv(H,8)`-byte mask, W*H low bytes, then W high bytes for each marked row in row order. Mask bit `y&7` of byte `y>>3` marks row y. Unused mask bits MUST be zero. Unmarked rows have an implied high byte of zero. Each reconstructed z MUST fit D bits. Apply the predictor of method 1 for method 5 and of method 2 for method 6. Rows carry their previous-row dependencies across the entire plane.

### 3.4 Graphics methods 7 and 8

Method 7 inflates to exactly `2*(W+H−1)` bytes. The first W u16 values are unsigned horizontal modulo-D deltas for the template row. Integrate them starting at zero. The remaining H−1 u16 values are unsigned modulo-D deltas between successive row offsets. Integrate those starting at zero. Each sample on row y is `modD(template[x]+offset[y])`, with `offset[0]=0`. Values in excess of M are invalid.

For method 8, cut scanlines into 64-pixel blocks. The first W*H/64 bytes are tags in raster order. The payloads follow in the same order. “Above” means the matching 64-pixel block of the previous row, or zeros on row 0.

| Tag | Bytes | Reconstruction of the block |
|---:|---:|---|
| 0 | 0 | All 0 |
| 1 | 0 | All M |
| 2 | 2 | All equal to one u16 ≤M |
| 3 | 0 | Copy above |
| 4 | 64 | 64 folded residual low bytes, zero high bytes |
| 5 | 128 | 64 low bytes then 64 high bytes of folded residuals |

For tags 4/5 combine bytes to z, reject z>M, then reconstruct `modD(above+unfold(z))` sample by sample.

## 4. ZIF3 HLG planes

Read signed i8 filter weights `f0..f3` for method 7 or `f0..f4` for methods 8/9, then one Zstandard frame. Set tile width C=8 (method 7) or 4 (8/9), height 4, record bytes `R=C/2`, tile count `N=W*H/(4*C)`. The decompressed part begins with N width bytes k (each 0–10) for raster-ordered tiles. Let `n[k]` count tiles of width k. After the width array, concatenate buckets k=1 through 10. Within bucket k, the k bit columns are complete arrays of `R*n[k]` bytes each, low bit first. A column contains one little-endian R-byte word per tile in the bucket. Bit `row*C+column` in that word contributes to the residual of that position in the tile. A k=0 tile has all-zero residuals. Exactly `N+R*sum(k*n[k])` bytes are present.

Reconstruct rows top down. Let `d(y,x)=P(y,x)−P(y,x−1)` be the **true** horizontal difference after modulo, with the missing x−1 sample zero. An out-of-plane d is zero. At each sample compute

```text
cross = d(y−1,x−1) + d(y−1,x+1) − d(y−2,x−1) − d(y−2,x+1)
p = f0*d(y−1,x) + f1*d(y−2,x) + f2*d(y−3,x) + f3*cross
b = P(y,x−1) or zero when x=0
if method==9 and x>0 and x%(W/16)==0: b = P(y−1,x−1) or zero when y=0
if method in {8,9}:
    a = abs(d(y−1,x))
    p += f4 * clamp((P(y−1,x) or zero when y=0) − b, −a, a)
P(y,x) = (b + ((p+8)>>4) + unfold(z)) & 1023
```

A decoder processing sections independently MUST still reconstruct the true across-section differences after each row. Reducing the filter accumulator modulo 2^16 before the arithmetic shift changes the prediction by a multiple of 4096 and yields the same 10-bit sample. Filter fitting and rate decisions are encoder choices.

## 5. Mastering extension

The 32-byte clip descriptor at 224 is `ZXV1MX1\0` (8 bytes), tail absolute offset (u64 at 232), tail byte length (u64 at 240), and eight zero bytes at 248. The tail starts after the last packet and ends at EOF. A writer without mastering data emits a zero descriptor.

| Tail offset | Type | Meaning |
|---:|---|---|
| 0 | 8 bytes | ASCII `ZXV1MSTR` |
| 8 | u32 | Fixed header length, 64 |
| 12 | u32 | 0 for NDF or absent, 1 for drop-frame, other bits zero |
| 16 | u32 | Number of PCM tracks, 0–32 |
| 20 | u32 | Reel UTF-8 byte length, 0–255 |
| 24, 28 | u32 each | Timecode rate numerator, denominator |
| 32 | u32 | Zero-based start frame in that rate |
| 36 | 28 bytes | Zero |

Timecode numerator zero means absent. In that case denominator, start frame and flags MUST all be zero. When the tail is present, at least one of timecode, nonempty reel or tracks MUST exist. A 64-byte PCM entry starts at `64+64*i`.

| Entry offset | Type | Meaning |
|---:|---|---|
| 0 | u64 | Offset of PCM data relative to tail start |
| 8 | u64 | Sample frames in track, positive |
| 16 | i64 | Track start in sample frames at the track rate |
| 24 | u32 | Sample rate, 48,000 or 96,000 Hz |
| 28 | u32 | Channel count, 1–64 |
| 32 | u32 | Signed sample bits, 16 or 24 |
| 36 | u32 | Zero |
| 40 | 24 bytes | NUL/zero-padded channel layout, `[A-Za-z0-9._+()-]+` |

The reel text follows all PCM entries. It is well-formed UTF-8, with no ASCII control byte or DEL, and has no terminating NUL. Each PCM payload follows in track order with no pad. The first offset is `64+64*track_count+reel_bytes`. A track has `samples*channels*bits/8` bytes, interleaved by channel within each sample frame. PCM is little-endian two's complement. 24-bit PCM is packed into three bytes. A track's start can be negative. Its end MUST fit i64.

### 5.1 SMPTE label mapping

Reduce the rate fraction by its gcd. The reduced denominator is 1, or 1001 with numerator divisible by 1000. Nominal integer F is the numerator for denominator 1 and numerator/1000 otherwise, 1–99 inclusive. Drop-frame is valid at 30000/1001 and 60000/1001 only. For drop-frame let `d=F/15`, else d=0. Frames per day are `86400*F−1296*d`, and the stored start frame is less than this. A label `HH:MM:SS:FF` (NDF) or `HH:MM:SS;FF` (DF) maps to `(3600*HH + 60*MM + SS)*F + FF − d*(m−floor(m/10))`, where `m=60*HH+MM`. In DF, `SS=0, FF<d` is invalid except in every tenth minute. Labels use HH<24, MM<60, SS<60, FF<F.

For inverse DF mapping let `u=600*F−9*d`, `r=start mod u`. Add `floor(start/u)*9*d` to the stored frame number, and if `r>=d` also add `d*floor((r−d)/(60*F−d))`. Decompose that number in base F, 60 and 60. For NDF use the stored number directly. The field is an annotation at the given rate. The frame PTS index remains the presentation timeline.

## 6. Small legal files and conformance vectors

> **Availability**: `samples/vectors/minimum.zxv1` is **downloadable in this repository** and checked by `samples/verify_samples.py`. All other named clips below (`minimum8.zxv1`, `master.zxv1`, `hlg-method9.zxv1`, `layout*.zxv1`) are **specification examples only** and are not bundled as repository downloads.

`minimum8.zxv1` (specification example) is a 314-byte minimal clip at 1×1 GBR8, one 26-byte packet at byte 288. It gives G=52, B=86, R=18.

`minimum.zxv1` (**downloadable**: [`samples/vectors/minimum.zxv1`](../../samples/vectors/minimum.zxv1)) is 324 bytes, the smallest legal clip with this 1×1, four-plane 12-bit layout. Read `W=H=1`, `N=1`, `time_base=1/30000`, frame bytes 8. The offset-256 index reads `(288,36,−1001,1001)`. The 36-byte packet at 288 is given below. Output plane values are G=1, B=4095, R=1024, A=0.

```text
5a 49 46 31 04 0c 00 00
00 02 00 00 00  00 02 00 00 00  00 02 00 00 00  00 02 00 00 00
01 00 ff 0f 00 04 00 00
```

`master.zxv1` adds a 206-byte tail at byte 324. It yields reel `R001`, DF `00:01:00;02`, frame number 1800 and two tracks. Track offsets relative to the tail are 196 and 200. The exact PCM bytes are `00 80 ff 7f` and `00 00 80 ff ff 7f`.

`hlg-method9.zxv1` is a 64×16 4:2:0 10-bit clip with methods 9/9/9 and plane lengths 227/165/164, one 579-byte packet at 288. `layoutgbr10.zxv1`, `layoutgbr12.zxv1` and `layout422a.zxv1` exercise odd dimensions, green difference and preserved alpha. For commands to inspect and verify a clip with the release SDK, see [`samples/README.md`](../../samples/README.md).

