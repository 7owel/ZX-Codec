# `libzxdec` Code Audit, Scope-Separated Fuzzing, and Sample Pack Notes

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)

This document consolidates the standalone `libzxdec` source audit metrics, scope-separated fuzzing totals, and dual-track file-size notes for optional GitHub Release sample packs referenced from [README.md](../README.md) and [README.zh-CN.md](../README.zh-CN.md).

---

## 1. Standalone `libzxdec` Source & Symbol Audit Metrics

- **Snapshot separation (`v2.1.1` tag vs `main`)**:
  - **Tagged release `v2.1.1` (`40255a5`)**: `libzxdec/` contains `199` files (`3.72 MB` / `3,717,190 B` in Git LF tree) with vendored `Zstd v1.5.7` decompressor subset.
  - **Current `main` (`Unreleased` security patch in `CHANGELOG.md`, since `11aff5a`)**: upgrades vendored `Zstd` to `v1.6.0` (fixing `CVE-2026-124851`) and adds `tests/test_libzxdec_zstd_dctx_reuse.c`, totaling **`200` files (`3.82 MB` / `3,817,372 B` in Git LF tree)**: **`155`** first-party files (`23,416` lines), **`36`** vendored decode-only third-party files (`Zstd v1.6.0` decompressor subset, `LZ4 v1.12.0` decompressor subset, `SIMDe v0.7.7` subset, `libdeflate v1.24` CRC32 PCLMUL adaptation — all attributed in [NOTICE](../NOTICE)), and **`9`** fixtures and manifests.
- **Locked C11 ABI & zero encoder leakage**: Exports `44` locked C11 ABI symbols (`SOVERSION 1`, `ZXDEC_ABI_VERSION == 1`) with zero `ZSTD_compress*` or `LZ4_compress*` symbols, zero third-party static symbol leaks (`Linux nm = 0` and `Windows dumpbin = 0`, safe to co-link alongside system `libzstd` and `liblz4`), zero static Windows PE TLS directories, and zero network imports.

---

## 2. Scope-Separated Crash Safety & Continuous Fuzzing

| Verification Target | License & Scope | Campaign Summary | Total Executions | Crashes / Sanitizer Alerts |
| :--- | :--- | :--- | ---: | :---: |
| **Public `libzxdec` 6-Format SIMD Decoder (`libzxdec/`)** | Apache-2.0 | Clang-18 `ASan + UBSan + LSan` `libFuzzer` across all 6 formats (`zxi`, `zxf`, `zxraw`, `zxil`, `zxv1`, `zxv3d`), edge coverage `2,698` to `5,137` (`+90.4%`), features `3,496` to `13,243` (`+278.8%`), `5,419` minimized corpora preserved + continuous GitHub Actions CI ([`docs/libzxdec-fuzz-summary.md`](libzxdec-fuzz-summary.md)) | **287.05 million** (`287,053,606`) | **0** |
| **Public C99 Scalar Reference Decoder (`reference/zxi_c99`)** | Apache-2.0 | Same-SHA Windows MSVC ASan + Linux Clang ASan/UBSan/LSan (`516.8M` deep full/ROI/Zstd decodes + `23.56B` header probes, [`docs/c99-fuzz-summary.md`](c99-fuzz-summary.md)) | **24.08 billion** (`24,080,075,808`) | **0** |
| **Proprietary 5-Engine SIMD Suite** | Proprietary (internal record) | Offline Clang-18 ASan/UBSan/LSan across 5 engines + `3,120 / 3,120` malformed corpus replays | **36.71 million** (`36,713,565`) + `3,120` replays | **0** |

### Local Reproduction Commands (Linux Clang)

```bash
# Public 6-format libzxdec ASan + UBSan + LSan libFuzzer harness (30s smoke run)
./fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh ./libzxdec 30

# Public C99 scalar reference decoder 902-file manifest check + 892/892 zero-skip replay
./fuzz_repro_kit/repro_linux_clang.sh ./reference/zxi_c99 0
```

---

## 3. Optional Master Sample Packs & Dual-Track File Size Notes

Large full-resolution sample packs are published as optional assets on [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) so the Git repository stays lightweight:

