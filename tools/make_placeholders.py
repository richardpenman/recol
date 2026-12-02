"""The free asset pack's placeholders: make_placeholders.py [--only palette,pictures,sprites,fonts] [--force]

Writes into assets/ (docs/ASSETS.md) a complete, entirely original placeholder for every picture,
sprite and font the game uses, at the sizes of assets/layout.txt: flat shapes, short labels and
one colour per category (terrain by type, goods by kind, nations by their colours ...), so the
game can be played without the original. Nothing is read from the original artwork: only the
sizes and counts of assets/layout.txt and the descriptions of tools/art_catalog.py.

  assets/palette/VICEROY.gpl      the placeholder palette (designed here)
  assets/pictures/NAME.png        each picture (indexed, the pack palette)
  assets/sprites/NAME/nnn.png     each sprite (indexed, colour 253 transparent)
  assets/fonts/NAME.png           each font without a recipe (fonts/NAME.txt: tools/make_font.py)

Files already in the pack are kept unless --force (real art replaces placeholders one by one:
tools/import_art.py), except that placeholders are recognised by assets/placeholders.txt, the list
of what this tool wrote, which it keeps up to date."""
import argparse
import colorsys
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw  # noqa: E402

import art_catalog  # noqa: E402
import packlib  # noqa: E402
from placeholder_glyphs import GLYPHS_3X5, GLYPHS_5X7  # noqa: E402

KEY = (255, 0, 255)         # drawn as transparent
MASKC = (0, 0, 0)           # drawn as colour 0 (the map's see-through colour)


# ---- the palette ----

def make_palette():
    """256 colours: 0 black (the mask), 1-15 the 16 classic PC colours, 16-31 greys, 32-151 15 hues in
    8 shades, 152-251 10 earthy and extra ramps in 10 shades (the colours a picture may replace with
    its own), 252-255 dark brown, the transparent colour, parchment, white. Flags as the game's
    palette has them: 5 for the shared colours (0-151, 252-255), 0 for the free ones."""
    ega = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0), (170, 0, 170), (170, 85, 0),
           (170, 170, 170), (85, 85, 85), (85, 85, 255), (85, 255, 85), (85, 255, 255), (255, 85, 85),
           (255, 85, 255), (255, 255, 85), (255, 255, 255)]
    colours = list(ega)
    colours += [(int(i * 255 / 15),) * 3 for i in range(16)]
    hues = [0, 25, 50, 75, 110, 140, 170, 185, 200, 220, 240, 270, 310, 30, 35]
    sats = [0.75] * 13 + [0.55, 0.35]
    for h, s in zip(hues, sats):
        for k in range(8):
            v = 0.18 + 0.82 * (k + 1) / 8
            l_s = s if k < 6 else s * (0.7 if k == 6 else 0.45)
            colours.append(tuple(int(c * 255) for c in colorsys.hsv_to_rgb(h / 360, l_s, v)))
    earth = [(30, 0.6), (20, 0.5), (45, 0.45), (90, 0.45), (200, 0.55), (210, 0.25), (345, 0.55), (48, 0.8),
             (28, 0.35), (60, 0.12)]
    for h, s in earth:
        for k in range(10):
            v = 0.12 + 0.88 * (k + 1) / 10
            colours.append(tuple(int(c * 255) for c in colorsys.hsv_to_rgb(h / 360, s, v)))
    colours += [(60, 35, 15), (255, 0, 255), (240, 225, 180), (255, 255, 255)]
    assert len(colours) == 256
    flags = [5 if i < 152 or i >= 252 else 0 for i in range(256)]
    return colours, flags


# ---- drawing ----

def text_size(text, glyphs, scale=1):
    w = sum(len(glyphs.get(c, glyphs['?'])[0]) + 1 for c in text) - 1 if text else 0
    return max(w, 0) * scale, len(glyphs['A']) * scale


def draw_text(d, x, y, text, colour, glyphs=GLYPHS_3X5, scale=1, outline=None):
    if outline is not None:
        for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            draw_text(d, x + dx, y + dy, text, outline, glyphs, scale)
    for c in text:
        g = glyphs.get(c, glyphs['?'])
        for row, line in enumerate(g):
            for col, ch in enumerate(line):
                if ch == '#':
                    d.rectangle([x + col * scale, y + row * scale, x + col * scale + scale - 1,
                                 y + row * scale + scale - 1], fill=colour)
        x += (len(g[0]) + 1) * scale


def fit_label(label, width, glyphs=GLYPHS_3X5):
    while label and text_size(label, glyphs)[0] > width:
        label = label[:-1]
    return label


