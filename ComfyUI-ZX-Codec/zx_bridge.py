"""Turn ComfyUI tensors into ZX SDK inputs and back."""
from __future__ import annotations

from pathlib import Path

import numpy as np
import torch
import zxcodec

from .zx_mov import mux_zxv1_to_mov


ZXI_ALPHA_ASSOCIATED = 1
YUV_PREVIEW_MATRICES = {
    "bt709": (0.2126, 0.0722),
    "bt2020nc": (0.2627, 0.0593),
    "smpte170m": (0.299, 0.114),
    "bt470bg": (0.299, 0.114),
}


def to_numpy(value) -> np.ndarray:
    if isinstance(value, torch.Tensor):
        value = value.detach().cpu()
        return (value.float() if value.dtype == torch.bfloat16 else value).numpy()
    return np.asarray(value)


def from_numpy(array: np.ndarray) -> torch.Tensor:
    return torch.from_numpy(np.ascontiguousarray(array))


def raster_alpha_mode(reader):
    # RasterReader retains the native alpha flag. The public probe accepts local paths only.
    return reader._meta.alpha if reader.open_read_bytes is None else None


def image_and_mask(pixels: np.ndarray, invert_alpha: bool, alpha_mode=None):
    normalized = pixels.astype(np.float32)
    if np.issubdtype(pixels.dtype, np.unsignedinteger):
        normalized /= np.iinfo(pixels.dtype).max
    rgb = normalized[None, ..., :3]
    if normalized.shape[-1] == 4:
        alpha = normalized[None, ..., 3]
        if alpha_mode == ZXI_ALPHA_ASSOCIATED:
            divisor = alpha[..., None]
            rgb = np.divide(rgb, divisor, out=np.zeros_like(rgb), where=divisor > 0)
            np.clip(rgb, 0.0, 1.0, out=rgb)
        mask = 1.0 - alpha if invert_alpha else alpha
    else:
        mask = np.full((1, *normalized.shape[:2]), 0.0 if invert_alpha else 1.0, dtype=np.float32)
    return from_numpy(rgb), from_numpy(mask)


def save_zxi_file(path, pixels, *, compact=False, threads=4):
    zxcodec.write_zxi(
        path,
        np.ascontiguousarray(pixels),
        preset="compact" if compact else "fast",
        threads=threads,
    )
    return Path(path).stat().st_size


def save_zxil_file(path, layers, *, preview, tile_size, compact, threads):
    preset = "compact" if compact else "fast"
    named = dict(layers)
    if preview is None and len(named) == len(layers):
        zxcodec.write_zxil(path, named, preset=preset, tile_size=tile_size, threads=threads)
    else:
        # The public writer accepts a mapping of named layers. The bundled
        # native writer also supports an explicit preview and repeated names.
        from zxcodec import _writers as writer

        ordered = list(layers)
        if preview is not None:
            ordered.append(("__preview__", preview))
        height, width = ordered[0][1].shape[:2]
        sample_codes = {np.dtype("uint8"): 1, np.dtype("uint16"): 2}
        pages = []
        for name, pixels in ordered:
            page = writer.n.Page(
                0, 0, width, height, pixels.shape[2],
                sample_codes[pixels.dtype], 65535, 0, 1, 0,
                writer._name(name, 255),
            )
            pages.append(writer.Layer(page, pixels.ctypes.data, pixels.nbytes))
        status = writer._write_layers(
            writer._path(path).encode(), width, height, (writer.Layer * len(pages))(*pages),
            len(layers), int(preview is not None), b"", 0, tile_size, writer._preset(preset),
            writer._workers(threads),
        )
        writer._check(status, writer.n.error_layers)
    return Path(path).stat().st_size


def save_zxf_file(path, channels, *, preset="Compact", threads=4):
    zxcodec.write_hdr(
        path,
        {name: np.ascontiguousarray(plane) for name, plane in channels.items()},
        preset=preset.lower(),
        threads=threads,
    )
    return Path(path).stat().st_size


def _srgb_to_gbr_full(rgb, alpha, bits: int):
    scale = float((1 << bits) - 1)
    dtype = np.uint8 if bits == 8 else np.dtype("<u2")
    r, g, b = np.moveaxis(rgb, -1, 0)
    planes = [
        np.rint(np.clip(g, 0.0, 1.0) * scale).astype(dtype),
        np.rint(np.clip(b, 0.0, 1.0) * scale).astype(dtype),
        np.rint(np.clip(r, 0.0, 1.0) * scale).astype(dtype),
    ]
    if alpha is not None:
        planes.append(np.rint(np.clip(alpha, 0.0, 1.0) * scale).astype(dtype))
    return np.stack(planes, axis=0)


