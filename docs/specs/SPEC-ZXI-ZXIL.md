# ZXI and ZXIL — Bit-Level Specification v1.0

English normative text · [简体中文](SPEC-ZXI-ZXIL.zh-CN.md)

This document defines the `ZXI27S` striped lossless raster and `ZXIL` layered document formats, including the `TW2` and `Z8MP` tile substreams. File extensions are advisory; readers identify the wire syntax by header signature.

## 1. Conventions

Byte offsets start at zero. All multi-byte fields are little-endian. Signed fields use two's complement. In formulas `>>` is arithmetic on signed values, `[condition]` is 0 or 1, `ceilDiv(a,b)=(a+b−1)//b`, and `bw(0)=0`, `bw(n)=1+floor(log2(n))` for n>0. Let `M=2^D−1`, `modD(a)=a & M`. Use `unfold(z)=(z>>1) XOR −(z&1)`. Folding a D-bit modular difference means interpreting it as signed D-bit first, then using `2*d` for d≥0 or `−2*d−1` otherwise.

Samples are interleaved R,G,B[,A] in row-major order, with each 16-bit word stored low byte first. The fourth sample is never discarded, even under zero alpha. Rows restart prediction at a stripe/tile boundary where specified. Explicit ranges must fit within their enclosing records and consume them exactly. Arithmetic on offsets and allocation sizes MUST be checked before taking a range. These formats have no container CRC. Where Zstandard is specified, payload is a single dictionary-free frame per RFC 8878.

## 2. ZXI27S striped raster

| Offset | Type | Field |
|---:|---|---|
| 0 | 8 bytes | `5a 58 49 32 37 53 0d 0a` (`ZXI27S\r\n`) |
| 8, 12 | u32 each | Width, height, each 1–300,000 |
| 16 | u32 | Nominal rows per stripe S, 1 to height |
| 20 | u32 | ICC byte count I |
| 24 | u8 | Channels C, 3 or 4 |
| 25 | u8 | Sample precision D, 8, 10, or 16 |
| 26 | u8 | 0 none, 1 associated, 2 straight. RGB requires 0 |
| 27 | u8 | Stripe family, below |
| 28 | u32 | Required bits, zero |
| 32 | I bytes | Opaque ICC profile |
| 32+I | N × u64 | Stripe byte lengths, N=ceilDiv(height,S) |

Stripe 0 starts at `32+I+8*N`. Each nonzero length places the next stripe immediately after it. Final stripe rows are `min(S,height−index*S)`. Last byte is EOF. Each decoded stripe is at most 2^30 bytes. D=10 in family 0 stores u16 little-endian samples with unused high bits cleared to zero.

| D | Family | Stripe interpretation |
|---:|---:|---|
| 8 | 0 | High-depth grammar (§3) at D=8 |
| 8 | 1 | TW2 (§5), RGB only |
| 8 | 3 | `T` at first byte means TW2 (RGB only). Otherwise this byte is a method in §2.1 |
| 10 | 0 | High-depth grammar (§3) |
| 16 | 0 | High-depth grammar (§3) |
| 16 | 2 | High-depth tag 0/1, or tag 2 with §2.2 residuals |

### 2.1 Family 3 methods

| First byte | Bytes after tag |
|---:|---|
| 0 | W×h×C interleaved bytes |
| 1 | One Zstandard frame of those same interleaved bytes |
| 2 | One Zstandard frame of RGB bitplanes and optional alpha differences, below |
| 4 | Complete high-depth stripe (§3), including its own initial tag |
| 5 | RGB only. Complete Z8MP tiles (§4), left to right, at most 512 columns per tile and h≤512 |

For tag 2 let A=W*h, P=ceilDiv(A,8). Decompress to `24*P+[C=4]*A` bytes. First decode three quantities in order G, R−G, B−G. For quantity c and bit b, its bitplane is bytes `(8*c+b)*P` through the next P bytes. Pixel i's bit is `i&7` of byte `i>>3`. Extract each folded z from the 8 planes and unfold. Call the differences `dg,drg,dbg`. Increment the R/G/B samples in the preceding row by `dg+drg,dg,dg+dbg` modulo 256. At the first row the preceding values are zero. Alpha, when present, is the last A bytes as plain modulo-256 vertical differences, added directly to the previous alpha row.

