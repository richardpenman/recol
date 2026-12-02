"""Previews of the free asset pack's art (docs/ART_SPEC.md):

  art_preview.py sheet NAME [-o OUT.png] [--scale N]
      a contact sheet of a sprite set (assets/sprites/NAME) or of pictures (NAME = pictures),
      each with its number and size, on a checkerboard (transparent) and in the pack palette
  art_preview.py map [-o OUT.png] [--scale N]
      a small map put together from TERRAIN, PHYS0 and ICONS as the game layers them (terrain,
      blended edges, coast, rivers, hills, mountains, forest, roads, a colony, units), to judge the
      map sets in place: seams, light, readability at 16x16
  art_preview.py colony [-o OUT.png]
      the colony screen's band (COLONY) with the buildings placed on it

--pack DIR reads another pack folder (default assets/, or $RECOL_ASSETS).
--hd N shows the art as the HD layer does (docs/HD.md) at N times the size: each picture and
sprite from its full-colour HD art (--hd-art DIR, default the pack's hd/ folder: laid out as
pictures/NAME.png, sprites/NAME/nnn.png) scaled to N times its size, else the 8-bit one enlarged;
e.g. `art_preview.py map --hd 4 --hd-art build/hd-demo`."""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw  # noqa: E402

import packlib  # noqa: E402


def load(path, transparent=True):
    im = Image.open(path)
    if im.mode == 'P':
        idx = im.copy()
        rgba = im.convert('RGBA')
        if transparent:
            px, ix = rgba.load(), idx.load()
            for y in range(im.height):
                for x in range(im.width):
                    if ix[x, y] == packlib.TRANSPARENT:
                        px[x, y] = (0, 0, 0, 0)
        return rgba, idx
    return im.convert('RGBA'), None


HD = {'n': 1, 'art': None}     # --hd: the scale, and the HD art's folder


def hd_version(relative, im, idx):
    """An image at the HD scale: its HD art if there is some, else itself enlarged."""
    n = HD['n']
    if n == 1 or im is None:
        return im, idx
    size = (im.width * n, im.height * n)
    path = os.path.join(HD['art'], relative) if HD['art'] else None
    big_idx = idx.resize(size, Image.NEAREST) if idx is not None else None
    if path and os.path.exists(path):
        art = Image.open(path).convert('RGBA')
        return art.resize(size, Image.LANCZOS if art.width > size[0] else Image.BILINEAR), big_idx
    return im.resize(size, Image.NEAREST), big_idx


def sprite(pack, name, i):
    path = os.path.join(pack, 'sprites', name, '%03d.png' % i)
    if not os.path.exists(path):
        return None, None
    im, idx = load(path)
    return hd_version('sprites/%s/%03d.png' % (name, i), im, idx)


