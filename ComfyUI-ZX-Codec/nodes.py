"""ComfyUI Custom Nodes for ZX Codec (`.zxi`, `.zxil`, `.zxf`, `.zxv1` / `.mov`)."""
from __future__ import annotations

import json
import os
from pathlib import Path
from urllib.parse import urlsplit

import numpy as np
import zxcodec

from .zx_bridge import (
    from_numpy,
    image_and_mask,
    load_video_frames,
    raster_alpha_mode,
    save_zxf_file,
    save_zxi_file,
    save_zxil_file,
    save_zxv1_video,
    to_numpy,
)


def _thread_input():
    return "INT", {"default": 4, "min": 0, "max": 64}


def _default_output_dir() -> Path:
    try:
        import folder_paths  # type: ignore
        return Path(folder_paths.get_output_directory())
    except ImportError:
        return Path.cwd() / "output"


def _resolve_output_prefix(base_dir: Path, prefix: str) -> tuple[Path, str]:
    if not prefix or "\x00" in prefix:
        raise ValueError("filename_prefix must be a non-empty relative path")
    rel = Path(prefix)
    if rel.is_absolute() or rel.drive or ".." in rel.parts:
        raise ValueError("filename_prefix must stay inside the output directory")
    base_resolved = base_dir.resolve()
    folder = (base_resolved / rel.parent).resolve()
    try:
        folder.relative_to(base_resolved)
    except ValueError:
        raise ValueError("filename_prefix escapes the output directory") from None
    folder.mkdir(parents=True, exist_ok=True)
    stem = rel.name
    if not stem or stem in (".", ".."):
        raise ValueError("filename_prefix must include a valid file stem")
    return folder, stem


