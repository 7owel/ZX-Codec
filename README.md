<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/brand/zx-mark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/brand/zx-mark-light.svg">
    <img src="assets/v10/brand/zx-mark-dark.svg" alt="ZX-Codec official mark" width="76" height="76">
  </picture>
</p>

<h1 align="center">ZX-Codec</h1>

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a> ·
  <a href="docs/specs/">Format Specs</a> ·
  <a href="https://github.com/7owel/ZX-Codec/releases/latest">Releases</a> ·
  <a href="docs/benchmarks.md">Full Benchmarks</a> ·
  <a href="docs/licensing-and-exit.md">License &amp; Offline Export</a>
</p>

<p align="center" class="zx-badges-row">
  <a href="https://github.com/7owel/ZX-Codec/releases/latest"><img src="https://img.shields.io/github/v/release/7owel/ZX-Codec?style=flat&logo=github&logoColor=white&label=Release&labelColor=182032&color=2563EB" alt="Latest Release" height="20"></a>
  <a href="https://pypi.org/project/zx-codec/"><img src="https://img.shields.io/pypi/v/zx-codec?style=flat&logo=pypi&logoColor=white&label=PyPI&labelColor=182032&color=3B82F6&cacheSeconds=3600" alt="PyPI zx-codec" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/verify-wheels.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/verify-wheels.yml?style=flat&logo=githubactions&logoColor=white&label=Wheels&labelColor=182032&color=059669" alt="Wheels CI" height="20"></a>
  <a href="https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-rref.yml"><img src="https://img.shields.io/github/actions/workflow/status/7owel/ZX-Codec/fuzz-rref.yml?style=flat&logo=githubactions&logoColor=white&label=Fuzzing&labelColor=182032&color=059669" alt="Scheduled Fuzzing" height="20"></a>
  <a href="docs/licensing-and-exit.md"><img src="https://img.shields.io/badge/Specs%20%26%20C99-Apache--2.0-6366F1?style=flat&logo=apache&logoColor=white&labelColor=182032" alt="Specs and C99 Apache-2.0" height="20"></a>
</p>

> **License boundary:** Format specifications, test vectors, the C99 reference decoder (`reference/zxi_c99`), and ecosystem adapters (`ComfyUI-ZX-Codec`, `zx-mcp`, `samples/benchmark_quick.py`) are open-source under **Apache-2.0**, while the prebuilt Windows desktop suite, 7 first-party host plug-ins, standalone offline exporters, and multi-core SIMD Python wheels are distributed as closed-source **Freeware** (see [License & Offline Export](docs/licensing-and-exit.md)).

**Offline lossless codec family and desktop suite for high-bit-depth imaging, straight-alpha video, and 3D volumes.**

ZX-Codec delivers fully local, bit-exact lossless formats for high-resolution stills, 16-bit multi-layer artwork, camera RAW, standard and 16-bit straight-alpha video, 32-bit float HDR, and industrial/medical 3D scans. Every channel round-trips identically (including hidden RGB beneath fully transparent pixels), backed by a Windows desktop suite, 7 first-party creative plug-ins, a Python SDK, and a zero-install 6-format standalone offline exporter for Windows and Linux.

- **84.7 ms** 16K 32-bit float HDRI decode — **2.83×** faster than OpenEXR PIZ and 5.8% smaller
- **334.2 ms** 4K 16-bit straight-alpha video decode — **6.13×** faster than FFV1 while preserving zero-alpha RGB bits
- **Single-file 3D volumetric slicing**: packing a 3.01 GB industrial CT into one 1.91 GB `.z3` gives a PCIe 5.0 coronal slice cold read in **29.3 ms P50** (**26.4×** faster than traversing 1,152 separate TIFF files via 3D-tiled partial-axis layout, and **4.4×–4.7×** faster than same-mode 3D-tiled Zarr 3) at **28.95 MiB** peak streaming encode RAM, and the same 3D-tiled format supports fast slicing on clinical volumes without full-volume decompression
- **0 crashes** across **24.08 billion** public C99 reference fuzz runs ([exact-source breakdown](docs/c99-fuzz-summary.md): 516.8M deep decode + 23.56B header probes) and **36.71 million** proprietary SIMD fuzz runs

Download the latest Windows installer from [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest), or paste the prompt below into your AI Agent tool (Antigravity, Claude Code, Codex, etc.) to download, verify, and configure automatically:

```text
Analyze https://github.com/7owel/ZX-Codec and help me install and configure latest ZX-Codec.
```

---

## Desktop Suite & 7 First-Party Creative Plug-ins

Once installed, ZX files behave like native media across Windows. Explorer renders thumbnails and bit-depth metadata directly, context menus open the viewer or player, and QuickLook previews files on spacebar. The viewer inspects 1:1 pixels, toggles 16-bit Display P3 layers, inspects 10-channel float32 HDR, adjusts 47MP RAW exposure (with one-click byte-exact DNG recovery on uncompressed source DNGs such as the bundled Leica SL2 sample), and scrolls smoothly through 3D CT orthogonal slices.

<p align="center">
  <img src="assets/v10/demo1-desktop-all-formats-en.webp" alt="ZX-Codec desktop ecosystem showing high-res stills, 5-layer Display P3, float32 HDR, 47MP RAW, 16-bit alpha video, and 3D CT three-axis browsing" width="100%">
