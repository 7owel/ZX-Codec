# Public `libzxdec` Multi-Core SIMD Decoder Fuzzing Summary

> The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. The results describe the historical `de0f4f11` baseline only. Individual later changes were not measured by this run.
>
> 六格式 libzxdec 历史测试共执行 287,053,606 次，覆盖完整解码等路径，未单列成功完成完整解码的次数。5,419 份精简输入未随仓分发。公开的 892 份属于另一套 C99 测试。本页记录 `de0f4f11` 历史基线，不能据此判断后来各项改动的表现。

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.** (`帧象（无锡）科技有限公司`)

This page documents the reproducible Clang 18 `ASan + UBSan + LSan` `libFuzzer` campaign executed directly against the open-source **Apache-2.0 C++20 multi-core SIMD decoder (`libzxdec/`)** across all six public ZX bitstream formats (`ZXI`, `ZXIL`, `ZXF2`, `ZXV1`, `ZXRAW`, and `ZXV3D`).

---

## 1. Scope & Exact Build Configuration

All numbers below come strictly from the public standalone `libzxdec` source tree (`ZX-Codec-Public @ de0f4f1150f6de6f713eabbdcb41df9891549587`) and the published unified harness ([fuzz_repro_kit/libzxdec/fuzz_libzxdec_all6.cpp](../fuzz_repro_kit/libzxdec/fuzz_libzxdec_all6.cpp)), using the exact same compiler flags as [.github/workflows/fuzz-libzxdec.yml](../.github/workflows/fuzz-libzxdec.yml). No closed-source encoder code is linked.

- **Compiler & Instrumentation**: `Ubuntu clang version 18.1.3 (1ubuntu1)` on Linux x86-64 (WSL2 Ubuntu 24.04, `AMD Ryzen 9 9950X3D 16-Core Processor`, capped at 12 workers)
- **Flags**: `-O2 -g -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all` (`50,176` inline 8-bit coverage counters / PCs covering all 6 format decoders, runtime AVX2/AVX-512 dispatch, and vendored Zstd/LZ4 pure decompressors)
- **Sanitizer Enforcement**:
  - `UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1:report_error_type=1"`
  - `ASAN_OPTIONS="detect_leaks=1:abort_on_error=1:halt_on_error=1:symbolize=1"`
- **Per-Format Budget**: 6 format-isolated seed buckets × `370 s` × `-jobs=12 -workers=12`, `-max_len=131072`, `-rss_limit_mb=4096`, `-timeout=15`
- **Total Wall-Clock Runtime**: `2,282.42 s` (`24 s` instrumented build + `2,258.42 s` fuzzing, per-format `-merge=1` corpus minimization, and deduplicated union replay)

---

## 2. Recorded executions by format

Each format bucket starts strictly from the published official fixtures for that format (`libzxdec/tests/fixtures/` and `samples/vectors/`), runs 12 parallel libFuzzer workers, minimizes discovered inputs with `-merge=1`, and replays the minimized set under `-runs=0` with ASan + UBSan + LSan active.

| Format Bucket | Initial Seeds | Total Executions (`execs`) | 12-Worker Aggregate Rate (`exec/s`) | Edge Coverage (`init -> final cov`) | Features (`init -> final ft`) | Discovered Inputs | `-merge=1` Minimized Corpus | Peak Worker RSS | Crashes / ASan / UBSan / LSan |
| :--- | :---: | ---: | ---: | :---: | :---: | ---: | ---: | ---: | :---: |
| **`zxi`** | 3 | `85,227,526` | `229,630.9` | `709 -> 2,675` | `762 -> 5,405` | `19,516` (`+19,513`) | `1,173` (`1.72 MiB`) | `531 MB` | **0** |
| **`zxf`** | 1 | `77,560,995` | `208,873.5` | `767 -> 2,724` | `768 -> 6,267` | `21,954` (`+21,953`) | `1,176` (`1.68 MiB`) | `487 MB` | **0** |
| **`zxv1`** | 3 | `71,881,630` | `193,594.5` | `677 -> 2,709` | `762 -> 6,173` | `24,409` (`+24,406`) | `1,204` (`8.15 MiB`) | `494 MB` | **0** |
| **`zxv3d`** | 2 | `29,287,926` | `78,907.0` | `448 -> 1,738` | `460 -> 3,398` | `20,459` (`+20,457`) | `539` (`1.21 MiB`) | `442 MB` | **0** |
| **`zxraw`** | 1 | `19,917,492` | `53,659.9` | `506 -> 1,996` | `507 -> 4,139` | `23,431` (`+23,430`) | `768` (`3.42 MiB`) | `507 MB` | **0** |
| **`zxil`** | 2 | `3,178,037` | `8,560.6` | `1,212 -> 2,015` | `1,374 -> 4,525` | `12,244` (`+12,242`) | `559` (`6.06 MiB`) | `378 MB` | **0** |
| **Combined / Deduplicated Union** | **12** | **`287,053,606`** | **`128,875.6`** | **`2,698 -> 5,137` (`+90.4%`)** | **`3,496 -> 13,243` (`+278.8%`)** | **`122,013` (`+122,001`)** | **`5,419` (`2,473` union / `9.53 MiB`)** | **`654 MB` (union replay)** | **0 / 0 / 0 / 0** |

