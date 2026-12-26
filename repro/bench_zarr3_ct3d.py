#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Public reproducible Zarr 3 (Sharded + Unsharded Blosc1) 3D CT benchmark script.

Matches the exact shard shapes, chunk shapes, Blosc1 parameters, Zarr worker pool
configuration, deterministic RNG query schedule, and per-round FIPS 180-4 SHA-256
verification used in docs/benchmarks.md Section 3.

Inputs supported (zero proprietary dependencies):
  1. --tiff-zip <path>   : Public 16-bit TIFF slice stack ZIP (e.g., Zenodo 17010124
                           Li_Fe_S2_full-battery_recon.zip, CC BY 4.0, 1152x1142x1142).
  2. --raw-file <path> --shape ZxYxX : Raw little-endian uint16 volume file.
  3. --synthetic ZxYxX   : Deterministic synthetic 16-bit CT-like volume for quick
                           smoke tests without downloading 3 GB of data.

Optional side-by-side Apache-2.0 libzxdec decode comparison:
  Pass --z3-file <path/to/ZX-Codec-Battery-CT-Full.z3> --libzxdec <path/to/libzxdec.so|zxdec.dll>
  to benchmark Apache-2.0 libzxdec full-volume, orthogonal XY/XZ/YZ slice, and 16x96^3
  ROI reads on the exact same host, thread budget, and query schedule!
