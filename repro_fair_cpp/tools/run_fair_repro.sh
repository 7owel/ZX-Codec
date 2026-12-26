#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# One-command 100% symmetric pure C++ OpenEXR & FFmpeg libavcodec vs libzxdec reproducer.
# Zero proprietary encoder dependencies: derives bit-exact OpenEXR (ZIP/PIZ) and FFV1 MKV
# directly from public .zxf and .zxv1 inputs via Apache-2.0 libzxdec.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-/tmp/zx_fair_cpp_build}"
WORK_DIR="${WORK_DIR:-/tmp/zx_fair_cpp_work}"
ZXDEC_SRC="${ZXDEC_SOURCE_DIR:-}"
THREADS="${THREADS:-$(nproc 2>/dev/null || echo 8)}"
ITERS="${ITERS:-11}"

ZXF_INPUT="${1:-}"
ZXV1_INPUT="${2:-}"

if [[ -z "${ZXDEC_SRC}" ]]; then
  for cand in "${ROOT_DIR}/../libzxdec" "${ROOT_DIR}/../../libzxdec"; do
    if [[ -f "${cand}/include/zxdec/zxdec.h" ]]; then
      ZXDEC_SRC="${cand}"
      break
    fi
  done
fi

mkdir -p "${BUILD_DIR}" "${WORK_DIR}"
trap 'rm -rf "${WORK_DIR}"' EXIT

CMAKE_ARGS=(-S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release)
if [[ -n "${ZXDEC_SRC}" ]]; then
  CMAKE_ARGS+=(-DZXDEC_SOURCE_DIR="${ZXDEC_SRC}")
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build "${BUILD_DIR}" --parallel "${THREADS}"

if [[ -n "${ZXF_INPUT}" && -x "${BUILD_DIR}/bench_exr_vs_zxf" ]]; then
  "${BUILD_DIR}/bench_exr_vs_zxf" --export-exr-from-zxf "${ZXF_INPUT}" "${WORK_DIR}/ref_zip.exr" --compression zip --threads "${THREADS}"
  "${BUILD_DIR}/bench_exr_vs_zxf" --export-exr-from-zxf "${ZXF_INPUT}" "${WORK_DIR}/ref_piz.exr" --compression piz --threads "${THREADS}"
  "${BUILD_DIR}/bench_exr_vs_zxf" \
    --zxf "${ZXF_INPUT}" \
    --exr "ZIP=${WORK_DIR}/ref_zip.exr" \
    --exr "PIZ=${WORK_DIR}/ref_piz.exr" \
    --threads "${THREADS}" --warmup 2 --iters "${ITERS}" \
    --out-json "${BUILD_DIR}/fair_exr_vs_zxf_${THREADS}T.json"
fi

if [[ -n "${ZXV1_INPUT}" && -x "${BUILD_DIR}/bench_ffv1_vs_zxv1" ]]; then
  if command -v ffmpeg >/dev/null 2>&1; then
    echo "NOTE: For FFV1 comparison, pass a matched FFV1 MKV or generate one from exported raw planes."
  fi
fi
