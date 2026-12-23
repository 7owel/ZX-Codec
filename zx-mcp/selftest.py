# SPDX-License-Identifier: Apache-2.0
"""Run with python selftest.py ZX_EXE SAMPLES_DIR OUTPUT_DIR [--expect-version VER] [--expect-dll-sha256 HEX]."""
import argparse
import base64
import hashlib
import importlib.metadata
import io
import json
from pathlib import Path
import subprocess
import sys
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("zx_exe", type=Path)
parser.add_argument("samples_dir", type=Path)
parser.add_argument("output_dir", type=Path)
parser.add_argument("--expect-version", default=None, help="Expected loaded zxcodec package version")
parser.add_argument("--expect-dll-sha256", default=None, help="Expected 64-hex SHA-256 of loaded pyzx_core native lib")
cli_args = parser.parse_args()

import zxcodec
from zxcodec import VolumeReader


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _detect_loaded_version(pkg_file: Path) -> str | None:
    site_root = pkg_file.parents[1]
    for meta in sorted(site_root.glob("zx_codec-*.dist-info/METADATA")):
        for line in meta.read_text("utf-8", errors="replace").splitlines():
            if line.startswith("Version:"):
                return line.split(":", 1)[1].strip()
    mod_ver = getattr(zxcodec, "__version__", None)
    if isinstance(mod_ver, str) and mod_ver.strip():
        return mod_ver.strip()
    for dist in importlib.metadata.distributions():
        name = (dist.metadata.get("Name") or "").lower().replace("-", "_")
        if name == "zx_codec":
            return dist.version
    return None


def _find_native_lib(pkg_dir: Path) -> Path:
    for name in ("pyzx_core.dll", "pyzx_core.so", "pyzx_core.dylib"):
        cand = pkg_dir / name
        if cand.is_file():
            return cand
    raise FileNotFoundError(f"pyzx_core native library not found under {pkg_dir}")


zxcodec_file = Path(zxcodec.__file__).resolve()
loaded_version = _detect_loaded_version(zxcodec_file)
native_lib = _find_native_lib(zxcodec_file.parent)
native_sha256 = _sha256_file(native_lib)
print(
    f"zxcodec_module={zxcodec_file} version={loaded_version} "
    f"native={native_lib.name} sha256={native_sha256}",
    flush=True,
)
if cli_args.expect_version is not None:
    assert loaded_version == cli_args.expect_version, (
        f"zxcodec version mismatch: got {loaded_version!r}, expected {cli_args.expect_version!r} "
        f"(module={zxcodec_file})"
    )
if cli_args.expect_dll_sha256 is not None:
    assert native_sha256.lower() == cli_args.expect_dll_sha256.lower(), (
        f"native lib SHA-256 mismatch: got {native_sha256}, expected {cli_args.expect_dll_sha256} "
        f"(native={native_lib})"
    )

zx, samples, out = cli_args.zx_exe.resolve(), cli_args.samples_dir.resolve(), cli_args.output_dir.resolve()
proc = subprocess.Popen([sys.executable, "-B", Path(__file__).with_name("server.py"),
                         "--zx", zx, "--root", samples, "--out", out],
                        stdin=subprocess.PIPE, stdout=subprocess.PIPE)
seq = 0


def rpc(method, notify=False, *, null_params=False, error=None, **params):
    global seq
    seq += 1
    request = dict(jsonrpc="2.0", method=method, params=None if null_params else params)
    if not notify:
        request["id"] = seq
    proc.stdin.write(json.dumps(request).encode()+b"\n")
    proc.stdin.flush()
    if notify:
        return
    reply = json.loads(proc.stdout.readline())
    assert reply["jsonrpc"] == "2.0" and reply["id"] == seq, reply.get("error")
    if error is not None:
        assert "result" not in reply and reply["error"]["code"] == error, reply
        return
    assert "result" in reply, reply.get("error")
    return reply["result"]


