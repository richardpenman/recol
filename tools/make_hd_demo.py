"""Demonstration HD art for the HD layer (docs/HD.md): deliberately high-resolution, full-colour
images that show where the HD art goes, until generated art exists. Everything is drawn here from
gradients, noise and vector shapes (CC0, nothing from the game).

  make_hd_demo.py [OUT_DIR] [--scale S]

writes, laid out as the HD art folders are (docs/ASSETS.md, "HD art"):
  OUT_DIR/sprites/TERRAIN/000-011.png   the twelve terrain and water tiles (16x16 in the game)
  OUT_DIR/sprites/ICONS/005.png         the caravel
  OUT_DIR/sprites/ICONS/066,073-077,081-108.png  colonists, scouts, dragoons (figures in coats)
  OUT_DIR/sprites/ICONS/006,007,014,015,127.png  the other ships (as the caravel)
  OUT_DIR/pictures/OPENMENU.png         the opening menu's picture (320x200)
  OUT_DIR/pictures/DIFFICUL.png         the difficulty choice's picture
at S times the game's sizes (default 8: tiles of 128x128, pictures of 2560x1600; the game scales
them to its N). Play with them: RECOL_HD_ART=OUT_DIR (or copy OUT_DIR into custom/hd or the pack's
assets/hd). The default OUT_DIR is build/hd-demo."""
import argparse
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
RNG = np.random.default_rng(1492)

# (name, base colour, accent colour, texture kind) of TERRAIN 0-11 (tools/art_catalog.py's order)
TERRAINS = [('tundra', (150, 160, 130), (210, 215, 200), 'grass'), ('desert', (225, 200, 140), (180, 140, 80), 'dunes'),
            ('plains', (170, 180, 80), (120, 140, 40), 'grass'), ('prairie', (210, 200, 100), (240, 220, 120), 'grass'),
            ('grassland', (80, 160, 60), (150, 210, 90), 'grass'), ('savannah', (150, 170, 60), (200, 190, 90), 'grass'),
            ('marsh', (90, 130, 100), (60, 110, 140), 'marsh'), ('swamp', (60, 100, 80), (40, 70, 60), 'marsh'),
            ('scrub', (190, 170, 110), (90, 110, 50), 'scrub'), ('arctic', (230, 240, 250), (180, 200, 230), 'snow'),
            ('ocean', (40, 110, 170), (120, 190, 230), 'waves'), ('high seas', (20, 60, 120), (70, 130, 190), 'waves')]


def smooth_noise(size, cells, seed_offset=0):
    """Value noise: a coarse random grid bicubically enlarged, tileable (the grid wraps)."""
    grid = RNG.random((cells, cells)).astype(np.float32)
    grid = np.tile(grid, (3, 3))
    img = Image.fromarray((grid * 255).astype(np.uint8)).resize((size * 3, size * 3), Image.BICUBIC)
    a = np.asarray(img).astype(np.float32)[size:2 * size, size:2 * size] / 255.0
    return a


def terrain_tile(base, accent, kind, size):
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    n1 = smooth_noise(size, 4)
    n2 = smooth_noise(size, 16)
    base = np.array(base, np.float32)
    accent = np.array(accent, np.float32)
    if kind == 'waves':
        t = 0.5 + 0.5 * np.sin((x * 3 + y * 2) * 2 * math.pi + n1 * 4)
        mix = 0.35 * t + 0.25 * n2
    elif kind == 'dunes':
        t = 0.5 + 0.5 * np.sin((x + 0.3 * y) * 4 * math.pi + n1 * 3)
        mix = 0.5 * t ** 3 + 0.15 * n2
    elif kind == 'snow':
        mix = 0.3 * n1 + 0.2 * n2
    elif kind == 'marsh':
        mix = np.clip((n1 - 0.45) * 4, 0, 1) * 0.8 + 0.1 * n2
    else:
        mix = 0.35 * n1 + 0.35 * n2
    # a gentle light from the top left over the whole tile
    light = 1.08 - 0.16 * (x + y) / 2
    rgb = (base[None, None] * (1 - mix[..., None]) + accent[None, None] * mix[..., None]) * light[..., None]
    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), 'RGB')
    d = ImageDraw.Draw(img, 'RGBA')
    k = size / 128
    if kind in ('grass', 'scrub'):
        for _ in range(int(90 * (0.6 if kind == 'scrub' else 1))):
            px, py = RNG.random() * size, RNG.random() * size
            h = (6 + RNG.random() * 8) * k
            lean = (RNG.random() - 0.5) * 6 * k
            shade = tuple(int(c * (0.7 + 0.4 * RNG.random())) for c in accent) + (200,)
            d.line([(px, py), (px + lean, py - h)], fill=shade, width=max(1, int(1.5 * k)))
        if kind == 'scrub':
            for _ in range(10):
                px, py, r = RNG.random() * size, RNG.random() * size, (5 + RNG.random() * 6) * k
                d.ellipse([px - r, py - r * 0.7, px + r, py + r * 0.7], fill=(70, 100, 40, 220))
    elif kind == 'waves':
        for _ in range(14):
            px, py = RNG.random() * size, RNG.random() * size
            w = (10 + RNG.random() * 16) * k
            d.arc([px - w, py - w / 3, px + w, py + w / 3], 200, 340, fill=(255, 255, 255, 120), width=max(1, int(2 * k)))
    elif kind == 'snow':
        for _ in range(40):
            px, py, r = RNG.random() * size, RNG.random() * size, (1 + RNG.random() * 2) * k
            d.ellipse([px - r, py - r, px + r, py + r], fill=(255, 255, 255, 180))
    elif kind == 'marsh':
        for _ in range(30):
            px, py = RNG.random() * size, RNG.random() * size
            d.line([(px, py), (px, py - 10 * k)], fill=(40, 80, 40, 220), width=max(1, int(2 * k)))
    return img