</p>

### Windows Installer Components & 7 First-Party Host Plug-ins

| Component | Supported Workflows & Formats | Platform |
| :--- | :--- | :---: |
| **Windows Thumbnails & Properties** | Native thumbnails and bit-depth metadata for `.zxi` / `.zxil` / `.zxf` / `.zxraw` / `.zxv1` | Windows x64 |
| **Context Menu & QuickLook** | One-click open in Viewer or Player (including `.mov`), instant spacebar preview | Windows x64 |
| **ZX-Codec Viewer** | Stills, multi-layer P3, float32 HDR, 47MP RAW (1-click byte-exact DNG export on uncompressed sources), 3D CT slices | Windows x64 |
| **ZX-Codec Player** | Standard and 16-bit straight-alpha video with checkerboard view and lossless `.mov` rewrap | Windows x64 |
| **Adobe Photoshop (2023+)** | Native read/write for `.zxi`, multi-layer `.zxil`, and float32 `.zxf` preserving 16-bit gamut | Windows x64 |
| **DaVinci Resolve (v18+)** | Import lossless rewrapped `.mov` and export ZXV1 16-bit straight-alpha masters | Windows x64 |
| **Premiere Pro / After Effects / Media Encoder** | 3 Adobe video hosts reading and writing `.zxv1` and `.mov` lossless alpha without image sequences | Windows x64 |
| **Blender (4.2–5.x)** | Imports Beauty pass while preserving remaining channels in the source `.zxf`, exports multi-channel float32 `.zxf` renders | Windows x64 |
| **Cinema 4D (2025+)** | Native `.zxi` and multi-channel float32 `.zxf` texture and render I/O | Windows x64 |

The installer auto-detects all 7 creative apps (Photoshop, DaVinci Resolve, Premiere Pro, After Effects, Media Encoder, Blender, Cinema 4D) plus QuickLook for single-pass setup. **Why lossless `.mov` rewrapping exists**: Premiere Pro and After Effects import `.zxv1` natively. DaVinci Resolve restricts custom video file extensions, so the ZX-Codec Player top toolbar offers one-click lossless rewrapping to `.mov` (no re-encoding, zero quality loss) for direct Resolve import.

**Standalone Developer & Community Ecosystem** (not bundled in the Windows desktop installer, installed separately as needed):

- **Python SDK (`zxcodec`)** — Supports **Windows x64 / Linux x86-64** with multi-core APIs for arrays, layers, float32 HDR, camera RAW, 3D volumes, and video
- **ComfyUI Nodes (`ComfyUI-ZX-Codec`)** — Standalone open-source custom nodes in the repository, copy into `ComfyUI/custom_nodes/` alongside the Python SDK for lossless image, layer, HDR, and video workflows with no external CLI binary required. Both `ZXSaveImage` (16-bit `.zxi`) and `ZXSaveResolveVideo` (default `straight_16_rgba` 16-bit `gbrap16le` `.zxv1` / `.mov`, plus 8-bit and 10-bit profiles) preserve RGB beneath `alpha == 0`. On RTX 5080, multi-core batched / single-container exports run **34.5×–56.0× faster** than writing per-file 16-bit PNG sequences (SeedVR2 `40.5×–56.0×`, Wan 2.1 Alpha `34.5×`, reflecting container layout and batch-write access-mode differences alongside codec speed, see [docs/benchmarks.md](docs/benchmarks.md)) without default WebP transparent-pixel RGB loss

<p align="center">
  <img src="assets/v10/demo2-installer-7hosts-en.webp" alt="ZX-Codec installer detecting 7 creative apps alongside desktop multi-format workflows" width="100%">
</p>

---

## Multi-Dataset Benchmarks

Measured in one uninterrupted single-pass idle-host benchmark on AMD Ryzen 9 9950X3D (Windows 11), reporting three-run medians. Full hardware specs, encode/decode trade-offs, background telemetry, and secondary presets are documented in [docs/benchmarks.md](docs/benchmarks.md).

**10-Second Local Verification (Zero Large Downloads):** Install `pip install zx-codec numpy` and run [`python samples/benchmark_quick.py`](samples/benchmark_quick.py) to measure byte sizes, encode/decode latencies, incompressible pure-noise anti-expansion, `alpha == 0` hidden RGB integrity, and optional `--c99-bin` cross-implementation decode parity directly on your own machine.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/pareto-hdr-master-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/pareto-hdr-master-en-light.svg">
    <img src="assets/v10/pareto-hdr-master-en-dark.svg" alt="16K float32 HDRI focused high-compression Pareto chart and multi-dataset summary" width="100%">
  </picture>
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/pareto-video-clinical-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/pareto-video-clinical-en-light.svg">
    <img src="assets/v10/pareto-video-clinical-en-dark.svg" alt="4K 16-bit alpha video and 4-volume clinical 3D CT/MRI mathematical-lossless Pareto charts" width="100%">
  </picture>
</p>

