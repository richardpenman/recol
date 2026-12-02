"""The asset pack's palette and colour cycles: pack_palette.py [write|check|show]

Writes assets/palette/VICEROY.gpl (the game's VICEROY.PAL) and assets/palette/CYCLE.DAT.hex (its
CYCLE.DAT), designed for reCol (CC0). The game's code picks many colours by number, so each range
keeps the role the code gives it (src/game: the drawing calls' colours, the nations' colour table,
the dithering of the colony screen's land map, the colour cycles); the colours themselves are
chosen here, as ramps between end points of this palette's own:

  0         black: outlines, the map's see-through colour (the mask)
  1-15      the 16 basic colours, dark (1-7) and bright (9-15) partners 8 apart: the code makes a
            nation's dark colour by taking 8 off its bright one (a sentried unit's flag letter, a
            village's threat bar, a mission's cross). The nations: 12 England red, 9 France blue,
            14 Spain yellow, 13 the Dutch orange; 10 green and 14 yellow mark choices, 12 warnings,
            15 white the plain text and the minimap's frame, 0x22 ... below
  16-47     a ramp of 32 greys, light to dark (34: the status panel's background)
  48-63     a ramp of 16 blues, light to dark (the buttons' bevel 48 and 57, labels 57 and 61)
  64-71     greens        72-79 olives        80-87 oranges and browns     88-95 leather tans
  96-103    creams to ochre (97: the reports' text)    104-111 parchment    112-119 reds
            (each a ramp of 8, light to dark: the land map's dithering moves a colour within its
            ramp of 8, 16 or 32, src/game/screen_effects.c dither)
  120-127   the water: cycled (CYCLE.DAT) so that the sea shimmers; nothing else uses them
  128-138   woods, light to dark (128 the large font's shadow, 134 and 138 frames)
  139-143   skin tones
  144-151   golds, light to dark (145, 146 the reports' headers, 149 highlighted text)
  152-251   free: a picture with its own palette sets them (flags 0); here 10 ramps of 10 for the
            pack's pictures
  252-255   shared by every screen: 252 dark ink, 253 the sprites' transparent colour (shown only
            as a text's shadow), 254 light parchment (text), 255 white

`check` says whether the files are what this tool makes; `show FILE.png` draws the palette."""
import colorsys
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import packlib  # noqa: E402

GPL_NAME = 'reCol'
GPL_COMMENTS = [
    "The pack's palette (VICEROY.PAL), made by tools/pack_palette.py: 256 colours, R G B in 8 bits,",
    "then the game's flags (5: shared by every screen; 0: a picture with its own palette may set it).",
    "Colour 0 is the map's see-through colour, 253 the sprites' transparent one. CC0.",
]

WATER = range(120, 128)         # the cycled colours
CYCLES = [  # (first colour, colours, clock ticks between steps)
    (WATER.start, len(WATER), 20),
]


def to8(v6):
    """A 6-bit VGA value as 8 bits (so that the .gpl's value is the one the game shows)."""
    return (v6 * 255 + 62) // 63


def snap(c):
    return tuple(to8(max(0, min(63, round(v * 63 / 255)))) for v in c)


def lin(v):
    v /= 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def gam(v):
    v = v * 12.92 if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055
    return max(0, min(255, v * 255))


def ramp(n, light, dark, curve=1.0, chroma=0.0):
    """n colours from light to dark, mixed in linear light (so the steps look even), `curve` > 1
    keeping more light shades; `chroma` adds saturation in the middle of the ramp."""
    out = []
    for k in range(n):
        t = (k / (n - 1)) ** curve if n > 1 else 0
        c = [gam(lin(a) + (lin(b) - lin(a)) * t) for a, b in zip(light, dark)]
        if chroma:
            h, l, s = colorsys.rgb_to_hls(*(v / 255 for v in c))
            s = min(1.0, s * (1 + chroma * 4 * t * (1 - t)))
            c = [v * 255 for v in colorsys.hls_to_rgb(h, l, s)]
        out.append(snap(c))
    return out


