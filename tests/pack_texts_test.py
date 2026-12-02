"""reCol's built-in texts other than GAME.TXT (src/platform/pack_texts.c): python3 tests/pack_texts_test.py [-v]

Without the game: every file is plain ASCII with lines that fit the game's line buffer (78
characters), each parses as the game reads it (tools/pack_texts.py), and every section and line
the program looks up is there: NAMES.TXT's sections with the lines src/game/names.c reads, the
rules' numbers as the game's own tables need them (the buildings' families, the units, the
goods), LABELS.TXT's sections with the labels names.c reads by number, MENU.TXT's menus with an
entry per command of src/game/menu_bar.c, PEDIA.TXT's categories, concepts and a page for every
father, goods, unit, terrain, trade and building, COLONY.TXT's four nations, TRIBE.TXT's eight
tribes (by NAMES.TXT's names), WOODCUT.TXT's events, OPENING.TXT's and CLOSING.TXT's sections,
DEBUG.TXT's dialogs with their choices; MENU.TXT's keys as the game reads them;
and the file the pack serves (pack_open through build/custom_files) is the table's lines.
With the player's Colonization ($RECOL_GAME, else run/game; skipped without it): the same keys
and structure, every number the same as the original's, no name longer, and no line or run of
6 words copied from it (tools/pack_texts.py check)."""
import os
import re
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import pack_texts  # noqa: E402

TOOL = os.path.join(REPO, 'build', 'custom_files')


def section_dict(name, lines):
    return dict(pack_texts.sections(pack_texts.file_text(lines), name))