### 2.2 16-bit family 2, tag 2

After the tag, decompress one Zstandard frame to `2*W*h*C` bytes. The channel order is G,R−G,B−G,A. For each quantity its A low bytes precede its A high bytes. Combine each low/high pair into folded z. Add `unfold(z)` to the previous row of the same quantity modulo 2^16, using zero at the top. After reconstructing quantities, add G to the two color differences modulo 2^16. No color offset is used in this method.

## 3. High-depth stripe grammar

First byte 0 means literal interleaved RGB[A], using one byte at D=8, two at D=10/16. Literal length and sample range MUST match. First byte 1 contains separate predicted byte planes ordered by component G, R, B[,A], low then high within each when D>8. Read exactly K=W*h bytes of samples for each encoded byte plane using the following grammar.

| Byte plane field | Encoding |
|---|---|
| u32 length = 0 | Next K bytes literal |
| u32 length = 1 | One repeated byte, valid when K>1 |
| u32 length >1 | Length <K. Bounded body below |

Body begins with u8 `symbol_count−1` (count 2–256). Each entry is `u8 symbol, u16 frequency` in strictly increasing symbol order. Frequency is positive, sum exactly 4096. Four u32 rANS starting states follow, each in [2^23,2^31), followed by their shared renormalization bytes. For the i-th byte use lane `i mod 4`. Let `s=x&4095`, choose symbol j whose cumulative start c and frequency f satisfy `c≤s<c+f`. Set `x=f*(x>>12)+s−c` and while `x<2^23`, set `x=(x<<8)|next_byte`. After K symbols all four states MUST be 2^23 and all bytes consumed.

For each quantity, join its decoded byte planes to z (high byte zero at D=8). Require z≤M. Predictor p at x=0 is N, at x>0 it is `clamp(West+N−NW,min(West,N),max(West,N))`. Neighbors are already reconstructed values of this quantity. The prior row is zero at the stripe boundary. Set `v=modD(p+unfold(z))`. G and A are direct. R and B are `modD(v+G−2^(D−1))`.

## 4. Z8MP tiles

Current band syntax (§2.1 tag 5) uses the following Z8MP variant. Compliant readers also accept the standalone `ZXTI` envelope in §4.2.

| Offset in tile | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `Z8MP` |
| 4, 8 | u32 each | Width, height, 1–512 |
| 12 | u32 | Zero |
| 16 | u32 | Matched context profile, 84 |
| 20 | u32 | Number of bytes after this field |
| 24 | u8 | Table storage 0 literal, 1 Zstandard |
| 25 | u32 | Encoded table length T |
| 29 | T bytes | Twelve 256-entry tables of u16 frequencies after inflation, exactly 6,144 bytes |
| 29+T | 4 × u32 | Initial rANS states in [2^23,2^31) |
| 45+T | rest | Renormalization bytes |

Tables are plane-major, four per plane, symbol 0–255 in order. Each table sums to 4096. Traverse planes 0–2, then rows and columns, with lane `(plane*W*h+y*W+x)&3`. Use the rANS rule in §3. All lanes finish at 2^23 and all bytes consumed. The model index is zero on the first row of each plane. Otherwise let `l,t,r` be magnitudes `min(byte,256−byte)` of the three adjacent residuals in the preceding row with missing left/right treated as zero. Let `s=l+t+r`. Threshold triples by plane are (6,1,20), (3,0,9), (4,0,10). For triple (a,b,c) use model `2+[s>c]` if s>a, else `[max(l,t,r)>b]`.

### 4.1 Z8MP prediction and color

After entropy decoding the tuple planes independently, leave the first sample of each row unchanged except on the first row, where x>0 adds the reconstructed left modulo 256. For x>0 and y>0 add `L+T−clamp(NW,min(L,T),max(L,T))` modulo 256. Name the three reconstructed planes G,E,F. Then `R=mod8(G+E−128)` and `B=mod8(floor((R+G)/2)+F−128)`.

### 4.2 Legacy standalone ZXTI subset

