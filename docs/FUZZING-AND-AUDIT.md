# `libzxdec` Code Audit, Scope-Separated Fuzzing, and Sample Pack Notes

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)

This document consolidates the standalone `libzxdec` source audit metrics, scope-separated fuzzing totals, and dual-track file-size notes for optional GitHub Release sample packs referenced from [README.md](../README.md) and [README.zh-CN.md](../README.zh-CN.md).

---

## 1. Standalone `libzxdec` Source & Symbol Audit Metrics

- **Historical source snapshots** (Git LF objects, before the 2.2.0 changes)
  - **Tagged release `v2.1.1` (`40255a5`)**: `libzxdec/` contains `199` files (`3.72 MB` / `3,717,190 B` in Git LF tree) with vendored `Zstd v1.5.7` decompressor subset.
  - **Post-release snapshot `c4bf3169`** contains `200` files (`3,881,507 B`) including the Zstd `1.6.0` decoder and its context-reuse regression. See [NOTICE](../NOTICE) for third-party attribution.
- **Release `v2.2.0` decoder (`libzxdec 2.2.0`).** ABI 1 keeps the original 44 functions and adds three typed volume reads. The [header](../libzxdec/include/zxdec/zxdec.h) and [export list](../libzxdec/exports/libzxdec.def) specify all 47. The release Linux archive and shared library expose the C API only. Windows checks the DLL export list and checks the static library for unprefixed third-party names. The COFF archive also contains compiler support and private implementation symbols.

---

## 2. Historical test counts by decoder

The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. Of 24,080,075,808 C99 executions, 23,563,312,749 were header or framing probes. The other 516,763,059 covered full-image, region and callback tests. Only the full-image group targeted a complete image (110,796,143 executions).

CI job counts and test executions are different measures. Zero reported crashes applies only to the recorded runs.

| Verification Target | License & Scope | Campaign Summary | Total Executions | Crashes / Sanitizer Alerts |
| :--- | :--- | :--- | ---: | :---: |
| **Historical public `libzxdec` 6-format SIMD run (`libzxdec/`)** | Apache-2.0 | Clang-18 `ASan + UBSan + LSan` `libFuzzer` across all 6 formats (`zxi`, `zxf`, `zxraw`, `zxil`, `zxv1`, `zxv3d`), edge coverage `2,698` to `5,137` (`+90.4%`), features `3,496` to `13,243` (`+278.8%`), `5,419` minimized inputs recorded in the historical campaign (not bundled) ([`docs/libzxdec-fuzz-summary.md`](libzxdec-fuzz-summary.md)) | **287.05 million** (`287,053,606`) | **0** |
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

Large full-resolution sample packs are published as permanent immutable assets under [`v2.1.0` GitHub Releases](https://github.com/7owel/ZX-Codec/releases/tag/v2.1.0) so the Git repository stays lightweight and large archives are not re-uploaded:

- **[`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) (`1.43 GB`)**: 8 full-resolution masters spanning 10K Carina Nebula, 120MP Sentinel-2 Tokyo Bay, public-whitelist 5-layer 16-bit Display P3 (`03_Carina_5_Layers_P3.zxil`, verified 24/24 pages in `libzxdec`), 14-channel *The Lone Monk* HDR, 47MP Leica SL2 RAW, 4K 10-bit *Cave Lion*, 16-bit straight-alpha `.mov`, and de-identified chest CT.
  - *Dual-track size note (`04_The_Lone_Monk_14ch.zxf`)*: The member inside the public sample ZIP is `162.99 MB` (anchor-free single-stream encoding), compared with `160.21 MB` for the default anchored Compact benchmark file in [`docs/benchmarks.md`](benchmarks.md). Decoded pixels are bit-identical.
  - *Dual-track size note (`03_Carina_5_Layers_P3.zxil`)*: The member inside the ZIP is `76.08 MB` (`36.08 MB` 5-layer payload + `39.99 MB` full-resolution 16-bit Composite preview and 4-level mipmap pyramid + container metadata), whereas `36.09 MB` in [`docs/benchmarks.md`](benchmarks.md) is the standalone 5-layer benchmark file without an embedded Composite preview page.
- **[`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) (`1.78 GiB / 1.912 GB`)**: Full `1,152 × 1,142 × 1,142` uint16 industrial lithium-battery CT volume (Zenodo `17010124`, CC BY 4.0) for direct `zxdec-bench` and Viewer evaluation.

---

## 简体中文摘要

- **独立源码快照。** `v2.1.1`（`40255a5`）下 `libzxdec/` 共 199 个文件，Git LF 对象合计 3,717,190 字节，内置 Zstd 1.5.7。后续快照 `c4bf3169` 共 200 个文件，合计 3,881,507 字节，含 Zstd 1.6.0 及上下文复用回归测试。`v2.2.0` 正式版保留 ABI 1 的 44 个原接口，新增 3 个带类型的体数据读取接口。Linux 发布配置的静态库和动态库、Windows DLL 均按 47 个公开 C 函数核对。Windows 静态库另含编译器支持和带前缀的内部符号。
- **历史测试分账。** 六格式 libzxdec 历史测试共执行 287,053,606 次，覆盖完整解码等路径，未单列成功完成完整解码的次数。5,419 份精简输入未随仓分发。公开的 892 份属于另一套 C99 测试。C99 的 24,080,075,808 次执行中，23,563,312,749 次为帧头或封装探测。另 516,763,059 次包括全图、局部区域及回调测试，其中全图测试入口执行 110,796,143 次。上述次数不能按 CI 作业数推算。另列的专有引擎测试不计入这两组。零崩溃只限各自的历史记录。详见[六格式记录](libzxdec-fuzz-summary.md)和 [C99 分项](c99-fuzz-summary.md)。
- **母带样片包双轨说明**：`ZX-Codec-4K-Pro-Samples.zip`（`1.43 GB`）内 `04_The_Lone_Monk_14ch.zxf` 采用无锚单流为 `162.99 MB`（默认含锚基准为 `160.21 MB`，逐位解码一致），`03_Carina_5_Layers_P3.zxil` 总计 `76.08 MB`（含 `36.08 MB` 5 图层净载荷 + `39.99 MB` 合成预览与 4 级金字塔，不含预览页的独立基准为 `36.09 MB`）。完整 `1.912 GB` 电池 CT 样片 [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) 亦可从固定 `v2.1.0` 直链直接下载实测。

---

Back to [README.md](../README.md) · 返回 [README.zh-CN.md](../README.zh-CN.md) · [Benchmarks](benchmarks.md)
