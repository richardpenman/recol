"""The free asset pack's sources made into the game's formats by the C (src/platform/custom.c,
through build/custom_files: make build/custom_files), read back with the Python decoders of
tools/colassets.py: python3 tests/pack_formats_test.py (no game files needed)."""
import os
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
from PIL import Image  # noqa: E402

import art_catalog  # noqa: E402
import packlib  # noqa: E402
from colassets import Font, Pik, SpriteSet, TRANSPARENT  # noqa: E402

TOOL = os.path.join(REPO, 'build', 'custom_files')


def made(name, game_dir, custom=None):
    out = os.path.join(game_dir, 'out.bin')
    env = dict(os.environ, RECOL_ASSETS=packlib.PACK)
    if custom:
        env['RECOL_CUSTOM'] = custom
    r = subprocess.run([TOOL, game_dir, name if custom else 'pack:' + name, out], env=env, capture_output=True)
    if r.returncode:
        raise AssertionError('%s: %s' % (name, r.stderr.decode()))
    with open(out, 'rb') as f:
        return f.read()


class PackFormats(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(TOOL):
            subprocess.run(['make', '-C', REPO, 'build/custom_files'], check=True)
        cls.tmp = tempfile.TemporaryDirectory()
        cls.pictures, cls.sets, cls.fonts = art_catalog.read_layout()

    def test_palette(self):
        data = made('VICEROY.PAL', self.tmp.name)
        self.assertEqual(len(data), 1024)
        colours, flags = packlib.read_gpl(packlib.pack_path('palette', 'VICEROY.gpl'))
        for i in (0, 15, 100, 200, 255):
            self.assertEqual(tuple(data[3 * i:3 * i + 3]), packlib.to6(colours[i]))
            self.assertEqual(data[768 + i], flags[i])

    def test_palette_cycles(self):
        """The pack's palette and cycles are what tools/pack_palette.py makes; CYCLE.DAT is the
        game's 34 bytes, its cycles the water's colours only, which no sprite or picture of the
        pack uses but the sea tiles."""
        import pack_palette
        self.assertEqual(pack_palette.main(['check']), 0)
        data = made('CYCLE.DAT', self.tmp.name)
        self.assertEqual(len(data), 34)
        self.assertEqual(data, pack_palette.cycle_bytes())
        cycled = set()
        for k in range(data[0]):
            count, first = data[2 + 4 * k], data[4 + 4 * k]
            cycled |= set(range(first, first + count))
        self.assertEqual(cycled, set(packlib.CYCLED))
        for name in ('ICONS', 'PHYS0', 'BUILDING'):
            for f in sorted(os.listdir(packlib.pack_path('sprites', name))):
                used = set(Image.open(packlib.pack_path('sprites', name, f)).tobytes())
                self.assertFalse(used & cycled, '%s/%s uses the cycled colours' % (name, f))
        water = set(Image.open(packlib.pack_path('sprites', 'TERRAIN', '010.png')).tobytes())
        self.assertTrue(water <= cycled, 'the sea tile is in the cycled colours')

    def test_sounds(self):
        """The pack's sound effects are what tools/make_sounds.py makes."""
        r = subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'make_sounds.py'), 'check'],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_picture(self):
        p = Pik(made('OPENMENU.PIK', self.tmp.name))
        self.assertEqual((p.width, p.height), (320, 200))
        self.assertIsNotNone(p.palette)
        png = Image.open(packlib.pack_path('pictures', 'OPENMENU.png'))
        self.assertEqual(bytes(p.pixels), png.tobytes())
        colony = Pik(made('COLONY.PIK', self.tmp.name))
        self.assertIsNone(colony.palette, 'COLONY.PIK has no palette of its own')

    def test_sprite_set(self):
        for name in ('ICONS', 'PHYS0', 'CC-00'):
            s = SpriteSet(made(name + '.SS', self.tmp.name))
            layout = self.sets[name]
            self.assertEqual(len(s.frames), layout['count'], name)
            for i, (fr, sp) in enumerate(zip(s.frames, layout['sprites'])):
                self.assertEqual((fr.x, fr.y), (sp['x'], sp['y']), '%s %d' % (name, i))
                path = packlib.pack_path('sprites', name, '%03d.png' % i)
                if os.path.exists(path):
                    png = Image.open(path)
                    self.assertEqual((fr.width, fr.height), png.size)
                    self.assertEqual(bytes(fr.pixels), png.tobytes(), '%s %d' % (name, i))

    def test_font(self):
        for name, f in self.fonts.items():
            font = Font(made(name + '.FF', self.tmp.name))
            self.assertEqual(font.height, f['height'], name)
            sheet = Image.open(packlib.pack_path('fonts', name + '.png'))
            cw = sheet.width // 16
            ch = sheet.height // 8
            px = sheet.load()
            for c in 'Aa0 ?':
                code = ord(c)
                x0, y0 = (code % 16) * cw, (code // 16) * ch
                w = 0
                while w < cw and px[x0 + w, y0 + ch - 1] == 4:
                    w += 1
                self.assertEqual(font.widths[code], w, '%s %r' % (name, c))
                for y in range(font.height):
                    for x in range(w):
                        v = px[x0 + x, y0 + y]
                        self.assertEqual(font.glyphs[code][y][x], v if v < 4 else 0)

    def test_hex_and_custom_sources(self):
        custom = os.path.join(self.tmp.name, 'custom')
        os.makedirs(custom, exist_ok=True)
        with open(os.path.join(custom, 'CYCLE.DAT.hex'), 'w') as f:
            f.write('# two words\n01 00  0a ff\n')
        self.assertEqual(made('CYCLE.DAT', self.tmp.name, custom), bytes([1, 0, 10, 255]))
        # a font sheet in the custom folder, full colour: white glyphs, a green width row
        sheet = Image.new('RGB', (16 * 4, 8 * 4), (0, 0, 0))
        for code in range(128):
            x0, y0 = (code % 16) * 4, (code // 16) * 4
            sheet.putpixel((x0, y0), (255, 255, 255))
            sheet.putpixel((x0 + 1, y0 + 1), (255, 0, 0))
            for x in range(2):
                sheet.putpixel((x0 + x, y0 + 3), (0, 255, 0))
        sheet.save(os.path.join(custom, 'FONTTEST.png'))
        font = Font(made('FONTTEST.FF', self.tmp.name, custom))
        self.assertEqual(font.height, 3)
        self.assertEqual(font.widths[65], 2)
        self.assertEqual(font.glyphs[65][0][:2], [1, 0])
        self.assertEqual(font.glyphs[65][1][:2], [0, 2])

    def test_transparency(self):
        s = SpriteSet(made('ICONS.SS', self.tmp.name))
        self.assertIn(TRANSPARENT, s.frames[5].pixels)


if __name__ == '__main__':
    unittest.main()
