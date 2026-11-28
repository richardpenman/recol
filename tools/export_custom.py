"""Export the game's pictures and sprites as a custom folder to edit: export_custom.py GAME_DIR OUT_DIR

  OUT_DIR/NAME.png        each picture NAME.PIK
  OUT_DIR/NAME/nnn.png    each sprite of each sprite set NAME.SS

The PNGs have the game's colours as their palette (a picture with its own palette, that one),
so a drawing program that keeps the palette keeps the colours exact; the sprites' transparent
colour is transparent. Put the files you change in the game folder's "custom" folder (or the
one $RECOL_CUSTOM names): reCol uses them instead of the game's (src/platform/custom.c)."""
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image  # noqa: E402
from colassets import Pik, SpriteSet, load_pal, TRANSPARENT  # noqa: E402


def indexed(width, height, pixels, palette, transparent=None):
    im = Image.frombytes('P', (width, height), bytes(pixels))
    im.putpalette(palette)
    if transparent is not None:
        im.info['transparency'] = transparent
    return im


def main():
    game, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    game_palette = load_pal(os.path.join(game, 'VICEROY.PAL'))
    pictures = sprites = 0
    for path in sorted(glob.glob(os.path.join(game, '*.PIK'))):
        name = os.path.splitext(os.path.basename(path))[0]
        p = Pik(open(path, 'rb').read())
        indexed(p.width, p.height, p.pixels, p.palette or game_palette).save(os.path.join(out, name + '.png'))
        pictures += 1
    for path in sorted(glob.glob(os.path.join(game, '*.SS'))):
        name = os.path.splitext(os.path.basename(path))[0]
        s = SpriteSet(open(path, 'rb').read())
        folder = os.path.join(out, name)
        os.makedirs(folder, exist_ok=True)
        for i, fr in enumerate(s.frames):
            if fr.width and fr.height:
                im = indexed(fr.width, fr.height, fr.pixels, game_palette, TRANSPARENT)
                im.save(os.path.join(folder, '%03d.png' % i), transparency=TRANSPARENT)
                sprites += 1
    print('%d pictures, %d sprites in %s' % (pictures, sprites, out))


if __name__ == '__main__':
    main()
