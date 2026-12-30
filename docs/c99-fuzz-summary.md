# Public C99 Reference Decoder Offline Fuzzing Summary

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.** (`帧象（无锡）科技有限公司`)

This page documents the reproducible offline fuzzing campaigns, source fingerprints, minimized corpus breakdown, and independent reproduction commands for the open-source **Apache-2.0 C99 ZXI reference decoder** (`reference/zxi_c99/`).

Of 24,080,075,808 C99 executions, 23,563,312,749 were header or framing probes. The other 516,763,059 covered full-image, region and callback tests. Only the full-image group targeted a complete image (110,796,143 executions). This kit contains 892 minimized C99 inputs. The separate libzxdec run recorded 5,419 minimized inputs which are absent from this kit.

C99 的 24,080,075,808 次执行中，23,563,312,749 次为帧头或封装探测。另 516,763,059 次包括全图、局部区域及回调测试，其中全图测试入口执行 110,796,143 次。本包提供 892 份 C99 精简输入，不含另一次 libzxdec 测试的 5,419 份精简输入。

---

## 1. Strict Scope Boundary & Source Fingerprints

All multi-billion execution figures reported in this document apply **strictly** to the public, single-threaded, pure-scalar C99 read-only reference decoder (`reference/zxi_c99/`). They are accounted **separately** from the closed-source proprietary multi-engine SIMD decoders (which underwent separate offline Clang 18 ASan + UBSan + LSan campaigns totaling **36,713,565** executions plus **3,120 / 3,120** malformed regression replays with 0 crashes, see [docs/benchmarks.md](benchmarks.md)).

- **Target C99 implementation**: `reference/zxi_c99/zx_zxi_ref.c` (`21,866 B`, Apache-2.0)
  - Exact SHA-256: `4e3f9a7415c517e4dd5a3b31f74312032dcb6b8de483c82c5d08c501b42a4064`
- **Target C99 public header**: `reference/zxi_c99/zx_zxi_ref.h` (`3,885 B`, Apache-2.0)
  - Exact SHA-256: `cbacb7939ee2260a17850267d9b71c146b766b720d7b575053316491bcd0b2a0`
- **No fabricated coverage claims**: Local offline campaigns recorded per-target execution counts, crash counts, sanitizer findings, and strict zero-skip minimized-corpus replays. No synthetic line-coverage percentages are claimed where an archived HTML coverage dump is not published.

---

## 2. Offline Exact-Source Campaign Breakdown (`24,080,075,808` Total Executions)

Every execution counted below compiled the exact same `zx_zxi_ref.c` source fingerprint (`4e3f9a7415c517e4dd5a3b31f74312032dcb6b8de483c82c5d08c501b42a4064`). Historical runs compiled against earlier pre-merge source revisions (including an older 44.73B quiet run on a prior revision) were audited by SHA-256 and **strictly excluded** from the totals below.

| Campaign | Platform & Sanitizer Configuration | Counting Method | `fuzz_probe` | `fuzz_decode_full` | `fuzz_decode_roi_stride` | `fuzz_decode_zstd_edge` | Total Executions | Crashes / Faults |
| :--- | :--- | :--- | ---: | ---: | ---: | ---: | ---: | :---: |
| **Audited Baseline — Windows** | Windows x64, MSVC 19.51 `/O2 /Zi /MT /fsanitize=address /fsanitize=fuzzer` (40 rounds) + `/O2 /fsanitize=address` & `/Od /RTCsu` replays | Approx. round sum | `9,939,700,000` | `48,900,000` | `96,400,000` | `81,200,000` | `10,166,200,000` | **0** |
| **Audited Baseline — Linux** | WSL2 Ubuntu 24.04 x86-64, Clang 18.1.3 `-O2 -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all` + LSan (`halt_on_error=1`, 7 rounds × 16 workers = 112 invocations) | Exact sum | `2,439,712,518` | `7,150,292` | `14,108,118` | `8,809,926` | `2,469,780,854` | **0** (0 ASan / 0 UBSan / 0 LSan) |
| **Audited Dual-Platform Subtotal** | Windows MSVC ASan + Linux Clang ASan/UBSan/LSan | Combined | `12,379,412,518` | `56,050,292` | `110,508,118` | `90,009,926` | **`12,635,980,854`** | **0** |
| **Extended Exact-SHA Run — Windows** | Same prebuilt MSVC 19.51 ASan + libFuzzer binaries linked against `4e3f9a74...` (351 rounds, 4 workers) | Exact stat sum | `11,183,900,231` | `54,745,851` | `111,627,979` | `93,820,893` | `11,444,094,954` | **0** |
| **Exact-Source Combined Total** | All campaigns matching `zx_zxi_ref.c` SHA-256 `4e3f9a74...` | Combined | **`23,563,312,749`** | **`110,796,143`** | **`222,136,097`** | **`183,830,819`** | **`24,080,075,808`** | **0** |

### Transparent Composition Disclosure

- **Header & framing probes (`fuzz_probe`)**: `23,563,312,749` executions (**`97.85%`** of the exact-source total). Because header validation rejects malformed framing in nanoseconds, libFuzzer naturally executes orders of magnitude more iterations per second on `fuzz_probe` than on full pixel decode targets.
- **Deep pixel, ROI stride & Zstd callback decode harnesses**: `fuzz_decode_full` (`110,796,143`) + `fuzz_decode_roi_stride` (`222,136,097`) + `fuzz_decode_zstd_edge` (`183,830,819`) = **`516,763,059`** executions (approximately **516.8 million** deep decode executions), all with **0 crashes, 0 ASan errors, 0 UBSan errors, and 0 LSan leaks**.

