"""Offline node and workflow checks using the native zx-codec wheel."""
from __future__ import annotations

from base64 import b64decode
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import importlib.util
import json
import os
from pathlib import Path
import re
import sys
from threading import Thread

import numpy as np
import pytest
import torch
import zxcodec

# ZXP1 from a synthetic 32x24 RGB (96, 144, 48) PPM, matching samples/verify_installed_wheel.py.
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


PACKAGE_PATH = Path(__file__).resolve().parent
PACKAGE_SPEC = importlib.util.spec_from_file_location(
    "ComfyUI_ZX_Codec", PACKAGE_PATH / "__init__.py",
    submodule_search_locations=[str(PACKAGE_PATH)],
)
assert PACKAGE_SPEC is not None and PACKAGE_SPEC.loader is not None
PACKAGE = importlib.util.module_from_spec(PACKAGE_SPEC)
sys.modules[PACKAGE_SPEC.name] = PACKAGE
PACKAGE_SPEC.loader.exec_module(PACKAGE)
NODES = PACKAGE.NODE_CLASS_MAPPINGS


@pytest.fixture(autouse=True)
def local_comfy_output(monkeypatch, tmp_path):
    # Supply the host output directory without starting ComfyUI. All SDK and
    # encoder calls still use the real zx-codec wheel.
    monkeypatch.setattr(PACKAGE.nodes, "_default_output_dir", lambda: tmp_path)


def test_node_registration_and_wheel():
    expected = {
        "ZXSaveImage", "ZXLoadImage", "ZXSaveLayeredPhotoshop", "ZXSaveBlenderHDR",
        "ZXLoadBlenderHDR", "ZXSaveResolveVideo", "ZXLoadVideoFrames", "ZXLoadRemoteImage",
    }
    assert zxcodec.__name__ == "zxcodec"
    assert zxcodec.__version__ == PACKAGE.__version__
    assert set(NODES) == set(PACKAGE.NODE_DISPLAY_NAME_MAPPINGS) == expected
    for node in NODES.values():
        assert callable(getattr(node(), node.FUNCTION))
        required = node.INPUT_TYPES()["required"]
        assert required
        if "threads" in required:
            assert required["threads"] == ("INT", {"default": 4, "min": 0, "max": 64})
        assert len(node.RETURN_NAMES) == len(node.RETURN_TYPES)


@pytest.mark.parametrize(("bit_depth", "dtype"), [("8-bit", np.uint8), ("16-bit", np.uint16)])
def test_zxi_rgb_and_rgba_roundtrip(bit_depth, dtype):
    scale = np.iinfo(dtype).max
    rng = np.random.default_rng(71)
    samples = rng.integers(0, scale + 1, (2, 24, 32, 3), dtype=dtype)
    alpha = rng.integers(0, scale + 1, (1, 24, 32), dtype=dtype)
    alpha[:, :2, :2] = 0  # RGB hidden under transparent pixels must survive.
    images = torch.from_numpy(samples.astype(np.float32) / scale)
    input_masks = 1.0 - torch.from_numpy(alpha.astype(np.float32) / scale)
    save, load = NODES["ZXSaveImage"](), NODES["ZXLoadImage"]()

    rgb_files = json.loads(save.save(images, "rgb", bit_depth, "fast", 0)[0])
    rgba_files = json.loads(save.save(images, "rgba", bit_depth, "compact", 8, input_masks)[0])
    assert len(rgb_files) == len(rgba_files) == 2
    for i, (rgb, rgba) in enumerate(zip(rgb_files, rgba_files)):
        assert Path(rgba["path"]).stat().st_size == rgba["bytes"]
        assert Path(rgb["path"]).name == f"rgb_{i + 1:05d}.zxi"
        zxcodec.verify(rgba["path"], threads=2)
        np.testing.assert_array_equal(zxcodec.read(rgb["path"]), samples[i])
        expected = np.concatenate((samples[i], alpha[0, ..., None]), axis=-1)
        np.testing.assert_array_equal(zxcodec.read(rgba["path"]), expected)
        pixels, mask, info = load.load(rgba["path"], threads=2)
        torch.testing.assert_close(pixels, images[i:i + 1], rtol=0, atol=0)
        torch.testing.assert_close(mask, input_masks, rtol=0, atol=0)
        assert json.loads(info)["width"] == 32
        cropped, direct_alpha, _ = load.load(
            rgba["path"], roi_xywh="2,3,13,12", invert_alpha_to_mask=False,
        )
        assert torch.equal(cropped, images[i:i + 1, 3:15, 2:15])
        assert torch.equal(direct_alpha, torch.from_numpy(alpha[:, 3:15, 2:15].astype(np.float32) / scale))
        _, empty_mask, _ = load.load(rgb["path"])
        assert torch.count_nonzero(empty_mask) == 0


