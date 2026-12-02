"""Generated art into the free asset pack (docs/ART_SPEC.md):

  import_art.py job JOB IMAGE [options]
      an image made for a job of assets/art_spec.json (a sheet or a single picture): cut into its
      grid, the background keyed out, each piece trimmed, scaled to its sprite's size, quantised
      to the pack palette and written into assets/; then what is derived from it (darkened
      buildings, partial-load goods, the map's joined relief variants, handwriting variants ...)
  import_art.py entry ID IMAGE [options]
      one picture or sprite (ID as in the spec: picture/NAME, sprite/NAME/nnn) from any image
  import_art.py sheet NAME IMAGE --grid COLSxROWS [--first N] [options]
      a sheet of your own layout into the sprites of set NAME, in reading order from sprite N
  import_art.py derive [ID ...]
      remake the derived sprites (all, or those derived from the given ones)
  import_art.py video PART CLIP [CLIP ...] [--large]
      the opening or the ending (PART: opening | ending) from video clips, in the shot list's
      order: MPEG-1 video + MP2 audio (assets/video/OPENING.MPG, CLOSING.MPG), 320x200 in the
      game's colours (--large: also 640x400, *-L.MPG); needs ffmpeg
  import_art.py status
      how many entries are still placeholders, per family

Options: --key auto|#RRGGBB (the background to remove; auto: the image's border colour),
--tolerance N (colour distance keyed out, default 60), --dither 0..1 (error diffusion strength,
default 0.5 for pictures, 0 for sprites), --fill F (the part of the sprite's box the drawing may
fill, default 1.0), --outline (a dark outline around sprites), --own-colours (a picture with its
own palette gets up to 100 colours of its own: palette 152-251), --variant N (which handwriting
variant an import of a letters job is, 1-3), --dry-run, --pack DIR, --hd-scale K (the full-colour
copies' size, below).

Each image is also kept in full colour for the HD layer (docs/HD.md): assets/hd/pictures/NAME.png and
assets/hd/sprites/NAME/nnn.png, made the same way at K times the game's size (default 8, the HD
layer's largest; less when the image given is smaller than that), so nothing needs generating again
when the HD layer is used. The 256-colour versions stay what the classic renderer and the tests use.

Pixels never come from the original game: only from the image given."""
import argparse
import colorsys  # noqa: F401  (kept for callers that tint)
import json
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import packlib  # noqa: E402

WEIGHTS = np.array([30.0, 59.0, 11.0])


# ---- the spec ----

def load_spec(pack):
    with open(os.path.join(pack, 'art_spec.json')) as f:
        return json.load(f)


def hd_entry_path(pack, eid):
    """The full-colour copy of an entry (the HD layer's art, docs/ASSETS.md)."""
    return entry_path(os.path.join(pack, 'hd'), eid)


def save_hd(path, rgba, dry_run=False):
    if dry_run:
        print('  (dry run) %s %dx%d' % (path, rgba.width, rgba.height))
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    rgba.save(path)


def hd_factor(source_w, source_h, w, h, most):
    """How many times the game's w x h the full-colour copy is: `most`, or less when the source
    image is smaller (never enlarged: the copy keeps the source's full size), at least 1."""
    return max(1.0, min(float(most), source_w / w, source_h / h))


def entry_path(pack, eid):
    kind, rest = eid.split('/', 1)
    if kind == 'picture':
        return os.path.join(pack, 'pictures', rest + '.png')
    name, index = rest.rsplit('/', 1)
    return os.path.join(pack, 'sprites', name, index + '.png')


def placeholders(pack):
    path = os.path.join(pack, 'placeholders.txt')
    if not os.path.exists(path):
        return set()
    with open(path) as f:
        return set(f.read().split())


def mark_imported(pack, eids):
    """The entries are no longer placeholders (tools/make_placeholders.py keeps its hands off)."""
    path = os.path.join(pack, 'placeholders.txt')
    if not os.path.exists(path):
        return
    made = placeholders(pack)
    for eid in eids:
        made.discard(os.path.relpath(entry_path(pack, eid), pack).replace(os.sep, '/'))
    with open(path, 'w') as f:
        f.write('\n'.join(sorted(made)) + '\n')


# ---- colours ----

