"""Turn ComfyUI tensors into ZX SDK inputs and back."""
from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import numpy as np
import torch
import zxcodec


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
    zxcodec.write_zxi(path, np.ascontiguousarray(pixels),
                     preset="compact" if compact else "fast", threads=threads)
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
            page = writer.n.Page(0, 0, width, height, pixels.shape[2],
                                 sample_codes[pixels.dtype], 65535, 0, 1, 0,
                                 writer._name(name, 255))
            pages.append(writer.Layer(page, pixels.ctypes.data, pixels.nbytes))
        status = writer._write_layers(
            writer._path(path).encode(), width, height, (writer.Layer * len(pages))(*pages),
            len(layers), int(preview is not None), b"", 0, tile_size, writer._preset(preset),
            writer._workers(threads),
        )
        writer._check(status, writer.n.error_layers)
    return Path(path).stat().st_size


def save_zxf_file(path, channels, *, preset="Compact", threads=4):
    zxcodec.write_hdr(path, {name: np.ascontiguousarray(plane) for name, plane in channels.items()},
                     preset=preset.lower(), threads=threads)
    return Path(path).stat().st_size


def find_sdk_cli(tool):
    name = f"{tool}.exe" if os.name == "nt" else tool
    sdk_bin = os.environ.get("ZX_SDK_BIN")
    folders = [Path(__file__).resolve().parent / "bin"]
    if sdk_bin:
        folders.insert(0, Path(sdk_bin))
    for folder in folders:
        executable = folder / name
        if executable.is_file():
            return executable.resolve()
    executable = shutil.which(name)
    if executable:
        return Path(executable).resolve()
    raise FileNotFoundError(f"Cannot find {name}. Set ZX_SDK_BIN to the ZX SDK tools directory.")


def _srgb_to_bt709_tv_10bit(rgb, alpha, sub422):
    r, g, b = np.moveaxis(rgb, -1, 0)
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    u = (b - y) / 1.8556
    v = (r - y) / 1.5748
    if sub422:
        u = 0.5 * (u[:, 0::2] + u[:, 1::2])
        v = 0.5 * (v[:, 0::2] + v[:, 1::2])
    planes = (
        np.rint(np.clip(64.0 + y * 876.0, 64.0, 940.0)).astype("<u2"),
        np.rint(np.clip(512.0 + u * 896.0, 64.0, 960.0)).astype("<u2"),
        np.rint(np.clip(512.0 + v * 896.0, 64.0, 960.0)).astype("<u2"),
    )
    if alpha is None:
        return planes
    return (*planes, np.rint(np.clip(alpha, 0.0, 1.0) * 1023.0).astype("<u2"))


def _encode_resolve_profile(executable, subcommand, path, metadata, frames, threads):
    # Only the timing manifest and child diagnostics use temporary files.
    # Raw frame planes are streamed and stdout cannot block the writer.
    with tempfile.TemporaryDirectory(prefix="comfy_zxv1_") as tmp, tempfile.TemporaryFile() as stderr:
        meta_path = Path(tmp) / "clip.meta"
        meta_path.write_text(metadata, encoding="ascii")
        command = [str(executable), subcommand, str(meta_path), "-", str(path)]
        if threads:
            command.extend(("--threads", str(threads)))
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=stderr) as process:
            try:
                for planes in frames:
                    for plane in planes:
                        process.stdin.write(memoryview(plane).cast("B"))
                process.stdin.close()
            except BrokenPipeError:
                try:
                    process.stdin.close()
                except BrokenPipeError:
                    pass
            except BaseException:
                process.kill()
                raise
            returncode = process.wait()
        if returncode:
            stderr.seek(0)
            detail = stderr.read().decode("utf-8", errors="replace").strip()
            raise RuntimeError(f"zxv1 {subcommand} failed ({returncode}): {detail}")


