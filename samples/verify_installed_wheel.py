"""Exercise the installed ZX Codec binary with deterministic synthetic samples."""

import argparse
from base64 import b64decode
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from importlib.metadata import distribution
import json
from pathlib import Path
import platform
import re
from tempfile import TemporaryDirectory
from threading import Thread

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


def check_rasters(directory):
    rgb = np.arange(11 * 13 * 3, dtype=np.uint8).reshape(11, 13, 3)
    rgba = np.arange(11 * 13 * 4, dtype=np.uint16).reshape(11, 13, 4) * 83
    rgba[0, 0, 3] = 0
    zxi = directory / "image.zxi"
    zx.write_zxi(zxi, rgba, alpha="straight")
    exact(zx.read(zxi), rgba)

    zxil = directory / "layers.zxil"
    # ZXIL uses a shared sample depth for both layers.
    background = rgb.astype(np.uint16) * 257
    zx.write_zxil(zxil, {"Background": background, "Foreground": rgba})
    with zx.RasterReader(zxil) as layers:
        exact(layers.read(layer=0), background)
        exact(layers.read(layer=1), rgba)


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


def check_hdr_and_companion(directory):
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

    sidecar = directory / "channels.range.bin"
    names = ["Z", "N.X", "N.Y", "N.Z"]
    info = zx.build_zxf_companion(source, sidecar, channels=names)
    payload = sidecar.read_bytes()
    ranges = []

    class RangeHandler(BaseHTTPRequestHandler):
        def do_GET(self):
            match = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers.get("Range", ""))
            if self.path != "/channels" or match is None:
                self.send_error(400)
                return
            start, end = map(int, match.groups())
            if not 0 <= start <= end < len(payload):
                self.send_error(416)
                return
            content = payload[start:end + 1]
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{end}/{len(payload)}")
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            ranges.append((start, end))
            self.wfile.write(content)

        def log_message(self, *_args):
            pass

    results = {}
    with ThreadingHTTPServer(("127.0.0.1", 0), RangeHandler) as server:
        worker = Thread(target=server.serve_forever)
        worker.start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/channels"
            for selection in (["Z"], ["N.X", "N.Y", "N.Z"]):
                offset = len(ranges)
                with zx.open_zxf_companion(url, source_digest=info["source_digest"], timeout=10) as reader:
                    result = reader.read(selection, threads=2)
                    assert list(result) == selection
                    for name in selection:
                        exact(result[name], planes[name])
                    calls = ranges[offset:]
                    assert len(calls) == reader.stats["requests"] == 4, calls
                    assert calls[0] == (0, 0), calls
                    assert sum(end - start + 1 for start, end in calls) == reader.stats["payload_bytes"]
                    reader.read(selection, threads=2)
                    assert len(ranges) == offset + 4
                    results[",".join(selection)] = len(calls)
        finally:
            server.shutdown()
            worker.join()
    return results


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
    with TemporaryDirectory() as temporary:
        directory = Path(temporary)
        check_rasters(directory)
        check_reference_reads(directory)
        requests = check_hdr_and_companion(directory)
        video_bytes = check_video(directory)
    print(json.dumps({
        "version": args.version,
        "machine": machine,
        "read_write": ["ZXI", "ZXIL", "ZXF2", "ZXV1"],
        "reference_read": ["ZX-RAW", "ZX-Photo"],
        "companion_http_206_per_cold_read": requests,
        "video_batch_exact_bytes": video_bytes,
    }))


if __name__ == "__main__":
    main()