At 0 is ASCII ZXTI, W/H at 4/8 as u32, bytes 12–19 are `08 01 01 00 00 00 00 00`, ICC length u32 at 20, ICC at 24. Following the ICC are u32 tile width, tile height and tile count. They MUST be `min(W,512), min(H,512), ceilDiv(W,tile_width)*ceilDiv(H,tile_height)`. Next are count u32 tile lengths, then exact Z8MP tiles (§4) in raster order. Clip right/bottom size to the actual image. Decoders MUST reject unsupported `ZXTI` profile bytes outside this subset.

## 5. TW2 RGB8 stripes

The prefix is ASCII `TW2`, u8 revision 1 or 2, sixteen i16 luma weights (each |v|≤512), then 21 u32 lengths. The prefix is 120 bytes. Payloads are grouped by channel `Y,Co,Cg`, seven each in this order: twice-downsampled LL, coarse H/V/D, fine H/V/D. A length of zero reconstructs a band of zero residuals/coefficients, as appropriate to the band's role. A zero-area band MUST have length zero. No end padding follows the last payload.

### 5.1 Spatial and color reconstruction

One ordinary lifting split gives LL of `ceilDiv(W,2)×ceilDiv(h,2)`, H of `floor(W/2)×ceilDiv(h,2)`, V of `ceilDiv(W,2)×floor(h/2)`, and D of `floor(W/2)×floor(h/2)`. Split each axis into even l and odd q. Forward predict `q[i]-=(l[i]+l[i+1])>>1`, then update `l[i]+=(q[i−1]+q[i]+2)>>2`. Clamp each predecessor index to the appropriate array edge. Skip when the odd array is empty. For inverse undo update then undo predict. Forward axes are horizontal then vertical. Inverse axes are vertical then horizontal.

At the coarsest LL each band symbol reconstructs a **residual**. To that residual add the median-edge predictor of §3 except on the first row, where the left value is used, and first column, where the upper value is used. The origin predictor is zero. Require the restored LL in [−4095,4095]. Decode three coarse details in H,V,D order and ordinary-inverse-lift each coarse level to form the three first-level LL planes.

Use the conditional detail predictor of §5.2 for fine Y H,V,D. A special inverse replaces ordinary inverse lifting only for fine Y. Define `p(x,y)` clamped to image coordinates unless a nearer last-even clamp is given. Restore even/even anchors by adding `−((H_left+H_right+V_top+V_bottom+4)>>3)` to first-level LL. Here H uses indexes (x/2−1,y/2) and (x/2,y/2), V uses (x/2,y/2−1) and (x/2,y/2), each clamped, with empty bands contributing zero. Next restore odd x, even y by adding the arithmetic mean of the left and right even anchors (replicate last even). Next restore even x, odd y, then odd x, odd y. At either of these odd-y stages use

```text
pred = clamp(base + ((128 + sum(weight[regime*4+k]*feature[k]))>>8),0,255)
switch even x / odd y:
  t=y−1, b=min(y+1,last_even_y)
  n=p(x,t), s=p(x,b); nw/ne/sw/se=p(x±1,t/b)
  axial=abs(n−s), forward=abs(nw−se), back=abs(ne−sw)
  base=(n+s)>>1
  regime=1 + (1 if forward<axial and forward<=back else 2 if back<axial else 0)
  feature=[((nw+se+1)>>1)−base, ((ne+sw+1)>>1)−base,
           (n+s−p(x,t−2)−p(x,min(b+2,last_even_y))+2)>>2,
           (nw+ne−2*n−sw−se+2*s+2)>>2]
switch odd x / odd y:
  l=x−1, r=min(x+1,last_even_x), t=y−1, b=min(y+1,last_even_y)
  a=p(l,y), d=p(r,y), c=p(x,t), e=p(x,b); nw/ne/sw/se=p(l/r,t/b)
  cross(a,b,c,d): f=abs(a−b)+1; s=abs(c−d)+1
                  return ((a+b)*s+(c+d)*f+f+s)//(2*(f+s))
  ax=a+d+c+e; di=nw+ne+sw+se; base=cross(a,d,c,e); regime=0
  feature=[((ax+2)>>2)−base, (ax−di+2)>>2, cross(nw,se,ne,sw)−((di+2)>>2),
           (ax−p(l−2,y)−p(min(r+2,last_even_x),y)−p(x,t−2)
              −p(x,min(b+2,last_even_y))+2)>>2]
```

