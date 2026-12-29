# 60-Second Independent Reproduction Guide (`zxdec-bench --json`)

Verify ZX-Codec's open-source Apache-2.0 `libzxdec` decoder on your own hardware in under a minute—zero proprietary binaries, zero network calls, and per-iteration FIPS 180-4 SHA-256 verification.

## Option A: Prebuilt Zero-Compile Kits (Fastest) or Build from Source

Download `zxdec-repro-kit-2.2.1-win-x64.zip` (statically linked `/MT`, zero VC++ runtime install) or `zxdec-repro-kit-2.2.1-linux-x86_64.tar.gz` (fully static ELF) from the [v2.2.1 release](https://github.com/7owel/ZX-Codec/releases/tag/v2.2.1) and run `.\windows-x64\run_repro.ps1` or `./linux-x86_64/run_repro.sh` for 7/7 FIPS 180-4 SHA-256 verification with zero compiler required. Or build directly from source (Linux / macOS / Windows):

```bash
git clone --depth 1 https://github.com/7owel/ZX-Codec.git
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

Download [`ZX-Codec-Battery-CT-Full.z3`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-Battery-CT-Full.z3) or [`ZX-Codec-4K-Pro-Samples.zip`](https://github.com/7owel/ZX-Codec/releases/download/v2.1.0/ZX-Codec-4K-Pro-Samples.zip) from the permanent `v2.1.0` sample links and verify their `SHA256SUMS.txt` checksums first, then run:

```bash
./build/zxdec-bench --threads auto --iters 5 --verify-sha256 --json ZX-Codec-Battery-CT-Full.z3
```

## JSON Output Schema

Each benchmarked file prints one self-contained JSON line to `stdout`:

```json
{"cpu":"AMD Ryzen 9 9950X3D","os":"linux","arch":"x86_64","version":"libzxdec 2.1.1 (C11 ABI 1)","abi":1,"simd_caps":"0x3f","file":"sample.zxi","format":"ZXI","width":96,"height":64,"depth":1,"raw_bytes":24576,"threads":16,"iters":5,"p50_ms":0.042,"min_ms":0.038,"p95_ms":0.051,"mib_s":558.1,"sha256":"...64-hex...","git_sha":"a091302"}
```

## Symmetric Cross-Codec & Volumetric Benchmark Suites

- **Symmetric Native C++ OpenEXR & FFmpeg `libavcodec` Suite**: [`repro_fair_cpp/README.md`](../repro_fair_cpp/README.md) (in-process C++20 comparison against `Imf::InputFile` and `libavcodec` with per-round SHA-256 verification and zero proprietary dependencies)
- **Zarr 3 Sharding (Blosc1) 3D CT Baseline Script**: [`repro/bench_zarr3_ct3d.py`](bench_zarr3_ct3d.py) (exact 5 baseline shard/chunk configurations and `np.random.default_rng(20261217)` orthogonal slice + standard random ROI schedule for `docs/benchmarks.md` Section 2)

## Public Fuzzing Harnesses (ASan + UBSan + LSan)

- Production C++20 SIMD 6-format decoder (`libzxdec`): [`fuzz_repro_kit/libzxdec/README.md`](../fuzz_repro_kit/libzxdec/README.md) · [`docs/libzxdec-fuzz-summary.md`](../docs/libzxdec-fuzz-summary.md) (`287,053,606` execs, `0` crashes)
- Single-threaded C99 reference decoder (`reference/zxi_c99`): [`fuzz_repro_kit/README.md`](../fuzz_repro_kit/README.md)

## Submit Your Independent Result (Win or Lose)

Open an issue using the [**Independent Benchmark / Verification Reproduction**](../.github/ISSUE_TEMPLATE/independent_repro.yml) template and paste your `--json` output. All verified third-party runs (faster, slower, or bug reports) are welcomed and credited.
