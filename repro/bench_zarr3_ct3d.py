#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Public reproducible Zarr 3 (Sharded + Unsharded Blosc1) 3D CT benchmark script.

Preserves all 5 Zarr 3 configurations, sequential + standard random ROI paths, and
side-by-side Apache-2.0 libzxdec comparison from docs/benchmarks.md Section 3, and
adds four fair-comparison controls requested in external review:
  1. Explicit Zarr 3 synchronous FusedCodecPipeline.read_sync path (bounded worker
     pool matching --threads, Blosc nested threading disabled, both original order
     and chunk-sorted order writing back to original batch indices). Never falls
     back silently to async/BatchedCodecPipeline if the installed zarr build lacks
     FusedCodecPipeline.read_sync.
  2. Deterministic overlapping 16x ROI schedule (2x2x4 centered cluster with a
     24-voxel stride when it fits, a compact cluster for smaller volumes).
     The report counts unique boxes and intersecting pairs among them.
  3. Symmetric cold-handle control (open once, read all 16 ROIs, close) for Zarr 3
     and libzxdec, alongside the legacy per-query Zarr 3 reopen control. Runs
     retain OS page caches, with configured warmups and fixed execution order.
     Physical cold-disk reads require a separate cache-controlled experiment.
  4. Per-round raw trials_ms, P25/P50/P75/P99 statistics (with honest sample-size
     note when rounds < 20), and out-of-timer FIPS 180-4 SHA-256 verification on
     every warmup and timed round after bitwise-NOT buffer poisoning.

Inputs supported (zero proprietary dependencies):
  1. --tiff-zip <path>   : Public 16-bit TIFF slice stack ZIP (e.g., Zenodo 17010124).
  2. --raw-file <path> --shape ZxYxX : Raw little-endian uint16 volume file.
  3. --synthetic ZxYxX   : Deterministic synthetic 16-bit CT-like volume.
