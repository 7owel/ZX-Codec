# Conformance Vectors & Standalone Verifier · 公开校验样件

[English](#conformance-vectors--standalone-verifier--公开校验样件) · [中文说明](#中文说明) · [Format Specs](../docs/specs/SPEC-ZXI-ZXIL.md)

Self-contained bit-level conformance vectors checked on every push by GitHub Actions using only the Python 3.14 standard library (`compression.zstd`, `struct`):

```sh
python -B samples/verify_samples.py
```

- `vectors/minimum.zxi` — 44-byte `ZXI27S` 1×1 RGB8 vector (`SPEC-ZXI-ZXIL` §7)
- `vectors/minimum16.zxi` — 49-byte `ZXI27S` 1×1 RGBA16 vector preserving hidden RGB under zero straight alpha (`SPEC-ZXI-ZXIL` §7)
- `vectors/layer-study.zxil` — 640×400 4-layer `ZXIL` document with embedded composite preview
- `vectors/minimum.zxv1` — 324-byte `ZXV1INT` 1×1 12-bit 4-plane straight-alpha video frame with negative PTS (`SPEC-ZXV1` §6)

---

## 中文说明

不依赖任何第三方包的独立位级一致性测试向量，每次提交均由 GitHub Actions 使用 Python 3.14 标准库自动校验像素、透明隐藏色、图层目录与时间戳。
