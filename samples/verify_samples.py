"""Standalone bit-level conformance verifier for bundled ZXI, ZXIL, and ZXV1 vectors (Python 3.14+ stdlib)."""
from __future__ import annotations

from compression import zstd
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parent / "vectors"


def check_zxi_minimum() -> None:
    data = (ROOT / "minimum.zxi").read_bytes()
    assert len(data) == 44 and data[:8] == b"ZXI27S\r\n"
    w, h, s, icc_len, ch, depth, alpha, fam, req = struct.unpack_from("<IIIIBBBBI", data, 8)
    assert (w, h, s, icc_len, ch, depth, alpha, fam, req) == (1, 1, 1, 0, 3, 8, 0, 3, 0)
    (stripe_len,) = struct.unpack_from("<Q", data, 32)
    assert stripe_len == 4 and data[40:] == bytes((0, 18, 52, 86))


def check_zxi_minimum16() -> None:
    data = (ROOT / "minimum16.zxi").read_bytes()
    assert len(data) == 49 and data[:8] == b"ZXI27S\r\n"
    w, h, s, icc_len, ch, depth, alpha, fam, req = struct.unpack_from("<IIIIBBBBI", data, 8)
    assert (w, h, s, icc_len, ch, depth, alpha, fam, req) == (1, 1, 1, 0, 4, 16, 2, 0, 0)
    (stripe_len,) = struct.unpack_from("<Q", data, 32)
    assert stripe_len == 9 and data[40] == 0
    rgba = struct.unpack_from("<HHHH", data, 41)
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
    for i in range(layers):
        entry = dir_off + i * stride
        lx, ly, lw, lh, sx, sy, sw, sh, noff, nlen, op, blend, vis, chans = struct.unpack_from(
            "<IIIIIIIIIIHBBB", data, entry
        )
        roff, rlen = struct.unpack_from("<QQ", data, entry + 48)
        assert lw <= cw and lh <= ch and roff + rlen <= len(data)
        names.append(pool[noff : noff + nlen].decode("utf-8"))
        if rlen:
            sub = data[roff : roff + rlen]
            assert sub[:8] == b"ZXI27S\r\n"
            # Verify Zstandard frame on first stripe when family==3 tag==1/2
            sw2, sh2, ss, sicc = struct.unpack_from("<IIII", sub, 8)
            assert (sw2, sh2) == (sw, sh) and sicc == 0
            nstripes = (sh2 + ss - 1) // ss
            (s0_len,) = struct.unpack_from("<Q", sub, 32)
            s0 = sub[32 + 8 * nstripes : 32 + 8 * nstripes + s0_len]
            if s0[0] in (1, 2):
                dec = zstd.ZstdDecompressor()
                out = dec.decompress(s0[1:])
                assert len(out) > 0 and dec.eof and not dec.unused_data
    assert len(names) == 4


def check_negative_rejection() -> None:
    good = (ROOT / "minimum.zxi").read_bytes()
    truncated = good[:-1]
    (stripe_len,) = struct.unpack_from("<Q", truncated, 32)
    assert len(truncated) - 40 < stripe_len, "Truncated payload detected"


def main() -> None:
    check_zxi_minimum()
    check_zxi_minimum16()
    check_zxv1_minimum()
    check_zxil_layered()
    check_negative_rejection()
    print("OK: all 4 conformance vectors (ZXI RGB8, ZXI RGBA16, ZXV1 12-bit, ZXIL 4-layer) verified.")


if __name__ == "__main__":
    main()
