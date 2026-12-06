# ZX-Codec v1.0.1 Full Benchmarks

[Back to Home](../README.md) · [Technical Report](TECHNICAL_REPORT.md) · [简体中文](BENCHMARKS.zh-CN.md)

## Creator tools and host verification

Adobe Photoshop 2026 (27.4.0 with installed ZXI.8bi 1.0.0 host build; native host plug-in binary unchanged in 1.0.1) measured three sample groups across three rounds per method, timing synchronous in-host calls only and verifying pixels and ICC profiles outside timed intervals. On the 201.3 MP sunset photo (12288 × 16384, RGB8, Display P3, 632 B ICC), median save / reopen times were 929 / 656 ms for ZXI Fast (101,551,823 B), 1,013 / 661 ms for ZXI Compact (101,530,322 B), 13,782 / 1,622 ms for built-in PNG-6 (179,442,413 B), and 41,063 / 1,375 ms for built-in TIFF ZIP (190,122,064 B). On the 5-layer 16-bit P3 composition (840 × 1080), ZXIL Fast / Compact / High wrote 728,735 / 532,506 / 513,504 B (save 626 / 645 / 652 ms) vs 5,700,796 / 5,700,920 B for PSD / PSB (save 95 / 95 ms). On the 8K 7-layer 16-bit P3 poster (5461 × 8192), ZXIL Fast / Compact / High wrote 260,076,552 / 224,341,896 / 218,494,752 B (save 5,869 / 9,870 / 7,979 ms; reopen 1,602 / 1,598 / 1,960 ms) vs 367,777,570 / 367,777,734 B for PSD / PSB (save 5,828 / 5,780 ms; reopen 883 / 873 ms).

DaVinci Resolve 1.0.0 plug-in SDK preloaded-frame harness (Resolve SDK timing only; does not represent AE/PR timing): preloading 120 matched 4K frames and timing plug-in open through native file close (3-round medians), Edit 4:2:2 took 607.39 ms (350,823,062 B, 197.6 fps), Grade 4:4:4 took 902.75 ms (476,702,795 B), and Straight16 took 1,173.13 ms (432,530,228 B, 102.3 fps), preserving unassociated alpha and RGB under fully transparent pixels.

Host import, audio, and alpha verification scopes listed separately: Offline ZX MOV reopen checks covered 4K Grade, 1080p60 Straight Alpha, and dual 24-bit PCM samples; DaVinci Resolve 21.2 separately verified dual-PCM MOV timeline import and alpha recognition; the Adobe After Effects 2025 live receipt verified importing 7 fixture types (including a 1080p 30 fps 60-frame Straight Alpha clip and a single 24-bit stereo PCM audio track) plus render-queue template enumeration (with render_pixel_clean=null; that receipt does not assert dual independent PCM tracks, 1080p60, or live checkerboard playback).

Historical pre-1.0 build (v0.8 gate stage): CLI four-core warm-cache 8K layered ZXIL write took 2.0585 s (11,264,679 B) vs 2.1351 s for four-thread PSB ZIP (15,516,962 B).

Blender 5.2/5.3 verified reading all 11 float channels in headless sessions (the 4.14 ms Depth Z read vs 43.49 ms OpenEXR ZIP is a historical pre-1.0 measurement); ZX Viewer's 0.38 ms 201.3 MP D3D11 zoom frame is a historical pre-1.0 measurement; ZX Player verified 136/136 offscreen frames on both D3D11 and WARP; ZX Viewer and ZX Player passed 11 locale startup and live English/Chinese switch checks; ZX Studio 2.4 (updated in 1.0.1 with HDR Alpha mode controls, JPEG sRGB disclosure, and error state reset) passed headless and module tests.

Photoshop 2026 (27.4), After Effects 2025 (7-fixture import and template enumeration), DaVinci Resolve 21.2 (SDK preloaded writes and MOV import), Blender 5.2/5.3 (headless multi-channel reads), Windows Viewer/Player, and Explorer shell verbs were verified on Windows 11. Premiere Pro and Media Encoder share the same MediaCore plug-ins verified across 50 load/unload churn cycles; Lightroom Classic (ZX.lrplugin) passed test-rig 8/16-bit 4-colorspace ICC round-trips and camera DNG archiving (6.29 MB uncompressed DNG -> 1.35 MB, -78.6%, 12.58M sensor values exact; 11.90 MB compressed DNG -> 12.78 MB); Cinema 4D 2026 passed native adapter RGBA8/16 and 8-channel FP32 round-trips (in-GUI click testing skipped without an active commercial license). All host integrations are unofficial third-party community plug-ins.