def _srgb_to_bt709_tv_10bit(rgb, alpha):
    r, g, b = np.moveaxis(rgb, -1, 0)
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    u = (b - y) / 1.8556
    v = (r - y) / 1.5748
    planes = [
        np.rint(np.clip(64.0 + y * 876.0, 64.0, 940.0)).astype("<u2"),
        np.rint(np.clip(512.0 + u * 896.0, 64.0, 960.0)).astype("<u2"),
        np.rint(np.clip(512.0 + v * 896.0, 64.0, 960.0)).astype("<u2"),
    ]
    if alpha is not None:
        planes.append(np.rint(np.clip(alpha, 0.0, 1.0) * 1023.0).astype("<u2"))
    return np.stack(planes, axis=0)


def save_zxv1_video(
    path,
    frames_rgb,
    *,
    frames_alpha=None,
    fps=30,
    profile="straight_16_rgba",
    mux_mov=True,
    threads=4,
):
    rgb = np.asarray(frames_rgb, dtype=np.float32)
    if rgb.ndim != 4 or rgb.shape[-1] != 3 or not all(rgb.shape):
        raise ValueError("Expected a nonempty [N, H, W, 3] video batch")
    if not np.all(np.isfinite(rgb)):
        raise ValueError("Video frames contain NaN or Inf values")
    count, height, width, _ = rgb.shape
    if width % 2 or height % 2:
        raise ValueError(f"Video dimensions must be even, got {width}x{height}")
    if not 1 <= fps <= 240:
        raise ValueError("Video FPS must be between 1 and 240")

    supported = ("straight_16_rgba", "straight_8_rgba", "lossless_intermediate")
    if profile not in supported:
        raise ValueError(f"Unsupported ZXV1 profile: {profile!r}. Choose one of: {', '.join(supported)}")

    alpha = None
    if frames_alpha is not None:
        alpha = np.asarray(frames_alpha, dtype=np.float32)
        if not np.all(np.isfinite(alpha)):
            raise ValueError("Alpha MASK contains NaN or Inf values")
        if alpha.ndim == 2:
            alpha = alpha[None, ...]
        if alpha.shape == (1, height, width):
            alpha = np.broadcast_to(alpha, (count, height, width))
        if alpha.shape != (count, height, width):
            raise ValueError("Alpha MASK must contain one frame or match the video batch")

    has_alpha = alpha is not None
    alpha_mode = "straight" if has_alpha else "none"
    worker_threads = min(max(int(threads), 0), 32)

    dst = Path(path)
    mov = dst.with_suffix(".mov") if mux_mov else None
    if mov is not None and dst.resolve() == mov.resolve():
        raise ValueError("Output ZXV1 path must not end with '.mov' when mux_mov=True")

    if profile in ("straight_16_rgba", "straight_8_rgba"):
        bits = 16 if profile == "straight_16_rgba" else 8
        pixfmt = ("gbrap16le" if has_alpha else "gbrp16le") if bits == 16 else ("gbrap" if has_alpha else "gbrp")

        def gbr_frames():
            for index, frame in enumerate(rgb):
                frame_alpha = alpha[index] if alpha is not None else None
                yield _srgb_to_gbr_full(frame, frame_alpha, bits)

        zxcodec.write_video(
            dst,
            gbr_frames(),
            width=width,
            height=height,
            pix_fmt=pixfmt,
            time_base=(1, fps),
            color_range="pc",
            color_primaries="bt709",
            color_transfer="iec61966-2-1",
            color_space="gbr",
            chroma_location="unspecified",
            alpha_mode=alpha_mode,
            threads=worker_threads,
        )
    else:
        pixfmt = "yuva444p10le" if has_alpha else "yuv444p10le"

        def yuv_frames():
            for index, frame in enumerate(rgb):
                frame_alpha = alpha[index] if alpha is not None else None
                yield _srgb_to_bt709_tv_10bit(frame, frame_alpha)

        zxcodec.write_video(
            dst,
            yuv_frames(),
            width=width,
            height=height,
            pix_fmt=pixfmt,
            time_base=(1, fps),
            color_range="tv",
            color_primaries="bt709",
            color_transfer="iec61966-2-1",
            color_space="bt709",
            chroma_location="left",
            alpha_mode=alpha_mode,
            threads=worker_threads,
        )

    mov_bytes = mux_zxv1_to_mov(dst, mov) if mov is not None else 0
    return {
        "zxv1_path": dst.as_posix(),
        "zxv1_bytes": dst.stat().st_size,
        "mov_path": mov.as_posix() if mov is not None else "",
        "mov_bytes": mov_bytes,
        "frames": count,
        "profile": profile,
        "pixel_format": pixfmt,
        "alpha_mode": alpha_mode,
    }