| Workload | Raw (MB) | ZX-Codec Lossless | Key Baseline | Key Delta |
| :--- | ---: | :--- | :--- | :--- |
| **16K Float32 HDRI** | 1,610.6 | ZXF Compact<br>**288.4 MB**<br>Decode **84.7ms** | OpenEXR PIZ<br>306.2 MB<br>Decode 239.7ms | 5.8% smaller<br>**2.83×** faster decode |
| **8K Float32 HDRI** | 402.7 | ZXF Compact<br>**66.8 MB**<br>Decode **22.9ms** | OpenEXR PIZ<br>69.8 MB<br>Decode 55.9ms | 4.3% smaller<br>**2.44×** faster decode |
| **4K 16-Bit Alpha Video**<br>(30f) | 1,990.7 | ZXV1 Native<br>**261.7 MB**<br>Decode **334.2ms** | FFV1 v3 MKV<br>228.6 MB<br>Decode 2,049.6ms | **6.13×** decode, 3.31× encode<br>(FFV1 is 12.7% smaller) |
| **5-Layer 4K Display P3**<br>(16-bit) | 331.8 | ZXIL Compact<br>**21.1 MB**<br>Decode **44.3ms** | 5× PNG16<br>32.6 MB<br>Decode 385.8ms | 35% smaller<br>**8.7×** faster decode vs PNG16 |
| **19 Multi-Brand Camera DNGs** | 832.3 | ZXRAW Compact<br>**474.0 MB**<br>Encode **10.0s** | libjxl e7 (4-plane)<br>477.6 MB<br>Encode 33.8s | **43.0%** smaller vs DNG<br>Smaller & **3.37×** faster vs JXL e7 |
| **3,693 Clinical Slices**<br>16-bit (4 volumes) | 2,149.2 | ZXV3D B48 (48³ 3D tiles)<br>**520.4 MB**<br>Decode **557.5ms** | Zarr3: 637.6MB (1,032ms)<br>JPEG-LS: 493.0MB (1,061.8ms) | -18.4% vs Zarr, -27.5% vs NIfTI<br>Decode **1.90×** vs JPEG-LS, **10.89×** vs JPEG 2000 (NIfTI 4,542ms) |
| **10K 8-Bit Nebula Still** | 173.7 | ZXI Fast<br>**50.0 MB**<br>Decode **32.8ms** | TIFF Zstd: 113.3MB (65.1ms)<br>libjxl e7: 41.3MB (343.5ms) | Matches raw TIFF (32.4ms)<br>**2.0×** faster vs TIFF Zstd |

*Note: Desktop host is AMD Ryzen 9 9950X3D (16C/32T), 32 GB RAM, Windows 11 (1.3%–2.0% background CPU), and video rows compare strictly mathematical bit-exact lossless codecs. Full encode and decode times for every preset (such as ZXF Compact's slower encode vs ZXF Fast's faster encode against OpenEXR PIZ, and single layered ZXIL vs 5 separate PNG16 files) are listed side by side in [docs/benchmarks.md](docs/benchmarks.md). On the 19 multi-brand camera DNG suite (original captures plus public Canon, Leica, Hasselblad, Pentax, Ricoh, Sigma, and BMPCC DNGs): default compression mode (`ZXRAW Compact` / `Fast`) re-encodes sensor planes for **19/19 bit-exact raw sensor pixels** (Fast Python `read_raw` 5,175 MiB/s) and restores byte-exact original containers on the **5/19 uncompressed source DNGs** while stripping embedded previews on the 14/19 pre-compressed source DNGs. Separately, `ExactNoExpand` archival mode (`--compact --preserve-exact-container --no-expand` in the offline benchmark CLI) achieves **19/19 full-file original DNG SHA-256 parity by retaining the 14/19 pre-compressed source container bytes verbatim (`originalRetained=true`, not via re-encoded byte-exact compression)**, and standalone `zxraw.exe` is not currently included in the 7 public base release assets.*

---

## Cloud A100 GPU DataLoader Benchmarks (Real 10K Nebula + 4K 10-Bit Animation Clip)

High-resolution vision and video training can lose storage efficiency or stall cloud GPUs on CPU decompression. On an independent Linux NVIDIA A100-SXM4-40GB (12 vCPU) cloud node using our prebuilt Linux x86-64 `.whl` (compatible with Ubuntu 20.04+ and mainstream distributions), we ran **PyTorch `ConvNeXt-Large` (BF16 + TF32) DataLoader benchmarks** on a real 10K Webb Carina Nebula image (against 8-worker native directory `Zarr 3.4.2 LocalStore`) and a real 4K 10-bit 4:2:2 animation clip (*Cave Lion*, CC BY 4.0) covering both All-Intra (`keyint=1`) and standard GOP (`keyint=24`) random seeks:

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/gpu-training-dual-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/gpu-training-dual-en-light.svg">
    <img src="assets/v10/gpu-training-dual-en-dark.svg" alt="NVIDIA A100 cloud GPU DataLoader benchmarks on real 10K Carina Nebula crops and real 4K 10-bit 4:2:2 animation clip (Cave Lion) All-Intra and GOP random seek" width="100%">
  </picture>
</p>