@pytest.mark.parametrize("include_preview", [False, True])
def test_layered_zxil_roundtrip(include_preview):
    layer_images = torch.zeros((3, 270, 520, 3))
    layer_images[0, ..., 0] = 1
    layer_images[1, ..., 1] = 1
    layer_images[2, ..., 2] = 1
    masks = torch.zeros((3, 270, 520))
    masks[1] = 0.5
    masks[2] = 1
    names = "Background,主角,Rim"
    leaf, size = NODES["ZXSaveLayeredPhotoshop"]().save_layered(
        layer_images, layer_names_csv=names, tile_size=256, preset="compact",
        include_composite_preview=include_preview, threads=2, layer_masks=masks,
    )
    assert Path(leaf).stat().st_size == size
    zxcodec.verify(leaf, threads=2)
    with zxcodec.RasterReader(leaf) as reader:
        assert reader.layer_count == 3 and reader.has_preview is include_preview
        layer = reader.read(layer=1)
        assert tuple(layer[0, 0]) == (0, 65535, 0, 32768)
    load = NODES["ZXLoadImage"]()
    selected, mask, info_json = load.load(leaf, layer_index=1, threads=2)
    assert torch.equal(selected, layer_images[1:2])
    torch.testing.assert_close(mask, masks[1:2], rtol=0, atol=1 / 65535)
    assert "主角" in info_json

    composite, roi_mask, _ = load.load(leaf, pyramid_level=1, roi_xywh="3,4,19,17", threads=2)
    expected = torch.tensor([0.5, 0.5, 0.0] if include_preview else [1.0, 0.0, 0.0])
    assert composite.shape == (1, 17, 19, 3)
    torch.testing.assert_close(composite, expected.expand_as(composite), rtol=0, atol=1 / 65535)
    assert torch.count_nonzero(roi_mask) == 0


def test_layered_preserves_repeated_names():
    layers = torch.rand((2, 32, 32, 3), generator=torch.Generator().manual_seed(6))
    file_path, _ = NODES["ZXSaveLayeredPhotoshop"]().save_layered(
        layers, layer_names_csv="Same,Same", include_composite_preview=False,
    )
    with zxcodec.RasterReader(file_path) as reader:
        assert reader.layer_count == 2
        assert not reader.has_preview
    assert json.dumps(zxcodec.probe(file_path)).count("Same") == 2


@pytest.mark.parametrize(("precision", "numpy_dtype"), [("FP16", np.float16), ("FP32", np.float32)])
def test_zxf_beauty_depth_normal_alpha(precision, numpy_dtype):
    rng = np.random.default_rng(13)
    beauty = rng.uniform(-0.5, 8.5, (1, 29, 32, 3)).astype(np.float32)
    depth = rng.uniform(8, 98, (1, 29, 32)).astype(np.float32)
    normals = rng.uniform(-1, 1, beauty.shape).astype(np.float32)
    mask = rng.uniform(0, 1, depth.shape).astype(np.float32)
    save, load = NODES["ZXSaveBlenderHDR"](), NODES["ZXLoadBlenderHDR"]()
    path, size = save.save_hdr(
        torch.from_numpy(beauty), precision=precision, preset="Compact" if precision == "FP16" else "Fast",
        threads=2, alpha_mask=torch.from_numpy(mask), depth_map=torch.from_numpy(depth),
        normal_map=torch.from_numpy(normals),
    )
    assert Path(path).stat().st_size == size
    zxcodec.verify(path, threads=2)
    planes = zxcodec.read_hdr(path, threads=2)
    for index, channel in enumerate(("Normal.X", "Normal.Y", "Normal.Z")):
        np.testing.assert_array_equal(planes[channel], normals[0, ..., index].astype(numpy_dtype))
    np.testing.assert_array_equal(planes["A"], (1.0 - mask[0]).astype(numpy_dtype))
    beauty_back, depth_back, channel_json = load.load_hdr(path, threads=2)
    assert json.loads(channel_json)["Depth.Z"] == "float32"
    np.testing.assert_array_equal(beauty_back.numpy(), beauty.astype(numpy_dtype).astype(np.float32))
    np.testing.assert_array_equal(depth_back.numpy().view(np.uint32), depth.view(np.uint32))
    normal_xzy, alpha, _ = load.load_hdr(path, "Normal.X", "Normal.Z", "Normal.Y", "A")
    np.testing.assert_array_equal(normal_xzy.numpy(), normals[..., [0, 2, 1]].astype(numpy_dtype).astype(np.float32))
    np.testing.assert_array_equal(alpha.numpy()[0], planes["A"].astype(np.float32))


