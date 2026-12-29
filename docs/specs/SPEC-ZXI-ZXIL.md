# ZXI and ZXIL — Bit-Level Specification v1.0

English normative text · [简体中文](SPEC-ZXI-ZXIL.zh-CN.md)

This document defines the `ZXI27S` striped lossless raster and `ZXIL` layered document formats, including the `TW2` and `Z8MP` tile substreams. File extensions are advisory, and readers identify the wire syntax by header signature.

## 1. Conventions

Byte offsets start at zero. All multi-byte fields are little-endian. Signed fields use two's complement. In formulas `>>` is arithmetic on signed values, `[condition]` is 0 or 1, `ceilDiv(a,b)=(a+b−1)//b`, and `bw(0)=0`, `bw(n)=1+floor(log2(n))` for n>0. Let `M=2^D−1`, `modD(a)=a & M`. Use `unfold(z)=(z>>1) XOR −(z&1)`. Folding a D-bit modular difference means interpreting it as signed D-bit first, then using `2*d` for d≥0 or `−2*d−1` otherwise.

Samples are Gray or interleaved R,G,B[,A] in row-major order, with each 16-bit word stored low byte first. The fourth sample is never discarded, even under zero alpha. Rows restart prediction at a stripe/tile boundary where specified. Explicit ranges must fit within their enclosing records and consume them exactly. Arithmetic on offsets and allocation sizes MUST be checked before taking a range. ZXIL v2.2 optionally protects metadata and individual tile packets with CRC-32 (§6.1). Where Zstandard is specified, payload is a single dictionary-free frame per RFC 8878.

## 2. ZXI27S striped raster

**Wire precision and library support.** The wire format reserves `D=10` for family 0. The [C99 reference](../../reference/zxi_c99/) decodes the native [rgb10.zxi](../../reference/zxi_c99/vectors/valid/rgb10.zxi) example. In `libzxdec` 2.2.0 that header returns `ZXDEC_ERR_UNSUPPORTED`. The library accepts 8/16-bit RGB and RGBA and 16-bit Gray for `ZXI27S`, and 8-bit RGB for standalone `ZXTI`. For 10/12-bit samples use `D=16` storage. A Gray display window may declare 10 or 12 right-aligned significant bits with `valid_bits`. RGB and RGBA retain their stored values without a display window.

| Offset | Type | Field |
|---:|---|---|
| 0 | 8 bytes | `5a 58 49 32 37 53 0d 0a` (`ZXI27S\r\n`) |
| 8, 12 | u32 each | Width, height, each 1–300,000 |
| 16 | u32 | Nominal rows per stripe S, 1 to height |
| 20 | u32 | ICC byte count I |
| 24 | u8 | Channels C, 1 (Gray, D=16), 3 (RGB) or 4 (RGBA) |
| 25 | u8 | Wire precision D, 8, 10 (C99 subset) or 16 |
| 26 | u8 | 0 none, 1 associated, 2 straight. Gray and RGB require 0 |
| 27 | u8 | Stripe family, below |
| 28 | u32 | Required bits, 0 or 1. Bit 0 adds a 24-byte display record (E=24, otherwise E=0) |
| 32 | I bytes | Opaque ICC profile |
| 32+I | E bytes | Optional display record |
| 32+I+E | N × u64 | Stripe byte lengths, N=ceilDiv(height,S) |

Stripe 0 starts at `32+I+E+8*N`. Each nonzero length places the next stripe immediately after it. Final stripe rows are `min(S,height−index*S)`. Last byte is EOF. Each decoded stripe is at most 2^30 bytes. D=10 in family 0 stores u16 little-endian samples with unused high bits cleared to zero.

| D | Family | Stripe interpretation |
|---:|---:|---|
| 8 | 0 | High-depth grammar (§3) at D=8 |
| 8 | 1 | TW2 (§5), RGB only |
| 8 | 3 | `T` at first byte means TW2 (RGB only). Otherwise this byte is a method in §2.1 |
| 10 | 0 | High-depth grammar (§3), native D=10 in the C99 reference only |
| 16 | 0 | High-depth grammar (§3) |
| 16 | 2 | High-depth tag 0/1, or tag 2 with §2.2 residuals |

Gray uses tag 0 (literal) or family 2 tag 2 (one residual component). The optional display record contains flags (bit 0 CICP, bit 1 Gray window), `valid_bits`, signedness and a zero byte, then four CICP bytes and two little-endian binary64 values (window width and center). Disabled fields are zero. Window metadata applies only to Gray16 and leaves stored samples unchanged.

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

