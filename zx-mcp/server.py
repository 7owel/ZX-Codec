# SPDX-License-Identifier: Apache-2.0
"""Local MCP stdio adapter for public ZX tools. No network or host automation."""
import argparse
import base64
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import uuid

import numpy as np
from PIL import Image

INT = {"type": "integer", "minimum": 0}
PATH = {"path": {"type": "string", "description": "Absolute file path under a configured root"}}
SELECT = {**PATH, "layer": INT, "channel": {"type": "string"},
          "axis": {"type": "string", "enum": ["XY", "XZ", "YZ"]}, "slice": INT,
          "frame": INT, "format": {"type": "string", "enum": ["PNG", "JPEG"]},
          "max_edge": {"type": "integer", "minimum": 64, "maximum": 4096}}
RECT = {"rect": {"type": "array", "items": INT, "minItems": 4, "maxItems": 4,
                 "description": "[x,y,width,height] in layer-local or slice coordinates"}}
SCHEMAS = {"zx_inspect": PATH, "zx_preview": SELECT, "zx_crop_roi": {**SELECT, **RECT}}
HELP = {
    "zx_inspect": "Inspect dimensions, layers, AOV names, volume shape or video timing before preview.",
    "zx_preview": "Preview one image, layer, normalized AOV, orthogonal slice or video frame. Indices start at zero.",
    "zx_crop_roi": "Read a native ROI of a raster, layer, AOV or volume slice. Returns lossless NPY and enlarged preview."
}
VERSIONS = ("2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05")


def check(ok, message):
    if not ok:
        raise ValueError(message)


def run(*args):
    result = subprocess.run([config.zx, *args], stdin=subprocess.DEVNULL, capture_output=True, timeout=90)
    check(result.returncode == 0, result.stderr.decode("utf8", "replace")[:512] or "ZX command failed")
    return json.loads(result.stdout)


def video_rate(path, info):
    # The optional public SDK has timestamps. Never infer VFR from an inverse time base.
    import ctypes as c
    n, d = info["time_base"]
    info["fps_if_one_tick_per_frame"] = d / n if n else None
    api = config.zx.with_name("zxv1_capi.dll")
    if not api.is_file() or not info["frames"]:
        info["timing_note"] = "No timing API. Inverse time base is only a nominal rate"
        return
    lib = c.CDLL(str(api))
    reader = c.c_void_p()
    check(lib.zxv1_reader_open(str(path).encode("utf8"), c.byref(reader)) == 0, "Video timing unavailable")
    try:
        def timestamp(index):
            time = (c.c_int64*2)()
            check(lib.zxv1_reader_time(reader, c.c_uint64(index), c.byref(time)) == 0, "Invalid timestamp")
            return tuple(time)
        first, _ = timestamp(0)
        last, duration = timestamp(info["frames"]-1)
        ticks = last + duration - first
        if ticks > 0 and n:
            info.update(fps=info["frames"]*d/(ticks*n), timing_note="Average over PTS span")
    finally:
        lib.zxv1_reader_close(reader)


_PS_BLEND_BASIC = {
    0: {"key": "norm", "en": "Normal", "zh": "正常"},
    1: {"key": "mul ", "en": "Multiply", "zh": "正片叠底"},
    2: {"key": "scrn", "en": "Screen", "zh": "滤色"},
    3: {"key": "over", "en": "Overlay", "zh": "叠加"},
}


def _ensure_zxil_ps_blend(info):
    if info.get("format") != "ZXIL":
        return
    for page in info.get("pages", ()):
        if isinstance(page, dict) and "ps_blend" not in page:
            base = _PS_BLEND_BASIC.get(page.get("blend"), {"key": "unknown", "en": "Unknown", "zh": "未知"})
            page["ps_blend"] = dict(base)


def inspect(path):
    if path.suffix.lower() == ".z3":
        from zxcodec import VolumeReader
        with VolumeReader(path) as reader:
            z, y, x = reader.shape
            return dict(format="Z3", width=x, height=y, depth=z, dtype=str(reader.dtype))
    info = run("info", path)
    if info["format"] == "ZXIL":
        _ensure_zxil_ps_blend(info)
    if info["format"] == "ZXV1":
        video_rate(path, info)
    return info


def area(rect, width, height):
    x, y, w, h = rect or [0, 0, width, height]
    check(w > 0 and h > 0 and x+w <= width and y+h <= height, "Rectangle outside image")
    check(w*h <= 64_000_000, "Use a smaller ROI")
    return x, y, w, h