def test_photo_local_full_and_roi(tmp_path):
    path = tmp_path / "photo.zx"
    path.write_bytes(b64decode(PHOTO_FIXTURE))
    node = NODES["ZXLoadImage"]()
    full, mask, info = node.load(str(path), threads=2)
    roi, _, _ = node.load(str(path), roi_xywh="7,3,15,12", threads=64)
    assert json.loads(info)["format"] in ("ZXP1", "ZXH3", "ZXH4", "ZXL2")
    assert full.shape == (1, 24, 32, 3)
    assert torch.equal(roi, full[:, 3:15, 7:22])
    assert torch.count_nonzero(mask) == 0


def _video_inputs():
    torch_generator = torch.Generator().manual_seed(25)
    images = torch.rand((3, 48, 64, 3), generator=torch_generator)
    alpha = torch.rand((3, 48, 64), generator=torch_generator)
    alpha[..., :4] = 0
    alpha[..., 4:8] = 1
    return images, alpha


@pytest.mark.parametrize(("profile", "with_alpha", "pixel_format"), [
    ("straight_16_rgba", True, "gbrap16le"),
    ("straight_16_rgba", False, "gbrp16le"),
    ("straight_8_rgba", True, "gbrap"),
    ("straight_8_rgba", False, "gbrp"),
    ("lossless_intermediate", True, "yuva444p10le"),
    ("lossless_intermediate", False, "yuv444p10le"),
])
def test_resolve_profiles_and_mov_roundtrip(monkeypatch, profile, with_alpha, pixel_format):
    monkeypatch.delenv("ZX_SDK_BIN", raising=False)
    images, alpha = _video_inputs()
    threads = 64 if profile == "straight_16_rgba" else (0 if profile == "straight_8_rgba" else 2)
    clip, mov, stats_json = NODES["ZXSaveResolveVideo"]().save_video(
        images,
        fps=24,
        profile=profile,
        mux_resolve_mov=True,
        threads=threads,
        alpha_masks=(1.0 - alpha) if with_alpha else None,
    )
    stats = json.loads(stats_json)
    assert stats["frames"] == 3 and stats["profile"] == profile and stats["pixel_format"] == pixel_format
    assert Path(mov).stat().st_size == stats["mov_bytes"] > 0
    assert Path(clip).stat().st_size == stats["zxv1_bytes"] > 0

    for target in (clip, mov):
        info = zxcodec.probe(target)
        assert info["frames"] == 3 and info["time_base"] == [1, 24] and info["pixel_format"] == pixel_format
        images_back, masks, native, _ = NODES["ZXLoadVideoFrames"]().load_frames(target, "2,0,2", workers=2)
        assert images_back.shape == (3, 48, 64, 3)
        with zxcodec.VideoReader(target) as reader:
            for slot, index in enumerate((2, 0, 2)):
                expected = np.stack(reader.read_frame(index))
                np.testing.assert_array_equal(native[slot].numpy(), expected)
                if with_alpha:
                    scale = 65535 if profile == "straight_16_rgba" else (255 if profile == "straight_8_rgba" else 1023)
                    np.testing.assert_array_equal(native[slot, 3].numpy(), np.rint(alpha[index].numpy() * scale))
                    torch.testing.assert_close(masks[slot], 1.0 - alpha[index], rtol=0, atol=1 / scale)
                else:
                    assert torch.count_nonzero(masks[slot]) == 0


