"""Tests of tools/import_art.py on a copy of the pack, with synthetic "generated" images (no game
files, no API): python3 tests/import_art_test.py (unittest)."""
import os
import shutil
import sys
import tempfile
import unittest

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

import import_art  # noqa: E402
import packlib  # noqa: E402

MAGENTA = (255, 0, 255)


def sheet(cols, rows, cell=256, colours=None, background=MAGENTA, shape='ellipse'):
    im = Image.new('RGB', (cols * cell, rows * cell), background)
    d = ImageDraw.Draw(im)
    for k in range(cols * rows):
        x, y = (k % cols) * cell, (k // cols) * cell
        c = colours[k % len(colours)] if colours else (40 + 7 * k, 120, 200 - 5 * k)
        box = [x + cell * 0.2, y + cell * 0.15, x + cell * 0.8, y + cell * 0.9]
        getattr(d, shape)(box, fill=c, outline=(20, 20, 20), width=cell // 40)
    return im


class ImportTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(dir=os.path.join(REPO, 'build') if os.path.isdir(os.path.join(REPO, 'build')) else None)
        self.pack = os.path.join(self.tmp, 'assets')
        shutil.copytree(packlib.PACK, self.pack, ignore=shutil.ignore_patterns('video'))
        self.spec = import_art.load_spec(self.pack)
        self.jobs = {j['id']: j for j in self.spec['jobs']}

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def run_import(self, *argv):
        import_art.main(list(argv) + ['--pack', self.pack])

    def load(self, eid):
        return Image.open(import_art.entry_path(self.pack, eid))

    def test_goods_sheet(self):
        job = self.jobs['goods']
        img = os.path.join(self.tmp, 'goods.png')
        sheet(job['cols'], job['rows']).save(img)
        self.run_import('job', 'goods', img)
        shared = set(import_art.allowed_indices('sprite'))
        by_id = {e['id']: e for e in self.spec['entries']}
        for eid in [e for e in job['entries'] if e]:
            im = self.load(eid)
            self.assertEqual(im.size, (by_id[eid]['width'], by_id[eid]['height']), eid)
            self.assertEqual(im.mode, 'P')
            px = set(np.asarray(im).flatten().tolist())
            self.assertIn(packlib.TRANSPARENT, px, '%s: the background keyed out' % eid)
            self.assertTrue(px - {packlib.TRANSPARENT} <= shared, '%s: only the shared colours' % eid)
            self.assertTrue(len(px) > 2, eid)
        # the partial-load icons derived, and no longer listed as placeholders
        self.assertTrue(os.path.exists(import_art.entry_path(self.pack, 'sprite/ICONS/038')))
        made = import_art.placeholders(self.pack)
        self.assertNotIn('sprites/ICONS/022.png', made)
        self.assertNotIn('sprites/ICONS/038.png', made)
        self.assertIn('sprites/ICONS/000.png', made)

    def test_key_colour_given_and_green_background(self):
        img = os.path.join(self.tmp, 'green.png')
        sheet(1, 1, 300, colours=[(200, 40, 40)], background=(0, 255, 0)).save(img)
        self.run_import('entry', 'sprite/ICONS/005', img, '--key', '#00FF00')
        a = np.asarray(self.load('sprite/ICONS/005'))
        self.assertEqual(a[0, 0], packlib.TRANSPARENT)
        self.assertTrue((a != packlib.TRANSPARENT).sum() > 20)

    def test_bottom_alignment(self):
        img = os.path.join(self.tmp, 'one.png')
        sheet(1, 1, 400).save(img)
        self.run_import('entry', 'sprite/ICONS/081', img)
        a = np.asarray(self.load('sprite/ICONS/081'))
        self.assertTrue((a[-1] != packlib.TRANSPARENT).any(), 'standing on the bottom row')

    def test_picture_own_colours(self):
        img = os.path.join(self.tmp, 'pic.png')
        g = np.zeros((600, 960, 3), dtype=np.uint8)
        g[..., 0] = np.linspace(0, 255, 960)[None, :]
        g[..., 2] = np.linspace(255, 0, 600)[:, None]
        Image.fromarray(g).save(img)
        self.run_import('entry', 'picture/REPORT1', img, '--own-colours')
        im = self.load('picture/REPORT1')
        self.assertEqual(im.size, (320, 200))
        pal = im.getpalette()
        base, _ = import_art.palette(self.pack)
        for i in list(range(1, 152)):
            self.assertEqual(tuple(pal[3 * i:3 * i + 3]), tuple(int(v) for v in base[i]), 'shared colour %d kept' % i)
        own = {tuple(pal[3 * i:3 * i + 3]) for i in range(152, 252)}
        self.assertGreater(len(own), 20)
        used = set(np.asarray(im).flatten().tolist())
        self.assertTrue(used & set(range(152, 252)))
        self.assertNotIn(packlib.TRANSPARENT, used)

    def test_terrain_tiles_seamless(self):
        job = self.jobs['terrain']
        img = os.path.join(self.tmp, 'terrain.png')
        rng = np.random.default_rng(1)
        Image.fromarray(rng.integers(0, 255, (1024, 1024, 3), dtype=np.uint8)).save(img)
        self.run_import('job', 'terrain', img)
        for eid in [e for e in job['entries'] if e]:
            a = np.asarray(self.load(eid))
            self.assertEqual(a.shape, (16, 16))
            self.assertFalse((a == packlib.TRANSPARENT).any())
            self.assertFalse((a == packlib.MASK).any(), 'never the map\'s see-through colour')

    def test_relief_composed(self):
        img = os.path.join(self.tmp, 'relief.png')
        sheet(3, 3, 200, shape='polygon' if False else 'ellipse').save(img)
        self.run_import('job', 'relief', img)
        for i in range(32, 80):
            a = np.asarray(self.load('sprite/PHYS0/%03d' % i))
            self.assertEqual(a.shape, (16, 16))
            self.assertTrue((a != packlib.TRANSPARENT).any())

    def test_letters_variant(self):
        job = self.jobs['letters-upper']
        img = os.path.join(self.tmp, 'letters.png')
        sheet(job['cols'], job['rows'], 120, colours=[(60, 30, 10)]).save(img)
        self.run_import('job', 'letters-upper', img, '--variant', '2')
        made = import_art.placeholders(self.pack)
        self.assertNotIn('sprites/DEC-UPPA/001.png', made)
        self.assertNotIn('sprites/DEC-UPPA/004.png', made)
        self.assertIn('sprites/DEC-UPPA/000.png', made)

    def test_buildings_dark_derived(self):
        job = next(j for j in self.spec['jobs'] if j['id'].startswith('buildings-23x27'))
        img = os.path.join(self.tmp, 'b.png')
        sheet(job['cols'], job['rows'], 200, colours=[(200, 180, 140)], shape='rectangle').save(img)
        self.run_import('job', job['id'], img)
        first = next(e for e in job['entries'] if e)
        dark = first.replace('BUILDING', 'BDARK')
        b = self.load(first).convert('RGBA')
        d = self.load(dark).convert('RGBA')
        lum = lambda im: np.asarray(im, dtype=float)[..., :3][np.asarray(im)[..., 3] > 0].mean()  # noqa: E731
        self.assertLess(lum(d), lum(b))

    def test_full_colour_copies(self):
        """Every import also keeps the image in full colour for the HD layer (assets/hd), at 8 times
        the game's size when the image is that large, less when not; the derived ones too."""
        img = os.path.join(self.tmp, 'one.png')
        sheet(1, 1, 400).save(img)
        self.run_import('entry', 'sprite/ICONS/081', img)
        hd = Image.open(import_art.hd_entry_path(self.pack, 'sprite/ICONS/081'))
        small = self.load('sprite/ICONS/081')
        self.assertEqual(hd.mode, 'RGBA')
        self.assertEqual(hd.size, (small.width * 8, small.height * 8))
        colours = {tuple(c) for c in np.asarray(hd).reshape(-1, 4).tolist() if c[3] == 255}
        self.assertGreater(len(colours), 3)
        pic = os.path.join(self.tmp, 'pic.png')
        Image.fromarray(np.random.default_rng(2).integers(0, 255, (300, 480, 3), dtype=np.uint8)).save(pic)
        self.run_import('entry', 'picture/REPORT1', pic)
        self.assertEqual(Image.open(import_art.hd_entry_path(self.pack, 'picture/REPORT1')).size, (480, 300))
        job = next(j for j in self.spec['jobs'] if j['id'].startswith('buildings-23x27'))
        b = os.path.join(self.tmp, 'b.png')
        sheet(job['cols'], job['rows'], 200, colours=[(200, 180, 140)], shape='rectangle').save(b)
        self.run_import('job', job['id'], b)
        first = next(e for e in job['entries'] if e)
        self.assertTrue(os.path.exists(import_art.hd_entry_path(self.pack, first.replace('BUILDING', 'BDARK'))))

    def test_video_command(self):
        cmd = import_art.video_command(['a.mp4', 'b.mp4'], 'pal.png', (320, 200), 'OUT.MPG', 0.5)
        s = ' '.join(cmd)
        self.assertIn('mpeg1video', s)
        self.assertIn('mp2', s)
        self.assertIn('concat=n=2', s)
        self.assertIn('scale=320:200', s)
        self.assertIn('paletteuse', s)


if __name__ == '__main__':
    unittest.main()