"""

from __future__ import annotations

import argparse
import ctypes
import datetime
import gc
import hashlib
import importlib.util
import json
import os
import platform
import shutil
import statistics
import tempfile
import time
import zipfile
from pathlib import Path

import numcodecs.blosc as nc_blosc
import numpy as np
import zarr
from zarr.codecs import BloscCodec
from zarr.core.buffer import default_buffer_prototype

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


def p50(vals: list[float], ndigits: int = 4) -> float:
    return round(float(statistics.median(vals)), ndigits)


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
    rng = np.random.default_rng(20261217)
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


def measure_verified(fn, verify_fn, rounds: int, setup=None) -> dict:
    trials: list[float] = []
    shas: list[str] = []
    for r_idx in range(rounds):
        if setup is not None:
            setup()
        gc.collect()
        t0 = time.perf_counter()
        res = fn()
        dt_ms = round((time.perf_counter() - t0) * 1000.0, 4)
        trials.append(dt_ms)
        shas.append(verify_fn(res, r_idx))
        del res
        gc.collect()
    return {"median_ms": p50(trials), "trials_ms": trials, "round_sha256s": shas}


def bench_libzxdec_z3(
    lib_path: Path,
    z3_path: Path,
    vol: np.ndarray,
    raw_sha: str,
    ortho_qs: list,
    ortho_ref_sha: dict[str, str],
    patch96_qs: list[tuple[int, int, int, int, int, int]],
    patch_ref_shas: list[str],
    threads: int,
    rounds: int,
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
    if lib.zxdec_volume_read_full(r_hot, prealloc.ctypes.data, prealloc.nbytes, threads) != 0:
        raise RuntimeError("zxdec_volume_read_full warmup failed")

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

    rd_cold = measure_verified(cold_full, check_full, rounds)
    rd_hot = measure_verified(hot_full, check_full, rounds, setup=lambda: prealloc.fill(0))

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

        lib.zxdec_volume_read_slice(r_hot, ax_id, sidx, s_buf.ctypes.data, s_buf.nbytes, threads)
        c_s = measure_verified(run_cold_s, chk_s, rounds)
        h_s = measure_verified(run_hot_s, chk_s, rounds)
        ortho_out[oname] = {"cold_handle_alloc_ms_p50": c_s["median_ms"], "hot_handle_reuse_ms_p50": h_s["median_ms"]}

    roi_arr_type = ZxVolumeRoi * len(patch96_qs)
    roi_structs = roi_arr_type(*[ZxVolumeRoi(*q) for q in patch96_qs])
    roi_voxels = sum(q[3] * q[4] * q[5] for q in patch96_qs)
    roi_hot_buf = np.empty(roi_voxels, dtype="<u2")
    lib.zxdec_volume_read_rois(r_hot, roi_structs, len(patch96_qs), roi_hot_buf.ctypes.data, roi_hot_buf.nbytes, threads)

    def chk_rois(flat, _i):
        hcat = hashlib.sha256()
        off = 0
        for pi, q in enumerate(patch96_qs):
            n = q[3] * q[4] * q[5]
            psha = sha256_arr(flat[off : off + n].reshape(q[3], q[4], q[5]))
            if psha != patch_ref_shas[pi]:
                raise RuntimeError(f"libzxdec ROI #{pi} SHA mismatch")
            hcat.update(psha.encode("ascii"))
            off += n
        return hcat.hexdigest()

    def run_cold_rois():
        h = open_r()
        buf = np.empty(roi_voxels, dtype="<u2")
        rc = lib.zxdec_volume_read_rois(h, roi_structs, len(patch96_qs), buf.ctypes.data, buf.nbytes, threads)
        lib.zxdec_close(h)
        if rc != 0:
            raise RuntimeError(f"zxdec_volume_read_rois cold rc={rc}")
        return buf

    def run_hot_rois():
        rc = lib.zxdec_volume_read_rois(r_hot, roi_structs, len(patch96_qs), roi_hot_buf.ctypes.data, roi_hot_buf.nbytes, threads)
        if rc != 0:
            raise RuntimeError(f"zxdec_volume_read_rois hot rc={rc}")
        return roi_hot_buf

    rc_roi = measure_verified(run_cold_rois, chk_rois, rounds)
    rh_roi = measure_verified(run_hot_rois, chk_rois, rounds)
    lib.zxdec_close(r_hot)

    sz = z3_path.stat().st_size
    return {
        "format": f"ZXV3D_kind{vinfo.kind}",
        "engine": f"{lib.zxdec_version_string().decode('utf-8')} ({threads}T)",
        "bytes": sz,
        "file_count": 1,
        "ratio": round(vol.nbytes / sz, 4),
        "decode_end_to_end_alloc_ms_p50": rd_cold["median_ms"],
        "decode_end_to_end_alloc_MiBs": mibs(vol.nbytes, rd_cold["median_ms"]),
        "decode_hot_handle_reuse_ms_p50": rd_hot["median_ms"],
        "decode_hot_handle_reuse_MiBs": mibs(vol.nbytes, rd_hot["median_ms"]),
        "ortho_slices": ortho_out,
        "patch96_16x": {
            "cold_handle_alloc_total_ms_p50": rc_roi["median_ms"],
            "hot_handle_reuse_total_ms_p50": rh_roi["median_ms"],
        },
        "lossless_verified": True,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Public reproducible Zarr 3 Sharding (Blosc1) 3D CT benchmark")
    src_grp = ap.add_mutually_exclusive_group(required=True)
    src_grp.add_argument("--tiff-zip", type=Path, help="Public 16-bit TIFF slice stack ZIP (e.g. Zenodo 17010124)")
    src_grp.add_argument("--raw-file", type=Path, help="Raw little-endian uint16 volume file")
    src_grp.add_argument("--synthetic", default=None, help="Synthetic uint16 volume shape ZxYxX (e.g. 128x128x128)")
    ap.add_argument("--shape", default=None, help="Volume shape ZxYxX (required with --raw-file)")
    ap.add_argument("--threads", type=int, default=min(16, os.cpu_count() or 4), help="Worker thread budget (default: 16)")
    ap.add_argument("--rounds", type=int, default=3, help="Timed rounds per metric (default: 3)")
    ap.add_argument("--roi-size", type=int, default=96, help="Cubic ROI side length (auto-clamped if volume smaller)")
    ap.add_argument("--z3-file", type=Path, default=None, help="Optional .z3 file for side-by-side Apache-2.0 libzxdec timing")
    ap.add_argument("--libzxdec", type=Path, default=None, help="Path to libzxdec shared library (.so/.dll/.dylib)")
    ap.add_argument("--out-json", type=Path, default=None, help="Optional JSON report output path")
    args = ap.parse_args()

    # Lock Zarr 3 async/thread pool concurrency to match --threads and disable nested Blosc1 threads
    nc_blosc.use_threads = False
    zarr.config.set({
        "async.concurrency": args.threads,
        "threading.max_workers": args.threads,
        "codec_pipeline.max_workers": args.threads,
    })

    blosc_info = {
        "actual_library": "numcodecs.blosc (Blosc1 C library)",
        "zarr_version": zarr.__version__,
        "numcodecs_blosc_version": getattr(nc_blosc, "__version__", "unknown"),
        "blosc2_python_package_installed": importlib.util.find_spec("blosc2") is not None,
        "blosc_use_threads": bool(getattr(nc_blosc, "use_threads", False)),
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
        print(f"Stack: zarr={blosc_info['zarr_version']} numcodecs.blosc={blosc_info['numcodecs_blosc_version']} threads={args.threads}")

        rng = np.random.default_rng(20261217)
        ortho_qs = [
            ("XY_axial", "xy", z // 2, (z // 2, 0, 0, 1, h, w)),
            ("XZ_coronal", "xz", h // 2, (0, h // 2, 0, z, 1, w)),
            ("YZ_sagittal", "yz", w // 2, (0, 0, w // 2, z, h, 1)),
        ]
        rs = min(args.roi_size, z, h, w)
        patch_qs = [
            (
                int(rng.integers(max(1, z - rs + 1))),
                int(rng.integers(max(1, h - rs + 1))),
                int(rng.integers(max(1, w - rs + 1))),
                rs, rs, rs,
            )
            for _ in range(16)
        ]

        def box(q):
            return (slice(q[0], q[0] + q[3]), slice(q[1], q[1] + q[4]), slice(q[2], q[2] + q[5]))

        ortho_ref_sha = {name: sha256_arr(vol[box(q)]) for name, _, _, q in ortho_qs}
        patch_ref_shas = [sha256_arr(vol[box(q)]) for q in patch_qs]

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
                    patch_qs,
                    patch_ref_shas,
                    args.threads,
                    args.rounds,
                )
            )

        prealloc = np.empty_like(vol)
        nd_prealloc = default_buffer_prototype().nd_buffer.from_numpy_array(prealloc)

        for cfg_name, shard_shape, chunk_shape, cname, clevel, shuf in ZARR3_BENCHMARK_CONFIGS:
            # Clamp shard/chunk only when running on small synthetic smoke volumes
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
                prealloc.fill(0)
                zarr.open_array(str(p), mode="r").get_basic_selection(slice(None), out=nd_prealloc)
                gsha = sha256_arr(prealloc)
                if gsha != raw_sha:
                    raise RuntimeError(f"{nm} write round {r_idx} readback SHA mismatch")
                return gsha

            wr_ram = measure_verified(
                lambda: (arr := create_arr()).__setitem__(slice(None), vol),
                verify_write,
                args.rounds,
                setup=rm_zp,
            )

            def write_disk():
                disk_arr = np.fromfile(raw_file, dtype="<u2").reshape(vol.shape)
                arr_z = create_arr()
                arr_z[:] = disk_arr
                del disk_arr

            wr_e2e = measure_verified(write_disk, verify_write, args.rounds, setup=rm_zp)
            sz, fcnt = dir_stats(zp)

            def verify_full(arr, r_idx, nm=cfg_name):
                gsha = sha256_arr(arr)
                if gsha != raw_sha:
                    raise RuntimeError(f"{nm} full decode mismatch on round {r_idx}")
                return gsha

            rd_alloc = measure_verified(lambda p=zp: zarr.open_array(str(p), mode="r")[:], verify_full, args.rounds)
            arr_z = zarr.open_array(str(zp), mode="r")
            arr_z.get_basic_selection(slice(None), out=nd_prealloc)
            rd_hot = measure_verified(
                lambda az=arr_z: (az.get_basic_selection(slice(None), out=nd_prealloc), prealloc)[1],
                verify_full,
                args.rounds,
                setup=lambda: prealloc.fill(0),
            )

            ortho_out = {}
            for oname, _, _, q in ortho_qs:
                bq = box(q)
                rsha = ortho_ref_sha[oname]
                _ = arr_z[bq]

                def verify_s(got, r_idx, exp=rsha, nm=f"{cfg_name}.{oname}"):
                    g = sha256_arr(got)
                    if g != exp:
                        raise RuntimeError(f"{nm} mismatch round {r_idx}")
                    return g

                cs = measure_verified(lambda p=zp, b=bq: zarr.open_array(str(p), mode="r")[b], verify_s, args.rounds)
                hs = measure_verified(lambda az=arr_z, b=bq: az[b], verify_s, args.rounds)
                ortho_out[oname] = {
                    "cold_handle_alloc_ms_p50": cs["median_ms"],
                    "hot_handle_alloc_ms_p50": hs["median_ms"],
                }

            for q in patch_qs:
                _ = arr_z[box(q)]

            def verify_patches(patches, r_idx, nm=cfg_name):
                hcat = hashlib.sha256()
                for pi, got in enumerate(patches):
                    psha = sha256_arr(got)
                    if psha != patch_ref_shas[pi]:
                        raise RuntimeError(f"{nm} ROI #{pi} mismatch round {r_idx}")
                    hcat.update(psha.encode("ascii"))
                return hcat.hexdigest()

            pc = measure_verified(
                lambda p=zp: [zarr.open_array(str(p), mode="r")[box(q)] for q in patch_qs],
                verify_patches,
                args.rounds,
            )
            ph = measure_verified(
                lambda az=arr_z: [az[box(q)] for q in patch_qs],
                verify_patches,
                args.rounds,
            )

            row = {
                "format": cfg_name,
                "shards": list(eff_shard) if eff_shard is not None else None,
                "chunks": list(eff_chunk),
                "blosc": {"cname": cname, "clevel": clevel, "shuffle": shuf, "typesize": 2},
                "bytes": sz,
                "file_count": fcnt,
                "ratio": round(raw_bytes / sz, 4),
                "encode_ram_to_zarr_ms_p50": wr_ram["median_ms"],
                "encode_end_to_end_ms_p50": wr_e2e["median_ms"],
                "decode_end_to_end_alloc_ms_p50": rd_alloc["median_ms"],
                "decode_end_to_end_alloc_MiBs": mibs(raw_bytes, rd_alloc["median_ms"]),
                "decode_hot_handle_prealloc_ms_p50": rd_hot["median_ms"],
                "decode_hot_handle_prealloc_MiBs": mibs(raw_bytes, rd_hot["median_ms"]),
                "ortho_slices": ortho_out,
                "patch_16x": {
                    "roi_size": rs,
                    "cold_handle_alloc_total_ms_p50": pc["median_ms"],
                    "hot_handle_alloc_total_ms_p50": ph["median_ms"],
                },
                "lossless_verified": True,
            }
            rows.append(row)
            print(
                f"  {cfg_name}: {sz:,} B ({fcnt} files, {row['ratio']}x) | "
                f"wr_e2e={wr_e2e['median_ms']:.1f}ms wr_ram={wr_ram['median_ms']:.1f}ms | "
                f"rd_alloc={rd_alloc['median_ms']:.1f}ms rd_hot={rd_hot['median_ms']:.1f}ms | "
                f"XY={ortho_out['XY_axial']['hot_handle_alloc_ms_p50']:.2f}ms "
                f"XZ={ortho_out['XZ_coronal']['hot_handle_alloc_ms_p50']:.2f}ms "
                f"YZ={ortho_out['YZ_sagittal']['hot_handle_alloc_ms_p50']:.2f}ms | "
                f"16xROI hot={ph['median_ms']:.2f}ms cold={pc['median_ms']:.2f}ms"
            )
            rm_zp()

        report = {
            "generated_at": now_iso(),
            "host": {"os": platform.platform(), "cpu": platform.processor(), "python": platform.python_version()},
            "dataset": {"name": ds_name, "shape": list(vol.shape), "raw_bytes": raw_bytes, "raw_sha256": raw_sha},
            "blosc_backend": blosc_info,
            "methodology": {
                "rng_seed": 20261217,
                "rounds": args.rounds,
                "threads": args.threads,
                "roi_size": rs,
                "cold_roi_handle_boundary": "libzxdec cold 16x ROI opens 1 handle for the batch call (zxdec_volume_read_rois), whereas Zarr 3 cold 16x ROI re-opens the array per query (16 opens). Both hot 16x ROI rows reuse 1 already-open handle.",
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
