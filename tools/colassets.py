"""Decoders for Colonization's MADS-engine assets: PIK pictures, SS sprite sets, palettes."""
import struct
from madspack import read_madspack

TRANSPARENT = 0xFD

def load_pal(path):
    """VICEROY.PAL: 256 x RGB (6-bit) followed by 256 bytes of per-colour flags."""
    d = open(path, 'rb').read()
    return pal6_to_rgb(d[:768])

def pal6_to_rgb(p):
    return bytes(min(255, (c & 0x3F) * 255 // 63) for c in p[:768])

class Pik:
    def __init__(self, data):
        items = read_madspack(data)
        h, w = struct.unpack_from('<HH', items[0][2], 0)
        self.width, self.height = w, h
        self.pixels = items[1][2][:w * h]
        self.palette = pal6_to_rgb(items[2][2]) if len(items) > 2 else None

class Frame:
    def __init__(self, x, y, w, h, pixels):
        self.x, self.y, self.width, self.height, self.pixels = x, y, w, h, pixels

def decode_sprite_rle(src, w, h):
    out = bytearray([TRANSPARENT]) * (w * h)
    p = 0
    for y in range(h):
        if p >= len(src):
            break
        mode = src[p]; p += 1
        x = 0
        if mode == 0xFF:
            continue
        if mode == 0xFC:
            break
        while True:
            c = src[p]; p += 1
            if c == 0xFF:
                break
            if mode == 0xFE:
                if c == 0xFE:
                    n, col = src[p], src[p + 1]; p += 2
                else:
                    n, col = 1, c
            elif mode == 0xFD:
                n, col = c, src[p]; p += 1
            else:
                raise ValueError('bad line mode %02x' % mode)
            for _ in range(n):
                if x < w:
                    out[y * w + x] = col
                x += 1
    return bytes(out)

class SpriteSet:
    def __init__(self, data):
        items = read_madspack(data)
        hdr = items[0][2]
        table = items[1][2]
        count = len(table) // 16
        self.palette = pal6_to_rgb(items[2][2])
        blob = items[3][2]
        self.frames = []
        for i in range(count):
            ofs, size, x, y, w, h = struct.unpack_from('<IIHHHH', table, i * 16)
            self.frames.append(Frame(x, y, w, h, decode_sprite_rle(blob[ofs:ofs + size], w, h)))

class Font:
    """.FF font: height, max width, 128 widths, 128 offsets (+386), 2 bits/pixel glyphs (rows of ceil(w/4) bytes)."""
    def __init__(self, data):
        d = read_madspack(data)[0][2]
        self.height, self.max_width = d[0], d[1]
        self.widths = [0] + list(d[2:2 + 127])
        # entry i of both tables describes character i+1; offsets are absolute in the data
        offs = [0] + [struct.unpack_from('<H', d, 130 + 2 * (i - 1))[0] for i in range(1, 128)]
        body = d
        self.glyphs = {}
        for ch in range(1, 128):
            w = self.widths[ch]
            bpr = (w + 3) // 4
            g = []
            for y in range(self.height):
                row = []
                for x in range(w):
                    b = body[offs[ch] + y * bpr + x // 4]
                    row.append((b >> (6 - 2 * (x % 4))) & 3)
                g.append(row)
            self.glyphs[ch] = g

    def render(self, text, spacing=1):
        """Return (w, h, list-of-rows of 0..3 values)."""
        w = sum(self.widths[ord(c) & 127] + spacing for c in text)
        rows = [[0] * w for _ in range(self.height)]
        x = 0
        for c in text:
            g = self.glyphs.get(ord(c) & 127, [])
            for y, r in enumerate(g):
                for i, v in enumerate(r):
                    rows[y][x + i] = v
            x += self.widths[ord(c) & 127] + spacing
        return w, self.height, rows
