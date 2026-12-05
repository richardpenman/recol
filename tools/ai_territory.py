"""The territory picture of an all-AI trial (docs/AI_STRATEGIES.md): ai_territory.py OUT_DIR [PNG]

Draws OUT_DIR/territory.png (or PNG) from the game's own data the trial wrote (map.json: the
terrain, who holds each tile, the colonies and villages; results.json: the nations' strategies
and numbers for the legend). No art of the game's is used: flat terrain tints, each European
nation's land in its colour (England red, France blue, Spain yellow, the Netherlands orange, as the
game colours them), colonies as dots sized by their population, the natives' land and villages in
a neutral tone, and a legend. Needs Pillow."""
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

NATIONS = ['england', 'france', 'spain', 'netherlands']
TITLES = {'england': 'England', 'france': 'France', 'spain': 'Spain', 'netherlands': 'Netherlands'}
NATION_COLOURS = [(205, 35, 35), (45, 85, 205), (235, 200, 30), (240, 135, 25)]
NATIVE_TINT = (150, 138, 126)
VILLAGE_COLOUR = (95, 70, 50)
TERRAIN = {
    '~': (36, 66, 104), '=': (44, 80, 122), '^': (128, 116, 104), 'h': (158, 140, 104), '*': (226, 230, 236),
    'a': (172, 176, 152), 'b': (216, 196, 142), 'c': (178, 182, 112), 'd': (192, 190, 118),
    'e': (142, 176, 98), 'f': (168, 176, 94), 'g': (124, 142, 108), 'h_': (104, 126, 102),
}
TERRAIN_NAMES = [('~', 'ocean'), ('c', 'open land'), ('C', 'forest'), ('h', 'hills'), ('^', 'mountains'),
                 ('*', 'arctic')]


def terrain_colour(code):
    if code in '~=^h*':
        return TERRAIN[code]
    base = code.lower()
    colour = TERRAIN.get(base if base != 'h' else 'h_', (160, 170, 120))
    if code.isupper():
        colour = tuple(int(c * 0.72) for c in colour)
    return colour


def blend(a, b, t):
    return tuple(int(x * (1 - t) + y * t) for x, y in zip(a, b))