def test_straight_16_video_preserves_hidden_rgb_and_min_alpha(monkeypatch):
    """Verify default ZXSaveResolveVideo keeps 16-bit RGB (1,0,0) under alpha=0 and alpha=1 bit-exact."""
    monkeypatch.delenv("ZX_SDK_BIN", raising=False)
    rgb_u16 = np.zeros((2, 16, 16, 3), dtype=np.uint16)
    alpha_u16 = np.full((2, 16, 16), 65535, dtype=np.uint16)

    # Pixel (0, 0): fully transparent (alpha=0) with minimum non-zero 16-bit hidden RGB (1, 0, 0).
    rgb_u16[:, 0, 0] = (1, 0, 0)
    alpha_u16[:, 0, 0] = 0
    # Pixel (0, 1): minimum non-zero 16-bit alpha=1 with distinct 16-bit RGB.
    rgb_u16[:, 0, 1] = (65535, 32768, 1)
    alpha_u16[:, 0, 1] = 1
    # Pixel (0, 2): fully transparent black (0, 0, 0) to prove (0, 0) did not collapse to zero.
    rgb_u16[:, 0, 2] = (0, 0, 0)
    alpha_u16[:, 0, 2] = 0
    # Pixel (0, 3): fully transparent with arbitrary high-bit-depth hidden RGB.
    rgb_u16[:, 0, 3] = (65535, 12345, 54321)
    alpha_u16[:, 0, 3] = 0

    images = torch.from_numpy(rgb_u16.astype(np.float32) / 65535.0)
    comfy_masks = 1.0 - torch.from_numpy(alpha_u16.astype(np.float32) / 65535.0)

    clip, mov, stats_json = NODES["ZXSaveResolveVideo"]().save_video(images, alpha_masks=comfy_masks)
    stats = json.loads(stats_json)
    assert stats["profile"] == "straight_16_rgba"
    assert stats["pixel_format"] == "gbrap16le"
    assert stats["alpha_mode"] == "straight"
    assert Path(clip).is_file() and Path(mov).is_file()

    for target in (clip, mov):
        img_out, mask_out, native, info_json = NODES["ZXLoadVideoFrames"]().load_frames(target, "0,1", workers=2)
        info = json.loads(info_json)
        assert info["pixel_format"] == "gbrap16le"
        assert info["alpha_mode"] == "straight"
        assert info["native_layout"] == "NCHW"
        native_np = native.numpy()
        # Native GBRAP order: plane 0=G, 1=B, 2=R, 3=A.
        for frame in (0, 1):
            assert tuple(int(native_np[frame, c, 0, 0]) for c in (2, 0, 1, 3)) == (1, 0, 0, 0)
            assert tuple(int(native_np[frame, c, 0, 1]) for c in (2, 0, 1, 3)) == (65535, 32768, 1, 1)
            assert tuple(int(native_np[frame, c, 0, 2]) for c in (2, 0, 1, 3)) == (0, 0, 0, 0)
            assert tuple(int(native_np[frame, c, 0, 3]) for c in (2, 0, 1, 3)) == (65535, 12345, 54321, 0)
        torch.testing.assert_close(img_out, images, rtol=0, atol=0)
        torch.testing.assert_close(mask_out, comfy_masks, rtol=0, atol=0)


def test_lossless_video_without_mov_uses_wheel():
    images, alpha = _video_inputs()
    clip, mov, stats_json = NODES["ZXSaveResolveVideo"]().save_video(
        images, fps=60, profile="lossless_intermediate", mux_resolve_mov=False, alpha_masks=alpha[:1],
        invert_comfy_mask=False,
    )
    assert mov == "" and json.loads(stats_json)["mov_bytes"] == 0
    assert zxcodec.probe(clip)["time_base"] == [1, 60]
    _, _, native, _ = NODES["ZXLoadVideoFrames"]().load_frames(clip, "1,2")
    expected = np.rint(alpha[0].numpy() * 1023).astype(np.uint16)
    np.testing.assert_array_equal(native[:, 3].numpy(), np.stack((expected, expected)))


