<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright (c) 2026-2027 ZhenXiang (Wuxi) Technology Co., Ltd. -->

# ZXI raster reference decoder

This single-file scalar C99 library reads a [subset of ZXI27S and ZXTI](docs/format-support-matrix.md).
The library needs only the C runtime. Each call keeps its own state.
For a minimal integration, compile `zx_zxi_ref.c` and include [zx_zxi_ref.h](zx_zxi_ref.h).

## Build, verify and install

From this directory with CMake 3.19 or newer, using a single-configuration generator:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure --no-tests=error
cmake --install build --prefix "$PWD/stage"
./build/zx_zxi_ref_example vectors/valid/straight-icc.zxi
python verify_reference.py build/zxi_ref_c99_test
```

With CMake 3.19, run CTest inside the build directory and omit `--test-dir build`.
For multi-configuration generators,
add `--config Release` to build and install, use `-C Release` with CTest
and look in the Release subdirectory for the executables.

The native test reads the [frozen answers](vectors/manifest.json) directly.
With Python 3.8+ CTest also runs the standard-library verifier. Both check
missing callbacks in the default build. To check compressed pixels as well,
configure a second build with `-DZX_ZXI_REF_ZSTD=ON` and a local libzstd
development package. Set `ZX_ZSTD_INCLUDE_DIR` and `ZX_ZSTD_LIBRARY` if
needed. Only test and example programs link this optional dependency.
See [minimal.c](examples/minimal.c) and [zstd_callback.c](examples/zstd_callback.c).

## Use from another project

Set `CMAKE_PREFIX_PATH` to the installed prefix and add the following
after defining the application target.

```cmake
find_package(zx_zxi_ref CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE zx_zxi_ref::zx_zxi_ref)
```

The same target is available through `add_subdirectory`. Standalone builds
enable installation, the example and tests by default. Use
`ZX_ZXI_REF_INSTALL`, `ZX_ZXI_REF_EXAMPLE` and `BUILD_TESTING` to opt out.
Embedded builds default to the library alone. `ZX_ZXI_REF_WERROR` defaults
to OFF and affects only the library. A relocatable `zx_zxi_ref.pc` is
installed under the library directory in `pkgconfig`. Add that directory to
`PKG_CONFIG_PATH` and run `pkg-config --cflags --libs zx_zxi_ref`.

## Decode contract

1. Call `zx_zxi_ref_probe` to check framing and read dimensions, stripe
   geometry and the ICC slice. Enforce [resource limits](docs/security-limits.md).
2. Supply a non-overlapping buffer. Use a null options pointer for a full
   decode without Zstandard. Otherwise zero-initialize the options, set
   `has_roi` and `roi` for a rectangle, or provide `zstd` and `opaque`.
3. Check the return code before reading the buffer. The output starts at
   the requested top-left pixel. A successful ROI leaves skipped payloads
   unchecked. Discard partial output on any error.

Version macros describe this library. ABI 1 covers the public header with
matching platform, calling convention, enum size, packing and runtime.
Within this ABI, existing status values, layouts and signatures stay fixed.
A breaking change requires an ABI increment and recompilation. Diagnostic
text can change. The [format revision](docs/format-support-matrix.md) is independent.

[License](LICENSE) · [Notice](NOTICE) · [Third-party notices](THIRD_PARTY_NOTICES.txt) ·
[Security](SECURITY.md) · [Contributing](CONTRIBUTING.md) · [Changes](CHANGELOG.md)