def _reserve_numbered_path(base_dir: Path, prefix: str, suffix: str) -> Path:
    folder, stem = _resolve_output_prefix(base_dir, prefix)
    idx = 1
    while True:
        cand = folder / f"{stem}_{idx:05d}{suffix}"
        try:
            fd = os.open(str(cand), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
        except FileExistsError:
            idx += 1
            continue
        os.close(fd)
        return cand


def _file_fingerprint(file_path: str):
    try:
        st = Path(file_path).stat()
        return st.st_mtime_ns, st.st_size
    except OSError:
        return float("nan")


def _reserve_numbered_pair(output_dir: Path, filename_prefix: str, ext1: str, ext2: str) -> tuple[Path, Path]:
    base_dir, stem = _resolve_output_prefix(output_dir, filename_prefix)
    idx = 1
    while idx <= 100_000:
        p1 = base_dir / f"{stem}_{idx:05d}{ext1}"
        p2 = base_dir / f"{stem}_{idx:05d}{ext2}"
        fd1 = None
        fd2 = None
        try:
            fd1 = os.open(str(p1), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            fd2 = os.open(str(p2), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            return p1, p2
        except FileExistsError:
            if fd1 is not None:
                os.close(fd1)
                fd1 = None
                _cleanup_empty_placeholder(p1)
            idx += 1
            continue
        except Exception:
            if fd1 is not None:
                os.close(fd1)
                fd1 = None
                _cleanup_empty_placeholder(p1)
            raise
        finally:
            if fd1 is not None:
                os.close(fd1)
            if fd2 is not None:
                os.close(fd2)
    raise RuntimeError(f"Could not reserve numbered output pair for prefix {filename_prefix!r}")


def _cleanup_empty_placeholder(path: Path) -> None:
    try:
        if path.is_file() and path.stat().st_size == 0:
            path.unlink()
    except OSError:
        pass


def _roi(value: str):
    if not value.strip():
        return None
    items = value.split(",")
    if len(items) != 4:
        raise ValueError("Use x,y,width,height for the ROI")
    try:
        x, y, width, height = (int(item.strip()) for item in items)
    except ValueError:
        raise ValueError("ROI coordinates and dimensions must be integers") from None
    if min(x, y) < 0 or min(width, height) < 1:
        raise ValueError("ROI coordinates must be nonnegative and dimensions must be positive")
    return x, y, width, height


def _read_raster(reader, layer, level, roi, threads):
    if roi is None:
        return reader.read(level=level, layer=layer, threads=threads)
    return reader.read_tile(*roi, level=level, layer=layer, threads=threads)


class ZXSaveImage:
    """Save 8-bit or 16-bit lossless RGB or RGBA images."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "images": ("IMAGE",),
                "filename_prefix": ("STRING", {"default": "ZX/zxi"}),
                "bit_depth": (["16-bit", "8-bit"], {"default": "16-bit"}),
                "preset": (["fast", "compact"], {"default": "fast"}),
                "threads": _thread_input(),
            },
            "optional": {
                "mask": ("MASK",),
                "invert_comfy_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("STRING",)
    RETURN_NAMES = ("saved_paths_json",)
    FUNCTION = "save"
    OUTPUT_NODE = True
    CATEGORY = "ZX Codec/Image"

    def save(self, images, filename_prefix="ZX/zxi", bit_depth="16-bit", preset="fast", threads=4, mask=None, invert_comfy_mask=True):
        imgs = np.clip(to_numpy(images).astype(np.float32, copy=False), 0.0, 1.0)
        masks = np.clip(to_numpy(mask).astype(np.float32, copy=False), 0.0, 1.0) if mask is not None else None
        out_dir = _default_output_dir()
        scale = 65535.0 if bit_depth == "16-bit" else 255.0
        dtype = np.uint16 if bit_depth == "16-bit" else np.uint8
        saved = []

        if masks is not None:
            if masks.ndim == 2:
                masks = masks[None, :, :]
            if masks.shape[0] not in (1, imgs.shape[0]):
                raise ValueError(
                    f"ZXSaveImage mask batch count ({masks.shape[0]}) must be 1 (broadcast) or match images batch count ({imgs.shape[0]})."
                )
            if masks.shape[1:3] != imgs.shape[1:3]:
                raise ValueError(
                    f"ZXSaveImage mask spatial shape {tuple(masks.shape[1:3])} does not match image shape {tuple(imgs.shape[1:3])}."
                )

        for i in range(imgs.shape[0]):
            rgb = imgs[i, :, :, :3]
            if masks is not None:
                m_i = masks[0] if masks.shape[0] == 1 else masks[i]
                alpha = (1.0 - m_i) if invert_comfy_mask else m_i
                rgba = np.concatenate([rgb, alpha[..., None]], axis=-1)
                q_arr = np.rint(rgba * scale).astype(dtype)
            elif imgs.shape[-1] >= 4:
                q_arr = np.rint(imgs[i, :, :, :4] * scale).astype(dtype)
            else:
                q_arr = np.rint(rgb * scale).astype(dtype)
            dst = _reserve_numbered_path(out_dir, filename_prefix, ".zxi")
            try:
                nbytes = save_zxi_file(dst, q_arr, compact=(preset == "compact"), threads=threads)
            except Exception:
                _cleanup_empty_placeholder(dst)
                raise
            saved.append({"path": dst.as_posix(), "bytes": nbytes, "bit_depth": bit_depth})

        return (json.dumps(saved, ensure_ascii=False),)


class ZXLoadImage:
    """Load `.zxi` or `.zxil` (any layer, pyramid level, or viewport ROI) into ComfyUI IMAGE + MASK."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "file_path": ("STRING", {"default": ""}),
                "layer_index": ("INT", {"default": -1, "min": -1, "max": 255}),
                "pyramid_level": ("INT", {"default": 0, "min": 0, "max": 12}),
                "threads": _thread_input(),
            },
            "optional": {
                "roi_xywh": ("STRING", {"default": ""}),
                "invert_alpha_to_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("IMAGE", "MASK", "STRING")
    RETURN_NAMES = ("image", "mask", "info_json")
    FUNCTION = "load"
    CATEGORY = "ZX Codec/Image"

    @classmethod
    def IS_CHANGED(cls, file_path, **kwargs):
        return _file_fingerprint(file_path)

    def load(self, file_path: str, layer_index: int = -1, pyramid_level: int = 0, threads: int = 4, roi_xywh: str = "", invert_alpha_to_mask: bool = True):
        roi = _roi(roi_xywh)
        info = zxcodec.probe(file_path)
        if info["format"] in ("ZXH3", "ZXH4", "ZXP1", "ZXL2"):
            arr = zxcodec.imread(file_path, roi=roi, threads=min(threads, 4))
        else:
            layer = None if layer_index < 0 else layer_index
            with zxcodec.RasterReader(file_path) as reader:
                arr = _read_raster(reader, layer, pyramid_level, roi, threads)
        rgb, mask = image_and_mask(arr, invert_alpha_to_mask, info.get("alpha"))
        return rgb, mask, json.dumps(info, ensure_ascii=False)


class ZXSaveLayeredPhotoshop:
    """Save a ComfyUI image batch as a multi-layer `.zxil v2` workfile that opens natively in Photoshop (2023+)."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "layer_images": ("IMAGE",),
                "filename_prefix": ("STRING", {"default": "ZX/ps_layered"}),
                "layer_names_csv": ("STRING", {"default": "Background,Subject,Lighting,FX"}),
                "bit_depth": (["16-bit", "8-bit"], {"default": "16-bit"}),
                "tile_size": ([512, 256, 1024], {"default": 512}),
                "preset": (["fast", "compact"], {"default": "fast"}),
                "include_composite_preview": ("BOOLEAN", {"default": True}),
                "threads": _thread_input(),
            },
            "optional": {
                "layer_masks": ("MASK",),
                "invert_comfy_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("STRING", "INT")
    RETURN_NAMES = ("zxil_path", "file_bytes")
    FUNCTION = "save_layered"
    OUTPUT_NODE = True
    CATEGORY = "ZX Codec/Photoshop"

    def save_layered(
        self,
        layer_images,
        filename_prefix="ZX/ps_layered",
        layer_names_csv="Background,Subject,Lighting,FX",
        bit_depth="16-bit",
        tile_size=512,
        preset="fast",
        include_composite_preview=True,
        threads=4,
        layer_masks=None,
        invert_comfy_mask=True,
    ):
        imgs = np.clip(to_numpy(layer_images).astype(np.float32, copy=False), 0.0, 1.0)
        masks = np.clip(to_numpy(layer_masks).astype(np.float32, copy=False), 0.0, 1.0) if layer_masks is not None else None
        names = [n.strip() for n in layer_names_csv.split(",") if n.strip()]
        n_layers, h, w, _ = imgs.shape
        if masks is not None:
            if masks.ndim == 2:
                masks = masks[None, ...]
            if masks.shape[0] not in (1, n_layers):
                raise ValueError(
                    f"layer_masks batch size ({masks.shape[0]}) must be 1 (broadcast) or match layer_images ({n_layers})"
                )
            if masks.shape[1:] != (h, w):
                raise ValueError(
                    f"layer_masks spatial size {masks.shape[1:]} does not match layer_images {(h, w)}"
                )
        scale = 65535.0 if bit_depth == "16-bit" else 255.0
        dtype = np.uint16 if bit_depth == "16-bit" else np.uint8

        layer_specs = []
        if include_composite_preview:
            comp_rgb = np.zeros((h, w, 3), dtype=np.float32)
            comp_a = np.zeros((h, w, 1), dtype=np.float32)

        for i in range(n_layers):
            rgb = imgs[i, :, :, :3]
            if masks is not None:
                m_i = masks[0] if masks.shape[0] == 1 else masks[i]
                alpha = ((1.0 - m_i) if invert_comfy_mask else m_i)[..., None]
            else:
                alpha = np.ones((h, w, 1), dtype=np.float32)

            rgba_f = np.concatenate([rgb, alpha], axis=-1)
            name = names[i] if i < len(names) else f"Layer {i + 1}"
            layer_specs.append((name, np.rint(rgba_f * scale).astype(dtype)))
            if include_composite_preview:
                # Straight-alpha over, in the supplied layer order.
                out_a = alpha + comp_a * (1.0 - alpha)
                safe_a = np.where(out_a > 0, out_a, 1.0)
                comp_rgb = (rgb * alpha + comp_rgb * comp_a * (1.0 - alpha)) / safe_a
                comp_a = out_a

        preview_arr = None
        if include_composite_preview:
            prev_rgba = np.concatenate([np.clip(comp_rgb, 0.0, 1.0), np.clip(comp_a, 0.0, 1.0)], axis=-1)
            preview_arr = np.rint(prev_rgba * scale).astype(dtype)

        dst = _reserve_numbered_path(_default_output_dir(), filename_prefix, ".zxil")
        try:
            fbytes = save_zxil_file(
                dst, layer_specs,
                preview=preview_arr, tile_size=int(tile_size), compact=(preset == "compact"), threads=threads,
            )
        except Exception:
            _cleanup_empty_placeholder(dst)
            raise
        return (dst.as_posix(), fbytes)


class ZXSaveBlenderHDR:
    """Save linear FP32/FP16 Beauty + optional Depth/Normal/Alpha passes to `.zxf` (`ZXF2`) for Blender (4.2–5.x)."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "beauty_hdr": ("IMAGE",),
                "filename_prefix": ("STRING", {"default": "ZX/blender_aov"}),
                "precision": (["FP16", "FP32"], {"default": "FP16"}),
                "preset": (["Compact", "Fast"], {"default": "Compact"}),
                "threads": _thread_input(),
            },
            "optional": {
                "alpha_mask": ("MASK",),
                "depth_map": ("MASK",),
                "normal_map": ("IMAGE",),
                "invert_comfy_mask": ("BOOLEAN", {"default": True}),
                "alpha_mode": (["straight", "premultiplied"], {"default": "straight"}),
            },
        }

    RETURN_TYPES = ("STRING", "INT")
    RETURN_NAMES = ("zxf_path", "file_bytes")
    FUNCTION = "save_hdr"
    OUTPUT_NODE = True
    CATEGORY = "ZX Codec/Blender HDR"

    def save_hdr(self, beauty_hdr, filename_prefix="ZX/blender_aov", precision="FP16", preset="Compact", threads=4, alpha_mask=None, depth_map=None, normal_map=None, invert_comfy_mask=True, alpha_mode="straight"):
        beauty = to_numpy(beauty_hdr).astype(np.float32, copy=False)
        if beauty.ndim != 4 or beauty.shape[-1] < 3:
            raise ValueError(f"beauty_hdr must have shape (B, H, W, >=3), got {beauty.shape}")
        batch, h, w, _ = beauty.shape
        dt = np.float16 if precision == "FP16" else np.float32

        def _prep_optional(arr, name, is_image=False):
            if arr is None:
                return None
            a = to_numpy(arr).astype(np.float32, copy=False)
            if not is_image and a.ndim == 2:
                a = a[None, ...]
            expected_ndim = 4 if is_image else 3
            if a.ndim != expected_ndim:
                raise ValueError(f"{name} expected {expected_ndim}D tensor, got shape {a.shape}")
            if a.shape[0] not in (1, batch):
                raise ValueError(f"{name} batch size ({a.shape[0]}) must be 1 (broadcast) or match beauty_hdr ({batch})")
            if a.shape[1:3] != (h, w):
                raise ValueError(f"{name} spatial size {a.shape[1:3]} does not match beauty_hdr {(h, w)}")
            return a

        alpha_arr = _prep_optional(alpha_mask, "alpha_mask", is_image=False)
        depth_arr = _prep_optional(depth_map, "depth_map", is_image=False)
        normal_arr = _prep_optional(normal_map, "normal_map", is_image=True)

        out_dir = _default_output_dir()
        saved = []
        total_bytes = 0
        for i in range(batch):
            rgb = beauty[i, :, :, :3]
            alpha_plane = None
            if alpha_arr is not None:
                m = alpha_arr[0] if alpha_arr.shape[0] == 1 else alpha_arr[i]
                alpha_plane = (1.0 - m) if invert_comfy_mask else m
                if alpha_mode == "premultiplied":
                    rgb = rgb * alpha_plane[..., None]
            chans: dict[str, np.ndarray] = {
                "R": rgb[:, :, 0].astype(dt),
                "G": rgb[:, :, 1].astype(dt),
                "B": rgb[:, :, 2].astype(dt),
            }
            if alpha_plane is not None:
                chans["A"] = alpha_plane.astype(dt)
            if depth_arr is not None:
                d = depth_arr[0] if depth_arr.shape[0] == 1 else depth_arr[i]
                chans["Depth.Z"] = d.astype(np.float32)
            if normal_arr is not None:
                nrm = (normal_arr[0] if normal_arr.shape[0] == 1 else normal_arr[i])[:, :, :3]
                chans["Normal.X"] = nrm[:, :, 0].astype(dt)
                chans["Normal.Y"] = nrm[:, :, 1].astype(dt)
                chans["Normal.Z"] = nrm[:, :, 2].astype(dt)

            dst = _reserve_numbered_path(out_dir, filename_prefix, ".zxf")
            try:
                fbytes = save_zxf_file(dst, chans, preset=preset, threads=threads)
            except Exception:
                _cleanup_empty_placeholder(dst)
                raise
            saved.append({"index": i, "path": dst.as_posix(), "bytes": fbytes})
            total_bytes += fbytes

        if batch == 1:
            return (saved[0]["path"], total_bytes)
        return (json.dumps(saved, ensure_ascii=False), total_bytes)


class ZXLoadBlenderHDR:
    """Load multi-channel `.zxf` (`ZXF1`/`ZXF2`) plates into ComfyUI linear float IMAGE + Depth/Alpha."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "file_path": ("STRING", {"default": ""}),
                "r_channel": ("STRING", {"default": "R"}),
                "g_channel": ("STRING", {"default": "G"}),
                "b_channel": ("STRING", {"default": "B"}),
                "a_or_depth_channel": ("STRING", {"default": "Depth.Z"}),
                "threads": _thread_input(),
            }
        }

    RETURN_TYPES = ("IMAGE", "MASK", "STRING")
    RETURN_NAMES = ("hdr_image", "extra_plane", "channels_json")
    FUNCTION = "load_hdr"
    CATEGORY = "ZX Codec/Blender HDR"

    @classmethod
    def IS_CHANGED(cls, file_path, **kwargs):
        return _file_fingerprint(file_path)

    def load_hdr(self, file_path: str, r_channel="R", g_channel="G", b_channel="B", a_or_depth_channel="Depth.Z", threads=4):
        planes = zxcodec.read_hdr(file_path, threads=threads)
        sample_plane = next(iter(planes.values()))
        h, w = sample_plane.shape
        zeros = np.zeros((h, w), dtype=np.float32)
        rgb = np.stack([
            planes.get(r_channel, zeros).astype(np.float32),
            planes.get(g_channel, zeros).astype(np.float32),
            planes.get(b_channel, zeros).astype(np.float32),
        ], axis=-1)[None, ...]
        extra = planes.get(a_or_depth_channel, zeros).astype(np.float32)[None, ...]
        meta = {k: str(v.dtype) for k, v in planes.items()}
        return (from_numpy(rgb), from_numpy(extra), json.dumps(meta, ensure_ascii=False))


class ZXSaveResolveVideo:
    """Export ComfyUI frame batches to lossless `.zxv1` / `.mov` (`straight_16_rgba`, `straight_8_rgba`, `lossless_intermediate`) via the `zx-codec` wheel."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "images": ("IMAGE",),
                "filename_prefix": ("STRING", {"default": "ZX/resolve_clip"}),
                "fps": ("INT", {"default": 30, "min": 1, "max": 240}),
                "profile": (["straight_16_rgba", "straight_8_rgba", "lossless_intermediate"], {"default": "straight_16_rgba"}),
                "mux_resolve_mov": ("BOOLEAN", {"default": True}),
                "threads": _thread_input(),
            },
            "optional": {
                "alpha_masks": ("MASK",),
                "invert_comfy_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("STRING", "STRING", "STRING")
    RETURN_NAMES = ("zxv1_path", "mov_path", "stats_json")
    FUNCTION = "save_video"
    OUTPUT_NODE = True
    CATEGORY = "ZX Codec/DaVinci Resolve"

    def save_video(self, images, filename_prefix="ZX/resolve_clip", fps=30, profile="straight_16_rgba", mux_resolve_mov=True, threads=4, alpha_masks=None, invert_comfy_mask=True):
        raw_imgs = np.clip(to_numpy(images).astype(np.float32, copy=False), 0.0, 1.0)
        imgs = raw_imgs[:, :, :, :3]
        alphas = None
        if alpha_masks is not None:
            m = np.clip(to_numpy(alpha_masks).astype(np.float32, copy=False), 0.0, 1.0)
            alphas = (1.0 - m) if invert_comfy_mask else m
        elif raw_imgs.shape[-1] >= 4:
            alphas = raw_imgs[:, :, :, 3]
        if mux_resolve_mov:
            dst, mov_dst = _reserve_numbered_pair(_default_output_dir(), filename_prefix, ".zxv1", ".mov")
        else:
            dst = _reserve_numbered_path(_default_output_dir(), filename_prefix, ".zxv1")
            mov_dst = None
        try:
            stats = save_zxv1_video(dst, imgs, frames_alpha=alphas, fps=fps, profile=profile, mux_mov=mux_resolve_mov, threads=threads)
        except Exception:
            _cleanup_empty_placeholder(dst)
            if mov_dst is not None:
                _cleanup_empty_placeholder(mov_dst)
            raise
        return (stats["zxv1_path"], stats["mov_path"], json.dumps(stats, ensure_ascii=False))


class ZXLoadVideoFrames:
    """Load local `.zxv1` or `.mov` frame batches into preallocated CPU/CUDA tensors."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "file_path": ("STRING", {"default": ""}),
                "frame_indices": ("STRING", {"default": "0"}),
                "workers": ("INT", {"default": 4, "min": 1, "max": 32}),
                "device": (["cpu", "cuda"], {"default": "cpu"}),
            },
            "optional": {
                "invert_alpha_to_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("IMAGE", "MASK", "ZX_NATIVE_VIDEO", "STRING")
    RETURN_NAMES = ("images", "masks", "native_frames", "info_json")
    FUNCTION = "load_frames"
    CATEGORY = "ZX Codec/Video"

    @classmethod
    def IS_CHANGED(cls, file_path, **kwargs):
        return _file_fingerprint(file_path)

    def load_frames(self, file_path, frame_indices="0", workers=4, device="cpu", invert_alpha_to_mask=True):
        try:
            indices = [int(value.strip()) for value in frame_indices.split(",")]
        except ValueError:
            raise ValueError("Enter comma-separated frame indices, such as 7,2,7") from None
        images, masks, native, info = load_video_frames(
            Path(file_path), indices, workers=workers, device=device, invert_alpha=invert_alpha_to_mask,
        )
        return images, masks, native, json.dumps(info, ensure_ascii=False)


class ZXLoadRemoteImage:
    """Read a ZXI / ZXIL region over exact HTTP range requests."""

    @classmethod
    def INPUT_TYPES(cls):
        return {
            "required": {
                "url": ("STRING", {"default": ""}),
                "roi_xywh": ("STRING", {"default": "0,0,128,128"}),
                "layer_index": ("INT", {"default": -1, "min": -1, "max": 255}),
                "pyramid_level": ("INT", {"default": 0, "min": 0, "max": 12}),
                "threads": _thread_input(),
            },
            "optional": {
                "invert_alpha_to_mask": ("BOOLEAN", {"default": True}),
            },
        }

    RETURN_TYPES = ("IMAGE", "MASK", "STRING")
    RETURN_NAMES = ("image", "mask", "info_json")
    FUNCTION = "load_remote"
    CATEGORY = "ZX Codec/Image"

    @classmethod
    def IS_CHANGED(cls, **kwargs):
        # A URL may refer to a different object on the next queue execution.
        return float("nan")

    def load_remote(self, url, roi_xywh="0,0,128,128", layer_index=-1, pyramid_level=0, threads=4,
                    invert_alpha_to_mask=True):
        url = url.strip()
        parsed = urlsplit(url)
        if parsed.scheme not in ("http", "https") or not parsed.hostname:
            raise ValueError("Enter an HTTP or HTTPS URL for a ZXI or ZXIL image")
        roi = _roi(roi_xywh)
        layer = None if layer_index < 0 else layer_index
        with zxcodec.open_range(url) as source, zxcodec.RasterReader(source) as reader:
            level_width, level_height = reader.size(level=pyramid_level, layer=layer)
            pixels = _read_raster(reader, layer, pyramid_level, roi, threads)
            alpha_mode = raster_alpha_mode(reader)
            info = {
                "format": "ZXIL" if reader.open_read_bytes is not None else "ZXI",
                "width": level_width,
                "height": level_height,
                "layers": reader.layer_count,
                "has_preview": reader.has_preview,
                "layer_index": layer_index,
                "pyramid_level": pyramid_level,
                "roi_xywh": roi,
                "object_bytes": source.size,
                "http_range": source.stats,
            }
            if alpha_mode is not None:
                info["alpha"] = alpha_mode
        images, mask = image_and_mask(pixels, invert_alpha_to_mask, alpha_mode)
        return images, mask, json.dumps(info, ensure_ascii=False)


NODE_CLASS_MAPPINGS = {
    "ZXSaveImage": ZXSaveImage,
    "ZXLoadImage": ZXLoadImage,
    "ZXSaveLayeredPhotoshop": ZXSaveLayeredPhotoshop,
    "ZXSaveBlenderHDR": ZXSaveBlenderHDR,
    "ZXLoadBlenderHDR": ZXLoadBlenderHDR,
    "ZXSaveResolveVideo": ZXSaveResolveVideo,
    "ZXLoadVideoFrames": ZXLoadVideoFrames,
    "ZXLoadRemoteImage": ZXLoadRemoteImage,
}

NODE_DISPLAY_NAME_MAPPINGS = {
    "ZXSaveImage": "ZX Save Image (.zxi 8/16-bit Lossless)",
    "ZXLoadImage": "ZX Load Image / Layer / ROI (.zxi / .zxil)",
    "ZXSaveLayeredPhotoshop": "ZX Save Layered Photoshop (.zxil v2)",
    "ZXSaveBlenderHDR": "ZX Save Blender Multi-Pass HDR (.zxf)",
    "ZXLoadBlenderHDR": "ZX Load Blender Multi-Pass HDR (.zxf)",
    "ZXSaveResolveVideo": "ZX Save DaVinci Resolve Video (.zxv1 / .mov)",
    "ZXLoadVideoFrames": "ZX Load Video Frames (.zxv1 / .mov)",
    "ZXLoadRemoteImage": "ZX Load Remote Image / ROI (HTTP)",
}
