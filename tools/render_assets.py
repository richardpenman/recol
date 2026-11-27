"""Render every PIK and SS file to PNG (contact sheets for sprite sets) for inspection."""
import sys, os, glob
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image
from colassets import Pik, SpriteSet, load_pal, TRANSPARENT

game, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
gpal = load_pal(os.path.join(game, 'VICEROY.PAL'))

def img(w, h, px, pal):
    im = Image.frombytes('P', (w, h), px)
    im.putpalette(pal)
    return im

for f in sorted(glob.glob(os.path.join(game, '*.PIK'))):
    p = Pik(open(f, 'rb').read())
    img(p.width, p.height, p.pixels, p.palette or gpal).save(os.path.join(out, os.path.basename(f) + '.png'))

for f in sorted(glob.glob(os.path.join(game, '*.SS'))):
    s = SpriteSet(open(f, 'rb').read())
    cols = min(16, len(s.frames))
    cw = max(fr.width for fr in s.frames) + 2
    ch = max(fr.height for fr in s.frames) + 2
    rows = (len(s.frames) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * cw, rows * ch), (255, 0, 255))
    for i, fr in enumerate(s.frames):
        im = img(fr.width, fr.height, fr.pixels, gpal).convert('RGBA')
        mask = Image.frombytes('L', (fr.width, fr.height), bytes(0 if c == TRANSPARENT else 255 for c in fr.pixels))
        sheet.paste(im, ((i % cols) * cw + 1, (i // cols) * ch + 1), mask)
    sheet.save(os.path.join(out, os.path.basename(f) + '.png'))
print('done')