def palette(pack):
    colours, flags = packlib.read_gpl(os.path.join(pack, 'palette', 'VICEROY.gpl'))
    return np.array([packlib.from6(packlib.to6(c)) for c in colours], dtype=float), flags


def allowed_indices(kind, own=False):
    """Sprites: the colours every screen shares (0-151 and 252-255, but not colour 0, the map's
    see-through one, nor 253, the transparent one, nor the water's cycled 120-127). Pictures: those, and their own (152-251) when
    they have own colours, else the pack palette's."""
    shared = [i for i in packlib.SHARED if i not in (packlib.MASK, packlib.TRANSPARENT) and i not in packlib.CYCLED]
    return shared if kind == 'sprite' else shared + packlib.FREE


def quantise(rgb, alpha, pal, allowed, dither):
    """rgb: HxWx3 float; alpha: HxW bool (opaque) or None. Floyd-Steinberg with the error scaled by
    `dither` (0: nearest colour). Returns HxW uint8 colour numbers (TRANSPARENT where not opaque)."""
    h, w, _ = rgb.shape
    cand = pal[allowed]
    idx = np.array(allowed, dtype=np.uint8)
    out = np.full((h, w), packlib.TRANSPARENT, dtype=np.uint8)
    if dither <= 0:
        flat = np.clip(rgb.reshape(-1, 3).astype(float), 0, 255)
        best = np.empty(len(flat), dtype=np.int64)
        for s in range(0, len(flat), 4096):
            d = (((flat[s:s + 4096, None, :] - cand[None]) ** 2) * WEIGHTS).sum(axis=2)
            best[s:s + 4096] = d.argmin(axis=1)
        q = idx[best].reshape(h, w)
        return np.where(alpha, q, packlib.TRANSPARENT).astype(np.uint8) if alpha is not None else q
    work = rgb.astype(float).copy()
    for y in range(h):
        row = work[y]
        for x in range(w):
            if alpha is not None and not alpha[y, x]:
                continue
            p = np.clip(row[x], 0, 255)
            d = (((cand - p) ** 2) * WEIGHTS).sum(axis=1)
            k = int(d.argmin())
            out[y, x] = idx[k]
            if dither > 0:
                err = (p - cand[k]) * dither
                if x + 1 < w:
                    row[x + 1] += err * 7 / 16
                if y + 1 < h:
                    if x > 0:
                        work[y + 1, x - 1] += err * 3 / 16
                    work[y + 1, x] += err * 5 / 16
                    if x + 1 < w:
                        work[y + 1, x + 1] += err * 1 / 16
    return out


def own_colours(rgb, pal, count=100):
    """Up to `count` colours for a picture's own palette range (152-251): the median cut of the
    picture's colours."""
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), 'RGB')
    q = im.quantize(colors=count, method=Image.Quantize.MEDIANCUT)
    p = q.getpalette()[:3 * count]
    new = pal.copy()
    for k in range(count):
        c = p[3 * k:3 * k + 3] if 3 * k + 2 < len(p) else [0, 0, 0]
        new[152 + k] = packlib.from6(packlib.to6(tuple(c)))
    return new


def save(path, pixels, pal, transparent, dry_run=False):
    if dry_run:
        print('  (dry run) %s %dx%d' % (path, pixels.shape[1], pixels.shape[0]))
        return
    colours = [tuple(int(v) for v in c) for c in pal]
    packlib.save_indexed(path, pixels.shape[1], pixels.shape[0], pixels.tobytes(), colours,
                         packlib.TRANSPARENT if transparent else None)


# ---- cutting, keying, scaling ----

def key_colour(im, key):
    if key and key != 'auto':
        k = key.lstrip('#')
        return np.array([int(k[i:i + 2], 16) for i in (0, 2, 4)], dtype=float)
    a = np.asarray(im.convert('RGB'), dtype=float)
    border = np.concatenate([a[0], a[-1], a[:, 0], a[:, -1]])
    return np.median(border, axis=0)