def make_palette():
    basics = [(0, 0, 0), (20, 32, 128), (24, 108, 40), (20, 104, 112), (128, 24, 20), (144, 68, 16),
              (136, 100, 20), (180, 176, 168), (88, 86, 84), (64, 96, 236), (92, 212, 76), (88, 212, 220),
              (236, 48, 40), (248, 136, 28), (248, 224, 68), (252, 252, 248)]
    colours = [snap(c) for c in basics]
    colours += ramp(32, (250, 248, 240), (10, 10, 12), curve=0.9)                     # 16-47 greys
    colours += ramp(16, (232, 240, 252), (14, 16, 76), curve=0.8, chroma=0.3)         # 48-63 blues
    colours += ramp(8, (200, 228, 152), (14, 68, 14), chroma=0.2)                     # 64-71 greens
    colours += ramp(8, (200, 196, 100), (60, 64, 26))                                 # 72-79 olives
    colours += ramp(8, (224, 160, 70), (100, 52, 20), chroma=0.15)                    # 80-87 oranges
    colours += ramp(8, (212, 184, 150), (78, 60, 42))                                 # 88-95 tans
    colours += ramp(8, (252, 250, 228), (212, 148, 90))                               # 96-103 creams
    colours += ramp(8, (252, 248, 238), (196, 174, 134))                              # 104-111 parchment
    colours += ramp(8, (244, 60, 44), (112, 16, 20))                                  # 112-119 reds
    # 120-127 the water: one blue whose brightness rises and falls once over the eight, so that
    # turning them makes a slow swell (the tiles lay the eight out in diagonal bands)
    swell = [0, 6, 12, 16, 12, 6, 0, -6]
    colours += [snap((52 + d, 88 + int(d * 1.3), 164 + int(d * 1.6))) for d in swell]
    colours += ramp(11, (132, 88, 56), (40, 24, 18))                                  # 128-138 woods
    colours += [snap(c) for c in ((236, 200, 164), (212, 164, 124), (180, 124, 88), (140, 92, 62),
                                  (100, 64, 44))]                                      # 139-143 skin
    colours += ramp(8, (252, 252, 200), (144, 100, 24), chroma=0.2)                   # 144-151 golds
    # 152-251: the pictures' own, ten ramps of ten
    for hue, sat in ((28, 0.55), (18, 0.45), (42, 0.4), (95, 0.4), (205, 0.5), (215, 0.2), (350, 0.5),
                     (48, 0.75), (30, 0.3), (60, 0.1)):
        for k in range(10):
            v = 0.95 - 0.85 * k / 9
            colours.append(snap(tuple(c * 255 for c in colorsys.hsv_to_rgb(hue / 360, sat, v))))
    colours += [snap(c) for c in ((64, 38, 22), (28, 20, 14), (240, 228, 190), (252, 252, 252))]
    assert len(colours) == 256, len(colours)
    flags = [0 if 152 <= i < 252 else 5 for i in range(256)]
    return colours, flags


def cycle_bytes():
    """CYCLE.DAT: a word (the number of cycles), then 8 records of 4 bytes (colours, position, first
    colour, clock ticks between steps; src/game/vga.c), 34 bytes. The cycles must follow one
    another: the game writes the colours from the first cycle's first on."""
    data = bytearray(34)
    data[0] = len(CYCLES)
    for k, (first, count, delay) in enumerate(CYCLES):
        data[2 + 4 * k:6 + 4 * k] = bytes([count, 0, first, delay])
    return bytes(data)


def cycle_text():
    data = cycle_bytes()
    lines = ['# CYCLE.DAT, made by tools/pack_palette.py (CC0): the colour cycles the game turns.',
             '# A word, the number of cycles; then 8 records: colours, position (0), first colour, clock',
             '# ticks between steps. The water, colours 120-127.',
             ' '.join('%02x' % b for b in data[:2])]
    for k in range(8):
        lines.append(' '.join('%02x' % b for b in data[2 + 4 * k:6 + 4 * k]))
    return '\n'.join(lines) + '\n'


def gpl_text():
    colours, flags = make_palette()
    lines = ['GIMP Palette', 'Name: %s' % GPL_NAME, 'Columns: 16'] + ['# ' + c for c in GPL_COMMENTS]
    lines += ['%3d %3d %3d\t%d' % (r, g, b, f) for (r, g, b), f in zip(colours, flags)]
    return '\n'.join(lines) + '\n'


def outputs():
    return {packlib.pack_path('palette', 'VICEROY.gpl'): gpl_text(),
            packlib.pack_path('palette', 'CYCLE.DAT.hex'): cycle_text()}


def show(path):
    from PIL import Image, ImageDraw
    colours, _ = make_palette()
    im = Image.new('RGB', (16 * 24, 16 * 16))
    d = ImageDraw.Draw(im)
    for i, c in enumerate(colours):
        x, y = (i % 16) * 24, (i // 16) * 16
        d.rectangle([x, y, x + 23, y + 15], fill=c)
    im.save(path)


def main(argv):
    command = argv[0] if argv else 'write'
    if command == 'show':
        show(argv[1])
        return 0
    differ = []
    for path, text in outputs().items():
        old = open(path).read() if os.path.exists(path) else None
        if command == 'check':
            if old != text:
                differ.append(path)
        elif old != text:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'w') as f:
                f.write(text)
            print('written: %s' % os.path.relpath(path))
    if command == 'check':
        print('palette: %s' % ('differs: ' + ', '.join(differ) if differ else 'as made'))
        return 1 if differ else 0
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
