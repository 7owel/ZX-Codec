#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Standalone Linux Clang ASan + full UBSan + LSan replay & short fuzz verification for the ZX-Codec C99 reference decoder.
# Usage: ./repro_linux_clang.sh <path/to/reference/zxi_c99> [fuzz_seconds_per_target=10]
set -euo pipefail

REF_DIR="${1:-../reference/zxi_c99}"
FUZZ_SEC="${2:-10}"
KIT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${KIT_DIR}/.build_repro"
rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"

export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1:report_error_type=1"
export ASAN_OPTIONS="detect_leaks=1:abort_on_error=1:halt_on_error=1:symbolize=1"

echo "[verify] checking frozen kit_sha256_manifest.json integrity (all corpus files + hashes)"
python3 - "${KIT_DIR}" "${BUILD_DIR}" <<'PY'
import hashlib, json, sys
from pathlib import Path

kit = Path(sys.argv[1])
build = Path(sys.argv[2])
manifest = json.loads((kit / "kit_sha256_manifest.json").read_text(encoding="utf-8"))
expected = {e["path"]: (int(e["bytes"]), e["sha256"]) for e in manifest["files"]}
targets = ("fuzz_probe", "fuzz_decode_full", "fuzz_decode_roi_stride", "fuzz_decode_zstd_edge")

# Verify every manifest-listed payload exists with exact byte length and SHA-256
for rel, (exp_sz, exp_sha) in sorted(expected.items()):
    p = kit / rel
    if not p.is_file():
        raise SystemExit(f"MANIFEST_FAIL: missing file {rel}")
    raw = p.read_bytes()
    if len(raw) != exp_sz:
        raise SystemExit(f"MANIFEST_FAIL: size mismatch for {rel}: got {len(raw)}, expected {exp_sz}")
    got_sha = hashlib.sha256(raw).hexdigest()
    if got_sha != exp_sha:
        raise SystemExit(f"MANIFEST_FAIL: sha256 mismatch for {rel}: got {got_sha}, expected {exp_sha}")

# Ensure no extra untracked files exist inside frozen corpus/<target>/ and write exact sorted filelists
for t in targets:
    cdir = kit / "corpus" / t
    actual = sorted(p.relative_to(kit).as_posix() for p in cdir.iterdir() if p.is_file())
    exp_t = sorted(rel for rel in expected if rel.startswith(f"corpus/{t}/"))
    if actual != exp_t or len(exp_t) == 0:
        raise SystemExit(f"MANIFEST_FAIL: corpus/{t} mismatch (actual={len(actual)} vs manifest={len(exp_t)})")
    (build / f"list_{t}.txt").write_text("\n".join(str(kit / rel) for rel in exp_t) + "\n", encoding="utf-8")
    (build / f"count_{t}.txt").write_text(str(len(exp_t)), encoding="utf-8")
print(f"MANIFEST_OK verified_files={len(expected)}")
PY

TARGETS=(fuzz_probe fuzz_decode_full fuzz_decode_roi_stride fuzz_decode_zstd_edge)
for t in "${TARGETS[@]}"; do
  echo "[build] ${t} (replay + fuzzer)"
  clang -O2 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"${REF_DIR}" "${KIT_DIR}/harness/replay_target_main.c" "${KIT_DIR}/harness/${t}.c" \
    "${REF_DIR}/zx_zxi_ref.c" -lzstd -o "${BUILD_DIR}/replay_${t}"
  clang -O2 -g -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
    -I"${REF_DIR}" "${KIT_DIR}/harness/${t}.c" "${REF_DIR}/zx_zxi_ref.c" -lzstd -o "${BUILD_DIR}/${t}"

  EXP_N="$(cat "${BUILD_DIR}/count_${t}.txt")"
  echo "[replay] ${t} (expected=${EXP_N})"
  OUT_JSON="$("${BUILD_DIR}/replay_${t}" --filelist "${BUILD_DIR}/list_${t}.txt")"
  echo "${OUT_JSON}"
  python3 - "${OUT_JSON}" "${EXP_N}" "${t}" <<'PY'
import json, sys
obj = json.loads(sys.argv[1].strip().splitlines()[-1])
exp_n = int(sys.argv[2])
name = sys.argv[3]
ok = (
    obj.get("submitted") == exp_n
    and obj.get("opened") == exp_n
    and obj.get("executed") == exp_n
    and obj.get("skipped_expected") == 0
    and obj.get("skipped_unexpected") == 0
    and obj.get("open_failed") == 0
    and obj.get("read_failed") == 0
    and obj.get("alloc_failed") == 0
    and obj.get("oversized_unexpected") == 0
    and obj.get("nonzero_cb") == 0
)
if not ok:
    raise SystemExit(f"REPLAY_COUNT_FAIL {name}: {obj} (expected={exp_n})")
PY

  if [ "${FUZZ_SEC}" -gt 0 ]; then
    SMOKE_DIR="${BUILD_DIR}/smoke_corpus_${t}"
    rm -rf "${SMOKE_DIR}"
    cp -r "${KIT_DIR}/corpus/${t}" "${SMOKE_DIR}"
    echo "[fuzz ${FUZZ_SEC}s on isolated copy] ${t}"
    "${BUILD_DIR}/${t}" "${SMOKE_DIR}" -max_len=65536 -max_total_time="${FUZZ_SEC}" -rss_limit_mb=2048 -timeout=10 -print_final_stats=1
  fi
done
echo "ALL_TARGETS_PASS"
