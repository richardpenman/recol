"""The Python decoders' side of tests/asset_checksums.c: same output format."""
import glob, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from colassets import Pik, SpriteSet, Font

def fnv(h, data):
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h

game = sys.argv[1]
def names(ext):
    return sorted(os.path.basename(f).upper() for f in glob.glob(os.path.join(game, '*')) if f.upper().endswith(ext))
for n in names('.PIK'):
    p = Pik(open(os.path.join(game, n), 'rb').read())
    print('%s %dx%d %08x' % (n, p.width, p.height, fnv(2166136261, p.pixels)))
for n in names('.SS'):
    s = SpriteSet(open(os.path.join(game, n), 'rb').read())
    h = 2166136261
    for f in s.frames:
        h = fnv(h, f.pixels)
    print('%s %d %08x' % (n, len(s.frames), h))
for n in names('.FF'):
    f = Font(open(os.path.join(game, n), 'rb').read())
    h = 2166136261
    for c in range(1, 128):
        for row in f.glyphs[c]:
            h = fnv(h, bytes(row))
    print('%s %d %08x' % (n, f.height, h))
