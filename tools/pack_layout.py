"""The facts the free asset pack needs about the game's pictures, sprites and fonts, read from a
Colonization install: pack_layout.py GAME_DIR [OUT] (default assets/layout.txt).

Only sizes, counts and the few header fields the game's loaders read are written (no pixels, no
colours, no text): what a replacement must match to fit where the game puts it. The pack's
loader (src/platform/pack.c), its placeholder generator (tools/make_placeholders.py), the art
spec (tools/art_spec.py) and the importer (tools/import_art.py) read the file. Lines:

  picture NAME WIDTH HEIGHT PALETTE OWN
      PALETTE 1 when the picture has a palette of its own (all but COLONY), OWN the colour
      ranges its palette sets differently from the game's ("-" none, else "a-b,c-d")
  set NAME COUNT MODE FLAGS WORDS
      a sprite set: MODE (header +2: drawn with its own flags), FLAGS (header +4), WORDS the
      16 words at header +6 (comma-separated)
  sprite NAME INDEX WIDTH HEIGHT X Y
      each sprite: its size (0 0: empty) and the position the game keeps with it (x, y)
  font NAME HEIGHT MAXWIDTH
"""
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
from madspack import read_madspack  # noqa: E402


def ranges(indices):
    out, start = [], None
    for i in range(257):
        if i < 256 and i in indices:
            if start is None:
                start = i
        elif start is not None:
            out.append((start, i - 1))
            start = None
    return out


def main():
    game = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'assets', 'layout.txt')

    def find(pattern):
        return sorted(p for p in glob.glob(os.path.join(game, '*'))
                      if os.path.basename(p).upper().endswith(pattern))

    pal = None
    for p in find('VICEROY.PAL'):
        pal = open(p, 'rb').read()
    lines = []
    lines.append('# The sizes and counts of the game\'s pictures, sprites and fonts (facts, no art):')
    lines.append('# made by tools/pack_layout.py from an install; read by src/platform/pack.c and the tools.')
    lines.append('# picture NAME WIDTH HEIGHT PALETTE OWN | set NAME COUNT MODE FLAGS WORDS |')
    lines.append('# sprite NAME INDEX WIDTH HEIGHT X Y | font NAME HEIGHT MAXWIDTH')
    for path in find('.PIK'):
        name = os.path.basename(path)[:-4].upper()
        items = read_madspack(open(path, 'rb').read())
        h, w = struct.unpack_from('<HH', items[0][2], 0)
        own = '-'
        has_palette = len(items) > 2 and len(items[2][2]) >= 768
        if has_palette and pal:
            p6 = items[2][2]
            differ = {i for i in range(256) if p6[3 * i:3 * i + 3] != pal[3 * i:3 * i + 3]}
            rs = [r for r in ranges(differ) if r[1] - r[0] >= 7]
            own = ','.join('%d-%d' % r for r in rs) or '-'
        lines.append('picture %s %d %d %d %s' % (name, w, h, 1 if has_palette else 0, own))
    for path in find('.SS'):
        name = os.path.basename(path)[:-3].upper()
        items = read_madspack(open(path, 'rb').read())
        head, records = items[0][2], items[1][2]
        count = len(records) // 16
        words = struct.unpack_from('<16H', head, 6)
        lines.append('set %s %d %d %d %s' % (name, count, head[2], struct.unpack_from('<H', head, 4)[0],
                                             ','.join(str(v) for v in words)))
        for i in range(count):
            _, _, x, y, w, h = struct.unpack_from('<IIHHHH', records, 16 * i)
            lines.append('sprite %s %d %d %d %d %d' % (name, i, w, h, x, y))
    for path in find('.FF'):
        name = os.path.basename(path)[:-3].upper()
        d = read_madspack(open(path, 'rb').read())[0][2]
        lines.append('font %s %d %d' % (name, d[0], d[1]))
    open(out, 'w').write('\n'.join(lines) + '\n')
    print('%s: %d lines' % (out, len(lines)))


if __name__ == '__main__':
    main()
