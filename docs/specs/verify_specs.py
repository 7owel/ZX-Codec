#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent Python bit-level specification verifier & reference decoder for:
  - SPEC-ZXF-HDR.md  (ZXF2 multi-channel HDR — independent pixel decode via standard Zstd + SHA-256)
  - SPEC-ZXRAW.md    (ZXRW v1/v2/v3 camera RAW — pure-Python independent pixel decode + SHA-256)
  - SPEC-ZXI-ZXIL.md (ZXIL v2.2 two-page constant and copy vectors, display metadata and CRC-32)
  - SPEC-ZXV3D-Z3.md (ZXD3 / ZXV3D .z3 volumetric 16-bit CT — pure-Python independent voxel decode + SHA-256)

Uses Python standard library only (reusing standard RFC 8878 Zstandard decompression via
Python 3.14+ stdlib compression.zstd for ZXF2, with fallback to zstandard / ctypes libzstd)
and ZERO libzxdec calls to prove every documented header field, offset, directory bound,
prediction formula, entropy decoder, and CRC-32 reproduces the exact pixel/voxel SHA-256
in libzxdec/tests/fixtures/expected_manifest.txt.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import hashlib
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


def zstd_decompress_exact(frame: bytes, expected_size: int) -> bytes:
    """Decompress a dictionary-free RFC 8878 Zstandard frame using stdlib compression.zstd (Python 3.14+)
    or fallback to zstandard / ctypes libzstd. Fails explicitly if no Zstd backend is available."""
    try:
        from compression import zstd as std_zstd  # Python 3.14+ PEP 784 stdlib

        out = std_zstd.decompress(frame)
        require(len(out) == expected_size, f"Zstd decoded {len(out)} B != expected {expected_size} B")
        return out
    except ImportError:
        pass
    try:
        import zstandard  # type: ignore

        out = zstandard.ZstdDecompressor().decompress(frame, max_output_size=expected_size)
        require(len(out) == expected_size, f"Zstd decoded {len(out)} B != expected {expected_size} B")
        return out
    except ImportError:
        pass
    lib_name = ctypes.util.find_library("zstd")
    if lib_name:
        lib = ctypes.CDLL(lib_name)
        lib.ZSTD_decompress.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t]
        lib.ZSTD_decompress.restype = ctypes.c_size_t
        lib.ZSTD_isError.argtypes = [ctypes.c_size_t]
        lib.ZSTD_isError.restype = ctypes.c_uint
        buf = ctypes.create_string_buffer(expected_size)
        rc = lib.ZSTD_decompress(buf, expected_size, frame, len(frame))
        require(not lib.ZSTD_isError(rc) and rc == expected_size, f"libzstd ZSTD_decompress failed rc={rc}")
        return buf.raw
    raise RuntimeError(
        "No RFC 8878 Zstandard decoder available for ZXF2 full pixel verification. "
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
    data = path.read_bytes()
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
        "file": path.name,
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
    data = path.read_bytes()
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
        "file": path.name,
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


def load_manifest(fixtures_dir: Path) -> dict[str, tuple[str, int]]:
    mpath = fixtures_dir / "expected_manifest.txt"
    require(mpath.is_file(), f"Missing required reference manifest: {mpath}")
    out: dict[str, tuple[str, int]] = {}
    for line in mpath.read_text(encoding="utf-8").splitlines():
        parts = line.strip().split()
        if len(parts) == 3:
            out[parts[0]] = (parts[1], int(parts[2]))
    for req_name in ("sample.zxf", "sample.zxraw", "sample.zxv3d", "sample_b48root.zxv3d"):
        require(req_name in out, f"Manifest {mpath} missing required fixture entry: {req_name}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify ZXF2, ZXRAW, ZXV3D and ZXIL v2.2 vectors independently.")
    ap.add_argument("--fixtures", type=Path, required=True, help="Path to libzxdec/tests/fixtures directory")
    ap.add_argument("--extra-zxf", type=Path, default=None, help="Optional extra .zxf file to verify structure")
    args = ap.parse_args()

    fdir = args.fixtures.resolve()
    manifest = load_manifest(fdir)

    print("=== [1/4] SPEC-ZXF-HDR.md Verification (Independent Python Pixel Decode + Standard Zstd + SHA-256) ===")
    zxf_sha, zxf_bytes = manifest["sample.zxf"]
    zxf_res = verify_zxf(fdir / "sample.zxf", expected_sha256=zxf_sha, expected_raw_bytes=zxf_bytes, decode_pixels=True)
    require(zxf_res.get("parity_verified") is True, "ZXF SHA-256 parity not verified")
    print(f"  PASS {zxf_res}")
    if args.extra_zxf is not None and args.extra_zxf.is_file():
        extra_res = verify_zxf(args.extra_zxf.resolve(), decode_pixels=False)
        print(f"  PASS (extra) {extra_res}")

    print("=== [2/4] SPEC-ZXRAW.md Verification (Full Independent Pure-Python Pixel Decode + SHA-256) ===")
    raw_sha, raw_bytes = manifest["sample.zxraw"]
    raw_res = verify_zxraw(fdir / "sample.zxraw", expected_sha256=raw_sha, expected_raw_bytes=raw_bytes, decode_pixels=True)
    require(raw_res.get("parity_verified") is True, "ZXRAW SHA-256 parity not verified")
    print(f"  PASS {raw_res}")

    print("=== [3/4] SPEC-ZXV3D-Z3.md Verification (Header + 3-Tier CRC-32 + Full Independent Decode + SHA-256) ===")
    for name in ("sample.zxv3d", "sample_b48root.zxv3d"):
        exp_sha, exp_bytes = manifest[name]
        z3_res = verify_z3(fdir / name, expected_sha256=exp_sha, expected_raw_bytes=exp_bytes)
        require(z3_res.get("parity_verified") is True, f"ZXV3D {name} SHA-256 parity not verified")
        print(f"  PASS {z3_res}")
    verify_signed_z3()
    verify_z3_limits()

    print("=== [4/4] SPEC-ZXI-ZXIL.md (Two-layer copies, metadata and tile CRCs) ===")
    verify_zxil_v22()

    print("ALL SPEC BIT-LEVEL & FULL PIXEL SHA-256 CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