| Workload | Backend | Size / Files | Throughput | GPU (Mean/Med) | Outcome |
| :--- | :--- | ---: | ---: | ---: | :--- |
| **10K Nebula**<br>A100 · 512 crops | **ZXIL v2.0.1**<br>Compact · `tile=512` · 8T | **62.49 MB**<br>**1 file** (2.78×) | CPU **881.82/s**<br>E2E **126.65/s** | **100.0% / 100.0%**<br>**99.0%** ceiling | **-30.8%** / **2.49×** CPU vs Zstd3<br>**-56.2%** / **2.34×** CPU vs LZ4 |
| **10K Nebula**<br>A100 · 512 crops | Zarr LocalStore<br>Blosc-Zstd3 (8w) | 90.30 MB<br>241 files (1.92×) | CPU 353.45/s<br>E2E 125.02/s | 98.1% / 100.0%<br>97.7% ceiling | Saturates 1× A100 warm<br>512/512 `diff=0` |
| **10K Nebula**<br>A100 · 512 crops | Zarr LocalStore<br>Blosc-LZ4 (8w) | 142.78 MB<br>241 files (1.22×) | CPU 377.40/s<br>E2E 125.22/s | 97.13% / 100.0%<br>97.9% ceiling | 2.28× size (241 files)<br>512/512 `diff=0` |
| **4K All-Intra**<br>A100 · 192 frames | **ZXV1 v2**<br>All-Intra (8w) | **230.50 MB**<br>enc **0.469s** | **95.49 fps**<br>**2.01s** wall | **91.6% / 95.0%**<br>**88.5%** ceiling | 24/24 all-intra · `diff=0`<br>289.7 W · 97.0% peak |
| **4K All-Intra**<br>A100 · 192 frames | PyAV HEVC Lossless<br>`keyint=1` · 16T | 232.36 MB<br>enc 34.24s | 3.96 fps<br>48.46s wall | 5.17% / 0.0%<br>3.7% ceiling | **ZXV1 24.11×** · **73.0×** enc<br>Smaller · `diff=0.0` |
| **4K All-Intra**<br>A100 · 192 frames | PyAV HEVC Lossy<br>`crf=18` · `keyint=1` | 21.25 MB<br>enc 23.91s | 15.54 fps<br>12.35s wall | 17.79% / 17.0%<br>14.4% ceiling | **ZXV1 lossless 6.14×**<br>`diff=92` · 42.76dB |
| **4K GOP Ref**<br>Same-source GOP | PyAV HEVC Lossy<br>`crf=18` · `keyint=24` | 13.99 MB<br>enc 11.06s | 2.51 fps<br>76.39s wall | 3.39% / 0.0%<br>2.3% ceiling | **ZXV1 lossless 38.5×**<br>`diff=144` · 42.83dB |
| **4K GOP Ref**<br>Same-source GOP | PyAV HEVC Lossless<br>`keyint=24` · 16T | 224.06 MB<br>enc 18.63s | 0.51 fps<br>374.69s wall | 0.61% / 0.0%<br>0.5% ceiling | **ZXV1 188.7×** (wall ratio)<br>Bit-exact `diff=0` |