class PackTexts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.texts = pack_texts.read_c()
        cls.secs = {name: section_dict(name, lines) for name, lines in cls.texts.items()}
        cls.originals = pack_texts.original_dir()

    def test_files_alone(self):
        for name in pack_texts.FILES:
            problems = pack_texts.check_alone(name, self.texts[name])
            self.assertEqual(problems, [], '\n'.join(problems[:40]))

    def test_names(self):
        s = self.secs['NAMES.TXT']
        for key, count in pack_texts.NAMES_READ.items():
            lines = s[key][:count]
            self.assertEqual(len(lines), count, key)
            self.assertTrue(all(l and not l.startswith(';') for l in lines), key)
        rows = lambda key, n: [pack_texts.fields(l) for l in s[key][:n]]  # noqa: E731
        # the rules' tables: the fields names.c reads
        for key, n, width in (('UNFORESTED', 8, 14), ('FORESTED', 8, 14), ('OTHER', 5, 14),
                              ('BUILDING', 42, 6), ('JOB', 28, 4), ('UNIT', 23, 12), ('FATHERS', 25, 5),
                              ('RESOURCE', 14, 2), ('COUNTRY', 4, 2), ('LEADERNAME', 4, 4), ('CLASS', 8, 2),
                              ('TRIBES', 8, 5), ('LEVELS', 5, 3), ('ORDERS', 13, 2)):
            for row in rows(key, n):
                self.assertEqual(len(row), width, '%s: %s' % (key, row))
        for row in rows('CARGO', 16):
            self.assertEqual(len(row), 10, row)
        self.assertEqual(rows('SCENARIO', 1)[0][0], 'AMER2')
        self.assertEqual(len(rows('COLORS', 1)[0]), 9)
        for row in rows('UNIT', 23):
            self.assertTrue(re.match('^[01]{8}$', row[11]), row)
        # the tribes' names are TRIBE.TXT's sections
        tribes = [row[1].upper() for row in rows('TRIBES', 8)]
        self.assertEqual(tribes, ['INCA', 'AZTEC', 'ARAWAK', 'IROQUOIS', 'CHEROKEE', 'APACHE', 'SIOUX', 'TUPI'])
        for tribe in tribes:
            places = [pack_texts.fields(l) for l in pack_texts.body(self.secs['TRIBE.TXT'][tribe])]
            self.assertTrue(places and all(len(p) == 2 and all(f.isdigit() for f in p) for p in places), tribe)
        self.assertEqual([row[1] for row in rows('ORDERS', 13)], list('-STGLFFBPR---'))
        self.assertIn('%Fs', s['ACTIONS'][3])

    def test_labels(self):
        s = self.secs['LABELS.TXT']
        for key, count in (('INFO', 4), ('MISC', 0xdd), ('ROUTE', 9), ('CMISC', 3), ('CTITLE', 10),
                           ('CMESSAGE', 0x13), ('EUROLABEL', 3)):
            lines = s[key][:count]
            self.assertEqual(len(lines), count, key)
            self.assertTrue(all(lines), '%s: a blank label' % key)

    def test_menu(self):
        s = self.secs['MENU.TXT']
        # the commands of each menu (src/game/menu_bar.c), its title first
        for key, entries in (('GAME', 9), ('VIEW', 12), ('ORDERS', 20), ('REPORTS', 10), ('TRADE', 3),
                             ('CUP', 11), ('PEDIA', 6)):
            lines = [l for l in s[key] if l]
            self.assertGreaterEqual(len(lines), entries + 1, key)
            self.assertTrue(lines[0].startswith('~'), key)
        # the keys as the game reads them (the character after the last '~', or an F key): Space
        # for No Orders, Shift-D to disband, the cheat menu's Shift-F keys, the reports' F keys
        keys = lambda key: [pack_texts.menu_key(l) for l in s[key] if l][1:]  # noqa: E731
        orders = keys('ORDERS')
        self.assertEqual(orders[17], ' ')
        self.assertEqual(orders[19], 'D')
        self.assertEqual(orders[5], 'B')
        self.assertEqual(keys('CUP'), ['Shift-F1', 'Shift-F2', 'Shift-F4', 'Shift-F5', 'Shift-F6', 'Shift-F7',
                                       None, None, 'Shift-F8', 'Shift-F9', 'Shift-F10'])
        self.assertEqual(keys('REPORTS'), ['F%d' % n for n in range(1, 11)])

    def test_debug(self):
        """DEBUG.TXT: the cheat menu's dialogs (src/game/menu_commands.c, options.c, messages.c), each
        with the choices the code takes by number."""
        s = dict(self.secs['DEBUG.TXT'])
        # (@OPTIONS reads as a directive to the tools: its lines are @SOUND's)
        at = s['SOUND'].index('@OPTIONS')
        s['SOUND'], s['OPTIONS'] = s['SOUND'][:at], s['SOUND'][at + 1:]

        def choices(key):
            lines = [l for l in s[key] if not l.startswith('@')]
            return [l for l in lines[lines.index('') + 1:] if l] if '' in lines else []
        for key, count in (('CREATE', 14), ('CREATE2', 14), ('CSHIP', 6), ('FOREIGN', 4), ('FOREIGN2', 2),
                           ('SETVIEW', 6), ('SETHUMAN', 5), ('SETAUTO', 2), ('SETREPORT', 4), ('SETEUROPE', 4),
                           ('BADGUYS', 2), ('OPTIONS', 7)):
            self.assertEqual(len(choices(key)), count, key)
        for key in ('MOTD', 'MOTD2', 'MEMORY', 'DANGER', 'SOUND', 'FORCED', 'TEST'):
            self.assertIn(key, s)
        self.assertIn('@checkbox', s['OPTIONS'])
        self.assertTrue(all(l.startswith('~') for l in choices('OPTIONS')))
        for key, tokens in (('MEMORY', ['%NUMBER0', '%NUMBER1', '%NUMBER2', '%NUMBER3', '%HEX4']),
                            ('TEST', ['%NUMBER0', '%NUMBER1']), ('DANGER', ['%STRING0', '%NUMBER0', '%NUMBER1', '%NUMBER2'])):
            self.assertEqual(re.findall(r'%[A-Z]+[0-9]', ' '.join(s[key])), tokens, key)

    def test_pedia(self):
        s = self.secs['PEDIA.TXT']
        self.assertEqual(len(pack_texts.body(s['PEDIA'])), 7)
        misc = pack_texts.body(s['MISCELLANEOUS'])
        self.assertEqual(int(misc[0]), len(misc) - 1)
        for kind, count in (('FATHER', 25), ('CARGO', 16), ('UNIT', 24), ('TERRAIN', 29), ('JOB', 28),
                            ('BUILDING', 42)):
            for n in range(count):
                page = pack_texts.body(s['%s%d' % (kind, n)])
                self.assertEqual(page[0], '@width=300', '%s%d' % (kind, n))
                self.assertTrue(re.match(r'^\^\{.+\}$', page[1]), '%s%d' % (kind, n))

    def test_others(self):
        colony = self.secs['COLONY.TXT']
        for key in ('ENGLISH', 'FRENCH', 'SPANISH', 'DUTCH'):
            self.assertGreaterEqual(len(pack_texts.body(colony[key])), 30, key)
        self.assertEqual(len(pack_texts.body(self.secs['WOODCUT.TXT']['WOODCUT'])), 17)
        for name, keys in (('OPENING.TXT', ('CREDITS', 'OPENING', 'MESSAGES')), ('CLOSING.TXT', ('CLOSING', 'MESSAGES'))):
            for key in keys:
                self.assertTrue(pack_texts.body(self.secs[name][key]), '%s %s' % (name, key))

    def test_served(self):
        """pack_open's files are the tables' lines in CR LF."""
        if not os.path.exists(TOOL):
            subprocess.run(['make', '-C', REPO, 'build/custom_files'], check=True)
        with tempfile.TemporaryDirectory() as game:
            env = dict(os.environ, RECOL_ASSETS=os.path.join(REPO, 'assets'), RECOL_FREECOL='none')
            for name in pack_texts.FILES:
                out = os.path.join(game, 'out.bin')
                subprocess.run([TOOL, game, 'pack:' + name.lower(), out], env=env, check=True)
                with open(out, 'rb') as f:
                    data = f.read().decode('latin-1')
                self.assertEqual(data, pack_texts.file_text(self.texts[name]), name)

    def test_against_original(self):
        if not self.originals:
            self.skipTest('no player Colonization ($RECOL_GAME or run/game)')
        for name in pack_texts.FILES:
            path = pack_texts.find_file(self.originals, name)
            if not path:
                continue
            original = pack_texts.read_text(path)
            problems, runs = pack_texts.check_against(name, self.texts[name], original)
            print('\n%s: longest runs of words shared with the original: %s' % (
                name, ', '.join('%d "%s"' % r for r in runs[:3]) or 'none of 4 words'), file=sys.stderr)
            self.assertEqual(problems, [], '\n'.join(problems[:40]))


if __name__ == '__main__':
    unittest.main()
