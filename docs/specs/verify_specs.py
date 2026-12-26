#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent pure-Python bit-level specification verifier for:
  - SPEC-ZXF-HDR.md  (ZXF2 multi-channel HDR)
  - SPEC-ZXRAW.md    (ZXRW v1/v2/v3 camera RAW)
  - SPEC-ZXV3D-Z3.md (ZXD3 / ZXV3D .z3 volumetric 16-bit CT + full reference decode)

Uses Python standard library only (zero third-party packages, zero libzxdec calls)
to prove every documented header field, offset, directory bound, whitelist mode,
and CRC-32 matches the public fixtures in libzxdec/tests/fixtures/.
"""

from __future__ import annotations

import argparse
import hashlib
import math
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


def read_cstr(buf: bytes, pos: int, max_len: int = 255) -> tuple[str, int]:
    end = buf.find(b"\x00", pos)
    require(end != -1 and 1 <= end - pos <= max_len, f"Invalid C-string at offset {pos}")
    return buf[pos:end].decode("ascii"), end + 1


# ---------------------------------------------------------------------------
# 1. SPEC-ZXF-HDR.md verifier
# ---------------------------------------------------------------------------
def verify_zxf(path: Path) -> dict:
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

    # Inspect every channel packet header inside every stripe per §3
    packet_kinds: dict[str, int] = {}
    for s_idx, (s_off, s_len, rows) in enumerate(stripes):
        p = s_off
        end = s_off + s_len
        for c_idx, ch in enumerate(channels):
            require(p + 4 <= end, f"Truncated packet len in stripe {s_idx} ch {c_idx}")
            plen = struct.unpack_from("<I", data, p)[0]
            p += 4
            unit = 2 if ch["type_id"] == 1 else 4
            plimit = 4099 + 2 * w * rows * unit
            require(1 <= plen <= plimit and p + plen <= end, f"Invalid packet len {plen}")
            pkt = data[p : p + plen]
            p += plen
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

    return {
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


# ---------------------------------------------------------------------------
# 2. SPEC-ZXRAW.md verifier
# ---------------------------------------------------------------------------
def verify_zxraw(path: Path) -> dict:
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
        last = -1
        for k in range(n_vals):
            v = struct.unpack_from("<H", map_block, mp + 2 * k)[0]
            require(v > last, "Unordered sparse ADC map")
            last = v
        mp += 2 * n_vals
        adc_maps.append({"base": base, "shift": shift, "sparse_count": n_vals})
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
    for s_idx in range(strip_count):
        slen = struct.unpack_from("<I", data, dir_pos + 4 * s_idx)[0]
        require(slen > 0 and at + slen <= total, f"Invalid strip {s_idx} length {slen}")
        mode = data[at]
        require(mode not in excluded_modes, f"Strip {s_idx} uses excluded mode {mode}")
        require(mode in valid_public_modes, f"Strip {s_idx} unknown mode {mode}")
        if ver == 1:
            require(mode <= 8, f"v1 strip {s_idx} mode {mode} > 8")
        mode_hist[mode] = mode_hist.get(mode, 0) + 1
        at += slen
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

    return {
        "file": path.name,
        "bytes": total,
        "version": ver,
        "geometry": f"{w}x{h} ch={ch} bits={bits} bayer={bayer} cfa={cfa}",
        "strip_rows": strip_rows,
        "strips": strip_count,
        "col1": col1_present,
        "adc_maps": adc_maps,
        "strip_modes": mode_hist,
        "companion": companion_kind,
    }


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
    err = [0] * (w + 2)  # err[1..w], padded with 0 at 0 and w+1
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
    raw = path.read_bytes()
    require(len(raw) >= 32, "ZXV3D file shorter than 32 bytes")
    prefix_offset = 5 if (len(raw) >= 37 and raw[0:5] == b"ZXV3D") else 0
    buf = raw[prefix_offset:]
    plen = len(buf)

    magic, ver, depth, height, width, kind, brick_count, header_crc = struct.unpack_from("<8I", buf, 0)
    require(magic == 0x3344585A, f"Expected ZXD3 magic 0x3344585A, got 0x{magic:08x}")
    require(ver == 0x00030302, f"Expected version 0x00030302, got 0x{ver:08x}")
    require(1 <= depth <= 65536 and 1 <= height <= 65536 and 1 <= width <= 65536, "Bad ZXV3D dims")
    require(1 <= kind <= 4, f"Non-public ZXV3D kind {kind}")

    edge = 64 if kind == 2 else 48
    nx = ceil_div(width, edge)
    ny = ceil_div(height, edge)
    per = nx * ny
    nz_groups = ceil_div(depth, 8)
    calc_count = per * nz_groups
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
        require(boff == expected_off and 6 <= blen < 0x1000000 and boff + blen <= plen, f"Bad L1 entry {i}")
        l1.append((boff, blen))
        expected_off += blen
    require(expected_off == plen, "L1 bricks do not end strictly at EOF")

    # Verify every brick Tier-2 + Tier-3 CRC and perform full bit-exact reference decode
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

        lo, k_minus_1, flags = struct.unpack_from("<HHB", meta_view, 0)
        k = k_minus_1 + 1
        shift = flags & 15
        root_flag = (flags & 16) != 0
        require(flags < 32 and (not root_flag or (can_ref and d > 1)), f"Bad brick {bid} flags {flags}")
        require(((k - 1) << shift) <= 65535 - lo, f"Bad brick {bid} domain")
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

        # Verify Tier-3 slice CRCs
        slice_views = []
        for s in range(d):
            sv = body[ends[s] : ends[s + 1]]
            calc_scrc = crc32_ieee(struct.pack("<QII", bid, s, len(sv)) + sv)
            require(calc_scrc == slice_crcs[s], f"Brick {bid} slice {s} CRC mismatch")
            slice_views.append(sv)
            total_slices += 1

        if k == 1:
            plane_const = struct.pack(f"<{bw}H", *([lo] * bw))
            for s in range(d):
                z_base = (z0 + s) * height * width
                for iy in range(bh):
                    dst_off = (z_base + (y0 + iy) * width + x0) * 2
                    vol[dst_off : dst_off + bw * 2] = plane_const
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
                vol[dst_off : dst_off + bw * 2] = struct.pack(f"<{bw}H", *row_vals)

    digest = hashlib.sha256(vol).hexdigest()
    if expected_raw_bytes is not None:
        require(len(vol) == expected_raw_bytes, f"Decoded bytes {len(vol)} != expected {expected_raw_bytes}")
    if expected_sha256 is not None:
        require(digest == expected_sha256, f"Decoded SHA-256 {digest} != expected {expected_sha256}")

    kind_names = {1: "B48", 2: "B64", 3: "B48solo", 4: "B48root"}
    return {
        "file": path.name,
        "bytes": len(raw),
        "prefix_offset": prefix_offset,
        "geometry": f"{depth}x{height}x{width} uint16",
        "kind": f"{kind} ({kind_names[kind]})",
        "bricks": brick_count,
        "slices_crc_verified": total_slices,
        "root_bricks": bricks_with_root,
        "decoded_bytes": len(vol),
        "decoded_sha256": digest,
        "parity_verified": expected_sha256 is not None,
    }


def load_manifest(fixtures_dir: Path) -> dict[str, tuple[str, int]]:
    mpath = fixtures_dir / "expected_manifest.txt"
    if not mpath.is_file():
        return {}
    out: dict[str, tuple[str, int]] = {}
    for line in mpath.read_text(encoding="utf-8").splitlines():
        parts = line.strip().split()
        if len(parts) == 3:
            out[parts[0]] = (parts[1], int(parts[2]))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify SPEC-ZXF-HDR, SPEC-ZXRAW, and SPEC-ZXV3D-Z3 against fixtures.")
    ap.add_argument("--fixtures", type=Path, required=True, help="Path to libzxdec/tests/fixtures directory")
    ap.add_argument("--extra-zxf", type=Path, default=None, help="Optional extra .zxf file to verify")
    args = ap.parse_args()

    fdir = args.fixtures.resolve()
    manifest = load_manifest(fdir)

    print("=== [1/3] SPEC-ZXF-HDR.md Verification ===")
    zxf_res = verify_zxf(fdir / "sample.zxf")
    print(f"  PASS {zxf_res}")
    if args.extra_zxf is not None and args.extra_zxf.is_file():
        extra_res = verify_zxf(args.extra_zxf.resolve())
        print(f"  PASS (extra) {extra_res}")

    print("=== [2/3] SPEC-ZXRAW.md Verification ===")
    raw_res = verify_zxraw(fdir / "sample.zxraw")
    print(f"  PASS {raw_res}")

    print("=== [3/3] SPEC-ZXV3D-Z3.md Verification (Header + 3-Tier CRC-32 + Full Independent Decode) ===")
    for name in ("sample.zxv3d", "sample_b48root.zxv3d"):
        exp_sha, exp_bytes = manifest.get(name, (None, None))
        z3_res = verify_z3(fdir / name, expected_sha256=exp_sha, expected_raw_bytes=exp_bytes)
        print(f"  PASS {z3_res}")

    print("ALL SPEC BIT-LEVEL CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