Add the corresponding V or D coefficient to pred. All reconstructed Y values must be in [0,255]. Split the resulting Y with the **ordinary** split to produce the guide bands. Decode fine Co H/V/D, then Cg H/V/D, with a same-direction Y guide, and for Cg a same-direction Co guide. Ordinary inverse-lift both fine color levels. Convert `mid=Y−(Cg>>1)`, `B=mid−(Co>>1)`, `R=B+Co`, `G=mid+Cg`. Reject RGB outside [0,255].

### 5.2 TW2 nonempty band

The band has four regimes containing nine i16 weights each (|weight|≤256). Then come 108 model records for all non-fine-chroma bands or 324 for fine Co/Cg bands. Every model is `used:u8` followed by that many entries. Start token cursor prev=0 and cumulative frequency=0. An entry's key u8 gives `gap=key>>3, small=key&7`, except key=255 is followed by separate gap u8 and small u8. Token=prev+gap, then set prev=token+1. Frequency=1+small. When small=7, read byte a and add `(a&127)+([a&128]*next_byte*128)`, reading the extra byte only if a's high bit is set. Tokens <108 and nonempty model frequency sum=4,096. Empty models MUST NOT be selected.

Revision 1 uses one u32 initial state then the remainder as its bytes. Revision 2 does the same for bands of width<32 or area<256. Otherwise revision 2 reads sixteen `(u32 byte_length,u32 initial_state)` records, then those sixteen payloads in order. Lane j starts at `floor(W/16)*j+min(j,W mod 16)`, with width `floor(W/16)+[j<W mod 16]` for this band's width W. Each lane visits its subrectangle in raster order. The causal detail/error neighborhoods stop at lane edges. Coarse and guide taps use **global** band coordinates.

Let A be LL(x,y), E=LL(x+1,y), S=LL(x,y+1), with edge-clamped LL indexing. Curvature equals `(A+E−LL(x−1,y)−LL(x+2,y))>>2` for H, `(A+S−LL(x,y−1)−LL(x,y+2))>>2` for V, or `(A+LL(x+1,y+1)−E−S)>>1` for D. In a coarsest residual band use a zero 1×1 LL. Let W,N,NW,NE,WW,NN denote previous coefficients. Missing W/N/NW are zero, missing NE uses N, missing WW uses W, missing NN uses N. Let G/C be the same-direction guides (zero when absent), and U/V the previously decoded same-level H/V arrays in H,V,D order. For H both U/V are zero, for V only U is present. Sample guides at the same coordinates with edge clamping if dimensions differ.

```text
h=abs(A−E); v=abs(A−S)
n=min(8,bw((abs(W)+abs(N)+abs(NW)+abs(NE)+abs(WW)+abs(NN)+3)//6))
s=min(3,bw(h+v)//2); g=min(2,bw(abs(G)+abs(C)+abs(U)+abs(V))//2)
model=(4*n+s)*3+g; regime=[h>v]+2*[W*N>0]
features=[W,N,curvature,G,C,WW,NN,U,V]
pred=clamp((64+dot(weights[regime],features))>>7,−4095,4095)
```

Fine chroma refines `model` to `3*model+class`. With errors equal to absolute decoded innovations, compute `e=(eW+eWW+eN+eNW+eNE+eNN+3)//6`. Use the same neighbor rules except unavailable eNW uses eN. `ref=(1<<n)//2+1`. Class is 0 if `3*e<2*ref`, 1 if otherwise `2*e<3*ref`, else 2. In 16-lane traversal the arithmetic mean may be capped at 256 before classification (both classifiers saturate above it). Use the rANS symbol update in §3 with the chosen model. For tokens t<64, z=t. Otherwise set `k=((t−64)>>2)+4`, take the low k bits of the **updated and refilled** rANS state as low, then shift the state down by k and refill again. The folded innovation is `z=((4+(t&3))<<k)|low`, at most 65535. Reconstruct coefficient `pred+unfold(z)` in i16, and use this coefficient in subsequent contexts. The byte cursor ends at the end of its lane and the state returns to 2^23.