def key_out(im, key, tolerance):
    """RGBA with the background colour made transparent (a soft edge over 1.5 x tolerance) and its
    tint removed from the edges."""
    a = np.asarray(im.convert('RGBA'), dtype=float)
    rgb, alpha = a[..., :3], a[..., 3] / 255
    dist = np.sqrt(((rgb - key) ** 2).sum(axis=2))
    soft = np.clip((dist - tolerance) / (tolerance * 0.5), 0, 1)
    alpha = np.minimum(alpha, soft)
    # despill: pull edge pixels away from the key colour
    edge = (alpha > 0) & (alpha < 1)
    if edge.any():
        t = (1 - alpha[edge])[:, None]
        rgb[edge] = np.clip((rgb[edge] - key * t) / np.maximum(1 - t, 0.2), 0, 255)
    out = np.dstack([rgb, alpha * 255]).astype(np.uint8)
    return Image.fromarray(out, 'RGBA')


def cells(im, cols, rows, inset=0.0):
    w, h = im.size
    for r in range(rows):
        for c in range(cols):
            x0, x1 = c * w / cols, (c + 1) * w / cols
            y0, y1 = r * h / rows, (r + 1) * h / rows
            dx, dy = (x1 - x0) * inset, (y1 - y0) * inset
            yield im.crop((int(x0 + dx), int(y0 + dy), int(x1 - dx), int(y1 - dy)))


def trim(im):
    box = im.getchannel('A').point(lambda v: 255 if v >= 128 else 0).getbbox()
    return im.crop(box) if box else None


def resize_rgba(im, size):
    """Downscale with premultiplied alpha (no dark or coloured fringes)."""
    a = np.asarray(im, dtype=float)
    a[..., :3] *= a[..., 3:4] / 255
    pre = Image.fromarray(a.astype(np.uint8), 'RGBA')
    small = np.asarray(pre.resize(size, Image.LANCZOS, reducing_gap=3.0), dtype=float)
    al = small[..., 3:4]
    small[..., :3] = np.where(al > 0, small[..., :3] * 255 / np.maximum(al, 1), 0)
    return Image.fromarray(np.clip(small, 0, 255).astype(np.uint8), 'RGBA')


def fit(im, w, h, mode, fill=1.0):
    """The drawing (trimmed RGBA) placed in a w x h sprite: scaled to fit inside the box's `fill`,
    at the bottom centre (fit-bottom) or the centre."""
    t = trim(im)
    if t is None:
        return Image.new('RGBA', (w, h), (0, 0, 0, 0))
    bw, bh = max(1, int(w * fill)), max(1, int(h * fill))
    s = min(bw / t.width, bh / t.height)
    size = (max(1, round(t.width * s)), max(1, round(t.height * s)))
    small = resize_rgba(t, size)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    x = (w - size[0]) // 2
    y = h - size[1] if mode == 'fit-bottom' else (h - size[1]) // 2
    out.paste(small, (x, y))
    return out


def cover(im, w, h):
    """Cropped to the aspect and scaled to exactly w x h (pictures, illustrations)."""
    im = im.convert('RGB')
    s = max(w / im.width, h / im.height)
    cw, ch = w / s, h / s
    x0, y0 = (im.width - cw) / 2, (im.height - ch) / 2
    return im.resize((w, h), Image.LANCZOS, box=(x0, y0, x0 + cw, y0 + ch), reducing_gap=3.0).convert('RGBA')


def seamless(im, band=0.18):
    """Edges blended with the opposite ones, so copies of the tile join without a seam."""
    a = np.asarray(im.convert('RGB'), dtype=float)
    h, w, _ = a.shape
    out = a.copy()
    bx, by = max(1, int(w * band)), max(1, int(h * band))
    for x in range(bx):
        t = 0.5 * (1 - x / bx)
        out[:, x] = (1 - t) * a[:, x] + t * a[:, w - 1 - x]
        out[:, w - 1 - x] = (1 - t) * a[:, w - 1 - x] + t * a[:, x]
    a = out.copy()
    for y in range(by):
        t = 0.5 * (1 - y / by)
        out[y] = (1 - t) * a[y] + t * a[h - 1 - y]
        out[h - 1 - y] = (1 - t) * a[h - 1 - y] + t * a[y]
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')


def add_outline(im, colour=(30, 20, 10)):
    a = np.asarray(im).copy()
    op = a[..., 3] >= 128
    ring = np.zeros_like(op)
    ring[1:] |= op[:-1]
    ring[:-1] |= op[1:]
    ring[:, 1:] |= op[:, :-1]
    ring[:, :-1] |= op[:, 1:]
    ring &= ~op
    a[ring] = list(colour) + [255]
    return Image.fromarray(a, 'RGBA')


