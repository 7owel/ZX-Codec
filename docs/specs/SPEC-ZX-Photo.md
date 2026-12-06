# ZX Photo — Bit-Level Specification v1.0

English normative text · [简体中文](SPEC-ZX-Photo.zh-CN.md)

This document specifies the `ZXP1` v1/v2 envelope and entropy syntax, the texture and P3 mesh presets, and the `ZXL2` v1–v3 low-rate syntax. The interoperable `ZXP1` pixel profiles specified in full here are predictive, mesh 18–32, and texture 9–34. §7 identifies retained compatibility profiles whose complete reconstruction is still defined by the existing reference implementation.

## 1. Integers and color

Offsets are zero based. u16/u32 are little-endian. A varuint stores 7 payload bits per byte starting at the least significant group. Bit 7 signals another byte. At most five bytes encode u32, and byte five is at most 15. Signed event z is folded to `2*z` for z≥0 and `−2*z−1` otherwise. Unfold is `(u>>1) XOR −(u&1)`. `[condition]` is 1 or 0. `med(l,t,tl)=clamp(l+t−tl,min(l,t),max(l,t))`. `ceilDiv(a,b)=(a+b−1)//b`. Integer division in signed predictors truncates toward zero. Right shifts on signed data are arithmetic. Saturate RGB values to [0,255].

Both formats reconstruct opaque code-value RGB8, raster order. Primaries 0 is sRGB, 1 is Display P3. ICC bytes are preserved as given. Color-management and transfer to the display are outside the reconstruction. Wherever used below, `sample(x)=clamp(trunc(x+0.5),0,255)`; `rn(x)` is round-to-nearest ties-to-even. Reference transforms use IEEE binary32 with the stated expression order. `ZXP1` uses separate multiply/add in transforms. ZXL2's DCT uses fused multiply-add. Different libm rounding at a quantization boundary can shift an RGB8 component by one on a valid lossy file. This does not change the required discrete parse or entropy state.

## 2. Outer headers

### 2.1 ZXP1

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `ZXP1` |
| 4 | u8 | Version 1 or 2 |
| 5, 6 | u8 each | Precision 8, components 3 |
| 7 | u8 | Primaries, 0 or 1 |
| 8 | u8 | Method |
| 9 | u8 | Bitstream profile |
| 10, 14 | u32 each | W, H, positive, product≤100,000,000 |
| 18 | u32 | Quality parameter Q |
| 22 | u32 | ICC length I≤1,048,576 |
| 26 | I bytes | ICC |
| 26+I | rest | Method body |

| Method | Name | Profile | Q range | v2 allowed |
|---:|---|---|---|---|
| 0 | Predictive | 0–3 | 0–400 | No |
| 1 | Lifting | 0–5 | 2–400 | No |
| 2 | Mesh | 0–32 | 0–400 for p<6, 0–100 otherwise | p≥18 |
| 3 | High-Q | 8–18 | 1–400 | No |
| 4 | High-Q blocks | 1–14 | 1–400 | No |
| 5 | Texture | 0–34 | 1–400 | p≥9 |

Q is a method parameter. It has no common scale across encoders. Presets are encoder choices. The reference CLI writes high=(5,26,58), balanced=(5,26,86), compact=(5,32,121), p3-high=(2,31,24), tuples (method,profile,Q). Mesh writer preset 33 signals profile 31. Texture presets 35 and 36 signal profiles 32 and 30 respectively, with preset 36 using v1. Legacy ZXP1 v1 texture coefficients use a single-state stream where v2 uses grouped entropy. The version does not change coefficient interpretation.

### 2.2 ZXL2

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII `ZXL2` |
| 4 | u8 | Version 1, 2 or 3 |
| 5 | u8 | Flags bits 0–7 |
| 6 | u8 | Primaries, 0 or 1 |
| 7 | u8 | Flags bits 8–15, zero for v1/v2 |
| 8, 12 | u32 each | W, H, positive, product≤100,000,000 |
| 16 | u32 | Quantizer Q, v1: 1–1024, v2/v3: 16–16,384 |
| 20 | u32 | ICC length I≤1,048,576 |
| 24 | u32 | Number of split luma macroblocks |
| 28 | I bytes | ICC |
| 28+I | rest | One grouped entropy stream (§3), to EOF |

The effective q is Q for v1 and Q/16 for v2/v3. For flags, bit n has weight 2^n.