def font(size, bold=False):
    names = ['DejaVuSans-Bold.ttf' if bold else 'DejaVuSans.ttf']
    for folder in ('/usr/share/fonts/truetype/dejavu', '/usr/share/fonts/dejavu', '/Library/Fonts'):
        for name in names:
            path = os.path.join(folder, name)
            if os.path.exists(path):
                return ImageFont.truetype(path, size)
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def draw(out_dir, png=None):
    m = json.load(open(os.path.join(out_dir, 'map.json')))
    results_path = os.path.join(out_dir, 'results.json')
    results = json.load(open(results_path)) if os.path.exists(results_path) else {}
    width, height = m['width'], m['height']
    tile = max(8, min(16, 1000 // max(height, 1)))
    map_w, map_h = width * tile, height * tile
    panel = 380
    image = Image.new('RGB', (map_w + panel, max(map_h, 640)), (24, 26, 30))
    d = ImageDraw.Draw(image)
    terrain, owner = m['terrain'], m['owner']

    def owner_at(x, y):
        if 0 <= x < width and 0 <= y < height:
            return owner[y][x]
        return '.'

    for y in range(height):
        for x in range(width):
            colour = terrain_colour(terrain[y][x])
            o = owner[y][x]
            if o in '0123':
                colour = blend(colour, NATION_COLOURS[int(o)], 0.58)
            elif o == 'n':
                colour = blend(colour, NATIVE_TINT, 0.62)
            d.rectangle([x * tile, y * tile, x * tile + tile - 1, y * tile + tile - 1], fill=colour)
    # the borders of the nations' land
    for y in range(height):
        for x in range(width):
            o = owner[y][x]
            if o not in '0123':
                continue
            edge = tuple(int(c * 0.55) for c in NATION_COLOURS[int(o)])
            x0, y0, x1, y1 = x * tile, y * tile, x * tile + tile - 1, y * tile + tile - 1
            if owner_at(x, y - 1) != o:
                d.line([x0, y0, x1, y0], fill=edge, width=2)
            if owner_at(x, y + 1) != o:
                d.line([x0, y1, x1, y1], fill=edge, width=2)
            if owner_at(x - 1, y) != o:
                d.line([x0, y0, x0, y1], fill=edge, width=2)
            if owner_at(x + 1, y) != o:
                d.line([x1, y0, x1, y1], fill=edge, width=2)
    for v in m['villages']:
        cx, cy = v['x'] * tile + tile / 2, v['y'] * tile + tile / 2
        r = tile * (0.32 if v.get('capital') else 0.22)
        d.rectangle([cx - r, cy - r, cx + r, cy + r], fill=VILLAGE_COLOUR, outline=(40, 30, 20))
        if 0 <= v.get('mission', -1) < 4:
            r2 = r * 0.45
            d.ellipse([cx - r2, cy - r2, cx + r2, cy + r2], fill=NATION_COLOURS[v['mission']])
    for c in sorted(m['colonies'], key=lambda c: c['population']):
        cx, cy = c['x'] * tile + tile / 2, c['y'] * tile + tile / 2
        r = tile * 0.28 + 1.7 * math.sqrt(max(c['population'], 1))
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=NATION_COLOURS[c['nation']], outline=(10, 10, 10), width=2)

    # the legend
    x0 = map_w + 18
    y = 16
    big, normal, small = font(20, True), font(14), font(12)
    d.text((x0, y), 'reCol AI trial', font=big, fill=(240, 240, 240))
    y += 30
    lines = []
    if results:
        lines.append('%s  (seed %s)' % (results.get('game_id', ''), results.get('seed', '')))
        lines.append('%s %s, turn %s' % (results.get('end_season', '').capitalize(), results.get('end_year', ''),
                                         results.get('end_turn', '')))
        lines.append('ended: %s, difficulty %s' % (results.get('ended', ''), results.get('difficulty', '')))
    for line in lines:
        d.text((x0, y), line, font=normal, fill=(200, 200, 200))
        y += 20
    y += 12
    nations = results.get('nations', {})
    for i, name in enumerate(NATIONS):
        n = nations.get(name, {})
        d.rectangle([x0, y + 2, x0 + 22, y + 22], fill=NATION_COLOURS[i], outline=(0, 0, 0))
        d.text((x0 + 32, y), '%s: %s' % (TITLES[name], n.get('strategy', '?')), font=normal, fill=(240, 240, 240))
        y += 20
        if n:
            d.text((x0 + 32, y), '%d colonies, %d colonists, score %d' % (n.get('colonies', 0), n.get('colonists', 0),
                                                                          n.get('score', 0)),
                   font=small, fill=(190, 190, 190))
            y += 16
            extra = '%d tiles, %d soldiers, %d ships' % (n.get('tiles_held', 0), n.get('military_units', 0),
                                                         n.get('ships', 0))
            if n.get('independence', {}).get('granted'):
                extra += ', independent %s' % n['independence'].get('year')
            if n.get('eliminated'):
                extra += ', eliminated'
            d.text((x0 + 32, y), extra, font=small, fill=(190, 190, 190))
            y += 16
        y += 10
    d.rectangle([x0, y + 2, x0 + 22, y + 22], fill=blend((178, 182, 112), NATIVE_TINT, 0.62), outline=(0, 0, 0))
    d.rectangle([x0 + 7, y + 8, x0 + 15, y + 16], fill=VILLAGE_COLOUR)
    d.text((x0 + 32, y + 3), 'Native land and villages', font=normal, fill=(240, 240, 240))
    y += 30
    d.ellipse([x0 + 3, y + 3, x0 + 19, y + 19], fill=(200, 200, 200), outline=(10, 10, 10), width=2)
    d.text((x0 + 32, y + 3), 'Colony (size: population)', font=normal, fill=(240, 240, 240))
    y += 34
    for code, label in TERRAIN_NAMES:
        d.rectangle([x0, y, x0 + 14, y + 14], fill=terrain_colour(code), outline=(0, 0, 0))
        d.text((x0 + 22, y), label, font=small, fill=(200, 200, 200))
        y += 18
    image.save(png or os.path.join(out_dir, 'territory.png'), optimize=True)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    draw(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
