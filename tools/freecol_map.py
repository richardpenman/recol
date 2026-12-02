#!/usr/bin/env python3
"""FreeCol's map of America made into the game's AMER2.MP (tools/fetch_freecol.py uses it):
freecol_map.py MAP.fsm [OUT.MP] [--preview PNG] [--tribes TRIBE.TXT]

FreeCol's map (a saved game: a zip with savegame.xml, its <map> of <tile>s, each with its type and
its rivers, model.improvement.river of magnitude 1 or 2) is resampled to the game's 58 x 72 tiles
and written in the game's format (docs/FORMATS.md; src/game/map_layers.c's map_load): three words
(width, height, the version 4), then three layers of a byte per tile, row by row.

The terrain layer, each target tile from the FreeCol tiles it covers (the same column; FreeCol's
rows, 261 of its staggered rows for this map, shared out among the 72):
  - water or land by vote (a lake counts twice, so that the lakes stay): water is sea lane (the
    high seas, where ships sail to Europe: FreeCol's highSeas) when most of it is high seas, else
    ocean (FreeCol's ocean and lakes: the game has no lake type, its lakes are ocean);
  - land: mountains or hills when a third of the land or more is (the more of the two; the
    game's bits 0x20 and 0x80 over a base type), else the commonest type: FreeCol's types are the
    game's (tundra 0, desert 1, plains 2, prairie 3, grassland 4, savannah 5, marsh 6, swamp 7;
    their forests boreal, scrub, mixed, broadleaf, conifer, tropical, wetland, rain 8-15; arctic
    0x18); the base type under hills and mountains is the commonest open or forest type of the
    tiles covered, else of the tile's neighbours, else plains;
  - rivers: the middle row's river, or the largest when half the land covered has one (0x40
    minor, 0xc0 major; hills take a minor
    one, mountains none, as in the game's own maps).
The game puts its own rows of arctic at the top and bottom and sea lanes at the west and east
edges when it loads the map (map_generate's make_edges), and turns its forest codes 0x10-0x17
into 0x08-0x0f, so the map holds the latter.

The flags layer (roads, plowing, settlements, units ...: a game's state) is all zero, as a map
starts; the occupation layer is zero too: the game labels the land and sea regions itself when it
starts a game on the map (map_label_regions), and finds the Pacific (the water west of the land).
The special resources and the Lost City Rumours are not in the map: the game places them from its
seed. The native villages of an America game come from TRIBE.TXT (--tribes writes one: each
tribe's villages in its part of the continent, on land, a few tiles apart)."""
import argparse
import io
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

WIDTH, HEIGHT, VERSION = 58, 72, 4
OCEAN, SEA_LANE, ARCTIC = 0x19, 0x1a, 0x18
HILLS, MOUNTAINS, RIVER, MAJOR_RIVER = 0x20, 0xa0, 0x40, 0xc0
OPEN = ['tundra', 'desert', 'plains', 'prairie', 'grassland', 'savannah', 'marsh', 'swamp']
FOREST = ['borealForest', 'scrubForest', 'mixedForest', 'broadleafForest', 'coniferForest', 'tropicalForest',
          'wetlandForest', 'rainForest']
TYPES = {name: i for i, name in enumerate(OPEN)}
TYPES.update({name: 8 + i for i, name in enumerate(FOREST)})
TYPES['arctic'] = ARCTIC
WATER = {'ocean', 'highSeas', 'lake', 'greatRiver'}