# ---- writing an entry ----

class Importer:
    def __init__(self, args):
        self.args = args
        self.pack = args.pack
        self.spec = load_spec(self.pack)
        self.by_id = {e['id']: e for e in self.spec['entries']}
        self.pal, _ = palette(self.pack)
        self.written = []

    def write(self, eid, rgba, own=False):
        e = self.by_id[eid]
        kind = e['kind']
        w, h = e['width'], e['height']
        if rgba.size != (w, h):
            rgba = rgba.resize((w, h), Image.LANCZOS)
        a = np.asarray(rgba.convert('RGBA'), dtype=float)
        dither = self.args.dither if self.args.dither is not None else (0.5 if kind == 'picture' else 0.0)
        pal = self.pal
        allowed = allowed_indices(kind)
        if kind == 'picture' and own and e['name'] != 'COLONY':
            pal = own_colours(a[..., :3], self.pal)
        if kind == 'picture':
            pixels = quantise(a[..., :3], None, pal, allowed, dither)
        else:
            pixels = quantise(a[..., :3], a[..., 3] >= 128, pal, allowed, dither)
        save(entry_path(self.pack, eid), pixels, pal, kind == 'sprite', self.args.dry_run)
        self.written.append(eid)
        print('  %s %dx%d' % (eid, w, h))

    def shape(self, im, w, h, mode, kind, k=1):
        """The image made into the entry's picture at k times its size w x h."""
        w, h = round(w * k), round(h * k)
        if mode in ('cover',) or kind == 'picture':
            return cover(im, w, h)
        if mode == 'tile':
            return cover(seamless(im.convert('RGB')), w, h)
        if mode == 'frame':
            return cover(key_out(im, self.key(im), self.args.tolerance), w, h)
        keyed = key_out(im, self.key(im), self.args.tolerance)
        out = fit(keyed, w, h, mode if mode in ('fit-bottom', 'fit-center') else 'fit-center', self.args.fill)
        if self.args.outline and k == 1:
            out = add_outline(out)
        return out

    def piece(self, eid, im, mode):
        e = self.by_id[eid]
        w, h = e['width'], e['height']
        self.write(eid, self.shape(im, w, h, mode, e['kind']), own=self.args.own_colours)
        k = hd_factor(im.width, im.height, w, h, self.args.hd_scale)
        if self.args.hd_scale > 0:
            self.write_hd(eid, self.shape(im, w, h, mode, e['kind'], k))

    def write_hd(self, eid, rgba):
        save_hd(hd_entry_path(self.pack, eid), rgba.convert('RGBA'), self.args.dry_run)
        print('  %s %dx%d (full colour)' % (hd_entry_path(self.pack, eid), rgba.width, rgba.height))

    def key(self, im):
        return key_colour(im, self.args.key)

    def job(self, jid, path):
        job = next((j for j in self.spec['jobs'] if j['id'] == jid), None)
        if not job:
            sys.exit('no job %s in the spec' % jid)
        im = Image.open(path).convert('RGBA')
        if job['id'] == 'relief':
            return self.relief(im, job)
        inset = 0.04 if job['fit'] == 'tile' else 0.0
        variant = self.args.variant
        for eid, part in zip(job['entries'], cells(im, job['cols'], job['rows'], inset)):
            if not eid:
                continue
            if job['id'].startswith('letters-') and variant:
                # the letter's sprites of this variant: indices v with v % 3 == variant - 1
                name = eid.split('/')[1]
                count = sum(1 for k in self.by_id if k.startswith('sprite/%s/' % name))
                for v in range(variant - 1, count, 3):
                    self.piece('sprite/%s/%03d' % (name, v), part, job['fit'])
                continue
            self.piece(eid, part, job['fit'])
        self.derive(self.written)

    def relief(self, im, job):
        """Mountains, hills and forests: three clumps each, composed into the 16 joined variants of
        each (PHYS0 32-79: the centre clump, and smaller ones towards the sides with the same)."""
        keyed = [trim(key_out(p, self.key(im), self.args.tolerance)) for p in cells(im, 3, 3)]
        biggest = max((max(c.width, c.height) for c in keyed if c is not None), default=13)
        hd = int(hd_factor(biggest, biggest, 13, 13, self.args.hd_scale)) if self.args.hd_scale > 0 else 0
        for f, first in enumerate((32, 48, 64)):
            clumps = [c for c in keyed[3 * f:3 * f + 3] if c is not None]
            if not clumps:
                continue
            for m in range(16):
                for k in (1, hd) if hd else (1,):
                    canvas = Image.new('RGBA', (16 * k, 16 * k), (0, 0, 0, 0))
                    placed = []
                    for bit, (x, y) in ((8, (8, 6)), (2, (3, 11)), (1, (13, 11)), (4, (8, 16))):
                        if m & bit:
                            placed.append((y, x, 9, clumps[(m + bit) % len(clumps)]))
                    placed.append((13, 8, 13, clumps[m % len(clumps)]))
                    for y, x, size, c in sorted(placed, key=lambda p: p[0]):
                        s = size * k / max(c.width, c.height)
                        small = resize_rgba(c, (max(1, round(c.width * s)), max(1, round(c.height * s))))
                        canvas.alpha_composite(small, (max(0, min(16 * k - small.width, x * k - small.width // 2)),
                                                       max(0, min(16 * k - small.height, (y + 2) * k - small.height))))
                    if k == 1:
                        self.write('sprite/PHYS0/%03d' % (first + m), canvas)
                    else:
                        self.write_hd('sprite/PHYS0/%03d' % (first + m), canvas)

    # ---- derived sprites ----

    def derive(self, sources=None):
        sources = set(sources) if sources is not None else None
        for e in self.spec['entries']:
            src = e.get('derived_from')
            if not src or (sources is not None and src not in sources):
                continue
            how = e.get('derive', '')
            if how.startswith('variant'):
                continue    # (handwriting variants: imported with --variant)
            for hd in (False, True):
                path = (hd_entry_path if hd else entry_path)(self.pack, src)
                if os.path.exists(path):
                    self.derive_one(e, how, Image.open(path).convert('RGBA'), hd)

    def derive_one(self, e, how, im, hd):
        """One derived sprite from its source (the 256-colour one, or the full-colour copy)."""
        k = im.width / self.by_id[e['derived_from']]['width'] if hd else 1
        size = (round(e['width'] * k), round(e['height'] * k))
        if how == 'dark':
            a = np.asarray(im, dtype=float)
            a[..., :3] *= 0.55
            im = Image.fromarray(a.astype(np.uint8), 'RGBA')
        elif how == 'partial':
            a = np.asarray(im, dtype=float)
            a[..., :3] = a[..., :3] * 0.6 + 255 * 0.4
            im = Image.fromarray(a.astype(np.uint8), 'RGBA')
        elif how == 'end cap':
            im = im.resize(size, Image.LANCZOS if hd else Image.NEAREST)
            a = np.asarray(im).copy()
            cols = slice(0, round(k)) if e['index'] == 0 else slice(-round(k), None)
            a[:, cols, :3] = (a[:, cols, :3] * 0.5).astype(np.uint8)
            im = Image.fromarray(a, 'RGBA')
        if im.size != size:
            im = fit(im, size[0], size[1], 'fit-bottom')
        if hd:
            self.write_hd(e['id'], im)
        else:
            self.write(e['id'], im)


# ---- video ----

def video(args):
    if not shutil.which('ffmpeg'):
        sys.exit('ffmpeg is needed for video (https://ffmpeg.org)')
    out_dir = os.path.join(args.pack, 'video')
    os.makedirs(out_dir, exist_ok=True)
    name = {'opening': 'OPENING', 'ending': 'CLOSING'}[args.part]
    pal_png = os.path.join(args.pack, 'video', '.palette.png')
    pal, _ = palette(args.pack)
    shared = allowed_indices('sprite') + packlib.FREE
    strip = np.array([pal[i] for i in shared], dtype=np.uint8).reshape(1, -1, 3)
    Image.fromarray(strip, 'RGB').save(pal_png)
    for size, suffix in [((320, 200), '')] + ([((640, 400), '-L')] if args.large else []):
        out = os.path.join(out_dir, name + suffix + '.MPG')
        cmd = video_command(args.clips, pal_png, size, out, args.dither if args.dither is not None else 0.5)
        print(' '.join(cmd))
        if not args.dry_run:
            subprocess.run(cmd, check=True)
    os.remove(pal_png)


def video_command(clips, pal_png, size, out, dither):
    """ffmpeg: the clips one after the other, scaled (and cropped) to size, at 24 frames a second,
    mapped to the game's colours (Bayer dithering by `dither`), muted (the game's music plays),
    to MPEG-1 video with a silent MP2 track (pl_mpeg reads both)."""
    w, h = size
    cmd = ['ffmpeg', '-y']
    for c in clips:
        cmd += ['-i', c]
    cmd += ['-i', pal_png, '-f', 'lavfi', '-i', 'anullsrc=r=44100:cl=stereo']
    n = len(clips)
    parts = ''.join('[%d:v]scale=%d:%d:force_original_aspect_ratio=increase,crop=%d:%d,fps=24,setsar=1[v%d];'
                    % (i, w, h, w, h, i) for i in range(n))
    scale = 0 if dither <= 0 else max(1, min(5, round(5 - 4 * dither)))
    method = 'none' if dither <= 0 else 'bayer:bayer_scale=%d' % scale
    graph = parts + ''.join('[v%d]' % i for i in range(n)) + 'concat=n=%d:v=1:a=0[cat];' % n
    graph += '[cat][%d:v]paletteuse=dither=%s[out]' % (n, method)
    cmd += ['-filter_complex', graph, '-map', '[out]', '-map', '%d:a' % (n + 1), '-shortest',
            '-c:v', 'mpeg1video', '-q:v', '3', '-c:a', 'mp2', '-b:a', '96k', '-f', 'mpeg', out]
    return cmd


def status(args):
    spec = load_spec(args.pack)
    made = placeholders(args.pack)
    rows = {}
    for e in spec['entries']:
        if e.get('video'):
            continue
        rel = os.path.relpath(entry_path(args.pack, e['id']), args.pack).replace(os.sep, '/')
        fam = rows.setdefault(e['family'], [0, 0, 0])
        fam[0] += 1
        if rel in made:
            fam[1] += 1
        elif os.path.exists(entry_path(args.pack, e['id'])):
            fam[2] += 1
    print('%-12s %6s %12s %9s' % ('family', 'total', 'placeholder', 'imported'))
    for f, (t, p, i) in sorted(rows.items()):
        print('%-12s %6d %12d %9d' % (f, t, p, i))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('command', choices=['job', 'entry', 'sheet', 'derive', 'video', 'status'])
    ap.add_argument('args', nargs='*')
    ap.add_argument('--pack', default=packlib.pack_path())
    ap.add_argument('--key', default='auto')
    ap.add_argument('--tolerance', type=float, default=60)
    ap.add_argument('--dither', type=float)
    ap.add_argument('--fill', type=float, default=1.0)
    ap.add_argument('--outline', action='store_true')
    ap.add_argument('--own-colours', action='store_true')
    ap.add_argument('--variant', type=int, default=0)
    ap.add_argument('--grid')
    ap.add_argument('--first', type=int, default=0)
    ap.add_argument('--fit', default='fit-bottom')
    ap.add_argument('--large', action='store_true')
    ap.add_argument('--dry-run', action='store_true')
    ap.add_argument('--hd-scale', type=int, default=8)
    a = ap.parse_args(argv)
    if a.command == 'status':
        return status(a)
    if a.command == 'video':
        a.part, a.clips = a.args[0], a.args[1:]
        return video(a)
    imp = Importer(a)
    if a.command == 'job':
        imp.job(a.args[0], a.args[1])
    elif a.command == 'entry':
        eid, path = a.args
        e = imp.by_id[eid]
        mode = 'cover' if e['kind'] == 'picture' else a.fit
        imp.piece(eid, Image.open(path).convert('RGBA'), mode)
        imp.derive([eid])
    elif a.command == 'sheet':
        name, path = a.args
        cols, rows = (int(v) for v in a.grid.lower().split('x'))
        im = Image.open(path).convert('RGBA')
        k = a.first
        for part in cells(im, cols, rows):
            eid = 'sprite/%s/%03d' % (name, k)
            if eid in imp.by_id:
                imp.piece(eid, part, a.fit)
            k += 1
        imp.derive(imp.written)
    elif a.command == 'derive':
        imp.derive(a.args or None)
    if not a.dry_run:
        mark_imported(a.pack, imp.written)
    print('%d written' % len(imp.written))


if __name__ == '__main__':
    main()
