"""Run a scripted game with every hand-written replacement (src/game) checked against the
recompiled original it replaces, call by call (RECOL_VERIFY=all), and report the calls and
the differences.  Usage: verify_lifted.py GAME_DIR [CYCLES]

The script starts a new game (England, the defaults) with a fixed seed, then plays CYCLES
rounds of: build a colony or move, end the turn, and every few rounds opens the reports
(F1-F10), which use much of the text code."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]
cycles = int(sys.argv[2]) if len(sys.argv) > 2 else 40

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]
lines += ['key Return\n', 'wait 1\n']
for cycle in range(cycles):
    lines += ['key space\n', 'wait 1\n', 'key Left\n', 'wait 0.2\n', 'key Down\n', 'wait 0.2\n',
              'key b\n', 'wait 0.3\n', 'key Return\n', 'wait 0.3\n', 'key Return\n', 'wait 0.3\n']
    if cycle % 5 == 4:
        for f in range(1, 11):
            lines += ['key F%d\n' % f, 'wait 1\n', 'key Escape\n', 'wait 0.5\n', 'key Return\n', 'wait 0.3\n']
lines.append('quit\n')

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_VERIFY='all', RECOL_SEED='1', RECOL_VCLOCK='1',
               RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen')
    result = subprocess.run([os.path.join(REPO, 'build', 'recol'), copy], env=env,
                            stderr=subprocess.PIPE, text=True, errors='replace')
report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
print('\n'.join(report[-400:]))
differing = [l for l in report if l.startswith('verify ')]
print('exit code %d, %d differing calls' % (result.returncode, len(differing)))
sys.exit(1 if differing or result.returncode else 0)