- **`ZX-Codec-4K-Pro-Samples.zip` (`1.43 GB`)**: 8 full-resolution masters spanning 10K Carina Nebula, 120MP Sentinel-2 Tokyo Bay, public-whitelist 5-layer 16-bit Display P3 (`03_Carina_5_Layers_P3.zxil`, verified 24/24 pages in `libzxdec`), 14-channel *The Lone Monk* HDR, 47MP Leica SL2 RAW, 4K 10-bit *Cave Lion*, 16-bit straight-alpha `.mov`, and de-identified chest CT.
  - *Dual-track size note (`04_The_Lone_Monk_14ch.zxf`)*: The member inside the public sample ZIP is `162.99 MB` (anchor-free single-stream encoding), compared with `160.21 MB` for the default anchored Compact benchmark file in [`docs/benchmarks.md`](benchmarks.md). Decoded pixels are bit-identical.
  - *Dual-track size note (`03_Carina_5_Layers_P3.zxil`)*: The member inside the ZIP is `76.08 MB` (`36.08 MB` 5-layer payload + `39.99 MB` full-resolution 16-bit Composite preview and 4-level mipmap pyramid + container metadata), whereas `36.09 MB` in [`docs/benchmarks.md`](benchmarks.md) is the standalone 5-layer benchmark file without an embedded Composite preview page.
- **`ZX-Codec-Battery-CT-Full.z3` (`1.78 GiB / 1.912 GB`)**: Full `1,152 × 1,142 × 1,142` uint16 industrial lithium-battery CT volume (Zenodo `17010124`, CC BY 4.0) for direct `zxdec-bench` and Viewer evaluation.

---

## 简体中文摘要

- **独立代码审计（严格区分 `v2.1.1` 标签与 `main`）**：`v2.1.1` 标签（`40255a5`）下 `libzxdec/` 共 `199` 文件 / `3.72 MB`（`3,717,190 B`，Git LF 对象树，内置 `Zstd v1.5.7`）。当前 `main`（自 `11aff5a` 起的 `CHANGELOG.md` `Unreleased` 安全补丁）将随附 `Zstd` 升至 `v1.6.0`（修复 `CVE-2026-124851`）并新增 `tests/test_libzxdec_zstd_dctx_reuse.c`，共 **`200` 文件 / `3.82 MB`（`3,817,372 B`，Git LF 对象树）**（第一方 **`155` 文件 `23,416` 行**，随附 `36` 个纯解码第三方文件含 `Zstd v1.6.0` 与 `LZ4 v1.12.0` 子集，及 `9` 份测试样片清单）。导出 `44` 个锁定 C11 ABI 符号，零编码器符号，静态库零第三方符号泄漏（Linux `nm = 0`、Windows `dumpbin = 0`），零静态 PE TLS，零网络导入。
- **分口径模糊测试**：开源 6 格式 SIMD `libzxdec` 累计实跑 **2.87 亿次**（`287,053,606` 次，边覆盖 `+90.4%`，`5,419` 份精简语料，详见 [`docs/libzxdec-fuzz-summary.md`](libzxdec-fuzz-summary.md)），开源标量 C99 参考解码器累计 **240.80 亿次**（含 `5.168 亿次` 深解码 + `235.63 亿次` 帧头探测，详见 [`docs/c99-fuzz-summary.md`](c99-fuzz-summary.md)），内部专有 5 引擎 SIMD 累计 `3,671 万次` + `3,120` 份畸形回归，三者严格分账且均保持 **0 崩溃**。
- **母带样片包双轨说明**：`ZX-Codec-4K-Pro-Samples.zip`（`1.43 GB`）内 `04_The_Lone_Monk_14ch.zxf` 采用无锚单流为 `162.99 MB`（默认含锚基准为 `160.21 MB`，逐位解码一致），`03_Carina_5_Layers_P3.zxil` 总计 `76.08 MB`（含 `36.08 MB` 5 图层净载荷 + `39.99 MB` 合成预览与 4 级金字塔，不含预览页的独立基准为 `36.09 MB`）。完整 `1.912 GB` 电池 CT 样片 `ZX-Codec-Battery-CT-Full.z3` 亦可从 [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) 直接下载实测。

---

Back to [README.md](../README.md) · 返回 [README.zh-CN.md](../README.zh-CN.md) · [Benchmarks](benchmarks.md)
