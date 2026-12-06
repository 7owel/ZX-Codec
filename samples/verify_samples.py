"""Standalone bit-level conformance verifier for bundled ZXI, ZXIL, and ZXV1 vectors (Python 3.14+ stdlib, or Python 3.10+ with `zstandard`)."""
from __future__ import annotations

import argparse
try:
    from compression import zstd as _stdlib_zstd
except ImportError:
    _stdlib_zstd = None
    try:
        import zstandard as _zstandard
    except ImportError:
        _zstandard = None
else:
    _zstandard = None
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent / "vectors"
MAX_DIM = 300_000
MAX_STRIPE_BYTES = 1 << 30


def decompress_zstd_exact(payload: bytes) -> bytes:
    if _stdlib_zstd is not None:
        dec = _stdlib_zstd.ZstdDecompressor()
        out = dec.decompress(payload)
        assert len(out) > 0 and dec.eof and not dec.unused_data
        return out
    if _zstandard is not None:
        dec = _zstandard.ZstdDecompressor().decompressobj()
        out = dec.decompress(payload)
        assert len(out) > 0 and dec.eof and not dec.unused_data
        return out
    raise RuntimeError(
        "Zstandard support requires Python 3.14+ (stdlib compression.zstd) "
        "or installing the optional 'zstandard' package on Python 3.10-3.13."
    )


def parse_zxi_header_and_check(data: bytes) -> dict:
    """Strict ZXI27S structural parser enforcing specification bounds and exact EOF."""
    if len(data) < 32 or data[:8] != b"ZXI27S\r\n":
        raise ValueError("Invalid or truncated ZXI27S header")
    w, h, s, icc_len, ch, depth, alpha, fam, req = struct.unpack_from("<IIIIBBBBI", data, 8)
    if req != 0:
        raise ValueError(f"Unsupported required feature bits: {req}")
    if not (1 <= w <= MAX_DIM and 1 <= h <= MAX_DIM):
        raise ValueError(f"Dimension out of specification bounds [1, {MAX_DIM}]: {w}x{h}")
    if not (1 <= s <= h):
        raise ValueError(f"Invalid nominal stripe rows: {s}")
    if ch not in (3, 4) or depth not in (8, 10, 16) or alpha > 2 or (ch == 3 and alpha != 0):
        raise ValueError("Invalid channel/depth/alpha declaration")
    bpp = ch * (1 if depth == 8 else 2)
    if w * s * bpp > MAX_STRIPE_BYTES:
        raise ValueError("Uncompressed stripe exceeds 1 GiB specification limit")
    nstripes = (h + s - 1) // s
    prefix = 32 + icc_len + 8 * nstripes
    if prefix > len(data):
        raise ValueError("Truncated ICC or stripe directory")
    lengths = struct.unpack_from(f"<{nstripes}Q", data, 32 + icc_len)
    if any(length == 0 for length in lengths):
        raise ValueError("Zero-length stripe")
    pos = prefix
    stripes = []
    for length in lengths:
        if length > len(data) - pos:
            raise ValueError("Truncated stripe payload")
        stripes.append(data[pos : pos + length])
        pos += length
    if pos != len(data):
        raise ValueError("Trailing bytes after final ZXI stripe")
    return dict(w=w, h=h, s=s, icc_len=icc_len, ch=ch, depth=depth, alpha=alpha, fam=fam, stripes=stripes)


def check_zxi_minimum() -> None:
    data = (ROOT / "minimum.zxi").read_bytes()
    parsed = parse_zxi_header_and_check(data)
    assert len(data) == 44
    assert (parsed["w"], parsed["h"], parsed["s"], parsed["icc_len"],
            parsed["ch"], parsed["depth"], parsed["alpha"], parsed["fam"]) == (1, 1, 1, 0, 3, 8, 0, 3)
    assert parsed["stripes"] == [bytes((0, 18, 52, 86))]