def _video_planes(native, plane_shapes, bits):
    if native.ndim == 4:
        return tuple(native[:, index].float() for index in range(len(plane_shapes)))
    samples = native.view(torch.uint16) if bits > 8 else native
    offset = 0
    planes = []
    for height, width in plane_shapes:
        end = offset + height * width
        planes.append(samples[:, offset:end].reshape(-1, height, width).float())
        offset = end
    return planes


def _video_preview(native, plane_shapes, info, matrix, invert_alpha):
    bits = info["bits"]
    max_sample = (1 << bits) - 1
    quantum = 1 << (bits - 8)
    color_range = info["color_range"].lower()
    limited = color_range in ("tv", "mpeg", "limited")
    planes = _video_planes(native, plane_shapes, bits)
    if matrix is None:
        bias, span = (16 * quantum, 219 * quantum) if limited else (0, max_sample)
        green, blue, red = ((plane - bias) / span for plane in planes[:3])
    else:
        y, u, v = planes[:3]
        height, width = y.shape[-2:]
        chroma_h, chroma_w = u.shape[-2:]
        if (chroma_h, chroma_w) != (height, width):
            # Expand chroma samples on their stored grid and trim odd edges.
            repeats_y, repeats_x = (height + chroma_h - 1) // chroma_h, (width + chroma_w - 1) // chroma_w
            u = u.repeat_interleave(repeats_y, -2).repeat_interleave(repeats_x, -1)[..., :height, :width]
            v = v.repeat_interleave(repeats_y, -2).repeat_interleave(repeats_x, -1)[..., :height, :width]
        if color_range in ("pc", "jpeg", "full"):
            y = y / max_sample
            u = (u - (1 << (bits - 1))) / max_sample
            v = (v - (1 << (bits - 1))) / max_sample
        else:
            y = (y - 16 * quantum) / (219 * quantum)
            u = (u - 128 * quantum) / (224 * quantum)
            v = (v - 128 * quantum) / (224 * quantum)
        kr, kb = matrix
        red = y + 2 * (1 - kr) * v
        blue = y + 2 * (1 - kb) * u
        green = (y - kr * red - kb * blue) / (1 - kr - kb)
    rgb = torch.stack((red, green, blue), dim=-1)
    if len(planes) == 4:
        alpha = (planes[3] / max_sample).clamp_(0.0, 1.0)
        if info["alpha_mode"] == "premultiplied":
            rgb = torch.where(alpha[..., None] > 0, rgb / alpha[..., None], 0.0)
        mask = 1.0 - alpha if invert_alpha else alpha
    else:
        mask = torch.full_like(red, 0.0 if invert_alpha else 1.0)
    return rgb.clamp_(0.0, 1.0), mask


def load_video_frames(path, frame_indices, *, workers, device, invert_alpha):
    if device not in ("cpu", "cuda"):
        raise ValueError("Video device must be cpu or cuda")
    if device == "cuda" and not torch.cuda.is_available():
        raise RuntimeError("CUDA output requires a CUDA-enabled PyTorch installation and compatible GPU")
    with zxcodec.VideoReader(path) as reader:
        info = reader.info
        if info["pixel_format"].startswith("gbr"):
            preview_matrix = "gbr"
            coefficients = None
        else:
            preview_matrix = info["matrix"].lower()
            if preview_matrix in ("unknown", "unspecified"):
                preview_matrix = "bt709"
            coefficients = YUV_PREVIEW_MATRICES.get(preview_matrix)
            if coefficients is None:
                raise ValueError(f"Unsupported video preview matrix: {info['matrix']}")
        if any(index < 0 or index >= info["frames"] for index in frame_indices):
            raise IndexError(f"Frame index must be between 0 and {info['frames'] - 1}")
        shape, dtype = reader.batch_shape(len(frame_indices))
        plane_shapes = reader.plane_shapes
        host = torch.empty(shape, dtype=getattr(torch, dtype.name), pin_memory=device == "cuda")
        reader.read_frames(frame_indices, out=host, workers=workers)
    native = host.to("cuda", non_blocking=True) if device == "cuda" else host
    rgb, mask = _video_preview(native, plane_shapes, info, coefficients, invert_alpha)
    info.update(
        frame_indices=frame_indices,
        plane_shapes=plane_shapes,
        native_layout="NCHW" if native.ndim == 4 else "packed",
        native_dtype=dtype.name,
        device=str(native.device),
        preview_matrix=preview_matrix,
    )
    return rgb, mask, native, info
