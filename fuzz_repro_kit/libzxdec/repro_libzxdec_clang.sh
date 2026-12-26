#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Standalone Linux Clang ASan + full UBSan + LSan libFuzzer build, fixture replay,
# and continuous smoke fuzzing for the Apache-2.0 multi-core C++20 SIMD decoder (`libzxdec`).
# Usage: ./repro_libzxdec_clang.sh [path/to/libzxdec] [fuzz_seconds=30]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
LIBZXDEC_DIR="${1:-${SCRIPT_DIR}/../../libzxdec}"
FUZZ_SEC="${2:-30}"
BUILD_DIR="${SCRIPT_DIR}/.build_libzxdec_fuzz"

rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"

export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1:report_error_type=1"
export ASAN_OPTIONS="detect_leaks=1:abort_on_error=1:halt_on_error=1:symbolize=1"

SAN_FLAGS="-O2 -g -fno-omit-frame-pointer -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all"

echo "[1/4] Configuring libzxdec static library with Clang ASan + UBSan + fuzzer coverage"
cmake -S "${LIBZXDEC_DIR}" -B "${BUILD_DIR}/libzxdec" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_COMPILER=clang \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_C_FLAGS="${SAN_FLAGS}" \
  -DCMAKE_CXX_FLAGS="${SAN_FLAGS}" \
  -DZXDEC_BUILD_SHARED=OFF \
  -DZXDEC_BUILD_STATIC=ON \
  -DZXDEC_BUILD_TOOLS=OFF \
  -DZXDEC_BUILD_EXAMPLES=OFF \
  -DZXDEC_BUILD_TESTS=OFF \
  -DZXDEC_INSTALL=OFF

echo "[2/4] Building instrumented libzxdec.a"
cmake --build "${BUILD_DIR}/libzxdec" --target zxdec_static --parallel

echo "[3/4] Linking fuzz_libzxdec_all6 libFuzzer harness"
clang++ -std=c++20 -O2 -g -fno-omit-frame-pointer \
  -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
  -DZXDEC_STATIC=1 \
  -I"${LIBZXDEC_DIR}/include" \
  "${SCRIPT_DIR}/fuzz_libzxdec_all6.cpp" \
  "${BUILD_DIR}/libzxdec/libzxdec.a" \
  -lpthread -lm \
  -o "${BUILD_DIR}/fuzz_libzxdec_all6"

CORPUS_DIR="${BUILD_DIR}/seed_corpus"
mkdir -p "${CORPUS_DIR}"
cp "${LIBZXDEC_DIR}/tests/fixtures"/sample.* "${LIBZXDEC_DIR}/tests/fixtures"/sample_b48root.zxv3d "${CORPUS_DIR}/"
SEED_COUNT="$(ls -1 "${CORPUS_DIR}" | wc -l)"
echo "[4/4] Replaying ${SEED_COUNT} 6-format seed fixtures + running ${FUZZ_SEC}s libFuzzer campaign (ASan+UBSan+LSan)"

# Strict zero-crash replay over every seed fixture first
"${BUILD_DIR}/fuzz_libzxdec_all6" -runs=0 "${CORPUS_DIR}"

if [ "${FUZZ_SEC}" -gt 0 ]; then
  "${BUILD_DIR}/fuzz_libzxdec_all6" "${CORPUS_DIR}" \
    -max_len=131072 \
    -max_total_time="${FUZZ_SEC}" \
    -rss_limit_mb=2048 \
    -timeout=15 \
    -print_final_stats=1
fi

rm -rf "${BUILD_DIR}"
echo "LIBZXDEC_FUZZ_PASS"