def centered_label(d, w, h, label, colour, outline=None, glyphs=GLYPHS_3X5, y=None):
    label = fit_label(label, w - (2 if outline is not None else 0), glyphs)
    tw, th = text_size(label, glyphs)
    if label:
        draw_text(d, (w - tw) // 2, (h - th) // 2 if y is None else y, label, colour, glyphs, outline=outline)


def wrap(text, width, glyphs, scale=1):
    lines, line = [], ''
    for word in text.split():
        trial = (line + ' ' + word).strip()
        if text_size(trial, glyphs, scale)[0] <= width:
            line = trial
        else:
            if line:
                lines.append(line)
            line = word
    if line:
        lines.append(line)
    return lines


def shade(c, f):
    return tuple(max(0, min(255, int(v * f))) for v in c)


def mix(a, b, t):
    return tuple(int(x + (y - x) * t) for x, y in zip(a, b))


def noise(i, x, y):
    return (x * 73856093 ^ y * 19349663 ^ i * 83492791) & 0xff


# ---- sprites by category ----

UNIT_COLOURS = {'unit': (70, 110, 170), 'native': (170, 90, 50), 'ship': (120, 80, 40)}
JOB_GROUP_COLOURS = [(90, 160, 60)] * 4 + [(120, 80, 40), (100, 130, 50), (120, 120, 130), (190, 190, 200),
                                            (60, 130, 190)] + [(170, 100, 60)] * 7 + [(240, 240, 240), (60, 60, 140),
                                                                                         (150, 60, 150)]
NATION_RGB = [n[2] for n in art_catalog.NATIONS]


def figure(d, w, h, body, label, mounted=False, armed=False):
    head = (230, 190, 150)
    if mounted:
        horse = (150, 100, 60)
        d.rectangle([1, h - 9, w - 2, h - 5], fill=horse)
        for x in (2, w - 4):
            d.rectangle([x, h - 5, x + 1, h - 1], fill=shade(horse, 0.7))
        d.rectangle([w - 3, h - 12, w - 1, h - 8], fill=horse)
        bx = w // 2 - 2
        d.rectangle([bx, h - 14, bx + 3, h - 9], fill=body)
        d.ellipse([bx, h - 17, bx + 3, h - 14], fill=head)
    else:
        cx = w // 2
        d.ellipse([cx - 2, 0, cx + 1, 3], fill=head)
        d.rectangle([cx - 3, 4, cx + 2, h - 5], fill=body)
        d.rectangle([cx - 3, h - 4, cx - 2, h - 1], fill=shade(body, 0.6))
        d.rectangle([cx + 1, h - 4, cx + 2, h - 1], fill=shade(body, 0.6))
    if armed:
        d.line([w - 1, 2, w - 1, h - 3], fill=(90, 60, 30))
    if label:
        lab = fit_label(label, w)
        tw, th = text_size(lab, GLYPHS_3X5)
        draw_text(d, (w - tw) // 2, 5 if not mounted else 1, lab, (255, 255, 255), outline=None)


def ship(d, w, h, label, colour=(120, 80, 40), sail=(240, 240, 230)):
    d.polygon([(0, h - 6), (w - 1, h - 6), (w - 3, h - 1), (2, h - 1)], fill=colour)
    d.line([w // 2, 1, w // 2, h - 6], fill=(80, 50, 20))
    d.rectangle([2, 2, w - 3, h - 8], fill=sail)
    centered_label(d, w, h - 6, label, (40, 40, 40))


def building(d, w, h, colour, label, dark=False):
    wall = colour
    roof = shade(colour, 0.6)
    top = max(2, h // 3)
    d.rectangle([1, top, w - 2, h - 1], fill=wall, outline=shade(wall, 0.5))
    d.polygon([(0, top), (w // 2, 0), (w - 1, top)], fill=roof)
    for x in range(4, w - 4, 7):
        d.rectangle([x, top + 3, x + 2, top + 5], fill=(60, 50, 40))
    centered_label(d, w, h, label, (255, 255, 255), outline=(40, 30, 20), y=top + (h - top) // 2 - 2)


def portrait(d, w, h, bg, coat, label):
    d.rectangle([0, 0, w - 1, h - 1], fill=bg, outline=shade(bg, 0.5))
    hr = max(3, min(w, h) // 5)
    cx, cy = w // 2, h // 3
    d.rectangle([max(1, cx - 2 * hr), cy + hr, min(w - 2, cx + 2 * hr), h - 2], fill=coat)
    d.ellipse([cx - hr, cy - hr, cx + hr, cy + hr], fill=(225, 185, 145))
    lines = wrap(label, w - 4, GLYPHS_3X5)
    y = h - 2 - 6 * len(lines)
    for line in lines:
        tw, _ = text_size(line, GLYPHS_3X5)
        draw_text(d, (w - tw) // 2, y, line, (255, 255, 255), outline=(20, 20, 20))
        y += 6


def mask_dots(d, w, h, side):
    """Colour 0 in a band along the side, densest at the edge."""
    for y in range(h):
        for x in range(w):
            dist = {0: y, 1: w - 1 - x, 2: h - 1 - y, 3: x}[side]
            if dist < 2 or (dist < 4 and (x + y) % 2 == 0) or (dist < 6 and (x + 2 * y) % 4 == 0):
                d.point((x, y), fill=MASKC)


def coast_quarter(d, corner, land):
    """An 8x8 quarter: colour 0 where water shows, a beach line, transparent where the land stays."""
    vertical_bit, horizontal_bit = [(1, 4), (4, 1), (1, 4), (4, 1)][corner]
    land_v, land_h, diag = land & vertical_bit, land & horizontal_bit, land & 2
    sand = (230, 210, 150)
    for y in range(8):
        for x in range(8):
            u = x if corner in (0, 3) else 7 - x      # from the vertical outer edge
            v = y if corner in (0, 1) else 7 - y      # from the horizontal outer edge
            reach = 99
            if land_v:
                reach = min(reach, u)
            if land_h:
                reach = min(reach, v)
            if diag:
                reach = min(reach, (u + v) // 2 + 1)
            if land_v and land_h:
                reach = min(reach, max(0, min(u, v) - 1))
            if reach < 3:
                continue
            d.point((x, y), fill=sand if reach == 3 else MASKC)


def bay(d, w, h, corner):
    """Land around one corner (0 NW, 1 NE, 2 SW, 3 SE): colour 0 elsewhere, a beach between."""
    sx, sy = (0, 0) if corner == 0 else (w - 1, 0) if corner == 1 else (0, h - 1) if corner == 2 else (w - 1, h - 1)
    for y in range(h):
        for x in range(w):
            u, v = abs(x - sx), abs(y - sy)
            r = max(u, v) if min(u, v) > 3 else min(u, v)
            r = (u * u + v * v) ** 0.5 if u < 12 and v < 12 else 99
            if min(u, v) < 3 or r < 11:
                inside = min(u, v) < 3 or r < 10
                d.point((x, y), fill=None if inside and min(u, v) < 2 or r < 9 else (230, 210, 150))
            else:
                d.point((x, y), fill=MASKC)


def river(d, w, h, sides, width, colour=(50, 110, 210)):
    cx, cy = w // 2, h // 2
    ends = {8: (cx, 0), 1: (w - 1, cy), 4: (cx, h - 1), 2: (0, cy)}
    for bit, end in ends.items():
        if sides & bit:
            d.line([cx, cy, end[0], end[1]], fill=colour, width=width)
    d.ellipse([cx - width // 2, cy - width // 2, cx + width // 2, cy + width // 2], fill=colour)


def joined(d, w, h, sides, shape, colour):
    shape(d, w // 2, h // 2, colour, 1.0)
    for bit, (x, y) in {8: (w // 2, 2), 1: (w - 3, h // 2), 4: (w // 2, h - 3), 2: (2, h // 2)}.items():
        if sides & bit:
            shape(d, x, y, colour, 0.6)


def mountain(d, x, y, colour, s):
    r = int(7 * s)
    d.polygon([(x - r, y + r // 2 + 2), (x, y - r + 2), (x + r, y + r // 2 + 2)], fill=colour, outline=shade(colour, 0.6))
    d.polygon([(x - r // 3, y - r // 3 + 2), (x, y - r + 2), (x + r // 3, y - r // 3 + 2)], fill=(245, 245, 250))


def hill(d, x, y, colour, s):
    r = int(6 * s)
    d.pieslice([x - r, y - r + 3, x + r, y + r + 3], 180, 360, fill=colour, outline=shade(colour, 0.6))


def tree(d, x, y, colour, s):
    r = int(4 * s) + 1
    d.ellipse([x - r, y - r, x + r, y + r], fill=colour, outline=shade(colour, 0.6))
    d.ellipse([x - r // 2 - 2, y - r // 2 - 3, x + r // 2 - 2, y + r // 2 - 3], fill=shade(colour, 1.3))


def terrain_tile(d, w, h, base, index, label=''):
    d.rectangle([0, 0, w - 1, h - 1], fill=base)
    for y in range(h):
        for x in range(w):
            n = noise(index, x, y)
            if n < 28:
                d.point((x, y), fill=shade(base, 0.8))
            elif n > 236:
                d.point((x, y), fill=shade(base, 1.15))
    if label:
        tw, th = text_size(label[0], GLYPHS_3X5)
        draw_text(d, (w - tw) // 2, (h - th) // 2, label[0], shade(base, 0.72))


def make_sprite(entry, out_path):
    w, h, name, i = entry['width'], entry['height'], entry['name'], entry['index']
    if w == 0 or h == 0:
        return False
    im = Image.new('RGB', (w, h), KEY)
    d = ImageDraw.Draw(im)
    cat, label = entry['category'], entry['label']
    if cat == 'unused' or name in ('MPSLOGO', 'MPSNAME'):
        pass
    elif name == 'TERRAIN':
        if i < 8:
            terrain_tile(d, w, h, art_catalog.TERRAINS[i][2], i, art_catalog.TERRAINS[i][1])
        else:
            base = {8: (190, 170, 90), 9: (235, 240, 250), 10: (40, 90, 190), 11: (25, 55, 140)}[i]
            terrain_tile(d, w, h, base, i, label if i < 10 else '')
            if i >= 10:
                for y in range(3, h, 5):
                    x0 = (y * 3) % 7
                    d.line([x0, y, x0 + 3, y], fill=shade(base, 1.4))
    elif name == 'PHYS0':
        if i < 16:
            river(d, w, h, i, 3)
        elif i < 32:
            river(d, w, h, i - 16, 1)
        elif i < 48:
            joined(d, w, h, i - 32, mountain, (140, 130, 120))
        elif i < 64:
            joined(d, w, h, i - 48, hill, (150, 120, 70))
        elif i < 80:
            sides = i - 64
            colour = (30, 110, 40)
            for x, y in ((5, 6), (11, 5), (8, 10), (4, 12), (12, 11)):
                tree(d, x, y, colour, 0.6)
            for bit, (x, y) in {8: (8, 1), 1: (14, 8), 4: (8, 14), 2: (1, 8)}.items():
                if sides & bit:
                    tree(d, x, y, colour, 0.5)
        elif i < 89:
            c = (120, 80, 40)
            if i == 80:
                d.rectangle([6, 6, 9, 9], fill=c)
            else:
                dx, dy = [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)][i - 81]
                d.line([8, 8, 8 + dx * 8, 8 + dy * 8], fill=c, width=2)
        elif i < 103:
            letter = art_catalog.RESOURCES[i - 89].split()[-1][0].upper()
            if 'prime' in art_catalog.RESOURCES[i - 89]:
                letter = art_catalog.RESOURCES[i - 89].split()[1][0].upper()
            d.ellipse([3, 3, 12, 12], fill=(250, 220, 60), outline=(120, 90, 20))
            centered_label(d, w, h, letter, (90, 50, 10))
        elif i == 103:
            d.rectangle([3, 4, 12, 13], fill=(170, 160, 140), outline=(90, 80, 70))
            centered_label(d, w, h, '?', (200, 30, 30))
        elif i < 108:
            mask_dots(d, w, h, i - 104)
        elif i < 140:
            coast_quarter(d, (i - 108) % 4, (i - 108) // 4)
        elif i < 148:
            side = (i - 140) % 4
            river(d, w, h, (8, 1, 4, 2)[side], 3 if i < 144 else 1)
        elif i == 148:
            terrain_tile(d, w, h, (25, 25, 45), 148)
        elif i == 149:
            for k in range(-16, 16, 4):
                d.line([k, 15, k + 15, 0], fill=(110, 75, 40))
        else:
            bay(d, w, h, i - 150)
    elif cat in ('goods',) and name == 'ICONS':
        if 22 <= i < 54:
            g = art_catalog.GOODS[(i - 22) % 16]
            c = g[2]
            if i < 38:
                d.rectangle([0, 1, w - 1, h - 2], fill=c, outline=shade(c, 0.5))
            else:
                d.rectangle([1, 2, w - 2, h - 3], fill=mix(c, (255, 255, 255), 0.5), outline=shade(c, 0.6))
            dark = sum(c) > 450
            centered_label(d, w, h, g[1][0] if w < 8 else g[1], (30, 30, 30) if dark else (255, 255, 255))
        else:
            c = {54: (150, 110, 60), 56: (250, 250, 250), 57: (230, 190, 40)}[i]
            d.ellipse([0, 1, w - 1, h - 2], fill=c, outline=shade(c, 0.5))
            centered_label(d, w, h, label[:1], (40, 40, 40))
    elif cat in ('unit', 'native'):
        body = UNIT_COLOURS[cat]
        if name == 'ICONS' and 81 <= i < 109:
            body = JOB_GROUP_COLOURS[i - 81] if i - 81 < len(JOB_GROUP_COLOURS) else body
        if i in (125, 126):
            body = (200, 40, 40)
        if i in (128, 129):
            body = (40, 60, 150)
        if i in (8, 9, 16, 65):
            c = {8: (230, 220, 190), 9: (80, 80, 80), 16: (240, 200, 40), 65: (110, 90, 80)}[i]
            d.rectangle([1, h - 9, w - 2, h - 3], fill=c, outline=shade(c, 0.5))
            d.ellipse([2, h - 4, 5, h - 1], fill=(60, 40, 20))
            d.ellipse([w - 6, h - 4, w - 3, h - 1], fill=(60, 40, 20))
            centered_label(d, w, h - 6, label, (255, 255, 255) if i != 8 else (40, 40, 40))
        else:
            figure(d, w, h, body, label if w >= 7 else label[:1], mounted=w >= 13,
                   armed='soldier' in entry['what'] or 'armed' in entry['what'] or 'dragoon' in entry['what'])
    elif cat == 'ship':
        ship(d, w, h, label, (200, 40, 40) if i == 127 else (120, 80, 40))
    elif cat == 'colony':
        walls = [(120, 90, 50), (150, 110, 60), (140, 140, 150), None][i]
        for x in (2, 8, 14):
            d.rectangle([x, 7, x + 4, 12], fill=(220, 200, 160))
            d.polygon([(x - 1, 7), (x + 2, 4), (x + 5, 7)], fill=(170, 60, 40))
        if walls:
            d.rectangle([0, 3, w - 1, h - 1], outline=walls, width=2 if i else 1)
        d.line([10, 0, 10, 4], fill=(60, 40, 20))
        d.rectangle([11, 0, 14, 2], fill=(255, 255, 255))
    elif cat == 'village':
        c = (180, 120, 70)
        if i == 10:
            for x in (2, 9, 15):
                d.polygon([(x - 3, 14), (x, 6), (x + 3, 14)], fill=(220, 200, 160), outline=c)
        elif i == 11:
            for x in (1, 8, 14):
                d.rectangle([x, 8, x + 5, 14], fill=(170, 130, 80), outline=(90, 60, 30))
        elif i == 12:
            for k in range(4):
                d.rectangle([3 + 2 * k, 14 - 3 * k, w - 4 - 2 * k, 15 - 3 * k], fill=(200, 180, 140), outline=(120, 100, 70))
        else:
            for x in (1, 8, 14):
                d.rectangle([x, 7, x + 5, 14], fill=(160, 160, 160), outline=(90, 90, 90))
    elif cat == 'building':
        if i < len(art_catalog.BUILDINGS) or i >= 42:
            colour = (180, 150, 110)
            if i in (42, 43, 44, 45):
                d.rectangle([1, h - 6, w - 2, h - 1], fill=(110, 150, 70))
                centered_label(d, w, h, 'LOT', (60, 90, 40), y=h - 6)
            else:
                building(d, w, h, colour, label)
        if name == 'BDARK':
            im = im.point(lambda v: v)  # darkened below
    elif cat == 'portrait':
        bg, coat, lab = (110, 90, 70), (80, 60, 50), entry['label']
        what = entry['what']
        for (nation, _, rgb), code in zip(art_catalog.NATIONS, ('ENGLND', 'FRANCE', 'SPAIN', 'DUTCH')):
            if name.startswith(code):
                coat, lab = rgb, nation
        if name.startswith('IND'):
            t = int(name[3])
            bg, coat, lab = (150, 110, 70), (170, 90, 50), '%s %d' % (art_catalog.TRIBES[t], int(name[5]))
        if name.startswith('CC-'):
            lab = art_catalog.FATHERS[int(name[3:])]
            bg = (120, 110, 90)
        if name.startswith('KING'):
            coat, lab = (120, 30, 120), {'KING': 'King', 'KING1': 'King', 'KING2': 'King %d' % (i + 1),
                                         'KINGWIN': 'King lost', 'KINGLOSE': 'King won'}[name]
        if name.startswith('MSS') or name.startswith('MYR'):
            lab = name
        portrait(d, w, h, bg, coat, lab)
        del what
    elif cat in ('woodcut', 'score'):
        c = (205, 185, 140)
        d.rectangle([0, 0, w - 1, h - 1], fill=c, outline=(70, 50, 30), width=2)
        lines = wrap(entry['what'].split(': ')[-1].split(' (')[0], w - 8, GLYPHS_5X7)
        y = 6
        draw_text(d, 5, h - 12, label, (70, 50, 30), GLYPHS_5X7)
        for line in lines[: max(1, (h - 20) // 10)]:
            draw_text(d, 5, y, line, (70, 50, 30), GLYPHS_5X7)
            y += 10
    elif cat == 'letter':
        ink = (40, 25, 15)
        if name == 'DEC-SQIG':
            pts = [(x, h // 2 + int((h // 3) * ((x * 7 // max(1, w)) % 2 * 2 - 1) * 0.5)) for x in range(0, w, max(1, w // 7))]
            if len(pts) > 1:
                d.line(pts, fill=ink, width=1)
        else:
            g = GLYPHS_5X7[label]
            rows = len([r for r in g if '#' in r]) if label.isupper() else 9
            scale = max(1, min(w // (len(g[0]) + 1), h // max(rows, 1)))
            tw, th = text_size(label, GLYPHS_5X7, scale)
            draw_text(d, (w - tw) // 2, max(0, (h - 7 * scale) // 2), label, ink, GLYPHS_5X7, scale)
            if i % 2:
                d.line([0, h - 1, min(w - 1, i), h - 1], fill=ink)
    elif cat == 'animation':
        c = (60, 60, 90) if name != 'WIN-FWRK' else (250, 200, 60)
        if name == 'WIN-FWRK':
            r = 2 + (i % 8) * min(w, h) // 18
            cx, cy = w // 2, h // 2
            for k in range(8):
                import math
                a = k * math.pi / 4
                d.line([cx, cy, cx + int(r * math.cos(a)), cy + int(r * math.sin(a))], fill=c)
        else:
            d.rectangle([0, 0, w - 1, h - 1], outline=c)
            lab = '%s %d' % (name, i)
            centered_label(d, w, h, lab, (255, 255, 255), outline=(20, 20, 20))
    elif name == 'WIN':
        d.rectangle([0, 0, w - 1, h - 1], fill=(30, 40, 90))
        centered_label(d, w, h, 'INDEPENDENCE', (250, 220, 80), glyphs=GLYPHS_5X7)
    elif name == 'CURSOR':
        d.polygon([(0, 0), (0, 12), (3, 9), (6, 15), (8, 14), (5, 8), (10, 8)], fill=(255, 255, 255), outline=(30, 30, 30))
    elif name == 'OPENLOGO':
        d.rectangle([0, 0, w - 1, h - 1], fill=(60, 40, 20), outline=(200, 160, 60), width=2)
        centered_label(d, w, h, 'reCol', (250, 220, 120), glyphs=GLYPHS_5X7)
    elif name == 'OPENTILE':
        d.rectangle([0, 0, w - 1, h - 1], fill=(40, 60, 90))
        for y in range(h):
            for x in range(w):
                if noise(5, x, y) < 24:
                    d.point((x, y), fill=(55, 80, 115))
    elif name == 'WOODTILE':
        d.rectangle([0, 0, w - 1, h - 1], fill=(130, 85, 45))
        for y in range(0, h, 6):
            d.line([0, y, w - 1, y], fill=(95, 60, 30))
        for y in range(h):
            for x in range(w):
                if noise(7, x, y) < 20:
                    d.point((x, y), fill=(150, 100, 55))
    elif name == 'PARCH':
        d.rectangle([0, 0, w - 1, h - 1], fill=(235, 220, 175))
        for y in range(h):
            for x in range(w):
                if noise(9, x, y) < 18:
                    d.point((x, y), fill=(215, 195, 150))
    elif name == 'WOODFRAM':
        d.rectangle([0, 0, w - 1, h - 1], outline=(120, 80, 40), width=8)
        d.rectangle([0, 0, w - 1, h - 1], outline=(70, 45, 20), width=1)
        d.rectangle([7, 7, w - 8, h - 8], outline=(70, 45, 20), width=1)
    elif name == 'NAMEPLAT':
        d.rectangle([0, 0, w - 1, h - 1], fill=(200, 170, 90))
        d.line([0, 0, w - 1, 0], fill=(240, 220, 150))
        d.line([0, h - 1, w - 1, h - 1], fill=(120, 90, 40))
        if i == 0:
            d.line([0, 0, 0, h - 1], fill=(120, 90, 40))
        if i == 2:
            d.line([w - 1, 0, w - 1, h - 1], fill=(120, 90, 40))
    elif cat == 'ui':
        red, white = (220, 30, 30), (255, 255, 255)
        if name == 'ICONS' and 18 <= i <= 21:
            d.rectangle([0, 0, w - 1, h - 1], outline=white)
        elif i == 17:
            d.polygon([(8, 0), (10, 6), (16, 8), (10, 10), (8, 16), (6, 10), (0, 8), (6, 6)], fill=(250, 220, 60))
        elif i == 55:
            d.line([0, 1, w - 1, h - 2], fill=red, width=2)
            d.line([w - 1, 1, 0, h - 2], fill=red, width=2)
        elif i == 63:
            d.rectangle([0, 0, w - 1, h - 1], outline=red, width=2)
        elif i == 64:
            d.ellipse([1, 1, w - 2, h - 2], outline=red, width=2)
            d.line([4, 4, w - 5, h - 5], fill=red, width=2)
        elif i in (118, 119, 120, 121, 130):
            c = NATION_RGB[i - 118] if i != 130 else (40, 60, 150)
            d.rectangle([0, 0, w - 1, h - 1], fill=c, outline=shade(c, 0.5))
        elif i == 122:
            d.rectangle([0, 0, w - 1, h - 1], outline=(150, 120, 70))
            d.line([0, 0, w - 1, h - 1], fill=(150, 120, 70))
        elif i == 123:
            for y in range(h):
                d.line([0, y, w - 1, y], fill=(200, 40, 40) if y % 2 == 0 else white)
            d.rectangle([0, 0, w // 2, h // 2], fill=(40, 60, 150))
        elif i == 124:
            d.polygon([(0, h - 1), (0, 3), (3, 6), (6, 0), (9, 6), (12, 3), (12, h - 1)], fill=(240, 200, 40),
                      outline=(150, 110, 20))
        elif i == 62:
            d.rectangle([2, 0, w - 3, h - 1], fill=(200, 200, 190), outline=(100, 100, 90))
        elif i in (67, 68, 69):
            d.rectangle([0, 0, w - 1, h - 1], fill=(120, 140, 170), outline=(40, 50, 70))
            centered_label(d, w, h, label, (255, 255, 255))
        elif name == 'PHYS0' and i == 148:
            terrain_tile(d, w, h, (25, 25, 45), 148)
        else:
            centered_label(d, w, h, label, white, outline=(20, 20, 20))
    else:
        d.rectangle([0, 0, w - 1, h - 1], outline=(255, 255, 255))
    mask = entry['category'] == 'mask'
    if name == 'BDARK':
        px = im.load()
        for y in range(h):
            for x in range(w):
                if px[x, y] != KEY:
                    px[x, y] = shade(px[x, y], 0.55)
    return to_indexed(im, out_path, transparent=True, mask=mask)


def to_indexed(im, out_path, transparent, mask=False, colours=None, nearest=None):
    colours = colours or PALETTE
    nearest = nearest or NEAREST
    w, h = im.size
    src = im.load()
    out = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            p = src[x, y]
            if transparent and p == KEY:
                out[y * w + x] = packlib.TRANSPARENT
            elif mask and p == MASKC:
                out[y * w + x] = packlib.MASK
            else:
                out[y * w + x] = nearest(p)
    packlib.save_indexed(out_path, w, h, out, colours, packlib.TRANSPARENT if transparent else None)
    return True


# ---- pictures ----

SCREEN_COLOURS = {'screens': (60, 70, 110), 'reports': (90, 70, 50), 'opening': (40, 80, 120)}


def make_picture(entry, out_path):
    w, h, name = entry['width'], entry['height'], entry['name']
    im = Image.new('RGB', (w, h))
    d = ImageDraw.Draw(im)
    top = SCREEN_COLOURS.get(entry['family'], (60, 70, 110))
    for y in range(h):
        d.line([0, y, w - 1, y], fill=mix(top, shade(top, 0.45), y / max(1, h - 1)))
    if name.startswith('LEVN'):
        n = int(name[4:])
        d.rectangle([0, h // 2, w - 1, h - 1], fill=(30, 70, 150))
        for y in range(h // 2 + 4, h, 9):
            for x in range((y * 7) % 23, w, 23):
                d.line([x, y, x + 6, y], fill=(80, 130, 210))
        d.rectangle([w - 30, h // 2 - 12, w - 1, h // 2], fill=(90, 140, 60))
        sx = 10 + (n - 1) * (w - 60) // 9
        d.polygon([(sx, h // 2 + 2), (sx + 30, h // 2 + 2), (sx + 26, h // 2 + 10), (sx + 4, h // 2 + 10)], fill=(120, 80, 40))
        d.rectangle([sx + 6, h // 2 - 22, sx + 24, h // 2 - 2], fill=(240, 240, 230))
    elif name == 'NATIONS':
        # the game's boxes (src/game/new_game_choices.c: player_nation_box_position, 88 x 82)
        for k, (nation, _, rgb) in enumerate(art_catalog.NATIONS):
            x0, y0 = (k % 2) * 99 + 112, (k // 2) * 91 + 13
            d.rectangle([x0 + 2, y0 + 2, x0 + 85, y0 + 79], fill=rgb, outline=shade(rgb, 0.5), width=2)
            tw, _ = text_size(nation, GLYPHS_5X7)
            draw_text(d, x0 + 44 - tw // 2, y0 + 36, nation, (255, 255, 255), GLYPHS_5X7, outline=(20, 20, 20))
    elif name == 'DIFFICUL':
        # the game's boxes (difficulty_box_position, 68 x 90)
        for k in range(5):
            place = k + 1
            x0, y0 = (place % 3) * 105 + 23, (place // 3) * 96 + 7 - (1 if place // 3 > 1 else 0)
            c = mix((120, 100, 80), (220, 190, 80), k / 4)
            d.rectangle([x0 + 2, y0 + 2, x0 + 65, y0 + 87], fill=c, outline=shade(c, 0.5), width=2)
            draw_text(d, x0 + 30, y0 + 70, str(k + 1), (255, 255, 255), GLYPHS_5X7, outline=(20, 20, 20))
    elif name == 'EUROPE':
        d.rectangle([0, 0, w - 1, 60], fill=(120, 160, 210))
        d.rectangle([0, 60, w - 1, 120], fill=(40, 80, 150))
        d.rectangle([0, 120, w - 1, h - 1], fill=(110, 80, 50))
        for k in range(16):
            d.rectangle([k * 20, 170, k * 20 + 19, h - 1], outline=(70, 50, 30))
    elif name == 'COLONY':
        d.rectangle([0, 0, w - 1, 24], fill=(140, 180, 220))
        d.rectangle([0, 24, w - 1, h - 1], fill=(110, 150, 70))
    elif name in ('WOODPANL', 'WOODPAN2'):
        base = (130, 85, 45) if name == 'WOODPANL' else (100, 65, 35)
        d.rectangle([0, 0, w - 1, h - 1], fill=base)
        for y in range(0, h, 10):
            d.line([0, y, w - 1, y], fill=shade(base, 0.7))
    elif name in ('DECLARAT',):
        d.rectangle([0, 0, w - 1, h - 1], fill=(235, 220, 175))
        d.rectangle([6, 6, w - 7, h - 7], outline=(150, 120, 70), width=2)
    elif name == 'OPENING':
        d.rectangle([0, h * 2 // 3, w - 1, h - 1], fill=(30, 70, 150))
        for k in range(0, w, 160):
            d.polygon([(k + 20, h * 2 // 3), (k + 80, h // 3), (k + 140, h * 2 // 3)], fill=(90, 140, 60))
    elif name == 'OPENBORD':
        d.rectangle([0, 0, w - 1, h - 1], fill=(70, 45, 20))
        d.rectangle([8, 34, w - 9, 34 + 131], fill=(15, 15, 25))
    # the picture's name and function, small, at the bottom left (the game draws over the middle)
    lines = wrap(entry['what'], w - 8, GLYPHS_3X5)[:3]
    y = h - 4 - 6 * len(lines)
    draw_text(d, 4, y - 10, name, (255, 255, 255), GLYPHS_5X7, outline=(0, 0, 0))
    for line in lines:
        draw_text(d, 4, y, line, (230, 230, 230), GLYPHS_3X5, outline=(0, 0, 0))
        y += 6
    return to_indexed(im, out_path, transparent=False)


# ---- fonts ----

FONT_COLOURS = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 0, 255), (0, 255, 0)]
FONT_CELL_WIDTH = 12


def font_glyphs(height):
    """The glyphs for a font of this height: 3x5 for the small ones, 5x7 (with as much of the
    descender rows as fit) for the others."""
    if height <= 6:
        return {c: g + ['.' * len(g[0])] * (height - len(g)) for c, g in GLYPHS_3X5.items()}
    return {c: (g + ['.' * len(g[0])] * height)[:height] for c, g in GLYPHS_5X7.items()}


def font_sheet(height, glyphs, path):
    """A font sheet: 16 x 8 cells, cell n character n (cell 0: character 128), each FONT_CELL_WIDTH
    wide and height + 1 tall: the glyph's rows, then the width row (marker pixels, colour 4, as
    wide as the character advances). Colours: 0 background, 1-3 the text's three colours."""
    cw, ch = FONT_CELL_WIDTH, height + 1
    px = bytearray(16 * cw * 8 * ch)
    W = 16 * cw
    for code in range(128):
        c = chr(code)
        if c not in glyphs:
            continue
        g = glyphs[c]
        x0, y0 = (code % 16) * cw, (code // 16) * ch
        for y, row in enumerate(g[:height]):
            for x, v in enumerate(row):
                if v == '#':
                    px[(y0 + y) * W + x0 + x] = 1
        advance = min(cw, len(g[0]) + 1)
        for x in range(advance):
            px[(y0 + height) * W + x0 + x] = 4
    packlib.save_indexed(path, W, 8 * ch, px, FONT_COLOURS + [(0, 0, 0)] * 251)


# ---- main ----

PALETTE = NEAREST = None


def main():
    global PALETTE, NEAREST
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='palette,pictures,sprites,fonts')
    ap.add_argument('--force', action='store_true', help='replace files that are not placeholders too')
    ap.add_argument('--video-frames', action='store_true',
                    help='also the opening\'s and ending\'s sprite frames (replaced by video in the pack)')
    args = ap.parse_args()
    only = set(args.only.split(','))
    listing = packlib.pack_path('placeholders.txt')
    made = set(open(listing).read().split()) if os.path.exists(listing) else set()

    def may_write(rel):
        path = packlib.pack_path(rel)
        return args.force or not os.path.exists(path) or rel in made

    if 'palette' in only and may_write('palette/VICEROY.gpl'):
        colours, flags = make_palette()
        os.makedirs(packlib.pack_path('palette'), exist_ok=True)
        packlib.write_gpl(packlib.pack_path('palette', 'VICEROY.gpl'), colours, flags, 'reCol placeholder',
                          ['The pack\'s palette (VICEROY.PAL): 256 colours, R G B in 8 bits, then the game\'s flags',
                           '(5: shared by every screen; 0: a picture with its own palette may set it). Colour 0 is',
                           'the map\'s see-through colour, 253 the sprites\' transparent one. Placeholder: CC0.'])
        made.add('palette/VICEROY.gpl')
    PALETTE, _ = packlib.pack_palette()
    NEAREST = packlib.Nearest(PALETTE, packlib.art_indices())
    counts = {}
    for e in art_catalog.catalog():
        if e['kind'] == 'picture' and 'pictures' in only:
            rel = 'pictures/%s.png' % e['name']
            if may_write(rel) and make_picture(e, packlib.pack_path(rel)):
                made.add(rel)
                counts['pictures'] = counts.get('pictures', 0) + 1
        elif e['kind'] == 'sprite' and 'sprites' in only:
            if e['video'] and not args.video_frames:
                continue
            rel = 'sprites/%s/%03d.png' % (e['name'], e['index'])
            if may_write(rel) and make_sprite(e, packlib.pack_path(rel)):
                made.add(rel)
                counts['sprites'] = counts.get('sprites', 0) + 1
    if 'fonts' in only:
        _, _, fonts = art_catalog.read_layout()
        for name, f in sorted(fonts.items()):
            rel = 'fonts/%s.png' % name
            # a font with a recipe (fonts/NAME.txt) is made by tools/make_font.py, never here
            if may_write(rel) and not os.path.exists(packlib.pack_path('fonts', name + '.txt')):
                font_sheet(f['height'], font_glyphs(f['height']), packlib.pack_path(rel))
                made.add(rel)
                counts['fonts'] = counts.get('fonts', 0) + 1
    open(listing, 'w').write('\n'.join(sorted(made)) + '\n')
    print('placeholders written: %s' % ', '.join('%d %s' % (n, k) for k, n in sorted(counts.items())))


if __name__ == '__main__':
    main()
