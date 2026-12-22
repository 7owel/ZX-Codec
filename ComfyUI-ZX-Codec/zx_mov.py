"""Pure-Python byte-exact ZXV1 QuickTime `.mov` muxer.

Wraps lossless `.zxv1` streams produced by `zxcodec.write_video` into a
QuickTime `.mov` container (`zxva` / `zxv1` sample entries with `zxvC` and
`zxMd` atoms) without requiring external CLI executables.
"""
from __future__ import annotations

import math
from pathlib import Path
import struct
import tempfile
from typing import Any


ZXV1_SIG = b"ZXV1INT\x00"
ZXV1_HDR_BYTES = 256
ZXV1_ENTRY_BYTES = 32
ZXV1_FIELD_OFFSET = 56
ZXV1_FIELD_BYTES = 24
ZXV1_NUM_FIELDS = 7
ZXV1_MARKER_OFFSET = ZXV1_FIELD_OFFSET + ZXV1_NUM_FIELDS * ZXV1_FIELD_BYTES  # 224
ZXV1_MASTER_MARKER = b"ZXV1MX1\x00"
ZXV1_TAIL_ID = b"ZXV1MSTR"
ZXV1_TAIL_HDR_BYTES = 64
ZXV1_TRACK_BYTES = 64

PRIM_TABLE = [
    "", "", "", "", "bt470m", "bt470bg", "smpte170m", "smpte240m",
    "film", "bt2020", "", "smpte431", "smpte432",
]
TRC_TABLE = [
    "", "", "", "", "gamma22", "gamma28", "smpte170m", "smpte240m",
    "linear", "log", "log_sqrt", "iec61966-2-4", "bt1361e", "iec61966-2-1",
    "bt2020-10", "bt2020-12", "smpte2084", "smpte428", "arib-std-b67",
]
MATS_TABLE = [
    "gbr", "", "", "", "fcc", "bt470bg", "smpte170m", "smpte240m",
    "ycgco", "bt2020nc", "bt2020c",
]

LAYOUT_CODES = {
    "gbrp": 1,
    "gbrap": 3,
    "yuv420p": 10,
    "yuv422p": 11,
    "yuv444p": 12,
    "yuva444p": 13,
}


def _color_id(name: str, table: list[str]) -> int:
    if name == "bt709":
        return 1
    for i, item in enumerate(table):
        if item and item == name:
            return i
    return 2


def _be(val: int, length: int = 4) -> bytes:
    return int(val).to_bytes(length, "big", signed=False)


def _atom(fourcc: bytes, payload: bytes) -> bytes:
    if len(fourcc) != 4:
        raise ValueError(f"Expected 4-byte FourCC, got {fourcc!r}")
    return _be(len(payload) + 8, 4) + fourcc + payload


def _matrix_bytes() -> bytes:
    return b"".join(_be(x, 4) for x in (65536, 0, 0, 0, 65536, 0, 0, 0, 1 << 30))


def _runs(values: list[int], version: int = 0) -> bytes:
    out = bytearray(_be(version << 24, 4) + b"\x00\x00\x00\x00")
    count = 0
    i = 0
    n = len(values)
    while i < n:
        j = i + 1
        while j < n and values[j] == values[i]:
            j += 1
        out += _be(j - i, 4)
        out += _be(values[i] & 0xFFFFFFFF, 4)
        count += 1
        i = j
    out[4:8] = _be(count, 4)
    return bytes(out)