def save_zxv1_video(path, frames_rgb, *, frames_alpha=None, fps=30, profile="edit_422",
                    mux_mov=True, threads=4):
    rgb = np.asarray(frames_rgb, dtype=np.float32)
    if rgb.ndim != 4 or rgb.shape[-1] != 3 or not all(rgb.shape):
        raise ValueError("Expected a nonempty [N, H, W, 3] video batch")
    count, height, width, _ = rgb.shape
    if width % 2 or height % 2:
        raise ValueError(f"Video dimensions must be even, got {width}x{height}")
    profiles = {
        "edit_422": ("encode-vl2-edit", "yuv422p10le"),
        "grade_444": ("encode-vl2-grade", "yuv444p10le"),
        "alpha_4444_keep": ("encode-matte-keep", "yuva444p10le"),
        "alpha_4444_extend": ("encode-matte-extend", "yuva444p10le"),
        "alpha_4444_v052_fast": ("encode-matte-fast-keep", "yuva444p10le"),
        "lossless_intermediate": ("encode", "yuva444p10le" if frames_alpha is not None else "yuv444p10le"),
    }
    if profile not in profiles:
        raise ValueError(f"Unsupported ZXV1 profile: {profile}")
    subcommand, pixfmt = profiles[profile]
    if not 1 <= fps <= 240:
        raise ValueError("Video FPS must be between 1 and 240")
    has_alpha = pixfmt.startswith("yuva")
    if has_alpha and frames_alpha is not None:
        alpha = np.asarray(frames_alpha, dtype=np.float32)
        if alpha.shape == (1, height, width):
            alpha = np.broadcast_to(alpha, (count, height, width))
        if alpha.shape != (count, height, width):
            raise ValueError("Alpha MASK must contain one frame or match the video batch")
    else:
        alpha = np.ones((height, width), dtype=np.float32) if has_alpha else None
    alpha_mode = "straight" if has_alpha else "none"
    sub422 = pixfmt == "yuv422p10le"

    def frames():
        for index, frame in enumerate(rgb):
            frame_alpha = alpha[index] if alpha is not None and alpha.ndim == 3 else alpha
            yield _srgb_to_bt709_tv_10bit(frame, frame_alpha, sub422)

    dst = Path(path)
    cli = find_sdk_cli("zxv1") if mux_mov or profile != "lossless_intermediate" else None
    if cli is None:
        zxcodec.write_video(
            dst, (np.stack(planes) for planes in frames()), width=width, height=height, pix_fmt=pixfmt,
            time_base=(1, fps), color_range="tv", color_primaries="bt709",
            color_transfer="iec61966-2-1", color_space="bt709", chroma_location="left",
            alpha_mode=alpha_mode,
        )
    else:
        timing = "".join(f"{index} 1\n" for index in range(count))
        metadata = (
            f"ZXV1-META 1\n{width} {height} {pixfmt}\n1 {fps}\n"
            f"tv bt709 iec61966-2-1 bt709 left {alpha_mode}\n{timing}"
        )
        _encode_resolve_profile(cli, subcommand, dst, metadata, frames(), threads)
    mov = dst.with_suffix(".mov") if mux_mov else None
    if mov is not None:
        command = [str(cli), "mux-mov", str(dst), str(mov)]
        result = subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=False)
        if result.returncode:
            detail = result.stderr.decode("utf-8", errors="replace").strip()
            raise RuntimeError(f"zxv1 mux-mov failed ({result.returncode}): {detail}")
    return {
        "zxv1_path": dst.as_posix(),
        "zxv1_bytes": dst.stat().st_size,
        "mov_path": mov.as_posix() if mov is not None else "",
        "mov_bytes": mov.stat().st_size if mov is not None else 0,
        "frames": count,
        "profile": profile,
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
    info.update(frame_indices=frame_indices, plane_shapes=plane_shapes, native_layout="NCHW" if native.ndim == 4 else "packed",
                native_dtype=dtype.name, device=str(native.device), preview_matrix=preview_matrix)
    return rgb, mask, native, info