| Bit | Meaning |
|---:|---|
| 0 | Per-macroblock 16×16 versus four 8×8 choices |
| 1 | Chroma from luma (CfL), with transmitted slopes |
| 2 | Inverse lapping on luma |
| 3 | Transmitted luma activity ranks |
| 4 | Exposure companding |
| 5 | Fixed 16×16 when bit 0 is clear |
| 6 | Use bilinear chroma instead of luma-weighted chroma when CfL is enabled |
| 7 | CfL detail correction after upsampling |
| 8 | Joint run/amplitude tokens |
| 9 | Transmitted directional quantization index |
| 10 | Edge-gated luma deblocking |
| 11 | Four separately coded chroma detail planes |

Bits 12–15 are reserved, zero. The standard low-rate presets use `ZXL2` v2 with flags 79 (bits 0,1,2,3,6). The decoder accepts the other declared flag combinations with the rules in §6.

## 3. Model tables, rANS and repairs

A compact table of M models starts with ceilDiv(M,8) bytes of activation bits, low bit first. Missing bits imply a model in which symbol 0 has frequency 4096. For every activated model in index order, read u32 mask of symbols 0–31. It must be nonzero. Read varuint positive frequency for each set bit in symbol order except the highest, whose frequency is 4096 minus the preceding sum. Each frequency is positive. Writers clear unused activation bits. Build cumulative starts in ascending symbol order.

Given state x, slot s=x&4095, pick the interval `start<=s<start+freq`. Then `x=freq*(x>>12)+s−start`. The low-width suffix is a **separate** bitstream. Prefix 0–15 means u=prefix. Otherwise take k=prefix−12 bits from the suffix and let `u=(1<<k)+bits(k)`. Bits are least-significant first within each byte and within each value. Signed events use unfolded u, unsigned events use u directly. Writers zero-pad the last suffix byte; the reference checks exact byte consumption. Individual signed Photo events require u<2^20.

| Syntax | Layout after compact model tables | Schedule and refill |
|---|---|---|
| Single-state | u32 initial state, u32 renorm byte count, u32 suffix byte count, renorm bytes, suffix bytes | State floor 2^23. While below floor, append next byte at low 8 bits |
| Four-lane | four u32 initial states, u32 renorm byte count, u32 suffix byte count, same sections | Causal event index mod 4, same byte refill |
| Grouped | one varuint event count per model, eight u32 initial states, u32 renorm **word** count, u32 suffix byte count, renorm u16 words, suffix bytes | Visit model-major, ordinal within each model mod 8. State floor 2^16. If below floor, append next u16 at low 16 bits |

Initial states are at least their floor. Grouped states are shared across models, starting the lane index at zero in each model. Decode prefixes into independent queues for each model. A default symbol-zero model can fill its queue with zero without touching the state. The causal reconstruction requests the next prefix for its selected model and consumes suffix bits **in causal event order**. Both schedules must consume all prefixes, required renormalization units and suffix bytes, and every state ends at its floor. A reader must bound counts by method geometry before allocating queues. All described streams read exactly their declared lengths.

Repair tables carry u32 count followed by ascending nonoverlapping pixel locations. Initialize next=0. An ordinary entry has varuint gap then varuint folded amplitude (≤510). A tight entry has varuint `code`, with gap=code>>3 and amplitude=code&7. If amplitude=7, add one varuint (≤503). Tight amplitude is 1–510. For each repair add `unfold(amplitude)` to each of the three decoded components at index `next+gap`, saturate to RGB8, and set next=index+1. Pixel indices must fit the image. Repairs wrap up their method body.

## 4. ZXP1 predictive and texture

### 4.1 Predictive, method 0

Use one 648-model single-state stream. Visit pixels in raster order and channels G, R, B. Keep G and the differences R−G/B−G as history. For the current plane use the same-plane l,t,tl,tr,ll,tt as left, top, top-left, top-right, left-left, top-top. For interior x,y, tr at the right edge is t, ll missing is l, tt missing is t.

```text
ax=abs(l−ll)+abs(t−tl)+abs(tr−t)
ay=abs(t−tt)+abs(l−tl)+abs(t−l)
spread=abs(t−l)+min(ax,ay)+abs(t+l−2*tl)//2
activity = count(spread > each of 0,1,3,6,12,24,48,96)
shape = (1 if ax>ay+2 else 2 if ay>ax+2 else 0) + 3*[t>=l]
p=med(l,t,tl)
if (l−tl)*(t−tl)>0 and spread<=64: p+=clamp(l+t−tl−p,−3,3)
if ax>2*ay+4: p=trunc((p+l+1)/2)
if ay>2*ax+4: p=trunc((p+t+1)/2)
```