After the tag, decompress one Zstandard frame to `2*W*h*C` bytes. Gray has one quantity. RGB and RGBA use G, R−G, B−G and optional alpha, in that order. Each quantity stores W*h low bytes followed by W*h high bytes. Combine each low/high pair into folded z. Add `unfold(z)` to the previous row of the same quantity modulo 2^16, using zero at the top. For RGB and RGBA, add G to the two reconstructed color differences modulo 2^16. No color offset is used in this method.

## 3. High-depth stripe grammar

First byte 0 means literal Gray or interleaved RGB[A], using one byte at D=8, two at D=10/16. Literal length and sample range MUST match. For RGB[A], first byte 1 contains separate predicted byte planes ordered by component G, R, B[,A], low then high within each when D>8. Read exactly K=W*h bytes of samples for each encoded byte plane using the following grammar.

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

An editable layer's raster uses straight RGBA. Preview name length is zero, with its name offset inside or at the end of the name pool. Preview origin is (0,0), visible=1, opacity=65,535, blend=0, stored=logical, and it can be smaller than the canvas. The payload is entirely contained in the declared extent, with width/height equal to stored rectangle, matching precision and channels. It carries no ICC. RGBA declares straight alpha, RGB declares none. Writers emit `ZXI27S` child rasters, and readers also accept §4.2 `ZXTI` for compatible RGB8 child rasters. The shared ICC applies to each raster, including the preview.

Blending and opacity describe editing properties. The embedded preview is supplied by the writer's caller. The wire format does not force a numerical compositor or preview resampler.

### 6.1 ZXIL v2 / v2.2 tiled mipmap container

Current production writers (Photoshop `ZXI.8bi`, `zxi-tile`, `zx-codec`, and `ComfyUI-ZX-Codec`) emit and read — and **ZX Studio 2.4** reads in the browser — the tiled random-access **ZXIL v2** (`revision = 2`) and **ZXIL v2.2** (`revision = 0x20002`, minor 2 / major 2) container, which stores per-layer mip pyramids and fixed square tiles for constant-time viewport and ROI cropping. This subsection defines the container header, layer directory, name/metadata block, and tile index framing, along with the bit-level reconstruction equations for tile modes `0, 1, 2, 8–11, 45`.

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `ZXIL` |
| 4 | u32 | Version word: `2` (v2.0) or `0x00020002` (v2.2) |
| 8 | u32 | Header byte length, `64` |
| 12 | u32 | `flags`. v2.0 accepts `0` or `8`. v2.2 requires `(flags & 1) != 0` (prediction and references enabled) and permits independent additions `2` (edit tree), `4` (checksums), `8` (display). All other bits MUST be zero |
| 16, 20 | u32 each | Canvas width, height, 1–300,000 |
| 24 | u32 | Editable layer count `L`, 1–65,535 |
| 28 | u32 | Preview flag `P`, `0` or `1` (`1` required when `flags & 2`) |
| 32 | u32 | Tile edge `T`, one of `256`, `512`, or `1024` |
| 36 | u32 | UTF-8 layer name pool + optional edit-tree tail byte count `N` (when an optional `ZXE1` edit-tree / extended-attribute block is present at the end of `N`, the final `4` bytes of the `N`-byte span store little-endian `u32 tree_size` preceded by the `ZXE1` payload) |
| 40 | u32 | Shared ICC byte count `I` |
| 44 | u32 | Base layer index (`0` in v2.0, `< L` in v2.2 for dependent composite tiles) |
| 48 | u64 | Total tile record count `K` across all layers, optional preview, and mip levels |
| 56 | u64 | Exact total file byte length (MUST equal EOF) |

**Pages and metadata.** At offset `64` read `L + P` packed 64-byte records. The first `L` describe the editable layers. When `P=1`, the last record describes the preview. Each record contains `i32 x, y`, then `u32 w, h, channels, sample_type, opacity, blend, visible, mip_levels, name_offset, name_length`, then `u64 first_tile_index, reserved`. The last field is zero. Width and height are positive and fit signed 32 bits. Opacity is `0..65535`, blend `0..3`, visibility `0` or `1`. Channels are `1` (Gray), `3` (RGB) or `4` (RGBA). Types `1` (U8) and `2` (U16) allow all three layouts. Type `3` (F16) requires RGBA. Gray stores one sample per pixel, with no implicit color or alpha bytes.

