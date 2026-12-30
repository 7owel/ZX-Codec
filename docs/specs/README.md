# ZX-Codec Bit-Level Format Specifications / 格式规范索引

Publisher / 出品方：**ZhenXiang (Wuxi) Technology Co., Ltd.**（`帧象（无锡）科技有限公司`）

All normative bit-level format specifications in this directory are published under **Apache-2.0** alongside the standalone multi-core pure decoder library (`libzxdec`, C11 ABI 1) and the single-threaded scalar C99 reference decoder (`reference/zxi_c99`).

本目录收录 ZX-Codec 全系 6 种公开格式的位级解码规范（按 **Apache-2.0** 协议公开），与开源多核解码库 `libzxdec` 及单线程 C99 参考解码器（`reference/zxi_c99`）逐字节对应。

## 1. Six Public Formats Decoded by `libzxdec` (Apache-2.0)

| # | Format / 格式 | Extension(s) | Wire Signature(s) | Normative Specification | 简体中文版 | Coverage / 覆盖范围 |
|---:|:---|:---|:---|:---|:---|:---|
| 1 | **ZXI** | `.zxi` | `ZXI27S\r\n`, `ZXTI` | [`SPEC-ZXI-ZXIL.md`](SPEC-ZXI-ZXIL.md) (§1–§5) | [`SPEC-ZXI-ZXIL.zh-CN.md`](SPEC-ZXI-ZXIL.zh-CN.md) | Striped lossless 8/10/12/16-bit raster (10/12-bit stored in `D=16` in `libzxdec`, native `D=10` wire streams decoded by `reference/zxi_c99` only), `TW2`, `Z8MP`, and standalone `ZXTI` |
| 2 | **ZXIL** | `.zxil` | `ZXIL` (v1, v2, v2.2) | [`SPEC-ZXI-ZXIL.md`](SPEC-ZXI-ZXIL.md) (§6) | [`SPEC-ZXI-ZXIL.zh-CN.md`](SPEC-ZXI-ZXIL.zh-CN.md) | Layered documents, tiled mipmap pyramids, ICC/CICP/window, public whitelist modes |
| 3 | **ZXF2 HDR** | `.zxf` | `ZXF2` | [`SPEC-ZXF-HDR.md`](SPEC-ZXF-HDR.md) | *(English normative)* | Multi-channel `HALF`/`FLOAT`/`UINT` HDR, stripe directory, `kind=7 layout=1 MICRO1024`, constant `kind=0`, `ZXF1`/legacy rejection |
| 4 | **ZXV1** | `.zxv1`, `.mov` | `ZXV1INT\0`, MOV | [`SPEC-ZXV1.md`](SPEC-ZXV1.md) | [`SPEC-ZXV1.zh-CN.md`](SPEC-ZXV1.zh-CN.md) | All-intra lossless video container, `ZIF1`/`ZIF2`/`ZIF3` packets, straight-alpha preservation, mastering tail & PCM |
| 5 | **ZXRAW** | `.zxraw` | `ZXRW` (v1/v2/v3) | [`SPEC-ZXRAW.md`](SPEC-ZXRAW.md) | *(English normative)* | Lossless camera Bayer/LinearRaw sensor strips, ADC maps, DNG companion metadata, linearization & RGB8 preview |
| 6 | **ZXV3D** | `.z3`, `.zxv3d` | `ZXD3`, `ZXV3DZXD3` | [`SPEC-ZXV3D-Z3.md`](SPEC-ZXV3D-Z3.md) | *(English normative)* | Industrial and research volumes, signed 16-bit B48 (`0x101`) and unsigned 16-bit (`kind 1..4`: `B48`/`B64`/`B48solo`/`B48root`), 3-tier CRC-32, XY/XZ/YZ slicing & 3D ROI |

### Independent Spec Verification & Reference Decoding (`verify_specs.py`)

`verify_specs.py` checks decoded data against `libzxdec/tests/fixtures/expected_manifest.txt` without calling `libzxdec`. The seven fixtures cover six formats. The checks are specific to the test inputs and use a standard Zstandard backend where needed.

1. **`SPEC-ZXF-HDR.md`** (`sample.zxf`, 5ch `HALF`/`FLOAT`): independent Python pixel reconstruction using standard RFC 8878 Zstandard decompression (Python 3.14+ stdlib `compression.zstd`, with fallback to `zstandard` or system `libzstd`) + SHA-256 parity.
2. **`SPEC-ZXRAW.md`** (`sample.zxraw`, 14-bit Bayer, modes `3` and `7`): full pure-Python sensor-strip decode + SHA-256 parity.
3. **`SPEC-ZXV3D-Z3.md`** (`sample.zxv3d` `kind=1 B48` and `sample_b48root.zxv3d` `kind=4 B48root`): full pure-Python brick/slice decode + 3-tier CRC-32 + SHA-256 parity.
4. `sample.zxi`, `sample.zxil` and `sample.zxv1` cover raster pixels, layers and a video packet.

The script also checks four conformance vectors and rejection cases. Extra cases include two-layer copies, optional display data, CRCs and Z3 geometry limits.

```bash
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures
```

`verify_specs.py` 不调用 `libzxdec`，按需使用标准 Zstandard 后端。它按 `expected_manifest.txt` 核对七份样例的解码结果，覆盖六种格式。除浮点 HDR、相机 RAW 和两份体数据外，还检查静图、图层和视频包。另有四份一致性向量和拒绝用例，附加检查包括双层复制、可选显示信息、CRC 和 Z3 几何上限。结果仅适用于这些输入。

## 2. Standalone Historical / Extended Lossy Draft (Outside `libzxdec`)

The following specification documents an independent lossy still-image draft (`ZXP1` / `ZXL2`). It is **not** one of the six lossless formats decoded by `libzxdec` and is retained separately for archival and research interoperability:

| Format Family | English Spec | 简体中文规范 | Status / 说明 |
| :--- | :--- | :--- | :--- |
| **ZX Photo (`ZXP1` / `ZXL2`)** | [`SPEC-ZX-Photo.md`](SPEC-ZX-Photo.md) | [`SPEC-ZX-Photo.zh-CN.md`](SPEC-ZX-Photo.zh-CN.md) | Independent lossy photo draft, **outside the 6-format `libzxdec` scope** |

## Related Documents

- Public format support matrix, ABI 1 commitment, status codes, stride rules & integrity guide: [`docs/SUPPORTED-FORMATS.md`](../SUPPORTED-FORMATS.md)
- Dual-track licensing & offline exit rights: [`COMMERCIAL.md`](../../COMMERCIAL.md) · [`docs/legal/patent-policy.md`](../legal/patent-policy.md) · [`docs/licenses/LICENSE-FREEWARE-EULA.en.txt`](../licenses/LICENSE-FREEWARE-EULA.en.txt)
- Back to [English README](../../README.md) · 返回 [简体中文 README](../../README.zh-CN.md)