## 6. ZXIL layered container

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `ZXIL` |
| 4, 6 | u16 each | Major=1, minor=0 for writers |
| 8, 10 | u16 each | Header bytes, entry stride. Writers use 64 each |
| 12 | u32 | Required features, zero |
| 16, 20 | u32 each | Canvas width, height, 1–300,000 |
| 24 | u32 | Precision, 8 or 16 |
| 28 | u32 | Editable layer count L, 1–65,535 |
| 32 | u32 | Preview flag P (0 or 1) |
| 36 | u32 | UTF-8 name pool length |
| 40 | u64 | Shared ICC byte count |
| 48 | u64 | Absolute offset of directory, ≥ header bytes |
| 56 | u64 | Reserved, written zero |

Readers accept header and stride ≥64, skip compatible extra bytes and use the major/required fields to decide compatibility. L editable entries are stored bottom to top. If P=1 the directory ends with a preview entry. The name pool and ICC follow the (L+P) entries with no padding. Data order is preview first, then editable layers bottom to top, omitting empty layers. No gaps, overlaps, or trailing bytes are allowed. Duplicate names are permitted. Layer index is the stable identity.

| Entry offset | Type | Field |
|---:|---|---|
| 0, 4, 8, 12 | u32 each | Logical x, y, width, height in canvas |
| 16, 20, 24, 28 | u32 each | Stored x, y, width, height in canvas |
| 32, 36 | u32 each | Name byte offset in pool, name byte length |
| 40 | u16 | Opacity (0–65,535) |
| 42 | u8 | 0 normal, 1 multiply, 2 screen, 3 overlay |
| 43 | u8 | 0 hidden, 1 visible |
| 44 | u8 | 4 editable, 3 or 4 preview |
| 45 | 3 bytes | Required fields, zero |
| 48, 56 | u64 each | Absolute raster offset, exact raster byte length |

Logical rectangle is nonempty and within the canvas. A nonempty stored rectangle lies inside the logical rectangle. A layer name is nonempty UTF-8 with no NUL. An all-zero editable layer retains its logical bounds and attributes, with zero stored rect, offset and length. Restore logical pixels outside the stored rect to zero in **every component**. Cropping is permitted only where every component is zero. A pixel with hidden nonzero RGB behind alpha zero keeps its original coordinates and samples.

An editable layer's raster uses straight RGBA. Preview name length is zero, with its name offset inside or at the end of the name pool. Preview origin is (0,0), visible=1, opacity=65,535, blend=0, stored=logical, and it can be smaller than the canvas. The payload is entirely contained in the declared extent, with width/height equal to stored rectangle, matching precision and channels. It carries no ICC. RGBA declares straight alpha, RGB declares none. Writers emit `ZXI27S` child rasters; readers also accept §4.2 `ZXTI` for compatible RGB8 child rasters. The shared ICC applies to each raster, including the preview.

Blending and opacity describe editing properties. The embedded preview is supplied by the writer's caller. The wire format does not force a numerical compositor or preview resampler.

### 6.1 ZXIL v2 / v2.2 tiled mipmap container

Current production writers (Photoshop `ZXI.8bi`, `zxi-tile`, `zx-codec`, and `ComfyUI-ZX-Codec`) emit and read — and **ZX Studio 2.4** reads in the browser — the tiled random-access **ZXIL v2** (`revision = 2`) and **ZXIL v2.2** (`revision = 0x20002`, minor 2 / major 2) container, which stores per-layer mip pyramids and fixed square tiles for constant-time viewport and ROI cropping. This subsection defines the container header, layer directory, name/metadata block, and tile index framing; per-mode tile entropy payloads are implemented by the shipped `zx-codec` / `zxi-tile` binaries.

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `ZXIL` |
| 4 | u32 | Version word: `2` (v2.0) or `0x00020002` (v2.2) |
| 8 | u32 | Header byte length, `64` |
| 12 | u32 | Feature flags: `0` for v2.0; `1` (predicted/dependent tiles) or `3` (+ full-canvas editing composite) for v2.2 |
| 16, 20 | u32 each | Canvas width, height, 1–300,000 |
| 24 | u32 | Editable layer count `L`, 1–65,535 |
| 28 | u32 | Preview flag `P`, `0` or `1` (`1` required when `flags & 2`) |
| 32 | u32 | Tile edge `T`, one of `256`, `512`, or `1024` |
| 36 | u32 | UTF-8 layer name pool + optional edit-tree tail byte count `N` (when an optional `ZXE1` edit-tree / extended-attribute block is present at the end of `N`, the final `4` bytes of the `N`-byte span store little-endian `u32 tree_size` preceded by the `ZXE1` payload) |
| 40 | u32 | Shared ICC byte count `I` |
| 44 | u32 | Base layer index (`0` in v2.0; `< L` in v2.2 for dependent composite tiles) |
| 48 | u64 | Total tile record count `K` across all layers, optional preview, and mip levels |
| 56 | u64 | Exact total file byte length (MUST equal EOF) |