Next read `N` name/tree bytes and `I` ICC bytes (each at most 64 MiB). Name offsets are relative to the name pool. In v2.2 the nonempty name ranges exactly partition that pool. Only the preview name may be empty. With `flags & 2`, the tree and its size word are inside `N` but outside the name pool. A v2.2 preview starts at `(0,0)`, is visible, has opacity `65535` and blend `0`, and fits the canvas. The tree requires a full-canvas preview.

**Display record (`flags & 8`).** Read 24 bytes immediately after ICC. The first four bytes are `u8 fields, valid_bits, is_signed, zero`. The nonzero `fields` mask permits only `1` (CICP) and `2` (window), separately or together. Bytes 4–7 hold CICP primaries, transfer, matrix and full-range flag (`0` or `1`). Offsets 8 and 16 hold window width and center as little-endian binary64. A window requires **every page** to be Gray U16. Valid bits are `0` (all 16), `10`, `12` or `16`, right-aligned. Sign is `0` or `1` (two’s complement). Width is in [1, 131072] and center in [−65536, 65536]. Disabled fields must be all-zero bytes, including the bit depth and sign when the window is absent. Display metadata does not change decoded samples.

**Directory and integrity.** When `flags & 4`, read a little-endian `u32` CRC over all bytes from offset zero through the last metadata byte, including the header, records, all `N` bytes, ICC and any display record. Exclude the CRC itself and the directory. Both checksum types use CRC-32/IEEE (reflected polynomial `0xEDB88320`, initial and final XOR `0xFFFFFFFF`).

The directory starts at `64 + 64*(L+P) + N + I + 24*[(flags & 8) != 0] + 4*[(flags & 4) != 0]`. For `L=2, P=0, N=4, I=0`, flags `1`, `5` and `13` give offsets `196`, `200` and `224` respectively. Read `K` entries of `u64 offset, u32 length, u32 mode`. Offsets are absolute. Payloads follow the directory. With checksums, packets must be contiguous in index order from the directory end to EOF. Each length includes a trailing little-endian `u32` CRC computed over `LE64(global zero-based tile index) || LE32(mode) || LE32(payload byte count) || payload`. The payload byte count excludes the CRC. Verify both the copy packet and its source. A checksum mismatch is corrupt data.

**Levels and modes.** Level 0 is `(w,h)`. Each further level halves both dimensions, rounding up. A page may stop early and cannot continue past the first level with maximum dimension ≤512. Number tiles consecutively by page, level, then row-major within each `ceil(mw/T) × ceil(mh/T)` grid. Each `first_tile_index` equals the preceding total and the final total equals `K`.

The public `libzxdec` whitelist is `0, 1, 2` (literal, constant pixel, Zstd), `8, 9`, `10, 11` (U16 color only) and `16` (RGB8, tile width and height ≤512). v2.2 also permits `32–36` (integer RGB/RGBA prediction) and `45` (exact copy). Historical modes such as `20–22` and `40–44` are outside this whitelist. Gray permits `0, 1, 2, 8, 9` and the v2.2 layer copy below.

**Tile modes `8, 9, 10, 11` (Zstd planar ZigZag residuals).** Let tile width and height after edge clipping be `tw, th`, pixel count `n = tw * th`, channel count `C` (`1`, `3`, or `4`), and page sample type `typ` (`1` = U8, `2` = U16, `3` = F16).

| Mode | `gradient` | `narrow` (8-bit lift) | Allowed `(C, typ)` | Decompressed byte count |
|---:|:---:|:---:|---|---:|
| `8` | false (vertical prefix sum) | false | U8/U16 Gray, RGB, RGBA or F16 RGBA | `n * C * unit` |
| `9` | true (horizontal + vertical prefix sum) | false | U8/U16 Gray, RGB, RGBA or F16 RGBA | `n * C * unit` |
| `10` | false (vertical prefix sum) | true | `C in {3, 4}`, `typ = 2` (U16 color only) | `n * C` |
| `11` | true (horizontal + vertical prefix sum) | true | `C in {3, 4}`, `typ = 2` (U16 color only) | `n * C` |

Here `unit = 2` for U16 or F16 without the narrow lift and `1` otherwise. Let `M = 2^(8*unit) - 1`. For RGBA F16, all reconstruction arithmetic is modulo `2^16` on unsigned words. Write the restored words as little-endian raw F16 bits, preserving signed zero and NaN payloads without floating-point conversion.

