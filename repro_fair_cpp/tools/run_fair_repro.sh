#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# One-command 100% symmetric pure C++ OpenEXR & FFmpeg libavcodec vs libzxdec reproducer.
# Zero proprietary encoder dependencies: derives bit-exact OpenEXR (ZIP/PIZ) and FFV1 MKV
# directly from public .zxf and .zxv1 inputs via Apache-2.0 libzxdec.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-/tmp/zx_fair_cpp_build}"
# Caller-supplied WORK_DIR (if any) is treated strictly as a parent directory and is NEVER deleted.
WORK_DIR_PARENT="${WORK_DIR:-${TMPDIR:-/tmp}}"
ZXDEC_SRC="${ZXDEC_SOURCE_DIR:-}"
THREADS="${THREADS:-$(nproc 2>/dev/null || echo 8)}"
ITERS="${ITERS:-11}"

ZXF_INPUT="${1:-}"
ZXV1_INPUT="${2:-}"
FFV1_INPUT="${3:-}"

if [[ -z "${ZXDEC_SRC}" ]]; then
  for cand in "${ROOT_DIR}/../libzxdec" "${ROOT_DIR}/../../libzxdec"; do
    if [[ -f "${cand}/include/zxdec/zxdec.h" ]]; then
      ZXDEC_SRC="${cand}"
      break
    fi
  done
fi

mkdir -p "${BUILD_DIR}" "${WORK_DIR_PARENT}"
RUN_TMP="$(mktemp -d "${WORK_DIR_PARENT%/}/zx_fair_repro.XXXXXX")"
cleanup_run_tmp() {
  if [[ -n "${RUN_TMP:-}" && -d "${RUN_TMP}" && "$(basename "${RUN_TMP}")" == zx_fair_repro.* ]]; then
    rm -rf -- "${RUN_TMP}"
  fi
}
trap cleanup_run_tmp EXIT

CMAKE_ARGS=(-S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release)
if [[ -n "${ZXDEC_SRC}" ]]; then
  CMAKE_ARGS+=(-DZXDEC_SOURCE_DIR="${ZXDEC_SRC}")
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build "${BUILD_DIR}" --parallel "${THREADS}"

export LD_LIBRARY_PATH="${BUILD_DIR}/libzxdec_build:${LD_LIBRARY_PATH:-}"

if [[ -n "${ZXF_INPUT}" && -x "${BUILD_DIR}/bench_exr_vs_zxf" ]]; then
  "${BUILD_DIR}/bench_exr_vs_zxf" --export-exr-from-zxf "${ZXF_INPUT}" "${RUN_TMP}/ref_zip.exr" --compression zip --threads "${THREADS}"
  "${BUILD_DIR}/bench_exr_vs_zxf" --export-exr-from-zxf "${ZXF_INPUT}" "${RUN_TMP}/ref_piz.exr" --compression piz --threads "${THREADS}"
  "${BUILD_DIR}/bench_exr_vs_zxf" \
    --zxf "${ZXF_INPUT}" \
    --exr "ZIP=${RUN_TMP}/ref_zip.exr" \
    --exr "PIZ=${RUN_TMP}/ref_piz.exr" \
    --threads "${THREADS}" --warmup 2 --iters "${ITERS}" \
    --out-json "${BUILD_DIR}/fair_exr_vs_zxf_${THREADS}T.json"
fi

if [[ -n "${ZXV1_INPUT}" && -x "${BUILD_DIR}/bench_ffv1_vs_zxv1" ]]; then
  FFV1_TARGET="${FFV1_INPUT}"
  if [[ -z "${FFV1_TARGET}" ]]; then
    if ! command -v ffmpeg >/dev/null 2>&1; then
      echo "ERROR: ffmpeg CLI not found on PATH; install ffmpeg or pass an explicit FFV1 MKV as arg 3." >&2
      exit 1
    fi
    EXPORT_LOG="$("${BUILD_DIR}/bench_ffv1_vs_zxv1" --export-raw-from-zxv1 "${ZXV1_INPUT}" "${RUN_TMP}/ref.raw" --threads "${THREADS}")"
    echo "${EXPORT_LOG}"
    if [[ "${EXPORT_LOG}" =~ Exported\ [0-9]+\ frames\ \(([0-9]+x[0-9]+)\ ([A-Za-z0-9_]+), ]]; then
      VID_SIZE="${BASH_REMATCH[1]}"
      VID_PIXFMT="${BASH_REMATCH[2]}"
    else
      echo "ERROR: Could not parse exported video geometry from bench_ffv1_vs_zxv1 output." >&2
      exit 1
    fi
    FFV1_TARGET="${RUN_TMP}/ref_ffv1.mkv"
    ffmpeg -loglevel error -y \
      -f rawvideo -pixel_format "${VID_PIXFMT}" -video_size "${VID_SIZE}" -framerate 24 \
      -i "${RUN_TMP}/ref.raw" \
      -c:v ffv1 -level 3 -g 1 -slices 16 "${FFV1_TARGET}"
  fi
  "${BUILD_DIR}/bench_ffv1_vs_zxv1" \
    --zxv1 "${ZXV1_INPUT}" \
    --ffv1 "${FFV1_TARGET}" \
    --threads "${THREADS}" --warmup 2 --iters "${ITERS}" \
    --out-json "${BUILD_DIR}/fair_ffv1_vs_zxv1_${THREADS}T.json"
fi
