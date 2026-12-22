"""Exercise the installed ZX-Codec public wheel with deterministic synthetic samples."""

import argparse
from base64 import b64decode
import importlib
from importlib.metadata import distribution
import json
from pathlib import Path
import platform
from tempfile import TemporaryDirectory

import numpy as np
import pyzx
import zxcodec as zx


# A synthetic 64x1 Bayer row with one nonzero Rice-coded sample. The encoder
# fixture wrote a v3 archive with sample 1 equal to 16384.
RAW_FIXTURE = (
    "WlhSVwMAUABAAAAAAQAAAAEQAQAAAQECIAAAAAEAAAAcAAAAAAAAAAAAAAAAAAAAAAAAAE0A"
    "AAAAAAAAAAAAAAAAAAAAAAAA//8AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "TQAAAAAIAQAAAAADBAgQIECAAAECBAgQIECAAAECBAgQIECAAAECBAgQIECAAAECBAgQIECA"
    "AAECBAgQIECAAAECBAgQIECAAAECBAgQIEAA"
)

# ZXP1 from a synthetic 32x24 RGB (96, 144, 48) PPM, encoded at quality 86.
PHOTO_FIXTURE = (
    "WlhQMQIIAwAFICAAAAAYAAAAYAAAAAAAAAAIACAAAAAAAIAAAAAAAAAAAAABAAAAAAAAAAAA"
    "AAEAIACrHQwMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA6x4NAJ8uAQCfLgEAny4B"
    "AKUWAQClFgEApRYBAKUWAQAAAAAAAgAAAJ4BAQAAAAAAAAAAAAABAAIAqx0MDAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAOseDQCfLgEAny4BAJ8uAQClFgEApRYBAKUWAQClFgEA"
    "AAAAAAEAAAATAQAAAAAAAAAAAAABAAQAqx0MDAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAOseDQCfLgEAny4BAJ8uAQClFgEApRYBAKUWAQClFgEAAAAAAAEAAAAjAAAAAA=="
)

DENIED_COMMERCIAL_SYMBOLS = (
    "build_zxf_companion",
    "open_zxf_companion",
    "ZXKVOffloadStore",
    "KVCacheReader",
    "LatentReader",
    "encode_kv_cache_bytes",
    "write_kv_cache",
    "read_kv_cache",
    "write_latent",
    "read_latent",
    "CloudBillingProfile",
    "CLOUD_PROFILES",
    "TransferCostEstimate",
    "estimate_transfer_cost",
    "get_cloud_profile",
    "LMCacheZXBackendAdapter",
    "VLLMZXConnectorPrototype",
    "compute_prefix_chunk_hashes",
    "write_volume",
    "encode_volume",
    "VolumeWriter",
    "write_raw",
    "encode_raw",
    "RawWriter",
)

DENIED_COMMERCIAL_MODULES = (
    "_companion",
    "_sparse_cache",
    "_latent",
    "kv_offload",
    "_commercial_hooks",
    "_kv_native",
)


def exact(actual, expected):
    assert actual.shape == expected.shape
    assert actual.dtype == expected.dtype
    np.testing.assert_array_equal(actual.tobytes(), expected.tobytes())


def check_install(version, architecture):
    wheel = distribution("zx-codec")
    assert wheel.version == zx.__version__ == version
    assert zx is pyzx
    installed_module = Path(wheel.locate_file("zxcodec/__init__.py")).resolve()
    assert installed_module == Path(zx.__file__).resolve()
    machine = platform.machine().lower()
    actual_architecture = {"amd64": "x64", "x86_64": "x64", "aarch64": "arm64"}.get(machine, machine)
    assert actual_architecture == architecture, (machine, architecture)
    return machine


def check_commercial_isolation():
    for symbol in DENIED_COMMERCIAL_SYMBOLS:
        assert not hasattr(zx, symbol), f"Commercial or excluded symbol exposed: {symbol}"
        assert symbol not in zx.__all__, f"Commercial or excluded symbol in __all__: {symbol}"
    for mod_name in DENIED_COMMERCIAL_MODULES:
        for prefix in ("zxcodec.", "pyzx."):
            target = prefix + mod_name
            try:
                importlib.import_module(target)
            except ModuleNotFoundError as exc:
                assert exc.name == target, (target, exc.name)
            else:
                raise AssertionError(f"Excluded commercial module was importable: {target}")
    assert zx.VolumeReader is not None
    assert zx.RawReader is not None