def check_zxi_minimum16() -> None:
    data = (ROOT / "minimum16.zxi").read_bytes()
    parsed = parse_zxi_header_and_check(data)
    assert len(data) == 49
    assert (parsed["w"], parsed["h"], parsed["s"], parsed["icc_len"],
            parsed["ch"], parsed["depth"], parsed["alpha"], parsed["fam"]) == (1, 1, 1, 0, 4, 16, 2, 0)
    s0 = parsed["stripes"][0]
    assert len(s0) == 9 and s0[0] == 0
    rgba = struct.unpack_from("<HHHH", s0, 1)
    assert rgba == (1, 256, 65535, 0), "Hidden RGB behind zero straight alpha must be preserved"


def check_zxv1_minimum() -> None:
    data = (ROOT / "minimum.zxv1").read_bytes()
    assert len(data) == 324 and data[:8] == b"ZXV1INT\x00"
    hdr_sz, idx_sz, w, h, tb_n, tb_d = struct.unpack_from("<IIIIII", data, 8)
    frames, raw_bytes, pkt0 = struct.unpack_from("<QQQ", data, 32)
    assert (hdr_sz, idx_sz, w, h, tb_n, tb_d, frames, raw_bytes, pkt0) == (256, 32, 1, 1, 1, 30000, 1, 8, 288)
    pix = data[56:80].split(b"\x00", 1)[0].decode("ascii")
    alpha = data[200:224].split(b"\x00", 1)[0].decode("ascii")
    assert pix == "gbrap12le" and alpha == "straight"
    off, sz, pts, dur = struct.unpack_from("<QQqq", data, 256)
    assert (off, sz, pts, dur) == (288, 36, -1001, 1001)
    pkt = data[off : off + sz]
    assert pkt[:8] == b"ZIF1\x04\x0c\x00\x00"
    g, b, r, a = struct.unpack_from("<HHHH", pkt, 28)
    assert (g, b, r, a) == (1, 4095, 1024, 0)


def check_zxil_layered() -> None:
    data = (ROOT / "layer-study.zxil").read_bytes()
    assert data[:4] == b"ZXIL"
    major, minor, hdr_bytes, stride, req, cw, ch, depth, layers, preview, name_len = struct.unpack_from(
        "<HHHHIIIIIII", data, 4
    )
    icc_len, dir_off, reserved = struct.unpack_from("<QQQ", data, 40)
    assert (major, minor, req, cw, ch, depth, layers, preview, reserved) == (1, 0, 0, 640, 400, 8, 4, 1, 0)
    assert hdr_bytes >= 64 and stride >= 64 and dir_off >= hdr_bytes
    total_entries = layers + preview
    pool_start = dir_off + total_entries * stride
    pool = data[pool_start : pool_start + name_len]
    names = []
    verified_stripes = 0
    for i in range(total_entries):
        entry = dir_off + i * stride
        lx, ly, lw, lh, sx, sy, sw, sh, noff, nlen, op, blend, vis, chans = struct.unpack_from(
            "<IIIIIIIIIIHBBB", data, entry
        )
        roff, rlen = struct.unpack_from("<QQ", data, entry + 48)
        assert lw <= cw and lh <= ch and roff + rlen <= len(data)
        if i < layers:
            names.append(pool[noff : noff + nlen].decode("utf-8"))
        if rlen:
            sub = data[roff : roff + rlen]
            parsed = parse_zxi_header_and_check(sub)
            assert (parsed["w"], parsed["h"], parsed["icc_len"], parsed["ch"], parsed["depth"]) == (sw, sh, 0, chans, depth)
            for idx, stripe in enumerate(parsed["stripes"]):
                rows = min(parsed["s"], sh - idx * parsed["s"])
                if parsed["fam"] == 3 and stripe[0] in (1, 2):
                    out = decompress_zstd_exact(stripe[1:])
                    if stripe[0] == 1:
                        assert len(out) == sw * rows * chans
                verified_stripes += 1
    assert len(names) == 4 and verified_stripes >= 5