| Resolve SDK profile (4K 120f preloaded) | v1.0.0 median ms | v0.7.0 ms | Output file B |
| --- | --- | --- | --- |
| Edit 4:2:2 | 607.39 | 890.65 | 350,823,062 |
| Grade 4:4:4 | 902.75 | 1,475.12 | 476,702,795 |
| Straight16 | 1,173.13 | 2,316.82 | 432,530,228 |

## Windows workstation and RTX 5080 (v1.0.0 runtime, same native lib in v1.0.1)

Windows 11 x64, Ryzen 9 9950X3D, and RTX 5080 running the sealed zx-codec 1.0.0 Windows wheel (1.0.1 ships the byte-identical pyzx_core.dll). Workloads ran serially after 1.5-second cleared-desktop admission checks (CPU < 20%, GPU graphics <= 25%, NVDEC <= 5%, recording normal Windows 11 4K desktop compositing activity). ViT-B/16 used BF16 forward passes and AdamW, timing full steps from data request through H2D transfer, forward/backward pass, weight update, and CUDA synchronization.

Depth and three normal channels from eight synthetic 4K viewpoints fed a camera classifier. With 1.0.0, ZXF2 (171.6 MB), native OpenEXR (681.2 MB), Zarr, and WebDataset (whose adapter writes, reads, and deletes a temporary EXR file per step) took 83.62, 188.29, 365.05, and 567.58 ms/step (47.84, 21.24, 10.96, and 7.05 samples/s; ZXF2 was 2.25× faster than native OpenEXR, 4.37× vs Zarr, and 6.79× vs that WebDataset path). ZXF2 and OpenEXR used eight decode threads each. All four loss sequences matched across all 48 steps (diff 0.0).

One 201.3 MP photo supplied eight matched 512² crops per step at four threads. With 1.0.0, ZXIL Fast, ZXIL Compact, tifffile, native C libtiff, and full-image PNG took 54.88, 59.90, 60.56, 63.38, and 2,199.61 ms/step respectively. All five paths matched every loss across 64 steps (diff 0.0) and matched all 512 source crops pixel for pixel.

Timing native C/C++ reads alone (26 warm-cache rounds against libtiff 4.7.1), single-thread persistent random crops took 0.295 ms (ZXIL Fast), 2.686 ms (ZXIL Compact), and 2.318 ms (libtiff), or 0.371, 2.791, and 2.788 ms when reopening per crop. Four-thread random batches of eight took 1.108 ms (Fast), 6.094 ms (Compact), and 5.455 ms (libtiff) — Compact took 11.71% longer while saving 45.2% disk space. Complete file sizes were 201,361,522, 152,804,712, and 278,810,528 B.

Three-view synthetic 4K pan training (separate from 640×480 ALOHA): Three distinct 4K still photographs generated 120-frame pans apiece; matching indices formed three-view samples at batch size 4. On RTX 5080 with 1.0.0, ZXV1, PyAV GOP1, and NVDEC GOP1 took 98.58, 636.98, and 1,696.78 ms/step, delivering 40.58, 6.28, and 2.36 three-view samples/s (121.73, 18.84, and 7.07 camera frames/s). All 48 stepwise losses matched (diff 0.0). ZX used 16 decode threads, PyAV used 6+5+5, and NVDEC used three contexts transferred via host memory.

The three Grade444 pans (a near-lossless grading profile, not bit-exact lossless) reconstructed photographic inputs at mean PSNR 58.596, 49.947, and 39.451 dB. Lossless x265 ultrafast transcodes of those reconstructed values occupied 2.739× / 3.819× the ZX storage at GOP32 / GOP1, matching all 720 decoded frames (2,160 planes) value for value.

Local pinned-memory allocations stabilized after epoch 1, adding zero new pinned allocations in epochs 2 and 3 (reusing pinned host ring buffers with asynchronous H2D copies to CUDA). Cloud runs did not record a separate pinned-allocation counter; multi-hour endurance runs remain future work.