def normalized(data):
    data = data.astype("f4")
    valid = np.isfinite(data) & (np.abs(data) < 1e20)
    check(valid.any(), "No finite display values")
    lo, hi = np.percentile(data[valid], [1, 99])
    if lo == hi:
        lo, hi = float(data[valid].min()), float(data[valid].max())
    result = np.zeros(data.shape, dtype="u1")
    if hi > lo:
        result[valid] = np.clip((data[valid]-lo)*(255/(hi-lo)), 0, 255)
    return Image.fromarray(result), [float(lo), float(hi)]


def render(path, info, opts, tmp, result):
    fmt = info["format"]
    w, h = info["width"], info["height"]
    rect = opts.get("rect")
    for key, expected in (("layer", "ZXIL"), ("frame", "ZXV1"), ("channel", "ZXF2"),
                          ("axis", "Z3"), ("slice", "Z3")):
        check(key not in opts or expected == fmt, f"{key} is not available for {fmt}")
    flags = []
    if fmt == "ZXIL":
        index = opts.get("layer", "preview" if info["stored_preview"] else 0)
        if index != "preview":
            check(index < info["layers"], "Layer out of range")
            page = info["pages"][index]
            w, h = page["width"], page["height"]
        flags = ["--layer", str(index)]
        result["layer"] = index
    if fmt == "ZXV1":
        frame = opts.get("frame", 0)
        check(frame < info["frames"] and not rect, "Select a valid frame without a rectangle")
        flags = ["--frame", str(frame)]
        result["frame"] = frame
    if fmt == "Z3":
        from zxcodec import VolumeReader
        axis = opts.get("axis", "XY")
        dims = dict(X=w, Y=h, Z=info["depth"])
        orth = next(k for k in dims if k not in axis)
        k = opts.get("slice", dims[orth]//2)
        check(k < dims[orth], "Slice out of range")
        x, y, w, h = area(rect, dims[axis[0]], dims[axis[1]])
        start = {axis[0]: x, axis[1]: y, orth: k}
        size = {axis[0]: w, axis[1]: h, orth: 1}
        box = tuple(d[c] for d in (start, size) for c in "ZYX")
        with VolumeReader(path) as reader:
            raw = reader.read(box, threads=4).reshape(h, w)
        result.update(axis=axis, slice=k, region_zyx=box)
    elif fmt == "ZXF2" and ("channel" in opts or rect):
        from zxcodec import read_hdr
        names = [c["name"] for c in info["channel_directory"]]
        name = opts.get("channel", names[0])
        check(name in names, "Unknown AOV. Call zx_inspect for exact names")
        box = area(rect, w, h)
        raw = read_hdr(path, channels=[name], roi=box, threads=4)[name]
        result["channel"] = name
    elif rect:
        x, y, w, h = area(rect, w, h)
        file = tmp / "roi.raw"
        layout = run("crop", path, file, "--rect", f"{x},{y},{w},{h}", *flags, "--threads", "4")
        check(layout["storage"] == 1, "Unsupported native layout")
        raw = np.fromfile(file, dtype={1:"u1", 2:"<u2", 3:"<f2", 4:"<f4"}[layout["dtype"]])
        raw = raw.reshape(h, w, layout["channels"])
        if raw.shape[2] == 1:
            raw = raw[:, :, 0]
    else:
        area(None, w, h)
        file = tmp / "image.ppm"
        run("preview", path, file, *flags, "--threads", "4")
        with Image.open(file) as img:
            return img.convert("RGB")
    result.update(dtype=str(raw.dtype), samples=raw.size, bytes=raw.nbytes)
    finite = raw[np.isfinite(raw)]
    if finite.size:
        result.update(min=float(finite.min()), max=float(finite.max()))
    if rect:
        target = config.out / (uuid.uuid4().hex + ".npy")
        np.save(target, raw, allow_pickle=False)
        result.update(native_path=str(target), rect=rect)
    if raw.ndim == 2:
        img, result["window"] = normalized(raw)
        return img
    scale = np.iinfo(raw.dtype).max if raw.dtype.kind == "u" else 1
    return Image.fromarray(np.clip(raw.astype("f4")*(255/scale), 0, 255).astype("u1"))


def call(name, opts):
    schema = SCHEMAS[name]
    check(isinstance(opts, dict) and opts.keys() <= schema.keys(), "Unknown arguments")
    for k, value in opts.items():
        spec = schema[k]
        if spec["type"] == "integer":
            check(type(value) == int and spec["minimum"] <= value <= spec.get("maximum", 2**31-1), k)
        elif k == "rect":
            check(isinstance(value, list) and len(value) == 4 and all(type(n) == int and n >= 0 for n in value), k)
        else:
            check(isinstance(value, str) and value and value in spec.get("enum", [value]), k)
    check(name != "zx_crop_roi" or "rect" in opts, "Missing rectangle")
    check("path" in opts, "Missing path")
    path = Path(opts["path"])
    check(path.is_absolute() and not str(path).startswith("\\\\"), "Use an absolute local path")
    # Reject lexically before asking the filesystem about any supplied path.
    check(".." not in path.parts and any(path.is_relative_to(root) for root in config.root),
          "File outside scope")
    try:
        path = path.resolve(strict=True)
    except (OSError, RuntimeError, ValueError):
        raise ValueError("File outside scope") from None
    # Resolve links and junctions, then enforce the same boundary again.
    check(any(path.is_relative_to(root) for root in config.root) and path.is_file() and
          path.suffix.lower() in (".zxi", ".zxti", ".zxil", ".zxraw", ".zxf", ".zxv1", ".z3"), "File outside scope")
    info = inspect(path)
    blocks = []
    result = info
    if name != "zx_inspect":
        result = {"source_format": info["format"]}
        with tempfile.TemporaryDirectory() as temp:
            img = render(path, info, opts, Path(temp), result)
        edge = opts.get("max_edge", 1024)
        if "rect" in opts and max(img.size) < edge:
            scale = min(8, edge//max(img.size))
            img = img.resize((img.width*scale, img.height*scale), Image.Resampling.NEAREST)
        img.thumbnail((edge, edge))
        jpg = opts.get("format") == "JPEG"
        file = config.out / (uuid.uuid4().hex + (".jpg" if jpg else ".png"))
        (img.convert("RGB") if jpg else img).save(file, quality=93)
        result.update(path=str(file), size=list(img.size))
        blocks.append(dict(type="image", mimeType="image/jpeg" if jpg else "image/png",
                           data=base64.b64encode(file.read_bytes()).decode("ascii")))
    blocks.insert(0, dict(type="text", text=json.dumps(result, ensure_ascii=False)))
    return dict(content=blocks, structuredContent=result)


class InvalidParams(ValueError):
    pass


def respond(request):
    method, params = request["method"], request.get("params", {})
    if params is None:
        params = {}
    if not isinstance(params, dict):
        raise InvalidParams("Expected named parameters")
    if method == "initialize":
        version = params.get("protocolVersion")
        return dict(protocolVersion=version if version in VERSIONS else VERSIONS[0],
                    capabilities={"tools": {}}, serverInfo=dict(name="zx-mcp", version="2.0.1"))
    if method == "ping":
        return {}
    if method == "tools/list":
        return {"tools": [dict(name=n, description=HELP[n], inputSchema=dict(
            type="object", properties=props, additionalProperties=False,
            required=["path", "rect"] if "rect" in props else ["path"])) for n, props in SCHEMAS.items()]}
    if method == "tools/call":
        if not isinstance(params.get("name"), str) or params["name"] not in SCHEMAS:
            raise InvalidParams("Unknown tool")
        try:
            return call(params["name"], params.get("arguments", {}))
        except Exception as exc:
            return dict(isError=True, content=[dict(type="text", text=str(exc)[:512])])
    raise LookupError(method)


def serve():
    for line in sys.stdin.buffer:
        if not line.strip():
            continue
        reply = dict(jsonrpc="2.0", id=None)
        try:
            req = json.loads(line)
            check(isinstance(req, dict) and req.get("jsonrpc") == "2.0" and
                  isinstance(req.get("method"), str), "Invalid request")
            if "id" not in req:
                continue
            reply["id"] = req["id"]
            reply["result"] = respond(req)
        except json.JSONDecodeError:
            reply["error"] = dict(code=-32700, message="Parse error")
        except InvalidParams as exc:
            reply["error"] = dict(code=-32602, message=str(exc))
        except LookupError:
            reply["error"] = dict(code=-32601, message="Method not found")
        except Exception as exc:
            reply["error"] = dict(code=-32600, message=str(exc))
        sys.stdout.buffer.write((json.dumps(reply, ensure_ascii=False, allow_nan=False)+"\n").encode("utf8"))
        sys.stdout.buffer.flush()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", action="append", type=Path, required=True)
    parser.add_argument("--zx", type=Path, default=shutil.which("zx"))
    parser.add_argument("--out", type=Path, default=Path(tempfile.gettempdir()) / "zx-mcp")
    config = parser.parse_args()
    config.root = [p.resolve(strict=True) for p in config.root]
    if not config.zx or not config.zx.is_file() or not all(p.is_dir() for p in config.root):
        parser.error("Set --zx to the public CLI and --root to a media directory")
    config.zx = config.zx.resolve()
    config.out = config.out.resolve()
    config.out.mkdir(exist_ok=True, parents=True)
    serve()