For first row or column activity and shape are zero; predictor is left, above, or zero at origin. For R/B add current G to p. For color and p-profile≠2, at interior x,y add the correction
`clamp(trunc(clamp(trunc(8*(gx*cx+gy*cy)/(gx^2+gy^2+48)),−6,6)*dG/8),−32,32)` where `gx=G_top−G_topLeft`, `gy=G_left−G_topLeft`, and cx,cy are the same differences on the color-history plane. For B with profile≠2 also add `clamp(trunc(dR/4),−8,8)`. Clamp p to 0–255. For G, anchor=`[p>24]+[p>72]+[p>168]`. For R/B anchor=`[abs(dG)>0]+[abs(dG)>2]+[abs(dG)>7]`; dG/dR are earlier current-pixel events. Read signed z from `((c*9+activity)*6+shape)*4+anchor`. Output p+z in [0,255] and store that output minus G for R/B history. End after the one stream.

### 4.2 Texture profiles 9–34

For profiles <29 read one rank byte 0–6 per 32×32 region (including partial edges), raster order. For ≥29 use 16×16 regions and a 14-model **single-state** map stream, even in v2. At each region let l be previous rank or t if missing (start 3), t upper rank or l if missing. `p=(l+t+1)//2`. Read signed z at `p+7*[abs(l−t)>=2]`, rank=p+z in 0–6. Then read three plane streams in Y/X/B order. Profiles 12–14 insert §4.3 weights between Y and X. All planes use the following grammar. Finish with tight repairs.

Plane width/height are padded to multiples of N, where N=16 for profiles 15–17 and N=8 otherwise. W/H in the outer file remain unchanged. Every plane uses 86 models, one single-state stream in v1 or grouped stream in v2. A grouped plane has at most padded area + block count events. Visit blocks in raster order. Let pDC be median-edge prediction of quantized DC codes with first row/column using the one available predictor and origin zero. Read signed DC innovation at model 0, add pDC, require |code|≤200,000. DC value is code × `(Q/32)*(.78 if plane=Y else .68)*(N/8)`.

AC uses the alternating diagonals of frequencies (x,y), DC omitted. For sum s=1…2N−2, y increases for odd s and decreases for even s over the positions fitting the block. `class=min(7,floor(4*s/N))`, `rho=(x*x+y*y)/(2*N*N)`. Let `near=(left_count+top_count)//(2*N*N/64)`, with missing counts zero. Read signed nonzero count C at model `1+[near>2]+[near>7]+[near>16]+[near>32]`, constrain 0≤C≤N*N−1. This count is stored for the adjacent blocks. Let `remaining` be available positions including the current one. Until C=0, read signed z at
`6+10*class+2*([16*C>=remaining]+[6*C>=remaining]+[3*C>=remaining]+[3*C>=2*remaining])+recent`.
Here recent is 1 when the preceding visited AC z was nonzero, initially 0. Require |z|≤32767. Decrease C for a nonzero and reject if C exceeds remaining−1. Further coefficients are zero after C=0.

Use the rank of the block origin. AC step is `(Q/32) * rank_gain * (1+rho*rise)`, with rank gains `.44,.59,.72,.85,1,1.15,1.30`. For p<23 rise is .68 for Y or 1.7 for X/B. For p≥23 choose `3.8,8,15` at `(p−23)%3` for p<29, or 3.8 for p≥29. Multiply that rise by 1.3 on X/B. For p=15–17 nonzero z reconstructs `sign(z)*(abs(z)+.075)*step`; otherwise `z*step`.

The orthonormal inverse DCT uses `B[f,x]=sqrt((f==0?1:2)/N)*cos(pi*(x+.5)*f/N)`. For texture, calculate horizontal then vertical, accumulating even and odd frequencies separately with increasing f, then sum/difference for symmetric outputs. For each of the two axes apply the inverse lapping at each N boundary, vertical first and then horizontal. Let a0,b0 be the nearest pair and a1,b1 the next pair. With `m_i=(a_i+b_i)/2`, `d_i=(b_i−a_i)/2`, set `t0=.894427191*d0−.447213595*d1`, `t1=.894427191*d1+.447213595*d0`. Replace each pair by `m_i−t_i,m_i+t_i`, then crop to the declared dimensions.

