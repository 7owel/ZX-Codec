"""Independent TIFF fixture and sample checks. This script does not keep elapsed times."""

import argparse
import json
import random
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path


def make_tiff(path, width, height, channels, depth, pixels, icc):
    endian = '>' if depth != 8 else '<'
    pack = lambda fmt, *values: struct.pack(endian + fmt, *values)
    per_strip = 11
    row_samples = width * channels
    rows = []
    for y in range(height):
        row = pixels[y * row_samples:(y + 1) * row_samples]
        if depth == 8:
            rows.append(bytes(row))
        elif depth == 16:
            rows.append(pack(f'{len(row)}H', *row))
        else:
            word = ''.join(f'{value:010b}' for value in row)
            word += '0' * ((-len(word)) % 8)
            rows.append(int(word, 2).to_bytes(len(word) // 8, 'big'))
    strips = [b''.join(rows[y:y + per_strip]) for y in range(0, height, per_strip)]
    offsets = []
    offset = 8
    for strip in strips:
        offsets.append(offset)
        offset += len(strip)
    ifd = offset + offset % 2
    fields = {
        256: (4, [width]), 257: (4, [height]), 258: (3, [depth] * channels),
        259: (3, [1]), 262: (3, [2]), 273: (4, offsets), 277: (3, [channels]),
        278: (4, [per_strip]), 279: (4, list(map(len, strips))), 284: (3, [1]), 34675: (7, icc),
    }
    if channels == 4:
        fields[338] = (3, [2])
    table = bytearray(pack('H', len(fields)))
    extra = bytearray()
    extra_start = ifd + 2 + 12 * len(fields) + 4
    for tag, (kind, values) in sorted(fields.items()):
        encoded = values if kind == 7 else pack(f'{len(values)}' + {3: 'H', 4: 'I'}[kind], *values)
        table += pack('HHI', tag, kind, len(values))
        if len(encoded) <= 4:
            table += encoded.ljust(4, b'\0')
        else:
            table += pack('I', extra_start + len(extra))
            extra += encoded
            extra += b'\0' * (len(encoded) % 2)
    bom = b'MM' if endian == '>' else b'II'
    path.write_bytes(bom + pack('HI', 42, ifd) + b''.join(strips) + b'\0' * (ifd - offset) +
                     table + pack('I', 0) + extra)


def read_tiff(path):
    data = path.read_bytes()
    endian = {b'II': '<', b'MM': '>'}[data[:2]]
    unpack = lambda fmt, offset: struct.unpack_from(endian + fmt, data, offset)
    magic, ifd = unpack('HI', 2)
    assert magic == 42
    fields = {}
    for i in range(unpack('H', ifd)[0]):
        start = ifd + 2 + 12 * i
        tag, kind, count, value = unpack('HHII', start)
        fmt = {3: 'H', 4: 'I', 7: 's'}.get(kind)
        if fmt is None:
            continue
        position = start + 8 if count * struct.calcsize(fmt) <= 4 else value
        fields[tag] = unpack(f'{count}{fmt}', position)
    width, height = fields[256][0], fields[257][0]
    channels = fields[277][0]
    depth = fields[258][0]
    icc = fields[34675][0]
    alpha = fields.get(338, (0,))[0]
    assert all(value == depth for value in fields[258])
    samples = []
    raw = b''.join(data[offset:offset + size] for offset, size in zip(fields[273], fields[279], strict=True))
    if depth == 8:
        samples = list(raw)
    elif depth == 16:
        samples = list(struct.unpack(endian + f'{width * height * channels}H', raw))
    else:
        samples_per_row = width * channels
        stride = (samples_per_row * 10 + 7) // 8
        for y in range(height):
            word = f'{int.from_bytes(raw[y * stride:(y + 1) * stride], "big"):0{stride * 8}b}'
            samples.extend(int(word[x:x + 10], 2) for x in range(0, samples_per_row * 10, 10))
    return width, height, channels, depth, alpha, icc, samples


def crop(pixels, width, channels, rectangle):
    x, y, w, h = rectangle
    result = []
    for row in range(y, y + h):
        first = (row * width + x) * channels
        result.extend(pixels[first:first + w * channels])
    return result


def check_suite(args):
    exe = args.exe.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    icc = bytes(range(251))

    def invoke(*values):
        return subprocess.check_output([exe, *map(str, values)], text=True, encoding='utf-8').strip()

    modes = ['scalar']
    for mode in ('avx2', 'avx512'):
        available = subprocess.run([exe, 'simd', mode], capture_output=True, check=False)
        if available.returncode == 0:
            modes.append(mode)

    def run(name, width, height, channels, depth, pixels):
        folder = args.output / name
        folder.mkdir()
        source, archive, full, selected = [folder / file for file in ('source.tif', 'work.zxi', 'full.tif', 'roi.tif')]
        make_tiff(source, width, height, channels, depth, pixels, icc)
        alpha = 2 if channels == 4 else 0
        assert read_tiff(source) == (width, height, channels, depth, alpha, icc, pixels)
        invoke('encode', source, archive, '--strip-rows', 16, '--threads', 3)
        whole = json.loads(invoke('decode', archive, full, '--threads', 3, '--stats', '--simd', 'scalar'))
        assert read_tiff(full) == (width, height, channels, depth, alpha, icc, pixels)
        rectangle = 3, 30, width - 7, 5
        roi = json.loads(invoke('decode', archive, selected, '--threads', 3, '--stats', '--roi', *rectangle))
        assert read_tiff(selected) == (*rectangle[2:], channels, depth, alpha, icc,
                                       crop(pixels, width, channels, rectangle))
        header_size = 32
        directory_end = header_size + len(icc) + 8 * whole['totalStripes']
        with archive.open('rb') as compressed:
            compressed.seek(header_size + len(icc))
            sizes = struct.unpack(f'<{whole["totalStripes"]}Q', compressed.read(8 * whole['totalStripes']))
        assert whole['bytesRead'] == archive.stat().st_size
        assert roi['stripesRead'] == 2 < whole['totalStripes']
        assert roi['bytesRead'] == directory_end + sum(sizes[1:3])
        if depth == 8 and channels == 3:
            for simd in modes:
                variant = folder / f'{simd}.zxi'
                invoke('encode', source, variant, '--strip-rows', 16, '--threads', 1, '--simd', simd)
                simd_out = folder / f'{simd}.tif'
                invoke('decode', variant, simd_out, '--threads', 2, '--simd', simd)
                assert read_tiff(simd_out) == (width, height, channels, depth, alpha, icc, pixels)
        hidden = sum(pixels[i + 3] == 0 and any(pixels[i:i + 3]) for i in range(0, len(pixels), 4)) if channels == 4 else 0
        return {'case': name, 'width': width, 'height': height, 'channels': channels, 'depth': depth,
                'samples': len(pixels), 'iccBytes': len(icc), 'hiddenRgbPixels': hidden, 'pixelExact': True,
                'iccExact': True, 'roiExact': True, 'roi': rectangle, 'archiveBytes': archive.stat().st_size,
                'wholeRead': whole, 'regionRead': roi}

    cases = []
    width, height = 259, 79
    for depth in (8, 10, 16):
        for channels in (3, 4):
            limit = (1 << depth) - 1
            rng = random.Random(271100 + depth * 10 + channels)
            pixels = []
            for y in range(height):
                for x in range(width):
                    if x < width // 2:
                        g = (x * 129 + y * 541) & limit
                        pixels.extend(((g + (x % 31)) & limit, g, (g - (y % 11)) & limit))
                    else:
                        pixels.extend(rng.randint(0, limit) for _ in range(3))
                    if channels == 4:
                        pixels.append(0 if (x + y) % 3 == 0 else (x * 89 + y * 617) & limit)
            cases.append(run(f'{depth}bit-{channels}ch', width, height, channels, depth, pixels))

    results = {'mode': 'standalone',
               'autoSimd': invoke('simd'), 'testedSimd': modes, 'cases': cases}
    receipt = args.output / 'readings.json'
    receipt.write_text(json.dumps(results, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(receipt)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', required=True, type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--ffmpeg', default='ffmpeg')
    parser.add_argument('--standalone', action='store_true')
    args = parser.parse_args()
    if args.output is not None:
        check_suite(args)
    elif args.standalone:
        with tempfile.TemporaryDirectory(prefix='zxi-cli-') as temp:
            args.output = Path(temp) / 'results'
            check_suite(args)
    else:
        with tempfile.TemporaryDirectory(prefix='zxi-cli-') as temp:
            args.output = Path(temp) / 'results'
            check_suite(args)


if __name__ == '__main__':
    main()