Physical ALOHA 4-camera capture (640 × 480, separate from synthetic 4K training): Four cameras (high, low, left wrist, right wrist) recorded 700 frames each at 50 Hz (14 s, 2,800 total frames). Using the sealed zx-codec 1.0.0 Windows wheel on RTX 5080 across three shuffled epochs (525 steps), ViT-B/16 regressed 14-D actions from four views and 14-D states per timestamp. Against the source AV1 decoded 8-bit 4:2:0 planes, 1.0.0 ZXV1, software HEVC GOP1, and host-routed NVDEC each reproduced all 2,800 frames (8,400 planes) byte for byte. Total sizes were 17,162,659 B (lossy AV1), 243,974,582 B (lossless ZXV1 recode), and 360,109,539 B (lossless HEVC GOP1). Warm-cache persistent-reader median synchronized 4-camera random seek (p50) took 0.879 ms for ZXV1 (p95 1.065 ms), 1.683 ms for lossy AV1 PyAV, 2.746 ms for lossless HEVC PyAV, and 38.482 ms for host-routed NVDEC. Full 525-step training took 33.25 s for ZXV1 (15.79 steps/s), 32.59 s for HEVC PyAV, 32.23 s for AV1 PyAV, and 109.75 s for NVDEC (4.78 steps/s), with 0.0 stepwise loss difference across all four arms.

## Public HTTPS range reads

0.8.0 client public test: Reading a 5,222,989-byte physical robot MP4 from Hugging Face, a one-byte probe plus four concurrent ranges (each following an HTTPS 302 redirect and returning HTTP 206 with a strong ETag) transferred 262,145 bytes (-94.98%), matching the full download byte for byte. Including probes and redirects on that small file, ranged reads took 3.12 s (standard) and 2.718 s (strict) vs 2.173 s for a single full GET. A 17,938-byte layered sample on GitHub Pages transferred 4,485 bytes across five 206 responses. Private S3 authentication and cloud billing were outside scope.

On Windows 1.0.0 (native library byte-identical in 1.0.1), after two signed-URL API resolution calls, cold reads from an 832 × 512 ZXF2 v2 companion on the GitHub release CDN each issued four TLS 1.3 HTTPS GETs (all HTTP 206): Depth Z transferred 128,941 B (425,984 exact FP32 values, -90.4%), three normals transferred 550,007 B (1,277,952 exact FP32 values), and all four transferred 677,797 B (1,703,936 exact FP32 values), matching the 1,343,092-byte original bit for bit.

## Cloud A100 measurements (historical 0.6.0 wheel)

Historical build reference (zx-codec 0.6.0 / 0.6.0-r2 experiment): Cloud measurements used a shared NVIDIA A100-SXM4-40GB and 12 Xeon vCPUs. Byte-level comparison shows the sealed 1.0.0/1.0.1 Linux x86-64 native library (pyzx_core.so) differs from that historical 0.6.0 build (it is not byte-identical), so this section is retained strictly as historical build data pending a same-protocol 1.0.x re-run.

Historical 0.6.0 cloud build: An 11-channel synthetic 4K plate supplied Z and three normals. At eight threads on the same twelve 224² regions, ZXF2, OpenEXR ZIP, PIZ, and Zstd delivered 345.093, 34.958, 18.565, and 112.512 crops/s. At one thread, uncompressed NPY reached 869.196 crops/s and ZXF2 reached 99.160.

Historical 0.6.0 cloud loopback test: A loopback HTTP 206 server simulated 15 ms per request at 1 Gbit/s. For three regions, standalone ZXF2 transferred 8,483,609 B in 36 requests, ZXF2 with its companion index transferred 2,470,085 B in 21, and OpenEXR ZIP transferred 91,394,769 B in 182. The ZX main file occupied 25,819,178 B, or 32,874,199 B including the index. Simulated delays apply only to this loopback test.