For p≥18 apply the following interior-only filter on each plane to the unfiltered 3×3 neighborhood. Let d_i be each sample minus center. `a=sum(d_i)/9`, `v=max(0,sum(d_i^2)/9−a^2)`. Strength is .28/.44/.68 at 18/19/20, .42 at 21–22, .15 at ≥23. `noise=strength*(Q/32)*(1.55 if X/B else 1)*(.50+.135*rank)`. Replace center by `center+min(.86,noise^2/(v+.0001))*a`.

Convert the reconstructed opponent channels by `avg=Y/302+cbrt(.0037930733)`, `dx=X/(302*xscale)`, `db=B/(302*bscale)`. Let `l=(avg+dx)^3−bias`, `m=(avg−dx)^3−bias`, `s=(avg+db)^3−bias`, where bias=.0037930733. Scale pairs are:

| Profile p | xscale | bscale |
|---|---:|---:|
| 29–31, 23–25 | 8.3 | .61 |
| ≥26 excluding 29–31 | 4.2 | .32 |
| 12,15,22 | 3.6 | .25 |
| 9,13,16,21 | 6 | .43 |
| 10,14,17,18–20 | 10 | .74 |
| 11 | 16 | 1 |

Multiply (l,m,s) by rows (11.031567,−9.866944,−.164623), (−3.254147,4.418770,−.164623), (−3.658851,2.712923,1.945928). Each linear result t becomes `j=clamp(round(65536*t),0,65536)`, `u=j/65536`. Output `sample(255*(12.92*u if u<=.0031308 else 1.055*u^(1/2.4)−.055))`. Rounding for nonnegative j uses add-one-half then truncate. Apply tight repairs after color conversion.

### 4.3 Texture 12–14 cross-channel correction

After Y and before X, read a 96-byte weight record for each 128×128 luma region in raster order. Each record stores 4 phases × 2 color planes × 12 taps, signed weight=byte−128. At each pixel use phase `2*(y&1)+(x&1)`. Let v=Y at this point, l/r/t/b and tl/tr/bl/br its nearest axis/diagonal neighbors, and s the average of the four axis neighbors at distance 3. Clamp all lookups at image edges. Let dx=(r−l)/2, dy=(b−t)/2, g=v−s, and nonlinear(d)=d*min(1,abs(d)/18). The ordered features are

```text
[v−(l+r)/2, v−(t+b)/2, dx, dy,
 v−(tl+br+tr+bl)/4, (tl+br−tr−bl)/4, g, (l+r−t−b)/4,
 nonlinear(dx), nonlinear(dy), nonlinear(g), 1]
```

After both residual color planes are reconstructed, add `sum(weight_i*feature_i)/64` to the applicable X or B sample. Sum in tap order. Then perform the color conversion of §4.2.

## 5. ZXP1 mesh profiles 18–32

The body is optional 8×8 protection flags, luma, Cb, Cr, then tight repairs. There are `ceilDiv(W,8)*ceilDiv(H,8)` block flags, bit-packed low-first, for p≥22 except 28,29,31. Spectral short mode is p∈{27,28,31,32}. Luma has 648 models in short mode, 640 with flags and no short mode, 512 otherwise. It is grouped in v2. In v1 use four lanes for p≥31 and one state otherwise. A grouped luma stream has at most 65 events per 8×8 block.

### 5.1 Luma

Visit blocks in raster order. Block origin is `x=8*bx−((-W)&7), y=8*by`. Set step= max(.125,Q/16). Keep a vector of quantized coefficients above each block and the block to its left. Missing vectors and prior diagonal DC are 0. Use diagonals of indices k=8*v+u, increasing v within every diagonal (no parity reversal).

For a spectral block the DC predictor is median-edge of left, top and top-left DC, using the available neighbor alone on the first block row/column. In short mode predict last index from `p=(left_end+top_end+1)//2`, read `last=p+event(640+p//8)`, require 0–63. Set later indices to zero; without short mode last is 63. At each visited coefficient k let `amp=abs(left[k])+abs(top[k])+[u>=2]*abs(current[k−1])+[v>=2]*abs(current[k−8])`. For k=0 use `abs(left[0]−top[0])` instead. Define `act(a)=count(a>0,2,5,10,21,46,95)` over comparisons to those seven thresholds. Read signed event at `8*k+act(amp)`. Add the DC predictor for k=0 only. Require |q_k|≤16384. Multiply by step, then apply the 8-point orthonormal inverse DCT in two column passes with transposition, accumulating all frequencies in increasing order. At physical positions inside the image output `clamp(128+rn(x),0,255)`.

