"""The asset pack's fonts and the Declaration's handwriting, from free fonts:
make_font.py [fonts] [NAME ...] [--show] | declaration [--preview PNG] | hd | check

fonts: each assets/fonts/NAME.txt (a recipe and its hand corrections, below) to the font sheet
assets/fonts/NAME.png the game reads (docs/ASSETS.md); --show prints the glyphs as text.
declaration: the Declaration's handwriting (the sprite sets DEC-UPPA..Z, DEC-LOWA..Z and
DEC-SQIG, assets/sprites/) from a script font (DECLARATION below).
hd: the HD renderer's font notes (assets/hd/fonts/fonts.txt: how to draw each at N x).
check: the sheets and sprites are what the recipes make (nothing written).

The sources are in assets/fonts/source/ with their licences (assets/fonts/source/CREDITS.txt).

A recipe (assets/fonts/NAME.txt), one setting per line, '#' lines are comments:

  source FILE        a BDF or TTF font under assets/fonts/source/
  size N             a TTF's pixel size (rasterised without anti-aliasing)
  height N           the font's height (assets/layout.txt), the cell's rows
  baseline N         the rows above the baseline (the source's baseline lands under row N - 1)
  gap N              blank columns after each glyph's ink: its advance is ink + gap
  space N            the space's advance
  style S            how the 2-bit colours are used (the game's, see STYLES): plain, king,
                     emboss, plate
  chars TEXT         the characters the font has, with those of the corrections (the rest
                     are left empty: the game skips them, which hides its mark-up
                     characters); the original fonts' sets
  capitals           the small letters drawn as the capitals (a capitals-only font)
  narrow CHARS       these glyphs one column narrower where a column only repeats its
                     neighbour's (the middle one first: 5-pixel small letters to 4)
  stretch            each glyph of 4 rows or more one row taller (a 5-row capital to 6, a 4-row
                     small letter to 5; the baseline kept): the first row from the second on
                     that repeats the next is doubled (a stem), else the second

then the hand corrections, each a glyph replaced after rasterising and before the style:

  glyph C [advance N]    C a character (or U+XXXX); then `height` rows, top to bottom:
  .#...                  '#' ink, '.' blank; 1-3 a colour of its own (kept by the style);
  ...                    the advance is the rows' width + gap unless given

Glyphs are drawn from the cell's left edge; the width row under each cell marks the advance."""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFilter, ImageFont  # noqa: E402

import packlib  # noqa: E402

FONTS = ['FONTTINY', 'FONTSMAL', 'FONTKING', 'FONT-NP', 'FONTINTR']
SOURCE = 'fonts/source'
CELL_WIDTH = 12
SHEET_COLOURS = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 0, 255), (0, 255, 0)]
MARKER = 4

# How each font's text uses the 2-bit colours (from the game's code: font_set_colors' callers):
#  plain   every pixel colour 1 (the small fonts: the game sets 1-3 to the same colour);
#  king    colour 3 (the King's words: 3 is set to his dark ink, 1 and 2 to lighter ones);
#  emboss  colour 1 the ink, 2 a shadow under it (messages and menus: 1 the text, 2 the style's
#          shadow, 3 a dark edge);
#  plate   colour 2 the ink, 1 a dark shadow down and to the right (the name plates: 1-3 dark to
#          light shades of the plate's metal).
STYLES = ('plain', 'king', 'emboss', 'plate')


# ---- reading the sources ----

def read_bdf(path):
    """A BDF font: {code: (rows of 0/1, x offset, y of the top row above the baseline)}."""
    glyphs = {}
    with open(path) as f:
        text = f.read()
    for m in re.finditer(r'ENCODING (-?\d+).*?BBX (-?\d+) (-?\d+) (-?\d+) (-?\d+)\s+BITMAP\s+(.*?)ENDCHAR', text, re.S):
        code, w, h, xo, yo = (int(v) for v in m.groups()[:5])
        if code < 0:
            continue
        rows = []
        for line in m.group(6).split():
            v, bits = int(line, 16), 4 * len(line)
            rows.append([(v >> (bits - 1 - x)) & 1 for x in range(w)])
        glyphs[code] = (rows, xo, yo + h)
    return glyphs