def read_freecol(data):
    """FreeCol's map: its width, height and {(x, y): (type, river magnitude)}."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        root = ET.fromstring(z.read('savegame.xml'))
    game_map = root.find('.//map')
    width, height = int(game_map.get('width')), int(game_map.get('height'))
    tiles = {}
    for tile in game_map.iter('tile'):
        kind = tile.get('type', '').rsplit('.', 1)[-1]
        river = 0
        for improvement in tile.iter('tileImprovement'):
            if improvement.get('type') == 'model.improvement.river':
                river = max(river, int(improvement.get('magnitude', '1')))
        tiles[int(tile.get('x')), int(tile.get('y'))] = (kind, river)
    return width, height, tiles


def most_common(values):
    best, count = None, 0
    for v in values:  # (the first of the commonest: no ties left to chance)
        n = values.count(v)
        if n > count:
            best, count = v, n
    return best


def convert(data):
    """The terrain layer (a list of WIDTH * HEIGHT bytes) of FreeCol's map."""
    src_w, src_h, tiles = read_freecol(data)
    if src_w != WIDTH:
        sys.exit('freecol_map: the map is %d tiles wide, the game\'s %d' % (src_w, WIDTH))
    terrain = [OCEAN] * (WIDTH * HEIGHT)
    bases = [None] * (WIDTH * HEIGHT)
    for y in range(HEIGHT):
        rows = range(y * src_h // HEIGHT, max(y * src_h // HEIGHT + 1, (y + 1) * src_h // HEIGHT))
        for x in range(WIDTH):
            covered = [tiles.get((x, r), ('ocean', 0)) for r in rows]
            water = sum(2 if k == 'lake' else 1 for k, _ in covered if k in WATER)
            land = [(k, river) for k, river in covered if k not in WATER]
            at = y * WIDTH + x
            if water >= len(land) or not land:
                seas = sum(k == 'highSeas' for k, _ in covered)
                terrain[at] = SEA_LANE if seas * 2 > len(covered) else OCEAN
                continue
            kinds = [k for k, _ in land]
            flat = [TYPES[k] for k in kinds if k in TYPES]
            open_or_forest = [t & 0x0f for t in flat if t < ARCTIC]
            bases[at] = most_common(open_or_forest)
            raised = kinds.count('mountains') + kinds.count('hills')
            # a river where the middle row covered has one, or half the land covered
            middle = covered[len(covered) // 2]
            rivers = [r for _, r in land if r]
            river = middle[1] if middle[0] not in WATER and middle[1] else (
                max(rivers) if rivers and len(rivers) * 2 >= len(land) else 0)
            if raised * 3 >= len(land):
                terrain[at] = MOUNTAINS if kinds.count('mountains') >= kinds.count('hills') else HILLS
            elif flat:
                terrain[at] = most_common(flat)
            else:
                terrain[at] = HILLS
            if terrain[at] == HILLS and river:
                terrain[at] |= RIVER
            elif terrain[at] < ARCTIC and river:
                terrain[at] |= MAJOR_RIVER if river >= 2 else RIVER
    # the base types under hills and mountains: the tiles covered, else the neighbours', else plains
    for y in range(HEIGHT):
        for x in range(WIDTH):
            at = y * WIDTH + x
            if not terrain[at] & HILLS:
                continue
            base = bases[at]
            if base is None:
                near = [bases[ny * WIDTH + nx] for ny in range(y - 1, y + 2) for nx in range(x - 1, x + 2)
                        if 0 <= nx < WIDTH and 0 <= ny < HEIGHT and bases[ny * WIDTH + nx] is not None]
                base = most_common(near) if near else 2
            terrain[at] |= base & 7
    return terrain


def map_file(terrain):
    head = bytes([WIDTH, 0, HEIGHT, 0, VERSION, 0])
    return head + bytes(terrain) + bytes(WIDTH * HEIGHT) * 2


def is_land(t):
    return (t & 0x1f) not in (OCEAN, SEA_LANE)


# The tribes' parts of the continent (x0, y0, x1, y1 in the game's tiles) and how many villages
# (the game's TRIBE.TXT has a section per tribe, the capital first: villages_from_file), in the
# game's order: Inca, Aztec, Arawak, Iroquois, Cherokee, Apache, Sioux, Tupi.
TRIBES = [
    ('INCA', (32, 38, 40, 62), 8),
    ('AZTEC', (12, 19, 20, 27), 8),
    ('ARAWAK', (30, 31, 48, 37), 6),
    ('IROQUOIS', (26, 6, 36, 13), 8),
    ('CHEROKEE', (20, 14, 30, 19), 6),
    ('APACHE', (8, 13, 17, 19), 6),
    ('SIOUX', (12, 5, 24, 12), 8),
    ('TUPI', (42, 38, 54, 56), 8),
]


def tribe_text(terrain):
    """TRIBE.TXT: each tribe's villages on land a village may be on in its part (not desert, swamp,
    hills or mountains), 4 tiles apart at least,
    picked in a fixed order (from the middle of the part outwards)."""
    lines = ['; The native villages of the map of America made from FreeCol\'s (tools/freecol_map.py).']
    taken = []
    for name, (x0, y0, x1, y1), count in TRIBES:
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        sites = sorted(((x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)),
                       key=lambda p: ((p[0] - cx) ** 2 + (p[1] - cy) ** 2, p[1], p[0]))
        chosen = []
        for x, y in sites:
            t = terrain[y * WIDTH + x]
            # (land a village may be on: map_generate's village_land; not hills or mountains)
            if (t & 0x1f) >= ARCTIC or t & HILLS or (t & 7) in (1, 7):
                continue
            if any(abs(x - a) + abs(y - b) < 4 for a, b in taken + chosen):
                continue
            chosen.append((x, y))
            if len(chosen) == count:
                break
        taken += chosen
        lines.append('@' + name)
        lines += ['%d, %d' % p for p in chosen]
        lines += ['@STOP', '']
    return '\n'.join(lines) + '\n'


def preview(terrain, path, villages=''):
    """A picture of the map, 8 pixels a tile (Pillow)."""
    from PIL import Image, ImageDraw
    colours = [(150, 170, 160), (210, 190, 120), (150, 190, 80), (190, 200, 90), (120, 190, 70), (200, 180, 80),
               (110, 140, 90), (90, 120, 80)]
    image = Image.new('RGB', (WIDTH * 8, HEIGHT * 8))
    draw = ImageDraw.Draw(image)
    for y in range(HEIGHT):
        for x in range(WIDTH):
            t = terrain[y * WIDTH + x]
            kind = t & 0x1f
            if kind == OCEAN:
                c = (40, 80, 170)
            elif kind == SEA_LANE:
                c = (25, 50, 120)
            elif kind == ARCTIC:
                c = (235, 240, 245)
            else:
                c = colours[kind & 7]
                if kind >= 8:
                    c = tuple(v * 3 // 5 for v in c)
            box = (x * 8, y * 8, x * 8 + 7, y * 8 + 7)
            draw.rectangle(box, fill=c)
            if (t & 0xa0) == MOUNTAINS:
                draw.polygon([(x * 8 + 1, y * 8 + 7), (x * 8 + 4, y * 8 + 1), (x * 8 + 7, y * 8 + 7)], fill=(120, 100, 90))
            elif t & HILLS:
                draw.ellipse((x * 8 + 1, y * 8 + 3, x * 8 + 7, y * 8 + 8), fill=(160, 140, 100))
            if t & RIVER and not (t & HILLS and t & 0x80):
                width = 3 if (t & MAJOR_RIVER) == MAJOR_RIVER else 1
                draw.line((x * 8, y * 8 + 4, x * 8 + 8, y * 8 + 4), fill=(60, 120, 230), width=width)
    for line in villages.splitlines():
        m = re.fullmatch(r'(\d+), (\d+)', line)
        if m:
            x, y = int(m.group(1)), int(m.group(2))
            draw.rectangle((x * 8 + 2, y * 8 + 2, x * 8 + 5, y * 8 + 5), fill=(200, 30, 30))
    image.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('fsm')
    ap.add_argument('out', nargs='?')
    ap.add_argument('--preview')
    ap.add_argument('--tribes')
    a = ap.parse_args()
    terrain = convert(open(a.fsm, 'rb').read())
    tribes = tribe_text(terrain)
    if a.out:
        open(a.out, 'wb').write(map_file(terrain))
    if a.tribes:
        open(a.tribes, 'w').write(tribes)
    if a.preview:
        preview(terrain, a.preview, tribes)
    for y in range(HEIGHT):
        print('%2d ' % y + ''.join('=' if t == SEA_LANE else '~' if t == OCEAN else '^' if (t & 0xa0) == MOUNTAINS
                                   else 'n' if t & HILLS else 'A' if (t & 0x1f) == ARCTIC else '#' if (t & 0x1f) >= 8
                                   else '.' for t in terrain[y * WIDTH:(y + 1) * WIDTH]))


if __name__ == '__main__':
    main()