@pytest.mark.parametrize(("pixel_format", "bits"), [("gbrap", 8), ("gbrap16le", 16), ("yuv420p10le", 10)])
def test_cpu_video_batch_preserves_native_samples(tmp_path, pixel_format, bits):
    rng = np.random.default_rng(15)
    width, height = 19, 17
    if pixel_format.startswith("gbrap"):
        plane_shapes = [(height, width)] * 4
    else:
        plane_shapes = [(height, width), ((height + 1) // 2, (width + 1) // 2),
                        ((height + 1) // 2, (width + 1) // 2)]
    dtype = np.uint8 if bits == 8 else np.uint16
    expected = [tuple(rng.integers(0, 1 << bits, (h, w), dtype=dtype) for h, w in plane_shapes)
                for _ in range(4)]
    if pixel_format.startswith("gbrap"):
        expected[3][3][1, 1] = 0
    packed = [np.concatenate([plane.ravel() for plane in frame]) for frame in expected]
    path = tmp_path / "frames.zxv1"
    zxcodec.write_video(
        path, packed, width=width, height=height, pix_fmt=pixel_format,
        color_space="bt709", color_range="pc", alpha_mode="straight" if len(plane_shapes) == 4 else "none",
    )
    node = NODES["ZXLoadVideoFrames"]()
    image, mask, native, info_json = node.load_frames(str(path), "3, 1, 3, 0", workers=3)
    info = json.loads(info_json)
    assert info["frame_indices"] == [3, 1, 3, 0]
    assert info["plane_shapes"] == [list(shape) for shape in plane_shapes]
    assert image.shape == (4, height, width, 3) and mask.shape == (4, height, width)
    assert native.device.type == "cpu" and native.is_contiguous()
    indices = [3, 1, 3, 0]
    if pixel_format.startswith("gbrap"):
        assert info["native_layout"] == "NCHW"
        np.testing.assert_array_equal(native.numpy(), np.asarray(expected)[indices])
        scale = (1 << bits) - 1
        want = np.asarray(expected)[indices][:, [2, 0, 1]].transpose(0, 2, 3, 1).astype(np.float32) / scale
        np.testing.assert_array_equal(image.numpy(), want)
        assert mask[0, 1, 1] == 1
    else:
        assert info["native_layout"] == "packed"
        np.testing.assert_array_equal(native.numpy(), np.asarray(packed)[indices].view(np.uint8))
        assert torch.count_nonzero(mask) == 0
    with pytest.raises(ValueError, match="comma-separated"):
        node.load_frames(str(path), "1,,2")
    with pytest.raises(IndexError, match="Frame index"):
        node.load_frames(str(path), "-1")
    with pytest.raises(IndexError, match="Frame index"):
        node.load_frames(str(path), "4")


def _require_cuda():
    if not torch.cuda.is_available():
        if os.environ.get("ZX_REQUIRE_CUDA_TEST") == "1":
            pytest.fail("CUDA is required for this verification")
        pytest.skip("CUDA is unavailable")


@pytest.mark.parametrize(("pixel_format", "samples_per_pixel"), [("gbrap10le", 4), ("yuv422p10le", 2)])
def test_cuda_video_roundtrip(tmp_path, pixel_format, samples_per_pixel):
    _require_cuda()
    rng = np.random.default_rng(17)
    height, width = 64, 96
    frames = rng.integers(0, 1024, (5, height * width * samples_per_pixel), dtype=np.uint16)
    path = tmp_path / "cuda.zxv1"
    zxcodec.write_video(path, frames, width=width, height=height, pix_fmt=pixel_format,
                        color_space="bt709", alpha_mode="straight" if samples_per_pixel == 4 else "none")
    node = NODES["ZXLoadVideoFrames"]()
    images, masks, native, info = node.load_frames(str(path), "4,2,4,1", workers=3, device="cuda")
    assert native.is_cuda and images.is_cuda and masks.is_cuda
    assert json.loads(info)["device"].startswith("cuda")
    torch.cuda.synchronize(native.device)
    native_back = native.cpu().numpy().view(np.uint16).reshape(4, -1)
    np.testing.assert_array_equal(native_back, frames[[4, 2, 4, 1]])
    cpu_images, cpu_masks, _, _ = node.load_frames(str(path), "4,2,4,1", workers=3)
    torch.testing.assert_close(images.cpu(), cpu_images, rtol=0, atol=3e-7)
    torch.testing.assert_close(masks.cpu(), cpu_masks, rtol=0, atol=6e-8)


@pytest.mark.parametrize(("device", "color_range"), [
    ("cpu", "tv"), ("cpu", "mpeg"), ("cpu", "limited"), ("cuda", "limited"),
])
def test_gbr_limited_black_white_and_opaque_mask(tmp_path, device, color_range):
    if device == "cuda":
        _require_cuda()
    green = [[64, 940, 502], [64, 940, 502]]
    blue = [[64, 940, 940], [64, 940, 940]]
    red = [[64, 940, 64], [64, 940, 64]]
    native_source = np.array([green, blue, red], dtype=np.uint16)
    path = tmp_path / "limited.zxv1"
    zxcodec.write_video(path, [native_source], width=3, height=2, pix_fmt="gbrp10le",
                        color_range=color_range, color_space="gbr")
    node = NODES["ZXLoadVideoFrames"]()
    images, direct_alpha, native, info_json = node.load_frames(str(path), device=device,
                                                              invert_alpha_to_mask=False)
    assert images.device.type == native.device.type == direct_alpha.device.type == device
    assert json.loads(info_json)["preview_matrix"] == "gbr"
    np.testing.assert_array_equal(native.cpu().numpy()[0], native_source)
    display = torch.tensor([[0.0, 0.0, 0.0], [1.0, 1.0, 1.0], [0.0, 0.5, 1.0]])
    torch.testing.assert_close(images.cpu()[0, 0], display, rtol=0, atol=1e-7)
    assert torch.all(direct_alpha == 1)
    _, inverted, _, _ = node.load_frames(str(path), device=device)
    assert torch.count_nonzero(inverted) == 0


@pytest.mark.parametrize("matrix", ["bt2020c", "ycgco"])
def test_unsupported_yuv_matrix_fails_instead_of_using_bt709(tmp_path, matrix):
    path = tmp_path / "matrix.zxv1"
    frame = np.full((3, 24, 32), 256, dtype=np.uint16)
    zxcodec.write_video(path, [frame], width=32, height=24, pix_fmt="yuv444p10le",
                        color_range="tv", color_space=matrix)
    with pytest.raises(ValueError, match=f"Unsupported video preview matrix: {matrix}"):
        NODES["ZXLoadVideoFrames"]().load_frames(str(path))


@contextmanager
def _serve_blob(blob, failure=None):
    requests = []

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            pass

        def do_GET(self):
            interval = self.headers.get("Range", "")
            match = re.fullmatch(r"bytes=(\d+)-(\d+)", interval)
            if not match:
                self.send_error(400)
                return
            start, end = map(int, match.groups())
            if end >= len(blob) or start > end:
                self.send_error(416)
                return
            status = 200 if failure == "whole" else 206
            if failure == "etag" and len(requests) > 0 and self.headers.get("If-Match") == '"original"':
                status = 412
            body = blob[start:end + 1] if status == 206 else b""
            requests.append((interval, status, len(body), self.headers.get("If-Match")))
            self.send_response(status)
            if status == 206:
                response_start = start + 1 if failure == "bounds" else start
                self.send_header("Content-Range", f"bytes {response_start}-{end}/{len(blob)}")
                self.send_header("ETag", '"original"')
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05})
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/image?local=test", requests
        finally:
            server.shutdown()
            thread.join()


@pytest.mark.parametrize("file_format", ["zxi", "zxil"])
def test_remote_image_roi_uses_only_206(tmp_path, file_format):
    rng = np.random.default_rng(35)
    pixels = rng.integers(0, 65536, (540, 550, 4), dtype=np.uint16)
    path = tmp_path / f"ranged.{file_format}"
    if file_format == "zxi":
        zxcodec.write_zxi(path, pixels)
        level = 0
        expected = pixels[11:44, 17:58]
    else:
        zxcodec.write_zxil(path, {"Background": np.bitwise_xor(pixels, 131), "Foreground": pixels}, tile_size=256)
        level = 1
        with zxcodec.RasterReader(path) as reader:
            expected = reader.read(level=level, layer=1)[11:44, 17:58]
    blob = path.read_bytes()
    with _serve_blob(blob) as (url, requests):
        image, mask, meta = NODES["ZXLoadRemoteImage"]().load_remote(
            url, "17,11,41,33", 1 if level else 0, level, threads=2, invert_alpha_to_mask=False,
        )
    info = json.loads(meta)
    assert requests[0] == ("bytes=0-0", 206, 1, None)
    assert all(status == 206 for _, status, _, _ in requests)
    assert all(etag == '"original"' for _, _, _, etag in requests[1:])
    assert info["object_bytes"] == len(blob)
    assert info["http_range"]["range_responses"] == len(requests)
    assert info["http_range"]["payload_bytes"] == sum(size for _, _, size, _ in requests)
    assert info["http_range"]["payload_bytes"] < len(blob)
    normalized = expected.astype(np.float32) / 65535
    np.testing.assert_array_equal(image.numpy()[0], normalized[..., :3])
    np.testing.assert_array_equal(mask.numpy()[0], normalized[..., 3])


@pytest.mark.parametrize(("failure", "message"), [("whole", "expected 206"), ("bounds", "Content-Range"),
                                                    ("etag", "412")])
def test_remote_rejects_bad_http_ranges(tmp_path, failure, message):
    path = tmp_path / "range.zxi"
    zxcodec.write_zxi(path, np.zeros((32, 32, 3), dtype=np.uint8))
    with _serve_blob(path.read_bytes(), failure=failure) as (url, requests):
        with pytest.raises((OSError, zxcodec.ZXError), match=message):
            NODES["ZXLoadRemoteImage"]().load_remote(url, "0,0,16,16")
    assert requests[0][0] == "bytes=0-0"


@pytest.mark.parametrize("alpha_mode", ["associated", "straight", "none"])
def test_local_and_remote_still_alpha_normalization(tmp_path, alpha_mode):
    rgba = np.array([[[99, 82, 38, 0], [64, 32, 96, 128], [25, 61, 192, 255]]], dtype=np.uint8)
    source = np.ascontiguousarray(rgba[..., :3]) if alpha_mode == "none" else rgba
    path = tmp_path / "alpha.zxi"
    zxcodec.write_zxi(path, source, alpha=alpha_mode)
    rgb = rgba[None, ..., :3].astype(np.float32) / 255
    if alpha_mode == "associated":
        rgb[0, 0, 0] = [0, 0, 0]
        rgb[0, 0, 1] = [.5, .25, .75]
    alpha = np.ones((1, 1, 3), dtype=np.float32) if alpha_mode == "none" else rgba[None, ..., 3] / 255.0
    local = NODES["ZXLoadImage"]()
    remote = NODES["ZXLoadRemoteImage"]()
    blob = path.read_bytes()
    for inverted in (True, False):
        local_image, local_mask, local_info = local.load(str(path), invert_alpha_to_mask=inverted)
        with _serve_blob(blob) as (url, requests):
            remote_image, remote_mask, remote_info = remote.load_remote(
                url, "0,0,3,1", invert_alpha_to_mask=inverted,
            )
        assert all(status == 206 for _, status, _, _ in requests)
        assert json.loads(remote_info)["alpha"] == json.loads(local_info)["alpha"]
        expected_mask = 1 - alpha if inverted else alpha
        np.testing.assert_allclose(local_image.numpy(), rgb, rtol=0, atol=1e-7)
        np.testing.assert_allclose(local_mask.numpy(), expected_mask, rtol=0, atol=1e-7)
        assert torch.equal(remote_image, local_image)
        assert torch.equal(remote_mask, local_mask)


def test_hdr_batch_saves_every_item_and_validates_mismatch():
    rng = np.random.default_rng(91)
    beauty = torch.from_numpy(rng.uniform(0.0, 2.0, (3, 16, 20, 3)).astype(np.float32))
    single_mask = torch.from_numpy(np.full((1, 16, 20), 0.25, dtype=np.float32))
    depths = torch.from_numpy(rng.uniform(1.0, 50.0, (3, 16, 20)).astype(np.float32))
    save = NODES["ZXSaveBlenderHDR"]()

    paths_json, total_bytes = save.save_hdr(
        beauty, filename_prefix="batch_hdr", precision="FP32", preset="Fast",
        threads=2, alpha_mask=single_mask, depth_map=depths, alpha_mode="premultiplied",
    )
    items = json.loads(paths_json)
    assert len(items) == 3
    assert sum(it["bytes"] for it in items) == total_bytes
    for i, it in enumerate(items):
        planes = zxcodec.read_hdr(it["path"], threads=2)
        np.testing.assert_allclose(planes["A"], 0.75, rtol=0, atol=1e-6)
        np.testing.assert_allclose(planes["R"], beauty[i, :, :, 0].numpy() * 0.75, rtol=0, atol=1e-6)
        np.testing.assert_array_equal(planes["Depth.Z"].view(np.uint32), depths[i].numpy().view(np.uint32))

    bad_mask = torch.zeros((2, 16, 20), dtype=torch.float32)
    with pytest.raises(ValueError, match="batch size"):
        save.save_hdr(beauty, alpha_mask=bad_mask)


def test_layered_mask_broadcast_and_mismatch():
    layers = torch.ones((3, 16, 16, 3), dtype=torch.float32)
    single_mask = torch.full((1, 16, 16), 0.25, dtype=torch.float32)
    path, _ = NODES["ZXSaveLayeredPhotoshop"]().save_layered(
        layers, layer_names_csv="A,B,C", bit_depth="8-bit", include_composite_preview=False,
        layer_masks=single_mask, invert_comfy_mask=True,
    )
    with zxcodec.RasterReader(path) as reader:
        for idx in range(3):
            arr = reader.read(layer=idx)
            assert int(arr[0, 0, 3]) == 191  # round(0.75 * 255)

    bad_masks = torch.zeros((2, 16, 16), dtype=torch.float32)
    with pytest.raises(ValueError, match="layer_masks batch size"):
        NODES["ZXSaveLayeredPhotoshop"]().save_layered(layers, layer_masks=bad_masks)


def test_local_load_cache_fingerprint_and_output_path_confinement(tmp_path):
    p = tmp_path / "mutable.zxi"
    zxcodec.write_zxi(p, np.zeros((8, 8, 3), dtype=np.uint8))
    fp1 = NODES["ZXLoadImage"].IS_CHANGED(str(p))
    zxcodec.write_zxi(p, np.full((16, 16, 3), 123, dtype=np.uint8))
    fp2 = NODES["ZXLoadImage"].IS_CHANGED(str(p))
    assert fp1 != fp2

    h = tmp_path / "mutable.zxf"
    zxcodec.write_hdr(h, {"R": np.zeros((8, 8), dtype=np.float32)})
    h1 = NODES["ZXLoadBlenderHDR"].IS_CHANGED(str(h))
    zxcodec.write_hdr(h, {"R": np.arange(32 * 32, dtype=np.float32).reshape(32, 32)})
    h2 = NODES["ZXLoadBlenderHDR"].IS_CHANGED(str(h))
    assert h1 != h2

    img = torch.zeros((1, 8, 8, 3), dtype=torch.float32)
    with pytest.raises(ValueError, match="output directory"):
        NODES["ZXSaveImage"]().save(img, filename_prefix="../escape")
    with pytest.raises(ValueError, match="output directory"):
        NODES["ZXSaveImage"]().save(img, filename_prefix=str(tmp_path / "abs_out"))


def test_save_image_mask_batch_mismatch_raises():
    batch = torch.zeros((3, 8, 8, 3), dtype=torch.float32)
    bad_mask = torch.zeros((2, 8, 8), dtype=torch.float32)
    with pytest.raises(ValueError, match="mask batch count"):
        NODES["ZXSaveImage"]().save(batch, mask=bad_mask)


def test_resolve_video_pair_never_clobbers_orphan_mov(tmp_path):
    orphan_mov = tmp_path / "pair_guard_00001.mov"
    orphan_mov.write_bytes(b"KEEP_EXISTING_ORPHAN_MOV")
    frames = torch.zeros((2, 8, 8, 3), dtype=torch.float32)
    res = NODES["ZXSaveResolveVideo"]().save_video(
        frames, filename_prefix="pair_guard", fps=24,
        mux_resolve_mov=True,
    )
    zxv1_path, mov_path = Path(res[0]), Path(res[1])
    assert orphan_mov.read_bytes() == b"KEEP_EXISTING_ORPHAN_MOV"
    assert zxv1_path.name == "pair_guard_00002.zxv1"
    assert mov_path.name == "pair_guard_00002.mov"
    assert zxv1_path.is_file() and mov_path.is_file()


def test_direct_rgba_image_passthrough_without_mask():
    # Direct 4-channel RGBA IMAGE tensors (without a separate MASK input) must
    # preserve their 4th alpha channel bit-exactly in both ZXSaveImage and ZXSaveResolveVideo.
    raw_u16 = np.zeros((2, 16, 20, 4), dtype=np.uint16)
    raw_u16[:, :, :, 0] = 4096
    raw_u16[:, :, :, 1] = 16384
    raw_u16[:, :, :, 2] = 49152
    raw_u16[:, :, :, 3] = 32768
    # Hidden RGB (1, 0, 0) under alpha == 0 and alpha == 1 must survive bit-exactly.
    raw_u16[:, 0, 0, :] = [1, 0, 0, 0]
    raw_u16[:, 0, 1, :] = [1, 0, 0, 1]
    rgba_f32 = torch.from_numpy(raw_u16.astype(np.float32) / 65535.0)

    # 1. ZXSaveImage (16-bit and 8-bit)
    saved_16 = json.loads(NODES["ZXSaveImage"]().save(rgba_f32, "direct_rgba16", "16-bit", "fast", 2)[0])
    assert len(saved_16) == 2
    for i, item in enumerate(saved_16):
        decoded = zxcodec.read(item["path"])
        assert decoded.shape == (16, 20, 4) and decoded.dtype == np.uint16
        np.testing.assert_array_equal(decoded, raw_u16[i])

    raw_u8 = np.array([[[1, 0, 0, 0], [1, 0, 0, 1], [120, 180, 240, 128], [255, 255, 255, 255]]] * 4, dtype=np.uint8)
    rgba_u8_t = torch.from_numpy(raw_u8[None, ...].astype(np.float32) / 255.0)
    saved_8 = json.loads(NODES["ZXSaveImage"]().save(rgba_u8_t, "direct_rgba8", "8-bit", "fast", 2)[0])
    decoded_8 = zxcodec.read(saved_8[0]["path"])
    assert decoded_8.shape == (4, 4, 4) and decoded_8.dtype == np.uint8
    np.testing.assert_array_equal(decoded_8, raw_u8)

    # 2. ZXSaveResolveVideo (default straight_16_rgba -> gbrap16le .zxv1 + .mov)
    zxv1_path, mov_path, stats_json = NODES["ZXSaveResolveVideo"]().save_video(
        rgba_f32, filename_prefix="direct_rgba_vid", fps=24, profile="straight_16_rgba", mux_resolve_mov=True, threads=2,
    )
    stats = json.loads(stats_json)
    assert stats["profile"] == "straight_16_rgba"
    assert stats["pixel_format"] == "gbrap16le"
    assert stats["alpha_mode"] == "straight"
    for container in (zxv1_path, mov_path):
        info = zxcodec.probe(container)
        assert info["pixel_format"] == "gbrap16le"
        with zxcodec.VideoReader(container) as reader:
            for idx in range(2):
                g, b, r, a = reader.read_frame(idx)
                decoded_rgba = np.stack([r, g, b, a], axis=-1)
                assert decoded_rgba.shape == (16, 20, 4) and decoded_rgba.dtype == np.uint16
                np.testing.assert_array_equal(decoded_rgba, raw_u16[idx])