def read_ttf(path, size, codes):
    """A TTF font at a pixel size, without anti-aliasing: the same form as read_bdf."""
    font = ImageFont.truetype(path, size)
    ascent, _ = font.getmetrics()
    glyphs = {}
    for code in codes:
        im = Image.new('1', (4 * size, 3 * size), 0)
        d = ImageDraw.Draw(im)
        d.fontmode = '1'
        d.text((size, size), chr(code), font=font, fill=1)
        box = im.getbbox()
        if not box:
            glyphs[code] = ([], 0, 0)
            continue
        x0, y0, x1, y1 = box
        rows = [[1 if im.getpixel((x, y)) else 0 for x in range(x0, x1)] for y in range(y0, y1)]
        glyphs[code] = (rows, x0 - size, size + ascent - y0)
    return glyphs


# ---- recipes ----

def char_of(token):
    if token.upper().startswith('U+'):
        return chr(int(token[2:], 16))
    if token == 'space':
        return ' '
    if len(token) != 1:
        raise ValueError('not a character: %r' % token)
    return token


def read_recipe(path):
    r = {'gap': 1, 'space': None, 'style': 'plain', 'capitals': False, 'stretch': False, 'narrow': '', 'size': None,
         'glyphs': {}, 'advances': {}}
    with open(path) as f:
        lines = f.read().split('\n')
    i = 0
    while i < len(lines):
        line = lines[i].rstrip()
        i += 1
        if not line.strip() or line.startswith('#'):
            continue
        key, _, rest = line.partition(' ')
        if key == 'glyph':
            words = rest.split()
            c = char_of(words[0])
            if len(words) >= 3 and words[1] == 'advance':
                r['advances'][c] = int(words[2])
            rows = lines[i:i + r['height']]
            i += r['height']
            if len(rows) != r['height'] or len({len(x.rstrip()) for x in rows}) != 1:
                raise ValueError('%s: glyph %r: %d rows of one width wanted' % (path, c, r['height']))
            r['glyphs'][c] = [x.rstrip() for x in rows]
        elif key in ('size', 'height', 'baseline', 'gap', 'space'):
            r[key] = int(rest)
        elif key in ('chars', 'narrow'):
            r[key] = rest
        elif key in ('source', 'style'):
            r[key] = rest.strip()
        elif key in ('capitals', 'stretch'):
            r[key] = True
        else:
            raise ValueError('%s: unknown setting %r' % (path, key))
    if r['style'] not in STYLES:
        raise ValueError('%s: unknown style %r' % (path, r['style']))
    return r


def source_glyphs(recipe):
    path = packlib.pack_path(SOURCE, recipe['source'])
    codes = range(32, 127)
    if path.lower().endswith('.bdf'):
        return read_bdf(path)
    return read_ttf(path, recipe['size'], codes)


def build_font(recipe):
    """{char: (rows of values 0-3, advance)} for the font's characters."""
    src = source_glyphs(recipe)
    h, base, gap = recipe['height'], recipe['baseline'], recipe['gap']
    out = {}
    for c in recipe['chars'] + ''.join(g for g in recipe['glyphs'] if g not in recipe['chars']):
        if c in recipe['glyphs']:
            rows = recipe['glyphs'][c]
            width = len(rows[0])
            cell = [[{'#': 1, '.': 0}.get(v, int(v) + 10 if v in '123' else 0) for v in row] for row in rows]
        else:
            code = ord(c.upper()) if recipe['capitals'] and c.islower() else ord(c)
            rows, xo, top = src.get(code, ([], 0, 0))
            if recipe['stretch'] and len(rows) >= 4:
                rows, top = stretch(rows), top + 1
            if c in recipe['narrow']:
                rows = narrow(rows)
            # trimmed to the ink's columns (a proportional font)
            cols = [x for x in range(len(rows[0]) if rows else 0) if any(r[x] for r in rows)]
            x0, x1 = (cols[0], cols[-1] + 1) if cols else (0, 0)
            width = x1 - x0
            cell = [[0] * width for _ in range(h)]
            for y, row in enumerate(rows):
                cy = base - top + y
                if 0 <= cy < h:
                    for x in range(x0, x1):
                        if row[x]:
                            cell[cy][x - x0] = 1
        if c == ' ':
            advance = recipe['space'] if recipe['space'] is not None else width + gap
        else:
            advance = recipe['advances'].get(c, width + gap)
        cell = [row + [0] * max(0, advance - width) for row in cell]
        out[c] = (shade(cell, recipe['style'], advance), advance)
    return out