"""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import datetime
import gc
import hashlib
import importlib.util
from itertools import combinations, islice, product
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import sys
import tempfile
import time
import zipfile

# Lock BLAS/OpenMP/Blosc env vars before importing numerical / Zarr libraries.
for _env_key in ("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "BLOSC_NTHREADS"):
    os.environ[_env_key] = "1"

import numcodecs
import numcodecs.blosc as nc_blosc
import numpy as np
import zarr
from zarr.codecs import BloscCodec
from zarr.core import codec_pipeline
from zarr.core.array_spec import ArraySpec
from zarr.core.buffer import default_buffer_prototype
from zarr.core.indexing import BasicIndexer

SEED = 20261217
COLD_HANDLE_POLICY = (
    "Cold-handle reads open a fresh handle and retain the OS page cache. "
    "Configured warmups and fixed execution order apply (libzxdec first when enabled, "
    "then Zarr layouts in listed order). Physical cold-disk reads are outside this measurement."
)

# Exact 5 Zarr 3 configurations reported in docs/benchmarks.md Section 3.1
ZARR3_BENCHMARK_CONFIGS = [
    (
        "Zarr3_Sharded_Blosc1_Zstd3_Shuffle",
        (128, 512, 512),
        (32, 128, 128),
        "zstd",
        3,
        "shuffle",
    ),
    (
        "Zarr3_Sharded_Blosc1_Zstd3_Bitshuffle",
        (128, 512, 512),
        (32, 128, 128),
        "zstd",
        3,
        "bitshuffle",
    ),
    (
        "Zarr3_Sharded_Blosc1_LZ4_Shuffle",
        (128, 512, 512),
        (32, 128, 128),
        "lz4",
        3,
        "shuffle",
    ),
    (
        "Zarr3_Sharded_FineChunk_Blosc1_Zstd3",
        (64, 256, 256),
        (16, 64, 64),
        "zstd",
        3,
        "shuffle",
    ),
    (
        "Zarr3_Unsharded_Blosc1_Zstd3",
        None,
        (32, 128, 128),
        "zstd",
        3,
        "shuffle",
    ),
]


def now_iso() -> str:
    return datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")


def linear_percentile(vals: list[float], q: float) -> float:
    """Linear-interpolated percentile matching NumPy method='linear' and zxdec-bench."""
    if not vals:
        return 0.0
    s = sorted(vals)
    if len(s) == 1:
        return float(s[0])
    idx = q * (len(s) - 1)
    lo = int(math.floor(idx))
    hi = int(math.ceil(idx))
    frac = idx - lo
    return float(s[lo] * (1.0 - frac) + s[hi] * frac)


def summarize_trials(trials: list[float], warmups: list[float], shas: list[str]) -> dict:
    n = len(trials)
    p50_v = round(linear_percentile(trials, 0.50), 4)
    p25_v = round(linear_percentile(trials, 0.25), 4)
    p75_v = round(linear_percentile(trials, 0.75), 4)
    p99_v = round(linear_percentile(trials, 0.99), 4)
    note = (
        "linear_interpolation_n>=20"
        if n >= 20
        else f"linear_interpolation_small_n={n} (approaches max_ms; run --rounds >= 20 for tail resolution)"
    )
    return {
        "rounds": n,
        "warmups": len(warmups),
        "median_ms": p50_v,
        "p50_ms": p50_v,
        "p25_ms": p25_v,
        "p75_ms": p75_v,
        "p99_ms": p99_v,
        "p99_method": note,
        "min_ms": round(min(trials), 4) if trials else 0.0,
        "max_ms": round(max(trials), 4) if trials else 0.0,
        "trials_ms": [round(x, 4) for x in trials],
        "warmup_ms": [round(x, 4) for x in warmups],
        "round_sha256s": shas,
        "all_rounds_sha256_verified": len(shas) == n and len(set(shas)) == 1,
    }


def mibs(nbytes: int, ms: float) -> float:
    return round((nbytes / 1048576.0) / (ms / 1000.0), 3) if ms > 0 else 0.0


def sha256_arr(a: np.ndarray) -> str:
    return hashlib.sha256(memoryview(np.ascontiguousarray(a)).cast("B")).hexdigest()


def dir_stats(p: Path) -> tuple[int, int]:
    if p.is_file():
        return p.stat().st_size, 1
    total_b = 0
    file_cnt = 0
    for x in p.rglob("*"):
        if x.is_file():
            total_b += x.stat().st_size
            file_cnt += 1
    return total_b, file_cnt


def parse_shape(text: str) -> tuple[int, int, int]:
    parts = [int(x) for x in text.lower().split("x")]
    if len(parts) != 3 or any(v <= 0 for v in parts):
        raise ValueError(f"Expected ZxYxX positive integers, got {text!r}")
    return parts[0], parts[1], parts[2]


def box_slice(q: tuple[int, int, int, int, int, int]) -> tuple[slice, slice, slice]:
    return (slice(q[0], q[0] + q[3]), slice(q[1], q[1] + q[4]), slice(q[2], q[2] + q[5]))


def chunk_sort_order(boxes: list[tuple[int, int, int, int, int, int]], chunk: tuple[int, int, int]) -> list[int]:
    return sorted(range(len(boxes)), key=lambda i: tuple(boxes[i][ax] // chunk[ax] for ax in range(3)))


def grid_touch_counts(boxes: list[tuple[int, int, int, int, int, int]], dims: tuple[int, int, int]) -> dict:
    hits = [
        pt
        for q in boxes
        for pt in product(*(range(q[ax] // dims[ax], (q[ax] + q[ax + 3] - 1) // dims[ax] + 1) for ax in range(3)))
    ]
    distinct = len(set(hits))
    return {
        "touches": len(hits),
        "distinct": distinct,
        "reuse_ratio": round(len(hits) / distinct, 4) if distinct else 0.0,
    }


def build_roi_schedules(shape: tuple[int, int, int], roi_size: int) -> tuple[int, dict[str, dict]]:
    z, h, w = shape
    rs = min(roi_size, z, h, w)
    rng = np.random.default_rng(SEED)
    random_boxes = [
        (
            int(rng.integers(max(1, z - rs + 1))),
            int(rng.integers(max(1, h - rs + 1))),
            int(rng.integers(max(1, w - rs + 1))),
            rs,
            rs,
            rs,
        )
        for _ in range(16)
    ]

    # If the requested cube fills all three dimensions, free one voxel of slack
    # for the overlap schedule while retaining the requested random schedule.
    overlap_size = rs - 1 if rs >= 3 and shape == (rs, rs, rs) else rs
    slack = [dim - overlap_size for dim in shape]
    center = [room // 2 for room in slack]
    if overlap_size > 24 and slack[0] >= 24 and slack[1] >= 24 and slack[2] >= 72:
        near_starts = [
            (center[0] + dz, center[1] + dy, center[2] + dx)
            for dz, dy, dx in product((-12, 12), (-12, 12), (-36, -12, 12, 36))
        ]
        pattern = "centered_2x2x4_stride24"
    else:
        # Every pair in the compact cluster shares voxels. Use nearby extra
        # starts only when the compact cluster cannot supply 16 distinct boxes.
        compact_axes = []
        nearby_axes = []
        for room in slack:
            span = min(room, overlap_size - 1, 15)
            start = (room - span) // 2
            compact_axes.append(range(start, start + span + 1))
            wider_start = max(0, min(start, room - 15))
            nearby_axes.append(range(wider_start, min(wider_start + 16, room + 1)))
        near_starts = list(islice(product(*compact_axes), 16))
        if len(near_starts) < 16:
            compact = set(near_starts)
            extra = (start for start in product(*nearby_axes) if start not in compact)
            near_starts.extend(islice(extra, 16 - len(near_starts)))
        pattern = "centered_compact_cluster"

    overlapping_pairs = sum(
        all(abs(a - b) < overlap_size for a, b in zip(left, right))
        for left, right in combinations(near_starts, 2)
    )
    distinct = len(near_starts)
    starts = (near_starts * math.ceil(16 / distinct))[:16]
    np.random.default_rng(SEED + 1).shuffle(starts)
    overlap_boxes = [(a, b, c, overlap_size, overlap_size, overlap_size) for a, b, c in starts]

    return rs, {
        "random_16x": {
            "seed": SEED,
            "pattern": "uniform_random_16x",
            "roi_size": rs,
            "boxes": random_boxes,
        },
        "overlap_16x": {
            "seed": SEED + 1,
            "pattern": pattern,
            "roi_size": overlap_size,
            "status": "ok" if overlapping_pairs else "degenerate_no_distinct_overlap",
            "distinct_roi_count": distinct,
            "distinct_overlapping_pair_count": overlapping_pairs,
            "boxes": overlap_boxes,
        },
    }


def check_fused_read_sync_support() -> tuple[bool, str]:
    """Explicitly check whether installed zarr exposes FusedCodecPipeline.read_sync.
    Never silently falls back to BatchedCodecPipeline or async gather."""
    fused_cls = getattr(codec_pipeline, "FusedCodecPipeline", None)
    if fused_cls is None:
        return False, f"zarr {zarr.__version__} does not expose zarr.core.codec_pipeline.FusedCodecPipeline"
    if not hasattr(fused_cls, "read_sync"):
        return False, f"zarr {zarr.__version__} FusedCodecPipeline has no read_sync attribute"
    return True, f"zarr {zarr.__version__} FusedCodecPipeline.read_sync available"


def open_fused_sync_array(zp: Path):
    ok, reason = check_fused_read_sync_support()
    if not ok:
        raise RuntimeError(reason)
    with zarr.config.set({"codec_pipeline.path": "zarr.core.codec_pipeline.FusedCodecPipeline"}):
        arr = zarr.open_array(str(zp), mode="r")
    aa = arr.async_array
    pipe = getattr(aa, "codec_pipeline", None)
    if pipe is None or not hasattr(pipe, "read_sync") or getattr(pipe, "sync_transform", None) is None:
        arr.store.close()
        raise RuntimeError(
            f"zarr {zarr.__version__} opened {zp.name} without active FusedCodecPipeline.read_sync sync_transform"
        )
    return arr, aa


def fused_read_sync_one(aa, q: tuple[int, int, int, int, int, int], slot, proto) -> None:
    grid = aa._chunk_grid
    indexer = BasicIndexer(box_slice(q), aa.shape, grid)
    spec = ArraySpec(
        shape=grid.chunk_shape,
        dtype=aa.metadata.dtype,
        fill_value=aa.metadata.fill_value,
        config=aa.config,
        prototype=proto,
    )
    batch = [
        (aa.store_path / aa.metadata.encode_chunk_key(coord), spec, src, dst, full)
        for coord, src, dst, full in indexer
    ]
    aa.codec_pipeline.read_sync(batch, slot, indexer.drop_axes, max_workers=1)


def load_volume(args: argparse.Namespace, tmp_dir: Path) -> tuple[np.ndarray, Path, str]:
    raw_file = tmp_dir / "volume.raw"
    if args.tiff_zip:
        import tifffile as tf

        zpath = Path(args.tiff_zip).resolve()
        tiff_dir = tmp_dir / "tiffs"
        tiff_dir.mkdir()
        with zipfile.ZipFile(zpath) as zf:
            names = sorted(n for n in zf.namelist() if not n.endswith("/"))
            zf.extractall(tiff_dir)
        slices = []
        with raw_file.open("wb") as rf:
            for n in names:
                a = np.ascontiguousarray(tf.imread(str(tiff_dir / n)), dtype="<u2")
                slices.append(a)
                a.tofile(rf)
        vol = np.stack(slices, axis=0)
        del slices
        shutil.rmtree(tiff_dir, ignore_errors=True)
        return vol, raw_file, zpath.name

    if args.raw_file:
        if not args.shape:
            raise ValueError("--shape ZxYxX is required with --raw-file")
        shape = parse_shape(args.shape)
        src = Path(args.raw_file).resolve()
        vol = np.fromfile(src, dtype="<u2").reshape(shape)
        return vol, src, src.name

    shape = parse_shape(args.synthetic)
    rng = np.random.default_rng(SEED)
    z, h, w = shape
    zz = np.linspace(0, 1, z, dtype=np.float32)[:, None, None]
    yy = np.linspace(-1, 1, h, dtype=np.float32)[None, :, None]
    xx = np.linspace(-1, 1, w, dtype=np.float32)[None, None, :]
    r2 = xx * xx + yy * yy
    base = np.where(r2 < 0.72, 18000.0 + 12000.0 * np.cos(8.0 * r2 + 6.0 * zz), 4200.0)
    noise = rng.integers(-180, 181, size=shape, dtype=np.int32)
    vol = np.clip(base.astype(np.int32) + noise, 0, 65535).astype("<u2")
    vol.tofile(raw_file)
    return vol, raw_file, f"synthetic_{z}x{h}x{w}"


def measure_verified(fn, verify_fn, rounds: int, warmups: int = 1, setup=None) -> dict:
    warm_ms: list[float] = []
    trials: list[float] = []
    shas: list[str] = []
    for r_idx in range(-warmups, rounds):
        if setup is not None:
            setup()
        gc.collect()
        t0 = time.perf_counter_ns()
        res = fn()
        dt_ms = (time.perf_counter_ns() - t0) / 1e6
        got_sha = verify_fn(res, r_idx)
        del res
        if r_idx < 0:
            warm_ms.append(dt_ms)
        else:
            trials.append(dt_ms)
            shas.append(got_sha)
    return summarize_trials(trials, warm_ms, shas)


def maybe_pin_cpus(threads: int) -> list[int] | None:
    if importlib.util.find_spec("psutil") is None:
        return None
    import psutil

    proc = psutil.Process()
    prev = proc.cpu_affinity()
    if os.name == "nt":
        class Record(ctypes.Structure):
            _fields_ = [("mask", ctypes.c_size_t), ("relationship", ctypes.c_uint32), ("data", ctypes.c_uint64 * 2)]

        size = ctypes.c_ulong()
        query = ctypes.windll.kernel32.GetLogicalProcessorInformation
        query(None, ctypes.byref(size))
        recs = (Record * (size.value // ctypes.sizeof(Record)))()
        if not query(recs, ctypes.byref(size)):
            return None
        cores = [[i for i in prev if r.mask & (1 << i)] for r in recs if r.relationship == 0]
        chosen = [core[0] for core in cores if core][:threads]
    else:
        chosen = prev[:threads]
    if len(chosen) < threads:
        return None
    proc.cpu_affinity(chosen)
    return sorted(proc.cpu_affinity())


def bench_libzxdec_z3(
    lib_path: Path,
    z3_path: Path,
    vol: np.ndarray,
    raw_sha: str,
    ortho_qs: list,
    ortho_ref_sha: dict[str, str],
    roi_groups: dict[str, dict],
    roi_refs: dict[str, tuple[np.ndarray, str]],
    threads: int,
    rounds: int,
    warmups: int,
) -> dict:
    class ZxVolumeInfo(ctypes.Structure):
        _fields_ = [
            ("depth", ctypes.c_uint32),
            ("height", ctypes.c_uint32),
            ("width", ctypes.c_uint32),
            ("kind", ctypes.c_uint32),
            ("brick_depth", ctypes.c_uint32),
            ("brick_height", ctypes.c_uint32),
            ("brick_width", ctypes.c_uint32),
            ("brick_count", ctypes.c_uint32),
            ("directory_bytes", ctypes.c_uint64),
        ]

    class ZxVolumeRoi(ctypes.Structure):
        _fields_ = [
            ("z", ctypes.c_uint32),
            ("y", ctypes.c_uint32),
            ("x", ctypes.c_uint32),
            ("depth", ctypes.c_uint32),
            ("height", ctypes.c_uint32),
            ("width", ctypes.c_uint32),
        ]

    lib = ctypes.CDLL(str(lib_path))
    lib.zxdec_version_string.restype = ctypes.c_char_p
    lib.zxdec_open_file.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_void_p)]
    lib.zxdec_open_file.restype = ctypes.c_int32
    lib.zxdec_close.argtypes = [ctypes.c_void_p]
    lib.zxdec_volume_get_info.argtypes = [ctypes.c_void_p, ctypes.POINTER(ZxVolumeInfo)]
    lib.zxdec_volume_get_info.restype = ctypes.c_int32
    lib.zxdec_volume_read_full.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32]
    lib.zxdec_volume_read_full.restype = ctypes.c_int32
    lib.zxdec_volume_read_slice.argtypes = [
        ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32
    ]
    lib.zxdec_volume_read_slice.restype = ctypes.c_int32
    lib.zxdec_volume_read_rois.argtypes = [
        ctypes.c_void_p, ctypes.POINTER(ZxVolumeRoi), ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32
    ]
    lib.zxdec_volume_read_rois.restype = ctypes.c_int32

    path_b = str(z3_path).encode("utf-8")

    def open_r() -> ctypes.c_void_p:
        h = ctypes.c_void_p()
        rc = lib.zxdec_open_file(path_b, ctypes.byref(h))
        if rc != 0:
            raise RuntimeError(f"zxdec_open_file failed rc={rc}")
        return h

    r_hot = open_r()
    vinfo = ZxVolumeInfo()
    if lib.zxdec_volume_get_info(r_hot, ctypes.byref(vinfo)) != 0:
        raise RuntimeError("zxdec_volume_get_info failed")
    if (vinfo.depth, vinfo.height, vinfo.width) != vol.shape:
        raise RuntimeError(f".z3 shape {(vinfo.depth, vinfo.height, vinfo.width)} != volume shape {vol.shape}")

    prealloc = np.empty_like(vol)

    def check_full(arr, _idx):
        sha = sha256_arr(arr)
        if sha != raw_sha:
            raise RuntimeError(f"libzxdec full SHA-256 mismatch: {sha} != {raw_sha}")
        return sha

    def cold_full():
        h = open_r()
        out = np.empty_like(vol)
        rc = lib.zxdec_volume_read_full(h, out.ctypes.data, out.nbytes, threads)
        lib.zxdec_close(h)
        if rc != 0:
            raise RuntimeError(f"zxdec_volume_read_full failed rc={rc}")
        return out

    def hot_full():
        rc = lib.zxdec_volume_read_full(r_hot, prealloc.ctypes.data, prealloc.nbytes, threads)
        if rc != 0:
            raise RuntimeError(f"zxdec_volume_read_full hot failed rc={rc}")
        return prealloc

    rd_cold = measure_verified(cold_full, check_full, rounds, warmups)
    rd_hot = measure_verified(hot_full, check_full, rounds, warmups, setup=lambda: np.bitwise_not(vol, out=prealloc))

    # Orthogonal slices: libzxdec writes into a reused preallocated slice buffer (hot_handle_reuse),
    # whereas Zarr 3 indexes az[b] and allocates a fresh output array per round (hot_handle_alloc).
    # Both sides preallocate on hot full-volume reads.
    axis_map = {"xy": 0, "xz": 1, "yz": 2}
    ortho_out = {}
    for oname, ax, sidx, q in ortho_qs:
        ax_id = axis_map[ax]
        s_shape = (q[3], q[4], q[5])
        s_buf = np.empty(s_shape, dtype="<u2")
        ref_sha = ortho_ref_sha[oname]

        def chk_s(arr, _i, rsha=ref_sha, nm=oname):
            g = sha256_arr(arr)
            if g != rsha:
                raise RuntimeError(f"libzxdec slice {nm} SHA mismatch")
            return g

        def run_cold_s(aid=ax_id, idx=sidx, sh=s_shape):
            h = open_r()
            buf = np.empty(sh, dtype="<u2")
            rc = lib.zxdec_volume_read_slice(h, aid, idx, buf.ctypes.data, buf.nbytes, threads)
            lib.zxdec_close(h)
            if rc != 0:
                raise RuntimeError(f"zxdec_volume_read_slice cold rc={rc}")
            return buf

        def run_hot_s(aid=ax_id, idx=sidx, buf=s_buf):
            rc = lib.zxdec_volume_read_slice(r_hot, aid, idx, buf.ctypes.data, buf.nbytes, threads)
            if rc != 0:
                raise RuntimeError(f"zxdec_volume_read_slice hot rc={rc}")
            return buf

        c_s = measure_verified(run_cold_s, chk_s, rounds, warmups)
        h_s = measure_verified(run_hot_s, chk_s, rounds, warmups, setup=lambda b=s_buf: b.fill(0xA5A5))
        ortho_out[oname] = {
            "cold_handle_alloc": c_s,
            "hot_handle_reuse": h_s,
            "cold_handle_alloc_ms_p50": c_s["p50_ms"],
            "hot_handle_reuse_ms_p50": h_s["p50_ms"],
        }

    brick_dims = (vinfo.brick_depth, vinfo.brick_height, vinfo.brick_width)
    roi_results = {}
    for gname, gmeta in roi_groups.items():
        qs = gmeta["boxes"]
        ref_stack, ref_sha = roi_refs[gname]
        roi_arr_type = ZxVolumeRoi * len(qs)
        roi_structs = roi_arr_type(*[ZxVolumeRoi(*q) for q in qs])
        roi_hot_buf = np.empty_like(ref_stack)

        def chk_rois(arr, _i, r_arr=ref_stack, r_sha=ref_sha, nm=gname):
            g_sha = sha256_arr(arr)
            if g_sha != r_sha or not np.array_equal(arr, r_arr):
                raise RuntimeError(f"libzxdec {nm} ROI parity mismatch")
            return g_sha

        def run_cold_rois(rs_arr=roi_structs, nq=len(qs), sh=ref_stack.shape):
            h = open_r()
            buf = np.empty(sh, dtype="<u2")
            rc = lib.zxdec_volume_read_rois(h, rs_arr, nq, buf.ctypes.data, buf.nbytes, threads)
            lib.zxdec_close(h)
            if rc != 0:
                raise RuntimeError(f"zxdec_volume_read_rois cold rc={rc}")
            return buf

        def run_hot_rois(rs_arr=roi_structs, nq=len(qs), buf=roi_hot_buf):
            rc = lib.zxdec_volume_read_rois(r_hot, rs_arr, nq, buf.ctypes.data, buf.nbytes, threads)
            if rc != 0:
                raise RuntimeError(f"zxdec_volume_read_rois hot rc={rc}")
            return buf

        rc_roi = measure_verified(run_cold_rois, chk_rois, rounds, warmups)
        rh_roi = measure_verified(
            run_hot_rois,
            chk_rois,
            rounds,
            warmups,
            setup=lambda b=roi_hot_buf, r=ref_stack: np.bitwise_not(r, out=b),
        )
        roi_results[gname] = {
            "brick_touches": grid_touch_counts(qs, brick_dims),
            "cold_single_handle_alloc": rc_roi,
            "hot_handle_reuse": rh_roi,
            "cold_single_handle_alloc_total_ms_p50": rc_roi["p50_ms"],
            "hot_handle_reuse_total_ms_p50": rh_roi["p50_ms"],
        }

    lib.zxdec_close(r_hot)
    sz = z3_path.stat().st_size
    return {
        "format": f"ZXV3D_kind{vinfo.kind}",
        "engine": f"{lib.zxdec_version_string().decode('utf-8')} ({threads}T)",
        "brick_shape": list(brick_dims),
        "bytes": sz,
        "file_count": 1,
        "ratio": round(vol.nbytes / sz, 4),
        "decode_end_to_end_alloc": rd_cold,
        "decode_end_to_end_alloc_ms_p50": rd_cold["p50_ms"],
        "decode_end_to_end_alloc_MiBs": mibs(vol.nbytes, rd_cold["p50_ms"]),
        "decode_hot_handle_reuse": rd_hot,
        "decode_hot_handle_reuse_ms_p50": rd_hot["p50_ms"],
        "decode_hot_handle_reuse_MiBs": mibs(vol.nbytes, rd_hot["p50_ms"]),
        "ortho_slices": ortho_out,
        "roi_groups": roi_results,
        "lossless_verified": True,
    }


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Public reproducible Zarr 3 (Sharded + Unsharded Blosc1 + Fused read_sync + overlap ROI) 3D CT benchmark"
    )
    src_grp = ap.add_mutually_exclusive_group(required=True)
    src_grp.add_argument("--tiff-zip", type=Path, help="Public 16-bit TIFF slice stack ZIP (e.g. Zenodo 17010124)")
    src_grp.add_argument("--raw-file", type=Path, help="Raw little-endian uint16 volume file")
    src_grp.add_argument("--synthetic", default=None, help="Synthetic uint16 volume shape ZxYxX (e.g. 160x160x160)")
    ap.add_argument("--shape", default=None, help="Volume shape ZxYxX (required with --raw-file)")
    ap.add_argument("--threads", type=int, default=min(16, os.cpu_count() or 4), help="Worker thread budget")
    ap.add_argument("--rounds", type=int, default=5, help="Timed rounds per metric (recommend >=20 for P99 tail)")
    ap.add_argument("--warmups", type=int, default=1, help="Warmup rounds per metric before timing")
    ap.add_argument("--roi-size", type=int, default=96, help="Cubic ROI side length (auto-clamped if volume smaller)")
    ap.add_argument(
        "--roi-modes",
        choices=("all", "random", "overlap"),
        default="all",
        help="ROI schedule(s) to run (default: all = random_16x + overlap_16x)",
    )
    ap.add_argument(
        "--require-read-sync",
        action="store_true",
        help="Fail with a non-zero exit if any Zarr layout cannot use FusedCodecPipeline.read_sync",
    )
    ap.add_argument(
        "--run-class",
        default="local_repro",
        help="Benchmark environment label (e.g. local_repro, dev_concurrent, exclusive_idle)",
    )
    ap.add_argument(
        "--pin-cpus",
        action="store_true",
        help="Pin process to 1 logical CPU per physical core (requires psutil)",
    )
    ap.add_argument("--z3-file", type=Path, default=None, help="Optional .z3 file for side-by-side libzxdec timing")
    ap.add_argument("--libzxdec", type=Path, default=None, help="Path to libzxdec shared library (.so/.dll/.dylib)")
    ap.add_argument("--out-json", type=Path, default=None, help="Optional JSON report output path")
    args = ap.parse_args()

    if args.rounds < 1 or args.warmups < 0 or args.threads < 1 or args.roi_size < 1:
        ap.error("--rounds, --threads and --roi-size must be positive, and --warmups must be nonnegative")

    pinned_cpus = maybe_pin_cpus(args.threads) if args.pin_cpus else None

    # Lock Zarr 3 worker budget and strictly disable nested Blosc1 threads.
    nc_blosc.set_nthreads(1)
    nc_blosc.use_threads = False
    zarr.config.set(
        {
            "async.concurrency": args.threads,
            "threading.max_workers": args.threads,
            "codec_pipeline.max_workers": args.threads,
        }
    )

    read_sync_ok, read_sync_msg = check_fused_read_sync_support()
    if args.require_read_sync and not read_sync_ok:
        print(f"ERROR (--require-read-sync): {read_sync_msg}", file=sys.stderr)
        return 2

    blosc_info = {
        "actual_library": "numcodecs.blosc (Blosc1 C library)",
        "zarr_version": zarr.__version__,
        "numcodecs_version": getattr(numcodecs, "__version__", "unknown"),
        "numcodecs_blosc_version": getattr(nc_blosc, "__version__", "unknown"),
        "blosc2_python_package_installed": importlib.util.find_spec("blosc2") is not None,
        "blosc_use_threads": bool(getattr(nc_blosc, "use_threads", False)),
        "blosc_nthreads": int(nc_blosc.get_nthreads()),
        "fused_read_sync_supported": read_sync_ok,
        "fused_read_sync_detail": read_sync_msg,
        "zarr_config_locked": {
            "async.concurrency": zarr.config.get("async.concurrency"),
            "threading.max_workers": zarr.config.get("threading.max_workers"),
            "codec_pipeline.max_workers": zarr.config.get("codec_pipeline.max_workers"),
        },
    }

    tmp_dir = Path(tempfile.mkdtemp(prefix="zx_zarr3_repro_"))
    try:
        vol, raw_file, ds_name = load_volume(args, tmp_dir)
        z, h, w = vol.shape
        raw_bytes = vol.nbytes
        raw_sha = sha256_arr(vol)
        print(f"Dataset: {ds_name} shape={vol.shape} dtype={vol.dtype} raw={raw_bytes:,} B sha256={raw_sha[:16]}")
        print(
            f"Stack: zarr={blosc_info['zarr_version']} numcodecs.blosc={blosc_info['numcodecs_blosc_version']} "
            f"threads={args.threads} read_sync={read_sync_ok} run_class={args.run_class}"
        )
        print(COLD_HANDLE_POLICY)
        print(
            "Boundary note: hot orthogonal slices use preallocated buffer reuse for libzxdec (hot_handle_reuse) "
            "vs per-round output allocation for Zarr 3 (hot_handle_alloc); random 16-ROI batch compares 1 native C11 "
            "batch call vs 16 sequential Python Zarr calls (hot_sequential_alloc) alongside the "
            f"{args.threads}-worker synchronous FusedCodecPipeline.read_sync pipeline "
            f"(16 ROI requests executed with threads={args.threads}; "
            "do not attribute batch-scheduling gains solely to entropy decoding)."
        )

        ortho_qs = [
            ("XY_axial", "xy", z // 2, (z // 2, 0, 0, 1, h, w)),
            ("XZ_coronal", "xz", h // 2, (0, h // 2, 0, z, 1, w)),
            ("YZ_sagittal", "yz", w // 2, (0, 0, w // 2, z, h, 1)),
        ]
        rs, all_roi_groups = build_roi_schedules(vol.shape, args.roi_size)
        if args.roi_modes == "random":
            roi_groups = {"random_16x": all_roi_groups["random_16x"]}
        elif args.roi_modes == "overlap":
            roi_groups = {"overlap_16x": all_roi_groups["overlap_16x"]}
        else:
            roi_groups = all_roi_groups

        if "overlap_16x" in roi_groups:
            overlap = roi_groups["overlap_16x"]
            print(f"Overlap ROI: status={overlap['status']} distinct={overlap['distinct_roi_count']}/16 "
                  f"intersecting_distinct_pairs={overlap['distinct_overlapping_pair_count']}")

        ortho_ref_sha = {name: sha256_arr(vol[box_slice(q)]) for name, _, _, q in ortho_qs}
        roi_refs: dict[str, tuple[np.ndarray, str]] = {}
        for gname, gmeta in roi_groups.items():
            stack = np.stack([vol[box_slice(q)] for q in gmeta["boxes"]], axis=0)
            roi_refs[gname] = (stack, sha256_arr(stack))
            gmeta["batch_sha256"] = roi_refs[gname][1]
            gmeta["batch_bytes"] = int(stack.nbytes)

        rows = []
        if args.z3_file and args.libzxdec:
            rows.append(
                bench_libzxdec_z3(
                    args.libzxdec.resolve(),
                    args.z3_file.resolve(),
                    vol,
                    raw_sha,
                    ortho_qs,
                    ortho_ref_sha,
                    roi_groups,
                    roi_refs,
                    args.threads,
                    args.rounds,
                    args.warmups,
                )
            )

        proto = default_buffer_prototype()
        prealloc = np.empty_like(vol)
        nd_prealloc = proto.nd_buffer.from_numpy_array(prealloc)

        with ThreadPoolExecutor(max_workers=args.threads) as sync_pool:
            for cfg_name, shard_shape, chunk_shape, cname, clevel, shuf in ZARR3_BENCHMARK_CONFIGS:
                eff_chunk = tuple(min(c, dim) for c, dim in zip(chunk_shape, vol.shape))
                eff_shard = None
                if shard_shape is not None:
                    eff_shard = tuple(
                        max(ec, (min(s, dim) // ec) * ec) for s, ec, dim in zip(shard_shape, eff_chunk, vol.shape)
                    )
                codec = BloscCodec(cname=cname, clevel=clevel, shuffle=shuf, typesize=2)
                zp = tmp_dir / f"{cfg_name}.zarr"

                def rm_zp(p=zp):
                    if p.exists():
                        shutil.rmtree(p)

                def create_arr(p=zp, es=eff_shard, ec=eff_chunk, co=codec):
                    kw = dict(shape=vol.shape, dtype=vol.dtype, chunks=ec, zarr_format=3, compressors=[co])
                    if es is not None:
                        kw["shards"] = es
                    return zarr.create_array(str(p), **kw)

                def verify_write(_res, r_idx, p=zp, nm=cfg_name):
                    np.bitwise_not(vol, out=prealloc)
                    a_chk = zarr.open_array(str(p), mode="r")
                    try:
                        a_chk.get_basic_selection(slice(None), out=nd_prealloc)
                    finally:
                        a_chk.store.close()
                    gsha = sha256_arr(prealloc)
                    if gsha != raw_sha:
                        raise RuntimeError(f"{nm} write round {r_idx} readback SHA mismatch")
                    return gsha

                wr_ram = measure_verified(
                    lambda: (arr := create_arr()).__setitem__(slice(None), vol),
                    verify_write,
                    args.rounds,
                    args.warmups,
                    setup=rm_zp,
                )

                def write_disk():
                    disk_arr = np.fromfile(raw_file, dtype="<u2").reshape(vol.shape)
                    arr_z = create_arr()
                    arr_z[:] = disk_arr
                    arr_z.store.close()
                    del disk_arr

                wr_e2e = measure_verified(write_disk, verify_write, args.rounds, args.warmups, setup=rm_zp)
                sz, fcnt = dir_stats(zp)

                def verify_full(arr, r_idx, nm=cfg_name):
                    gsha = sha256_arr(arr)
                    if gsha != raw_sha:
                        raise RuntimeError(f"{nm} full decode mismatch on round {r_idx}")
                    return gsha

                def run_full_cold(p=zp):
                    a = zarr.open_array(str(p), mode="r")
                    try:
                        return a[:]
                    finally:
                        a.store.close()

                rd_alloc = measure_verified(run_full_cold, verify_full, args.rounds, args.warmups)
                arr_z = zarr.open_array(str(zp), mode="r")
                rd_hot = measure_verified(
                    lambda az=arr_z: (az.get_basic_selection(slice(None), out=nd_prealloc), prealloc)[1],
                    verify_full,
                    args.rounds,
                    args.warmups,
                    setup=lambda: np.bitwise_not(vol, out=prealloc),
                )

                ortho_out = {}
                for oname, _, _, q in ortho_qs:
                    bq = box_slice(q)
                    rsha = ortho_ref_sha[oname]

                    def verify_s(got, r_idx, exp=rsha, nm=f"{cfg_name}.{oname}"):
                        g = sha256_arr(got)
                        if g != exp:
                            raise RuntimeError(f"{nm} mismatch round {r_idx}")
                        return g

                    def run_cold_s(p=zp, b=bq):
                        a = zarr.open_array(str(p), mode="r")
                        try:
                            return a[b]
                        finally:
                            a.store.close()

                    # Zarr 3 hot orthogonal slices allocate a fresh output array per round via az[b] (hot_handle_alloc),
                    # whereas libzxdec reuses a preallocated slice buffer (hot_handle_reuse).
                    cs = measure_verified(run_cold_s, verify_s, args.rounds, args.warmups)
                    hs = measure_verified(lambda az=arr_z, b=bq: az[b], verify_s, args.rounds, args.warmups)
                    ortho_out[oname] = {
                        "cold_handle_alloc": cs,
                        "hot_handle_alloc": hs,
                        "cold_handle_alloc_ms_p50": cs["p50_ms"],
                        "hot_handle_alloc_ms_p50": hs["p50_ms"],
                    }

                fused_arr = None
                fused_aa = None
                fused_err = None
                if read_sync_ok:
                    try:
                        fused_arr, fused_aa = open_fused_sync_array(zp)
                    except Exception as exc:
                        fused_err = str(exc)
                else:
                    fused_err = read_sync_msg
                if fused_err is not None and args.require_read_sync:
                    arr_z.store.close()
                    print(f"ERROR {cfg_name}: unsupported_zarr_read_sync: {fused_err}", file=sys.stderr)
                    return 2

                roi_out = {}
                for gname, gmeta in roi_groups.items():
                    qs = gmeta["boxes"]
                    ref_stack, ref_sha = roi_refs[gname]
                    out_batch = np.empty_like(ref_stack)
                    slots = [proto.nd_buffer.from_numpy_array(out_batch[i]) for i in range(len(qs))]
                    if not all(np.shares_memory(s.as_ndarray_like(), out_batch[i]) for i, s in enumerate(slots)):
                        raise RuntimeError("Zarr NDBuffer slot did not share preallocated memory")

                    def verify_batch(got, r_idx, r_arr=ref_stack, r_sha=ref_sha, nm=f"{cfg_name}.{gname}"):
                        arr = np.stack(got, axis=0) if isinstance(got, list) else got
                        g_sha = sha256_arr(arr)
                        if g_sha != r_sha or not np.array_equal(arr, r_arr):
                            raise RuntimeError(f"{nm} ROI parity mismatch on round {r_idx}")
                        return g_sha

                    # 1) Hot sequential alloc (legacy baseline)
                    hot_seq = measure_verified(
                        lambda az=arr_z, boxes=qs: [az[box_slice(q)] for q in boxes],
                        verify_batch,
                        args.rounds,
                        args.warmups,
                    )

                    # 2) Hot sequential preallocated out=
                    def run_hot_pre(az=arr_z, boxes=qs, sl=slots, ob=out_batch):
                        for i, q in enumerate(boxes):
                            az.get_basic_selection(box_slice(q), out=sl[i])
                        return ob

                    hot_pre = measure_verified(
                        run_hot_pre,
                        verify_batch,
                        args.rounds,
                        args.warmups,
                        setup=lambda ob=out_batch, r=ref_stack: np.bitwise_not(r, out=ob),
                    )

                    # 3) Symmetric single-handle cold control (1 open -> 16 ROI reads -> close)
                    def run_cold_single_seq(p=zp, boxes=qs):
                        a = zarr.open_array(str(p), mode="r")
                        try:
                            return [a[box_slice(q)] for q in boxes]
                        finally:
                            a.store.close()

                    cold_single_seq = measure_verified(run_cold_single_seq, verify_batch, args.rounds, args.warmups)

                    # 4) Legacy asymmetric per-query reopen (16 opens -> 16 reads -> 16 closes)
                    def run_cold_reopen16(p=zp, boxes=qs):
                        out_l = []
                        for q in boxes:
                            a = zarr.open_array(str(p), mode="r")
                            try:
                                out_l.append(a[box_slice(q)])
                            finally:
                                a.store.close()
                        return out_l

                    cold_reopen16 = measure_verified(run_cold_reopen16, verify_batch, args.rounds, args.warmups)

                    # 5) Explicit FusedCodecPipeline.read_sync (original order, chunk-sorted order, and symmetric cold)
                    if fused_aa is not None:
                        def run_sync_orig(aa=fused_aa, boxes=qs, sl=slots, ob=out_batch):
                            jobs = [sync_pool.submit(fused_read_sync_one, aa, boxes[i], sl[i], proto) for i in range(len(boxes))]
                            for job in jobs:
                                job.result()
                            return ob

                        def run_sync_sorted(aa=fused_aa, boxes=qs, sl=slots, ob=out_batch, ec=eff_chunk):
                            # Include chunk sorting in the timed window.
                            order = chunk_sort_order(boxes, ec)
                            jobs = [sync_pool.submit(fused_read_sync_one, aa, boxes[i], sl[i], proto) for i in order]
                            for job in jobs:
                                job.result()
                            return ob

                        def run_cold_single_sync(p=zp, boxes=qs, sh=ref_stack.shape, ec=eff_chunk):
                            fa, faa = open_fused_sync_array(p)
                            try:
                                buf = np.empty(sh, dtype="<u2")
                                loc_slots = [proto.nd_buffer.from_numpy_array(buf[i]) for i in range(len(boxes))]
                                order = chunk_sort_order(boxes, ec)
                                jobs = [sync_pool.submit(fused_read_sync_one, faa, boxes[i], loc_slots[i], proto) for i in order]
                                for job in jobs:
                                    job.result()
                                return buf
                            finally:
                                fa.store.close()

                        sync_orig = measure_verified(
                            run_sync_orig,
                            verify_batch,
                            args.rounds,
                            args.warmups,
                            setup=lambda ob=out_batch, r=ref_stack: np.bitwise_not(r, out=ob),
                        )
                        sync_sorted = measure_verified(
                            run_sync_sorted,
                            verify_batch,
                            args.rounds,
                            args.warmups,
                            setup=lambda ob=out_batch, r=ref_stack: np.bitwise_not(r, out=ob),
                        )
                        cold_single_sync = measure_verified(run_cold_single_sync, verify_batch, args.rounds, args.warmups)
                        fused_block = {
                            "status": "ok",
                            "hot_read_sync_orig_order": sync_orig,
                            "hot_read_sync_chunk_sorted": sync_sorted,
                            "cold_single_handle_read_sync_chunk_sorted": cold_single_sync,
                            "hot_read_sync_orig_order_ms_p50": sync_orig["p50_ms"],
                            "hot_read_sync_chunk_sorted_ms_p50": sync_sorted["p50_ms"],
                            "cold_single_handle_read_sync_ms_p50": cold_single_sync["p50_ms"],
                        }
                    else:
                        fused_block = {
                            "status": "unsupported_zarr_read_sync",
                            "reason": fused_err,
                            "silent_fallback": False,
                        }

                    roi_out[gname] = {
                        "roi_size": gmeta["roi_size"],
                        "chunk_touches": grid_touch_counts(qs, eff_chunk),
                        "shard_touches": grid_touch_counts(qs, eff_shard) if eff_shard is not None else None,
                        "hot_sequential_alloc": hot_seq,
                        "hot_sequential_prealloc": hot_pre,
                        "cold_single_handle_seq_alloc": cold_single_seq,
                        "cold_per_query_reopen_16opens_legacy": cold_reopen16,
                        "fused_read_sync": fused_block,
                        "hot_sequential_alloc_total_ms_p50": hot_seq["p50_ms"],
                        "cold_single_handle_seq_alloc_total_ms_p50": cold_single_seq["p50_ms"],
                        "cold_per_query_reopen_16opens_total_ms_p50": cold_reopen16["p50_ms"],
                    }

                if fused_arr is not None:
                    fused_arr.store.close()
                arr_z.store.close()

                row = {
                    "format": cfg_name,
                    "shards": list(eff_shard) if eff_shard is not None else None,
                    "chunks": list(eff_chunk),
                    "blosc": {"cname": cname, "clevel": clevel, "shuffle": shuf, "typesize": 2},
                    "bytes": sz,
                    "file_count": fcnt,
                    "ratio": round(raw_bytes / sz, 4),
                    "encode_ram_to_zarr": wr_ram,
                    "encode_end_to_end": wr_e2e,
                    "encode_ram_to_zarr_ms_p50": wr_ram["p50_ms"],
                    "encode_end_to_end_ms_p50": wr_e2e["p50_ms"],
                    "decode_end_to_end_alloc": rd_alloc,
                    "decode_end_to_end_alloc_ms_p50": rd_alloc["p50_ms"],
                    "decode_end_to_end_alloc_MiBs": mibs(raw_bytes, rd_alloc["p50_ms"]),
                    "decode_hot_handle_prealloc": rd_hot,
                    "decode_hot_handle_prealloc_ms_p50": rd_hot["p50_ms"],
                    "decode_hot_handle_prealloc_MiBs": mibs(raw_bytes, rd_hot["p50_ms"]),
                    "ortho_slices": ortho_out,
                    "roi_groups": roi_out,
                    "lossless_verified": True,
                }
                rows.append(row)

                rnd_info = roi_out.get("random_16x", {})
                ov_info = roi_out.get("overlap_16x", {})
                rnd_sync = rnd_info.get("fused_read_sync", {}).get("hot_read_sync_chunk_sorted_ms_p50", "N/A")
                ov_sync = ov_info.get("fused_read_sync", {}).get("hot_read_sync_chunk_sorted_ms_p50", "N/A")
                print(
                    f"  {cfg_name}: {sz:,} B ({fcnt} files, {row['ratio']}x) | "
                    f"rd_hot={rd_hot['p50_ms']:.2f}ms | "
                    f"rnd(seq={rnd_info.get('hot_sequential_alloc_total_ms_p50', 'N/A')}ms, "
                    f"read_syncB={rnd_sync}ms, cold1={rnd_info.get('cold_single_handle_seq_alloc_total_ms_p50', 'N/A')}ms) | "
                    f"ov(seq={ov_info.get('hot_sequential_alloc_total_ms_p50', 'N/A')}ms, read_syncB={ov_sync}ms)"
                )
                rm_zp()

        report = {
            "generated_at": now_iso(),
            "run_class": args.run_class,
            "host": {
                "os": platform.platform(),
                "cpu": platform.processor(),
                "python": platform.python_version(),
                "pinned_cpus": pinned_cpus,
            },
            "dataset": {"name": ds_name, "shape": list(vol.shape), "raw_bytes": raw_bytes, "raw_sha256": raw_sha},
            "blosc_backend": blosc_info,
            "methodology": {
                "rng_seed_random": SEED,
                "rng_seed_overlap": SEED + 1,
                "rounds": args.rounds,
                "warmups": args.warmups,
                "threads": args.threads,
                "roi_size": rs,
                "roi_schedules": roi_groups,
                "cold_handle_cache_policy": COLD_HANDLE_POLICY,
                "ortho_slice_allocation_boundary": (
                    "Hot orthogonal slices reuse a preallocated output slice buffer in libzxdec (hot_handle_reuse), "
                    "whereas Zarr 3 allocates a fresh output array per round via az[b] (hot_handle_alloc). "
                    "Hot full-volume reads preallocate output buffers on both sides."
                ),
                "roi_scheduling_boundary": (
                    "Standard random 16-ROI batch (hot_sequential_alloc) compares 1 native C11 batch read in libzxdec "
                    "against 16 sequential Python Zarr 3 indexing calls. Compare alongside fused_read_sync "
                    f"({args.threads}-worker synchronous FusedCodecPipeline.read_sync with preallocated output; "
                    f"16 ROI requests executed with threads={args.threads}) so batch-scheduling "
                    "differences are not attributed solely to entropy decoding."
                ),
                "cold_roi_handle_boundary": (
                    "Primary cold control is symmetric single-handle open->16xROI->close for both libzxdec and Zarr 3 "
                    "(cold_single_handle_*). Legacy asymmetric Zarr 3 16-open loop is kept separately as "
                    "cold_per_query_reopen_16opens_legacy."
                ),
                "read_sync_policy": (
                    "Explicit FusedCodecPipeline.read_sync(max_workers=1) dispatched across bounded ThreadPoolExecutor(threads) "
                    "with numcodecs.blosc.use_threads=False and nthreads=1. Never silently falls back if read_sync is absent."
                ),
                "verification_policy": (
                    "Preallocated buffers are bitwise-NOT poisoned before each timed call; FIPS 180-4 SHA-256 and exact "
                    "array_equal checks execute outside the timer on every warmup and timed round."
                ),
            },
            "rows": rows,
        }
        if args.out_json:
            args.out_json.parent.mkdir(parents=True, exist_ok=True)
            args.out_json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            print(f"Wrote JSON report -> {args.out_json}")
        return 0
    finally:
        gc.collect()
        shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