### Methodology & Boundary Notes

- **Deduplicated Union Coverage**: Because `fuzz_libzxdec_all6.cpp` always exercises stateless `zxdec_probe_bytes` and small-payload `zxdec_video_decode_packet` alongside magic-dispatched container decoding, individual format buckets share common parsing edges. Global cross-format coverage is therefore reported from a single `-runs=0` union replay over all `5,419` minimized inputs (`cov: 5,137`, `ft: 13,243`, exit code `0`, `0` sanitizer alerts).
- **Separate Accounting from C99 Reference**: This campaign exercises the production C++20 SIMD `libzxdec` library and is accounted independently from the C99 campaign (23,563,312,749 header probes and 516,763,059 other executions) documented in [docs/c99-fuzz-summary.md](c99-fuzz-summary.md).
- **Scope Limitations**: Executed on x86-64 Linux (AVX2/AVX-512 runtime paths) with Clang 18 ASan + full UBSan + LSan. MemorySanitizer (`MSan`, which requires an instrumented `libc++`) and ARM64 NEON hardware fuzzing are not included in this run.

---

## 3. Independent Reproduction Commands

Any reviewer on Linux with Clang, CMake, and Ninja can reproduce the instrumented build, fixture replay, and extended continuous fuzzing directly from the public repository:

```bash
# 1. Exact fixture replay + 60s smoke fuzz (ASan + full UBSan + LSan)
chmod +x fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh
./fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh ./libzxdec 60

# 2. Strict zero-mutation fixture replay only
./fuzz_repro_kit/libzxdec/repro_libzxdec_clang.sh ./libzxdec 0
```

---

## 中文简明摘要

- **源码与插桩口径**：本次压测 100% 基于公开 Apache-2.0 仓库 `ZX-Codec-Public @ de0f4f11` 的生产级 C++20 SIMD 多核解码库 `libzxdec/` 与统一 6 格式入口 `fuzz_repro_kit/libzxdec/fuzz_libzxdec_all6.cpp`，采用 Linux x86-64 Clang 18.1.3 开启 `-fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all` 及 `ASAN_OPTIONS=detect_leaks=1`（覆盖 `50,176` 个内联覆盖计数点，零闭源写端）。
- **核心实测战果**：6 格式独立种子桶串行各运行 `370` 秒（12 核并发，含构建与 `-merge=1` 去重总耗时 `38` 分 `02` 秒），累计完成 **`287,053,606`** 次执行（均值 `128,875.6 exec/s`）。全局去重代码边覆盖 `cov` 从官方 12 颗种子的 `2,698` 增长至 **`5,137`（`+90.4%`）**，特性数 `ft` 从 `3,496` 增长至 **`13,243`（`+278.8%`）**，精简沉淀 **`5,419`** 份高密语料（跨格式联合去重 `2,473` 份），全程 **`0` 崩溃、`0` ASan、`0` UBSan、`0` LSan、`0` OOM、`0` 超时**。
- **与 C99 严格分账**：本报告仅记录多核 C++20 SIMD 开源库 `libzxdec` 实测，与纯标量 C99 参考解码器的 `240.80` 亿次记录（[docs/c99-fuzz-summary.md](c99-fuzz-summary.md)）严格分开列账。