def check_rasters(directory):
    rgb = np.arange(11 * 13 * 3, dtype=np.uint8).reshape(11, 13, 3)
    rgba = np.arange(11 * 13 * 4, dtype=np.uint16).reshape(11, 13, 4) * 83
    rgba[0, 0, 3] = 0
    zxi = directory / "image.zxi"
    zx.write_zxi(zxi, rgba, alpha="straight")
    exact(zx.read(zxi), rgba)
    exact(zx.decode_zxi(zx.encode_zxi(rgba, alpha="straight")), rgba)

    zxil = directory / "layers.zxil"
    # ZXIL uses a shared sample depth for both layers.
    background = rgb.astype(np.uint16) * 257
    zx.write_zxil(zxil, {"Background": background, "Foreground": rgba})
    with zx.RasterReader(zxil) as layers:
        exact(layers.read(layer=0), background)
        exact(layers.read(layer=1), rgba)
    exact(zx.read_roi(zxil, 2, 1, 7, 5, layer=0), background[1:6, 2:9])

    stream_path = directory / "stream.zxil"
    with zx.ZXILStreamWriter(stream_path, 13, channels=3, expected_height=11) as writer:
        writer.append_rows(rgb[:5])
        writer.append_rows(rgb[5:])
    exact(zx.read(stream_path), rgb)


def check_reference_reads(directory):
    raw = directory / "bayer.zxrw"
    raw.write_bytes(b64decode(RAW_FIXTURE))
    expected = np.zeros((1, 64), dtype=np.uint16)
    expected[0, 1] = 16384
    assert zx.probe(raw)["format"] == "ZXRW"
    exact(zx.read_raw(raw), expected)

    photo = directory / "photo.zxp"
    photo.write_bytes(b64decode(PHOTO_FIXTURE))
    assert zx.probe(photo)["format"] == "ZXP1"
    rgb16 = np.array([24672, 37008, 12336], dtype=np.uint16)
    exact(zx.imread(photo), np.broadcast_to(rgb16, (24, 32, 3)))


def check_hdr(directory):
    samples = np.arange(67 * 35, dtype=np.float32).reshape(67, 35) / 16
    planes = {
        "Beauty.R": samples.astype(np.float16),
        "Z": samples + 2,
        "N.X": -samples,
        "N.Y": samples / 2,
        "N.Z": samples / 4,
    }
    source = directory / "channels.zxf"
    zx.write_hdr(source, planes)
    assert zx.probe(source)["format"] == "ZXF2"
    decoded = zx.read_hdr(source)
    assert decoded.keys() == planes.keys()
    for name, expected in planes.items():
        exact(decoded[name], expected)

    encoded = zx.encode_hdr({"Z": planes["Z"]})
    exact(zx.read_hdr(encoded)["Z"], planes["Z"])
    return sorted(planes)


def check_video(directory):
    width, height = 13, 9
    shape = (6, 4, height, width)
    rng = np.random.default_rng(17)
    left = rng.integers(0, 65536, shape, dtype=np.uint16)
    right = rng.integers(0, 65536, shape, dtype=np.uint16)
    paths = (directory / "left.zxv1", directory / "right.zxv1")
    for path, frames in zip(paths, (left, right), strict=True):
        zx.write_video(path, frames.reshape(len(frames), -1), width=width, height=height,
                       pix_fmt="gbrap16le", alpha_mode="straight")
    with (zx.VideoReader(paths[0]) as a, zx.VideoReader(paths[1]) as b,
          zx.VideoBatch(workers=4) as batch):
        exact(np.stack(a.read_frame(5)), left[5])
        frames = [5, 1, 5, 0]
        out = np.empty((len(frames), *shape[1:]), dtype=np.uint16)
        assert a.read_frames(frames, out=out, workers=2) is out
        exact(out, left[frames])

        pairs = [(5, 1), (0, 2), (5, 1)]
        expected = np.stack([frame for i, j in pairs for frame in (left[i], right[j])])
        out = np.empty(*batch.output_shape((a, b), len(expected)))
        assert batch.read_synchronized((a, b), pairs, out=out) is out
        exact(out, expected)
        return out.nbytes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("architecture", choices=("x64", "arm64"))
    args = parser.parse_args()
    machine = check_install(args.version, args.architecture)
    check_commercial_isolation()
    with TemporaryDirectory() as temporary:
        directory = Path(temporary)
        check_rasters(directory)
        check_reference_reads(directory)
        hdr_channels = check_hdr(directory)
        video_bytes = check_video(directory)
    print(json.dumps({
        "version": args.version,
        "machine": machine,
        "read_write": ["ZXI", "ZXIL", "ZXF2", "ZXV1"],
        "reference_read": ["ZX-RAW", "ZX-Photo"],
        "reader_symbols_verified": ["RawReader", "VolumeReader"],
        "hdr_channels": hdr_channels,
        "video_batch_exact_bytes": video_bytes,
        "commercial_isolation": "verified",
    }))


if __name__ == "__main__":
    main()
