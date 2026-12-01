"""Run a scripted game with every hand-written replacement (src/game) checked against the
recompiled original it replaces, call by call (RECOL_VERIFY=all), and report the calls and
the differences.  Usage: verify_lifted.py GAME_DIR [CYCLES]

The script starts a new game (England, the defaults) with a fixed seed, sails to the coast,
founds a colony, then plays CYCLES turns (see below). RECOL_KEEP=dir keeps the game folder,
the script and its screenshots (`shot NAME` lines) in dir."""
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


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


# The caravel sails west to the coast (with the seed, land in four turns), the soldier makes
# landfall (clicking the menu: it does not take the arrow keys) and the pioneer founds Jamestown,
# meeting the Arawaks and the Apaches on the way; the colony screen opens, Escape closes it.
lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2)
# Then turns of: dismiss the messages, the pioneer plows (or the active unit refuses), skip the
# units, and every few turns the reports (F1-F10), which use much of the text code.
for cycle in range(cycles):
    lines += keys('Return', 'p', 'Return', 'space', 'space', 'Return')
    lines.append('shot turn%02d\n' % cycle)
    if cycle % 5 == 4:
        for f in range(1, 11):
            lines += keys('F%d' % f, wait=1) + keys('Escape', wait=0.5) + keys('Return', wait=0.3)
# Last, Europe (the market's prices, the docks): E opens it (leaving it is unreliable once a ship
# is in port, so it comes at the end).
lines += keys('e', wait=3) + keys('Escape', wait=2) + keys('e', wait=3)
lines.append('quit\n')

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY='all', RECOL_SEED='1', RECOL_VCLOCK='1',
               RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen')
    # A hard limit: a game that hangs is killed (SIGKILL: SDL turns SIGTERM into a quit event,
    # which a hung game never reads). The scripted game takes about 20 s per turn.
    limit = 300 + 60 * cycles
    try:
        result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy], env=env,
                                stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
    except subprocess.TimeoutExpired as expired:
        stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
        result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
        print('the game did not finish within %d s: killed' % limit)
    if os.environ.get('RECOL_KEEP'):
        shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
        shutil.copytree(work, os.environ['RECOL_KEEP'])
report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
print('\n'.join(report[-400:]))
differing = [l for l in report if l.startswith('verify ')]
print('exit code %d, %d differing calls' % (result.returncode, len(differing)))
sys.exit(1 if differing or result.returncode else 0)
