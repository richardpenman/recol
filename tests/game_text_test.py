"""reCol's built-in GAME.TXT (src/platform/game_text.c): python3 tests/game_text_test.py [-v]

Without the game: every line fits the game's line buffer (78 characters), is plain ASCII, the
sections' keys are unique, and the file the pack serves (pack_open through build/custom_files)
is the table's lines. With the player's GAME.TXT ($RECOL_GAME, else run/game; skipped without
it): every key in the same order, the same lines, blank lines, directives and control codes
(^, %STRINGn and the other substitutions in the same order, { }, ~ hotkeys), no line longer
than the original's, no line the same as the original's, and no run of tools/game_text.py's
RUN_LIMIT (6) words shared with it (the longest shared runs are printed)."""
import os
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import game_text  # noqa: E402

TOOL = os.path.join(REPO, 'build', 'custom_files')


class GameText(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lines = game_text.read_c()
        cls.sections = game_text.sections(cls.lines)
        path = game_text.original_path()
        cls.original = game_text.sections(game_text.read_lines(path)) if path else None
        cls.original_lines = game_text.read_lines(path) if path else None

    def test_lines_fit(self):
        for line in self.lines:
            self.assertLessEqual(len(line), game_text.MAX_LINE, line)
            self.assertTrue(all(' ' <= c <= '~' for c in line), 'not plain ASCII: %r' % line)

    def test_keys(self):
        keys = [k for k, _ in self.sections]
        self.assertEqual(len(keys), len(set(keys)), 'a key twice')
        self.assertEqual(keys[0], 'DOS')
        self.assertGreater(len(keys), 450)

    def test_served(self):
        """pack_open's GAME.TXT is the table: a comment, then its lines in CR LF."""
        if not os.path.exists(TOOL):
            subprocess.run(['make', '-C', REPO, 'build/custom_files'], check=True)
        with tempfile.TemporaryDirectory() as game:
            out = os.path.join(game, 'out.bin')
            env = dict(os.environ, RECOL_ASSETS=os.path.join(REPO, 'assets'))
            subprocess.run([TOOL, game, 'pack:GAME.TXT', out], env=env, check=True)
            with open(out, 'rb') as f:
                data = f.read().decode('latin-1')
        self.assertTrue(data.startswith(';'))
        body = data[data.index('@DOS'):]
        self.assertEqual(body, ''.join(line + '\r\n' for line in self.lines))

    def test_against_original(self):
        if not self.original:
            self.skipTest('no player GAME.TXT ($RECOL_GAME or run/game)')
        problems = game_text.check_sections(self.sections, self.original)
        self.assertEqual(problems, [], '\n'.join(problems[:40]))
        self.assertEqual([k for k, _ in self.sections], [k for k, _ in self.original])
        new_size = sum(len(l) for _, b in self.sections for l in b)
        old_size = sum(len(l) for _, b in self.original for l in b)
        self.assertLessEqual(new_size, old_size)

    def test_not_copied(self):
        if not self.original:
            self.skipTest('no player GAME.TXT ($RECOL_GAME or run/game)')
        new = [l for k, b in self.sections for l in ['@' + k] + b]
        runs, flagged = game_text.copy_report(new, self.original_lines)
        longest = ', '.join('%d "%s"' % r for r in runs[:5])
        print('\nlongest runs of words shared with the original: %s' % (longest or 'none of 4 words'),
              file=sys.stderr)
        self.assertEqual(flagged, [], 'runs of %d+ words shared: %s' % (game_text.RUN_LIMIT, flagged))


if __name__ == '__main__':
    unittest.main()