def checker(w, h, s=4):
    im = Image.new('RGBA', (w, h), (200, 200, 200, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, s):
        for x in range((y // s % 2) * s, w, 2 * s):
            d.rectangle([x, y, x + s - 1, y + s - 1], fill=(160, 160, 160, 255))
    return im


def sheet(pack, name, scale):
    if name == 'pictures':
        files = sorted(f for f in os.listdir(os.path.join(pack, 'pictures')) if f.endswith('.png'))
        items = [(f[:-4], hd_version('pictures/' + f, load(os.path.join(pack, 'pictures', f), False)[0], None)[0])
                 for f in files]
    else:
        folder = os.path.join(pack, 'sprites', name)
        files = sorted(f for f in os.listdir(folder) if f.endswith('.png'))
        items = [(f[:-4], sprite(pack, name, int(f[:-4]))[0]) for f in files if f[:-4].isdigit()]
    cw = max(im.width for _, im in items) * scale + 6
    ch = max(im.height for _, im in items) * scale + 14
    cols = max(1, min(len(items), 1600 // cw))
    rows = (len(items) + cols - 1) // cols
    out = Image.new('RGBA', (cols * cw, rows * ch), (255, 255, 255, 255))
    d = ImageDraw.Draw(out)
    for k, (label, im) in enumerate(items):
        x, y = (k % cols) * cw, (k // cols) * ch
        big = im.resize((im.width * scale, im.height * scale), Image.NEAREST)
        bg = checker(big.width, big.height)
        bg.alpha_composite(big)
        out.paste(bg, (x + 2, y + 12))
        d.text((x + 2, y), '%s %dx%d' % (label, im.width // HD['n'], im.height // HD['n']), fill=(0, 0, 0, 255))
    return out


# a 12x9 test map: terrain type (0-7 land, 9 arctic, 10 ocean, 11 sea lane), feature, river sides
MAP = [
    'oooooooooooo',
    'oooGGGPPoooo',
    'ooGGgfffPooo',
    'oGPPmmhhPPoo',
    'oGPPmmhhSSoo',
    'ooTTTffSSSoo',
    'oooTTDDDSooo',
    'ooooDDDooooo',
    'oooooooooooL',
]
LAND = {'G': 4, 'g': 4, 'P': 2, 'm': 0, 'h': 3, 'f': 5, 'S': 7, 'T': 0, 'D': 1}


def map_preview(pack, scale):
    H, W = len(MAP), len(MAP[0])
    u = 16 * HD['n']        # a tile's pixels
    tiles = [sprite(pack, 'TERRAIN', i)[0] for i in range(12)]
    canvas = Image.new('RGBA', (W * u, H * u), (0, 0, 0, 255))

    def terrain_at(x, y):
        if not (0 <= x < W and 0 <= y < H):
            return 10
        c = MAP[y][x]
        return 10 if c == 'o' else 11 if c == 'L' else LAND[c]

    def put(im, x, y):
        if im is not None:
            canvas.alpha_composite(im, (x, y))

    for y in range(H):
        for x in range(W):
            t = terrain_at(x, y)
            put(tiles[t], x * u, y * u)
            if t < 10:
                for side, (dx, dy) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))):
                    n = terrain_at(x + dx, y + dy)
                    if n != t and n < 10:
                        # the edge mask's colour-0 pixels show the neighbour's tile
                        _, idx = sprite(pack, 'PHYS0', 104 + side)
                        if idx is not None and tiles[n] is not None:
                                mask = Image.fromarray(((np.asarray(idx) == packlib.MASK) * 255).astype(np.uint8))
                                canvas.paste(tiles[n], (x * u, y * u), mask)
            c = MAP[y][x]
            if c == 'm':
                put(sprite(pack, 'PHYS0', 32 + (8 if MAP[y - 1][x] == 'm' else 0) + (1 if MAP[y][x + 1] == 'm' else 0)
                           + (4 if MAP[y + 1][x] == 'm' else 0) + (2 if MAP[y][x - 1] == 'm' else 0))[0], x * u, y * u)
            if c == 'h':
                put(sprite(pack, 'PHYS0', 48)[0], x * u, y * u)
            if c in 'fg':
                put(sprite(pack, 'PHYS0', 64)[0], x * u, y * u)
            if c == 'S':
                put(sprite(pack, 'PHYS0', 149)[0], x * u, y * u)
    # a river, a road, a colony, a ship and units
    for x, y, i in ((4, 5, 16 + 1 + 2), (5, 5, 16 + 2 + 1), (6, 5, 16 + 2 + 4)):
        put(sprite(pack, 'PHYS0', i)[0], x * u, y * u)
    put(sprite(pack, 'PHYS0', 81 + 2)[0], 3 * 16, 3 * 16)
    put(sprite(pack, 'PHYS0', 81 + 6)[0], 4 * 16, 3 * 16)
    for x, y, i in ((3, 3, 0), (1, 1, 5), (8, 6, 103), (2, 4, 109)):
        im = sprite(pack, 'ICONS', i)[0]
        if im is not None:
            put(im, x * u + (u - im.width) // 2, y * u + u - im.height)
    return canvas.resize((canvas.width * scale, canvas.height * scale), Image.NEAREST)


def colony_preview(pack, scale):
    band = hd_version('pictures/COLONY.png', load(os.path.join(pack, 'pictures', 'COLONY.png'), False)[0], None)[0]
    canvas = band.copy()
    x = 2 * HD['n']
    for i in (0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 32, 35, 37, 39):
        im = sprite(pack, 'BUILDING', i)[0]
        if im is None:
            continue
        if x + im.width > canvas.width:
            break
        canvas.alpha_composite(im, (x, canvas.height - im.height - 2 * HD['n']))
        x += im.width + 2 * HD['n']
    return canvas.resize((canvas.width * scale, canvas.height * scale), Image.NEAREST)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('what', choices=['sheet', 'map', 'colony'])
    ap.add_argument('name', nargs='?')
    ap.add_argument('-o', '--out')
    ap.add_argument('--scale', type=int, default=3)
    ap.add_argument('--pack', default=packlib.pack_path())
    ap.add_argument('--hd', type=int, default=0)
    ap.add_argument('--hd-art')
    a = ap.parse_args()
    if a.hd:
        HD['n'] = a.hd
        HD['art'] = a.hd_art or os.path.join(a.pack, 'hd')
        if a.scale == 3:
            a.scale = 1
    if a.what == 'sheet':
        im = sheet(a.pack, a.name, a.scale)
    elif a.what == 'map':
        im = map_preview(a.pack, a.scale)
    else:
        im = colony_preview(a.pack, a.scale)
    out = a.out or os.path.join(packlib.REPO, 'build', 'preview_%s.png' % (a.name or a.what))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    im.save(out)
    print(out)


if __name__ == '__main__':
    main()
