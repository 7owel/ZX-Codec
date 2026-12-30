# ZX-Codec Change History · 版本记录

## v2.2.2

- [Native v2.2.2](https://github.com/7owel/ZX-Codec/releases/tag/v2.2.2) · [zx-codec 2.2.2, proprietary](https://pypi.org/project/zx-codec/2.2.2/) · [pyzxdec 0.2.0](https://pypi.org/project/pyzxdec/0.2.0/)
- The Apache-2.0 reader `pyzxdec 0.2.0` ships separately with `libzxdec 2.2.0`.
- 原生版与专有读写包 `zx-codec` 为 2.2.2。Apache-2.0 只读包 `pyzxdec` 单独发版，0.2.0 内含 `libzxdec 2.2.0`。
- **Hygiene, thread-safety and verification hardening (C11 ABI 1 unchanged, 47/47 exports, zero bitstream or license changes):**
  - **`libzxdec` HDR `LocalPool` thread-safety fix**: Fixes concurrent helper teardown synchronization in `libzxdec/src/hdr/hdr_decode.cpp` and adds the 240-round `--pool-threads` stress regression (`libzxdec_hdr_pool_threads`). Also clarifies the `zxdec_last_error()` message on unsupported legacy `.zxf` inputs to recommend offline OpenEXR export via `ZX-Codec-Exporter`.
  - **Authoritative SHA-256 verification in `zxdec-bench` and `manifest.json`**: Adds `libzxdec/tests/fixtures/manifest.json` and enforces `--manifest`, `--expected-sha256`, or explicit `--self-check-only` checking in `zxdec-bench --verify-sha256` instead of relying only on self-consistency.
  - **Verification scripts and system-dependency guards**: Updates `samples/benchmark_quick.py` for OpenEXR 3.5+ symmetric in-memory timing, Zarr 3 support, and per-iteration decoded verification. Adds `_zxdec_reject_vendored_path` in `libzxdec/CMakeLists.txt` so `-DZXDEC_USE_SYSTEM_DEPS=ON` rejects any vendored headers or libraries, and hardens `docs/specs/verify_specs.py --extra-zxf` to fail closed on missing or non-whitelisted inputs.
  - **CT boundary disclosures, Exporter channel guard and Python metadata**: Documents hot slice buffer allocation and synchronous vs sequential Zarr 3 ROI scheduling boundaries across `README.md`, `README.zh-CN.md`, and `docs/benchmarks.md`. Updates standalone `ZX-Codec-Exporter` to refuse silent channel dropping when exporting multi-channel `.zxf` files to `tiff32f` (requiring OpenEXR or explicit `--allow-drop-channels` with a warning), and aligns the `zx-codec` Python wheel description to reference EULA Section 2.4 for the offline exporter.
- **卫生治理、线程安全与校验加固维护版（C11 ABI 1、47 个导出函数、码流格式与许可协议均保持不变）：**
  - **`libzxdec` HDR `LocalPool` 线程安全修复**：修复 `libzxdec/src/hdr/hdr_decode.cpp` 多线程辅助工作轮次退出同步竞态，新增 240 轮 `--pool-threads` 压测用例（`libzxdec_hdr_pool_threads`），并明确不支持的旧版 `.zxf` 报错提示指向离线导出器 OpenEXR 恢复路径。
  - **`zxdec-bench` 权威 SHA-256 校验与 `manifest.json`**：新增 `libzxdec/tests/fixtures/manifest.json`，在 `zxdec-bench --verify-sha256` 中落实 `--manifest`、`--expected-sha256` 或显式 `--self-check-only` 校验。
  - **校验脚本与系统依赖守卫**：更新 `samples/benchmark_quick.py` 适配 OpenEXR 3.5+ 纯内存对称计时、Zarr 3 与逐轮像素复验。在 `libzxdec/CMakeLists.txt` 增加 `_zxdec_reject_vendored_path`，确保 `-DZXDEC_USE_SYSTEM_DEPS=ON` 拒绝任何内置头文件或库路径，并加固 `docs/specs/verify_specs.py --extra-zxf` 在路径缺失或非白名单包类型时严格非零退出。
  - **CT 口径边界、离线导出器防静默丢通道与 Python 元数据对齐**：在 `README.md`、`README.zh-CN.md` 与 `docs/benchmarks.md` 补充热切面输出分配与 Zarr 3 顺序/同步 ROI 调度边界说明。更新独立离线导出器 `ZX-Codec-Exporter`，在多通道 `.zxf` 导出 `tiff32f` 时默认拒绝静默丢弃附加通道（需改用 OpenEXR 或显式传入 `--allow-drop-channels` 并打印警告），并将 `zx-codec` Python 轮子说明中的离线导出器条款引用统一对齐至 EULA 第 2.4 条。

## v2.2.1

- [Native v2.2.1](https://github.com/7owel/ZX-Codec/releases/tag/v2.2.1) · [zx-codec 2.2.1, proprietary](https://pypi.org/project/zx-codec/2.2.1/) · [pyzxdec 0.2.0](https://pypi.org/project/pyzxdec/0.2.0/)
- The Apache-2.0 reader `pyzxdec 0.2.0` ships separately with `libzxdec 2.2.0`.
- 原生版与专有读写包 `zx-codec` 为 2.2.1。Apache-2.0 只读包 `pyzxdec` 单独发版，0.2.0 内含 `libzxdec 2.2.0`。
- **Pure-decode 3-in-1 acceleration (C11 ABI 1 unchanged, 47/47 exports, zero bitstream or encoder changes, with speedups below from non-exclusive per-patch development comparisons):**
  - **16-bit 3/4-plane `ZIF1` video (`ZXV1`)**: Enables runtime-dispatched AVX2 decoding selectively for 16-bit 3- and 4-plane `ZIF1` packets across both single-packet (`zxdec_video_decode_packet`) and batch worker (`zxdec_video_batch_read`) paths while keeping all other layouts on the portable path (`7.90–9.54x` on 4K16 synthetic single-packet ZIF1 development checks, with `ZX_FORCE_SIMD=scalar` preserved).
  - **Industrial CT `.z3` (`ZXV3D`)**: Adds diagonal 8-row SIMD band restoration for `w == 48` bricks (`k <= 16384`), column-prefix early-stop for MED prediction while still verifying full-slice CRC-32, and runtime-dispatched PCLMUL CRC-32 reuse (`1.76–2.87x` across 28 1T/4T battery CT non-exclusive development comparisons: 1T `1.84–2.87x`, 4T `1.76–2.85x`).
  - **Layered `.zxil` and Camera `.zxraw`**: Vectorizes 4-channel RGBA 8/16-bit tile interleaving (preserving `alpha == 0` hidden RGB bit-exact) using baseline SSE2/SIMDe unpack ops (`2.27x` on 5-layer full-read 1T `.zxil`), and optimizes `ZXRAW` `BitReader` tail-bounded word reads, branch-reduced 0/1/2-byte rANS refills, and runtime-dispatched AVX2 mode-5 vertical predictor restoration (`1.47x` on mode-5 full-image 1T `.zxraw`, `1.16x` on 47MP full-image 1T `.zxraw`).
- **纯读三合一提速维护版（C11 ABI 1 与 47 个导出函数、码流格式及许可边界均保持不变，以下倍率为分项回移非独占开发对照数据）：**
  - **16 位 3/4 平面 `ZIF1` 视频（`ZXV1`）**：为单包与批读 worker 路径定向启用 16 位 3/4 平面 `ZIF1` 运行时 AVX2 解码分派，其余格式与布局维持便携路径（4K16 合成单包 ZIF1 开发对照提速 `7.90–9.54×`，完整保留 `ZX_FORCE_SIMD=scalar` 回退）。
  - **工业 CT `.z3`（`ZXV3D`）**：新增 `w == 48`（`k <= 16384`）8 行斜向 SIMD 还原、MED 列前缀早停（仍强制校验整片 CRC-32）及复用运行时 PCLMUL 硬件 CRC-32（电池 CT 1T/4T 共 28 项非独占开发对照提速 `1.76–2.87×`，其中 1T `1.84–2.87×`、4T `1.76–2.85×`）。
  - **多图层 `.zxil` 与相机 `.zxraw`**：使用基线 SSE2/SIMDe 向量化 4 通道 RGBA 8/16 位瓦片交织（`alpha == 0` 透明像素隐藏 RGB 逐位保留，5 层全读 1T `.zxil` 提速 `2.27×`），并优化 `ZXRAW` 边界受限 `BitReader`、0/1/2 字节 rANS 补字节路径与运行时 AVX2 模式 5 纵向预测还原（模式 5 全图 1T `.zxraw` 提速 `1.47×`，47MP 全图 1T 提速 `1.16×`）。

## v2.2.0

- **GitHub Release**: [v2.2.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.2.0) · [v2.2.0 PyPI](https://pypi.org/project/zx-codec/2.2.0/)
- **Volume reads.** The Apache-2.0 decoder reads signed 16-bit B48 volumes (wire tag `0x101`) using the same 16-thread brick workers as unsigned volumes. ABI 1 keeps all 44 original C functions and adds `zxdec_volume_read_rois_typed`, `zxdec_volume_read_slice_typed` and `zxdec_volume_read_full_typed`. Use the reported sample type. The original unsigned calls reject signed volumes without writing to the destination. This change covers decoding only.
- **Selective access.** Stream native ZXV1 through large-file callbacks, reuse ZXF anchors across batch reads, skip unrelated ZXRAW strips and decode overlapping volume regions once per brick. ZXI and ZXIL choose workers by the input blocks that cover each request, resolving the earlier 47MP 16-bit ZXI single-thread slowdown.
- **Builds and terms.** The C11 test covers all 47 calls. The release export checks compare names, and builds can use external Zstd, LZ4 and SIMDe. See [COMMERCIAL.md](COMMERCIAL.md) for the four licensing cases and `EULA-2026.12-v7` freeware terms. Existing releases retain their original agreements.
- **体数据读取。** Apache-2.0 解码器为有符号 16 位 B48 体数据（`0x101`）复用原有 16 线程并行解码。ABI 1 保留原 44 个 C 接口，新增批量区域、切片和全卷三个带类型的读取接口。旧无符号接口遇到有符号数据会拒绝读取并保持输出不变。本次只增加读取能力。
- **按需读取。** 原生 ZXV1 支持大文件回调，ZXF 批量读取可复用锚点，ZXRAW 跳过无关条带，重叠体区域按砖块去重。ZXI 和 ZXIL 按实际覆盖的输入块调度线程，同时消除早期 47MP 16 位 ZXI 单线程偏慢问题。
- **构建与许可。** C11 测试覆盖 47 个接口，发布配置逐名核对导出，构建支持外置 Zstd、LZ4 和 SIMDe。四类许可及 `EULA-2026.12-v7` 免费软件条款见 [COMMERCIAL.md](COMMERCIAL.md)。旧版协议保持不变。

- **Bundled dependency.** CVE-2026-124851 affects upstream Zstandard 1.5.1–1.5.7. Updating the vendored decompressor in `libzxdec` from 1.5.7 to [Zstandard 1.6.0](https://github.com/meta/zstd/releases/tag/v1.6.0) brought in the upstream fix. Local work included symbol isolation and regression tests.
- **内置依赖。** CVE-2026-124851 影响上游 Zstandard 1.5.1–1.5.7。`libzxdec` 将内置解压组件从 1.5.7 升至 [Zstandard 1.6.0](https://github.com/meta/zstd/releases/tag/v1.6.0)，随升级引入上游修复。本地工作包括符号隔离和回归测试。

> The entries below describe earlier releases. For v2.2.2 use the [v7 terms](docs/licenses/LICENSE-FREEWARE-EULA.en.txt) and [current plug-in list](README.md).
> 以下只记录旧版。v2.2.2 请查 [v7 条款](docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)和[现行插件清单](README.zh-CN.md)。

## v2.1.1

- **GitHub Release**: [v2.1.1 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.1.1) · [v2.1.1 PyPI](https://pypi.org/project/zx-codec/2.1.1/)

> **`.zxf` Migration Notice (`v2.0.x` -> `v2.1.x`) & Legacy Detection Guide / `.zxf` 跨版迁移与检测说明**
>
> - **English**: Starting with `v2.1.0`, the open-source `libzxdec` decoder enforces the unified single-stream `ZXF2` floating-point profile (`layout=1 MICRO1024`, zero isolated single-byte Zstd blocks) and explicitly returns `ZXDEC_ERR_UNSUPPORTED` (`status == 2`) on historical `ZXF1` files (`5a 58 46 31` magic) and legacy `v2.0.x` isolated per-plane `.zxf` streams (`kind = 1`, or anchored `kind = 3` with `submode` `1..4`).
>   - **How to detect legacy `.zxf` files**: Run `./build/zxdec-bench --json <file.zxf>` (legacy files report `ZXDEC_ERR_UNSUPPORTED` with an explicit diagnostic from `zxdec_last_error()`), or inspect wire headers and packet-kind whitelists directly with zero C++ build via `python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures --extra-zxf <file.zxf>` (structure-only header and packet-kind check, exiting non-zero if the target path is missing or non-whitelisted, and not substituting for offline `ZX-Codec-Exporter` full-channel recovery).
>   - **How to recover or migrate offline**: Use the standalone free offline `ZX-Codec-Exporter` (under the applicable current EULA §2.4) to export any legacy `ZXF1` or `v2.0.x` `.zxf` archive bit-exact to standard OpenEXR (`.exr`) preserving all channels (including RGBZ, UINT, and AOVs). 32-bit float TIFF (`.tiff`) is limited to primary Gray/RGB/RGBA channels only. See [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md) and [`docs/specs/SPEC-ZXF-HDR.md`](docs/specs/SPEC-ZXF-HDR.md).
> - **中文**：自 `v2.1.0` 起，开源纯解码库 `libzxdec` 统一执行单流 `ZXF2` 浮点规范（`layout=1 MICRO1024`，零孤立单字节 Zstd 块），对早期 `ZXF1`（文件头 `5a 58 46 31`）及 `v2.0.x` 孤立分平面 `.zxf` 码流（`kind = 1` 或 `kind = 3` 且 `submode` 为 `1..4`）明确返回 `ZXDEC_ERR_UNSUPPORTED`（状态码 `2`）。
>   - **旧版 `.zxf` 检测方法**：运行 `./build/zxdec-bench --json <file.zxf>`（旧版文件将明确返回 `ZXDEC_ERR_UNSUPPORTED` 及 `zxdec_last_error()` 说明），或无需编译直接执行 `python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures --extra-zxf <file.zxf>`（仅执行容器、文件头与条带包类型白名单结构校验，指定路径缺失或含非白名单包类型时直接报非零退出，不替代离线 `ZX-Codec-Exporter` 全通道恢复验证）。
>   - **离线无损读回与迁移**：使用免费独立离线导出器 `ZX-Codec-Exporter`（依现行 EULA §2.4），可永久离线将任意历史 `ZXF1` 与 `v2.0.x` `.zxf` 档案逐位无损导出为标准 OpenEXR（`.exr`）以完整保留全部通道（含 RGBZ、UINT 与多 AOV），32-bit 浮点 TIFF（`.tiff`）仅适用于主通道 Gray/RGB/RGBA。详见 [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md) 与 [`docs/specs/SPEC-ZXF-HDR.md`](docs/specs/SPEC-ZXF-HDR.md).

- **Security, Packaging & Build Integration (`libzxdec` 2.1.1)**: Upgrades vendored decode-only `LZ4` from `v1.9.2` (`CVE-2021-3520`) to official `v1.12.0`. Lowers CMake minimum to `3.20`, adds full `install()` / `export()` / `find_package(libzxdec CONFIG)` / relocatable `libzxdec.pc`, eliminates all third-party `ZSTD_*`/`LZ4_*`/`FSE_*`/`HUF_*`/`POOL_*`/`libdeflate_*` static symbol leaks from both Linux `libzxdec.a` (`nm = 0`) and Windows `zxdec_static.lib` (`dumpbin = 0`, verified with real system `libzstd` + `liblz4` co-linking in CI), aligns `zxdec_volume_read_full`/`read_rois`/`read_slice` to `dst_bytes >= required_bytes` + `ZXDEC_ERR_BUFFER_TOO_SMALL`, adds Windows MSVC `libzxdec + install` CI, and adds Linux `Operating System :: POSIX :: Linux` metadata classifiers to the `zx-codec` Python wheels alongside the 4K 175% smooth custom-scrollbar Windows installer (`M-02`).
- **Bit-Level Specs, Symmetric C++ Benchmarks & Zero-Compile Reproduction**: Publishes Apache-2.0 bit-level pure-decode specifications for all remaining formats ([`SPEC-ZXF-HDR.md`](docs/specs/SPEC-ZXF-HDR.md), [`SPEC-ZXRAW.md`](docs/specs/SPEC-ZXRAW.md), [`SPEC-ZXV3D-Z3.md`](docs/specs/SPEC-ZXV3D-Z3.md)) with independent pure-Python verifier (`docs/specs/verify_specs.py`, `4/4` pixel-exact), adds the symmetric same-process C++20 benchmark suite (`repro_fair_cpp/`) comparing `libzxdec` against native OpenEXR and FFmpeg `libavcodec` FFV1 (including strict `AVERROR_EOF` + `pb->error` stream-error checking), ships prebuilt standalone `zxdec-bench` reproduction kits for Windows x64 (`/MT`) and Linux x86-64 (static ELF), publishes [`docs/SUPPORTED-FORMATS.md`](docs/SUPPORTED-FORMATS.md), and aligns [`COMMERCIAL.md`](COMMERCIAL.md) 1:1 with the then-current Freeware EULA Section 4.1(1)–(5) plus enterprise multi-machine PoC evaluation licensing.
- **Historical decoder tests.** The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. See the [six-format results](docs/libzxdec-fuzz-summary.md), the [C99 breakdown](docs/c99-fuzz-summary.md) and the [test kit](fuzz_repro_kit/libzxdec/README.md). The published execution total describes a specific run, separate from routine CI.
- **中文总览**：全面升级内嵌纯解码 `LZ4` 至 `v1.12.0`（修复 `CVE-2021-3520`），CMake 最低版本降至 `3.20` 并补齐 `install()` / `find_package` / `pkg-config`，消除 Linux（`nm = 0`）与 Windows（`dumpbin = 0`）静态库全部第三方符号污染并新增 Windows CI 与 6 格式公开 Fuzz CI。补齐全部 6 格式 Apache-2.0 位级解码规范与纯 Python 校验器（`verify_specs.py`）、同进程对称纯 C++ OpenEXR/FFV1 基准套件（`repro_fair_cpp/`）、六格式 `libzxdec` 历史测试摘要（[`docs/libzxdec-fuzz-summary.md`](docs/libzxdec-fuzz-summary.md)，该轮记录为零崩溃）、Windows/Linux 双端免编译 `zxdec-bench` 复现包、PyPI Linux 平台元数据补齐及 4K 175% 真机平滑自绘滚动条安装器（`M-02`）。
- 六格式 libzxdec 历史测试共执行 287,053,606 次，覆盖完整解码等路径，未单列成功完成完整解码的次数。5,419 份精简输入未随仓分发。公开的 892 份属于另一套 C99 测试。该轮执行总数与日常 CI 次数分开统计。

## v2.1.0

- **GitHub Release**: [v2.1.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.1.0) · [v2.1.0 PyPI](https://pypi.org/project/zx-codec/2.1.0/)
- **English**: Introduces the standalone Apache-2.0 multi-core C++20 pure decoder library (`libzxdec/`) covering all 6 public ZX formats (`.zxi`, `.zxil`, `.zxf`, `.zxraw`, `.zxv1`, `.z3`) with locked C11 ABI (`zxdec/zxdec.h`), header-only C++20 wrapper (`zxdec/zxdec.hpp`), and OIIO / FFmpeg contract adapters. Moves `.zxf` floating-point streams to unified single-stream `layout=1 (MICRO1024)` with zero isolated single-byte Zstd blocks (`libzxdec` returns `ZXDEC_ERR_UNSUPPORTED` on legacy `v2.0.x` `.zxf` layouts while `ZX-Codec Exporter` continues bit-exact offline export). Voluntarily discontinues the Premiere Pro, After Effects and Media Encoder plug-ins in view of [Adobe Developer Terms §6.17](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md). Retains four creative host plug-ins for Adobe Photoshop (`ZXI.8bi`), DaVinci Resolve (`ZXV1.dvcp`), Blender and Cinema 4D, plus separate QuickLook integration. Provides the public `ZX-Codec-Battery-CT-Full.z3` volume sample and standalone `libzxdec` (`zxdec-bench` CLI for full-volume decode benchmarks and the public C11 API for 3-axis slice and 3D ROI reads, full benchmark tables in `docs/benchmarks.md`), and slims the repository by splitting external adapters (`ComfyUI-ZX-Codec`, `zx-mcp`) and moving large `.webp` media out of the Git worktree.
- **中文**：正式推出独立 Apache-2.0 多核 C++20 全 6 格式纯解码库（`libzxdec/`，完整支持 `.zxi` / `.zxil` / `.zxf` / `.zxraw` / `.zxv1` / `.z3`，提供稳定 C11 ABI、C++20 仅头文件封装及 OpenImageIO / FFmpeg 契约适配器）。将 `.zxf` 浮点码流统一升级为无孤立单字节 Zstd 块的单流 `layout=1 (MICRO1024)` 布局（`libzxdec` 对旧版 `v2.0.x` `.zxf` 明确返回 `ZXDEC_ERR_UNSUPPORTED`，免费离线导出器 `ZX-Codec Exporter` 继续永久逐位无损读回）。考虑 [Adobe 开发者条款第 6.17 条](docs/ADOBE-VIDEO-PLUGINS-NOTICE.md)的地域限制，自本版起主动停止分发 Premiere Pro、After Effects 和 Media Encoder 视频插件。继续保留 Adobe Photoshop（`ZXI.8bi`）及 DaVinci Resolve（`ZXV1.dvcp`）、Blender、Cinema 4D 四款创意宿主插件，另有 QuickLook 集成。提供公开体数据样片 `ZX-Codec-Battery-CT-Full.z3` 与开源 `libzxdec` 独立读端（`zxdec-bench` 命令行用于全卷解码基准，公开 C11 API 用于三轴切片与 3D ROI 随机读取，完整基准数据见 `docs/benchmarks.md`），并完成公开仓库瘦身（拆分 `ComfyUI-ZX-Codec` / `zx-mcp` 与大体积 `.webp` 媒体）。

## v2.0.1

- **GitHub Release**: [v2.0.1 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.0.1) · [v2.0.1 PyPI](https://pypi.org/project/zx-codec/2.0.1/)
- **English**: Capability-gate hardening and maintenance release with seven creative host plug-ins in that release (Photoshop, DaVinci Resolve, Blender, Cinema 4D, plus the Premiere Pro, After Effects and Media Encoder plug-ins discontinued in `v2.1.0`). Adds full-frame `ZX-RAW` decoding and public 3D CT volume support (`B48`/`B64`). Restores clean spatial prediction for native 8-bit gray, full 16-bit gray, and Train tiles, unifies cross-page exact tile reuse (`mode 45`) across multi-layer `ZXIL` writers, removes color-transform dual-compression competition in `v2.2` high mode, cleans Linux wheel symbols and binary hygiene, deduplicates bundled Adobe SDK terms inside `ZX-Codec-Setup-2.0.1-win-x64.exe`, exposes `"crop_supported"` in `zx info` for `.zxraw`, and updates `zx-mcp/selftest.py` for installed-environment self-checks across all 7 bundled samples.
- **中文**：能力闸解耦与合规维护版本，当时随该版本提供七款创意宿主插件（Photoshop、DaVinci Resolve、Blender、Cinema 4D 及自 `v2.1.0` 起停止分发的 Premiere Pro、After Effects、Media Encoder 插件）、`ZX-RAW` 全图无损读取与公开 3D CT 体数据读写（`B48`/`B64`）。恢复原生 8-bit 灰度、满 16-bit 灰度与 Train 瓦片空间预测，统一多图层 `ZXIL` 跨页同坐标精确复用（`mode 45`），消除 `v2.2` 高压缩路径原色与色变换双压择短，完成 Linux wheel 符号清理，完成安装包 `ZX-Codec-Setup-2.0.1-win-x64.exe` 内 Adobe SDK 条款去重，在 `zx info` 为 `.zxraw` 新增 `"crop_supported"` 能力字段并更新 `zx-mcp/selftest.py` 适配安装态全 7 份样片自检。

## v2.0.0

- **GitHub Release**: [v2.0.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v2.0.0) · [v2.0.0 PyPI](https://pypi.org/project/zx-codec/2.0.0/)
- **English**: Unified Windows desktop suite installer (`ZX-Codec-Setup-2.0.0-win-x64.exe`), standalone zero-dependency offline exporter (`ZX-Codec-Exporter` for Windows x64 and Linux x86-64), dual-platform Python wheels (`win_amd64` and `manylinux_2_28_x86_64`), Apache-2.0 pure-scalar C99 reference decoder (`reference/zxi_c99/`) with reproducible ASan/UBSan/LSan fuzz kit (`fuzz_repro_kit/`), and Apache-2.0 local stdio MCP adapter (`zx-mcp/`). Published by ZhenXiang (Wuxi) Technology Co., Ltd.
- **中文**：整合版 Windows 桌面套件安装器（`ZX-Codec-Setup-2.0.0-win-x64.exe`）、零外部依赖独立离线导出器（Windows x64 与 Linux x86-64）、双平台 Python 预编译包（`win_amd64` 与 `manylinux_2_28_x86_64`）、Apache-2.0 纯标量 C99 参考解码器（`reference/zxi_c99/`）及可复现模糊测试包（`fuzz_repro_kit/`），并附带 Apache-2.0 本地 stdio MCP 适配器（`zx-mcp/`）。由帧象（无锡）科技有限公司发布。

## v1.0.1

- [v1.0.1 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1) · [v1.0.1 PyPI](https://pypi.org/project/zx-codec/1.0.1/)

## v1.0.0

- [v1.0.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0) · [v1.0.0 PyPI](https://pypi.org/project/zx-codec/1.0.0/)

---

## Archived pre-1.0 engineering milestones · 历史工程记录（旧 Release 已归档）

> Note: Pre-1.0 GitHub Releases (`v0.7.0`, `v0.6.1`) have been archived. Historical Python references to `pyzx 0.5.0` refer to the legacy ZX-Codec wheel prior to renaming the distribution to `zx-codec` (import `zxcodec`), distinct from the quantum-computing `pyzx` package on PyPI.
>
> 说明：1.0 之前的旧 Release（`v0.7.0`、`v0.6.1`）已归档。历史记录中的 `pyzx 0.5.0` 指更名前的 ZX-Codec 早期 Python 预编译包，现行发布包统一为 `zx-codec`（导入名 `zxcodec`），与 PyPI 同名量子计算包无关。

### v0.7.0 (archived pre-1.0)

- **中文**：Windows 总安装包引入宿主识别、官方图标与资源管理器刷新。Photoshop ZXI 0.5.2 支持两级栅格组、23 种混合模式与 FP32 平面重开。达芬奇 ZXV1 0.5.4 新增帧内并行与顺序单遍写出。Blender ZXF 0.5.3 新增多通道并行写入。Viewer/Player 启用 D3D11/Direct2D。旧 `pyzx 0.5.0` 原型验证四物理核热页缓存 CPU 数组/张量读取（该期历史基线不直接等同于现行基准表）。
- **English**: Introduced Windows host auto-detection, icons, and Explorer refresh. Photoshop ZXI 0.5.2 added two-level raster groups, 23 blend modes, and FP32 reopen. Resolve ZXV1 0.5.4 added frame-parallel encoding. Blender ZXF 0.5.3 added parallel multi-channel writes. Viewer/Player moved to D3D11/Direct2D. The legacy `pyzx 0.5.0` prototype measured four-core warm-cache CPU array/tensor reads (archived baseline).

### v0.6.1 (archived pre-1.0)

- **中文**：建立单一 CMake 主干冷启动构建与 `docs/`、`reference/`、`samples/` 公开仓库结构，完成早期 `ZXIL v2 Compact` 两亿像素 4 核写入、`ZXF2` 4K 11 通道 4 核读写与 `ZX-RAW` 17 款相机 Bayer 无损对比基线。
- **English**: Established the unified CMake cold-build layout and public `docs/`, `reference/`, and `samples/` tree alongside initial `ZXIL v2 Compact`, `ZXF2`, and 17-camera `ZX-RAW` Bayer baselines.
