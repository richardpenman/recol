"""Shared helpers of the free asset pack's tools (docs/ASSETS.md): its folders, the palette in
GIMP's .gpl form, indexed PNGs in the pack's conventions."""
import os

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..'))
PACK = os.path.join(REPO, 'assets')
TRANSPARENT = 0xFD          # a sprite's transparent colour (the game's)
MASK = 0                    # colour 0: where the map draws a neighbour's or the water's tile behind
SHARED = list(range(0, 152)) + list(range(252, 256))   # the colours every screen shares
FREE = list(range(152, 252))    # the colours a picture with its own palette may set
CYCLED = list(range(120, 128))  # the colours CYCLE.DAT turns (the water: tools/pack_palette.py)


def pack_path(*parts):
    return os.path.join(os.environ.get('RECOL_ASSETS', PACK), *parts)


def read_gpl(path):
    """A .gpl palette: 256 (r, g, b) in 8 bits, and each colour's flags (the name column: a number)."""
    colours, flags = [], []
    with open(path) as f:
        lines = f.read().splitlines()
    for line in lines:
        line = line.strip()
        if not line or line.startswith('#') or line.startswith('GIMP') or ':' in line.split()[0]:
            continue
        f = line.split()
        if len(f) < 3 or not all(x.isdigit() for x in f[:3]):
            continue
        colours.append(tuple(int(x) for x in f[:3]))
        flags.append(int(f[3]) if len(f) > 3 and f[3].isdigit() else 0)
    while len(colours) < 256:
        colours.append((0, 0, 0))
        flags.append(0)
    return colours[:256], flags[:256]


def write_gpl(path, colours, flags, name='reCol', comments=()):
    with open(path, 'w') as f:
        f.write('GIMP Palette\nName: %s\nColumns: 16\n' % name)
        for c in comments:
            f.write('# %s\n' % c)
        for (r, g, b), fl in zip(colours, flags):
            f.write('%3d %3d %3d\t%d\n' % (r, g, b, fl))


def to6(c):
    return tuple(v * 63 // 255 for v in c)


def from6(c):
    return tuple(v * 255 // 63 for v in c)


def pack_palette():
    """The pack's palette as the game sees it (6-bit values back to 8 bits)."""
    colours, flags = read_gpl(pack_path('palette', 'VICEROY.gpl'))
    return [from6(to6(c)) for c in colours], flags


def flat(colours):
    return [v for c in colours for v in c]


def save_indexed(path, width, height, pixels, colours, transparent=None):
    """An 8-bit indexed PNG (pixels: bytes of colour numbers)."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im = Image.frombytes('P', (width, height), bytes(pixels))
    im.putpalette(flat(colours))
    if transparent is not None:
        im.save(path, transparency=transparent, optimize=True)
    else:
        im.save(path, optimize=True)


class Nearest:
    """Nearest palette colour (the game's weighting: src/platform/custom.c), among allowed indices."""

    def __init__(self, colours, allowed):
        self.colours = colours
        self.allowed = list(allowed)
        self.cache = {}

    def __call__(self, rgb):
        rgb = tuple(rgb[:3])
        i = self.cache.get(rgb)
        if i is None:
            r, g, b = rgb
            i = min(self.allowed, key=lambda k: 30 * (self.colours[k][0] - r) ** 2 + 59 * (self.colours[k][1] - g) ** 2
                    + 11 * (self.colours[k][2] - b) ** 2)
            self.cache[rgb] = i
        return i


def art_indices():
    """Colours ordinary art may use: all but the map's mask colour, the transparent one and the
    cycled ones (which only the water uses)."""
    return [i for i in range(256) if i not in (MASK, TRANSPARENT) and i not in CYCLED]