Immediately after byte `64` follow:
1. `(L + P)` layer records of `64` bytes each: `x: i32`, `y: i32`, `w: u32`, `h: u32`, `channels: u32` (`3` or `4`), `sample_type: u32` (`1 = uint8`, `2 = uint16`, `3 = float16`), `opacity: u32` (`0–65535`), `blend: u32` (`0–3` baseline; extended Photoshop blend modes in optional `ZXE1` edit-tree metadata), `visible: u32` (`0` or `1`), `mip_levels: u32`, `name_offset: u32`, `name_length: u32`, `first_tile_index: u64`, `reserved: u64` (`0`).
2. `N` bytes of UTF-8 name pool (optionally followed inside `N` by a `ZXE1` edit-tree payload and its trailing `u32 tree_size`) and `I` bytes of shared ICC profile.
3. `K` tile directory entries of `16` bytes each: `offset: u64`, `length: u32`, `mode: u32`. Tile payloads are packed contiguously immediately after the directory and end exactly at EOF.

Each layer (and the optional preview at index `L`) stores a mip pyramid starting at level `0` `(w, h)` and halving with `ceil(mw/2), ceil(mh/2)` until `max(mw, mh) <= 512`. Level tile grid dimensions are `ceil(mw/T) × ceil(mh/T)` in row-major order. Base v2.0 tile modes are `0, 1, 2, 8, 9, 10, 11, 16, 20, 21` (literal, Zstd, bitplane/predictor, and float16 byte-shuffled variants); v2.2 adds integer predicted tile modes `32–36` and base-layer residual/copy composite tile modes `40–45` (valid only at preview level `0` matching canvas bounds).

## 7. Small legal files and vectors

| File | Availability | Description |
|---|---|---|
| `samples/vectors/minimum.zxi` | **Downloadable in repo** | Complete 44-byte RGB8 (18, 52, 86), family 3 tag 0 literal; decoded by both `verify_samples.py` and `zxi_strip` |
| `samples/vectors/minimum16.zxi` | **Downloadable in repo** | 49-byte RGBA16 (1, 256, 65535, 0), family 0 literal preserving hidden RGB under zero alpha |
| `samples/vectors/layer-study.zxil` | **Downloadable in repo** | 640×400 8-bit 4-layer + preview ZXIL v1.0 conformance file verified across all stripes |
| `minimum.zxil` / `layered16.zxil` | **Specification examples only** | Illustrative minimal / 16-bit ZXIL v1 layouts described below for implementers |

Complete 44-byte `minimum.zxi`, RGB8 sample (18,52,86):

```text
5a 58 49 32 37 53 0d 0a  01 00 00 00  01 00 00 00
01 00 00 00  00 00 00 00  03 08 00 03  00 00 00 00
04 00 00 00 00 00 00 00  00 12 34 56
```

`minimum16.zxi` is 49 bytes, family 0, 1×1 RGBA16 (1,256,65535,0). Specification-only examples: `minimum.zxil` is 129 bytes (1×1 canvas, one empty editable layer named A, one name byte at 128, no raster payload); `layered16.zxil` contains preview at 333 (77 B), Base at 410 (189 B), the stored 2×2 patch for the layer named U+7A97 at 599 (73 B), and a zero-length third layer with logical bounds (2,1,4,4), stored bounds (3,2,2,2), and first stored sample group (65535,1481,29285,0).

For downloadable conformance files and verifier commands, see [`samples/README.md`](../../samples/README.md) and the [verification guide](../TESTING.md).