def _rescale(n: int, scale: int, from_scale: int) -> int:
    return (n // from_scale) * scale + ((n % from_scale) * scale + from_scale // 2) // from_scale


def _parse_pix_fmt(fmt: str) -> tuple[int, int]:
    bits = 8
    base = fmt
    for sfx, b in (("10le", 10), ("12le", 12), ("16le", 16)):
        if fmt.endswith(sfx):
            bits = b
            base = fmt[: -len(sfx)]
            break
    if base not in LAYOUT_CODES:
        raise ValueError(f"Unsupported MOV pixel format: {fmt}")
    return LAYOUT_CODES[base], bits


def _serialize_packet_header(tags: list[str], width: int, height: int, magic: bytes = b"ZXR1") -> tuple[bytes, bool, int]:
    layout, bits = _parse_pix_fmt(tags[0])
    full_range = 1 if tags[1] == "pc" else 0
    alpha_mode = 1 if tags[6] == "straight" else (2 if tags[6] == "premultiplied" else 0)
    matrix_code = {"bt2020nc": 1, "smpte170m": 2, "bt470bg": 3}.get(tags[4], 0)
    flags = full_range | ((alpha_mode & 0x3) << 1) | ((matrix_code & 0x7) << 3)
    buf = bytearray(16)
    buf[0:4] = magic
    struct.pack_into("<II", buf, 4, width, height)
    buf[12] = layout
    buf[13] = bits
    buf[14] = flags
    buf[15] = 0
    has_alpha = layout in (3, 13)
    return bytes(buf), has_alpha, bits


def _read_zxv1_structure(path: Path) -> dict[str, Any]:
    file_size = path.stat().st_size
    with open(path, "rb") as f:
        hdr = f.read(ZXV1_HDR_BYTES)
        if len(hdr) < ZXV1_HDR_BYTES or hdr[:8] != ZXV1_SIG:
            raise ValueError("Unrecognized ZXV1 header signature")
        width, height, time_num, time_den = struct.unpack_from("<IIII", hdr, 16)
        count, _frame_bytes, start_off = struct.unpack_from("<QQQ", hdr, 32)
        tags = []
        for i in range(ZXV1_NUM_FIELDS):
            raw = hdr[ZXV1_FIELD_OFFSET + i * ZXV1_FIELD_BYTES : ZXV1_FIELD_OFFSET + (i + 1) * ZXV1_FIELD_BYTES]
            tags.append(raw.split(b"\x00", 1)[0].decode("ascii"))

        ext = hdr[ZXV1_MARKER_OFFSET:ZXV1_HDR_BYTES]
        if any(ext):
            if ext[:8] != ZXV1_MASTER_MARKER:
                raise ValueError("Unsupported ZXV1 mastering header")
            video_end, ext_len = struct.unpack_from("<QQ", ext, 8)
        else:
            video_end, ext_len = file_size, 0

        idx_buf = f.read(count * ZXV1_ENTRY_BYTES)
        entries = [struct.unpack_from("<QQqq", idx_buf, i * ZXV1_ENTRY_BYTES) for i in range(count)]

        tc = (0, 0, 0, 0)
        reel = ""
        if ext_len > 0:
            f.seek(video_end)
            tail = f.read(ext_len)
            if tail[:8] != ZXV1_TAIL_ID:
                raise ValueError("Invalid ZXV1MSTR tail")
            flags, t_count, reel_len, tc_num, tc_den, tc_start = struct.unpack_from("<IIIIII", tail, 12)
            if t_count != 0:
                raise ValueError("Attached audio tracks are not handled by this minimal video-only muxer")
            tc = (tc_num, tc_den, tc_start, 1 if flags else 0)
            reel_pos = ZXV1_TAIL_HDR_BYTES
            reel = tail[reel_pos : reel_pos + reel_len].decode("utf-8")

    return {
        "width": width,
        "height": height,
        "time_num": time_num,
        "time_den": time_den,
        "count": count,
        "start": start_off,
        "video_end": video_end,
        "tags": tags,
        "entries": entries,
        "tc": tc,
        "reel": reel,
    }


def _visual_entry(tags: list[str], width: int, height: int) -> bytes:
    cookie, has_alpha, bits = _serialize_packet_header(tags, width, height, magic=b"ZXVC")
    d = bytearray(6)
    d += _be(1, 2)
    d += b"\x00" * (24 - len(d))
    d += _be(width, 2) + _be(height, 2)
    d += _be(72 << 16, 4) + _be(72 << 16, 4) + _be(0, 4) + _be(1, 2)
    d += b"\x00" * (74 - len(d))
    d += _be(32 if (has_alpha and bits == 16) else 24, 2) + _be(65535, 2)
    d += _atom(b"zxvC", cookie)
    colr = (
        b"nclc"
        + _be(_color_id(tags[2], PRIM_TABLE), 2)
        + _be(_color_id(tags[3], TRC_TABLE), 2)
        + _be(_color_id(tags[4], MATS_TABLE), 2)
    )
    d += _atom(b"colr", colr)
    return _atom(b"zxva" if has_alpha else b"zxv1", bytes(d))


def _video_track_box(t: dict[str, Any], track_id: int, movie_scale: int) -> bytes:
    track_dur = _rescale(t["movie_end"], movie_scale, t["scale"])
    tk = bytearray()
    tk += _be((1 << 24) | 7, 4)
    tk += _be(0, 8) + _be(0, 8) + _be(track_id, 4) + _be(0, 4)
    tk += _be(track_dur, 8) + _be(0, 8) + _be(0, 4)
    tk += _be(0, 2) + _be(0, 2)
    tk += _matrix_bytes() + _be(t["width"] << 16, 4) + _be(t["height"] << 16, 4)
    trak = bytearray(_atom(b"tkhd", bytes(tk)))

    md = bytearray(_be(1 << 24, 4))
    md += _be(0, 8) + _be(0, 8) + _be(t["scale"], 4) + _be(t["duration"], 8)
    md += _be(0, 2) + _be(0, 2)
    mdia = bytearray(_atom(b"mdhd", bytes(md)))
    h_buf = bytearray(8) + b"vide"
    h_buf += b"\x00" * (25 - len(h_buf))
    mdia += _atom(b"hdlr", bytes(h_buf))

    minf = bytearray()
    mh = bytearray(12)
    mh[3] = 1
    minf += _atom(b"vmhd", bytes(mh))
    dref = _be(0, 4) + _be(1, 4) + _atom(b"url ", b"\x00\x00\x00\x01")
    minf += _atom(b"dinf", _atom(b"dref", dref))

    stbl = bytearray()
    stbl += _atom(b"stsd", _be(0, 4) + _be(1, 4) + t["entry"])
    stbl += _atom(b"stts", _runs(t["deltas"]))
    if any(x != 0 for x in t["offsets"]):
        stbl += _atom(b"ctts", _runs(t["offsets"], 1 if any(x < 0 for x in t["offsets"]) else 0))

    stsc = _be(0, 4) + _be(1, 4) + _be(1, 4) + _be(1, 4) + _be(1, 4)
    stbl += _atom(b"stsc", stsc)

    stsz = bytearray(_be(0, 4) + _be(0, 4) + _be(t["samples"], 4))
    for sz in t["sizes"]:
        stsz += _be(sz, 4)
    stbl += _atom(b"stsz", bytes(stsz))

    co = bytearray(_be(0, 4) + _be(len(t["positions"]), 4))
    for p in t["positions"]:
        co += _be(p, 8)
    stbl += _atom(b"co64", bytes(co))

    minf += _atom(b"stbl", bytes(stbl))
    mdia += _atom(b"minf", bytes(minf))
    trak += _atom(b"mdia", bytes(mdia))
    return _atom(b"trak", bytes(trak))


def mux_zxv1_to_mov(source_zxv1: str | Path, output_mov: str | Path) -> int:
    """Wrap a lossless `.zxv1` file into a QuickTime `.mov` container atomically."""
    src = Path(source_zxv1)
    dst = Path(output_mov)
    info = _read_zxv1_structure(src)
    tags = info["tags"]
    width, height = info["width"], info["height"]
    time_num, time_den = info["time_num"], info["time_den"]
    prefix, _, _ = _serialize_packet_header(tags, width, height, magic=b"ZXR1")
    mdat_len = 16 + (info["video_end"] - info["start"]) + 16 * info["count"]

    tmp_path: Path | None = None
    try:
        with open(src, "rb") as fin, tempfile.NamedTemporaryFile(
            mode="wb",
            dir=dst.parent,
            prefix=f".{dst.name}.",
            suffix=".muxtmp",
            delete=False,
        ) as fout:
            tmp_path = Path(fout.name)
            fout.write(_atom(b"ftyp", b"qt  " + _be(512, 4) + b"qt  "))
            fout.write(_be(1, 4) + b"mdat" + _be(mdat_len, 8))

            v_track: dict[str, Any] = {
                "entry": _visual_entry(tags, width, height),
                "width": width,
                "height": height,
                "scale": time_den,
                "samples": info["count"],
                "duration": 0,
                "movie_end": 0,
                "sizes": [],
                "deltas": [],
                "offsets": [],
                "positions": [],
            }
            for off, sz, pts, dur in info["entries"]:
                dur_t = dur * time_num
                pts_t = pts * time_num
                comp_off = pts_t - v_track["duration"]
                v_track["movie_end"] = max(v_track["movie_end"], max(0, pts_t + dur_t))
                v_track["offsets"].append(comp_off)
                v_track["deltas"].append(dur_t)
                v_track["duration"] += dur_t
                v_track["positions"].append(fout.tell())
                v_track["sizes"].append(sz + 16)
                fout.write(prefix)
                fin.seek(off)
                fout.write(fin.read(sz))

            movie_scale = time_den
            duration = _rescale(v_track["movie_end"], movie_scale, v_track["scale"])

            head = bytearray(_be(1 << 24, 4) + _be(0, 8) + _be(0, 8) + _be(movie_scale, 4) + _be(duration, 8))
            head += _be(65536, 4) + _be(256, 2)
            head += b"\x00" * (48 - len(head))
            head += _matrix_bytes()
            head += b"\x00" * (108 - len(head))
            head += _be(2, 4)

            movie = bytearray(_atom(b"mvhd", bytes(head)))
            movie += _video_track_box(v_track, 1, movie_scale)

            md = bytearray(_be(time_num, 4))
            for s in tags:
                md += s.encode("ascii") + b"\x00"
            tc_num, tc_den, tc_start, tc_drop = info["tc"]
            md += _be(tc_num, 4) + _be(tc_den, 4) + _be(tc_start, 4) + _be(tc_drop, 4)
            md += info["reel"].encode("utf-8") + b"\x00"
            md += _be(0, 4)

            udta = _atom(b"zxMd", bytes(md))
            movie += _atom(b"udta", udta)
            fout.write(_atom(b"moov", bytes(movie)))

        tmp_path.replace(dst)
    except BaseException:
        if tmp_path is not None:
            try:
                tmp_path.unlink(missing_ok=True)
            except OSError:
                pass
        raise
    return dst.stat().st_size