*Note: A100-40GB (12 vCPU), PyTorch `2.14.1+cu130` (`ConvNeXt-Large` BF16+TF32), lossless `diff=0`. The 10K Nebula rows were measured on a Linux wheel bitstream-identical to the sealed `v2.0.1` release: the `+54.1%` gain over `v2.0.0` is pure CPU crop-decode throughput rather than end-to-end training speedup, as warm cache saturates 1× A100 at `97.7%–99.2%` of the `127.96` ceiling (same-run `ZXIL v2.0.1 Fast` measures `63.06 MB`, encode `0.268 s`, pure CPU `1,215.56/s`, 3-run P50 `1,282.57/s` / `3.44×` vs Zstd3, E2E `126.92/s` / `99.2%`). A100 NVDEC lacks 4:2:2 10-bit/lossless HEVC (CPU decode). Primary apples-to-apples comparisons are the All-Intra (`keyint=1`) rows (`230.50 MB` vs `232.36 MB`, encode `0.469 s` vs `34.24 s`, decode `2.01 s` vs `48.46 s` = `24.11×` vs lossless all-intra HEVC and `6.14×` vs lossy `crf=18` all-intra). The two `keyint=24` GOP reference rows (`38.5×` and `188.7×`, computed against the same-source GOP batch ZXV1 baseline of `96.68 fps / 1.986 s`, `1.2%` cross-run variance) reflect **All-Intra direct frame indexing vs inter-frame GOP dependency CPU decode (container and access-mode difference)** rather than pure compression-algorithm speedup. See [docs/benchmarks.md](docs/benchmarks.md#gpu-data-loading).*

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/multi-backend-ecosystem-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/multi-backend-ecosystem-en-light.svg">
    <img src="assets/v10/multi-backend-ecosystem-en-dark.svg" alt="ZX-Codec CPU-side multi-core zero-VRAM decoding architecture feeding PyTorch training across CUDA, ROCm, XPU, MPS, and NPU backends" width="100%">
  </picture>
</p>

**Decoupled CPU-Side Decoding Across Accelerators:** ZX-Codec decodes entirely on multi-core CPUs with zero VRAM footprint and no NVDEC hardware lock-in, with real-hardware verification completed on NVIDIA CUDA, AMD Radeon (Windows), and x86-64 CPUs. The Python SDK ships unit-tested PyTorch device adapter interfaces for ROCm, Intel XPU, Apple MPS, Ascend, Hygon, Moore Threads, Cambricon, and Enflame — hardware and AI compute teams interested in joint on-device validation are welcome to contact [business@zxcodec.com](mailto:business@zxcodec.com).

---

## Cold-Disk Storage Scaling & Single-File Millisecond 3D CT Slicing

Real production assets sit cold on NVMe scratch drives or spinning archive disks. Writing fresh unbuffered files with `FILE_FLAG_NO_BUFFERING` before every trial guarantees cold OS page-cache starts across all four physical drives (PCIe 5.0 / 4.0 / 3.0 NVMe and 7200 RPM SATA HDD):

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/storage-4tier-cold-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/storage-4tier-cold-en-light.svg">
    <img src="assets/v10/storage-4tier-cold-en-dark.svg" alt="Cold-disk read plus decode times and file sizes across PCIe 5.0, PCIe 4.0, PCIe 3.0 NVMe, and 7200 RPM HDD" width="100%">
  </picture>
</p>

- **Slower storage amplifies compression wins**: Cutting a 10K still from 173.7 MB to 50.0 MB (-71%) widens ZX's cold-read lead over uncompressed TIFF from **1.64×** on PCIe 5.0 NVMe to **3.83×** on a 7200 RPM HDD (0.47 s vs 1.81 s). Cold 16K float32 HDRI opens in **107.9 ms** on PCIe 5.0 (**33.8×** faster than EXR NONE).
- **Consistent NVMe lead on 4K alpha video**: Across all three NVMe tiers, ZXV1 cold decode stays at **251–264 ms** (**6.39×–6.64×** faster than FFV1 v3), measured with a streaming frame-by-frame reader (`232.3 ms` warm on the same reader, distinct from the full-frame buffered decode of `335.5 ms` MOV / `334.2 ms` Native above). On the 110.9 MiB/s HDD, ZX beats uncompressed NUT by **5.96×** (2.77 s vs 16.53 s), while the smaller FFV1 file finishes in 2.55 s.
- **Direct 3D orthogonal slicing on `.z3` volumes**: Packing 1,152 lithium-battery CT TIFFs (3.01 GB) into one **1.91 GB** (-36%) 3D-tiled `.z3` file reads individual orthogonal slices directly without full-volume decompression — cutting PCIe 5.0 coronal slice cold read P50 from 773.8 ms to **29.3 ms** (**26.4×** faster than traversing 1,152 separate TIFF files, reflecting single-file 3D-tiled container layout and partial-axis access mode rather than raw codec math, while Z-contiguous XY slices still favor raw TIFF at `1.9 ms` vs `7.7 ms`). Against same-mode 3D-tiled Zarr 3, `.z3` runs **4.4×–4.7×** faster on coronal slices and hits **591.8 patches/s** on `96³` 3D training crops (**4.04×** vs Zarr3 LZ4, **3.47×** vs Zstd), while beating raw TIFF stacks on full-volume cold reads across all four drives (**16.00 s** vs 45.43 s on HDD, **2.84×**). The 4-volume 3,693-slice clinical suite (2,149.2 MB raw → 520.4 MB in `.z3`) uses the same single-file 3D-tiled layout rather than NIfTI's 4,542 ms full-volume unpack (container access-mode difference, general-purpose bit-exact storage engine only, not a certified clinical medical device).

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/ct-3d-cutaway-en-dark.webp">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/ct-3d-cutaway-en-light.webp">
    <img src="assets/v10/ct-3d-cutaway-en-dark.webp" alt="Industrial lithium battery 3D CT single-file tiled cutaway and three-way cold 3-axis slicing comparison" width="100%">
  </picture>
</p>

| Format (PCIe 5.0 Cold) | Files | Size | XY Axial | XZ Coronal | YZ Sagittal | `96³×16` ROI |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Single-file ZX `.z3`**<br>ZXV3D B48 | **1** | **1.91 GB** | **7.7 ms** | **29.3 ms**<br>**26.4×** vs TIFF | **79.3 ms**<br>**14.7×** vs TIFF | **27.0 ms**<br>**591.8 p/s** |
| Zarr 3 Zstd<br>`32×128×128` | 2,917 | 2.05 GB | 34.1 ms | 128.4 ms<br>4.4× slower | 140.8 ms<br>1.8× slower | 93.7 ms<br>170.7 p/s |
| Zarr 3 LZ4<br>`32×128×128` | 2,917 | 2.54 GB | 46.5 ms | 137.9 ms<br>4.7× slower | 156.8 ms<br>2.0× slower | 109.2 ms<br>146.5 p/s |
| Original TIFF Stack<br>Uncompressed | 1,152 | 3.01 GB | 1.9 ms<br>Z-contig | 773.8 ms<br>26.4× slower | 1,162.1 ms<br>14.7× slower | 1,139.8 ms<br>14.0 p/s |

---

## Stability / Low Memory / High-Load Tests

A production codec must stay safe on malformed bitstreams, tight RAM budgets, and saturated CPUs. Public reference fuzzing and proprietary SIMD fuzzing are reported separately with zero crashes across every campaign:

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/v10/fuzz-stability-overview-en-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/v10/fuzz-stability-overview-en-light.svg">
    <img src="assets/v10/fuzz-stability-overview-en-dark.svg" alt="ZX-Codec two-section overview: crash safety fuzzing and low-memory heavy-load stability" width="100%">
  </picture>
</p>

| Verification Area | Scope & Stress Conditions | Measured Result | Crashes / Faults |
| :--- | :--- | :--- | :---: |
| **Public C99 Reference Fuzzing** | [`reference/zxi_c99`](reference/zxi_c99) (Apache-2.0, `zx_zxi_ref.c` SHA-256 `4e3f9a74...`, [`fuzz_repro_kit/`](fuzz_repro_kit/)), Win MSVC ASan + WSL2 Clang ASan/UBSan/LSan | **24.08 billion** total executions (**516.8 million** full/ROI/Zstd decode + 23.56 billion header/framing probes) | **0 crashes** |
| **Proprietary 5-Engine SIMD Fuzzing** | ZXI / ZXIL, ZXF, ZXV3D, ZXRAW, ZXV1 under Clang 18 ASan + UBSan + LSan | **36.71 million** fuzz executions + **3,120 / 3,120** malformed corpus replay | **0 crashes** |
| **3.01 GB Volume Streaming RAM Cap** | 10 GiB applied RAM pressure (26.67 GiB host peak) + 873.4 MiB/s disk load + 12 CPU workers (62.4% host CPU P50) | 3.01 GB CT streaming encode peaks at **28.95 MiB** working set (~1% of volume size), 47MP RAW P99 143.3ms | **0 OOM** |
| **88% CPU Contention Resilience** | 22 background CPU workers sustaining 88.0% host CPU P50 | 3.01 GB CT 96³ reads retain **78.4%** throughput (697.9 patches/s vs Zarr 47.4%–50.0%) | **0 faults** |
| **Heavy-Load Desktop UI Responsiveness** | 16 background CPU workers during two clips × 60.2 s of 20 Hz hover preview and rapid timeline scrubbing, measuring 1,446 `WM_NULL` UI message-pump main-thread probes per clip | **0 / 1,446** `WM_NULL` UI responses exceeded 33.33 ms per clip, ZXViewer 3D 60-slice scroll P99 **1.13 ms** | **0 UI stalls / 0 response timeouts** |

See the [Public C99 Reference Fuzzing Summary](docs/c99-fuzz-summary.md) for the exact-source 24.08B breakdown (516.8M deep decode + 23.56B header probes), all 6 published harnesses, 892-file minimized corpus distribution, and independent 24-hour stress reproduction commands, alongside the [Public Fuzzing Reproduction Kit](fuzz_repro_kit/README.md), GitHub Actions [Cross-Platform CI](https://github.com/7owel/ZX-Codec/actions/workflows/ci-cross-platform.yml), and [Scheduled Linux Fuzzing](https://github.com/7owel/ZX-Codec/actions/workflows/fuzz-rref.yml).

---

## Python SDK Quickstart

Prebuilt wheels cover **Windows x64** and **Linux x86-64 (compatible with Ubuntu 20.04+ and mainstream distributions)**. Install directly from PyPI via `pip install zx-codec`, or install offline using the matching `.whl` from [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest):

```bash
# Install directly from PyPI
pip install zx-codec

# Or install locally from a downloaded GitHub Releases .whl
pip install ./zx_codec-<version>-py3-none-win_amd64.whl
```

Some imaging pipelines clear RGB values beneath fully transparent pixels (`alpha == 0`) on export, causing compositing fringes or lost model features. `zxcodec` preserves every 16-bit channel bit for bit and provides multi-core readers for layers, float32 HDR, camera RAW, and 3D volumes:

```python
import numpy as np
import zxcodec as zx

# 16-bit RGBA with non-zero RGB stored beneath fully transparent pixels (alpha == 0)
pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
zx.write_zxi("straight_alpha_check.zxi", pixels, alpha="straight")

# Verify bit-exact round-trip across every channel
restored = zx.read("straight_alpha_check.zxi")
np.testing.assert_array_equal(restored, pixels, strict=True)
```

For an automated 10-second local benchmark covering byte sizes, encode/decode speed, pure-noise anti-expansion, `alpha == 0` RGB integrity, and optional `--c99-bin` cross-implementation decode parity with zero large downloads, run `python samples/benchmark_quick.py` (see [`samples/benchmark_quick.py`](samples/benchmark_quick.py)).

*Developer note: The repository also includes a standalone read-only `zx-mcp` script for developers connecting local MCP clients to explicit media folders.*

---

## Perpetual Free Offline Exporter & Sample Library

### Perpetual Free Offline Exporter (Zero Format Lock-In)

Long-term archives should never depend on an installed suite, internet connectivity, or license checks. [Releases](https://github.com/7owel/ZX-Codec/releases/latest) ships portable single-binary offline exporters for both **Windows x64** (`ZX-Codec-Exporter-*-win-x64.zip`, **2.28 MiB**) and **Linux x86-64** (`ZX-Codec-Exporter-*-linux-x86_64.tar.gz`, **2.29 MiB**): **permanently free, no main suite installation, no network access, and no license activation required**. Featuring both a native trilingual dark GUI (English / 简体 / 繁體) and headless `--cli` batch mode, it exports all 6 ZX formats (`.zxi`, `.zxil`, `.zxf`, `.zxraw`, `.zxv1`, `.z3`) locally back to standard PNG, TIFF, OpenEXR, Adobe DNG, lossless MOV, or frame/slice stacks with SHA-256 verification manifests (see [Licensing & Offline Export](docs/licensing-and-exit.md)).

<p align="center">
  <img src="assets/v10/demo3-offline-export-dragdrop-en.webp" alt="Zero-install Windows and Linux trilingual standalone offline exporter batch-recovering all 6 ZX formats to standard industry files locally" width="100%">
</p>

### 7 Bundled Experience Samples

The Windows installer bundles 7 high-resolution samples covering all 6 extensions (the installer writes English or Chinese sample filenames matching the chosen UI language) for immediate exploration:

| Sample & Filename | Reference (MB) | ZX (MB) | Highlights |
| :--- | ---: | ---: | :--- |
| **Spiral Glass Dome (4K Architecture)**<br>`01_Spiral_Glass_Dome_4K.zxi` | 33.18<br>(RGB8) | 11.70 | 2880 × 3840 · 8-bit sRGB architectural photograph |
| **Five-Layer Display P3 Design (1080p)**<br>`02_Five_Layers_P3_1080p.zxil` | 99.53<br>(RGBA16×6) | 18.84 | 5-layer 16-bit Display P3 design + composite preview |
| **The Lone Monk Multi-Channel HDR (1080p)**<br>`03_Lone_Monk_HDR_1080p.zxf` | 82.94<br>(FP32×10) | 40.65 | 10 float32 AOV channels (Combined, Glossy Direct, Normal, Depth) |
| **Leica SL2 47MP Camera RAW**<br>`04_Leica_SL2_47MP.zxraw` | 88.96<br>(DNG) | 52.09 | 8424 × 5632 · 14-bit uncompressed Bayer DNG source + 1-click byte-exact DNG recovery |
| **Cave Lion Animated Short (1080p)**<br>`05_Cave_Lion_1080p.zxv1` | 74.94<br>(YUV+PCM) | 34.18 | 1080p24 · 24 frames · 8-bit 4:2:0 + 24-bit lossless PCM audio |
| **Liquid Glass Straight Alpha (1080p)**<br>`06_Liquid_Glass_Alpha_1080p.zxv1` | 497.95<br>(RGBA16+PCM) | 62.73 | 1080p30 · 30 frames · 16-bit straight alpha + PCM audio |
| **Industrial Battery 3D CT Volume**<br>`07_Industrial_Battery_CT.z3` | 26.62<br>(UInt16) | 19.86 | 152 × 152 × 576 · 16-bit 3D CT three-axis preview volume |

### 4K Pro Master Sample Pack (1.43 GB, Optional Download)

To help photographers, post-production artists, 3D teams, and researchers benchmark real full-resolution compression and decode speed directly, we ship `ZX-Codec-4K-Pro-Samples.zip` (1.43 GB / 1.33 GiB) separately on [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) with 8 high-resolution masters spanning 10K Nebula, 120MP satellite, 5-layer P3, 14-channel HDR, 47MP RAW, 4K 10-bit animation clip, 16-bit straight-alpha video (`07_Liquid_Glass_Alpha_1080p30.mov`), and chest CT:

| Sample Filename | Size (MiB) | Description & Format |
| :--- | ---: | :--- |
| `01_Carina_10K.zxi` | 46.52 | 10K Carina Nebula high-res still (8-bit RGB, NASA/ESA/CSA/STScI CC BY 4.0) |
| `02_Tokyo_Bay_120MP.zxi` | 178.14 | 120MP Tokyo Bay Sentinel-2 satellite imagery (8-bit RGB) |
| `03_Carina_5_Layers_P3.zxil` | 76.33 | 5-layer 16-bit Display P3 high-resolution layered master |
| `04_The_Lone_Monk_14ch.zxf` | 149.93 | *The Lone Monk* 14-channel FP16/FP32 ray-traced HDR (Blender CC BY 4.0) |
| `05_Leica_SL2_47MP.zxraw` | 49.68 | 47MP 14-bit uncompressed camera RAW source with byte-exact sanitized DNG recovery |
| `06_Cave_Lion_4K_24fps.zxv1` | 676.37 | 4K 10-bit 4:2:2 animation clip (*Cave Lion*, 24 fps × 72 frames + 48 kHz stereo PCM) |
| `07_Liquid_Glass_Alpha_1080p30.mov` | 119.96 | 1080p30 60-frame 16-bit straight-alpha master (ZXV1 lossless `.mov` + 24-bit PCM) |
| `08_Chest_CT.z3` | 66.83 | 389-slice 16-bit de-identified chest CT volume (NIH/NCI IDC CC BY 4.0, technical demo only) |

**Standalone Full-Resolution Industrial CT Volume (Optional Download)**: To inspect the full-scale 3D industrial CT dataset directly, download `ZX-Codec-Battery-CT-Full.z3` (**1.78 GiB / 1.91 GB**, full `1,152 × 1,142 × 1,142` 16-bit voxel resolution, Zenodo `17010124` CC BY 4.0, below GitHub's 2 GiB single-asset limit) separately from [GitHub Releases](https://github.com/7owel/ZX-Codec/releases/latest) and double-click in the built-in viewer for ~0.4 s open and millisecond 3-axis orthogonal slicing.

---

## Roadmap

- **Native macOS Desktop & Plug-in Suite**: Native viewer, player, and major creative host plug-ins for macOS
- **Linux Desktop & CLI Tooling**: Expanded Linux desktop viewer, batch CLI workflows, and ARM64 prebuilt binaries
- **Standalone OpenImageIO (OIIO) Reader Plug-in**: Drop-in multi-channel float32 and high-bit-depth pipeline support
- **Multimodal AI Data Loaders**: Zero-copy PyTorch loaders for high-res stills, 3D volumes, and multi-view video
- **Next-Generation Coding Research**: Ongoing research into higher-efficiency intra-frame, inter-frame, and visually-lossless coding

---

## Related Projects & References

The open-source libraries, format standards, creative host applications, and public datasets below are referenced in our benchmarks, integrations, or sample builds:

**Codecs & Format Standards**

- [OpenEXR](https://openexr.com/) — Academy Software Foundation high-dynamic-range multi-channel imaging standard
- [OpenJPH](https://github.com/aous72/OpenJPH) — Open-source High-Throughput JPEG 2000 (HTJ2K) implementation
- [JPEG XL (`libjxl`)](https://github.com/libjxl/libjxl) — Reference implementation of the JPEG XL image codec
- [FFmpeg / FFV1](https://ffmpeg.org/) — Open-source multimedia framework and FFV1 lossless video codec
- [Zarr](https://zarr.dev/) — Chunked, compressed N-dimensional array storage specification and ecosystem
- [Blosc2](https://www.blosc.org/) — High-performance meta-compressor (used with [Zstandard](https://github.com/facebook/zstd) and [LZ4](https://github.com/lz4/lz4))
- [CharLS (JPEG-LS)](https://github.com/team-charls/charls) — Reference JPEG-LS lossless and near-lossless image codec
- [OpenJPEG (JPEG 2000)](https://www.openjpeg.org/) — Open-source JPEG 2000 codec library
- [LibTIFF](https://libtiff.gitlab.io/libtiff/) — Reference TIFF image library
- [libpng](https://github.com/pnggroup/libpng) — Official PNG lossless image reference library
- [WebP (`libwebp`)](https://developers.google.com/speed/webp) — Image and animation codec library
- [Adobe DNG](https://helpx.adobe.com/camera-raw/digital-negative.html) — Open archival specification for camera raw files
- [NIfTI](https://nifti.nimh.nih.gov/) — Open neuroimaging and volumetric medical imaging format
- [OpenImageIO (OIIO)](https://github.com/AcademySoftwareFoundation/OpenImageIO) — Standard VFX and post-production image I/O library

**AI, Scientific & Desktop Ecosystem**

- [PyTorch](https://pytorch.org/) — Open-source deep learning and tensor framework
- [NumPy](https://numpy.org/) — Fundamental N-dimensional array library for Python
- [PyAV](https://pyav.basswood-io.com/) — Pythonic bindings for FFmpeg
- [napari](https://napari.org/) — Multi-dimensional scientific image viewer for Python
- [ComfyUI](https://github.com/comfyanonymous/ComfyUI) — Node-based visual workflow engine for generative media
- [QuickLook](https://github.com/QL-Win/QuickLook) — Instant spacebar file preview for Windows
- [Model Context Protocol (MCP)](https://modelcontextprotocol.io/) — Open local context protocol for AI Agents

**Supported Creative Host Applications**

- [Adobe Photoshop](https://www.adobe.com/products/photoshop.html) · [Adobe Premiere Pro](https://www.adobe.com/products/premiere.html) · [Adobe After Effects](https://www.adobe.com/products/aftereffects.html) · [Adobe Media Encoder](https://www.adobe.com/products/media-encoder.html)
- [DaVinci Resolve](https://www.blackmagicdesign.com/products/davinciresolve) · [Blender](https://www.blender.org/) · [Cinema 4D](https://www.maxon.net/en/cinema-4d)

**Public Sample & Benchmark Datasets**

- [NASA / ESA Webb (`weic2205a`)](https://esawebb.org/images/weic2205a/) — Carina Nebula 10K and 4K high-resolution imagery (CC BY 4.0)
- [Poly Haven](https://polyhaven.com/) — 16K `autoshop_01` and 8K `studio_small_09` float32 HDRI masters (CC0 1.0)
- [Blender Demo Files & Open Movies](https://www.blender.org/download/demo-files/) — *The Lone Monk* multi-channel HDR and *Cave Lion* 4K 10-bit animation clip (CC BY 4.0)
- [Copernicus Sentinel-2](https://dataspace.copernicus.eu/) — 120MP Tokyo Bay satellite imagery
- [raw.pixls.us](https://raw.pixls.us/) — Leica SL2 47MP and multi-brand public camera DNG archive (CC0 1.0)
- [The Cancer Imaging Archive (TCIA)](https://www.cancerimagingarchive.net/) & [NIH/NCI IDC](https://portal.imaging.datacommons.cancer.gov/) — De-identified public clinical CT / MRI volumes (CC BY 4.0)
- [Battery Imaging Library / Zenodo](https://doi.org/10.5281/zenodo.17010124) — `Li_Fe_S2` industrial lithium-battery 3D CT volume (CC BY 4.0)

---

*Full preset summary tables, four-tier cold-disk matrix, test rig specs, release SHA-256 checksums, and sample attributions:*  
[Format Specs](docs/specs/) · [Benchmarks & Methodology](docs/benchmarks.md) · [GitHub Releases (with SHA-256 Checksums)](https://github.com/7owel/ZX-Codec/releases/latest) · [Licensing & Offline Export](docs/licensing-and-exit.md) · [Sample Credits](CREDITS.md) · Commercial Licensing & OEM: [business@zxcodec.com](mailto:business@zxcodec.com)