For a protected block reconstruct only its in-image samples in raster order. Use t=top or 128, l=left or t, tl=top-left or t, tr=top-right within the current block or t. Predict p=med(l,t,tl). When (t−tl)*(l−tl)>0 add `clamp(l+t−tl−p,−3,3)`. Let spread=`abs(t−tl)+abs(l−tl)+abs(tr−t)`, and side be previous actual innovation on this block row, initially 0. Model=`512+16*act(spread)+4*([side!=0]+[abs(side)>2]+[abs(side)>6])+2*(row&1)+(col&1)`. Innovation is event times −1 when l<t, +1 otherwise. Require p+innovation in 0–255. Quantized history is all zeros except DC=`rn((mean(block)−128)*8/step)`. Its end index is zero.

### 5.2 Chroma

Chroma mode k is 22 for p≥29, 21 for 26–28, p for 19–21, and 0 otherwise. Decode Cb then Cr.

* **Mode 0.** Each plane uses a 128-model single-state stream. At (x,y), let t=top or 128, l=left or t, tl and tr be upper neighbors or t. Predictor p=med(l,t,tl). Let `g=abs(l−t)+abs(tr−t)+abs(tl−t)`; let e be sum of absolute left and upper innovations, with missing innovations zero. Model `((2*(y&1)+(x&1))*8+act(g))*4+[e>0]+[e>1]+[e>3]`. Add signed event times −1 when t<l, +1 otherwise. Require an 8-bit result.
* **Modes 19–21.** Use a 64-model single-state stream for a ceilDiv(W,2)×ceilDiv(H,2) base. For every row initialize l=tl=128 and previous innovation e=0. At each point t=upper or l on the first row, `d=t−l`; model=`2*(4*act(abs(d)+abs(t−tl))+[abs(e)>0]+[abs(e)>2]+[abs(e)>6])+[d<0]`. Add signed event to med(l,t,tl), constrain to 8-bit, advance tl=t, l=value and e=event.
* **Mode 22.** The base size is the same, but there is one byte per base row with row mode 0,1,2 (first row 0). One 30-model single-state stream codes row residuals. Starting previous=0 each row, read a zero run at model `6*mode+gap_model(previous)`. If it fills the row, end. Otherwise read unsigned u at `18+4*mode+[run!=0]+2*[previous>2]`. Require u≤255; the following nonzero residual is `unfold(u+1)` modulo 256. Update previous=run. Decode runs by continuation below. Restore mode 0 by running sum modulo 256, mode 1 by directly adding the upper sample, and mode 2 by both running sum of residuals and adding the upper sample. Every running sum starts at zero.

In modes 19–22, expand each base value to a 2×2 cell and crop. Then read u32 override count ≤W*H. In modes 19–20 the entries are encoded like tight repairs and update only the one chroma value. In modes 21–22 use an eight-model single-state stream. Start previousGap=0, next=0. Gap is an unsigned run at `gap_model(previousGap)`. Amplitude is an unsigned event at `6+[gap==0]`. Require amplitude 1–510 and `next+gap<W*H`. Add unfolded amplitude to that cell, require result 0–255, then set next=index+1 and previousGap=gap. In all cases chroma updates are range-checked, with no saturation.

`gap_model(g)=[g>0]+[g>2]+[g>8]+[g>32]+[g>128]`. Read unsigned gap parts until a value <2^19−1. The maximum part 2^19−1 continues into another part in the same model. Running sum cannot exceed the remaining row or plane extent.

Finally let cb=Cb−128, cr=Cr−128. Convert with `R=Y+((91881*cr+32768)>>16)`, `G=Y+((-22554*cb−46802*cr+32768)>>16)`, `B=Y+((116130*cb+32768)>>16)`, clip RGB, then apply tight repairs. The name P3 mesh refers to the profile and does not override the header primaries.

## 6. ZXL2 reconstruction

