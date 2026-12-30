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

## Local round trip (`benchmark_quick.py`)

This example uses the proprietary `zx-codec` package under [EULA v7](../docs/licenses/LICENSE-FREEWARE-EULA.en.txt). The read-only `pyzxdec` package cannot encode. Run `python -m pip install zx-codec==2.2.2 numpy`, then run the following from the repository root.

```sh
python -B samples/benchmark_quick.py
```

The script generates deterministic in-memory test tensors (16-bit RGBA gradients with mild noise, high-redundancy gradients, incompressible pure random noise, 16-bit straight-alpha images with hidden non-zero RGB beneath `alpha == 0`, 8-bit RGB, and 4-channel float32 HDR), compares `zxcodec` against `zlib` plus any locally installed optional libraries (`Pillow`, `tifffile`, `zarr`), and asserts `np.array_equal` and SHA-256 bit-exact parity on every output. Pass `--c99-bin <path/to/zxi_ref_c99_test>` to also verify cross-implementation parity between the prebuilt Python wheel encoder and the Apache-2.0 C99 reference decoder.