def narrow(rows):
    """One column less: the column nearest the middle that equals a neighbour in every row."""
    w = len(rows[0]) if rows else 0
    for x in sorted(range(1, w - 1), key=lambda x: abs(2 * x - (w - 1))):
        if all(r[x] == r[x - 1] for r in rows) or all(r[x] == r[x + 1] for r in rows):
            return [r[:x] + r[x + 1:] for r in rows]
    return rows


def stretch(rows):
    for r in range(1, len(rows) - 1):
        if rows[r] == rows[r + 1]:
            break
    else:
        r = 1
    return rows[:r + 1] + rows[r:]


def shade(cell, style, advance):
    """The style's colours (STYLES): ink (1) to its colour, shadows added inside the cell;
    values a correction gave (11-13) kept as 1-3."""
    h = len(cell)
    w = max(advance, len(cell[0]) if cell else 0)
    ink = {'plain': 1, 'king': 3, 'emboss': 1, 'plate': 2}[style]
    out = [[0] * w for _ in range(h)]

    def is_ink(x, y):
        return 0 <= y < h and 0 <= x < len(cell[y]) and cell[y][x] == 1

    for y in range(h):
        for x in range(len(cell[y])):
            v = cell[y][x]
            if v >= 10:
                out[y][x] = v - 10
            elif v == 1:
                out[y][x] = ink
    for y in range(h):
        for x in range(w):
            if out[y][x] or (x < len(cell[y]) and cell[y][x] >= 10):
                continue
            if style == 'emboss' and is_ink(x, y - 1):
                out[y][x] = 2
            elif style == 'plate' and is_ink(x - 1, y - 1) and x < advance - 1:
                out[y][x] = 1
    return [row[:advance] for row in out]


