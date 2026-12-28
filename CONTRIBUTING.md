# Contributing to ZX-Codec

For everyday bugs, describe the smallest case that shows the discrepancy. Supply the exact build, input profile, expected output and actual result. Use the [independent reproduction form](.github/ISSUE_TEMPLATE/independent_repro.yml) for benchmark results and the [private reporting channel](SECURITY.md) for security concerns.

## Build and test

Run these commands from the repository root with CMake, a C11 compiler and a C++20 compiler.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure --no-tests=error
python docs/specs/verify_specs.py --fixtures libzxdec/tests/fixtures
```

The independent verifier uses Python 3.14 or later with `compression.zstd`, or a compatible Python installation with `zstandard` or a loadable `libzstd`. See [the decoder guide](libzxdec/README.md) for standalone and system-library configurations.

## Preparing a change

- Keep the patch focused on the public decoder, documented formats, reference implementation, tests or documentation. This repository contains no ZX encoder. Do not submit proprietary implementation code or third-party SDK files.
- Add a regression test for a behavior change. For a region read, compare it with the same region from a full decode and check the destination stride and padding. For a format change, update the [bit-level specifications](docs/specs/README.md) and [support matrix](docs/SUPPORTED-FORMATS.md).
- Preserve existing C11 signatures and structure layouts within an ABI major version. Keep the header, export lists, symbol checks and C++ wrapper synchronized. Document any change in minimum runtime version.
- Use synthetic or redistributable inputs and include the source, license and any required attribution. Remove customer data, machine-specific paths and credentials from examples and logs.
- Describe how you built the change, what passed, what failed and what remains untested. For speed claims, include both commits, hardware, compiler flags, thread counts, cache conditions, repeated measurements and an output equality check.

The [Apache-2.0 license](LICENSE) and [third-party notices](NOTICE) describe the open-source distribution. Separately distributed proprietary tools have their own [licensing terms](COMMERCIAL.md).