def call(name, path, **args):
    response = rpc("tools/call", name=name, arguments=dict(path=str(path), **args))
    assert not response.get("isError"), response["content"][0]
    data = response["structuredContent"]
    if name != "zx_inspect":
        block = response["content"][1]
        image = base64.b64decode(block["data"], validate=True)
        assert Path(data["path"]).read_bytes() == image
        with Image.open(io.BytesIO(image)) as im:
            assert list(im.size) == data["size"]
            im.verify()
    print(name, path.name, args, data.get("size", data.get("format")), flush=True)
    return data


try:
    version = "2025-11-25"
    assert rpc("initialize", protocolVersion=version, capabilities={},
               clientInfo=dict(name="zx-test", version="1"))["protocolVersion"] == version
    rpc("notifications/initialized", notify=True)
    proc.stdin.write(b"\n \t\r\n")
    assert rpc("ping", null_params=True) == {}
    assert rpc("initialize", null_params=True)["protocolVersion"]
    rpc("tools/call", name="missing-tool", error=-32602)
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        outside = Path(tmp).resolve() / "outside.zxi"
        assert not outside.is_relative_to(samples)
        def denied(p):
            reply = rpc("tools/call", name="zx_inspect", arguments={"path": str(p)})
            assert reply["isError"] and reply["content"][0]["text"] == "File outside scope"
            return reply
        missing = denied(outside)
        outside.write_bytes(b"test")
        assert missing == denied(outside) == denied(samples / ".." / "outside.zxi")
    print("PASS null params, blank lines, unknown tool, root scope")
    assert {t["name"] for t in rpc("tools/list")["tools"]} == {"zx_inspect", "zx_preview", "zx_crop_roi"}
    sample_exts = ("zxi", "zxil", "zxf", "zxraw", "zxv1", "z3")
    sample_files = sorted(
        p for p in samples.iterdir()
        if p.is_file() and p.suffix.lower().lstrip(".") in sample_exts
    )
    assert sample_files, f"No sample files found in {samples}"
    seen_exts = set()
    tested_files = []
    tested_zxv1 = []
    z3_path = None
    for path in sample_files:
        suffix = path.suffix.lower().lstrip(".")
        seen_exts.add(suffix)
        meta = call("zx_inspect", path)
        call("zx_preview", path)
        kwargs = {}
        if suffix == "zxv1":
            print("Video timing", meta.get("fps"), meta["timing_note"])
            if zx.with_name("zxv1_capi.dll").is_file():
                assert meta["fps"] > 0
            call("zx_preview", path, frame=3, format="JPEG")
            tested_zxv1.append(path.name)
            tested_files.append(path.name)
            continue
        if suffix == "zxil":
            assert meta.get("pages"), meta
            for page in meta["pages"]:
                pb = page.get("ps_blend")
                assert isinstance(pb, dict) and pb.get("key") and pb.get("en") and pb.get("zh"), page
            kwargs = {"layer": 1}
        if suffix == "zxf":
            kwargs = {"channel": next(c["name"] for c in meta["channel_directory"] if "depth" in c["name"].lower())}
        if kwargs:
            call("zx_preview", path, **kwargs)
        if suffix == "z3":
            z3_path = path
            with VolumeReader(path) as src:
                for axis, plane in zip(("XY", "XZ", "YZ"), (src.read()[7], src.read()[:, 7], src.read()[:, :, 7])):
                    call("zx_preview", path, axis=axis, slice=7)
                    roi = call("zx_crop_roi", path, axis=axis, slice=7, rect=[8, 5, 16, 12])
                    assert np.array_equal(np.load(roi["native_path"]), plane[5:17, 8:24])
        elif suffix == "zxraw":
            assert isinstance(meta.get("crop_supported"), bool), meta
            if not meta["crop_supported"]:
                reply = rpc("tools/call", name="zx_crop_roi", arguments={"path": str(path), "rect": [8, 6, 16, 12]})
                assert reply.get("isError") and "RAW crop disabled under ZX_US_SAFE_FTO" in reply["content"][0]["text"], reply
                print("PASS zxraw crop_roi cleanly blocked under ZX_US_SAFE_FTO")
            else:
                roi = call("zx_crop_roi", path, rect=[8, 6, 16, 12], **kwargs)
                assert np.load(roi["native_path"]).shape[:2] == (12, 16)
        else:
            roi = call("zx_crop_roi", path, rect=[8, 6, 16, 12], **kwargs)
            assert np.load(roi["native_path"]).shape[:2] == (12, 16)
        tested_files.append(path.name)
    assert seen_exts == set(sample_exts), f"Missing sample formats: {set(sample_exts) - seen_exts}"
    expected_names = [p.name for p in sample_files]
    expected_zxv1 = [p.name for p in sample_files if p.suffix.lower() == ".zxv1"]
    assert tested_files == expected_names, f"Untested sample files: {set(expected_names) - set(tested_files)}"
    assert tested_zxv1 == expected_zxv1, f"Untested zxv1 files: {set(expected_zxv1) - set(tested_zxv1)}"
    builtin_seven = {"01.zxi", "02.zxil", "03.zxf", "04.zxraw", "05.zxv1", "06.zxv1", "07.z3"}
    if builtin_seven & set(expected_names):
        missing_builtin = sorted(builtin_seven - set(tested_files))
        assert not missing_builtin, f"Missing builtin 7 samples: {missing_builtin}"
        assert len(tested_zxv1) >= 2 and {"05.zxv1", "06.zxv1"}.issubset(set(tested_zxv1)), tested_zxv1
    assert z3_path is not None
    print("PASS zxv1 samples covered:", len(tested_zxv1), tested_zxv1, flush=True)
    print("PASS samples covered:", len(tested_files), tested_files, flush=True)
    for bad in (dict(slice=-1), dict(axis="YZ", slice=99999), dict(layer=1), dict(rect=[0,0,0,0])):
        assert rpc("tools/call", name="zx_preview", arguments=dict(path=str(z3_path), **bad))["isError"]
    assert rpc("ping") == {}

    # U-05 regression: verify extended Photoshop blend modes (ZXE1 edit tree) flow through zx.exe info -> zx_inspect
    zxil_dll = zx.with_name("zxil_capi.dll")
    if zxil_dll.is_file():
        import ctypes as c
        import struct
        class ZxilLayer(c.Structure):
            _fields_ = [
                ("x", c.c_int32), ("y", c.c_int32),
                ("width", c.c_uint32), ("height", c.c_uint32),
                ("channels", c.c_uint32), ("sample", c.c_uint32),
                ("opacity", c.c_uint32), ("blend", c.c_uint32),
                ("visible", c.c_uint32), ("levels", c.c_uint32),
                ("name", c.c_char_p),
                ("stored_x", c.c_int32), ("stored_y", c.c_int32),
                ("stored_width", c.c_uint32), ("stored_height", c.c_uint32),
            ]
        class ZxilSource(c.Structure):
            _fields_ = [("layer", ZxilLayer), ("pixels", c.c_void_p), ("bytes", c.c_size_t)]
        lib = c.CDLL(str(zxil_dll))
        lib.zxil_save_v22_tree.argtypes = [
            c.c_char_p, c.c_uint32, c.c_uint32, c.POINTER(ZxilSource),
            c.c_uint32, c.c_uint32, c.c_void_p, c.c_size_t,
            c.c_uint32, c.c_uint32, c.c_uint32, c.c_uint32, c.c_uint32,
            c.c_void_p, c.c_size_t,
        ]
        lib.zxil_save_v22_tree.restype = c.c_int
        test_modes = [
            ("Base", "norm", 0, "Normal", "正常"),
            ("SoftLight", "sLit", 0, "Soft Light", "柔光"),
            ("LinearDodge", "lddg", 0, "Linear Dodge (Add)", "线性减淡（添加）"),
            ("Multiply", "mul ", 1, "Multiply", "正片叠底"),
            ("HardMix", "hMix", 0, "Hard Mix", "实色混合"),
            ("Divide", "fdiv", 0, "Divide", "划分"),
            ("Color", "colr", 0, "Color", "颜色"),
            ("Dissolve", "diss", 0, "Dissolve", "溶解"),
        ]
        with tempfile.TemporaryDirectory() as tmp:
            tmp_dir = Path(tmp).resolve()
            ext_path = tmp_dir / "ps_blend_extended.zxil"
            w, h = 16, 16
            px = (c.c_uint8 * (w * h * 4))(*([180, 120, 60, 255] * (w * h)))
            srcs = (ZxilSource * (len(test_modes) + 1))()
            names_keep = []
            tree_chunks = [b"ZXE1", struct.pack("<I", len(test_modes))]
            for idx, (lname, tag, basic_blend, _en, _zh) in enumerate(test_modes):
                nb = lname.encode("utf-8")
                names_keep.append(nb)
                tag_u32 = int.from_bytes(tag.encode("ascii"), "big")
                srcs[idx].layer = ZxilLayer(0, 0, w, h, 4, 1, 65535, basic_blend, 1, 1, nb, 0, 0, w, h)
                srcs[idx].pixels = c.cast(px, c.c_void_p)
                srcs[idx].bytes = len(px)
                tree_chunks.append(struct.pack("<BBBBIII", 0, 1, 255, 0, tag_u32, idx, len(nb)) + nb)
            prev_name = b"Composite"
            names_keep.append(prev_name)
            srcs[len(test_modes)].layer = ZxilLayer(0, 0, w, h, 4, 1, 65535, 0, 1, 1, prev_name, 0, 0, w, h)
            srcs[len(test_modes)].pixels = c.cast(px, c.c_void_p)
            srcs[len(test_modes)].bytes = len(px)
            tree_bytes = b"".join(tree_chunks)
            rc = lib.zxil_save_v22_tree(
                str(ext_path).encode("utf-8"), w, h, srcs, len(test_modes), 1,
                None, 0, 256, 0, 1, 0, 0, tree_bytes, len(tree_bytes),
            )
            assert rc == 0, f"zxil_save_v22_tree failed rc={rc}"
            p2 = subprocess.Popen(
                [sys.executable, "-B", Path(__file__).with_name("server.py"),
                 "--zx", zx, "--root", tmp_dir, "--out", out],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            )
            try:
                p2.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": version}}).encode() + b"\n")
                p2.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "zx_inspect", "arguments": {"path": str(ext_path)}}}).encode() + b"\n")
                p2.stdin.flush()
                _ = json.loads(p2.stdout.readline())
                rep2 = json.loads(p2.stdout.readline())["result"]
                assert not rep2.get("isError"), rep2
                pages2 = rep2["structuredContent"]["pages"]
                assert len(pages2) == len(test_modes) + 1, pages2
                for page, (lname, tag, basic_blend, exp_en, exp_zh) in zip(pages2[:-1], test_modes):
                    assert page["name"] == lname and page["blend"] == basic_blend, page
                    assert page["ps_blend"] == {"key": tag, "en": exp_en, "zh": exp_zh}, (page, tag, exp_en, exp_zh)
                assert pages2[-1]["ps_blend"] == {"key": "norm", "en": "Normal", "zh": "正常"}, pages2[-1]
                print("PASS U-05 zx_inspect extended PS blend modes:", len(test_modes))
            finally:
                p2.stdin.close()
                assert p2.wait(timeout=10) == 0

    print("PASS", seq, "JSON-RPC messages")
finally:
    proc.stdin.close()
    assert proc.wait(timeout=10) == 0