def write_sheet(font, height, path):
    cw, ch = CELL_WIDTH, height + 1
    W = 16 * cw
    px = bytearray(W * 8 * ch)
    for c, (rows, advance) in font.items():
        code = ord(c) & 127
        x0, y0 = (code % 16) * cw, (code // 16) * ch
        if advance > cw:
            raise ValueError('%r: advance %d wider than the cell' % (c, advance))
        for y, row in enumerate(rows):
            for x, v in enumerate(row):
                px[(y0 + y) * W + x0 + x] = v
        for x in range(advance):
            px[(y0 + height) * W + x0 + x] = MARKER
    if path:
        packlib.save_indexed(path, W, 8 * ch, bytes(px), SHEET_COLOURS + [(0, 0, 0)] * 251)
    return bytes(px)


def show(name, font):
    print('%s:' % name)
    for c, (rows, advance) in sorted(font.items()):
        print('  %r advance %d' % (c, advance))
        for row in rows:
            print('    ' + ''.join('.#23'[v] if v != 1 else '#' for v in row))


def no_longer_placeholders(rels):
    """tools/make_placeholders.py keeps its hands off these (assets/placeholders.txt)."""
    listing = packlib.pack_path('placeholders.txt')
    if not os.path.exists(listing):
        return
    with open(listing) as f:
        made = set(f.read().split())
    if made & set(rels):
        with open(listing, 'w') as f:
            f.write('\n'.join(sorted(made - set(rels))) + '\n')


def fonts_command(args):
    differ = 0
    for name in args.names or FONTS:
        recipe = read_recipe(packlib.pack_path('fonts', name + '.txt'))
        font = build_font(recipe)
        if args.show:
            show(name, font)
        rel = 'fonts/%s.png' % name
        if args.check:
            want = write_sheet(font, recipe['height'], None)
            have = Image.open(packlib.pack_path(rel))
            if have.mode != 'P' or have.tobytes() != want:
                print('%s differs from what its recipe makes' % rel)
                differ += 1
            continue
        write_sheet(font, recipe['height'], packlib.pack_path(rel))
        no_longer_placeholders([rel])
        widths = [a for c, (_, a) in font.items() if c != ' ']
        print('%s: %d characters, height %d, advances %d-%d' % (rel, len(font), recipe['height'], min(widths),
                                                                max(widths)))
    return 1 if differ else 0


# ---- the Declaration's handwriting ----

# The signature on the Declaration (src/game/independence.c, declaration_show_body): the
# leader's name letter by letter, each letter a sprite set whose sprite 0 is blank (its width
# is the step to the next letter) and whose sprites 1 to 10 (capitals; small letters 1 to 7)
# are drawn in turn over each other, 5 ticks apart: the letter being written. The flourish
# (DEC-SQIG, 1 to 10) ends it. The writing rises: each capital 3 pixels, each small letter 2,
# a space 1 (and steps 3).
DECLARATION = {
    'source': 'pinyon-script/PinyonScript-Regular.ttf',
    'scale': 8,             # rasterised this many times larger, then reduced
    'cap_height': 11,       # pixels: a capital (its E) from the baseline up
    'x_height': 6,          # pixels: a small letter (its x); a script's small letters are small
                            #   beside its capitals, so they are scaled on their own
    'weight': 0.3,          # pixels added to the strokes' width (hairlines vanish otherwise)
    'baseline': 14,         # the rows above the baseline in the 22-row sprite
    'ink': 252,             # colours of the pack palette every screen shares: dark brown ink,
    'edge': 137,            #   a lighter brown where the ink only partly covers a pixel
    'cover': 0.5,           # the coverage for the ink colour
    'cover_edge': 0.25,     # ... for the lighter one
}
DECLARATION_SETS = [('DEC-UPP%s' % chr(65 + k), chr(65 + k), 11) for k in range(26)] + \
                   [('DEC-LOW%s' % chr(65 + k), chr(97 + k), 8) for k in range(26)]
SIGNATURE_START = (126, 148)    # where the game starts the signature


def layout_sizes():
    sizes = {}
    with open(packlib.pack_path('layout.txt')) as f:
        for line in f:
            w = line.split()
            if len(w) >= 5 and w[0] == 'sprite':
                sizes[(w[1], int(w[2]))] = (int(w[3]), int(w[4]))
    return sizes


def coverage_letter(font, text, scale, width, height, baseline, weight=0):
    """The letter at the scale in a width x height grid: its advance centred on the sprite's
    width (script letters reach into their neighbours'), its baseline under row `baseline`,
    its strokes `weight` pixels wider."""
    W, H = width * scale, height * scale
    im = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(im)
    adv = font.getlength(text)
    d.text(((W - adv) / 2, baseline * scale), text, font=font, fill=255, anchor='ls')
    k = int(round(weight * scale))
    if k > 1:
        im = im.filter(ImageFilter.MaxFilter(k | 1))
    return im


def to_colours(im, scale, cfg):
    """The coverage reduced to pixels: the ink colour, the edge colour or nothing (0)."""
    w, h = im.size[0] // scale, im.size[1] // scale
    cov = im.resize((w, h), Image.BOX)
    return [[cfg['ink'] if v >= cfg['cover'] else cfg['edge'] if v >= cfg['cover_edge'] else 0
             for v in (cov.getpixel((x, y)) / 255 for x in range(w))] for y in range(h)]


def frames_in_order(full, order, frames):
    """Sprite 0 blank, then `frames` sprites each with more of the letter's pixels (in `order`,
    a key for each pixel: the pen's way), the last the whole letter."""
    h, w = len(full), len(full[0])
    ink = sorted((order(x, y), x, y) for y in range(h) for x in range(w) if full[y][x])
    out = [[[packlib.TRANSPARENT] * w for _ in range(h)]]
    for f in range(1, frames + 1):
        done = {(x, y) for _, x, y in ink[:(len(ink) * f + frames - 1) // frames]}
        out.append([[full[y][x] if (x, y) in done else packlib.TRANSPARENT for x in range(w)] for y in range(h)])
    return out


def letter_frames(font, text, width, height, frames, cfg):
    """A letter being written: the pen goes from left to right, a little ahead at the top as
    the hand slants (a diagonal sweep over the finished letter)."""
    full = to_colours(coverage_letter(font, text, cfg['scale'], width, height, cfg['baseline'], cfg['weight']),
                      cfg['scale'], cfg)
    return frames_in_order(full, lambda x, y: x + 0.45 * (height - y), frames)


def flourish_frames(width, height, frames, cfg):
    """The flourish after the name: from the last letter's baseline a stroke rising to the right
    into a loop, then a long tail back down and out to the right, drawn along its way."""
    import math
    scale = cfg['scale']
    W, H = width * scale, height * scale
    base = cfg['baseline'] * scale
    pts = []
    for i in range(241):
        t = i / 240
        if t < 0.45:            # the rising entry stroke and the loop
            a = t / 0.45
            x = 0.05 * W + 0.45 * W * a + 0.12 * W * math.sin(2 * math.pi * a)
            y = base - 0.45 * H * math.sin(math.pi * a * 0.5) + 0.1 * H * (1 - math.cos(2 * math.pi * a))
        else:                   # the tail: down and out, flattening
            a = (t - 0.45) / 0.55
            x = 0.5 * W + 0.47 * W * a
            y = base - 0.45 * H + 0.55 * H * math.sin(math.pi * a * 0.6) - 0.08 * H * a
        pts.append((x, y))
    im = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(im)
    # thicker where the pen goes down (a quill's shade), thin up
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        w = scale * (1.4 if y1 > y0 else 0.9)
        d.line([(x0, y0), (x1, y1)], fill=255, width=int(w))
        d.ellipse([x1 - w / 2, y1 - w / 2, x1 + w / 2, y1 + w / 2], fill=255)
    full = to_colours(im, scale, cfg)
    order = {}
    for i, (px, py) in enumerate(pts):
        cx, cy = int(px // scale), int(py // scale)
        for yy in range(cy - 1, cy + 2):
            for xx in range(cx - 1, cx + 2):
                order.setdefault((xx, yy), i)
    return frames_in_order(full, lambda x, y: order.get((x, y), len(pts)), frames)


def declaration_sprites(cfg=DECLARATION, only=None):
    """{(set, index): rows of colour numbers} for every sprite of the handwriting."""
    sizes = layout_sizes()
    scale = cfg['scale']
    path = packlib.pack_path(SOURCE, cfg['source'])

    def sized(sample, pixels):
        """The font at the size whose `sample` letter is `pixels` tall (at the scale)."""
        box = ImageFont.truetype(path, 100 * scale).getbbox(sample, anchor='ls')
        return ImageFont.truetype(path, int(round(100 * scale * pixels * scale / -box[1])))

    fonts = {True: sized('E', cfg['cap_height']), False: sized('x', cfg['x_height'])}
    out = {}
    for name, letter, count in DECLARATION_SETS:
        if only and letter not in only:
            continue
        w, h = sizes[(name, 0)]
        for i, rows in enumerate(letter_frames(fonts[letter.isupper()], letter, w, h, count - 1, cfg)):
            out[(name, i)] = rows
    if not only:
        w, h = sizes[('DEC-SQIG', 0)]
        for i, rows in enumerate(flourish_frames(w, h, 10, cfg)):
            out[('DEC-SQIG', i)] = rows
    return out


def signature(sprites, name, background):
    """The name signed as the game signs it (declaration_show_body) on a copy of `background`
    (an RGB image of the screen): each letter's last sprite at the pen, the pen stepping by the
    letter's width and rising; the flourish once past x 220 (or at another character), as the
    game does (a short name has none)."""
    pal, _ = packlib.pack_palette()
    im = background.copy()
    x, y = SIGNATURE_START
    last = {}
    for (n, i), rows in sprites.items():
        if i >= last.get(n, (-1,))[0]:
            last[n] = (i, rows)
    for c in name:
        if x >= 220 or not (c.isalpha() or c in ' .,-\''):
            n, rise = 'DEC-SQIG', -4
        elif not c.isalpha():
            x, y = x + 3, y - 1
            continue
        else:
            n, rise = ('DEC-UPP' + c, -3) if c.isupper() else ('DEC-LOW' + c.upper(), -2)
        if n not in last:
            break
        rows = last[n][1]
        for yy, row in enumerate(rows):
            for xx, v in enumerate(row):
                if v != packlib.TRANSPARENT and 0 <= x + xx < im.width and 0 <= y + yy < im.height:
                    im.putpixel((x + xx, y + yy), tuple(pal[v]))
        x, y = x + len(rows[0]), y + rise
        if n == 'DEC-SQIG':
            break
    return im


def save_sprite(path, rows):
    pal, _ = packlib.pack_palette()
    h, w = len(rows), len(rows[0])
    packlib.save_indexed(path, w, h, bytes(v for row in rows for v in row), pal, packlib.TRANSPARENT)


def declaration_command(args):
    sprites = declaration_sprites(only=args.letters)
    differ = 0
    for (name, i), rows in sorted(sprites.items()):
        rel = 'sprites/%s/%03d.png' % (name, i)
        path = packlib.pack_path(rel)
        if args.check:
            im = Image.open(path)
            if im.size != (len(rows[0]), len(rows)) or im.tobytes() != bytes(v for r in rows for v in r):
                differ += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        save_sprite(path, rows)
    if args.check:
        if differ:
            print('declaration: %d sprites differ from what make_font.py makes' % differ)
        return 1 if differ else 0
    no_longer_placeholders(['sprites/%s/%03d.png' % k for k in sprites])
    print('declaration: %d sprites written' % len(sprites))
    if args.preview:
        preview(sprites, args.preview)
    return 0


def preview(sprites, path, zoom=4):
    """The finished letters (capitals, small letters, the flourish) on a parchment colour,
    enlarged."""
    pal, _ = packlib.pack_palette()
    last = {}
    for (name, i), rows in sprites.items():
        if i >= last.get(name, (-1,))[0]:
            last[name] = (i, rows)
    lines = [[n for n in sorted(last) if n.startswith(p)] for p in ('DEC-UPP', 'DEC-LOW', 'DEC-SQIG')]
    W = max(sum(len(last[n][1][0]) + 2 for n in line) for line in lines) + 4
    im = Image.new('RGB', (W, 24 * len(lines) + 4), (222, 205, 160))
    for k, line in enumerate(lines):
        x, y = 2, 2 + 24 * k
        for n in line:
            rows = last[n][1]
            for yy, row in enumerate(rows):
                for xx, v in enumerate(row):
                    if v != packlib.TRANSPARENT:
                        im.putpixel((x + xx, y + yy), tuple(pal[v]))
            x += len(rows[0]) + 2
    # two signatures where the game puts them (a long one reaches the flourish)
    page = Image.new('RGB', (320, 200), (222, 205, 160))
    for k, name in enumerate(('Peter Stuyvesant', 'Pocahontas Washington Jefferson')):
        sig = signature(sprites, name, page).crop((110, 95, 300, 175))
        im2 = Image.new('RGB', (max(im.width, 2 * sig.width + 6), im.height + sig.height + 4), (0, 0, 0))
        im2.paste(im, (0, 0))
        im2.paste(sig, (k * (sig.width + 6), im.height + 4)) if k else None
        if not k:
            im2.paste(sig, (0, im.height + 4))
            first = im2
        else:
            first.paste(sig, (sig.width + 6, im.height + 4))
            im = first
    im = im.resize((im.width * zoom, im.height * zoom), Image.NEAREST)
    im.save(path)


# ---- the HD renderer's notes ----

HD_NOTE = """# The fonts for the HD renderer (docs/ASSETS.md, "HD fonts"). Made by tools/make_font.py hd.
# The five game fonts are pixel art: at N times the resolution each pixel of the sheet
# assets/fonts/NAME.png is drawn N x N (nearest neighbour); there is no finer form.
# The Declaration's handwriting (sprites DEC-UPPA..Z, DEC-LOWA..Z) comes from a vector font:
# rasterise each letter afresh at N x with the numbers below times N (the 1x sprites are made
# the same way at 8x and reduced), anti-aliased in full colour, in a dark brown ink.
# font NAME SOURCE (under assets/fonts/source/) pixel HEIGHT
# handwriting SOURCE vector SETTING VALUE ... (pixels at 1x)
"""


def hd_command(args):
    os.makedirs(packlib.pack_path('hd', 'fonts'), exist_ok=True)
    lines = [HD_NOTE]
    for name in FONTS:
        r = read_recipe(packlib.pack_path('fonts', name + '.txt'))
        lines.append('font %s %s pixel %d\n' % (name, r['source'], r['height']))
    c = DECLARATION
    lines.append('handwriting %s vector cap_height %d x_height %d weight %.2f baseline %d sprite_height 22 '
                 'ink #%02x%02x%02x\n' % ((c['source'], c['cap_height'], c['x_height'], c['weight'], c['baseline'])
                                          + tuple(packlib.pack_palette()[0][c['ink']])))
    with open(packlib.pack_path('hd', 'fonts', 'fonts.txt'), 'w') as f:
        f.write(''.join(lines))
    print('hd/fonts/fonts.txt written')
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('command', nargs='?', default='fonts', choices=['fonts', 'declaration', 'hd', 'check'])
    ap.add_argument('names', nargs='*', help='fonts: the fonts to make (all by default)')
    ap.add_argument('--show', action='store_true', help='fonts: print the glyphs')
    ap.add_argument('--letters', help='declaration: only these letters (no flourish)')
    ap.add_argument('--preview', help='declaration: also an enlarged preview PNG here')
    args = ap.parse_args(argv)
    args.check = args.command == 'check'
    if args.command == 'check':
        return fonts_command(args) | declaration_command(args)
    if args.command == 'declaration':
        return declaration_command(args)
    if args.command == 'hd':
        return hd_command(args)
    return fonts_command(args)


if __name__ == '__main__':
    sys.exit(main())
