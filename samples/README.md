<a id="english"></a>

# Conformance Vectors & Standalone Verifier

[English](#english) · [简体中文](README.zh-CN.md) · [Format Specs](../docs/specs/SPEC-ZXI-ZXIL.md)

Self-contained bit-level conformance vectors checked on every push by GitHub Actions using only the Python 3.14 standard library (`compression.zstd`, `struct`):

```sh
python -B samples/verify_samples.py
```

- `vectors/minimum.zxi` — 44-byte `ZXI27S` 1×1 RGB8 vector (`SPEC-ZXI-ZXIL` §7)
- `vectors/minimum16.zxi` — 49-byte `ZXI27S` 1×1 RGBA16 vector preserving hidden RGB under zero straight alpha (`SPEC-ZXI-ZXIL` §7)
- `vectors/layer-study.zxil` — 640×400 4-layer `ZXIL` document with embedded composite preview
- `vectors/minimum.zxv1` — 324-byte `ZXV1INT` 1×1 12-bit 4-plane straight-alpha video frame with negative PTS (`SPEC-ZXV1` §6)