Use a 126-model grouped stream, or 174 models when flag 11 is set. Set `bx=ceilDiv(W,16), by=ceilDiv(H,16)`. Luma working dimensions are 16bx×16by, chroma dimensions 8bx×8by. Grouped event bound is 4096 plus 4× padded luma area, or 6× with flag 11. Read luma macroblocks in raster order. If flag 0 or 3 is set, read signed mode at model 120, 0–7. Its high bits give activity rank (mode>>1), low bit indicates four 8×8 children. When flag 0 is clear, the split bit MUST equal absence of flag 5. If no mode event, use rank=1 and the same default split rule. If flag 9 set, next signed event at 123 is direction 0–2, otherwise 0. Each split uses 8×8 blocks TL,TR,BL,BR (group 0); each unsplit uses one 16×16 block (group 1). The total split count must match the header.

### 6.1 Blocks and quantization

For each component maintain its own grid of quantized DC codes. Luma grid is 2bx×2by. A 16×16 code is written to all four cells it covers, 8×8 to one cell. Chroma/detail grids are bx×by. At the upper-left grid location predict DC by med(left,top,corner) with the one available on first row/column and zero at origin. Model base is 24*group for 0–3, or `126+12*(group−4)` for 4–7. Read signed DC event at base, add prediction and store the code, |code|≤32768.

Scan AC in the alternating diagonal order of §4.2. Let at start at 1 including DC's index 0. Define `zone(i,N^2)` as 0 for i<4, 1 for i<11, 2 for i<floor(N²/3), 3 for i<floor(2*N²/3), else 4. Read signed event at base+1+zone(at,N²). With flag 8 clear this is run. With flag 8 set fold it back to unsigned token. Zero terminates. A joint token in 1–12 yields `p=token−1`, `run=1+p//4`, `value=(1+(p&3)//2)*(−1 if p&1 else 1)`. Other joint tokens encode run=token−12. Run is 1…N²−at. Advance at by run−1, read signed value at base+6+zone(at,N²) unless already given, reject 0 or |value|>32768, and put it at scan index at. Advance at by one; no terminator when at=N².

For coefficient (x,y), `r=sqrt(x*x+y*y)*8/N`. AC step `q*(.48+.105*r+.014*r*r)*gain[rank]`, gains `.77,.93,1.09,1.29`. Chroma/detail multiplies this by `.72+.065*r`. For nonzero luma direction d multiply by `1+(-.20 if d=1 else .20)*(x−y)/max(1,x+y)`. DC step is q×.49 (luma N=16), q×.245 (luma N=8), q×.46 (other). Reconstitute coefficient as code×step, plus a CfL term only for AC. Use orthonormal DCT basis from §4.2. ZXL2 uses column pass, transpose, second pass, transpose, accumulating with an initial multiply then increasing-index fused multiply-add. Without nonzero CfL slope, each pass stops after its maximum nonzero coefficient index (DC only gives `(DC*B[0,0])*B[0,0]`).

### 6.2 Chroma, filtering and final color

Compute a 2×2 box average of reconstructed **pre-inverse-lap** luma for CfL. Read group 2 then 3, each a grid of 8×8 chroma blocks, Q as given, rank fixed 1. If flag 1, each group starts with signed slopes at model 121 for group 2 or 122 for group 3. Slopes are −31…31 and stored in raster order, one per 4×4 chroma-block region (64×64 luma pixels). For each chroma block DCT the guide's block, add `(slope/16)*guideCoeff` to each reconstructed AC. With flag 11 read groups 4–7 in order, same 8×8 grammar/geometry, no slopes, effective q=2.7*q. Their values are chroma A horizontal, A vertical, B horizontal, B vertical respectively. Require all entropy counters and bytes consumed.

If flag 2 reverse lapping on luma, vertical then horizontal, at every multiple of 8. For pair a,b across the edge let d=(a−b)*(−.22/1.44), output a+d,b−d. If flag 10 deblock, horizontal position first then vertical position. For cross-boundary a,b between immediate left/upper l and right/lower r, let `g=clamp(.5*q,1.1,5)`, `e=b−a−.5*((a−l)+(r−b))`; if |e|<g and |(a−l)−(r−b)|<g, add .22e to a and subtract it from b.