def check_negative_rejection() -> None:
    good = (ROOT / "minimum.zxi").read_bytes()
    bad_cases = [
        ("truncated_header", good[:20]),
        ("truncated_payload", good[:-1]),
        ("trailing_byte", good + b"\x00"),
        ("width_over_300k", good[:8] + struct.pack("<I", 300_001) + good[12:]),
        ("stripe_over_1gib", good[:8] + struct.pack("<III", 200_000, 2000, 2000) + good[20:]),
    ]
    for label, payload in bad_cases:
        try:
            parse_zxi_header_and_check(payload)
        except ValueError:
            continue
        raise AssertionError(f"Negative case was not rejected by parser: {label}")


def read_uncompressed_tiff_pixels(path: Path) -> tuple[int, int, int, int, bytes]:
    raw = path.read_bytes()
    assert raw[:4] == b"II*\x00"
    (ifd_off,) = struct.unpack_from("<I", raw, 4)
    (count,) = struct.unpack_from("<H", raw, ifd_off)
    tags = {}
    for i in range(count):
        tag, typ, cnt, val = struct.unpack_from("<HHII", raw, ifd_off + 2 + 12 * i)
        tags[tag] = (typ, cnt, val)
    w, h = tags[256][2], tags[257][2]
    spp = tags[277][2]
    bps_typ, bps_cnt, bps_val = tags[258]
    bps = struct.unpack_from("<H", raw, bps_val)[0] if bps_cnt > 1 else bps_val
    strip_off = tags[273][2]
    strip_len = tags[279][2]
    return w, h, spp, bps, raw[strip_off : strip_off + strip_len]


def check_reference_cli(cli: Path) -> None:
    """Cross-implementation check: decode official minimum vectors and reject malformed inputs with zxi_strip."""
    with tempfile.TemporaryDirectory(prefix="zxi-vectors-") as td:
        tmp = Path(td)
        out8 = tmp / "minimum.tif"
        subprocess.run([str(cli), "decode", str(ROOT / "minimum.zxi"), str(out8)], check=True)
        w, h, spp, bps, pix = read_uncompressed_tiff_pixels(out8)
        assert (w, h, spp, bps, pix) == (1, 1, 3, 8, bytes((18, 52, 86))), (w, h, spp, bps, pix)

        out16 = tmp / "minimum16.tif"
        subprocess.run([str(cli), "decode", str(ROOT / "minimum16.zxi"), str(out16)], check=True)
        w, h, spp, bps, pix = read_uncompressed_tiff_pixels(out16)
        assert (w, h, spp, bps) == (1, 1, 4, 16)
        assert struct.unpack("<HHHH", pix) == (1, 256, 65535, 0)

        good = (ROOT / "minimum.zxi").read_bytes()
        for name, bad in [
            ("trunc.zxi", good[:-1]),
            ("wide.zxi", good[:8] + struct.pack("<I", 300_001) + good[12:]),
            ("bigstripe.zxi", good[:8] + struct.pack("<III", 200_000, 2000, 2000) + good[20:]),
        ]:
            bad_path = tmp / name
            bad_path.write_bytes(bad)
            res = subprocess.run([str(cli), "decode", str(bad_path), str(tmp / (name + ".tif"))],
                                 capture_output=True)
            assert res.returncode != 0, f"Reference CLI failed to reject malformed vector {name}"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, help="Optional zxi_strip executable for cross-implementation decoding checks")
    args = parser.parse_args()
    check_zxi_minimum()
    check_zxi_minimum16()
    check_zxv1_minimum()
    check_zxil_layered()
    check_negative_rejection()
    if args.cli:
        check_reference_cli(args.cli)
        print("OK: all 4 conformance vectors + negative bounds + zxi_strip cross-implementation decode verified.")
    else:
        print("OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) and negative bounds verified.")


if __name__ == "__main__":
    main()
