#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent Python bit-level specification verifier & reference decoder for ALL 6 public ZX-Codec formats:
  - SPEC-ZXI-ZXIL.md (ZXI27S striped raster + ZXIL v1.0 / v2.0 / v2.2 layered containers — independent pixel decode + SHA-256)
  - SPEC-ZXF-HDR.md  (ZXF2 multi-channel HDR — independent pixel decode via standard Zstd + SHA-256)
  - SPEC-ZXV1.md     (ZXV1INT all-intra video + ZIF1/ZIF2/ZIF3 + ZXV1MSTR mastering tail — independent pixel decode + SHA-256)
  - SPEC-ZXRAW.md    (ZXRW v1/v2/v3 camera RAW — pure-Python independent pixel decode + SHA-256)
  - SPEC-ZXV3D-Z3.md (ZXD3 / ZXV3D .z3 volumetric 16-bit CT — pure-Python independent voxel decode + SHA-256)

The codec logic is implemented independently in Python and imports neither libzxdec
nor zx_codec. Its only codec dependency is standard RFC 8878 Zstandard decompression
via Python 3.14+ compression.zstd, the zstandard package, or system libzstd.
The verifier checks seven manifest fixtures and four bundled conformance vectors.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import hashlib
import json
import math
import re
import struct
import sys
import zlib
from pathlib import Path


def ceil_div(a: int, b: int) -> int:
    return (a + b - 1) // b


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def unfold_u32(z: int) -> int:
    return (z >> 1) ^ -(z & 1)


def crc32_ieee(data: bytes, init: int = 0) -> int:
    return zlib.crc32(data, init) & 0xFFFFFFFF


def clamp(v: int, lo: int, hi: int) -> int:
    return lo if v < lo else (hi if v > hi else v)


def median_predict(a: int, b: int, c: int) -> int:
    lo = a if a < b else b
    hi = b if a < b else a
    return a + b - clamp(c, lo, hi)


def read_cstr(buf: bytes, pos: int, max_len: int = 255) -> tuple[str, int]:
    end = buf.find(b"\x00", pos)
    require(end != -1 and 1 <= end - pos <= max_len, f"Invalid C-string at offset {pos}")
    return buf[pos:end].decode("ascii"), end + 1


def zstd_decompress_exact(frame: bytes, expected_size: int, *, require_declared_size: bool = False) -> bytes:
    """Decompress a single dictionary-free RFC 8878 Zstandard frame using stdlib
    compression.zstd (Python 3.14+) or fallback to zstandard / ctypes libzstd.
    Verifies exact frame EOF, zero trailing unused bytes, and exact output length."""
    try:
        from compression import zstd as std_zstd  # Python 3.14+ PEP 784 stdlib

        if require_declared_size:
            require(std_zstd.get_frame_info(frame).decompressed_size == expected_size,
                    "ZXIL Zstd frame must declare the exact decoded length")
        dec = std_zstd.ZstdDecompressor()
        out = dec.decompress(frame, max_length=expected_size + 1)
        require(dec.eof and not dec.unused_data, "Zstd frame incomplete or has trailing bytes")
        require(len(out) == expected_size, f"Zstd decoded {len(out)} B != expected {expected_size} B")
        return out
    except ImportError:
        pass
    try:
        import zstandard  # type: ignore

        if require_declared_size:
            require(zstandard.frame_content_size(frame) == expected_size,
                    "ZXIL Zstd frame must declare the exact decoded length")
        dec = zstandard.ZstdDecompressor().decompressobj()
        out = dec.decompress(frame)
        require(dec.eof and not dec.unused_data, "Zstd frame incomplete or has trailing bytes")
        require(len(out) == expected_size, f"Zstd decoded {len(out)} B != expected {expected_size} B")
        return out
    except ImportError:
        pass
    lib_name = ctypes.util.find_library("zstd")
    if lib_name:
        lib = ctypes.CDLL(lib_name)
        lib.ZSTD_findFrameCompressedSize.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
        lib.ZSTD_findFrameCompressedSize.restype = ctypes.c_size_t
        require(lib.ZSTD_findFrameCompressedSize(frame, len(frame)) == len(frame),
                "Zstd frame incomplete or has trailing bytes")
        if require_declared_size:
            lib.ZSTD_getFrameContentSize.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
            lib.ZSTD_getFrameContentSize.restype = ctypes.c_ulonglong
            require(lib.ZSTD_getFrameContentSize(frame, len(frame)) == expected_size,
                    "ZXIL Zstd frame must declare the exact decoded length")
        lib.ZSTD_decompress.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t]
        lib.ZSTD_decompress.restype = ctypes.c_size_t
        lib.ZSTD_isError.argtypes = [ctypes.c_size_t]
        lib.ZSTD_isError.restype = ctypes.c_uint
        buf = ctypes.create_string_buffer(expected_size)
        rc = lib.ZSTD_decompress(buf, expected_size, frame, len(frame))
        require(not lib.ZSTD_isError(rc) and rc == expected_size, f"libzstd ZSTD_decompress failed rc={rc}")
        return buf.raw
    raise RuntimeError(
        "No RFC 8878 Zstandard decoder available for independent pixel verification. "
        "Run with Python 3.14+ (stdlib compression.zstd), install 'zstandard', or provide system libzstd."
    )


# ---------------------------------------------------------------------------
# 1. SPEC-ZXF-HDR.md verifier + full independent pixel decoder
# ---------------------------------------------------------------------------
def zxf_key(a: int, width_bits: int) -> int:
    mask = (1 << width_bits) - 1
    sign = 1 << (width_bits - 1)
    return ((~a) & mask) if (a & sign) else ((a ^ sign) & mask)


def zxf_unkey(a: int, width_bits: int) -> int:
    mask = (1 << width_bits) - 1
    sign = 1 << (width_bits - 1)
    return ((a ^ sign) & mask) if (a & sign) else ((~a) & mask)


def zxf_reconstruct_planes(
    planes: list[bytes],
    w: int,
    rows: int,
    unit: int,
    floating: bool,
    pred: int,
    root_bytes: bytes | None,
) -> bytes:
    width_bits = 16 if unit == 2 else 32
    mask = (1 << width_bits) - 1
    fmt = "<H" if unit == 2 else "<I"
    out = bytearray(w * rows * unit)
    prev = [0] * w
    root_vals = None
    if root_bytes is not None:
        root_vals = struct.unpack(f"<{w * rows}{'H' if unit == 2 else 'I'}", root_bytes)

    for y in range(rows):
        carry = 0
        row_base = y * w
        for x in range(w):
            p = row_base + x
            d = 0
            for b in range(unit):
                d |= planes[b][p] << (8 * b)
            v = ((d >> 1) ^ (mask if (d & 1) else 0)) & mask
            if pred & 1:
                carry = (carry + v) & mask
                v = carry
            if pred & 2:
                if y > 0:
                    v = (v + prev[x]) & mask
                prev[x] = v
            if root_vals is not None:
                base = root_vals[p]
                v = (v + (zxf_key(base, width_bits) if floating else base)) & mask
            final_u = zxf_unkey(v, width_bits) if floating else v
            struct.pack_into(fmt, out, p * unit, final_u)
    return bytes(out)


def verify_zxf(
    path: Path,
    expected_sha256: str | None = None,
    expected_raw_bytes: int | None = None,
    decode_pixels: bool = True,
) -> dict:
    return verify_zxf_bytes(path.read_bytes(), path.name, expected_sha256, expected_raw_bytes, decode_pixels)