For each in-image pixel (x,y) consider chroma cells in order `(cx,cy),(nx,cy),(cx,ny),(nx,ny)`, with `cx=x//2, cy=y//2`, `nx=clamp(cx+(1 if x odd else −1),0,8*bx−1)`, and ny similarly. Start weights 9,3,3,1. For CfL with flag 6 clear and flag 7 clear, multiply each weight by `1/(1+.0065*(L−Lsmall)^2)`, where Lsmall is the 2×2 average from filtered luma at that cell. Divide the weighted sum by the total weight. When CfL and flag 7 set use base weights, compute `r=clamp(L−weighted_Lsmall,−18,18)`, and add `clamp(slope*r/24,−5,5)` for each respective chroma at this 64×64 luma region. With flag 11 add to each upsampled chroma its horizontal detail times `(-1)^x` plus its vertical detail times `(-1)^y`, both from the centered cell (cx,cy).

With chroma a,b the output is `G=L+128−.543*a−.18*b`, `R=G+2*a`, `B=G+.7*a+2*b`. If flag 4, transform each output component v by `max(3,3+v/(255*.053526144))^2−9`. Finish by sample(). The low-rate stream has no trailing repair table.

## 7. Retained ZXP1 compatibility syntax

These recipes are allowed by the current native decoder. The table specifies their envelope and stream extents. Their remaining reconstruction branches are outside the standalone profiles in this edition.

| Recipe | Method body |
|---|---|
| Lifting (1) | A u8 rank per 32×32 region, 0–6. Then 27 bias-64 slope bytes per 128×128 region, values 1–127. Three single streams with 42 models per wavelet band, then ordinary repairs |
| Mesh (2), p<18 | For p≥6 precision map packed low-first, one bit per region with side 32 (p 6–8), 16 (9–11) or 8 (12–17). Three single-state streams of 756 models. Ordinary repairs if p<9, tight otherwise |
| High-Q (3) | u32 nested length, then whole `ZHQ1` v2 payload, then tight outer repairs |
| High-Q blocks (4) | Whole `ZHQ1` v3 payload to EOF |
| Texture (5), p 0–8 | u8 rank per 32×32 region, then three single streams of 8 models per wavelet band. p<4 uses half-width/height chroma, with each of two subsequent correction sections consisting of 36 bytes per 64×64 chroma region, then a 24-model single stream. Tight repairs |

For wavelet layouts, repeatedly split W,H into ceil-halves while both ≥8, up to five levels. Each split contributes three detail bands and one shared coarsest LL follows, for `3*levels+1` bands total. The nested header `ZHQ1` has version, depth 8, channels 3 and primaries at bytes 4–7, then W,H,Q as u32 at 8,12,16 and profile u8 at 20. W,H,Q,primaries and profile agree with the envelope.

## 8. Conformance vectors

> **Availability**: All ZX Photo files named in this section are **specification examples only** and are not bundled in `samples/vectors/` (which contains the four lossless ZXI/ZXIL/ZXV1 vectors listed in [`samples/README.md`](../../samples/README.md)).

`minimum-black.zx` is a 119-byte ZXP1 v1 predictive 1×1 RGB8 black pixel. All 648 models are implicit, with 81 activation bytes zero, state 2^23 and both section lengths zero. `minimum-low.zx` is a 215-byte 1×1 ZXL2 v2 file, Q=352, fixed 16×16 (flag 32), no splits or ICC, with six grouped prefix events and a one-byte suffix.

`minimum-photo.zx` is a 134-byte native 1×1 predictive profile-0 file with Q=0 and no ICC. Header is `5a 58 50 31 01 08 03 00 00 00 01 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00`. The table selects prefix 18 for models 0/219/435, with an arithmetic state of 8,388,608, zero renorm bytes, three suffix bytes. For these events the 6-bit suffix values are 40,3,4, producing G=52, R=18, B=86.

| Vector | Header / structural expectation |
|---|---|
| `photo-high.zx` | 5,393 bytes, ZXP1 v2 (5,26,58), 121×79, prefix counts 7,408/1,284/894, 31 repairs |
| `photo-p3.zx` | 17,235 bytes, ZXP1 v2 (2,31,24), 121×79, primaries 1, luma count 9,254 |
| `photo-zxp1-v1.zx` | 154,276 bytes, ZXP1 v1 (5,30,135), 768×512, 588-byte ICC, 1,742 repairs |
| `photo-low.zx` | 1,236 bytes, ZXL2 v2 flags 79, 121×79, Q=352, ten split blocks, 1,976 prefixes |

The examples above describe the wire syntax. For the release’s photo tool and sample workflows, see the [release package list](../../README.md#downloads) and [Web Studio](https://7owel.github.io/ZX-Codec/demo/).
