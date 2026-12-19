#!/usr/bin/env python3
"""Build a multi-resolution Windows .ico from one large RGBA PNG (pure Python, no Pillow).

Each size is resampled with an exact area-average (box) filter in premultiplied alpha,
so edges are smooth and there are no dark fringes. Small frames (<= 48 px) are stored as
32-bit BMP (with AND mask) for compatibility with every Windows API; larger ones as PNG.

usage: make_ico.py source.png out.ico [preview_dir]
"""
import struct, sys, zlib, os

SIZES = [16, 20, 24, 28, 32, 36, 40, 44, 48, 56, 64, 72, 80, 96, 128, 256]


def read_png(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
    pos, idat, w = 8, b'', None
    while pos < len(d):
        ln, typ = struct.unpack('>I4s', d[pos:pos + 8]); body = d[pos + 8:pos + 8 + ln]; pos += 12 + ln
        if typ == b'IHDR':
            w, h, depth, ctype, _, _, interlace = struct.unpack('>IIBBBBB', body)
            assert depth == 8 and ctype in (2, 6) and interlace == 0, 'need 8-bit RGB/RGBA, non-interlaced'
        elif typ == b'IDAT': idat += body
        elif typ == b'IEND': break
    bpp = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat); stride = w * bpp
    out = bytearray(h * stride); prev = bytearray(stride); p = 0
    for y in range(h):
        f = raw[p]; line = bytearray(raw[p + 1:p + 1 + stride]); p += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0; b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        out[y * stride:(y + 1) * stride] = line; prev = line
    px = []
    for i in range(0, len(out), bpp):
        px.append((out[i], out[i + 1], out[i + 2], out[i + 3] if bpp == 4 else 255))
    return w, h, px


def weights(src, dst):
    """Exact area coverage of each source pixel for each destination pixel."""
    scale = src / dst; res = []
    for i in range(dst):
        a, b = i * scale, (i + 1) * scale; row = []
        for j in range(int(a), min(src, int(-(-b // 1)))):
            ov = min(b, j + 1) - max(a, j)
            if ov > 1e-9: row.append((j, ov / scale))
        res.append(row)
    return res


def resize(w, h, px, S):
    # premultiply
    pm = [(r * a / 255.0, g * a / 255.0, b * a / 255.0, float(a)) for r, g, b, a in px]
    wx, wy = weights(w, S), weights(h, S)
    tmp = []  # h rows x S cols
    for y in range(h):
        row = pm[y * w:(y + 1) * w]
        for x in range(S):
            r = g = b = a = 0.0
            for j, k in wx[x]:
                p = row[j]; r += p[0] * k; g += p[1] * k; b += p[2] * k; a += p[3] * k
            tmp.append((r, g, b, a))
    out = []
    for y in range(S):
        for x in range(S):
            r = g = b = a = 0.0
            for j, k in wy[y]:
                p = tmp[j * S + x]; r += p[0] * k; g += p[1] * k; b += p[2] * k; a += p[3] * k
            if a < 0.5: out.append((0, 0, 0, 0)); continue
            ai = min(255, int(a + 0.5)); f = 255.0 / a
            out.append(tuple(min(255, int(c * f + 0.5)) for c in (r, g, b)) + (ai,))
    return out


def png_bytes(S, px):
    raw = b''.join(b'\x00' + bytes(c for p in px[y * S:(y + 1) * S] for c in p) for y in range(S))
    chunk = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', S, S, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def bmp_bytes(S, px):
    hdr = struct.pack('<IiiHHIIiiII', 40, S, S * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    xor = b''.join(bytes((p[2], p[1], p[0], p[3])) for y in range(S - 1, -1, -1) for p in px[y * S:(y + 1) * S])
    mstride = ((S + 31) // 32) * 4; mask = bytearray()
    for y in range(S - 1, -1, -1):
        row = bytearray(mstride)
        for x in range(S):
            if px[y * S + x][3] == 0: row[x >> 3] |= 0x80 >> (x & 7)
        mask += row
    return hdr + xor + bytes(mask)


def main():
    src, dst = sys.argv[1], sys.argv[2]; prev = sys.argv[3] if len(sys.argv) > 3 else None
    w, h, px = read_png(src); assert w == h, 'source must be square'
    frames = []
    for S in SIZES:
        img = px if S == w else resize(w, h, px, S)
        frames.append((S, bmp_bytes(S, img) if S <= 48 else png_bytes(S, img)))
        if prev: os.makedirs(prev, exist_ok=True); open(os.path.join(prev, f'icon_{S}.png'), 'wb').write(png_bytes(S, img))
    out = struct.pack('<HHH', 0, 1, len(frames)); off = 6 + 16 * len(frames); body = b''
    for S, data in frames:
        out += struct.pack('<BBBBHHII', S % 256, S % 256, 0, 0, 1, 32, len(data), off + len(body)); body += data
    open(dst, 'wb').write(out + body)
    print('wrote', dst, len(out + body), 'bytes,', len(frames), 'sizes:', SIZES)


if __name__ == '__main__':
    main()