def caravel(w, h, s):
    img = Image.new('RGBA', (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    W, H = w * s, h * s
    # hull
    hull = [(0.05 * W, 0.66 * H), (0.95 * W, 0.62 * H), (0.82 * W, 0.86 * H), (0.18 * W, 0.88 * H)]
    d.polygon(hull, fill=(110, 62, 30, 255), outline=(50, 25, 10, 255))
    d.line([(0.12 * W, 0.72 * H), (0.88 * W, 0.69 * H)], fill=(220, 180, 60, 255), width=max(1, s // 2))
    # masts and sails (gradients drawn as strips)
    for mx, top, sail_w in ((0.38, 0.06, 0.26), (0.68, 0.16, 0.22)):
        d.line([(mx * W, top * H), (mx * W, 0.68 * H)], fill=(70, 40, 20, 255), width=max(1, s // 2))
        x0, x1 = (mx - sail_w / 2) * W, (mx + sail_w / 2) * W
        y0, y1 = (top + 0.06) * H, 0.58 * H
        steps = int(y1 - y0)
        for i in range(steps):
            t = i / max(1, steps - 1)
            bulge = math.sin(t * math.pi) * 0.06 * W
            c = (int(250 - 40 * t), int(245 - 45 * t), int(230 - 60 * t), 255)
            d.line([(x0 - bulge, y0 + i), (x1 + bulge, y0 + i)], fill=c)
        d.polygon([(x0 + 0.3 * (x1 - x0), y0 + 0.3 * (y1 - y0)), (x1 - 0.3 * (x1 - x0), y0 + 0.3 * (y1 - y0)),
                   ((x0 + x1) / 2, y0 + 0.7 * (y1 - y0))], fill=(200, 30, 40, 255))
    # pennant
    d.polygon([(0.38 * W, 0.06 * H), (0.6 * W, 0.09 * H), (0.38 * W, 0.12 * H)], fill=(230, 40, 40, 255))
    return img.filter(ImageFilter.SMOOTH)


def figure(w, h, s, coat, mounted=False):
    img = Image.new('RGBA', (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    W, H = w * s, h * s
    cx = W / 2
    if mounted:
        d.ellipse([0.08 * W, 0.45 * H, 0.92 * W, 0.75 * H], fill=(120, 80, 45, 255))
        for lx in (0.2, 0.35, 0.65, 0.8):
            d.line([(lx * W, 0.7 * H), (lx * W, 0.98 * H)], fill=(90, 60, 35, 255), width=max(2, s))
        d.ellipse([0.78 * W, 0.32 * H, 1.0 * W, 0.52 * H], fill=(120, 80, 45, 255))
        cx = 0.45 * W
    # legs, coat (a vertical gradient), head with a hat
    d.rectangle([cx - 0.18 * W, 0.62 * H, cx - 0.04 * W, 0.98 * H], fill=(60, 50, 40, 255))
    d.rectangle([cx + 0.04 * W, 0.62 * H, cx + 0.18 * W, 0.98 * H], fill=(60, 50, 40, 255))
    top, bottom = 0.28 * H, 0.66 * H
    for i in range(int(bottom - top)):
        t = i / (bottom - top)
        c = tuple(int(v * (1.15 - 0.4 * t)) for v in coat) + (255,)
        half = (0.26 + 0.08 * t) * W
        d.line([(cx - half, top + i), (cx + half, top + i)], fill=c)
    d.ellipse([cx - 0.2 * W, 0.08 * H, cx + 0.2 * W, 0.3 * H], fill=(235, 190, 150, 255))
    d.rectangle([cx - 0.32 * W, 0.06 * H, cx + 0.32 * W, 0.1 * H], fill=(40, 30, 25, 255))
    d.rectangle([cx - 0.18 * W, 0.0, cx + 0.18 * W, 0.08 * H], fill=(40, 30, 25, 255))
    return img.filter(ImageFilter.SMOOTH)


def picture(w, h, title):
    """A seascape at dawn: sky and sea gradients, a sun with a glow, layered hills, a ship, and the
    title in fine type: obviously no 256-colour picture."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    horizon = h * 0.58
    t = np.clip(y / horizon, 0, 1)
    sky = np.stack([40 + 200 * t ** 1.5, 60 + 140 * t ** 1.2, 120 + 60 * t], -1)
    sun_x, sun_y = w * 0.68, horizon - h * 0.06
    dist = np.hypot(x - sun_x, y - sun_y) / h
    glow = np.exp(-dist * 6)[..., None]
    sky = sky * (1 - glow * 0.6) + np.array([255, 220, 150]) * glow * 0.6
    sea_t = np.clip((y - horizon) / (h - horizon), 0, 1)
    ripple = 0.5 + 0.5 * np.sin(x / w * 120 * (0.3 + sea_t) + y / h * 400)
    sea = np.stack([20 + 40 * (1 - sea_t), 50 + 60 * (1 - sea_t), 90 + 60 * (1 - sea_t)], -1)
    sea += (ripple * (1 - sea_t) * 30)[..., None]
    path = np.exp(-np.abs(x - sun_x) / (w * 0.03 + sea_t * w * 0.05)) * (y > horizon)
    sea += (path * ripple * 120)[..., None] * np.array([1.0, 0.85, 0.6])
    rgb = np.where((y < horizon)[..., None], sky, sea)
    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    d = ImageDraw.Draw(img, 'RGBA')
    d.ellipse([sun_x - h * 0.05, sun_y - h * 0.05, sun_x + h * 0.05, sun_y + h * 0.05], fill=(255, 240, 200, 255))
    for layer, (colour, height) in enumerate([((70, 80, 110), 0.07), ((40, 55, 70), 0.045)]):
        pts = [(0, horizon)]
        for i in range(0, 41):
            px = i / 40 * w * 0.55
            py = horizon - h * height * (0.5 + 0.5 * math.sin(i * 0.7 + layer * 2) * math.cos(i * 0.23))
            pts.append((px, py))
        pts.append((w * 0.55, horizon))
        d.polygon(pts, fill=colour + (255,))
    ship = caravel(13, 16, max(4, w // 160)).resize((int(h * 0.18 * 13 / 16), int(h * 0.18)), Image.LANCZOS)
    img.alpha_composite(ship, (int(w * 0.36), int(horizon - ship.height * 0.8)))
    font = None
    for path in ('/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf', '/usr/share/fonts/TTF/DejaVuSerif-Bold.ttf'):
        if os.path.exists(path):
            font = ImageFont.truetype(path, int(h * 0.06))
            small = ImageFont.truetype(path, int(h * 0.022))
            break
    if font:
        d.text((w * 0.05 + 4, h * 0.08 + 4), title, font=font, fill=(0, 0, 0, 140))
        d.text((w * 0.05, h * 0.08), title, font=font, fill=(255, 245, 220, 255))
        d.text((w * 0.05, h * 0.16), 'HD layer demonstration art: gradients, vector shapes, full colour', font=small,
               fill=(255, 255, 255, 220))
    return img.convert('RGB')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('out', nargs='?', default=os.path.join(REPO, 'build', 'hd-demo'))
    parser.add_argument('--scale', type=int, default=8)
    args = parser.parse_args()
    s = args.scale
    os.makedirs(os.path.join(args.out, 'sprites', 'TERRAIN'), exist_ok=True)
    os.makedirs(os.path.join(args.out, 'sprites', 'ICONS'), exist_ok=True)
    os.makedirs(os.path.join(args.out, 'pictures'), exist_ok=True)
    for i, (name, base, accent, kind) in enumerate(TERRAINS):
        terrain_tile(base, accent, kind, 16 * s).save(os.path.join(args.out, 'sprites', 'TERRAIN', '%03d.png' % i))
    caravel(13, 16, s).save(os.path.join(args.out, 'sprites', 'ICONS', '005.png'))
    for index, w, coat, mounted in ((66, 8, (60, 90, 160), False), (73, 7, (150, 60, 50), False),
                                    (74, 8, (70, 120, 60), False), (75, 13, (140, 110, 60), True),
                                    (76, 14, (170, 40, 40), True), (77, 7, (90, 90, 150), False)):
        figure(w, 16, s, coat, mounted).save(os.path.join(args.out, 'sprites', 'ICONS', '%03d.png' % index))
    # the colonists on the map and in the colonies (ICONS 81-108): figures in coats of many colours
    for k, index in enumerate(range(81, 109)):
        hue = k / 28.0
        coat = tuple(int(90 + 110 * (0.5 + 0.5 * math.sin(2 * math.pi * (hue + j / 3)))) for j in range(3))
        figure(8, 16, s, coat).save(os.path.join(args.out, 'sprites', 'ICONS', '%03d.png' % index))
    # the other ships (merchantman, galleon, privateer, frigate, man-o-war): the caravel's drawing
    for index, w in ((6, 13), (7, 14), (14, 13), (15, 13), (127, 14)):
        caravel(w, 16, s).save(os.path.join(args.out, 'sprites', 'ICONS', '%03d.png' % index))
    picture(320 * s, 200 * s, 'reCol').save(os.path.join(args.out, 'pictures', 'OPENMENU.png'))
    picture(320 * s, 200 * s, 'Choose your difficulty').save(os.path.join(args.out, 'pictures', 'DIFFICUL.png'))
    print('HD demo art in %s (%dx)' % (args.out, s))


if __name__ == '__main__':
    main()