1. **Entropy framing.** After stripping the optional 4-byte tile CRC when `flags & 4`, the tile payload is a single dictionary-free RFC 8878 Zstandard frame. The frame header MUST declare the exact decompressed byte count `n * C * unit`, and the output MUST match it. Mode `2` likewise requires a frame content size equal to the raw tile byte count. For all Zstd tile modes, the compressed payload excluding the CRC MUST be at most the raw tile byte count, `n * C * bytes_per_sample` (`1` for U8, `2` for U16/F16), including when the residuals use the narrow lift.
2. **Planar layout**: The decompressed buffer stores `C` consecutive planes `c = 0 .. C-1`, each occupying `n * unit` bytes in row-major order. When `unit = 2`, plane `c` stores `n` low bytes followed immediately by `n` high bytes (byte-split little-endian).
3. **Residual unfolding and prefix-sum reconstruction**: For each plane `c`, initialize row accumulator `prev[0 .. tw-1] = 0`. For each row `y = 0 .. th-1`, initialize `carry = 0`, and for each column `x = 0 .. tw-1`:
   - Read `z = lo[y*tw + x]` (when `unit = 1`) or `z = lo[y*tw + x] | (hi[y*tw + x] << 8)` (when `unit = 2`).
   - Unfold `d = ((z >> 1) XOR -(z & 1)) & M`.
   - If `gradient` is true (modes `9` and `11`), set `carry = (carry + d) & M` and `d = carry`.
   - Set `prev[x] = (prev[x] + d) & M` and store `P[c][y*tw + x] = prev[x]`.
4. **Channel correlation inverse and interleaving**:
   - When `C = 1` (Gray): output sample `P[0][i]`.
   - When `C in {3, 4}` (RGB / RGBA): planes `0, 1, 2 [, 3]` represent `R - G`, `G`, `B - G` `[, A]`. Reconstruct `G = P[1][i]`, `R = (P[0][i] + G) & M`, `B = (P[2][i] + G) & M`, and `A = P[3][i]` (when `C = 4`), interleaved per pixel as `R, G, B [, A]`.
5. **Narrow 8-bit lift (modes `10` and `11`)**: After interleaving the U8 channel bytes `v`, expand each byte `v` into a little-endian U16 sample `(v << 8) | v` (`v * 257`).

**Mode 45.** The payload is exactly one little-endian `u32` global source tile index, excluding any CRC. Both tiles are level 0. The source must be independently decodable in a public mode. Chained copies and self-references are invalid.

- **Layer copy** applies to Gray U8/U16 or RGB8 editable layers. The source is a different editable layer with identical origin, dimensions, channel count and sample type. For local tile coordinates `(tx,ty)` the index must equal `source.first_tile_index + ty*ceil(w/T) + tx`. It need not point backward.
- **Preview copy** applies to a full-canvas RGB or RGBA integer preview. Use the base layer at header offset 44. Translate the tile origin to base-local coordinates, which must be nonnegative and tile-aligned. The indexed tile must match that position, clipped dimensions and sample type. The base needs at least as many channels as the preview. Copy the leading channels of each pixel.

## 7. Small legal files and vectors

| File | Availability | Description |
|---|---|---|
| `samples/vectors/minimum.zxi` | **Downloadable in repo** | Complete 44-byte RGB8 (18, 52, 86), family 3 tag 0 literal, decoded by both `verify_samples.py` and `reference/zxi_c99` |
| `samples/vectors/minimum16.zxi` | **Downloadable in repo** | 49-byte RGBA16 (1, 256, 65535, 0), family 0 literal preserving hidden RGB under zero alpha |
| `samples/vectors/layer-study.zxil` | **Downloadable in repo** | 640×400 8-bit 4-layer + preview ZXIL v1.0 conformance file verified across all stripes |
| `minimum.zxil` / `layered16.zxil` | **Specification examples only** | Illustrative minimal / 16-bit ZXIL v1 layouts described below for implementers |

Complete 44-byte `minimum.zxi`, RGB8 sample (18,52,86):

```text
5a 58 49 32 37 53 0d 0a  01 00 00 00  01 00 00 00
01 00 00 00  00 00 00 00  03 08 00 03  00 00 00 00
04 00 00 00 00 00 00 00  00 12 34 56
```

`minimum16.zxi` is 49 bytes, family 0, 1×1 RGBA16 (1,256,65535,0). Specification-only examples: `minimum.zxil` is 129 bytes (1×1 canvas, one empty editable layer named A, one name byte at 128, no raster payload), and `layered16.zxil` contains preview at 333 (77 B), Base at 410 (189 B), the stored 2×2 patch for the layer named U+7A97 at 599 (73 B), and a zero-length third layer with logical bounds (2,1,4,4), stored bounds (3,2,2,2), and first stored sample group (65535,1481,29285,0).

For downloadable conformance files and verifier commands, see [`samples/README.md`](../../samples/README.md).
