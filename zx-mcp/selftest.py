# SPDX-License-Identifier: Apache-2.0
"""Run with python selftest.py ZX_EXE SAMPLES_DIR OUTPUT_DIR."""
import base64
import io
import json
from pathlib import Path
import subprocess
import sys
import numpy as np
from PIL import Image
from zxcodec import VolumeReader

zx, samples, out = [Path(p).resolve() for p in sys.argv[1:]]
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
    for suffix in ("zxi", "zxil", "zxf", "zxraw", "zxv1", "z3"):
        path = next(samples.glob("*."+suffix))
        meta = call("zx_inspect", path)
        call("zx_preview", path)
        kwargs = {}
        if suffix == "zxv1":
            print("Video timing", meta.get("fps"), meta["timing_note"])
            if zx.with_name("zxv1_capi.dll").is_file():
                assert meta["fps"] > 0
            call("zx_preview", path, frame=3, format="JPEG")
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
            with VolumeReader(path) as src:
                for axis, plane in zip(("XY", "XZ", "YZ"), (src.read()[7], src.read()[:, 7], src.read()[:, :, 7])):
                    call("zx_preview", path, axis=axis, slice=7)
                    roi = call("zx_crop_roi", path, axis=axis, slice=7, rect=[8, 5, 16, 12])
                    assert np.array_equal(np.load(roi["native_path"]), plane[5:17, 8:24])
        else:
            roi = call("zx_crop_roi", path, rect=[8, 6, 16, 12], **kwargs)
            assert np.load(roi["native_path"]).shape[:2] == (12, 16)
    for bad in (dict(slice=-1), dict(axis="YZ", slice=99999), dict(layer=1), dict(rect=[0,0,0,0])):
        assert rpc("tools/call", name="zx_preview", arguments=dict(path=str(path), **bad))["isError"]
    assert rpc("ping") == {}

    # Extended Photoshop blend modes regression: verify ZXE1 edit tree flows through zx.exe info -> zx_inspect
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
                print("PASS extended_ps_blend_modes zx_inspect:", len(test_modes))
            finally:
                p2.stdin.close()
                assert p2.wait(timeout=10) == 0

    print("PASS", seq, "JSON-RPC messages")
finally:
    proc.stdin.close()
    assert proc.wait(timeout=10) == 0
