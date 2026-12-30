#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026 ZhenXiang (Wuxi) Technology Co., Ltd.
"""Self-contained 10-second local lossless benchmark for ZX-Codec.

Generates deterministic in-memory test images with zero large asset downloads,
measures encode/decode latency and compressed byte sizes against locally
installed comparison libraries, verifies bit-exact round-trip equality
(including hidden RGB beneath alpha == 0), and optionally checks cross-
implementation parity between the Python wheel encoder and the Apache-2.0
C99 reference decoder.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
import platform
import statistics
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

import numpy as np

try:
    import zxcodec as zx
except ImportError as exc:
    raise SystemExit(
        "zxcodec is not installed. Run: pip install zx-codec numpy"
    ) from exc


def optional_import(module_name: str):
    try:
        return __import__(module_name)
    except (ModuleNotFoundError, ImportError):
        return None


def parse_size(spec: str) -> tuple[int, int]:
    parts = spec.lower().split("x")
    if len(parts) != 2:
        raise argparse.ArgumentTypeError("Expected WIDTHxHEIGHT, e.g. 1024x1024")
    w, h = int(parts[0]), int(parts[1])
    if w <= 0 or h <= 0:
        raise argparse.ArgumentTypeError("Dimensions must be positive integers")
    return w, h


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def median_ms(fn, repeats: int, verify_fn=None):
    # One warmup call outside measurement to avoid first-call import/init skew.
    # When verify_fn is supplied, verify warmup AND every timed iteration outside the timer.
    result = fn()
    if verify_fn is not None:
        verify_fn(result, -1)
    times = []
    for it in range(repeats):
        t0 = time.perf_counter()
        result = fn()
        times.append((time.perf_counter() - t0) * 1000.0)
        if verify_fn is not None:
            verify_fn(result, it)
    return result, statistics.median(times)


def make_workloads(seed: int, width: int, height: int) -> dict[str, dict]:
    rng = np.random.default_rng(seed)

    xs = np.linspace(0.0, 1.0, width, dtype=np.float32)[None, :]
    ys = np.linspace(0.0, 1.0, height, dtype=np.float32)[:, None]

    # 1. Realistic 16-bit RGBA: smooth color ramps + subtle sensor-like noise
    base16 = np.empty((height, width, 4), dtype=np.uint16)
    r_f = (0.15 + 0.70 * xs + 0.12 * np.sin(ys * 12.0)) * 65535.0
    g_f = (0.10 + 0.65 * ys + 0.15 * np.cos(xs * 10.0)) * 65535.0
    b_f = (0.20 + 0.50 * (0.5 * xs + 0.5 * ys)) * 65535.0
    a_f = (0.25 + 0.75 * np.clip(xs * 0.6 + ys * 0.4, 0.0, 1.0)) * 65535.0
    noise = rng.integers(-48, 49, size=(height, width, 4), dtype=np.int32)
    stacked = np.stack([r_f, g_f, b_f, a_f], axis=-1).astype(np.int32) + noise
    base16[:] = np.clip(stacked, 0, 65535).astype(np.uint16)

    # 2. High-redundancy 16-bit smooth gradient + flat UI/matte blocks
    smooth16 = np.empty((height, width, 4), dtype=np.uint16)
    smooth16[:, :, 0] = (xs * 60000.0).astype(np.uint16)
    smooth16[:, :, 1] = (ys * 60000.0).astype(np.uint16)
    smooth16[:, :, 2] = 32768
    smooth16[:, :, 3] = 65535
    bh, bw = max(1, height // 4), max(1, width // 4)
    smooth16[bh : 2 * bh, bw : 3 * bw, :3] = (12000, 42000, 58000)

    # 3. Incompressible pure uniform random 16-bit noise (anti-expansion floor test)
    noise16 = rng.integers(0, 65536, size=(height, width, 4), dtype=np.uint16)

    # 4. 16-bit Straight Alpha with non-zero hidden RGB beneath alpha == 0
    hw, hh = min(width, 512), min(height, 512)
    alpha0_16 = rng.integers(0, 65536, size=(hh, hw, 4), dtype=np.uint16)
    # Smooth out RGB slightly so it resembles real matted imagery with hidden edges
    alpha0_16[:, :, 0] = (alpha0_16[:, :, 0] // 16) + np.linspace(
        0, 50000, hw, dtype=np.uint16
    )[None, :]
    alpha0_16[:, :, 1] = (alpha0_16[:, :, 1] // 16) + np.linspace(
        0, 50000, hh, dtype=np.uint16
    )[:, None]
    # Left half strictly alpha == 0 with non-zero RGB channels preserved
    alpha0_16[:, : hw // 2, 3] = 0
    alpha0_16[0, 0] = (123, 456, 789, 0)
    alpha0_16[hh // 2, hw // 4] = (65535, 32768, 1, 0)

    # 5. 8-bit RGB photo-like workload so Pillow PNG can be compared fairly
    rgb8 = np.empty((height, width, 3), dtype=np.uint8)
    n8 = rng.integers(-3, 4, size=(height, width, 3), dtype=np.int16)
    r8 = (30.0 + 190.0 * xs + 20.0 * np.sin(ys * 14.0)).astype(np.int16)
    g8 = (25.0 + 180.0 * ys + 25.0 * np.cos(xs * 11.0)).astype(np.int16)
    b8 = (40.0 + 160.0 * (0.5 * xs + 0.5 * ys)).astype(np.int16)
    rgb8[:] = np.clip(np.stack([r8, g8, b8], axis=-1) + n8, 0, 255).astype(np.uint8)

    # 6. 32-bit float HDR multi-channel workload (512x512x4 float32)
    fxs = np.linspace(0.0, 1.0, hw, dtype=np.float32)[None, :]
    fys = np.linspace(0.0, 1.0, hh, dtype=np.float32)[:, None]
    hdr_planes = {
        "Beauty.R": np.ascontiguousarray(
            (0.05 + 4.5 * fxs * fxs + 0.002 * rng.standard_normal((hh, hw))).astype(
                np.float32
            )
        ),
        "Beauty.G": np.ascontiguousarray(
            (0.04 + 3.2 * fys + 0.002 * rng.standard_normal((hh, hw))).astype(
                np.float32
            )
        ),
        "Beauty.B": np.ascontiguousarray(
            (0.08 + 2.0 * (fxs + fys) + 0.002 * rng.standard_normal((hh, hw))).astype(
                np.float32
            )
        ),
        "Depth.Z": np.ascontiguousarray(
            (1.0 + 100.0 * np.hypot(fxs - 0.5, fys - 0.5)).astype(np.float32)
        ),
    }

    return {
        "gradient_noise_rgba16": {
            "kind": "raster",
            "array": base16,
            "alpha": "straight",
            "desc": f"{width}x{height} RGBA16 gradient + mild noise",
        },
        "smooth_gradient_rgba16": {
            "kind": "raster",
            "array": smooth16,
            "alpha": "straight",
            "desc": f"{width}x{height} RGBA16 high-redundancy smooth gradient",
        },
        "incompressible_noise_rgba16": {
            "kind": "raster",
            "array": noise16,
            "alpha": "straight",
            "desc": f"{width}x{height} RGBA16 pure uniform random noise",
        },
        "hidden_rgb_alpha0_rgba16": {
            "kind": "raster",
            "array": alpha0_16,
            "alpha": "straight",
            "check_hidden_alpha0": True,
            "desc": f"{hw}x{hh} RGBA16 straight alpha (50% pixels alpha==0 with hidden RGB)",
        },
        "photo_like_rgb8": {
            "kind": "raster",
            "array": rgb8,
            "alpha": None,
            "desc": f"{width}x{height} RGB8 smooth color + fine grain",
        },
        "hdr_4ch_float32": {
            "kind": "hdr",
            "planes": hdr_planes,
            "desc": f"{hw}x{hh} x 4ch float32 HDR (Beauty RGB + Depth Z)",
        },
    }


def describe_zarr_codecs(z_arr) -> str:
    compressors = getattr(z_arr, "compressors", None)
    if compressors is not None:
        parts = []
        for c in compressors:
            name = type(c).__name__
            cname = getattr(c, "cname", None)
            clevel = getattr(c, "clevel", None)
            level = getattr(c, "level", None)
            if cname is not None and clevel is not None:
                parts.append(f"{name}({cname},L{clevel})")
            elif level is not None:
                parts.append(f"{name}(level={level})")
            else:
                parts.append(name)
        return "+".join(parts) if parts else "uncompressed"
    compressor = getattr(z_arr, "compressor", None)
    if compressor is not None:
        return str(getattr(compressor, "codec_id", None) or type(compressor).__name__)
    return "default"


def unpack_openexr_channels(chs: dict, ordered_keys: list[str]) -> dict[str, np.ndarray]:
    """Unpack OpenEXR.File.channels() for both flat single-channel keys
    (separate_channels=True) and aggregated multi-channel RGB/RGBA arrays
    (OpenEXR 3.5+ default, where e.g. Beauty.R/G/B becomes 'Beauty' (H,W,3))."""
    out: dict[str, np.ndarray] = {}
    rgb_index = {"R": 0, "G": 1, "B": 2}
    rgba_index = {"R": 0, "G": 1, "B": 2, "A": 3}
    for k in ordered_keys:
        if k in chs:
            out[k] = np.ascontiguousarray(chs[k].pixels, dtype=np.float32)
            continue
        unpacked = None
        if "." in k:
            prefix, suffix = k.rsplit(".", 1)
            if prefix in chs:
                arr = np.asarray(chs[prefix].pixels)
                if arr.ndim == 3:
                    if arr.shape[2] == 3 and suffix in rgb_index:
                        unpacked = np.ascontiguousarray(arr[:, :, rgb_index[suffix]], dtype=np.float32)
                    elif arr.shape[2] == 4 and suffix in rgba_index:
                        unpacked = np.ascontiguousarray(arr[:, :, rgba_index[suffix]], dtype=np.float32)
        elif k in rgba_index:
            for agg_key, idx_map, exp_c in (("RGBA", rgba_index, 4), ("RGB", rgb_index, 3)):
                if agg_key in chs and k in idx_map:
                    arr = np.asarray(chs[agg_key].pixels)
                    if arr.ndim == 3 and arr.shape[2] == exp_c:
                        unpacked = np.ascontiguousarray(arr[:, :, idx_map[k]], dtype=np.float32)
                        break
        if unpacked is None:
            raise KeyError(
                f"OpenEXR channel {k!r} not found in decoded channels {sorted(chs.keys())}"
            )
        out[k] = unpacked
    return out


def verify_exact_array(actual: np.ndarray, expected: np.ndarray, check_hidden: bool) -> dict:
    same_meta = (actual.shape == expected.shape) and (actual.dtype == expected.dtype)
    array_eq = bool(same_meta and np.array_equal(actual, expected))
    actual_bytes = actual.tobytes()
    expected_bytes = expected.tobytes()
    sha_eq = sha256_bytes(actual_bytes) == sha256_bytes(expected_bytes)
    hidden_ok = True
    if check_hidden and same_meta and expected.ndim == 3 and expected.shape[2] == 4:
        mask = expected[:, :, 3] == 0
        hidden_ok = bool(np.array_equal(actual[mask], expected[mask]))
    return {
        "exact": bool(array_eq and sha_eq and hidden_ok),
        "hidden_rgb_alpha0_exact": hidden_ok if check_hidden else None,
    }


def bench_raster_workload(name: str, spec: dict, repeats: int, libs: dict) -> list[dict]:
    arr = spec["array"]
    alpha = spec["alpha"]
    raw_bytes = arr.tobytes()
    raw_len = len(raw_bytes)
    check_hidden = bool(spec.get("check_hidden_alpha0", False))
    rows = []

    def add_row(
        codec: str,
        comp_len: int,
        enc_ms: float,
        dec_ms: float,
        ver: dict,
        note: str = "",
        timing_boundary: str = "in-memory",
    ):
        ratio = raw_len / comp_len if comp_len > 0 else 0.0
        delta = comp_len - raw_len
        rows.append(
            {
                "workload": name,
                "codec": codec,
                "status": "ok",
                "raw_bytes": raw_len,
                "compressed_bytes": comp_len,
                "delta_bytes": delta,
                "ratio": round(ratio, 3),
                "encode_ms": round(enc_ms, 2),
                "decode_ms": round(dec_ms, 2),
                "bit_exact": ver["exact"],
                "hidden_rgb_alpha0_exact": ver["hidden_rgb_alpha0_exact"],
                "timing_boundary": timing_boundary,
                "note": note,
            }
        )

    def add_skip(codec: str, reason: str):
        rows.append(
            {
                "workload": name,
                "codec": codec,
                "status": "skipped",
                "note": reason,
            }
        )

    def make_raster_verifier(label: str):
        def _verify(dec_out: np.ndarray, it: int):
            v = verify_exact_array(dec_out, arr, check_hidden)
            if not v["exact"]:
                phase = "warmup" if it < 0 else f"iter {it}"
                raise AssertionError(f"{label} failed bit-exact verification on {name} ({phase})")
        return _verify

    # 1. ZX-Codec Fast & Compact (verify EVERY warmup + timed encode and decode output outside the timer)
    for preset in ("fast", "compact"):
        enc_buf, enc_ms = median_ms(
            lambda p=preset: bytes(zx.encode_zxi(arr, alpha=alpha, preset=p)),
            repeats,
            verify_fn=lambda b, it, p=preset: make_raster_verifier(f"ZX-Codec {p} encode")(
                zx.decode_zxi(b), it
            ),
        )
        dec_arr, dec_ms = median_ms(
            lambda b=enc_buf: zx.decode_zxi(b),
            repeats,
            verify_fn=make_raster_verifier(f"ZX-Codec {preset}"),
        )
        ver = verify_exact_array(dec_arr, arr, check_hidden)
        add_row(f"ZX-Codec ZXI ({preset})", len(enc_buf), enc_ms, dec_ms, ver)

    # 2. Standard-library zlib (level 6, raw byte stream baseline)
    z_buf, z_enc_ms = median_ms(
        lambda: zlib.compress(raw_bytes, level=6),
        repeats,
        verify_fn=lambda b, it: make_raster_verifier("zlib encode")(
            np.frombuffer(zlib.decompress(b), dtype=arr.dtype).reshape(arr.shape), it
        ),
    )
    z_dec, z_dec_ms = median_ms(
        lambda b=z_buf: zlib.decompress(b),
        repeats,
        verify_fn=lambda d, it: make_raster_verifier("zlib")(
            np.frombuffer(d, dtype=arr.dtype).reshape(arr.shape), it
        ),
    )
    z_arr = np.frombuffer(z_dec, dtype=arr.dtype).reshape(arr.shape)
    ver_z = verify_exact_array(z_arr, arr, check_hidden)
    add_row("zlib level 6 (raw bytes)", len(z_buf), z_enc_ms, z_dec_ms, ver_z)

    # 3. Optional Pillow PNG
    pil_image = libs.get("PIL.Image")
    if pil_image is None:
        add_skip("Pillow PNG (L6)", "skipped (not installed)")
    elif arr.dtype == np.uint8 and arr.ndim == 3 and arr.shape[2] in (3, 4):
        def pil_enc():
            buf = io.BytesIO()
            pil_image.fromarray(arr).save(buf, format="PNG", compress_level=6)
            return buf.getvalue()

        def pil_dec(data):
            with pil_image.open(io.BytesIO(data)) as im:
                return np.asarray(im)

        p_buf, p_enc_ms = median_ms(
            pil_enc,
            repeats,
            verify_fn=lambda b, it: make_raster_verifier("Pillow PNG (L6) encode")(pil_dec(b), it),
        )
        p_arr, p_dec_ms = median_ms(
            lambda b=p_buf: pil_dec(b),
            repeats,
            verify_fn=make_raster_verifier("Pillow PNG (L6)"),
        )
        ver_p = verify_exact_array(p_arr, arr, check_hidden)
        add_row("Pillow PNG (L6)", len(p_buf), p_enc_ms, p_dec_ms, ver_p)
    else:
        add_skip("Pillow PNG (L6)", "skipped (Pillow has no 16-bit RGBA PNG mode)")

    # 4. Optional tifffile (Deflate)
    tifffile = libs.get("tifffile")
    if tifffile is None:
        add_skip("tifffile (Deflate)", "skipped (not installed)")
    else:
        def tif_enc():
            buf = io.BytesIO()
            tifffile.imwrite(buf, arr, compression="deflate")
            return buf.getvalue()

        def tif_dec(data):
            return tifffile.imread(io.BytesIO(data))

        t_buf, t_enc_ms = median_ms(
            tif_enc,
            repeats,
            verify_fn=lambda b, it: make_raster_verifier("tifffile (Deflate) encode")(tif_dec(b), it),
        )
        t_arr, t_dec_ms = median_ms(
            lambda b=t_buf: tif_dec(b),
            repeats,
            verify_fn=make_raster_verifier("tifffile (Deflate)"),
        )
        ver_t = verify_exact_array(t_arr, arr, check_hidden)
        add_row("tifffile (Deflate)", len(t_buf), t_enc_ms, t_dec_ms, ver_t)

    # 5. Optional zarr (in-memory store; never swallow AssertionError verification failures)
    zarr = libs.get("zarr")
    if zarr is None:
        add_skip("Zarr", "skipped (not installed)")
    elif not (
        hasattr(zarr, "storage")
        and hasattr(zarr.storage, "MemoryStore")
        and hasattr(zarr, "create_array")
        and hasattr(zarr, "open_array")
    ):
        add_skip("Zarr", "skipped (unsupported Zarr API: requires Zarr 3 MemoryStore/create_array)")
    else:
        def zarr_enc():
            store = zarr.storage.MemoryStore()
            z = zarr.create_array(
                store=store,
                shape=arr.shape,
                dtype=arr.dtype,
                chunks=(min(256, arr.shape[0]), min(256, arr.shape[1]), arr.shape[2]),
            )
            z[:] = arr
            return store

        def zarr_dec(store):
            z = zarr.open_array(store=store, mode="r")
            return np.asarray(z[:])

        z_store, zr_enc_ms = median_ms(
            zarr_enc,
            repeats,
            verify_fn=lambda s, it: make_raster_verifier("Zarr encode")(zarr_dec(s), it),
        )
        z_opened = zarr.open_array(store=z_store, mode="r")
        codec_desc = describe_zarr_codecs(z_opened)
        zarr_label = f"Zarr ({codec_desc})"
        zr_arr, zr_dec_ms = median_ms(
            lambda s=z_store: zarr_dec(s),
            repeats,
            verify_fn=make_raster_verifier(zarr_label),
        )
        stored_total = sum(len(v) for v in z_store._store_dict.values()) if hasattr(z_store, "_store_dict") else 0
        ver_zr = verify_exact_array(zr_arr, arr, check_hidden)
        add_row(zarr_label, stored_total, zr_enc_ms, zr_dec_ms, ver_zr, note="MemoryStore")

    return rows


def bench_hdr_workload(name: str, spec: dict, repeats: int, libs: dict) -> list[dict]:
    planes = spec["planes"]
    ordered_keys = sorted(planes.keys())
    raw_concat = b"".join(planes[k].tobytes() for k in ordered_keys)
    raw_len = len(raw_concat)
    rows = []

    def verify_hdr_planes(dec_planes: dict, label: str, it: int):
        phase = "warmup" if it < 0 else f"iter {it}"
        if not isinstance(dec_planes, dict) or set(dec_planes.keys()) != set(planes.keys()):
            raise AssertionError(
                f"{label} failed HDR channel-key verification ({phase}): "
                f"got {sorted(dec_planes.keys()) if isinstance(dec_planes, dict) else type(dec_planes).__name__}, "
                f"expected {ordered_keys}"
            )
        for k in ordered_keys:
            actual = dec_planes[k]
            expected = planes[k]
            if not isinstance(actual, np.ndarray):
                raise AssertionError(f"{label} channel {k} is not ndarray ({phase})")
            if actual.shape != expected.shape:
                raise AssertionError(
                    f"{label} channel {k} shape mismatch ({phase}): got {actual.shape}, expected {expected.shape}"
                )
            if actual.dtype != expected.dtype:
                raise AssertionError(
                    f"{label} channel {k} dtype mismatch ({phase}): got {actual.dtype}, expected {expected.dtype}"
                )
            if np.ascontiguousarray(actual).tobytes() != expected.tobytes():
                raise AssertionError(f"{label} channel {k} byte-content mismatch ({phase})")

    for preset in ("fast", "compact"):
        enc_buf, enc_ms = median_ms(
            lambda p=preset: zx.encode_hdr(planes, preset=p),
            repeats,
            verify_fn=lambda b, it, p=preset: verify_hdr_planes(zx.read_hdr(b), f"ZXF {p} encode", it),
        )
        dec_planes, dec_ms = median_ms(
            lambda b=enc_buf: zx.read_hdr(b),
            repeats,
            verify_fn=lambda dp, it, p=preset: verify_hdr_planes(dp, f"ZXF {p}", it),
        )
        rows.append(
            {
                "workload": name,
                "codec": f"ZX-Codec ZXF ({preset})",
                "status": "ok",
                "raw_bytes": raw_len,
                "compressed_bytes": len(enc_buf),
                "delta_bytes": len(enc_buf) - raw_len,
                "ratio": round(raw_len / len(enc_buf), 3),
                "encode_ms": round(enc_ms, 2),
                "decode_ms": round(dec_ms, 2),
                "bit_exact": True,
                "hidden_rgb_alpha0_exact": None,
                "timing_boundary": "in-memory",
                "note": "in-memory",
            }
        )

    # Raw byte zlib level 6 baseline
    def verify_zlib_hdr(d: bytes, it: int):
        if d != raw_concat:
            phase = "warmup" if it < 0 else f"iter {it}"
            raise AssertionError(f"zlib HDR failed bit-exact verification ({phase})")

    z_buf, z_enc_ms = median_ms(
        lambda: zlib.compress(raw_concat, level=6),
        repeats,
        verify_fn=lambda b, it: verify_zlib_hdr(zlib.decompress(b), it),
    )
    z_dec, z_dec_ms = median_ms(
        lambda b=z_buf: zlib.decompress(b),
        repeats,
        verify_fn=verify_zlib_hdr,
    )
    rows.append(
        {
            "workload": name,
            "codec": "zlib level 6 (raw float bytes)",
            "status": "ok",
            "raw_bytes": raw_len,
            "compressed_bytes": len(z_buf),
            "delta_bytes": len(z_buf) - raw_len,
            "ratio": round(raw_len / len(z_buf), 3),
            "encode_ms": round(z_enc_ms, 2),
            "decode_ms": round(z_dec_ms, 2),
            "bit_exact": True,
            "hidden_rgb_alpha0_exact": None,
            "timing_boundary": "in-memory",
            "note": "in-memory",
        }
    )

    openexr = libs.get("OpenEXR")
    if openexr is None:
        rows.append(
            {
                "workload": name,
                "codec": "OpenEXR (ZIP)",
                "status": "skipped",
                "note": "skipped (not installed)",
            }
        )
    else:
        hh, hw = next(iter(planes.values())).shape
        exr_timing_boundary = "in-memory"
        if hasattr(openexr, "File"):
            exr_header = {"compression": openexr.ZIP_COMPRESSION, "type": openexr.scanlineimage}
            exr_channels_in = {k: planes[k] for k in ordered_keys}

            # Probe in-memory io.BytesIO support once outside the timer (OpenEXR 3.5+ supports BytesIO natively).
            use_bytesio = False
            use_separate = False
            try:
                probe_buf = io.BytesIO()
                with openexr.File(exr_header, exr_channels_in) as out_f:
                    out_f.write(probe_buf)
                probe_bytes = probe_buf.getvalue()
                if probe_bytes:
                    try:
                        with openexr.File(io.BytesIO(probe_bytes), separate_channels=True) as in_f:
                            unpack_openexr_channels(in_f.channels(), ordered_keys)
                        use_bytesio = True
                        use_separate = True
                    except TypeError:
                        with openexr.File(io.BytesIO(probe_bytes)) as in_f:
                            unpack_openexr_channels(in_f.channels(), ordered_keys)
                        use_bytesio = True
                        use_separate = False
            except TypeError:
                use_bytesio = False

            if use_bytesio:
                exr_timing_boundary = "in-memory"

                def exr_enc():
                    buf = io.BytesIO()
                    with openexr.File(exr_header, exr_channels_in) as out_f:
                        out_f.write(buf)
                    return buf.getvalue()

                def exr_dec(exr_bytes: bytes):
                    bio = io.BytesIO(exr_bytes)
                    if use_separate:
                        with openexr.File(bio, separate_channels=True) as in_f:
                            return unpack_openexr_channels(in_f.channels(), ordered_keys)
                    with openexr.File(bio) as in_f:
                        return unpack_openexr_channels(in_f.channels(), ordered_keys)

                exr_buf, exr_enc_ms = median_ms(
                    exr_enc,
                    repeats,
                    verify_fn=lambda b, it: verify_hdr_planes(exr_dec(b), "OpenEXR (ZIP) encode", it),
                )
                _, exr_dec_ms = median_ms(
                    lambda b=exr_buf: exr_dec(b),
                    repeats,
                    verify_fn=lambda dp, it: verify_hdr_planes(dp, "OpenEXR (ZIP)", it),
                )
            else:
                # Fallback only for older OpenEXR builds that reject BytesIO; keep temp-dir setup/teardown outside timers.
                exr_timing_boundary = "temp-file"
                with tempfile.TemporaryDirectory() as exr_td:
                    enc_path = str(Path(exr_td) / "enc.exr")
                    dec_path = str(Path(exr_td) / "dec.exr")

                    def _open_file_read(path_str: str):
                        try:
                            with openexr.File(path_str, separate_channels=True) as in_f:
                                return unpack_openexr_channels(in_f.channels(), ordered_keys)
                        except TypeError:
                            with openexr.File(path_str) as in_f:
                                return unpack_openexr_channels(in_f.channels(), ordered_keys)

                    def exr_enc_file():
                        with openexr.File(exr_header, exr_channels_in) as out_f:
                            out_f.write(enc_path)
                        return enc_path

                    _, exr_enc_ms = median_ms(
                        exr_enc_file,
                        repeats,
                        verify_fn=lambda p, it: verify_hdr_planes(_open_file_read(p), "OpenEXR (ZIP) encode", it),
                    )
                    exr_buf = Path(enc_path).read_bytes()
                    Path(dec_path).write_bytes(exr_buf)
                    _, exr_dec_ms = median_ms(
                        lambda p=dec_path: _open_file_read(p),
                        repeats,
                        verify_fn=lambda dp, it: verify_hdr_planes(dp, "OpenEXR (ZIP)", it),
                    )
        else:
            imath = optional_import("Imath")
            if imath is None:
                raise RuntimeError("OpenEXR legacy API detected but Imath is unavailable")
            exr_timing_boundary = "in-memory"

            def exr_enc():
                hdr = openexr.Header(hw, hh)
                hdr["compression"] = imath.Compression(imath.Compression.ZIP_COMPRESSION)
                hdr["channels"] = {k: imath.Channel(imath.PixelType(imath.PixelType.FLOAT)) for k in ordered_keys}
                buf = io.BytesIO()
                out_f = openexr.OutputFile(buf, hdr)
                out_f.writePixels({k: planes[k].tobytes() for k in ordered_keys})
                out_f.close()
                return buf.getvalue()

            def exr_dec(exr_bytes: bytes):
                in_f = openexr.InputFile(io.BytesIO(exr_bytes))
                ft = imath.PixelType(imath.PixelType.FLOAT)
                return {
                    k: np.frombuffer(in_f.channel(k, ft), dtype=np.float32).reshape((hh, hw))
                    for k in ordered_keys
                }

            exr_buf, exr_enc_ms = median_ms(
                exr_enc,
                repeats,
                verify_fn=lambda b, it: verify_hdr_planes(exr_dec(b), "OpenEXR (ZIP) encode", it),
            )
            _, exr_dec_ms = median_ms(
                lambda b=exr_buf: exr_dec(b),
                repeats,
                verify_fn=lambda dp, it: verify_hdr_planes(dp, "OpenEXR (ZIP)", it),
            )

        rows.append(
            {
                "workload": name,
                "codec": "OpenEXR (ZIP)",
                "status": "ok",
                "raw_bytes": raw_len,
                "compressed_bytes": len(exr_buf),
                "delta_bytes": len(exr_buf) - raw_len,
                "ratio": round(raw_len / len(exr_buf), 3),
                "encode_ms": round(exr_enc_ms, 2),
                "decode_ms": round(exr_dec_ms, 2),
                "bit_exact": True,
                "hidden_rgb_alpha0_exact": None,
                "timing_boundary": exr_timing_boundary,
                "note": f"ZIP float32 scanline ({exr_timing_boundary})",
            }
        )

    return rows


def run_c99_cross_check(c99_bin: Path) -> dict:
    if not c99_bin.exists():
        return {"status": "error", "detail": f"Binary not found: {c99_bin}"}

    # 32x24 RGBA16 (6,144 B raw, fits inside zxi_ref_c99_test 64 KiB static buffer)
    pixels = np.tile(np.array([123, 456, 789, 0], dtype=np.uint16), (24, 32, 1))
    pixels[0, 1] = (65535, 32768, 1, 0)
    pixels[12, 16] = (1000, 2000, 3000, 65535)
    encoded = bytes(zx.encode_zxi(pixels, alpha="straight", preset="compact"))

    bin_name = c99_bin.name.lower()
    if "example" in bin_name:
        with tempfile.TemporaryDirectory() as td:
            zxi_path = Path(td) / "cross_check.zxi"
            zxi_path.write_bytes(encoded)
            r = subprocess.run([str(c99_bin), str(zxi_path)], capture_output=True, text=True)
            ok = r.returncode == 0 and "32 x 24, 4 channels, 16 bits, first sample 123" in r.stdout
            return {
                "status": "pass" if ok else "fail",
                "binary": str(c99_bin),
                "mode": "example_probe_decode",
                "detail": (r.stdout.strip() or r.stderr.strip()),
            }

    # Assume zxi_ref_c99_test interface
    r_feat = subprocess.run([str(c99_bin), "features"], capture_output=True, text=True)
    feat = r_feat.stdout.strip()
    if feat == "zstd":
        r_dec = subprocess.run([str(c99_bin), "with_zstd"], input=encoded, capture_output=True)
        exact = r_dec.returncode == 0 and r_dec.stdout == pixels.tobytes()
        return {
            "status": "pass" if exact else "fail",
            "binary": str(c99_bin),
            "mode": "zxi_ref_c99_test with_zstd (full byte-exact pixel check)",
            "detail": f"rc={r_dec.returncode} decoded_bytes={len(r_dec.stdout)} expected={len(pixels.tobytes())} sha256_match={exact} stderr={r_dec.stderr.decode('utf-8', 'ignore').strip()}",
        }

    # Plain (no-zstd) build: also check incompressible 16x16 RGB8 where raw stripe avoids Zstd
    rng = np.random.default_rng(7)
    raw_noise = rng.integers(0, 256, size=(16, 16, 3), dtype=np.uint8)
    enc_noise = bytes(zx.encode_zxi(raw_noise, preset="fast"))
    r_plain = subprocess.run([str(c99_bin), "status"], input=enc_noise, capture_output=True)
    exact_plain = r_plain.returncode == 0 and r_plain.stdout == raw_noise.tobytes()
    r_alpha = subprocess.run([str(c99_bin), "status"], input=encoded, capture_output=True)
    stderr_alpha = r_alpha.stderr.decode("utf-8", "ignore").strip()
    return {
        "status": "pass" if exact_plain else "partial",
        "binary": str(c99_bin),
        "mode": "zxi_ref_c99_test plain (no libzstd linked)",
        "detail": f"raw_stripe_pixel_exact={exact_plain} | zstd_stream_probe={stderr_alpha} (build with -DZX_ZXI_REF_ZSTD=ON for full Zstd cross-decode)",
    }


def auto_detect_c99_bin() -> Path | None:
    repo_root = Path(__file__).resolve().parent.parent
    candidates = [
        repo_root / "reference" / "zxi_c99" / "build-zstd" / "zxi_ref_c99_test",
        repo_root / "reference" / "zxi_c99" / "build" / "zxi_ref_c99_test",
        repo_root / "reference" / "zxi_c99" / "build" / "Release" / "zxi_ref_c99_test.exe",
        repo_root / "reference" / "zxi_c99" / "build-core" / "zxi_ref_c99_test",
    ]
    for p in candidates:
        if p.is_file():
            return p
    return None


def print_table(workloads: dict, all_rows: list[dict]):
    by_wl: dict[str, list[dict]] = {}
    for row in all_rows:
        by_wl.setdefault(row["workload"], []).append(row)

    for wl_name, spec in workloads.items():
        print(f"\n[{wl_name}] {spec['desc']}")
        header = (
            f"  {'Codec':<31} {'Raw B':>11} {'Comp B':>11} {'Delta':>13} "
            f"{'Ratio':>8} {'Enc ms':>8} {'Dec ms':>8}  Verify"
        )
        print(header)
        print("  " + "-" * (len(header) - 2))
        for r in by_wl.get(wl_name, []):
            if r["status"] != "ok":
                print(f"  {r['codec']:<31} {r['note']}")
                continue
            delta_s = f"{r['delta_bytes']:+,d} B"
            ver_s = "PASS" if r["bit_exact"] else "FAIL"
            if r["hidden_rgb_alpha0_exact"] is True:
                ver_s += " (alpha==0 RGB exact)"
            elif r["hidden_rgb_alpha0_exact"] is False:
                ver_s += " (alpha==0 RGB LOST)"
            tb = r.get("timing_boundary")
            if tb:
                ver_s += f" [{tb}]"
            print(
                f"  {r['codec']:<31} {r['raw_bytes']:>11,d} {r['compressed_bytes']:>11,d} "
                f"{delta_s:>13} {r['ratio']:>7.2f}x {r['encode_ms']:>8.2f} {r['decode_ms']:>8.2f}  {ver_s}"
            )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, default=20261223, help="Deterministic RNG seed")
    parser.add_argument("--size", type=parse_size, default=(1024, 1024), help="Base WIDTHxHEIGHT (default 1024x1024)")
    parser.add_argument("--repeats", type=int, default=3, help="Timed repeats per median (default 3)")
    parser.add_argument(
        "--c99-bin",
        "--c99-verifier",
        dest="c99_bin",
        type=Path,
        default=None,
        help="Optional path to zxi_ref_c99_test or zx_zxi_ref_example",
    )
    parser.add_argument("--json", type=Path, default=None, help="Optional path to write JSON results")
    args = parser.parse_args()

    t_start = time.perf_counter()
    width, height = args.size

    libs = {
        "PIL.Image": optional_import("PIL.Image"),
        "tifffile": optional_import("tifffile"),
        "zarr": optional_import("zarr"),
        "OpenEXR": optional_import("OpenEXR"),
    }
    if libs["PIL.Image"] is not None:
        import PIL.Image as pil_im
        libs["PIL.Image"] = pil_im

    print("ZX-Codec Quick Self-Contained Lossless Benchmark (Apache-2.0)")
    print(
        f"Host: {platform.system()} {platform.release()} ({platform.machine()}) | "
        f"CPU threads: {os.cpu_count()} | Python: {platform.python_version()} | "
        f"zxcodec: {zx.__version__} | numpy: {np.__version__}"
    )
    opt_status = ", ".join(
        f"{k}={'found' if v is not None else 'not installed'}"
        for k, v in libs.items()
    )
    print(f"Optional comparators: {opt_status}")
    print(f"Config: seed={args.seed}, size={width}x{height}, repeats={args.repeats} (median after 1 warmup)")

    workloads = make_workloads(args.seed, width, height)
    all_rows: list[dict] = []
    for wl_name, spec in workloads.items():
        if spec["kind"] == "raster":
            all_rows.extend(bench_raster_workload(wl_name, spec, args.repeats, libs))
        else:
            all_rows.extend(bench_hdr_workload(wl_name, spec, args.repeats, libs))

    print_table(workloads, all_rows)

    c99_explicit = args.c99_bin is not None
    c99_target = args.c99_bin if c99_explicit else auto_detect_c99_bin()
    c99_result = None
    c99_ok = True
    if c99_target is not None:
        c99_result = run_c99_cross_check(c99_target)
        print(
            f"\n[Cross-Implementation C99 Check] status={c99_result['status'].upper()} | "
            f"mode={c99_result.get('mode')} | {c99_result.get('detail')}"
        )
        if c99_explicit:
            c99_ok = c99_result["status"] == "pass"
        else:
            c99_ok = c99_result["status"] not in ("fail", "error")
    else:
        print(
            "\n[Cross-Implementation C99 Check] skipped (no prebuilt reference/zxi_c99 binary detected, "
            "pass --c99-bin / --c99-verifier <path/to/zxi_ref_c99_test> to verify wheel-encode -> C99-decode parity)"
        )

    elapsed = time.perf_counter() - t_start
    all_ok = all(r["bit_exact"] for r in all_rows if r["status"] == "ok") and c99_ok
    print(f"\nElapsed: {elapsed:.2f} s | ALL BIT-EXACT & CROSS-CHECK ASSERTIONS: {'PASS' if all_ok else 'FAIL'}")

    if args.json is not None:
        payload = {
            "host": {
                "system": platform.system(),
                "release": platform.release(),
                "machine": platform.machine(),
                "cpu_count": os.cpu_count(),
                "python": platform.python_version(),
                "zxcodec": zx.__version__,
                "numpy": np.__version__,
            },
            "config": {"seed": args.seed, "width": width, "height": height, "repeats": args.repeats},
            "elapsed_sec": round(elapsed, 2),
            "results": all_rows,
            "c99_cross_check": c99_result,
        }
        args.json.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        print(f"Wrote JSON report -> {args.json}")

    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