Historical 0.6.0 cloud build: For twelve mixed-size crops from a 201.3 MP procedural texture on cloud Xeon+A100, ZXIL, tifffile, and native libtiff 4.5.1 delivered 157.809, 209.460, and 217.148 crops/s at one thread, or 465.506, 493.024, and 647.547 at four outer threads. The dedicated ZX eight-crop API used separate 224² coordinates and reached 731.254/1,066.699 crops/s at four/eight threads. ZXIL, TIFF, and full-image PNG occupied 112,737,925, 327,050,744, and 105,922,560 B.

Historical 0.6.0 cloud build: Two synthetic 4K patterns, twelve frames per view, were accessed for 100 training steps on cloud A100. ZXV1, PyAV 1T, PyAV 4T, and NVDEC PyAV reached 11.504697, 0.266021, 0.436249, and 1.050854 steps/s with matching stepwise losses. ZX occupied 565,644 B vs 171,495,014 B for lossless HEVC GOP8 ultrafast (303.185×).

Historical 0.6.0 cloud build: On the single-view 640×480 LeRobot simulation aloha_sim_transfer_cube_human (8 frames, 12 steps), ZX, PyAV 1T, PyAV 4T, and NVDEC reached 12.155, 12.237, 10.667, and 7.444 steps/s (PyAV 1T +0.67% ahead); ZX / HEVC occupied 196,830 / 206,551 B.

On A100, Decord and TorchCodec did not match native pixel values and DALI lacked a timed training run; TorchCodec was not installed locally. Only loss-verified paths are ranked.

| A100 region read (historical 0.6.0) | Threads | ZX crops/s | Baseline crops/s |
| --- | --- | --- | --- |
| HDR · Z + N.X/Y/Z | 8 | 345.093 | 34.958 (EXR ZIP) / 112.512 (EXR Zstd) |
| HDR · Z + N.X/Y/Z | 1 | 99.160 | 869.196 (NPY) |
| 201.3 MP · 12 ROI | 1 | 157.809 | 217.148 (libtiff) |
| 201.3 MP · 12 ROI | 4 | 465.506 | 647.547 (libtiff) |

## Estimated cost at equal content volume (modeled from historical 0.6.0 cloud run)

Extrapolating the historical 0.6.0 synthetic two-view 4K run (24 frames, 303.185× storage ratio) to one million camera frames ($2.50/GPU-hour, $0.023/GB-month intra-region S3, one month, one epoch) estimates $30.72 for ZX, $494.77 for NVDEC, $960.28 for PyAV 4T, and $1,469.59 for PyAV 1T. These are modeled estimates rather than billed cloud invoices and exclude request fees, taxes, and CPU preprocessing.

## Command line, seek latency (historical pre-1.0) and platform coverage

Historical pre-1.0 build (v0.8 gate stage vs v0.7.0): Across 14 six-format CLI operations including process startup, seven improved and seven regressed slightly (one ZXV1 encode operation regressed by ~1.51%; Photo SDR decode was 7.06% faster).

Historical pre-1.0 build (v0.8 gate stage): Across a 192-seek 4K single-thread warm-cache matrix (8 cells, 24 seeks per selected cell, validation excluded), median random seek was 15.531 ms with a persistent reader and 17.298 ms reopening per frame.

Windows passed 25/25 native tests in both default AVX2 and software-forced SSE2 modes; all Windows PE binaries carry a [0, 0] static TLS directory; the 1.0.1 ComfyUI node pack passed 40/40 offline tests (including multi-item HDR batches, mask validation, atomic video-pair reservation, and RTX 5080 CUDA video round-trips); v1.0.1 Core SDK adds zxv1_ffmpeg_sdk_version plus zx_ffhdr and zx-ffphoto bridge libraries. Physical SSE2-only legacy hardware remains untested.

The sealed native libraries for all four platform/architecture targets (reused byte-for-byte in 1.0.1 wheels with updated package metadata and docs) passed pre-release private GitHub-hosted runner validation (not a public Actions URL): Apple M2 Pro on macos-15 (38 passed, 2 CUDA skipped), Arm Neoverse-N2 on ubuntu-24.04-arm (38/2), AMD EPYC 7763 on ubuntu-latest (38/2), and Intel Xeon Platinum 8573C on windows-latest (37/3 including fork). All four passed four-process concurrent decoding, and both x64 runners also passed baseline instruction fallback. The public `.github/workflows/verify-wheels.yml` workflow verifies released wheels on `release.published` or manual dispatch.