---

## 3. Published Harnesses & Minimized Corpus Distribution (`fuzz_repro_kit/`)

The public reproduction kit ([fuzz_repro_kit/](../fuzz_repro_kit/)) locks **902 files** (`1,118,764 B`) under [fuzz_repro_kit/kit_sha256_manifest.json](../fuzz_repro_kit/kit_sha256_manifest.json) with zero proprietary code.

### 3.1 Published C / C++ Harness & Tooling Files (`fuzz_repro_kit/harness/`)

| File | Size | Role |
| :--- | ---: | :--- |
| `fuzz_probe.c` | `1,156 B` | Header, magic, dimension, stripe geometry, and ICC slice bounds probing |
| `fuzz_decode_full.c` | `2,657 B` | Full-frame pixel decode and buffer-capacity boundary testing |
| `fuzz_decode_roi_stride.c` | `4,126 B` | Arbitrary ROI rectangle, custom row-stride padding, and guard-byte checks |
| `fuzz_decode_zstd_edge.c` | `3,187 B` | Zstd callback error injection, truncated streams, and window-limit edge cases |
| `replay_target_main.c` | `4,602 B` | Standalone zero-skip deterministic corpus replayer with JSON execution counters |
| `seed_gen.cpp` | `12,514 B` | Synthetic seed generator for valid and adversarial bitstreams |

### 3.2 Minimized Seed Corpus Distribution (`fuzz_repro_kit/corpus/`)

| Target Directory | Corpus Files | Total Bytes | Zero-Skip Replay Status |
| :--- | ---: | ---: | :---: |
| `corpus/fuzz_probe` | `139` | `7,100 B` | `139 / 139` executed, `0` skipped |
| `corpus/fuzz_decode_full` | `237` | `308,890 B` | `237 / 237` executed, `0` skipped |
| `corpus/fuzz_decode_roi_stride` | `247` | `389,106 B` | `247 / 247` executed, `0` skipped |
| `corpus/fuzz_decode_zstd_edge` | `269` | `368,516 B` | `269 / 269` executed, `0` skipped |
| **Total Minimized Corpus** | **`892`** | **`1,073,612 B`** | **`892 / 892` PASS** |

*(Together with the 6 harness source files above plus `LICENSE`, `NOTICE`, `README.md`, and `repro_linux_clang.sh`, the manifest verifies all `902` files before every replay.)*

---

## 4. Why GitHub Actions Defaults to 15 Seconds & How to Run Independent 24-Hour Stress Fuzzing

Public GitHub-hosted Actions runners impose per-job runtime limits and shared free-tier quotas. For that reason, [.github/workflows/fuzz-rref.yml](../.github/workflows/fuzz-rref.yml) performs three deterministic gates on every relevant push and weekly schedule:

1. Byte-length and SHA-256 verification of all `902` files listed in `kit_sha256_manifest.json`
2. Strict zero-skip ASan + full UBSan + LSan replay of all `892` minimized corpus inputs (`skipped == 0`, `nonzero_cb == 0`, `-fno-sanitize-recover=all`)
3. A continuous smoke-fuzzing pass defaulting to `15` seconds per target (configurable via `workflow_dispatch`)

Any independent reviewer can reproduce the zero-skip replay or run an extended 24-hour campaign locally on Linux (`clang` + `libzstd-dev`):

```bash
# 1. Strict 902-file manifest check + 892/892 zero-skip ASan/UBSan/LSan replay only (0s extra fuzzing)
chmod +x fuzz_repro_kit/repro_linux_clang.sh
./fuzz_repro_kit/repro_linux_clang.sh ./reference/zxi_c99 0

# 2. Independent 24-hour continuous stress run (6 hours = 21,600 s per target x 4 targets)
./fuzz_repro_kit/repro_linux_clang.sh ./reference/zxi_c99 21600
```

---

## 中文简明摘要

- **严格分账与源码锚点**：本摘要全部数字仅针对公开 Apache-2.0 单线程纯标量 C99 参考解码器 `reference/zxi_c99/zx_zxi_ref.c`（SHA-256 `4e3f9a7415c517e4dd5a3b31f74312032dcb6b8de483c82c5d08c501b42a4064`），与专有闭源 5 引擎 SIMD 解码器（离线 `3,671.36` 万次 Clang ASan/UBSan/LSan 模糊测试 ＋ `3,120 / 3,120` 畸形回归）严格分开统计。
- **240.80 亿次真实构成**：同源码指纹下累计 `24,080,075,808` 次全部保持 0 崩溃，由已独立复核双平台基线（Windows MSVC ASan 约 `101.66` 亿次 ＋ Linux Clang ASan/UBSan/LSan 精确 `24.70` 亿次，小计 `126.36` 亿次）与同源码 Windows MSVC ASan 延长静默续跑（精确 `114.44` 亿次）组成。其中 `fuzz_probe` 帧头与封装探测占 `97.85%`（`235.63` 亿次），而完整解码、ROI 步长与 Zstd 边界回调三个深解码目标合计 `5.168` 亿次（`516,763,059` 次），旧源码历史跑次已全部剔除。
- **自主长时复现**：GitHub Actions 免费 Runner 受单次时长限制默认每目标冒烟 15 秒，任何第三方均可直接执行上方 `repro_linux_clang.sh` 将第二参数设为 `0`（仅零跳过复播 892 份语料）或 `21600`（单目标 6 小时、4 目标合计 24 小时自主加压复现）。