def verify_zxf_bytes(
    data: bytes,
    file_name: str = "input.zxf",
    expected_sha256: str | None = None,
    expected_raw_bytes: int | None = None,
    decode_pixels: bool = True,
) -> dict:
    total = len(data)
    require(total >= 48, "ZXF file shorter than 48 bytes")
    sig = data[0:4]
    require(sig == b"ZXF2", f"Expected ZXF2 signature, got {sig!r}")
    ver, stripe_rows, w, h, dx, dy, fx, fy, fw, fh, ch_count, attrs_len = struct.unpack_from(
        "<HHiiiiiiiiII", data, 4
    )
    require(ver == 2, f"Expected ZXF2 version 2, got {ver}")
    require(stripe_rows == 32, f"Expected stripe_rows 32, got {stripe_rows}")
    require(1 <= w <= (1 << 20) and 1 <= h <= (1 << 20), f"Bad dimensions {w}x{h}")
    require(fw > 0 and fh > 0, f"Bad display window {fw}x{fh}")
    require(1 <= ch_count <= 65535 and ch_count <= (total - 48) // 4, f"Bad channel count {ch_count}")
    require(attrs_len <= 16 * 1024 * 1024, f"Oversized attrs {attrs_len}")

    pos = 48
    channels = []
    seen_names: set[str] = set()
    type_names = {0: "UINT", 1: "HALF", 2: "FLOAT"}
    for _ in range(ch_count):
        require(pos + 3 <= total, "Truncated channel table")
        name_len, p_linear, ch_type = data[pos], data[pos + 1], data[pos + 2]
        pos += 3
        require(1 <= name_len <= 255 and pos + name_len <= total, "Bad channel name length")
        name = data[pos : pos + name_len].decode("utf-8")
        pos += name_len
        require("\x00" not in name and name not in seen_names, f"Invalid/duplicate channel {name!r}")
        seen_names.add(name)
        require(p_linear in (0, 1), f"Invalid p_linear {p_linear}")
        require(ch_type in type_names, f"Unsupported or invalid channel type {ch_type}")
        channels.append({"name": name, "type": type_names[ch_type], "type_id": ch_type, "p_linear": p_linear})

    require(pos + attrs_len <= total, "Truncated EXR attributes")
    attrs_raw = data[pos : pos + attrs_len]
    pos += attrs_len

    # Parse EXR attributes per §2.3
    ap = 0
    attr_names: list[str] = []
    anchors: list[int] | None = None
    anchor_key = "__zx_" + "anchor_v1"
    while ap < len(attrs_raw):
        aname, ap = read_cstr(attrs_raw, ap)
        atype, ap = read_cstr(attrs_raw, ap)
        require(ap + 4 <= len(attrs_raw), "Truncated attr length")
        alen = struct.unpack_from("<I", attrs_raw, ap)[0]
        ap += 4
        require(ap + alen <= len(attrs_raw), "Truncated attr payload")
        aval = attrs_raw[ap : ap + alen]
        ap += alen
        if aname == anchor_key:
            require(atype == "bytes" and alen == 2 * ch_count, "Invalid anchor attribute")
            anchors = list(struct.unpack(f"<{ch_count}H", aval))
            for ci, a in enumerate(anchors):
                if a != 0xFFFF:
                    require(a < ch_count and a != ci and anchors[a] == 0xFFFF, "Invalid depth-1 anchor")
                    u_a = 2 if channels[a]["type_id"] == 1 else 4
                    u_c = 2 if channels[ci]["type_id"] == 1 else 4
                    require(u_a == u_c, "Anchor sample width mismatch")
        else:
            attr_names.append(f"{aname}:{atype}({alen}B)")

    n_stripes = ceil_div(h, stripe_rows)
    dir_bytes = 12 * n_stripes
    require(pos + dir_bytes <= total, "Truncated stripe directory")
    expected_off = pos + dir_bytes
    stripes = []
    for s_idx in range(n_stripes):
        s_off, s_len = struct.unpack_from("<QI", data, pos)
        pos += 12
        rows = min(stripe_rows, h - s_idx * stripe_rows)
        limit = sum(4 + 4099 + 2 * w * rows * (2 if c["type_id"] == 1 else 4) for c in channels)
        require(s_off == expected_off, f"Stripe {s_idx} offset {s_off} != expected {expected_off}")
        require(5 * ch_count <= s_len <= limit and s_len <= total - expected_off, f"Invalid stripe {s_idx} len {s_len}")
        stripes.append((s_off, s_len, rows))
        expected_off += s_len
    require(expected_off == total, f"Stripe end {expected_off} != file_size {total}")

    ch_plane_bufs = [bytearray(w * h * (2 if c["type_id"] == 1 else 4)) for c in channels] if decode_pixels else None
    packet_kinds: dict[str, int] = {}

    for s_idx, (s_off, s_len, rows) in enumerate(stripes):
        p = s_off
        end = s_off + s_len
        stripe_pkts: list[bytes] = []
        for c_idx, ch in enumerate(channels):
            require(p + 4 <= end, f"Truncated packet len in stripe {s_idx} ch {c_idx}")
            plen = struct.unpack_from("<I", data, p)[0]
            p += 4
            unit = 2 if ch["type_id"] == 1 else 4
            plimit = 4099 + 2 * w * rows * unit
            require(1 <= plen <= plimit and p + plen <= end, f"Invalid packet len {plen}")
            pkt = data[p : p + plen]
            p += plen
            stripe_pkts.append(pkt)
            kind = pkt[0]
            require(kind in (0, 2, 3, 4, 7), f"Non-whitelisted or invalid ZXF2 packet kind {kind}")
            if kind == 0:
                require(plen == 1 + unit, f"Constant packet kind=0 expected {1+unit} B, got {plen}")
                tag = "kind=0(const)"
            elif kind == 7:
                require(plen >= 2, "Truncated kind=7 flags")
                flags = pkt[1]
                pred = flags & 0x0F
                layout = flags >> 4
                require(pred <= 3 and layout <= 2, f"Bad kind=7 flags pred={pred} layout={layout}")
                if ch["type_id"] != 0 and layout in (0, 1):
                    require(pred != 0, "Zero-order float pred forbidden in public profile")
                if layout in (0, 1):
                    require(pkt[2:6] == b"\x28\xb5\x2f\xfd", "Expected RFC 8878 Zstd magic in kind=7")
                elif layout == 2:
                    require(plen == 2 + w * rows * unit, "Literal kind=7 length mismatch")
                tag = f"kind=7(layout={layout},pred={pred})"
            elif kind == 3:
                require(plen >= 4, "Truncated kind=3 header")
                submode = pkt[1]
                ref = struct.unpack_from("<H", pkt, 2)[0]
                require(anchors is not None and ref == anchors[c_idx], "Anchor ref mismatch")
                require(submode == 0 or 5 <= submode <= 14, f"Disallowed kind=3 submode {submode}")
                tag = f"kind=3(submode={submode})"
            elif kind == 4:
                pred = pkt[1]
                require(pred <= 3 and w * rows <= 65536, "Bad kind=4")
                tag = f"kind=4(pred={pred})"
            else:
                require(ch["type_id"] == 0, "kind=2 only valid for UINT")
                tag = "kind=2(uint_dict)"
            packet_kinds[tag] = packet_kinds.get(tag, 0) + 1
        require(p == end, f"Stripe {s_idx} trailing bytes")

        if decode_pixels and ch_plane_bufs is not None:
            n = w * rows
            y0 = s_idx * stripe_rows
            decoded_stripe: list[bytes | None] = [None] * ch_count

            def decode_ch(ci: int) -> bytes:
                if decoded_stripe[ci] is not None:
                    return decoded_stripe[ci]  # type: ignore[return-value]
                ch = channels[ci]
                pkt = stripe_pkts[ci]
                unit = 2 if ch["type_id"] == 1 else 4
                floating = ch["type_id"] != 0
                kind = pkt[0]
                root_b = None
                if anchors is not None and anchors[ci] != 0xFFFF:
                    root_b = decode_ch(anchors[ci])

                if kind == 0:
                    val_b = pkt[1 : 1 + unit]
                    raw_ch = val_b * n
                elif kind == 7:
                    flags = pkt[1]
                    pred = flags & 0x0F
                    layout = flags >> 4
                    if layout == 2:
                        raw_ch = pkt[2 : 2 + n * unit]
                    elif layout == 0:
                        flat = zstd_decompress_exact(pkt[2:], n * unit)
                        planes = [flat[b * n : (b + 1) * n] for b in range(unit)]
                        raw_ch = zxf_reconstruct_planes(planes, w, rows, unit, floating, pred, None)
                    else:
                        micro = zstd_decompress_exact(pkt[2:], n * unit)
                        planes_ba = [bytearray(n) for _ in range(unit)]
                        in_pos = 0
                        for block_pos in range(0, n, 1024):
                            cnt = min(1024, n - block_pos)
                            for b in range(unit):
                                planes_ba[b][block_pos : block_pos + cnt] = micro[in_pos : in_pos + cnt]
                                in_pos += cnt
                        require(in_pos == len(micro), "MICRO1024 length mismatch")
                        raw_ch = zxf_reconstruct_planes([bytes(x) for x in planes_ba], w, rows, unit, floating, pred, None)
                elif kind == 3 and pkt[1] == 0:
                    require(root_b is not None, "Anchored exact copy missing root")
                    raw_ch = root_b
                else:
                    raise NotImplementedError(f"ZXF full pixel verifier does not implement packet kind={kind} yet")

                decoded_stripe[ci] = raw_ch
                row_bytes = w * unit
                ch_plane_bufs[ci][y0 * row_bytes : (y0 + rows) * row_bytes] = raw_ch
                return raw_ch

            for ci in range(ch_count):
                decode_ch(ci)

    res = {
        "file": file_name,
        "bytes": total,
        "version": ver,
        "geometry": f"{w}x{h} (data={dx},{dy} disp={fx},{fy},{fw}x{fh})",
        "channels": [f"{c['name']}:{c['type']}" for c in channels],
        "stripes": n_stripes,
        "attrs": attr_names,
        "has_anchors": anchors is not None,
        "packet_kinds": packet_kinds,
    }
    if decode_pixels and ch_plane_bufs is not None:
        full_planar = b"".join(ch_plane_bufs)
        digest = hashlib.sha256(full_planar).hexdigest()
        if expected_raw_bytes is not None:
            require(len(full_planar) == expected_raw_bytes, f"ZXF decoded {len(full_planar)} B != expected {expected_raw_bytes}")
        if expected_sha256 is not None:
            require(digest == expected_sha256, f"ZXF decoded SHA-256 {digest} != expected {expected_sha256}")
        res["decoded_bytes"] = len(full_planar)
        res["decoded_sha256"] = digest
        res["parity_verified"] = expected_sha256 is not None
    return res


# ---------------------------------------------------------------------------
# 2. SPEC-ZXRAW.md verifier + full independent pure-Python pixel decoder
# ---------------------------------------------------------------------------
def expand_zt(stream: bytes, expected_size: int) -> bytes:
    if len(stream) >= 4 and stream[0:4] == b"\x28\xb5\x2f\xfd":
        return zstd_decompress_exact(stream, expected_size)
    require(len(stream) >= 3 and stream[0:2] == b"ZT", "Unknown ZXRAW model-table format")
    method = stream[2]
    if method == 0:
        require(len(stream) == 3 + expected_size, "ZT method 0 size mismatch")
        return stream[3:]
    require(method == 1, f"Unsupported ZT method {method}")
    out = bytearray(expected_size)
    pos = 3
    written = 0
    slen = len(stream)
    while pos < slen:
        tag = stream[pos]
        pos += 1
        if tag < 128:
            n = tag + 1
            require(pos + n <= slen and written + n <= expected_size, "ZT literal overflow")
            out[written : written + n] = stream[pos : pos + n]
            pos += n
            written += n
        else:
            n = tag - 128 + 3
            require(pos + 2 <= slen and written + n <= expected_size, "ZT match overflow")
            dist = struct.unpack_from("<H", stream, pos)[0]
            pos += 2
            require(1 <= dist <= written, f"Invalid ZT match distance {dist}")
            for k in range(n):
                out[written + k] = out[written + k - dist]
            written += n
    require(written == expected_size, f"ZT incomplete table: {written} != {expected_size}")
    return bytes(out)


class RawBitReader:
    def __init__(self, source: bytes) -> None:
        self.source = source
        self.pos = 0
        self.buf = 0
        self.avail = 0

    def fill(self) -> None:
        slen = len(self.source)
        if self.avail <= 32 and slen - self.pos >= 4:
            n = struct.unpack_from("<I", self.source, self.pos)[0]
            self.buf |= n << self.avail
            self.avail += 32
            self.pos += 4
        else:
            while self.avail <= 32 and self.pos < slen:
                self.buf |= self.source[self.pos] << self.avail
                self.avail += 8
                self.pos += 1

    def get(self, n: int) -> int:
        if self.avail < n:
            self.fill()
        require(self.avail >= n, "Truncated ZXRAW residual bits")
        val = self.buf & ((1 << n) - 1)
        self.buf >>= n
        self.avail -= n
        return val

    def end(self) -> None:
        require(self.pos == len(self.source) and self.avail < 8 and self.buf == 0, "Trailing ZXRAW residual bits")


class RawRansReader:
    ALPHABET = 112
    CONTEXTS = 108
    SCALE = 12
    TOTAL = 4096
    RANS_L = 1 << 23

    def __init__(self, data: bytes) -> None:
        require(len(data) >= 8, "Truncated ZXRAW RansReader header")
        tbl_bytes, packed = struct.unpack_from("<II", data, 0)
        require(tbl_bytes <= self.CONTEXTS * (1 + 3 * self.ALPHABET), "Invalid ZXRAW rANS table size")
        pos = 8
        require(pos + packed <= len(data), "Truncated ZXRAW rANS tables")
        tables = expand_zt(data[pos : pos + packed], tbl_bytes)
        pos += packed

        self.freq: list[list[int]] = [[0] * self.ALPHABET for _ in range(self.CONTEXTS)]
        self.start: list[list[int]] = [[0] * self.ALPHABET for _ in range(self.CONTEXTS)]
        self.lut: list[bytearray | None] = [None] * self.CONTEXTS

        mp = 0
        mlen = len(tables)
        for c in range(self.CONTEXTS):
            require(mp < mlen, "Truncated ZXRAW rANS context count")
            cnt = tables[mp]
            mp += 1
            if cnt == 0:
                continue
            fc = self.freq[c]
            sc = self.start[c]
            for _ in range(cnt):
                require(mp + 3 <= mlen, "Truncated ZXRAW rANS entry")
                sym = tables[mp]
                fr = struct.unpack_from("<H", tables, mp + 1)[0]
                mp += 3
                require(sym < self.ALPHABET and fr > 0 and fc[sym] == 0, "Invalid ZXRAW rANS frequency")
                fc[sym] = fr
            acc = 0
            for s in range(self.ALPHABET):
                sc[s] = acc
                acc += fc[s]
            require(acc == self.TOTAL, f"ZXRAW rANS context {c} total {acc} != 4096")
            if c > 0 and self.lut[c - 1] is not None and self.freq[c - 1] == fc:
                self.lut[c] = self.lut[c - 1]
                continue
            lut = bytearray(self.TOTAL)
            for s in range(self.ALPHABET):
                if fc[s]:
                    lut[sc[s] : sc[s] + fc[s]] = bytes([s]) * fc[s]
            self.lut[c] = lut
        require(mp == mlen, "Trailing bytes in ZXRAW rANS table block")

        require(pos + 4 <= len(data), "Truncated ZXRAW extra length")
        extra_len = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        require(pos + extra_len + 16 <= len(data), "Truncated ZXRAW extra/states")
        self.extra = RawBitReader(data[pos : pos + extra_len])
        pos += extra_len
        self.states = list(struct.unpack_from("<4I", data, pos))
        pos += 16
        for st in self.states:
            require(st >= self.RANS_L, "Invalid ZXRAW initial rANS state")
        self.stream = data
        self.spos = pos
        self.event = 0

    def value(self, c: int) -> int:
        lut = self.lut[c]
        require(lut is not None, f"Missing ZXRAW rANS context {c}")
        lane = self.event & 3
        self.event += 1
        x = self.states[lane]
        at = x & 4095
        s = lut[at]
        x = self.freq[c][s] * (x >> 12) + at - self.start[c][s]
        while x < self.RANS_L:
            require(self.spos < len(self.stream), "ZXRAW rANS stream underflow")
            x = (x << 8) | self.stream[self.spos]
            self.spos += 1
        self.states[lane] = x
        if s < 16:
            return s
        length = 1 + (s - 16) // 8
        base = (8 + (s - 16) % 8) << length
        return base + self.extra.get(length)

    def end(self) -> None:
        self.extra.end()
        require(self.spos == len(self.stream), f"Trailing ZXRAW rANS bytes: {len(self.stream) - self.spos}")
        for st in self.states:
            require(st == self.RANS_L, f"Invalid ZXRAW terminal rANS state {st} != {self.RANS_L}")


def decode_raw_model_strip(
    body: bytes, w: int, h: int, ch: int, bayer: int, cfa: list[int], black_hint: int, green: bool, context: bool
) -> list[int]:
    step = 2 if bayer else 1
    row = w * ch
    n = row * h
    a = [0] * n
    plane = [0] * n
    errors = [0] * n
    guide = green and bool(bayer)
    coder = RawRansReader(body)
    dx = step * ch
    dy = step * row

    for p_idx in range(2 if guide else 1):
        for y in range(h):
            if guide:
                first = 0 if ((cfa[(y & 1) * 2] == 1) == (p_idx == 0)) else 1
                skip = 2
            else:
                first = 0
                skip = 1
            for x in range(first, w, skip):
                for c in range(ch):
                    ph = ((y & 1) * 2 + (x & 1)) if bayer else c
                    i = y * row + x * ch + c
                    has_l = x >= step
                    has_u = y >= step
                    base = 0
                    if guide and p_idx == 1:
                        s_g = 0
                        num = 0
                        if x > 0:
                            s_g += a[i - 1]
                            num += 1
                        if x + 1 < w:
                            s_g += a[i + 1]
                            num += 1
                        if y > 0:
                            s_g += a[i - row]
                            num += 1
                        if y + 1 < h:
                            s_g += a[i + row]
                            num += 1
                        base = (s_g + num // 2) // num if num else 0
                    l_val = plane[i - dx] if has_l else 0
                    u_val = plane[i - dy] if has_u else l_val
                    if not has_l:
                        l_val = u_val
                    ul_val = plane[i - dy - dx] if (has_l and has_u) else u_val
                    p = median_predict(l_val, u_val, ul_val)
                    if guide and p_idx == 0 and y > 0:
                        west = x > 0
                        east = x + 1 < w
                        nw = a[i - row - 1] if west else 0
                        ne = a[i - row + 1] if east else nw
                        if not west:
                            nw = ne
                        gl = abs(nw - a[i - 2 * row - 2]) if (west and y >= 2 and x >= 2) else 0
                        gr = abs(ne - a[i - 2 * row + 2]) if (east and y >= 2 and x + 2 < w) else 0
                        if gl > 2 * gr + 2:
                            diag = (nw + 3 * ne + 2) // 4
                        elif gr > 2 * gl + 2:
                            diag = (3 * nw + ne + 2) // 4
                        else:
                            diag = (nw + ne + 1) // 2
                        p = (3 * diag + p + 2) // 4 if has_u else diag
                    pred = clamp(p + base, 0, 65535)
                    ctx = ph * 27
                    if context:
                        act = (
                            abs(l_val - ul_val)
                            + abs(u_val - ul_val)
                            + (errors[i - dx] if has_l else 0)
                            + (errors[i - dy] if has_u else 0)
                            + 2
                        ) // 4
                        grad = min(8, act.bit_length())
                        level = max(0, pred - black_hint)
                        light = 0 if level < 32 else (1 if level < 256 else 2)
                        ctx += light * 9 + grad
                    tok = coder.value(ctx)
                    val = (pred + unfold_u32(tok)) & 0xFFFF
                    a[i] = val
                    errors[i] = min(65535, abs(val - pred))
                    plane[i] = val - base
    coder.end()
    return a


def decode_raw_local_strip(
    body: bytes, w: int, h: int, cfa: list[int], black_hint: int, split: bool, adaptive: bool
) -> list[int]:
    """Implements SPEC-ZXRAW.md §5.5 (modes 7, 8, 10) directly from the documented equations."""
    cells = ceil_div(w, 256)
    count = cells * 4
    require(len(body) >= 4, "Truncated ZXRAW local param length")
    param_len = struct.unpack_from("<I", body, 0)[0]
    require(4 + param_len <= len(body), "Truncated ZXRAW local params")
    expected_tbl = count * 9 * 2 + (2 + count * 2 if adaptive else 0)
    tbl = expand_zt(body[4 : 4 + param_len], expected_tbl)
    tp = 0
    noise = 0
    gains: list[int] = []
    if adaptive:
        noise = struct.unpack_from("<H", tbl, tp)[0]
        tp += 2
        require(noise <= 63, f"Invalid ZXRAW noise floor {noise}")
        gains = list(struct.unpack_from(f"<{count}H", tbl, tp))
        tp += count * 2
        for g in gains:
            require(g <= 1024, f"Invalid ZXRAW green gain {g}")
    coeffs: list[tuple[int, ...]] = []
    for _ in range(count):
        coeffs.append(struct.unpack_from("<9h", tbl, tp))
        tp += 18
    require(tp == len(tbl), "Trailing bytes in ZXRAW local params")

    coder = RawRansReader(body[4 + param_len :])
    n = w * h
    a = [0] * n
    v = [0] * n
    guide = [0] * n
    errors = [0] * n
    dy = 2 * w
    anchor_green = 0 if cfa[0] == 1 else 1
    floor = (16 + 8 * noise) if adaptive else 32

    for p_idx in range(3 if split else 2):
        chroma = p_idx == (2 if split else 1)
        if chroma:
            for y in range(h):
                x0 = 1 if cfa[(y & 1) * 2] == 1 else 0
                for x in range(x0, w, 2):
                    i = y * w + x
                    s_g = 0
                    num = 0
                    if x > 0:
                        s_g += a[i - 1]
                        num += 1
                    if x + 1 < w:
                        s_g += a[i + 1]
                        num += 1
                    if y > 0:
                        s_g += a[i - w]
                        num += 1
                    if y + 1 < h:
                        s_g += a[i + w]
                        num += 1
                    g = (s_g + num // 2) // num if num else 0
                    ph = (y & 1) * 2 + (x & 1)
                    guide[i] = ((g * gains[(x // 256) * 4 + ph] + 128) // 256) if adaptive else g
        elif split and p_idx == 1:
            for y in range(1, h, 2):
                for x in range(1 - anchor_green, w, 2):
                    i = y * w + x
                    diag = [0, 0, 0, 0]
                    pres = [False, False, False, False]
                    s_g = 0
                    cnt = 0
                    for j in range(4):
                        xx = x + (1 if (j & 1) else -1)
                        yy = y + (1 if (j & 2) else -1)
                        if 0 <= xx < w and 0 <= yy < h:
                            pres[j] = True
                            diag[j] = a[yy * w + xx]
                            s_g += diag[j]
                            cnt += 1
                    g = (s_g + cnt // 2) // cnt if cnt else 0
                    if pres[0] and pres[1] and pres[2] and pres[3]:
                        d1 = abs(diag[0] - diag[3])
                        d2 = abs(diag[1] - diag[2])
                        if d1 * 2 + 2 < d2:
                            g = (2 * g + diag[0] + diag[3] + 2) // 4
                        if d2 * 2 + 2 < d1:
                            g = (2 * g + diag[1] + diag[2] + 2) // 4
                    guide[i] = g

        is_guided = chroma or (split and p_idx == 1)
        for y in range(h):
            if split and not chroma and (y & 1) != p_idx:
                continue
            parity = 1 if ((cfa[(y & 1) * 2] == 1) == chroma) else 0
            ph = (y & 1) * 2 + parity
            for first in range(0, w, 256):
                co = coeffs[(first // 256) * 4 + ph]
                xmax = min(first + 256, w)
                for x in range(first + parity, xmax, 2):
                    i = y * w + x
                    l_val = v[i - 2] if x >= 2 else (v[i - dy] if y >= 2 else 0)
                    u_val = v[i - dy] if y >= 2 else l_val
                    ul_val = v[i - dy - 2] if (x >= 2 and y >= 2) else u_val
                    ur_val = v[i - dy + 2] if (x + 2 < w and y >= 2) else u_val
                    l2_val = v[i - 4] if x >= 4 else l_val
                    u2_val = v[i - 2 * dy] if y >= 4 else u_val
                    target = median_predict(l_val, u_val, ul_val)

                    if split and ph == anchor_green:
                        n1 = (v[i - dy - 4] if (y >= 2 and x >= 4) else l_val) - target
                        n2 = (v[i - 2 * dy + 2] if (y >= 4 and x + 2 < w) else u_val) - target
                    elif cfa[ph] == 1 and not split:
                        n1 = (a[i - w - 1] if (y >= 1 and x >= 1) else u_val) - target
                        n2 = (a[i - w + 1] if (y >= 1 and x + 1 < w) else u_val) - target
                    else:
                        n1 = (guide[i] - guide[i - 2]) if x >= 2 else 0
                        n2 = (guide[i] - guide[i - dy]) if y >= 2 else 0

                    feats = (
                        l_val - target,
                        u_val - target,
                        ul_val - target,
                        ur_val - target,
                        l2_val - target,
                        u2_val - target,
                        n1,
                        n2,
                        16,
                    )
                    sum64 = 128
                    for j in range(9):
                        sum64 += co[j] * feats[j]
                    p = clamp(target + (sum64 >> 8) + guide[i], 0, 65535)
                    act = (
                        abs(l_val - ul_val)
                        + abs(u_val - ul_val)
                        + (errors[i - 2] if x >= 2 else 0)
                        + (errors[i - dy] if y >= 2 else 0)
                        + 2
                    ) // 4
                    level = max(0, p - black_hint)
                    ctx = ph * 27 + (0 if level < floor else (9 if level < floor * 8 else 18)) + min(8, act.bit_length())
                    val = (p + unfold_u32(coder.value(ctx))) & 0xFFFF
                    a[i] = val
                    v[i] = val - guide[i]
                    errors[i] = abs(val - p)
    coder.end()
    return a


def verify_zxraw(
    path: Path,
    expected_sha256: str | None = None,
    expected_raw_bytes: int | None = None,
    decode_pixels: bool = True,
) -> dict:
    return verify_zxraw_bytes(path.read_bytes(), path.name, expected_sha256, expected_raw_bytes, decode_pixels)


def verify_zxraw_bytes(
    data: bytes,
    file_name: str = "input.zxraw",
    expected_sha256: str | None = None,
    expected_raw_bytes: int | None = None,
    decode_pixels: bool = True,
) -> dict:
    total = len(data)
    require(total >= 80, "ZXRAW file shorter than 80 bytes")
    require(data[0:4] == b"ZXRW", f"Expected ZXRW signature, got {data[0:4]!r}")
    (
        ver, hdr_bytes, w, h, ch, bits, bayer, preset,
        c0, c1, c2, c3, strip_rows, black_hint, strip_count, map_size,
        meta_size, meta_raw, payload_bytes, orig_bytes, black, white, flags,
    ) = struct.unpack_from("<HHIIBBBBBBBBHHIIQQQQIII", data, 4)

    require(ver in (1, 2, 3) and hdr_bytes == 80, f"Bad ZXRW version/header {ver}/{hdr_bytes}")
    require(w > 0 and h > 0 and 1 <= ch <= 4 and w * h * ch <= (1 << 30), "Bad dimensions")
    require(1 <= bits <= 16 and bayer in (0, 1) and preset in (0, 1), "Bad sensor layout")
    require(strip_rows in (32, 64) and strip_count == ceil_div(h, strip_rows), "Bad strip geometry")
    require(map_size <= 80 + 4 * (7 + 131072) and orig_bytes <= 0xFFFFFFFF and flags <= 2, "Bad limits")
    cfa = [c0, c1, c2, c3]
    if bayer:
        require(ch == 1, "Bayer requires ch == 1")
        require(sorted(cfa) == [0, 1, 1, 2] and (cfa[0] == 1) == (cfa[3] == 1), f"Bad Bayer CFA {cfa}")
    if ver == 3:
        require(orig_bytes == 0 and meta_raw == 0 and meta_size == 0 and flags == 0, "Bad v3 reserved fields")

    index_bytes = 80 + map_size + 4 * strip_count
    require(index_bytes <= total, "Index extends past EOF")
    map_block = data[80 : 80 + map_size]
    col1_present = False
    if ver == 2:
        require(map_size >= 80, "v2 missing COL1")
        col1 = map_block[-80:]
        require(struct.unpack_from("<I", col1, 0)[0] == 0x314C4F43, "Missing COL1 magic")
        col1_present = True
        map_block = map_block[:-80]

    # Parse 4 ADC code maps per §3.2
    mp = 0
    adc_maps = []
    for ph in range(4):
        require(mp + 7 <= len(map_block), f"Truncated ADC map {ph}")
        base, shift, n_vals = struct.unpack_from("<HBI", map_block, mp)
        mp += 7
        require(shift <= 15 and n_vals <= 65536 and mp + 2 * n_vals <= len(map_block), f"Bad ADC map {ph}")
        sparse = list(struct.unpack_from(f"<{n_vals}H", map_block, mp)) if n_vals else []
        last = -1
        for sv in sparse:
            require(sv > last, "Unordered sparse ADC map")
            last = sv
        mp += 2 * n_vals
        adc_maps.append({"base": base, "shift": shift, "sparse_count": n_vals, "sparse": sparse})
    require(mp == len(map_block), "Trailing bytes in ADC map block")

    # Strip directory & layout per §3.3
    dir_pos = 80 + map_size
    if ver == 3:
        strip_start = index_bytes
        meta_at = strip_start + payload_bytes
        require(meta_at <= total, "v3 payload extends past EOF")
        eff_meta_size = total - meta_at
    else:
        meta_at = index_bytes
        eff_meta_size = meta_size
        strip_start = index_bytes + meta_size
        require(strip_start + payload_bytes == total, "v1/v2 payload end mismatch")

    at = strip_start
    mode_hist: dict[int, int] = {}
    excluded_modes = {0, 9, 12}
    valid_public_modes = {1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 13}
    sensor_out = bytearray(w * h * ch * 2) if decode_pixels else None

    for s_idx in range(strip_count):
        slen = struct.unpack_from("<I", data, dir_pos + 4 * s_idx)[0]
        require(slen > 0 and at + slen <= total, f"Invalid strip {s_idx} length {slen}")
        mode = data[at]
        require(mode not in excluded_modes, f"Strip {s_idx} uses excluded mode {mode}")
        require(mode in valid_public_modes, f"Strip {s_idx} unknown mode {mode}")
        if ver == 1:
            require(mode <= 8, f"v1 strip {s_idx} mode {mode} > 8")
        mode_hist[mode] = mode_hist.get(mode, 0) + 1
        body = data[at + 1 : at + slen]
        at += slen

        if decode_pixels and sensor_out is not None:
            y0 = s_idx * strip_rows
            sh = min(strip_rows, h - y0)
            if mode in (1, 2, 3, 4):
                ranked = decode_raw_model_strip(body, w, sh, ch, bayer, cfa, black_hint, green=(mode in (2, 4)), context=(mode in (3, 4)))
            elif mode == 5:
                stride = w * ch * (2 if bayer else 1)
                n_s = w * sh * ch
                bits_b = expand_zt(body, 2 * n_s)
                ranked = [0] * n_s
                for i in range(n_s):
                    z = bits_b[i] | (bits_b[n_s + i] << 8)
                    ranked[i] = (unfold_u32(z) + (ranked[i - stride] if i >= stride else 0)) & 0xFFFF
            elif mode in (7, 8, 10):
                require(bayer == 1 and ch == 1, f"Mode {mode} requires Bayer")
                ranked = decode_raw_local_strip(body, w, sh, cfa, black_hint, split=(mode == 8), adaptive=(mode == 10))
            else:
                raise NotImplementedError(f"ZXRAW full pixel verifier does not implement strip mode={mode} yet")

            # Inverse ADC CodeMap restoration per §3.2
            row_stride = w * ch
            for sy in range(sh):
                dst_row = (y0 + sy) * row_stride
                src_row = sy * row_stride
                for x in range(w):
                    for c_i in range(ch):
                        ph = (((y0 + sy) & 1) * 2 + (x & 1)) if bayer else c_i
                        am = adc_maps[ph]
                        rv = ranked[src_row + x * ch + c_i]
                        if am["sparse"]:
                            require(rv < len(am["sparse"]), "Invalid sparse ADC index")
                            restored = am["sparse"][rv]
                        else:
                            restored = am["base"] + (rv << am["shift"])
                            require(restored <= 65535, "Invalid dense ADC index")
                        struct.pack_into("<H", sensor_out, (dst_row + x * ch + c_i) * 2, restored)
    require(at == strip_start + payload_bytes, "Strip sum != payload_bytes")

    # Inspect trailing companion metadata framing per §6.1
    companion_kind = "none"
    if eff_meta_size > 0:
        mhead = data[meta_at : meta_at + min(12, eff_meta_size)]
        if mhead[:4] == b"ZM03":
            orig_dng, hole_cnt = struct.unpack_from("<II", mhead, 4)
            require(1 <= hole_cnt <= 262144 and 12 + 8 * hole_cnt <= eff_meta_size, "Bad ZM03 header")
            removed = 0
            prev = 0
            for hi in range(hole_cnt):
                hoff, hlen = struct.unpack_from("<II", data, meta_at + 12 + 8 * hi)
                require(hlen > 0 and hoff >= prev and hoff + hlen <= orig_dng, "Bad ZM03 hole")
                prev = hoff + hlen
                removed += hlen
            require(orig_dng - removed == eff_meta_size - 12 - 8 * hole_cnt, "ZM03 extent mismatch")
            companion_kind = f"ZM03(orig={orig_dng}B,holes={hole_cnt})"
        elif mhead[:2] in (b"II", b"MM"):
            companion_kind = "plain_dng_tiff"
        else:
            companion_kind = f"v{ver}_meta(flags={flags})"

    res = {
        "file": file_name,
        "bytes": total,
        "version": ver,
        "geometry": f"{w}x{h} ch={ch} bits={bits} bayer={bayer} cfa={cfa}",
        "strip_rows": strip_rows,
        "strips": strip_count,
        "col1": col1_present,
        "adc_maps": [{k: v for k, v in m.items() if k != "sparse"} for m in adc_maps],
        "strip_modes": mode_hist,
        "companion": companion_kind,
    }
    if decode_pixels and sensor_out is not None:
        digest = hashlib.sha256(sensor_out).hexdigest()
        if expected_raw_bytes is not None:
            require(len(sensor_out) == expected_raw_bytes, f"ZXRAW decoded {len(sensor_out)} B != expected {expected_raw_bytes}")
        if expected_sha256 is not None:
            require(digest == expected_sha256, f"ZXRAW decoded SHA-256 {digest} != expected {expected_sha256}")
        res["decoded_bytes"] = len(sensor_out)
        res["decoded_sha256"] = digest
        res["parity_verified"] = expected_sha256 is not None
    return res


# ---------------------------------------------------------------------------
# 3. SPEC-ZXV3D-Z3.md verifier (full header + L1/L2 + 3-tier CRC + full decode!)
# ---------------------------------------------------------------------------
def read_z3_rans_table(buf: bytes, pos: int) -> tuple[list[list[tuple[int, int, int, int]] | None], int]:
    tables: list[list[tuple[int, int, int, int]] | None] = []
    for _c in range(12):
        require(pos + 5 <= len(buf), "Truncated ZXV3D rANS mask")
        lo32 = struct.unpack_from("<I", buf, pos)[0]
        hi8 = buf[pos + 4]
        pos += 5
        mask = lo32 | (hi8 << 32)
        if mask == 0:
            tables.append(None)
            continue
        lut: list[tuple[int, int, int, int]] = [(0, 0, 0, 0)] * 256
        base = 0
        bits_set = [j for j in range(40) if (mask >> j) & 1]
        for idx, j in enumerate(bits_set):
            if idx + 1 < len(bits_set):
                b0 = buf[pos]
                pos += 1
                if b0 < 128:
                    f = b0
                else:
                    b1 = buf[pos]
                    pos += 1
                    require(1 <= b1 < 32, f"Invalid ZXV3D freq high byte {b1}")
                    f = (b0 & 127) | (b1 << 7)
            else:
                f = 256 - base
            require(1 <= f <= 256 - base, f"Invalid ZXV3D freq {f}")
            bw = 0 if j < 16 else 3 + ((j - 16) >> 1)
            pfx = j if j < 16 else 2 + (j & 1)
            entry = (base, f, bw, pfx)
            for s in range(base, base + f):
                lut[s] = entry
            base += f
        require(base == 256, "ZXV3D context sum != 256")
        tables.append(lut)
    return tables, pos


def decode_z3_plane(
    tables: list[list[tuple[int, int, int, int]] | None],
    payload: bytes,
    w: int,
    h: int,
    lo: int,
    k: int,
    shift: int,
    root: list[int] | None,
) -> list[int]:
    require(len(payload) >= 30, "ZXV3D slice payload < 30 bytes")
    states = list(struct.unpack_from("<4I", payload, 0))
    for st in states:
        require(st >= 65536, "Invalid ZXV3D initial rANS state")
    bypass_bits = struct.unpack_from("<H", payload, 16)[0]
    bypass_len = ceil_div(bypass_bits, 8)
    rem = len(payload) - 18
    require(bypass_bits <= 14 * w * h and rem >= bypass_len + 12 and ((rem - bypass_len) & 1) == 0, "Invalid ZXV3D bypass")
    rans_end = len(payload) - 12 - bypass_len
    require(payload[-12:] == b"\x00" * 12, "Non-zero ZXV3D guard trailer")
    if bypass_bits & 7:
        require((payload[rans_end + bypass_len - 1] >> (bypass_bits & 7)) == 0, "Non-zero bypass padding bits")

    cursor = 18
    bit_pos = 0
    prev = [0] * w
    err = [0] * (w + 2)
    out = [0] * (w * h)

    for y in range(h):
        enw = 0
        delta = [0] * w
        for x in range(w):
            lane = (y * w + x) & 3
            en = err[x + 1]
            ene = err[x + 2]
            c = min(11, ((4 * en + enw + ene) >> 2).bit_length())
            lut = tables[c]
            require(lut is not None, f"Inactive ZXV3D context {c}")
            st = states[lane]
            slot = st & 255
            base, freq, bw, pfx = lut[slot]
            st = (st >> 8) * freq + slot - base
            if st < 65536:
                require(cursor + 2 <= rans_end, "ZXV3D rANS underflow")
                st = (st << 16) | struct.unpack_from("<H", payload, cursor)[0]
                cursor += 2
            states[lane] = st
            tail_val = 0
            if bw:
                require(bit_pos + bw <= bypass_bits, "ZXV3D bypass underflow")
                byte_idx = rans_end + (bit_pos >> 3)
                chunk = int.from_bytes(payload[byte_idx : byte_idx + 4], "little")
                tail_val = (chunk >> (bit_pos & 7)) & ((1 << bw) - 1)
                bit_pos += bw
            z = (pfx << bw) | tail_val
            require(z < k, f"ZXV3D symbol {z} >= k={k}")
            delta[x] = unfold_u32(z)
            enw = en
            err[x + 1] = (z + 1) // 2

        nw = prev[0]
        west = nw
        for x in range(w):
            north = prev[x]
            lo_mn = west if west < north else north
            hi_mx = north if west < north else west
            pred = west + north - nw
            if pred < lo_mn:
                pred = lo_mn
            elif pred > hi_mx:
                pred = hi_mx
            a = pred + delta[x]
            if a < 0:
                v = a + k
            elif a >= k:
                v = a - k
            else:
                v = a
            nw = north
            west = v
            prev[x] = v
            i = y * w + x
            if root is not None:
                res = v + ((root[i] - lo) >> shift)
                if res >= k:
                    res -= k
            else:
                res = v
            out[i] = lo + (res << shift)

    require(cursor == rans_end and bit_pos == bypass_bits, "ZXV3D trailing slice payload")
    for st in states:
        require(st == 65536, f"ZXV3D terminal state {st} != 65536")
    return out


def verify_z3(path: Path, expected_sha256: str | None = None, expected_raw_bytes: int | None = None) -> dict:
    return verify_z3_bytes(path.read_bytes(), path.name, expected_sha256, expected_raw_bytes)


def verify_z3_bytes(raw: bytes, name: str, expected_sha256: str | None, expected_raw_bytes: int | None) -> dict:
    require(len(raw) >= 32, "ZXV3D file shorter than 32 bytes")
    prefix_offset = 5 if (len(raw) >= 37 and raw[0:5] == b"ZXV3D") else 0
    buf = raw[prefix_offset:]
    plen = len(buf)

    magic, ver, depth, height, width, tag, brick_count, header_crc = struct.unpack_from("<8I", buf, 0)
    require(magic == 0x3344585A, f"Expected ZXD3 magic 0x3344585A, got 0x{magic:08x}")
    require(ver == 0x00030302, f"Expected version 0x00030302, got 0x{ver:08x}")
    require(1 <= depth <= 65536 and 1 <= height <= 65536 and 1 <= width <= 65536, "Bad ZXV3D dims")
    require(tag in (1, 2, 3, 4, 0x101), f"Non-public ZXV3D tag {tag:#x}")
    signed = tag == 0x101
    kind = 1 if signed else tag
    word = "h" if signed else "H"

    edge = 64 if kind == 2 else 48
    nx = ceil_div(width, edge)
    ny = ceil_div(height, edge)
    per = nx * ny
    nz_groups = ceil_div(depth, 8)
    calc_count = per * nz_groups
    require(calc_count <= 16_777_216 and brick_count <= 16_777_216, "ZXV3D directory too large")
    require(depth * height * width * 2 <= 64 << 30, "ZXV3D volume too large")
    require(brick_count == calc_count, f"brick_count {brick_count} != computed {calc_count}")

    l2_start = 32 + 16 * brick_count
    data_start = l2_start + 7 * per * depth
    require(data_start <= plen, "Directories extend past EOF")

    # Tier-1 CRC: Header + L1 Directory
    calc_hcrc = crc32_ieee(struct.pack("<I", magic) + buf[0:28] + buf[32:l2_start])
    require(calc_hcrc == header_crc, f"header_crc mismatch: 0x{calc_hcrc:08x} != 0x{header_crc:08x}")

    # L1 Brick Directory contiguity
    l1 = []
    expected_off = data_start
    for i in range(brick_count):
        boff, blen, _pad = struct.unpack_from("<QII", buf, 32 + 16 * i)
        require(not signed or _pad == 0, f"Nonzero signed L1 reserved field {i}")
        require(boff == expected_off and 6 <= blen < 0x1000000 and boff + blen <= plen, f"Bad L1 entry {i}")
        l1.append((boff, blen))
        expected_off += blen
    require(expected_off == plen, "L1 bricks do not end strictly at EOF")

    vol = bytearray(depth * height * width * 2)
    shared = kind != 3
    can_ref = kind == 4
    bricks_with_root = 0
    total_slices = 0

    for bid, (boff, blen) in enumerate(l1):
        gz = bid // per
        rem = bid % per
        gy = rem // nx
        gx = rem % nx
        z0 = gz * 8
        y0 = gy * edge
        x0 = gx * edge
        d = min(8, depth - z0)
        bh = min(edge, height - y0)
        bw = min(edge, width - x0)

        l2_off = l2_start + 7 * (z0 * per + rem * d)
        l2_bytes = buf[l2_off : l2_off + 7 * d]
        body = buf[boff : boff + blen]

        meta_len = struct.unpack_from("<H", body, 0)[0]
        require(meta_len >= 5 and 6 + meta_len <= blen, f"Bad brick {bid} meta_len {meta_len}")
        meta_view = body[2 : 2 + meta_len]
        stored_bcrc = struct.unpack_from("<I", body, 2 + meta_len)[0]
        calc_bcrc = crc32_ieee(struct.pack("<I", bid) + body[0 : 2 + meta_len] + l2_bytes)
        require(calc_bcrc == stored_bcrc, f"Brick {bid} CRC mismatch")

        lo, k_minus_1, flags = struct.unpack_from(f"<{word}HB", meta_view, 0)
        k = k_minus_1 + 1
        shift = flags & 15
        root_flag = (flags & 16) != 0
        literal = signed and flags == 32
        require(literal or (flags < 32 and (not root_flag or (can_ref and d > 1))), f"Bad brick {bid} flags {flags}")
        require(lo + ((k - 1) << shift) <= (32767 if signed else 65535), f"Bad brick {bid} domain")
        if root_flag:
            bricks_with_root += 1

        ends = [meta_len + 6]
        slice_crcs = []
        for s in range(d):
            e_pos = int.from_bytes(l2_bytes[7 * s : 7 * s + 3], "little")
            scrc = struct.unpack_from("<I", l2_bytes, 7 * s + 3)[0]
            require(ends[-1] < e_pos <= blen, f"Bad brick {bid} slice {s} L2 end {e_pos}")
            ends.append(e_pos)
            slice_crcs.append(scrc)
        require(ends[-1] == blen, f"Brick {bid} L2 end {ends[-1]} != {blen}")

        slice_views = []
        for s in range(d):
            sv = body[ends[s] : ends[s + 1]]
            calc_scrc = crc32_ieee(struct.pack("<QII", bid, s, len(sv)) + sv)
            require(calc_scrc == slice_crcs[s], f"Brick {bid} slice {s} CRC mismatch")
            slice_views.append(sv)
            total_slices += 1

        if literal or k == 1:
            if literal:
                require(lo == 0 and k == 1 and meta_len == 5, f"Bad literal header {bid}")
                require(all(len(sv) == 2 * bw * bh for sv in slice_views), f"Bad literal size {bid}")
            elif signed:
                require(flags == 0 and meta_len == 5 and all(sv == b"\x00" for sv in slice_views),
                        f"Bad signed constant {bid}")
            plane_const = struct.pack(f"<{word}", lo) * bw
            for s in range(d):
                z_base = (z0 + s) * height * width
                for iy in range(bh):
                    dst_off = (z_base + (y0 + iy) * width + x0) * 2
                    start = iy * bw * 2
                    vol[dst_off : dst_off + bw * 2] = slice_views[s][start:start+bw*2] if literal else plane_const
            continue

        model_bytes = meta_view[5:]
        shared_tables = None
        if shared:
            shared_tables, mpos = read_z3_rans_table(model_bytes, 0)
            require(mpos == len(model_bytes), f"Brick {bid} trailing model bytes")
        else:
            require(len(model_bytes) == 0, f"B48solo brick {bid} unexpected shared model")

        anchor_plane: list[int] | None = None
        for s in range(d):
            sv = slice_views[s]
            if shared:
                tables = shared_tables
                s_payload = sv
            else:
                tables, spos = read_z3_rans_table(sv, 0)
                s_payload = sv[spos:]
            assert tables is not None
            plane = decode_z3_plane(tables, s_payload, bw, bh, lo, k, shift, anchor_plane if (root_flag and s > 0) else None)
            if s == 0 and root_flag:
                anchor_plane = plane
            z_base = (z0 + s) * height * width
            for iy in range(bh):
                row_vals = plane[iy * bw : (iy + 1) * bw]
                dst_off = (z_base + (y0 + iy) * width + x0) * 2
                vol[dst_off : dst_off + bw * 2] = struct.pack(f"<{bw}{word}", *row_vals)

    digest = hashlib.sha256(vol).hexdigest()
    if expected_raw_bytes is not None:
        require(len(vol) == expected_raw_bytes, f"Decoded bytes {len(vol)} != expected {expected_raw_bytes}")
    if expected_sha256 is not None:
        require(digest == expected_sha256, f"Decoded SHA-256 {digest} != expected {expected_sha256}")

    kind_names = {1: "B48", 2: "B64", 3: "B48solo", 4: "B48root"}
    return {
        "file": name,
        "bytes": len(raw),
        "prefix_offset": prefix_offset,
        "geometry": f"{depth}x{height}x{width} {'int16' if signed else 'uint16'}",
        "tag": hex(tag),
        "kind": f"{kind} ({kind_names[kind]})",
        "bricks": brick_count,
        "slices_crc_verified": total_slices,
        "root_bricks": bricks_with_root,
        "decoded_bytes": len(vol),
        "decoded_sha256": digest,
        "parity_verified": expected_sha256 is not None,
    }


def verify_signed_z3() -> None:
    # Fixed 2x2x4 .z3 vectors matching the typed C API cases. No writer or
    # native library is needed to check the wire bytes and signed samples.
    cases = (
        ("literal", (-32768, 32767, -1, 0, 1, 1024, -1024, 7),
         "5a584433020303000200000002000000040000000101000001000000969aa549"
         "3e000000000000002b000000000000001b00003117d0f32b00001672f5720500"
         "00000000209b30abb40080ff7fffff00000100000400fc07000080ff7fffff00"
         "000100000400fc0700"),
        ("constant", (-32768,) * 8,
         "5a58443302030300020000000200000004000000010100000100000047f1bc76"
         "3e000000000000000d000000000000000c00000dd88ff40d00004eccf4e30500"
         "0080000000031f976e0000"),
        ("modeled", (-1, 0, 1, 2, 0, 1, 2, -2),
         "5a584433020303000200000002000000040000000101000001000000af660d30"
         "3e000000000000008300000000000000650000e04a384983000002b7b0c44100"
         "feff040000040000000004000000000400000000040000000004000000000400"
         "0000000400000000040000000004000000000400000000040000000004000000"
         "00ec2f27e6000001000000010000000100000001000000000000000000000000"
         "0000000000010000000100000001000000010000000000000000000000000000"
         "00"),
    )
    for label, samples, wire in cases:
        expected = struct.pack("<8h", *samples) * 2
        digest = hashlib.sha256(expected).hexdigest()
        for prefix in (b"", b"ZXV3D"):
            result = verify_z3_bytes(prefix + bytes.fromhex(wire), label + ".z3", digest, len(expected))
            require(result["tag"] == "0x101" and result["slices_crc_verified"] == 2, label)
        print(f"  PASS signed B48 0x101 {label} (both prefixes) SHA-256={digest}")


def expect_rejection(check, reason: str) -> None:
    try:
        check()
    except AssertionError as error:
        require(str(error) == reason, f"Expected {reason}, got {error}")
    else:
        raise AssertionError(f"Expected rejection: {reason}")


def verify_z3_limits() -> None:
    # Header-only probes. A directory EOF error would mean a missing or late guard.
    cases = (
        (9, 65536, 65536, "ZXV3D volume too large"),
        (65536, 49, 49153, "ZXV3D directory too large"),
        (8, 65536, 65536, "Directories extend past EOF"),  # exactly 64 GiB
    )
    for depth, height, width, reason in cases:
        count = ceil_div(depth, 8) * ceil_div(height, 48) * ceil_div(width, 48)
        for prefix, tag in ((b"", 1), (b"ZXV3D", 0x101)):
            header = prefix + struct.pack("<4s7I", b"ZXD3", 0x30302, depth, height, width, tag, count, 0)
            expect_rejection(lambda: verify_z3_bytes(header, "limits.z3", None, None), reason)
    print("  PASS Z3 geometry limits (64 GiB, 16,777,216 bricks) before directory access")


# Fixed wire images: flags, expected directory offset, one decoded pixel and file bytes.
# Layer 0 is constant (mode 1). Layer 1 copies it by global tile index (mode 45).
ZXIL_V22_CASES = (
    (1, 196, bytes.fromhex("345678"), bytes.fromhex(
        "5a58494c0200020040000000010000004000000030000000020000000000000000010000040000000000000000000000"
        "0200000000000000eb00000000000000000000000000000040000000300000000300000001000000ffff000000000000"
        "010000000100000000000000020000000000000000000000000000000000000000000000000000004000000030000000"
        "0300000001000000ffff0000000000000100000001000000020000000200000001000000000000000000000000000000"
        "4c304c31e4000000000000000300000001000000e700000000000000040000002d00000034567800000000")),
    (5, 200, bytes.fromhex("3412"), bytes.fromhex(
        "5a58494c0200020040000000050000004000000030000000020000000000000000010000040000000000000000000000"
        "0200000000000000f600000000000000000000000000000040000000300000000100000002000000ffff000000000000"
        "010000000100000000000000020000000000000000000000000000000000000000000000000000004000000030000000"
        "0100000002000000ffff0000000000000100000001000000020000000200000001000000000000000000000000000000"
        "4c304c3103556356e8000000000000000600000001000000ee00000000000000080000002d0000003412c787828d0000"
        "000027746668")),
    (13, 224, bytes.fromhex("450a"), bytes.fromhex(
        "5a58494c02000200400000000d0000004000000030000000020000000000000000010000040000000000000000000000"
        "02000000000000000e01000000000000000000000000000040000000300000000100000002000000ffff000000000000"
        "010000000100000000000000020000000000000000000000000000000000000000000000000000004000000030000000"
        "0100000002000000ffff0000000000000100000001000000020000000200000001000000000000000000000000000000"
        "4c304c31030c0000010d0001000000000000a04000000000000090403e32f10000010000000000000600000001000000"
        "0601000000000000080000002d000000450a2657caa80000000027746668")),
)


def decode_zxil_pair(data: bytes) -> tuple[int, int, bytes]:
    """Read the two single-tile layers used by these vectors, without libzxdec."""
    header = struct.unpack_from("<4s11IQQ", data)
    magic, version, head, flags, w, h, layers, preview, tile, names, icc, base, count, size = header
    require((magic, version, head) == (b"ZXIL", 0x20002, 64) and flags in (1, 5, 13), "ZXIL header")
    require((w, h, layers, preview, tile, base, count, size) == (64, 48, 2, 0, 256, 0, 2, len(data)),
            "ZXIL geometry")
    at = head + 64 * (layers + preview) + names + icc
    if flags & 8:
        display = struct.unpack_from("<8Bdd", data, at)
        require(display == (3, 12, 0, 0, 1, 13, 0, 1, 2048, 1024), "ZXIL display record")
        at += 24
    trailer = 4 if flags & 4 else 0
    if trailer:
        require(crc32_ieee(data[:at]) == struct.unpack_from("<I", data, at)[0], "ZXIL metadata CRC")
        at += trailer
    layout = (3, 1) if flags == 1 else (1, 2)
    for i in range(layers):
        page = struct.unpack_from("<ii10IQQ", data, head + 64 * i)
        require(page == (0, 0, w, h, *layout, 65535, 0, 1, 1, 2*i, 2, i, 0), "ZXIL page layout")
    require(data[head + layers*64:head + layers*64 + names] == b"L0L1", "ZXIL name pool")

    next_offset = at + count * 16
    packets = []
    for index, expected_mode in enumerate((1, 45)):
        offset, length, mode = struct.unpack_from("<QII", data, at + index * 16)
        require(offset == next_offset and length > trailer and offset + length <= size, "ZXIL tile range")
        require(mode == expected_mode, "ZXIL tile mode")
        next_offset += length
        body = data[offset:next_offset - trailer]
        if trailer:
            prefix = struct.pack("<QII", index, mode, len(body))
            stored = struct.unpack_from("<I", data, next_offset - trailer)[0]
            require(crc32_ieee(prefix + body) == stored, f"ZXIL tile {index} CRC")
        packets.append(body)
    require(next_offset == size and len(packets[0]) == layout[0] * layout[1], "ZXIL constant size")
    require(len(packets[1]) == 4, "ZXIL copy length")
    source, = struct.unpack("<I", packets[1])
    require(source == 0, "ZXIL one-hop reference")
    return flags, at, packets[source] * (w * h)


def verify_zxil_v22() -> None:
    for flags, directory, pixel, wire in ZXIL_V22_CASES:
        require(decode_zxil_pair(wire) == (flags, directory, pixel * (64 * 48)), "ZXIL pixel parity")
        verify_zxil_v2_bytes(wire, "layer-copy.zxil", hashlib.sha256(pixel * (2 * 64 * 48)).hexdigest())
        if flags & 4:
            # Flip only a checksum byte. Bad references must not fail for another reason.
            for offset, reason in ((directory - 1, "ZXIL metadata CRC"),
                                   (len(wire) - 9, "ZXIL tile 0 CRC"),
                                   (len(wire) - 1, "ZXIL tile 1 CRC")):
                bad = bytearray(wire)
                bad[offset] ^= 1
                expect_rejection(lambda: decode_zxil_pair(bytes(bad)), reason)
        else:
            expect_rejection(lambda: decode_zxil_pair(wire[:-4] + struct.pack("<I", 1)),
                             "ZXIL one-hop reference")
        print(f"  PASS ZXIL v2.2 flags={flags} directory={directory} "
              f"{'RGB8' if flags == 1 else 'Gray16'} copy and rejection checks")


# ---------------------------------------------------------------------------
# 4. SPEC-ZXI-ZXIL.md — ZXI27S, ZXIL v1.0, ZXIL v2.0, ZXIL v2.2 independent decoders
# ---------------------------------------------------------------------------
ZXI_MAX_DIM = 300_000
ZXI_MAX_STRIPE_BYTES = 1 << 30
ZXIL_MAX_POOL_BYTES = 64 * 1024 * 1024
ZXIL_PUBLIC_MODES = frozenset((0, 1, 2, 8, 9, 10, 11, 16, 32, 33, 34, 35, 36, 45))
ZXIL_GRAY_MODES = frozenset((0, 1, 2, 8, 9, 45))


def validate_display_record(rec_bytes: bytes, is_gray16: bool) -> dict:
    require(len(rec_bytes) == 24, "Display record must be 24 bytes")
    fields, valid_bits, is_signed, zero_b, cicp_p, cicp_t, cicp_m, cicp_full, win_w, win_c = struct.unpack(
        "<8Bdd", rec_bytes
    )
    require(zero_b == 0, "Display record reserved byte must be zero")
    require(fields in (1, 2, 3), f"Invalid display record fields mask {fields}")
    if fields & 1:
        require(cicp_full in (0, 1), f"Invalid CICP full-range flag {cicp_full}")
    else:
        require((cicp_p, cicp_t, cicp_m, cicp_full) == (0, 0, 0, 0), "Disabled CICP bytes must be zero")
    if fields & 2:
        require(is_gray16, "Gray display window requires Gray16")
        require(valid_bits in (0, 10, 12, 16), f"Invalid Gray window valid_bits {valid_bits}")
        require(is_signed in (0, 1), f"Invalid Gray window is_signed {is_signed}")
        require(math.isfinite(win_w) and 1.0 <= win_w <= 131072.0, f"Invalid Gray window width {win_w}")
        require(math.isfinite(win_c) and -65536.0 <= win_c <= 65536.0, f"Invalid Gray window center {win_c}")
    else:
        require(valid_bits == 0 and is_signed == 0, "Disabled window valid_bits/is_signed must be zero")
        require(rec_bytes[8:24] == b"\x00" * 16, "Disabled window binary64 fields must be zero")
    return {
        "fields": fields,
        "cicp": (cicp_p, cicp_t, cicp_m, cicp_full) if (fields & 1) else None,
        "window": (valid_bits, is_signed, win_w, win_c) if (fields & 2) else None,
    }


def decode_zxi_rans_byte_plane(buf: bytes, pos: int, count: int) -> tuple[bytes, int]:
    require(pos + 4 <= len(buf), "Truncated ZXI byte-plane length")
    plen = struct.unpack_from("<I", buf, pos)[0]
    pos += 4
    if plen == 0:
        require(pos + count <= len(buf), "Truncated ZXI literal byte plane")
        return buf[pos : pos + count], pos + count
    if plen == 1:
        require(count > 1 and pos + 1 <= len(buf), "Invalid ZXI constant byte plane")
        return bytes((buf[pos],)) * count, pos + 1
    require(plen < count and pos + plen <= len(buf), "Invalid ZXI bounded byte-plane length")
    body = buf[pos : pos + plen]
    bp = 0
    sym_cnt = body[0] + 1
    bp += 1
    require(2 <= sym_cnt <= 256 and bp + 3 * sym_cnt + 16 <= len(body), "Truncated ZXI rANS frequency table")
    prev_sym = -1
    cum_total = 0
    sym_at = [0] * 4096
    cum_at = [0] * 4096
    freq_at = [0] * 4096
    for _ in range(sym_cnt):
        sym, freq = struct.unpack_from("<BH", body, bp)
        bp += 3
        require(sym > prev_sym and freq > 0 and cum_total + freq <= 4096, "Invalid ZXI rANS frequency table")
        for s in range(cum_total, cum_total + freq):
            sym_at[s] = sym
            cum_at[s] = cum_total
            freq_at[s] = freq
        cum_total += freq
        prev_sym = sym
    require(cum_total == 4096, "ZXI rANS frequency sum != 4096")
    states = list(struct.unpack_from("<4I", body, bp))
    bp += 16
    for st in states:
        require((1 << 23) <= st < (1 << 31), f"ZXI rANS initial state out of range: {st}")
    out = bytearray(count)
    blen = len(body)
    for i in range(count):
        lane = i & 3
        x = states[lane]
        slot = x & 4095
        out[i] = sym_at[slot]
        x = freq_at[slot] * (x >> 12) + slot - cum_at[slot]
        while x < (1 << 23):
            require(bp < blen, "ZXI rANS renormalization underflow")
            x = (x << 8) | body[bp]
            bp += 1
        states[lane] = x
    require(bp == blen, "ZXI rANS trailing renormalization bytes")
    for st in states:
        require(st == (1 << 23), f"ZXI rANS terminal state {st} != {1 << 23}")
    return bytes(out), pos + plen


def decode_zxi_high_depth_stripe(stripe: bytes, w: int, rows: int, ch: int, depth: int) -> bytes:
    require(len(stripe) >= 1, "Empty ZXI high-depth stripe")
    tag = stripe[0]
    unit = 1 if depth == 8 else 2
    mask = (1 << depth) - 1
    n = w * rows
    if tag == 0:
        expected = 1 + n * ch * unit
        require(len(stripe) == expected, f"ZXI literal stripe len {len(stripe)} != {expected}")
        raw = stripe[1:]
        if depth == 10:
            for (v,) in struct.iter_unpack("<H", raw):
                require(v <= mask, f"ZXI D=10 literal sample {v} > {mask}")
        return raw
    require(tag == 1 and ch in (3, 4), f"Unsupported ZXI high-depth stripe tag {tag} for ch={ch}")
    pos = 1
    planes_per_comp: list[list[bytes]] = []
    for _ in range(ch):
        comp_planes = []
        for _ in range(unit):
            pl, pos = decode_zxi_rans_byte_plane(stripe, pos, n)
            comp_planes.append(pl)
        planes_per_comp.append(comp_planes)
    require(pos == len(stripe), "Trailing bytes in ZXI high-depth tag-1 stripe")

    recon = _zxi_restore(planes_per_comp, w, rows, depth)
    return _zxi_interleave(recon, n, ch, depth)


def _zxi_restore(planes, w: int, rows: int, depth: int, *, kind: str = "folded"):
    """Share the §3 inverse with §4.1 (raw byte innovations) and §5.1 (signed LL)."""
    n = w * rows
    mask = (1 << depth) - 1
    recon = []
    for component in planes:
        lo_p = component[0]
        hi_p = component[1] if len(component) == 2 else None
        vals = [0] * n
        prev_row = [0] * w
        for y in range(rows):
            row_base = y * w
            west = 0
            nw = 0
            for x in range(w):
                idx = row_base + x
                z = lo_p[idx] | ((hi_p[idx] << 8) if hi_p is not None else 0)
                north = prev_row[x]
                pred = north if x == 0 else median_predict(west, north, nw)
                if kind == "tile":
                    v = (z + (pred if x else 0)) & 255
                elif kind == "ll":
                    v = pred + z
                    require(-4095 <= v <= 4095, "TW2 low coefficient out of range")
                else:
                    require(z <= mask, f"ZXI folded sample {z} > {mask}")
                    v = (pred + unfold_u32(z)) & mask
                vals[idx] = v
                nw = north
                west = v
                prev_row[x] = v
        recon.append(vals)
    return recon


def _zxi_interleave(recon, n: int, ch: int, depth: int) -> bytes:
    mask = (1 << depth) - 1
    unit = 1 if depth == 8 else 2
    half_bias = 1 << (depth - 1)
    out = bytearray(n * ch * unit)
    for i in range(n):
        g = recon[0][i]
        r = (recon[1][i] + g - half_bias) & mask
        b = (recon[2][i] + g - half_bias) & mask
        if unit == 1:
            base = i * ch
            out[base] = r
            out[base + 1] = g
            out[base + 2] = b
            if ch == 4:
                out[base + 3] = recon[3][i]
        else:
            if ch == 3:
                struct.pack_into("<3H", out, i * 6, r, g, b)
            else:
                struct.pack_into("<4H", out, i * 8, r, g, b, recon[3][i])
    return bytes(out)


_ZXI_L = 1 << 23


class _ZxiStream:
    """A bounded cursor shared by the Z8MP and TW2 rANS readers."""
    def __init__(self, data):
        self.data = memoryview(data)
        self.pos = 0

    def take(self, size):
        p = self.pos
        require(size <= len(self.data) - p, "Truncated ZXI substream")
        self.pos += size
        return self.data[p:self.pos]

    def byte(self):
        require(self.pos < len(self.data), "Truncated ZXI byte")
        self.pos += 1
        return self.data[self.pos - 1]

    def finish(self):
        require(self.pos == len(self.data), "Trailing bytes in ZXI substream")

    def refill(self, state):
        while state < _ZXI_L:
            state = (state << 8) | self.byte()
        return state

    def symbol(self, model, state):
        slot = state & 4095
        value, start, freq = model[slot]
        return value, self.refill(freq * (state >> 12) + slot - start)


def _zxi_model(entries):
    table = []
    for value, freq in entries:
        start = len(table)
        require(0 < freq <= 4096 - start, "ZXI model frequency out of range")
        table.extend([(value, start, freq)] * freq)
    require(len(table) == 4096, "ZXI model frequency sum != 4096")
    return table


def _zxi_tile(stream, w, h):
    """SPEC-ZXI-ZXIL §4. One matched-context RGB tile, including its header."""
    magic, tw, th, reserved, profile, size = struct.unpack("<4s5I", stream.take(24))
    require((magic, tw, th, reserved, profile) == (b"Z8MP", w, h, 0, 84), "Invalid Z8MP header")
    src = _ZxiStream(stream.take(size))
    flag, length = struct.unpack("<BI", src.take(5))
    table = src.take(length)
    if flag == 1:
        table = zstd_decompress_exact(bytes(table), 6144)
    else:
        require(flag == 0 and length == 6144, "Invalid Z8MP table encoding")
    models = [_zxi_model((i, f) for i, f in enumerate(freqs) if f)
              for freqs in struct.iter_unpack("<256H", table)]
    states = list(struct.unpack("<4I", src.take(16)))
    require(all(_ZXI_L <= x < 1 << 31 for x in states), "Invalid Z8MP initial state")

    # Contexts see *residuals*. Lane numbers continue across row and plane edges.
    planes = []
    area = w * h
    for c, (a, b, d) in enumerate(((6, 1, 20), (3, 0, 9), (4, 0, 10))):
        raw = bytearray(area)
        prev = [0] * (w + 2)
        for y in range(h):
            curr = [0] * (w + 2)
            for x in range(w):
                l, t, r = prev[x], prev[x + 1], prev[x + 2]
                total = l + t + r
                ctx = 2 + (total > d) if total > a else int(max(l, t, r) > b)
                i = y * w + x
                j = (c * area + i) & 3
                v, states[j] = src.symbol(models[4 * c + ctx], states[j])
                raw[i] = v
                curr[x + 1] = min(v, 256 - v)
            prev = curr
        planes.append((raw,))
    src.finish()
    require(states == [_ZXI_L] * 4, "Invalid Z8MP terminal state")
    green, red_delta, blue_delta = _zxi_restore(planes, w, h, 8, kind="tile")
    out = bytearray(3 * area)
    for i, g in enumerate(green):
        red = (g + red_delta[i] - 128) & 255
        out[3 * i] = red
        out[3 * i + 1] = g
        out[3 * i + 2] = ((red + g) // 2 + blue_delta[i] - 128) & 255
    return out


def _zxi_tile_band(stream, w, rows, lengths=None):
    out = bytearray(w * rows * 3)
    for x in range(0, w, 512):
        tw = min(512, w - x)
        if lengths is None:
            tile = _zxi_tile(stream, tw, rows)
        else:
            size, = struct.unpack("<I", lengths.take(4))
            packet = _ZxiStream(stream.take(size))
            tile = _zxi_tile(packet, tw, rows)
            packet.finish()
        for y in range(rows):
            dst = (y * w + x) * 3
            out[dst:dst + 3 * tw] = tile[y * tw * 3:(y + 1) * tw * 3]
    return out


def decode_zxi_fam3_tag5(payload: bytes, w: int, rows: int, ch: int) -> bytes:
    require(ch == 3 and 1 <= rows <= 512, "ZXI tag 5 requires RGB and at most 512 rows")
    stream = _ZxiStream(payload)
    out = _zxi_tile_band(stream, w, rows)
    stream.finish()
    return bytes(out)


def _decode_zxti(data, name):
    """Legacy §4.2 wrapper for the same tiles, with a separate length directory."""
    src = _ZxiStream(data)
    magic, w, h, layout, icc = struct.unpack("<4sII8sI", src.take(24))
    require(magic == b"ZXTI" and layout == b"\x08\x01\x01" + bytes(5), "Invalid ZXTI header")
    require(1 <= w <= ZXI_MAX_DIM and 1 <= h <= ZXI_MAX_DIM, "Invalid ZXTI size")
    src.take(icc)
    tw, th, count = struct.unpack("<3I", src.take(12))
    require((tw, th) == (min(w, 512), min(h, 512)), "Invalid ZXTI tile size")
    require(count == ceil_div(w, tw) * ceil_div(h, th), "Invalid ZXTI tile count")
    lengths = _ZxiStream(src.take(4 * count))
    out = bytearray()
    for y in range(0, h, th):
        out.extend(_zxi_tile_band(src, w, min(h - y, th), lengths))
    src.finish()
    lengths.finish()
    return {"file": name, "bytes": len(data), "geometry": f"{w}x{h} ch=3 D=8 alpha=0 ZXTI",
            "icc_bytes": icc, "display_record": None, "stripes": ceil_div(h, th),
            "stripe_tags": ["ZXTI:Z8MP"], "decoded_bytes": len(out),
            "decoded_sha256": hashlib.sha256(out).hexdigest()}, bytes(out)


def _tw_model(src):
    used = src.byte()
    if not used:
        return None
    entries = []
    prev = 0
    for _ in range(used):
        key = src.byte()
        gap, small = (src.byte(), src.byte()) if key == 255 else divmod(key, 8)
        token = prev + gap
        require(token < 108 and small <= 7, "Invalid TW2 token or frequency")
        freq = 1 + small
        if small == 7:
            a = src.byte()
            freq += (a & 127) + (src.byte() * 128 if a & 128 else 0)
        entries.append((token, freq))
        prev = token + 1
    return _zxi_model(entries)


def _tw_get(grid, x, y):
    if not grid or not grid[0]:
        return 0
    return grid[clamp(y, 0, len(grid) - 1)][clamp(x, 0, len(grid[0]) - 1)]


def _tw_neighbors(grid, x, y, left, right, *, errors=False):
    w = grid[y][x - 1] if x > left else 0
    n = grid[y - 1][x] if y else 0
    nw = grid[y - 1][x - 1] if y and x > left else (n if errors else 0)
    ne = grid[y - 1][x + 1] if y and x + 1 < right else n
    ww = grid[y][x - 2] if x > left + 1 else w
    nn = grid[y - 2][x] if y > 1 else n
    return w, n, nw, ne, ww, nn


def _tw_band(data, w, h, rev, low, direction=0, earlier=(), guide=None, color=None):
    """§5.2. Detail and error taps are lane-local, low and guide taps are global."""
    require(w * h or not data, "Nonempty TW2 packet for empty band")
    grid = [[0] * w for _ in range(h)]
    if not data:
        return grid
    src = _ZxiStream(data)
    weights = list(struct.iter_unpack("<9h", src.take(72)))
    require(all(abs(v) <= 256 for row in weights for v in row), "TW2 weight outside range")
    chroma = guide is not None
    models = [_tw_model(src) for _ in range(324 if chroma else 108)]
    if rev == 2 and w >= 32 and w * h >= 256:
        headers = list(struct.iter_unpack("<II", src.take(128)))
        require(len(data) - src.pos < (1 << 31) - 5, "TW2 lanes too large")
    else:
        state, = struct.unpack("<I", src.take(4))
        headers = [(len(data) - src.pos, state)]
    require(sum(size for size, _ in headers) == len(data) - src.pos, "TW2 lane lengths")
    errors = [[0] * w for _ in range(h)] if chroma else None
    step, extra = divmod(w, len(headers))
    left = 0
    for lane, (size, state) in enumerate(headers):
        require(_ZXI_L <= state < 1 << 31, "Invalid TW2 initial state")
        stream = _ZxiStream(src.take(size))
        right = left + step + (lane < extra)
        for y in range(h):
            for x in range(left, right):
                west, north, nw, ne, ww, nn = _tw_neighbors(grid, x, y, left, right)
                a = _tw_get(low, x, y)
                e = _tw_get(low, x + 1, y)
                s = _tw_get(low, x, y + 1)
                if direction == 0:
                    curve = (a + e - _tw_get(low, x - 1, y) - _tw_get(low, x + 2, y)) >> 2
                elif direction == 1:
                    curve = (a + s - _tw_get(low, x, y - 1) - _tw_get(low, x, y + 2)) >> 2
                else:
                    curve = (a + _tw_get(low, x + 1, y + 1) - e - s) >> 1
                g, c = _tw_get(guide, x, y), _tw_get(color, x, y)
                u = _tw_get(earlier[0], x, y) if direction else 0
                v = _tw_get(earlier[1], x, y) if direction == 2 else 0
                horiz, vert = abs(a - e), abs(a - s)
                local = (abs(west) + abs(north) + abs(nw) + abs(ne) + abs(ww) + abs(nn) + 3) // 6
                level = min(8, local.bit_length())
                slope = min(3, (horiz + vert).bit_length() // 2)
                ref = min(2, (abs(g) + abs(c) + abs(u) + abs(v)).bit_length() // 2)
                index = (4 * level + slope) * 3 + ref
                if chroma:
                    err = (sum(_tw_neighbors(errors, x, y, left, right, errors=True)) + 3) // 6
                    scale = (1 << level) // 2 + 1
                    index = 3 * index + (0 if 3 * err < 2 * scale else 1 if 2 * err < 3 * scale else 2)
                model = models[index]
                require(model is not None, "Selected empty TW2 model")
                token, state = stream.symbol(model, state)
                if token >= 64:
                    bits = (token - 64) // 4 + 4
                    token = ((4 + (token & 3)) << bits) | (state & ((1 << bits) - 1))
                    require(token <= 65535, "Invalid TW2 folded innovation")
                    state = stream.refill(state >> bits)
                residual = unfold_u32(token)
                if chroma:
                    errors[y][x] = abs(residual)
                regime = int(horiz > vert) + 2 * (west * north > 0)
                taps = (west, north, curve, g, c, ww, nn, u, v)
                pred = (64 + sum(k * t for k, t in zip(weights[regime], taps))) >> 7
                value = clamp(pred, -4095, 4095) + residual
                require(-32768 <= value <= 32767, "TW2 coefficient out of range")
                grid[y][x] = value
        stream.finish()
        require(state == _ZXI_L, "Invalid TW2 terminal state")
        left = right
    src.finish()
    return grid


def _tw_lift(lo, hi, inverse):
    """Ordinary 5/3 lifting of a single line (§5.1), in place."""
    if not hi:
        return

    def predict(sign):
        for i in range(len(hi)):
            hi[i] += sign * ((lo[i] + lo[min(i + 1, len(lo) - 1)]) >> 1)

    def update(sign):
        for i in range(len(lo)):
            lo[i] += sign * ((hi[max(0, i - 1)] + hi[min(i, len(hi) - 1)] + 2) >> 2)

    if inverse:
        update(-1)
        predict(1)
    else:
        predict(-1)
        update(1)


def _tw_transpose(rows):
    return [list(col) for col in zip(*rows)]


def _tw_split(rows):
    lo, hi = [r[::2] for r in rows], [r[1::2] for r in rows]
    for a, b in zip(lo, hi):
        _tw_lift(a, b, False)
    return _tw_transpose(lo), _tw_transpose(hi)


def _tw_join(lo, hi):
    if not hi:
        return _tw_transpose(lo)
    lines = []
    for a, b in zip(lo, hi):
        a, b = list(a), list(b)
        _tw_lift(a, b, True)
        row = [0] * (len(a) + len(b))
        row[::2], row[1::2] = a, b
        lines.append(row)
    return _tw_transpose(lines)


def _tw_inverse(low, bands):
    h, v, d = bands
    cols = _tw_join(_tw_transpose(low), _tw_transpose(v))
    other = _tw_join(_tw_transpose(h), _tw_transpose(d))
    return _tw_transpose(_tw_join(cols, other))


def _tw_luma(w, h, low, bands, weights):
    hor, ver, diag = bands
    last_x, last_y = (w - 1) & ~1, (h - 1) & ~1
    result = [[0] * w for _ in range(h)]

    def p(x, y):
        return _tw_get(result, x, y)

    def put(x, y, value):
        require(0 <= value <= 255, "TW2 luma out of range")
        result[y][x] = value

    def cross(a, b, c, d):
        f, s = abs(a - b) + 1, abs(c - d) + 1
        return ((a + b) * s + (c + d) * f + f + s) // (2 * (f + s))

    for y in range(0, h, 2):
        for x in range(0, w, 2):
            i, j = x // 2, y // 2
            total = (_tw_get(hor, i - 1, j) + _tw_get(hor, i, j)
                     + _tw_get(ver, i, j - 1) + _tw_get(ver, i, j))
            put(x, y, low[j][i] - ((total + 4) >> 3))
        for x in range(1, w, 2):
            put(x, y, hor[y // 2][x // 2] + ((p(x - 1, y) + p(min(x + 1, last_x), y)) >> 1))
    for parity, band in enumerate((ver, diag)):
        for y in range(1, h, 2):
            t, b = y - 1, min(y + 1, last_y)
            for x in range(parity, w, 2):
                l, r = x - 1, min(x + 1, last_x) if parity else x + 1
                n, s = p(x, t), p(x, b)
                nw, ne, sw, se = p(l, t), p(r, t), p(l, b), p(r, b)
                outer = p(x, t - 2) + p(x, min(b + 2, last_y))
                if not parity:
                    axial, fwd, back = abs(n - s), abs(nw - se), abs(ne - sw)
                    base = (n + s) >> 1
                    reg = 1 + (1 if fwd < axial and fwd <= back else 2 if back < axial else 0)
                    taps = (((nw + se + 1) >> 1) - base, ((ne + sw + 1) >> 1) - base,
                            (n + s - outer + 2) >> 2, (nw + ne - 2*n - sw - se + 2*s + 2) >> 2)
                else:
                    a, d = p(l, y), p(r, y)
                    ax, di = a + d + n + s, nw + ne + sw + se
                    base, reg = cross(a, d, n, s), 0
                    taps = (((ax + 2) >> 2) - base, (ax - di + 2) >> 2,
                            cross(nw, se, ne, sw) - ((di + 2) >> 2),
                            (ax - p(l - 2, y) - p(min(r + 2, last_x), y) - outer + 2) >> 2)
                delta = (128 + sum(weights[4 * reg + k] * tap for k, tap in enumerate(taps))) >> 8
                put(x, y, band[y // 2][x // 2] + clamp(base + delta, 0, 255))
    return result


def _tw_details(parts, w, h, rev, low, guide=None, color=None):
    out = []
    for d, payload in enumerate(parts):
        bw = (w + (d == 1)) // 2
        bh = (h + (d == 0)) // 2
        out.append(_tw_band(payload, bw, bh, rev, low, d, out,
                            guide[d] if guide else None, color[d] if color else None))
    return out


def decode_zxi_tw2(stripe: bytes, w: int, h: int) -> bytes:
    """§5. Family 1 and the 'T' alternative of family 3 share the full prefix."""
    src = _ZxiStream(stripe)
    require(src.take(3) == b"TW2", "Invalid TW2 signature")
    rev = src.byte()
    require(rev in (1, 2), "Unsupported TW2 revision")
    weights = struct.unpack("<16h", src.take(32))
    require(all(abs(v) <= 512 for v in weights), "Invalid TW2 luma weights")
    parts = [src.take(n) for n in struct.unpack("<21I", src.take(84))]
    src.finish()
    lw, lh = (w + 1) // 2, (h + 1) // 2
    cw, ch = (lw + 1) // 2, (lh + 1) // 2
    planes, guide, color = [], None, None
    for c in range(3):
        base = 7 * c
        ll = _tw_band(parts[base], cw, ch, rev, [[0]])
        flat = [value for row in ll for value in row]
        restored, = _zxi_restore([(flat,)], cw, ch, 0, kind="ll")
        ll = [restored[i:i + cw] for i in range(0, len(restored), cw)]
        coarse = _tw_details(parts[base + 1:base + 4], lw, lh, rev, ll)
        low = _tw_inverse(ll, coarse)
        detail = _tw_details(parts[base + 4:base + 7], w, h, rev, low, guide, color)
        if c == 0:
            y = _tw_luma(w, h, low, detail, weights)
            planes.append(y)
            # Chroma is guided by an ordinary split of the reconstructed Y.
            lo, hi = _tw_split(y)
            _, v = _tw_split(lo)
            hor, diag = _tw_split(hi)
            guide = hor, v, diag
        else:
            if c == 1:
                color = detail
            planes.append(_tw_inverse(low, detail))
    out = bytearray()
    for rows in zip(*planes):
        for yval, co, cg in zip(*rows):
            mid = yval - (cg >> 1)
            b = mid - (co >> 1)
            r, g = b + co, mid + cg
            require(0 <= r <= 255 and 0 <= g <= 255 and 0 <= b <= 255, "TW2 RGB out of range")
            out.extend((r, g, b))
    require(len(out) == w * h * 3, "TW2 pixel count mismatch")
    return bytes(out)


def decode_zxi_fam3_tag2(payload: bytes, w: int, rows: int, ch: int) -> bytes:
    require(ch in (3, 4), "ZXI family 3 tag 2 requires RGB or RGBA")
    n = w * rows
    p_bytes = ceil_div(n, 8)
    expected_dec = 24 * p_bytes + (n if ch == 4 else 0)
    raw = zstd_decompress_exact(payload, expected_dec, require_declared_size=True)
    q = [[0] * n for _ in range(3)]
    for c in range(3):
        for b in range(8):
            bp = raw[(8 * c + b) * p_bytes : (8 * c + b + 1) * p_bytes]
            bit_val = 1 << b
            for i in range(n):
                if bp[i >> 3] & (1 << (i & 7)):
                    q[c][i] |= bit_val
    prev_r = [0] * w
    prev_g = [0] * w
    prev_b = [0] * w
    prev_a = [0] * w
    alpha_off = 24 * p_bytes
    out = bytearray(n * ch)
    for y in range(rows):
        row_base = y * w
        for x in range(w):
            i = row_base + x
            dg = unfold_u32(q[0][i])
            drg = unfold_u32(q[1][i])
            dbg = unfold_u32(q[2][i])
            r = (prev_r[x] + dg + drg) & 0xFF
            g = (prev_g[x] + dg) & 0xFF
            b = (prev_b[x] + dg + dbg) & 0xFF
            prev_r[x], prev_g[x], prev_b[x] = r, g, b
            base = i * ch
            out[base] = r
            out[base + 1] = g
            out[base + 2] = b
            if ch == 4:
                a = (prev_a[x] + raw[alpha_off + i]) & 0xFF
                prev_a[x] = a
                out[base + 3] = a
    return bytes(out)


def decode_zxi_fam2_tag2(payload: bytes, w: int, rows: int, ch: int) -> bytes:
    require(ch in (1, 3, 4), "ZXI family 2 tag 2 requires Gray, RGB, or RGBA")
    n = w * rows
    raw = zstd_decompress_exact(payload, 2 * n * ch)
    comps: list[list[int]] = []
    for c in range(ch):
        c_off = c * 2 * n
        lo_p = raw[c_off : c_off + n]
        hi_p = raw[c_off + n : c_off + 2 * n]
        prev_row = [0] * w
        vals = [0] * n
        for y in range(rows):
            row_base = y * w
            for x in range(w):
                i = row_base + x
                z = lo_p[i] | (hi_p[i] << 8)
                v = (prev_row[x] + unfold_u32(z)) & 0xFFFF
                prev_row[x] = v
                vals[i] = v
        comps.append(vals)
    out = bytearray(2 * n * ch)
    if ch == 1:
        struct.pack_into(f"<{n}H", out, 0, *comps[0])
    else:
        for i in range(n):
            g = comps[0][i]
            r = (comps[1][i] + g) & 0xFFFF
            b = (comps[2][i] + g) & 0xFFFF
            if ch == 3:
                struct.pack_into("<3H", out, i * 6, r, g, b)
            else:
                struct.pack_into("<4H", out, i * 8, r, g, b, comps[3][i])
    return bytes(out)


def decode_zxi_bytes(data: bytes, name: str = "input.zxi") -> tuple[dict, bytes]:
    if data[:4] == b"ZXTI":
        return _decode_zxti(data, name)
    total = len(data)
    require(total >= 32 and data[:8] == b"ZXI27S\r\n", "Invalid or truncated ZXI27S header")
    w, h, s, icc_len, ch, depth, alpha, fam, req = struct.unpack_from("<IIIIBBBBI", data, 8)
    require(1 <= w <= ZXI_MAX_DIM and 1 <= h <= ZXI_MAX_DIM, f"ZXI dimensions out of bounds: {w}x{h}")
    require(1 <= s <= h, f"Invalid ZXI nominal stripe rows {s} for height {h}")
    require(ch in (1, 3, 4), f"Invalid ZXI channel count {ch}")
    require(depth in (8, 10, 16), f"Invalid ZXI bit depth {depth}")
    if ch == 1:
        require(depth == 16 and alpha == 0, "ZXI Gray requires D=16 and alpha=0")
    elif ch == 3:
        require(alpha == 0, "ZXI RGB requires alpha=0")
    else:
        require(alpha in (0, 1, 2), f"Invalid ZXI RGBA alpha mode {alpha}")
    require(req in (0, 1), f"Unsupported ZXI required bits {req}")

    unit = 1 if depth == 8 else 2
    bpp = ch * unit
    require(w * s * bpp <= ZXI_MAX_STRIPE_BYTES, "ZXI stripe exceeds 1 GiB limit")

    disp_bytes = 24 if (req & 1) else 0
    n_stripes = ceil_div(h, s)
    prefix = 32 + icc_len + disp_bytes + 8 * n_stripes
    require(prefix <= total, "Truncated ZXI ICC, display record, or stripe directory")

    display_info = None
    if disp_bytes:
        display_info = validate_display_record(
            data[32 + icc_len : 32 + icc_len + 24], is_gray16=(ch == 1 and depth == 16)
        )

    lengths = struct.unpack_from(f"<{n_stripes}Q", data, 32 + icc_len + disp_bytes)
    pos = prefix
    pixels = bytearray()
    stripe_tags: list[str] = []
    for si, slen in enumerate(lengths):
        require(slen > 0 and slen <= total - pos, f"Invalid ZXI stripe {si} length {slen}")
        stripe = data[pos : pos + slen]
        pos += slen
        rows = min(s, h - si * s)
        if fam == 0:
            require(depth in (8, 10, 16), f"Unsupported ZXI fam=0 depth {depth}")
            if ch == 1:
                require(stripe[0] == 0, "ZXI Gray fam=0 requires tag 0")
            pixels.extend(decode_zxi_high_depth_stripe(stripe, w, rows, ch, depth))
            stripe_tags.append(f"f0:t{stripe[0]}")
        elif fam == 1 or (fam == 3 and stripe[0] == ord("T")):
            require(depth == 8 and ch == 3, "TW2 requires RGB8")
            pixels.extend(decode_zxi_tw2(stripe, w, rows))
            stripe_tags.append(f"f{fam}:TW2")
        elif fam == 2:
            require(depth == 16, "ZXI fam=2 requires D=16")
            tag = stripe[0]
            if tag in (0, 1):
                if ch == 1:
                    require(tag == 0, "ZXI Gray fam=2 only supports tag 0 or 2")
                pixels.extend(decode_zxi_high_depth_stripe(stripe, w, rows, ch, 16))
            elif tag == 2:
                pixels.extend(decode_zxi_fam2_tag2(stripe[1:], w, rows, ch))
            else:
                raise AssertionError(f"Unsupported ZXI fam=2 tag {tag}")
            stripe_tags.append(f"f2:t{tag}")
        elif fam == 3:
            require(depth == 8 and ch in (3, 4), "ZXI fam=3 requires D=8 RGB/RGBA")
            tag = stripe[0]
            if tag == 0:
                expected_lit = 1 + w * rows * ch
                require(len(stripe) == expected_lit, f"ZXI fam=3 tag=0 length {len(stripe)} != {expected_lit}")
                pixels.extend(stripe[1:])
            elif tag == 1:
                pixels.extend(zstd_decompress_exact(stripe[1:], w * rows * ch, require_declared_size=True))
            elif tag == 2:
                pixels.extend(decode_zxi_fam3_tag2(stripe[1:], w, rows, ch))
            elif tag == 4:
                pixels.extend(decode_zxi_high_depth_stripe(stripe[1:], w, rows, ch, 8))
            elif tag == 5:
                pixels.extend(decode_zxi_fam3_tag5(stripe[1:], w, rows, ch))
            else:
                raise AssertionError(f"Unsupported ZXI fam=3 tag {tag}")
            stripe_tags.append(f"f3:t{tag}")
        else:
            raise AssertionError(f"Unsupported ZXI family {fam}")
    require(pos == total, "Trailing bytes after final ZXI stripe")

    out = bytes(pixels)
    require(len(out) == w * h * bpp, "ZXI decoded byte count mismatch")
    info = {
        "file": name,
        "bytes": total,
        "geometry": f"{w}x{h} ch={ch} D={depth} alpha={alpha} fam={fam}",
        "icc_bytes": icc_len,
        "display_record": display_info,
        "stripes": n_stripes,
        "stripe_tags": sorted(set(stripe_tags)),
        "decoded_bytes": len(out),
        "decoded_sha256": hashlib.sha256(out).hexdigest(),
    }
    return info, out


def verify_zxi(
    path: Path, expected_sha256: str | None = None, expected_raw_bytes: int | None = None
) -> dict:
    info, raw = decode_zxi_bytes(path.read_bytes(), path.name)
    if expected_raw_bytes is not None:
        require(len(raw) == expected_raw_bytes, f"ZXI decoded {len(raw)} B != expected {expected_raw_bytes}")
    if expected_sha256 is not None:
        require(info["decoded_sha256"] == expected_sha256, f"ZXI SHA-256 mismatch: {info['decoded_sha256']}")
    info["parity_verified"] = expected_sha256 is not None
    return info


def decode_zxil_tile_modes_8_11(mode: int, payload: bytes, tw: int, th: int, ch: int, sample_type: int) -> bytes:
    """Decode ZXIL v2/v2.2 tile modes 8, 9, 10, 11 per libzxdec/src/tile/tile_decode.cpp
    and SPEC-ZXI-ZXIL_modes_8_11_addendum.md (RFC 8878 Zstd + ZigZag planar prefix sum + optional U8->U16 lift)."""
    narrow = mode >= 10
    gradient = (mode & 1) != 0
    if narrow:
        require(sample_type == 2 and ch in (3, 4), f"ZXIL mode {mode} requires U16 RGB/RGBA")
    else:
        require((sample_type in (1, 2) and ch in (1, 3, 4)) or (sample_type, ch) == (3, 4),
                f"ZXIL mode {mode} invalid sample/channel layout")
    # F16 words use the same modular arithmetic as U16, with no float conversion.
    unit = 1 if sample_type == 1 or narrow else 2
    mask = (1 << (8 * unit)) - 1
    n = tw * th
    raw = zstd_decompress_exact(payload, n * ch * unit, require_declared_size=True)

    planes: list[list[int]] = []
    for c in range(ch):
        p = [0] * n
        prev = [0] * tw
        c_off = c * n * unit
        for y in range(th):
            carry = 0
            row_off = c_off + y * tw
            for x in range(tw):
                if unit == 2:
                    z = raw[row_off + x] | (raw[row_off + n + x] << 8)
                else:
                    z = raw[row_off + x]
                d = unfold_u32(z) & mask
                if gradient:
                    carry = (carry + d) & mask
                    d = carry
                prev[x] = (prev[x] + d) & mask
                p[y * tw + x] = prev[x]
        planes.append(p)

    out_unit = 1 if sample_type == 1 else 2
    out = bytearray(n * ch * out_unit)
    for i in range(n):
        if ch == 1:
            vals = (planes[0][i],)
        else:
            g = planes[1][i]
            r = (planes[0][i] + g) & mask
            b = (planes[2][i] + g) & mask
            vals = (r, g, b) if ch == 3 else (r, g, b, planes[3][i])
        if sample_type == 1:
            out[i * ch : (i + 1) * ch] = bytes(vals)
        elif narrow:
            base = i * ch * 2
            for ci, v in enumerate(vals):
                out[base + 2 * ci] = v
                out[base + 2 * ci + 1] = v
        else:
            struct.pack_into(f"<{ch}H", out, i * ch * 2, *vals)
    return bytes(out)


def verify_zxil_v1_bytes(data: bytes, name: str) -> dict:
    total = len(data)
    require(total >= 64 and data[:4] == b"ZXIL", "Invalid ZXIL v1 header")
    major, minor, hdr_bytes, stride, req, cw, ch_h, depth, layers, preview, name_len = struct.unpack_from(
        "<HHHHIIIIIII", data, 4
    )
    icc_len, dir_off, reserved = struct.unpack_from("<QQQ", data, 40)
    require((major, minor, req, reserved) == (1, 0, 0, 0), f"Unsupported ZXIL v1 header fields {(major, minor, req, reserved)}")
    require(hdr_bytes >= 64 and stride >= 64 and dir_off >= hdr_bytes, "Invalid ZXIL v1 header/stride/dir_off")
    require(1 <= cw <= ZXI_MAX_DIM and 1 <= ch_h <= ZXI_MAX_DIM, "ZXIL v1 canvas out of bounds")
    require(depth in (8, 16) and 1 <= layers <= 65535 and preview in (0, 1), "Invalid ZXIL v1 depth/layer/preview")
    total_entries = layers + preview
    pool_start = dir_off + total_entries * stride
    icc_start = pool_start + name_len
    data_start = icc_start + icc_len
    require(data_start <= total, "Truncated ZXIL v1 directory/name pool/ICC")
    name_pool = data[pool_start:icc_start]

    entries = []
    for i in range(total_entries):
        e = dir_off + i * stride
        lx, ly, lw, lh, sx, sy, sw, sh, noff, nlen, op, bl, vis, chans, r0, r1, r2 = struct.unpack_from(
            "<IIIIIIIIIIHBBBBBB", data, e
        )
        roff, rlen = struct.unpack_from("<QQ", data, e + 48)
        require((r0, r1, r2) == (0, 0, 0), f"ZXIL v1 entry {i} nonzero reserved bytes")
        require(lw > 0 and lh > 0 and lx + lw <= cw and ly + lh <= ch_h, f"ZXIL v1 entry {i} logical rect out of canvas")
        require(bl <= 3 and vis in (0, 1), f"ZXIL v1 entry {i} invalid blend/vis")
        is_preview = i == layers
        if is_preview:
            require(nlen == 0 and noff <= name_len, "ZXIL v1 preview name must be empty")
            require((lx, ly, vis, op, bl) == (0, 0, 1, 65535, 0), "ZXIL v1 preview attributes invalid")
            require((sx, sy, sw, sh) == (lx, ly, lw, lh), "ZXIL v1 preview stored != logical")
            require(chans in (3, 4), "ZXIL v1 preview channels must be 3 or 4")
            lname = "<preview>"
        else:
            require(nlen > 0 and noff + nlen <= name_len, f"ZXIL v1 layer {i} invalid name slice")
            raw_nm = name_pool[noff : noff + nlen]
            require(b"\x00" not in raw_nm, f"ZXIL v1 layer {i} NUL in name")
            lname = raw_nm.decode("utf-8")
            require(chans == 4, f"ZXIL v1 editable layer {i} channels must be 4")
        if sw == 0 or sh == 0:
            require((sx, sy, sw, sh, roff, rlen) == (0, 0, 0, 0, 0, 0) and not is_preview, "Invalid empty ZXIL v1 layer")
        else:
            require(sx >= lx and sy >= ly and sx + sw <= lx + lw and sy + sh <= ly + lh, "Stored rect outside logical")
            require(rlen > 0 and roff + rlen <= total, "ZXIL v1 raster out of file")
        entries.append((is_preview, lname, (lx, ly, lw, lh), (sx, sy, sw, sh), chans, roff, rlen))

    # Data order: preview first, then editable layers 0..layers-1, strictly contiguous with zero gaps/trailing bytes
    order_indices = ([layers] if preview else []) + list(range(layers))
    expected_off = data_start
    unit = 1 if depth == 8 else 2
    editable_concat = bytearray()
    layer_shas: list[str] = []
    preview_sha = None
    decoded_rasters = 0
    for idx in order_indices:
        is_preview, lname, (lx, ly, lw, lh), (sx, sy, sw, sh), chans, roff, rlen = entries[idx]
        bpp = chans * unit
        logical_buf = bytearray(lw * lh * bpp)
        if rlen > 0:
            require(roff == expected_off, f"ZXIL v1 raster {lname} offset {roff} != expected {expected_off}")
            expected_off += rlen
            zinfo, sub_px = decode_zxi_bytes(data[roff : roff + rlen], f"{name}:{lname}")
            require(zinfo["icc_bytes"] == 0, f"ZXIL v1 child raster {lname} must not carry ICC")
            require(len(sub_px) == sw * sh * bpp, f"ZXIL v1 child raster {lname} decoded size mismatch")
            dx = sx - lx
            dy = sy - ly
            for ry in range(sh):
                dst_o = ((dy + ry) * lw + dx) * bpp
                src_o = ry * sw * bpp
                logical_buf[dst_o : dst_o + sw * bpp] = sub_px[src_o : src_o + sw * bpp]
            decoded_rasters += 1
        lsha = hashlib.sha256(logical_buf).hexdigest()
        if is_preview:
            preview_sha = lsha
        else:
            editable_concat.extend(logical_buf)
            layer_shas.append(lsha)
    require(expected_off == total, f"ZXIL v1 data end {expected_off} != EOF {total}")
    return {
        "file": name,
        "version": "1.0",
        "bytes": total,
        "geometry": f"{cw}x{ch_h} D={depth} L={layers} P={preview}",
        "decoded_child_rasters": decoded_rasters,
        "editable_bytes": len(editable_concat),
        "editable_sha256": hashlib.sha256(editable_concat).hexdigest(),
        "preview_sha256": preview_sha,
        "layer_sha256s": layer_shas,
    }


def verify_zxil_v2_bytes(
    data: bytes, name: str, expected_sha256: str | None = None, expected_raw_bytes: int | None = None
) -> dict:
    total = len(data)
    require(total >= 64 and data[:4] == b"ZXIL", "Invalid ZXIL v2 header")
    magic, version, head, flags, cw, ch_h, layers, preview, tile_edge, name_bytes, icc_bytes, base_layer, tile_count, file_bytes = (
        struct.unpack_from("<4s11IQQ", data, 0)
    )
    require(magic == b"ZXIL" and head == 64, "Invalid ZXIL v2 magic/head")
    require(version in (2, 0x20002), f"Unsupported ZXIL v2 version {hex(version)}")
    is_v22 = version == 0x20002
    if is_v22:
        require((flags & 1) != 0 and (flags & ~15) == 0, f"Invalid ZXIL v2.2 flags {flags}")
        require(base_layer < layers, "ZXIL v2.2 base_layer >= layers")
    else:
        require(flags in (0, 8) and base_layer == 0, f"Invalid ZXIL v2.0 flags/base {(flags, base_layer)}")
    require(1 <= cw <= ZXI_MAX_DIM and 1 <= ch_h <= ZXI_MAX_DIM, "ZXIL v2 canvas out of bounds")
    require(1 <= layers <= 65535 and preview in (0, 1), "Invalid ZXIL v2 layers/preview")
    if flags & 2:
        require(preview == 1, "ZXIL v2.2 edit tree requires preview")
    require(tile_edge in (256, 512, 1024), f"Invalid ZXIL v2 tile edge {tile_edge}")
    require(name_bytes <= ZXIL_MAX_POOL_BYTES and icc_bytes <= ZXIL_MAX_POOL_BYTES, "ZXIL v2 pool/ICC too large")
    require(file_bytes == total, f"ZXIL v2 declared file_bytes {file_bytes} != actual {total}")

    total_pages = layers + preview
    at = head + 64 * total_pages
    require(at + name_bytes + icc_bytes <= total, "Truncated ZXIL v2 pages/names/ICC")
    pages = []
    for i in range(total_pages):
        px, py, pw, ph, pch, ptyp, pop, pbl, pvis, pmips, pnoff, pnlen, pfirst, presv = struct.unpack_from(
            "<ii10IQQ", data, head + 64 * i
        )
        require(presv == 0, f"ZXIL v2 page {i} nonzero reserved")
        require(1 <= pw <= 0x7FFFFFFF and 1 <= ph <= 0x7FFFFFFF, f"ZXIL v2 page {i} invalid dims")
        require(pch in (1, 3, 4) and ptyp in (1, 2, 3), f"ZXIL v2 page {i} invalid ch/type")
        if ptyp == 3:
            require(pch == 4, "ZXIL F16 requires RGBA")
        require(pop <= 65535 and pbl <= 3 and pvis in (0, 1) and pmips >= 1, f"ZXIL v2 page {i} invalid attrs")
        pages.append(
            {
                "index": i,
                "is_preview": i == layers,
                "x": px,
                "y": py,
                "w": pw,
                "h": ph,
                "ch": pch,
                "typ": ptyp,
                "opacity": pop,
                "blend": pbl,
                "visible": pvis,
                "mips": pmips,
                "noff": pnoff,
                "nlen": pnlen,
                "first_tile": pfirst,
            }
        )

    name_block = data[at : at + name_bytes]
    at += name_bytes
    at += icc_bytes
    display_info = None
    if flags & 8:
        require(at + 24 <= total, "Truncated ZXIL v2 display record")
        all_gray16 = all(p["ch"] == 1 and p["typ"] == 2 for p in pages)
        display_info = validate_display_record(data[at : at + 24], is_gray16=all_gray16)
        at += 24
    has_crc = (flags & 4) != 0
    trailer = 4 if has_crc else 0
    if has_crc:
        require(at + 4 <= total, "Truncated ZXIL v2 metadata CRC")
        stored_mcrc = struct.unpack_from("<I", data, at)[0]
        require(crc32_ieee(data[:at]) == stored_mcrc, "ZXIL metadata CRC")
        at += 4

    # Validate names (respecting optional edit-tree tail when flags & 2)
    name_pool = name_block
    if is_v22 and (flags & 2):
        require(len(name_block) >= 4, "Truncated ZXIL edit-tree size")
        tree_sz = struct.unpack_from("<I", name_block, len(name_block) - 4)[0]
        require(tree_sz + 4 <= len(name_block), "Invalid ZXIL edit-tree size")
        name_pool = name_block[: len(name_block) - 4 - tree_sz]
    for p in pages:
        require(p["noff"] + p["nlen"] <= len(name_pool), f"ZXIL page {p['index']} name out of pool")
        if not p["is_preview"]:
            require(p["nlen"] > 0, f"ZXIL editable page {p['index']} empty name")
        p["name"] = name_pool[p["noff"] : p["noff"] + p["nlen"]].decode("utf-8")
    if is_v22:
        end = 0
        for offset, length in sorted((p["noff"], p["nlen"]) for p in pages if p["nlen"]):
            require(offset >= end, "ZXIL v2.2 name ranges overlap")
            require(offset == end, "ZXIL v2.2 name pool has unassigned bytes")
            end += length
        require(end == len(name_pool), "ZXIL v2.2 name pool has unassigned bytes")

    # Compute exact level grids and verify global tile index table
    dir_start = at
    data_start = dir_start + 16 * tile_count
    require(data_start <= total, "Truncated ZXIL tile directory")
    running_tile = 0
    tile_meta: list[tuple[int, int, int, int, int, int]] = []  # (page_i, level, tx, ty, tw, th)
    for p in pages:
        require(p["first_tile"] == running_tile, f"ZXIL page {p['index']} first_tile_index mismatch")
        mw, mh = p["w"], p["h"]
        p["levels"] = []
        for lv in range(p["mips"]):
            if lv > 0:
                require(max(mw, mh) > 512, f"ZXIL page {p['index']} mip {lv} continues past <=512")
                mw = ceil_div(mw, 2)
                mh = ceil_div(mh, 2)
            nx = ceil_div(mw, tile_edge)
            ny = ceil_div(mh, tile_edge)
            p["levels"].append((mw, mh, nx, ny, running_tile))
            for ty in range(ny):
                for tx in range(nx):
                    tw = min(tile_edge, mw - tx * tile_edge)
                    th = min(tile_edge, mh - ty * tile_edge)
                    tile_meta.append((p["index"], lv, tx, ty, tw, th))
                    running_tile += 1
    require(running_tile == tile_count, f"ZXIL tile count {running_tile} != header K={tile_count}")

    # Validate directory entries & tile CRCs
    entries = []
    next_off = data_start
    max_end = data_start
    modes_seen: dict[int, int] = {}
    for k in range(tile_count):
        toff, tlen, tmode = struct.unpack_from("<QII", data, dir_start + 16 * k)
        require(tmode in ZXIL_PUBLIC_MODES, f"Non-whitelisted ZXIL tile mode {tmode}")
        if not is_v22:
            require(tmode not in (32, 33, 34, 35, 36, 45), f"ZXIL v2.0 disallows v2.2 mode {tmode}")
        page_i, _, _, _, tw, th = tile_meta[k]
        pg = pages[page_i]
        if pg["ch"] == 1:
            require(tmode in ZXIL_GRAY_MODES, f"Disallowed Gray tile mode {tmode}")
        require(toff >= data_start and tlen > trailer and toff + tlen <= total, f"ZXIL tile {k} out of bounds")
        if tmode != 45:
            raw_bytes = tw * th * pg["ch"] * (1 if pg["typ"] == 1 else 2)
            require(tlen - trailer <= raw_bytes, "ZXIL tile payload exceeds raw tile size")
        elif not pg["is_preview"]:
            require(pg["ch"] == 1 or (pg["ch"], pg["typ"]) == (3, 1),
                    "ZXIL mode 45 editable layer requires Gray U8/U16 or RGB8")
        if has_crc:
            require(toff == next_off, f"ZXIL checksummed tile {k} non-contiguous offset")
            next_off += tlen
        max_end = max(max_end, toff + tlen)
        body = data[toff : toff + tlen - trailer]
        if has_crc:
            stored = struct.unpack_from("<I", data, toff + tlen - 4)[0]
            calc = crc32_ieee(struct.pack("<QII", k, tmode, len(body)) + body)
            require(calc == stored, f"ZXIL tile {k} CRC")
        entries.append((toff, tlen, tmode, body))
        modes_seen[tmode] = modes_seen.get(tmode, 0) + 1
    if has_crc:
        require(next_off == total, "ZXIL checksummed tiles do not end at EOF")
    else:
        require(max_end == total, "ZXIL trailing bytes after final tile")

    # Decode EVERY tile (all editable layers, preview, and all mip levels)
    decoded_tiles: list[bytes | None] = [None] * tile_count

    def decode_single_tile(k: int, depth_hop: int = 0) -> bytes:
        cached = decoded_tiles[k]
        if cached is not None:
            return cached
        page_i, lv, tx, ty, tw, th = tile_meta[k]
        pg = pages[page_i]
        ch, typ = pg["ch"], pg["typ"]
        bpp = ch * (1 if typ == 1 else 2)
        _, _, mode, body = entries[k]
        if mode == 0:
            require(len(body) == tw * th * bpp, f"ZXIL mode 0 tile {k} length mismatch")
            px = body
        elif mode == 1:
            require(len(body) == bpp, f"ZXIL mode 1 tile {k} length mismatch")
            px = body * (tw * th)
        elif mode == 2:
            px = zstd_decompress_exact(body, tw * th * bpp, require_declared_size=True)
        elif mode in (8, 9, 10, 11):
            px = decode_zxil_tile_modes_8_11(mode, body, tw, th, ch, typ)
        elif mode == 45:
            require(depth_hop == 0 and lv == 0 and len(body) == 4, "ZXIL one-hop reference")
            src_idx = struct.unpack("<I", body)[0]
            require(src_idx < tile_count and src_idx != k and entries[src_idx][2] != 45, "ZXIL one-hop reference")
            sp_i, slv, stx, sty, stw, sth = tile_meta[src_idx]
            spg = pages[sp_i]
            require(slv == 0 and stw == tw and sth == th and spg["typ"] == typ, "ZXIL mode 45 geometry/type mismatch")
            src_px = decode_single_tile(src_idx, depth_hop + 1)
            if not pg["is_preview"]:
                require(
                    not spg["is_preview"]
                    and sp_i != page_i
                    and (spg["x"], spg["y"], spg["w"], spg["h"], spg["ch"])
                    == (pg["x"], pg["y"], pg["w"], pg["h"], pg["ch"])
                    and src_idx == spg["first_tile"] + ty * spg["levels"][0][2] + tx,
                    "ZXIL layer copy mismatch",
                )
                px = src_px
            else:
                require(sp_i == base_layer and spg["ch"] >= ch, "ZXIL preview copy base mismatch")
                if spg["ch"] == ch:
                    px = src_px
                else:
                    src_bpp = spg["ch"] * (1 if typ == 1 else 2)
                    out_b = bytearray(tw * th * bpp)
                    for i in range(tw * th):
                        out_b[i * bpp : (i + 1) * bpp] = src_px[i * src_bpp : i * src_bpp + bpp]
                    px = bytes(out_b)
        else:
            raise AssertionError(f"ZXIL tile mode {mode} not implemented in pure-Python verifier")
        decoded_tiles[k] = px
        return px

    for k in range(tile_count):
        decode_single_tile(k)

    # Assemble level-0 editable layers (0 .. layers-1) for expected_manifest.txt parity
    editable_out = bytearray()
    for p in pages[:layers]:
        pw, ph, nx, ny, f_idx = p["levels"][0]
        bpp = p["ch"] * (1 if p["typ"] == 1 else 2)
        layer_buf = bytearray(pw * ph * bpp)
        for ty in range(ny):
            for tx in range(nx):
                tidx = f_idx + ty * nx + tx
                tw = min(tile_edge, pw - tx * tile_edge)
                th = min(tile_edge, ph - ty * tile_edge)
                tpx = decoded_tiles[tidx]
                assert tpx is not None
                for ry in range(th):
                    dst_o = ((ty * tile_edge + ry) * pw + tx * tile_edge) * bpp
                    src_o = ry * tw * bpp
                    layer_buf[dst_o : dst_o + tw * bpp] = tpx[src_o : src_o + tw * bpp]
        editable_out.extend(layer_buf)

    digest = hashlib.sha256(editable_out).hexdigest()
    if expected_raw_bytes is not None:
        require(len(editable_out) == expected_raw_bytes, f"ZXIL decoded {len(editable_out)} B != {expected_raw_bytes}")
    if expected_sha256 is not None:
        require(digest == expected_sha256, f"ZXIL SHA-256 mismatch: {digest} != {expected_sha256}")

    return {
        "file": name,
        "version": "2.2" if is_v22 else "2.0",
        "bytes": total,
        "geometry": f"{cw}x{ch_h} L={layers} P={preview} T={tile_edge}",
        "tiles_decoded": tile_count,
        "tile_modes": modes_seen,
        "display_record": display_info,
        "decoded_bytes": len(editable_out),
        "decoded_sha256": digest,
        "parity_verified": expected_sha256 is not None,
    }


def verify_zxil(
    path: Path, expected_sha256: str | None = None, expected_raw_bytes: int | None = None
) -> dict:
    data = path.read_bytes()
    require(len(data) >= 8 and data[:4] == b"ZXIL", "Invalid ZXIL file")
    major = struct.unpack_from("<H", data, 4)[0]
    if major == 1:
        return verify_zxil_v1_bytes(data, path.name)
    return verify_zxil_v2_bytes(data, path.name, expected_sha256, expected_raw_bytes)


# ---------------------------------------------------------------------------
# 5. SPEC-ZXV1.md — ZXV1INT container + ZIF1/ZIF2/ZIF3 + ZXV1MSTR independent decoder
# ---------------------------------------------------------------------------
ZXV1_TOKEN_RE = re.compile(r"^[A-Za-z0-9_.-]{1,23}$")
ZXV1_LAYOUT_RE = re.compile(r"^[A-Za-z0-9._+()-]{1,23}$")


def read_zxv1_token(buf: bytes, off: int, layout_mode: bool = False) -> str:
    field = buf[off : off + 24]
    nul = field.find(b"\x00")
    require(1 <= nul <= 23, f"Invalid ZXV1 token NUL position at {off}")
    require(field[nul:] == b"\x00" * (24 - nul), f"Nonzero padding in ZXV1 token at {off}")
    tok = field[:nul].decode("ascii")
    pat = ZXV1_LAYOUT_RE if layout_mode else ZXV1_TOKEN_RE
    require(pat.match(tok) is not None, f"Invalid ZXV1 token charset: {tok!r}")
    return tok


def parse_zxv1_pix_fmt(pix: str, w: int, h: int) -> tuple[str, int, list[tuple[int, int]], bool]:
    depth = 8
    base = pix
    for suf, d in (("10le", 10), ("12le", 12), ("16le", 16)):
        if pix.endswith(suf):
            depth = d
            base = pix[: -len(suf)]
            break
    if base == "gbrp":
        return "gbr", depth, [(w, h), (w, h), (w, h)], False
    if base == "gbrap":
        return "gbr", depth, [(w, h), (w, h), (w, h), (w, h)], True
    if base == "yuv444p":
        return "yuv", depth, [(w, h), (w, h), (w, h)], False
    if base == "yuva444p":
        return "yuv", depth, [(w, h), (w, h), (w, h), (w, h)], True
    if base == "yuv422p":
        cw = ceil_div(w, 2)
        return "yuv", depth, [(w, h), (cw, h), (cw, h)], False
    if base == "yuva422p":
        cw = ceil_div(w, 2)
        return "yuv", depth, [(w, h), (cw, h), (cw, h), (w, h)], True
    if base == "yuv420p":
        cw, ch_p = ceil_div(w, 2), ceil_div(h, 2)
        return "yuv", depth, [(w, h), (cw, ch_p), (cw, ch_p)], False
    if base == "yuva420p":
        cw, ch_p = ceil_div(w, 2), ceil_div(h, 2)
        return "yuv", depth, [(w, h), (cw, ch_p), (cw, ch_p), (w, h)], True
    raise AssertionError(f"Unsupported ZXV1 pixel format {pix!r}")


def validate_zxv1_mastering_tail(tail: bytes) -> dict:
    require(len(tail) >= 64, "Truncated ZXV1MSTR tail")
    sig, hdr_len, flags, tracks, reel_len, tc_num, tc_den, tc_start = struct.unpack_from("<8s7I", tail, 0)
    require(sig == b"ZXV1MSTR" and hdr_len == 64, "Invalid ZXV1MSTR header")
    require(flags in (0, 1) and tracks <= 32 and reel_len <= 255, "Invalid ZXV1MSTR flags/tracks/reel_len")
    require(tail[36:64] == b"\x00" * 28, "Nonzero ZXV1MSTR reserved bytes")

    has_tc = tc_num != 0
    if not has_tc:
        require((tc_den, tc_start, flags) == (0, 0, 0), "Absent timecode requires zero den/start/flags")
    else:
        require(tc_den > 0, "Zero timecode denominator")
        g = math.gcd(tc_num, tc_den)
        rn, rd = tc_num // g, tc_den // g
        require(rd == 1 or (rd == 1001 and rn % 1000 == 0), f"Invalid SMPTE rate {tc_num}/{tc_den}")
        fps_nom = rn if rd == 1 else rn // 1000
        require(1 <= fps_nom <= 99, f"SMPTE nominal fps {fps_nom} out of [1,99]")
        if flags == 1:
            require((rn, rd) in ((30000, 1001), (60000, 1001)), "Drop-frame requires 30000/1001 or 60000/1001")
            drop = fps_nom // 15
        else:
            drop = 0
        fpd = 86400 * fps_nom - 1296 * drop
        require(tc_start < fpd, f"SMPTE start frame {tc_start} >= {fpd}")

    require(has_tc or reel_len > 0 or tracks > 0, "Empty ZXV1MSTR tail must carry tc, reel, or PCM tracks")
    reel_start = 64 + 64 * tracks
    pcm_start = reel_start + reel_len
    require(pcm_start <= len(tail), "Truncated ZXV1MSTR track table or reel")
    reel_raw = tail[reel_start:pcm_start]
    reel = reel_raw.decode("utf-8")
    for b in reel_raw:
        require(b >= 0x20 and b != 0x7F, f"Invalid ASCII control/DEL byte {b:#x} in ZXV1MSTR reel")

    expected_off = pcm_start
    track_infos = []
    for i in range(tracks):
        e = 64 + 64 * i
        poff, sframes, tstart, srate, chs, sbits, zero_u = struct.unpack_from("<QQqIIII", tail, e)
        require(zero_u == 0 and sframes > 0 and srate in (48000, 96000) and 1 <= chs <= 64 and sbits in (16, 24),
                f"Invalid ZXV1MSTR track {i} fields")
        require(tstart + sframes <= (1 << 63) - 1, f"ZXV1MSTR track {i} end overflows i64")
        layout = read_zxv1_token(tail, e + 40, layout_mode=True)
        nbytes = sframes * chs * (sbits // 8)
        require(poff == expected_off and poff + nbytes <= len(tail), f"ZXV1MSTR track {i} offset/length mismatch")
        expected_off += nbytes
        track_infos.append({"rate": srate, "ch": chs, "bits": sbits, "frames": sframes, "layout": layout})
    require(expected_off == len(tail), "Trailing bytes in ZXV1MSTR tail")
    return {
        "reel": reel,
        "timecode": f"{tc_num}/{tc_den}@{tc_start}{';DF' if flags else ''}" if has_tc else None,
        "tracks": track_infos,
    }


def decode_zxv1_plane(
    method: int,
    payload: bytes,
    pw: int,
    ph: int,
    depth: int,
    green_vals: list[int] | None,
) -> tuple[bytes, list[int]]:
    unit = 1 if depth == 8 else 2
    mask = (1 << depth) - 1
    n = pw * ph

    if method == 0:
        require(len(payload) == n * unit, f"ZXV1 literal plane len {len(payload)} != {n * unit}")
        if unit == 1:
            vals = list(payload)
            return payload, vals
        vals = list(struct.unpack(f"<{n}H", payload))
        for v in vals:
            require(v <= mask, f"ZXV1 literal sample {v} > {mask}")
        return payload, vals

    if method in (1, 2):
        if method == 2:
            require(green_vals is not None, "ZXV1 method 2 requires decoded G plane")
        strip_rows = max(1, 131072 // pw)
        row_bytes = ceil_div(pw, 8)
        expected_dec = sum(depth * min(strip_rows, ph - y0) * row_bytes for y0 in range(0, ph, strip_rows))
        raw = zstd_decompress_exact(payload, expected_dec)
        vals = [0] * n
        prev_row = [0] * pw
        prev_g = [0] * pw
        rpos = 0
        for y0 in range(0, ph, strip_rows):
            sh = min(strip_rows, ph - y0)
            plane_stride = sh * row_bytes
            strip = raw[rpos : rpos + depth * plane_stride]
            rpos += depth * plane_stride
            for sy in range(sh):
                y = y0 + sy
                y_off = y * pw
                sy_r = sy * row_bytes
                for x in range(pw):
                    z = 0
                    b_idx = sy_r + (x >> 3)
                    bit_mask = 1 << (x & 7)
                    for b in range(depth):
                        if strip[b * plane_stride + b_idx] & bit_mask:
                            z |= 1 << b
                    u = unfold_u32(z)
                    if method == 1:
                        v = (prev_row[x] + u) & mask
                    else:
                        g_cur = green_vals[y_off + x]  # type: ignore[index]
                        v = (prev_row[x] + (g_cur - prev_g[x]) + u) & mask
                        prev_g[x] = g_cur
                    prev_row[x] = v
                    vals[y_off + x] = v
        require(rpos == len(raw), "ZXV1 method 1/2 strip consumption mismatch")
    elif method in (3, 4):
        require(depth == 10 and pw % 32 == 0, "ZXV1 methods 3/4 require D=10 and pw % 32 == 0")
        blocks = (pw // 32) * ph
        # Inflate without prior size because sum(k) is inside decompressed buffer
        try:
            from compression import zstd as std_zstd
            dec = std_zstd.ZstdDecompressor()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 3/4 Zstd trailing bytes")
        except ImportError:
            import zstandard  # type: ignore
            dec = zstandard.ZstdDecompressor().decompressobj()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 3/4 Zstd trailing bytes")
        require(len(raw) >= blocks, "ZXV1 method 3/4 truncated widths")
        widths = list(raw[:blocks])
        require(all(0 <= k <= 10 for k in widths), "ZXV1 method 3/4 invalid width")
        require(len(raw) == blocks + 4 * sum(widths), "ZXV1 method 3/4 payload length mismatch")
        pos = blocks
        res_blocks = [[0] * 32 for _ in range(blocks)]
        for b in range(10):
            bit_val = 1 << b
            for bi, k in enumerate(widths):
                if k > b:
                    word = struct.unpack_from("<I", raw, pos)[0]
                    pos += 4
                    rb = res_blocks[bi]
                    for j in range(32):
                        if word & (1 << j):
                            rb[j] |= bit_val
        vals = [0] * n
        prev_row = [0] * pw
        bpr = pw // 32
        for y in range(ph):
            left = 0
            nw = 0
            for x in range(pw):
                z = res_blocks[y * bpr + (x >> 5)][x & 31]
                north = prev_row[x]
                t = north - nw
                pred = t if (method == 4 or x == 0) else ((3 * t + 2) >> 2)
                v = (left + pred + unfold_u32(z)) & mask
                vals[y * pw + x] = v
                nw = north
                left = v
                prev_row[x] = v
    elif method in (5, 6):
        require(depth > 8, "ZXV1 methods 5/6 require D > 8")
        if method == 6:
            require(green_vals is not None, "ZXV1 method 6 requires decoded G plane")
        try:
            from compression import zstd as std_zstd
            dec = std_zstd.ZstdDecompressor()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 5/6 Zstd trailing bytes")
        except ImportError:
            import zstandard  # type: ignore
            dec = zstandard.ZstdDecompressor().decompressobj()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 5/6 Zstd trailing bytes")
        mask_len = ceil_div(ph, 8)
        require(len(raw) >= mask_len + n, "ZXV1 method 5/6 truncated")
        rmask = raw[:mask_len]
        marked = []
        for y in range(ph):
            if rmask[y >> 3] & (1 << (y & 7)):
                marked.append(y)
        for bit in range(ph, mask_len * 8):
            require((rmask[bit >> 3] & (1 << (bit & 7))) == 0, "ZXV1 method 5/6 unused mask bit nonzero")
        require(len(raw) == mask_len + n + len(marked) * pw, "ZXV1 method 5/6 length mismatch")
        low = raw[mask_len : mask_len + n]
        hi_off = mask_len + n
        hi_map = {y: hi_off + idx * pw for idx, y in enumerate(marked)}
        vals = [0] * n
        prev_row = [0] * pw
        prev_g = [0] * pw
        for y in range(ph):
            ho = hi_map.get(y)
            y_off = y * pw
            for x in range(pw):
                z = low[y_off + x] | ((raw[ho + x] << 8) if ho is not None else 0)
                require(z <= mask, f"ZXV1 method 5/6 residual {z} > {mask}")
                u = unfold_u32(z)
                if method == 5:
                    v = (prev_row[x] + u) & mask
                else:
                    g_cur = green_vals[y_off + x]  # type: ignore[index]
                    v = (prev_row[x] + (g_cur - prev_g[x]) + u) & mask
                    prev_g[x] = g_cur
                prev_row[x] = v
                vals[y_off + x] = v
    elif method == 7:
        require(depth > 8, "ZXV1 graphics method 7 requires D > 8")
        raw = zstd_decompress_exact(payload, 2 * (pw + ph - 1))
        deltas = struct.unpack(f"<{pw + ph - 1}H", raw)
        require(all(v <= mask for v in deltas), "ZXV1 method 7 delta > M")
        tmpl = [0] * pw
        acc = 0
        for x in range(pw):
            acc = (acc + deltas[x]) & mask
            tmpl[x] = acc
        offs = [0] * ph
        acc = 0
        for y in range(1, ph):
            acc = (acc + deltas[pw + y - 1]) & mask
            offs[y] = acc
        vals = [(tmpl[x] + offs[y]) & mask for y in range(ph) for x in range(pw)]
    elif method == 8:
        require(depth > 8 and pw % 64 == 0, "ZXV1 graphics method 8 requires D > 8 and pw % 64 == 0")
        try:
            from compression import zstd as std_zstd
            dec = std_zstd.ZstdDecompressor()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 8 Zstd trailing bytes")
        except ImportError:
            import zstandard  # type: ignore
            dec = zstandard.ZstdDecompressor().decompressobj()
            raw = dec.decompress(payload)
            require(dec.eof and not dec.unused_data, "ZXV1 method 8 Zstd trailing bytes")
        nblk = (pw // 64) * ph
        require(len(raw) >= nblk, "ZXV1 method 8 truncated tags")
        tags = raw[:nblk]
        p = nblk
        vals = [0] * n
        bpr = pw // 64
        for y in range(ph):
            for bx in range(bpr):
                t = tags[y * bpr + bx]
                dst = y * pw + bx * 64
                above = vals[(y - 1) * pw + bx * 64 : (y - 1) * pw + (bx + 1) * 64] if y > 0 else [0] * 64
                if t == 0:
                    blk = [0] * 64
                elif t == 1:
                    blk = [mask] * 64
                elif t == 2:
                    require(p + 2 <= len(raw), "ZXV1 method 8 tag 2 truncated")
                    cv = struct.unpack_from("<H", raw, p)[0]
                    p += 2
                    require(cv <= mask, "ZXV1 method 8 constant > M")
                    blk = [cv] * 64
                elif t == 3:
                    blk = above
                elif t == 4:
                    require(p + 64 <= len(raw), "ZXV1 method 8 tag 4 truncated")
                    blk = [(above[j] + unfold_u32(raw[p + j])) & mask for j in range(64)]
                    p += 64
                elif t == 5:
                    require(p + 128 <= len(raw), "ZXV1 method 8 tag 5 truncated")
                    blk = []
                    for j in range(64):
                        z = raw[p + j] | (raw[p + 64 + j] << 8)
                        require(z <= mask, "ZXV1 method 8 residual > M")
                        blk.append((above[j] + unfold_u32(z)) & mask)
                    p += 128
                else:
                    raise AssertionError(f"Invalid ZXV1 method 8 tag {t}")
                vals[dst : dst + 64] = blk
        require(p == len(raw), "ZXV1 method 8 trailing bytes")
    else:
        raise AssertionError(f"ZXV1 plane method {method} not implemented in pure-Python verifier")

    if unit == 1:
        out_b = bytes(vals)
    else:
        out_b = struct.pack(f"<{n}H", *vals)
    return out_b, vals


def decode_zxv1_bytes(
    data: bytes, name: str = "input.zxv1", expected_sha256: str | None = None, expected_raw_bytes: int | None = None
) -> tuple[dict, bytes]:
    total = len(data)
    require(total >= 256 and data[:8] == b"ZXV1INT\x00", "Invalid or truncated ZXV1INT header")
    hdr_sz, idx_sz, w, h, tb_n, tb_d = struct.unpack_from("<6I", data, 8)
    n_frames, fbytes, pkt0 = struct.unpack_from("<3Q", data, 32)
    require(hdr_sz == 256 and idx_sz == 32, f"Invalid ZXV1 hdr/idx size {(hdr_sz, idx_sz)}")
    require(1 <= w <= 16384 and 1 <= h <= 16384, f"ZXV1 dims out of bounds {w}x{h}")
    require(tb_n > 0 and tb_d > 0 and n_frames > 0, "Invalid ZXV1 timebase or frame count")
    require(fbytes <= (1 << 30), "ZXV1 decoded frame exceeds 1 GiB")
    require(pkt0 == 256 + 32 * n_frames and pkt0 <= total, "Invalid ZXV1 first packet offset")

    pix_fmt = read_zxv1_token(data, 56)
    color_range = read_zxv1_token(data, 80)
    primaries = read_zxv1_token(data, 104)
    transfer = read_zxv1_token(data, 128)
    matrix = read_zxv1_token(data, 152)
    chroma_loc = read_zxv1_token(data, 176)
    alpha_mode = read_zxv1_token(data, 200)

    family, depth, plane_dims, has_alpha = parse_zxv1_pix_fmt(pix_fmt, w, h)
    if has_alpha:
        require(alpha_mode in ("straight", "premultiplied", "unknown"), f"Invalid ZXV1 alpha mode {alpha_mode}")
    else:
        require(alpha_mode in ("none", "unknown"), f"Invalid ZXV1 non-alpha mode {alpha_mode}")
    unit = 1 if depth == 8 else 2
    calc_fbytes = sum(pw * ph * unit for pw, ph in plane_dims)
    require(fbytes == calc_fbytes, f"ZXV1 frame_bytes {fbytes} != computed {calc_fbytes}")

    mdesc = data[224:256]
    mastering = None
    if mdesc == b"\x00" * 32:
        tail_off = total
    else:
        msig, moff, mlen, mpad = struct.unpack("<8sQQQ", mdesc)
        require(msig == b"ZXV1MX1\x00" and mpad == 0 and mlen > 0 and moff + mlen == total, "Invalid ZXV1 mastering desc")
        mastering = validate_zxv1_mastering_tail(data[moff : moff + mlen])
        tail_off = moff

    expected_off = pkt0
    all_frames = bytearray()
    methods_seen: dict[int, int] = {}
    pts_list: list[tuple[int, int]] = []
    for fi in range(n_frames):
        poff, plen, pts, dur = struct.unpack_from("<QQqq", data, 256 + 32 * fi)
        require(poff == expected_off and 1 <= plen <= fbytes + 65536 and poff + plen <= tail_off,
                f"Invalid ZXV1 frame {fi} extent")
        require(dur >= 0, f"Negative ZXV1 frame {fi} duration {dur}")
        expected_off += plen
        pts_list.append((pts, dur))

        pkt = data[poff : poff + plen]
        require(len(pkt) >= 8, f"Truncated ZXV1 frame {fi} packet header")
        psig, pcnt, pdepth, pvar, pzero = struct.unpack_from("<4sBBBB", pkt, 0)
        require(psig in (b"ZIF1", b"ZIF2", b"ZIF3") and pzero == 0, f"Invalid ZXV1 frame {fi} packet magic/pad")
        require(pcnt == len(plane_dims) and pdepth == depth, f"ZXV1 frame {fi} plane count/depth mismatch")
        if psig in (b"ZIF1", b"ZIF2"):
            require(pvar == 0, f"ZXV1 {psig!r} requires variant=0")
        else:
            require(pvar in (0, 1), f"Invalid ZIF3 variant {pvar}")
        dir_end = 8 + 5 * pcnt
        require(dir_end <= plen, f"Truncated ZXV1 frame {fi} plane directory")
        p_entries = [struct.unpack_from("<BI", pkt, 8 + 5 * j) for j in range(pcnt)]
        cpos = dir_end
        green_vals: list[int] | None = None
        for j, (meth, clen) in enumerate(p_entries):
            if psig == b"ZIF1":
                require(meth in (0, 1, 2), f"ZIF1 disallowed method {meth}")
            elif psig == b"ZIF2":
                require(meth in (0, 1, 2, 3, 4, 5, 6), f"ZIF2 disallowed method {meth}")
            elif pvar == 1:
                require(meth in (0, 1, 2, 3, 4, 5, 6, 7, 8), f"ZIF3 graphics disallowed method {meth}")
            else:
                require(meth in (7, 8, 9), f"ZIF3 HLG disallowed method {meth}")
            if meth in (2, 6):
                require(family == "gbr" and j in (1, 2), f"ZXV1 method {meth} only legal for B/R of GBR")
            require(clen > 0 and cpos + clen <= plen, f"ZXV1 frame {fi} plane {j} length out of bounds")
            pw, ph = plane_dims[j]
            pb, pvals = decode_zxv1_plane(meth, pkt[cpos : cpos + clen], pw, ph, depth, green_vals)
            cpos += clen
            if j == 0:
                green_vals = pvals
            all_frames.extend(pb)
            methods_seen[meth] = methods_seen.get(meth, 0) + 1
        require(cpos == plen, f"Trailing bytes in ZXV1 frame {fi} packet")

    require(expected_off == tail_off, f"ZXV1 packets end at {expected_off} != {tail_off}")
    out = bytes(all_frames)
    digest = hashlib.sha256(out).hexdigest()
    if expected_raw_bytes is not None:
        require(len(out) == expected_raw_bytes, f"ZXV1 decoded {len(out)} B != expected {expected_raw_bytes}")
    if expected_sha256 is not None:
        require(digest == expected_sha256, f"ZXV1 SHA-256 mismatch: {digest} != {expected_sha256}")
    return {
        "file": name,
        "bytes": total,
        "geometry": f"{w}x{h} {pix_fmt} alpha={alpha_mode} N={n_frames} tb={tb_n}/{tb_d}",
        "color": f"{color_range}/{primaries}/{transfer}/{matrix}/{chroma_loc}",
        "pts_dur": pts_list,
        "methods": methods_seen,
        "mastering": mastering,
        "decoded_bytes": len(out),
        "decoded_sha256": digest,
        "parity_verified": expected_sha256 is not None,
    }, out


def verify_zxv1(
    path: Path, expected_sha256: str | None = None, expected_raw_bytes: int | None = None
) -> dict:
    info, _ = decode_zxv1_bytes(path.read_bytes(), path.name, expected_sha256, expected_raw_bytes)
    return info


def zxil_tile_fixture(width: int, height: int, channels: int, sample_type: int, mode: int,
                      payload: bytes, *, layer_copy: bool = False) -> bytes:
    """Build a tiny test container without checksums and with one tile per named layer."""
    layers = 2 if layer_copy else 1
    names = b"AB"[:layers]
    data_at = 64 + layers * 64 + len(names) + layers * 16
    total = data_at + len(payload) + (4 if layer_copy else 0)
    version, flags = (0x20002, 1) if layer_copy else (2, 0)
    head = struct.pack("<4s11IQQ", b"ZXIL", version, 64, flags, width, height, layers, 0,
                       256, len(names), 0, 0, layers, total)
    pages = b"".join(
        struct.pack("<ii10IQQ", 0, 0, width, height, channels, sample_type, 65535, 0, 1, 1, i, 1, i, 0)
        for i in range(layers)
    )
    entry = struct.pack("<QII", data_at, len(payload), mode)
    if layer_copy:
        return head + pages + names + entry + struct.pack("<QII", data_at + len(payload), 4, 45) + payload + bytes(4)
    return head + pages + names + entry + payload


def verify_zxil_f16() -> list[int]:
    # Both frames encode a 4x4 repeat of this 2x2 pattern, including signed zero,
    # subnormal values, infinities, NaN payloads and hidden RGB under zero alpha.
    top = struct.pack("<8H", 0x7e01, 0x8000, 0x7c00, 0, 0x3c00, 1, 0xfc00, 0xffff) * 2
    bottom = struct.pack("<8H", 0x8000, 0x4000, 0x7e2a, 0x8000, 0x0400, 0x7c00, 0, 0x3c00) * 2
    pixels = (top + bottom) * 2
    cases = (
        (8, "28b52ffd2080a50200c2440f17c0251db48aaaaa62bf77ad216cc5c2030084b0405bca14c149f2552c060632c870"
            "71a9a9a9d72f5d3a7488e7cbd2f7ed768070c4116673b56a36bb6e0800b92dab868f20486e0bb0042cadd8a4cd3501"),
        (9, "28b52ffd2080fd020032851118d0153a5b2e00181d0859c84f29b570e6039c34a3b6943205b66ffbb6dfb6295359"
            "b59462680b30c7048e3902442420e2e0ffadac65f54cf93146811072272ec589840e28030900ab1847b864477c25f866041"
            "06925a41df1052509"),
    )
    digest = hashlib.sha256(pixels).hexdigest()
    for mode, frame_hex in cases:
        wire = zxil_tile_fixture(4, 4, 4, 3, mode, bytes.fromhex(frame_hex))
        verify_zxil_v2_bytes(wire, f"rgba-f16-mode-{mode}.zxil", digest, len(pixels))
        print(f"  PASS ZXIL RGBA F16 mode {mode}, exact sample bits, SHA-256={digest}")
    return [mode for mode, _ in cases]


def verify_vectors_and_negatives(fdir: Path, vdir: Path | None) -> dict:
    """Verify bundled samples/vectors/* conformance files AND negative rejection across all 6 formats."""
    expected_vectors = ("minimum.zxi", "minimum16.zxi", "minimum.zxv1", "layer-study.zxil")
    vectors = []
    missing = []
    if vdir is not None:
        missing = [name for name in expected_vectors if not (vdir / name).is_file()]
        # 1. minimum.zxi (RGB8 1x1 (18, 52, 86))
        p_min = vdir / "minimum.zxi"
        if p_min.is_file():
            info, raw = decode_zxi_bytes(p_min.read_bytes(), p_min.name)
            require(raw == bytes((18, 52, 86)), "minimum.zxi pixel mismatch")
            vectors.append({"file": p_min.name, "sha256": info["decoded_sha256"], "ok": True})
            print(f"  PASS vector minimum.zxi RGB8=(18,52,86) SHA-256={info['decoded_sha256']}")

        # 2. minimum16.zxi (RGBA16 1x1 (1, 256, 65535, 0) preserving hidden RGB behind alpha=0)
        p_min16 = vdir / "minimum16.zxi"
        if p_min16.is_file():
            info, raw = decode_zxi_bytes(p_min16.read_bytes(), p_min16.name)
            require(struct.unpack("<4H", raw) == (1, 256, 65535, 0), "minimum16.zxi hidden RGB mismatch")
            vectors.append({"file": p_min16.name, "sha256": info["decoded_sha256"], "ok": True})
            print(f"  PASS vector minimum16.zxi RGBA16=(1,256,65535,0) SHA-256={info['decoded_sha256']}")

        # 3. minimum.zxv1 (1x1 gbrap12le straight alpha, pts=-1001, dur=1001, hidden RGB behind alpha=0)
        p_v1 = vdir / "minimum.zxv1"
        if p_v1.is_file():
            info, raw = decode_zxv1_bytes(p_v1.read_bytes(), p_v1.name)
            require(info["pts_dur"] == [(-1001, 1001)], "minimum.zxv1 pts/dur mismatch")
            require(struct.unpack("<4H", raw) == (1, 4095, 1024, 0), "minimum.zxv1 hidden RGB mismatch")
            vectors.append({"file": p_v1.name, "sha256": info["decoded_sha256"], "ok": True})
            print(f"  PASS vector minimum.zxv1 gbrap12le=(1,4095,1024,0) SHA-256={info['decoded_sha256']}")

        # 4. layer-study.zxil (ZXIL v1.0 640x400 4-layer + preview full pixel decode)
        p_ls = vdir / "layer-study.zxil"
        if p_ls.is_file():
            info = verify_zxil(p_ls)
            require(info["decoded_child_rasters"] == 5, "layer-study.zxil expected 5 child rasters")
            expected_layer_shas = [
                "35e8d0150b2de0feeaa672b68b28ad028778e28aa89b4d26c218ff568123d70d",
                "541b9ceb8f603ceba0b7e2149bec76fd69a313b02e09f3d4d567c03a8de17f83",
                "01b6cfcfc2fb25af2f533273a3c3651a05fd28926a18539789ef3175800529a4",
                "95c3394cbb549930a3925c87cc864434b0d87beb6214298a5504c4d3904c5c29",
            ]
            require(info["layer_sha256s"] == expected_layer_shas, "layer-study.zxil editable layer pixel SHA-256 mismatch")
            require(info["preview_sha256"] == "81f7cc655288e795db4b784d6992bdb77c831e50ce1e3c294d1f33400941f334",
                    "layer-study.zxil preview pixel SHA-256 mismatch")
            require(info["editable_sha256"] == "6f1e6c4a068c25efaddc8bcdd193374055e3665c51bfa2b65a998e4207986638",
                    "layer-study.zxil combined editable pixel SHA-256 mismatch")
            vectors.append({"file": p_ls.name, "sha256": info["editable_sha256"],
                            "layer_sha256s": info["layer_sha256s"], "preview_sha256": info["preview_sha256"],
                            "ok": True})
            print(
                f"  PASS vector layer-study.zxil v1.0 {info['geometry']} "
                f"rasters={info['decoded_child_rasters']} editable_SHA-256={info['editable_sha256']}"
            )

    # Negative rejection suite across all 6 formats (truncation, trailing bytes, CRC/payload corruption)
    neg_count = 0
    reject_types: list[type[BaseException]] = [AssertionError, ValueError, RuntimeError, struct.error]
    try:
        from compression import zstd as _std_zstd
        reject_types.append(_std_zstd.ZstdError)
    except ImportError:
        pass
    try:
        import zstandard as _zstd_pkg  # type: ignore
        reject_types.append(_zstd_pkg.ZstdError)
    except ImportError:
        pass
    reject_tuple = tuple(reject_types)

    def must_reject(fn, label: str) -> None:
        nonlocal neg_count
        try:
            fn()
        except reject_tuple:
            neg_count += 1
            return
        raise AssertionError(f"Negative case NOT rejected: {label}")

    zxi_b = (fdir / "sample.zxi").read_bytes()
    must_reject(lambda: decode_zxi_bytes(zxi_b[:20]), "zxi_truncated_header")
    must_reject(lambda: decode_zxi_bytes(zxi_b[:-1]), "zxi_truncated_stripe")
    must_reject(lambda: decode_zxi_bytes(zxi_b + b"\x00"), "zxi_trailing_byte")
    must_reject(lambda: decode_zxi_bytes(zxi_b[:28] + struct.pack("<I", 2) + zxi_b[32:]), "zxi_bad_req_bits")
    must_reject(lambda: decode_zxi_bytes(zxi_b[:8] + struct.pack("<I", 300_001) + zxi_b[12:]), "zxi_width_over_300k")

    zxil_b = (fdir / "sample.zxil").read_bytes()
    must_reject(lambda: verify_zxil_v2_bytes(zxil_b[:-1], "bad.zxil"), "zxil_truncated")
    must_reject(lambda: verify_zxil_v2_bytes(zxil_b + b"\x00", "bad.zxil"), "zxil_trailing_byte")
    corrupt_zxil = bytearray(zxil_b)
    corrupt_zxil[700] ^= 0xFF
    must_reject(lambda: verify_zxil_v2_bytes(bytes(corrupt_zxil), "bad.zxil"), "zxil_corrupt_tile_zstd")

    # Legal Zstd frame with a 32-byte RLE block and an omitted content size.
    no_size = zxil_tile_fixture(8, 4, 1, 1, 2, bytes.fromhex("28b52ffd000003010037"))
    oversized = zxil_tile_fixture(1, 1, 3, 1, 2, bytes.fromhex("28b52ffd2003190000345678"))
    overlap_names = bytearray(ZXIL_V22_CASES[0][3])
    struct.pack_into("<I", overlap_names, 64 + 64 + 40, 1)
    zxil_rejections = (
        ("zxil_zstd_missing_size", no_size, "ZXIL Zstd frame must declare the exact decoded length"),
        ("zxil_zstd_payload_above_raw", oversized, "ZXIL tile payload exceeds raw tile size"),
        ("zxil_overlapping_names", bytes(overlap_names), "ZXIL v2.2 name ranges overlap"),
        ("zxil_rgba8_layer_copy", zxil_tile_fixture(2, 2, 4, 1, 1, bytes(4), layer_copy=True),
         "ZXIL mode 45 editable layer requires Gray U8/U16 or RGB8"),
        ("zxil_rgb16_layer_copy", zxil_tile_fixture(2, 2, 3, 2, 1, bytes(6), layer_copy=True),
         "ZXIL mode 45 editable layer requires Gray U8/U16 or RGB8"),
    )
    for label, wire, reason in zxil_rejections:
        expect_rejection(lambda: verify_zxil_v2_bytes(wire, label), reason)
        neg_count += 1
        print(f"  PASS rejection {label}")

    zxf_b = (fdir / "sample.zxf").read_bytes()
    must_reject(lambda: verify_zxf_bytes(zxf_b[:-1], "bad.zxf"), "zxf_truncated")
    must_reject(lambda: verify_zxf_bytes(zxf_b + b"\x00", "bad.zxf"), "zxf_trailing_byte")

    zxv1_b = (fdir / "sample.zxv1").read_bytes()
    must_reject(lambda: decode_zxv1_bytes(zxv1_b[:-1], "bad.zxv1"), "zxv1_truncated_tail")
    must_reject(lambda: decode_zxv1_bytes(zxv1_b + b"\x00", "bad.zxv1"), "zxv1_trailing_byte")
    corrupt_v1 = bytearray(zxv1_b)
    corrupt_v1[400] ^= 0xFF
    must_reject(lambda: decode_zxv1_bytes(bytes(corrupt_v1), "bad.zxv1"), "zxv1_corrupt_plane_zstd")
    bad_tail = bytearray(zxv1_b)
    bad_tail[13568 + 12] = 1  # DF invalid at 24/1
    must_reject(lambda: decode_zxv1_bytes(bytes(bad_tail), "bad.zxv1"), "zxv1_bad_df_24fps")

    zxraw_b = (fdir / "sample.zxraw").read_bytes()
    must_reject(lambda: verify_zxraw_bytes(zxraw_b[:-1], "bad.zxraw"), "zxraw_truncated")
    must_reject(lambda: verify_zxraw_bytes(zxraw_b[:4] + struct.pack("<H", 99) + zxraw_b[6:], "bad.zxraw"), "zxraw_bad_version")

    z3_b = (fdir / "sample.zxv3d").read_bytes()
    bad_z3 = bytearray(z3_b)
    bad_z3[-1] ^= 0x01
    must_reject(lambda: verify_z3_bytes(bytes(bad_z3), "bad.z3", None, None), "z3_slice_crc_corrupt")
    must_reject(lambda: verify_z3_bytes(z3_b + b"\x00", "bad.z3", None, None), "z3_trailing_byte")

    print(f"  PASS negative corruption/truncation/bounds rejection across all 6 formats ({neg_count}/{neg_count} rejected)")
    status = "SKIPPED" if vdir is None else "MISSING" if missing else "PASS"
    return {"vectors": vectors, "vectors_status": status, "vectors_expected": len(expected_vectors),
            "vectors_missing": missing, "negative_checks_passed": neg_count}


def load_manifest(fixtures_dir: Path) -> dict[str, tuple[str, int]]:
    mpath = fixtures_dir / "expected_manifest.txt"
    require(mpath.is_file(), f"Missing required reference manifest: {mpath}")
    out: dict[str, tuple[str, int]] = {}
    for line in mpath.read_text(encoding="utf-8").splitlines():
        parts = line.strip().split()
        if len(parts) == 3:
            out[parts[0]] = (parts[1], int(parts[2]))
    for req_name in (
        "sample.zxi",
        "sample.zxil",
        "sample.zxf",
        "sample.zxv1",
        "sample.zxraw",
        "sample.zxv3d",
        "sample_b48root.zxv3d",
    ):
        require(req_name in out, f"Manifest {mpath} missing required fixture entry: {req_name}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Independent Python codec implementation for six public ZX-Codec formats. "
        "Uses standard Zstd decompression and imports neither libzxdec nor zx_codec."
    )
    ap.add_argument("--fixtures", type=Path, required=True, help="Path to libzxdec/tests/fixtures directory")
    vectors_arg = ap.add_mutually_exclusive_group()
    vectors_arg.add_argument(
        "--vectors",
        type=Path,
        default=None,
        help="Path to samples/vectors directory (default: relative to --fixtures)",
    )
    vectors_arg.add_argument("--skip-vectors", action="store_true", help="Explicitly skip conformance vectors")
    ap.add_argument("--extra-zxf", type=Path, default=None, help="Optional extra .zxf file to verify structure")
    ap.add_argument("--json-out", type=Path, default=None, help="Optional JSON verification receipt output path")
    args = ap.parse_args()

    fdir = args.fixtures.resolve()
    vdir = None if args.skip_vectors else (args.vectors or fdir.parent.parent.parent / "samples" / "vectors").resolve()
    manifest = load_manifest(fdir)
    summary: dict[str, object] = {"formats_verified": 0, "fixtures": {}, "vectors_and_negatives": {}}

    print("=== [1/6] SPEC-ZXI-ZXIL.md — ZXI27S Verification (Independent Python Pixel Decode + Standard Zstd + SHA-256) ===")
    zxi_sha, zxi_bytes = manifest["sample.zxi"]
    zxi_res = verify_zxi(fdir / "sample.zxi", expected_sha256=zxi_sha, expected_raw_bytes=zxi_bytes)
    require(zxi_res.get("parity_verified") is True, "ZXI SHA-256 parity not verified")
    summary["fixtures"]["sample.zxi"] = zxi_res  # type: ignore[index]
    print(f"  PASS {zxi_res}")

    print("=== [2/6] SPEC-ZXI-ZXIL.md — ZXIL v2.0 & v2.2 Verification (All 17 Tiles + Modes 8/9 + Two-Layer Copy & CRCs) ===")
    zxil_sha, zxil_bytes = manifest["sample.zxil"]
    zxil_res = verify_zxil(fdir / "sample.zxil", expected_sha256=zxil_sha, expected_raw_bytes=zxil_bytes)
    require(zxil_res.get("parity_verified") is True, "ZXIL SHA-256 parity not verified")
    summary["fixtures"]["sample.zxil"] = zxil_res  # type: ignore[index]
    print(f"  PASS {zxil_res}")
    verify_zxil_v22()
    summary["zxil_f16_modes_verified"] = verify_zxil_f16()

    print("=== [3/6] SPEC-ZXF-HDR.md — ZXF2 Verification (Independent Python Pixel Decode + Standard Zstd + SHA-256) ===")
    zxf_sha, zxf_bytes = manifest["sample.zxf"]
    zxf_res = verify_zxf(fdir / "sample.zxf", expected_sha256=zxf_sha, expected_raw_bytes=zxf_bytes, decode_pixels=True)
    require(zxf_res.get("parity_verified") is True, "ZXF SHA-256 parity not verified")
    summary["fixtures"]["sample.zxf"] = zxf_res  # type: ignore[index]
    print(f"  PASS {zxf_res}")
    if args.extra_zxf is not None:
        extra_path = args.extra_zxf.resolve()
        require(extra_path.is_file(), f"Requested --extra-zxf file not found or unreadable: {args.extra_zxf}")
        extra_res = verify_zxf(extra_path, decode_pixels=False)
        extra_res["structure_only"] = True
        extra_res["note"] = (
            "Container/header and packet-kind whitelist structure check only; "
            "does not substitute for offline ZX-Codec-Exporter full-channel recovery."
        )
        summary["extra_zxf"] = extra_res
        print(f"  PASS (extra, structure-only container/header/packet-whitelist) {extra_res}")

    print("=== [4/6] SPEC-ZXV1.md — ZXV1INT Verification (All Frames + ZXV1MSTR Tail + Standard Zstd + SHA-256) ===")
    zxv1_sha, zxv1_bytes = manifest["sample.zxv1"]
    zxv1_res = verify_zxv1(fdir / "sample.zxv1", expected_sha256=zxv1_sha, expected_raw_bytes=zxv1_bytes)
    require(zxv1_res.get("parity_verified") is True, "ZXV1 SHA-256 parity not verified")
    summary["fixtures"]["sample.zxv1"] = zxv1_res  # type: ignore[index]
    print(f"  PASS {zxv1_res}")

    print("=== [5/6] SPEC-ZXRAW.md — ZXRW Verification (Full Independent Pure-Python Pixel Decode + SHA-256) ===")
    raw_sha, raw_bytes = manifest["sample.zxraw"]
    raw_res = verify_zxraw(fdir / "sample.zxraw", expected_sha256=raw_sha, expected_raw_bytes=raw_bytes, decode_pixels=True)
    require(raw_res.get("parity_verified") is True, "ZXRAW SHA-256 parity not verified")
    summary["fixtures"]["sample.zxraw"] = raw_res  # type: ignore[index]
    print(f"  PASS {raw_res}")

    print("=== [6/6] SPEC-ZXV3D-Z3.md — ZXV3D/Z3 Verification (Header + 3-Tier CRC-32 + Full Independent Decode + SHA-256) ===")
    for name in ("sample.zxv3d", "sample_b48root.zxv3d"):
        exp_sha, exp_bytes = manifest[name]
        z3_res = verify_z3(fdir / name, expected_sha256=exp_sha, expected_raw_bytes=exp_bytes)
        require(z3_res.get("parity_verified") is True, f"ZXV3D {name} SHA-256 parity not verified")
        summary["fixtures"][name] = z3_res  # type: ignore[index]
        print(f"  PASS {z3_res}")
    verify_signed_z3()
    verify_z3_limits()

    print("=== [Conformance Vectors & Negative Rejection Across All 6 Formats] ===")
    vector_results = verify_vectors_and_negatives(fdir, vdir)
    summary["vectors_and_negatives"] = vector_results
    summary["formats_verified"] = 6
    summary["fixtures_verified"] = len(summary["fixtures"])  # type: ignore[arg-type]

    if args.json_out is not None:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(f"Wrote verification summary -> {args.json_out}")

    print("PASS 6/6 formats, 7/7 manifest fixtures and negative rejection suite.")
    status = vector_results["vectors_status"]
    count = len(vector_results["vectors"])
    print(f"{status} conformance vectors ({count}/{vector_results['vectors_expected']} verified)")
    if status == "MISSING":
        print("Missing vectors: " + ", ".join(vector_results["vectors_missing"]), file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
