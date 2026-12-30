# Check the decoder locally (`zxdec-bench --json`)

The Apache-2.0 decoder can check the bundled fixtures offline once downloaded. The per-iteration SHA-256 checks cover the decoded output. Downloading the kit or cloning the source requires network access.

## Option A. Use a prebuilt kit or build from source

Download `zxdec-repro-kit-2.2.2-win-x64.zip` (statically linked `/MT`, zero VC++ runtime install) or `zxdec-repro-kit-2.2.2-linux-x86_64.tar.gz` (fully static ELF) from the [v2.2.2 release](https://github.com/7owel/ZX-Codec/releases/tag/v2.2.2) and run `.\windows-x64\run_repro.ps1` or `./linux-x86_64/run_repro.sh` for 7/7 standard SHA-256 verification with zero compiler required.

Alternatively, build from source (Linux / macOS / Windows):

```bash
git clone --branch v2.2.2 --depth 1 https://github.com/7owel/ZX-Codec.git
cd ZX-Codec
cmake -S libzxdec -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target zxdec-bench --parallel

# Machine-readable single-line JSON per file (CPU, OS, threads, p50_ms, full SHA-256, git_sha)
ZXDEC_GIT_SHA="$(git rev-parse --short HEAD)" \
  ./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json --dir libzxdec/tests/fixtures
```

On Windows PowerShell (Visual Studio / MSVC):

```powershell
cmake -S libzxdec -B build -A x64
cmake --build build --config Release --target zxdec-bench --parallel
$env:PATH = "$PWD\build\Release;$env:PATH"
$env:ZXDEC_GIT_SHA = (git rev-parse --short HEAD)
.\build\Release\zxdec-bench.exe --threads auto --iters 5 --verify-sha256 --json --dir libzxdec\tests\fixtures
```

## Option B: Large Public Release Samples (4K Pro Pack or 3.01 GB Battery CT Volume)

Download [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) or [`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) from the permanent `v2.1.0` sample links and verify their compressed-file checksums against `SHA256SUMS.txt` / `PUBLIC_RELEASE_SHA256SUMS.txt` first (for `ZX-Codec-Battery-CT-Full.z3`, the compressed download SHA-256 is `dd6cb1554694c098da600d4d8ecce10f194d858a5bf9dfc07d9504dc708166ad`).

Because `--verify-sha256` checks the **decoded raw-voxel output** rather than the compressed file container, pass the authoritative decoded raw-voxel SHA-256 (`5429b807b0552468b58ef0fd41940f91872c9f571735bffaebf4ed68a45adfd7`, `3,004,793,856 B`) via `--expected-sha256`:

```bash
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 \
  --expected-sha256 5429b807b0552468b58ef0fd41940f91872c9f571735bffaebf4ed68a45adfd7 \
  --json ZX-Codec-Battery-CT-Full.z3
```

For arbitrary user-supplied `.z3` / `.zxi` / `.zxf` / `.zxv1` / `.zxraw` / `.zxil` files without an external manifest or expected decoded digest, pass `--self-check-only` to verify multi-iteration determinism:

```bash
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --self-check-only --json /path/to/custom.z3
```

## JSON Output Schema

Each benchmarked file prints one self-contained JSON line to `stdout`:

```json
{"cpu":"AMD Ryzen 9 9950X3D","os":"linux","arch":"x86_64","version":"libzxdec 2.1.1 (C11 ABI 1)","abi":1,"simd_caps":"0x3f","file":"sample.zxi","format":"ZXI","width":96,"height":64,"depth":1,"raw_bytes":24576,"threads":16,"iters":5,"p50_ms":0.042,"min_ms":0.038,"p95_ms":0.051,"mib_s":558.1,"sha256":"...64-hex...","git_sha":"a091302"}
```

## Symmetric Cross-Codec & Volumetric Benchmark Suites

- **Symmetric Native C++ OpenEXR & FFmpeg `libavcodec` Suite**: [`repro_fair_cpp/README.md`](../repro_fair_cpp/README.md) (in-process C++20 comparison against `Imf::InputFile` and `libavcodec` with per-round SHA-256 verification and zero proprietary dependencies)
- **Zarr 3 Sharding (Blosc1) 3D CT Benchmark Script**: [`repro/bench_zarr3_ct3d.py`](bench_zarr3_ct3d.py) (exact 5 shard/chunk configurations, orthogonal slices, standard random ROI reads, synchronous `FusedCodecPipeline.read_sync` worker pool, deterministic overlapping 16× ROI schedule, symmetric cold-handle control, and per-round SHA-256 verification for `docs/benchmarks.md` Section 2)

## Public Fuzzing Harnesses (ASan + UBSan + LSan)

- C++20 six-format decoder (`libzxdec`): [`fuzz_repro_kit/libzxdec/README.md`](../fuzz_repro_kit/libzxdec/README.md) · [`docs/libzxdec-fuzz-summary.md`](../docs/libzxdec-fuzz-summary.md)
- Single-threaded C99 reference decoder (`reference/zxi_c99`): [`fuzz_repro_kit/README.md`](../fuzz_repro_kit/README.md)

The historical six-format libzxdec test recorded 287,053,606 executions. It exercised full decoding as well as other paths. The number of completed full decodes was not reported. Its 5,419 minimized inputs are not distributed. The 892 public inputs belong to a separate C99 test. Of 24,080,075,808 C99 executions, 23,563,312,749 were header or framing probes. The other 516,763,059 covered full-image, region and callback tests. Only the full-image group targeted a complete image (110,796,143 executions).

## Submit Your Independent Result (Win or Lose)

Open an issue using the [**Independent Benchmark / Verification Reproduction**](../.github/ISSUE_TEMPLATE/independent_repro.yml) template and paste your `--json` output. All verified third-party runs (faster, slower, or bug reports) are welcomed and credited.
