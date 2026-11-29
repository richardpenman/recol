"""Exercise the advisers' reports, the score (overlay 05) and the Colonizopedia (overlay 22) with
every hand-written replacement checked against the recompiled original (RECOL_VERIFY=all), at
320x200: verify_reports_pedia.py GAME_DIR

A new game (England, the defaults, a fixed seed): the reports F1 to F10 on the map at once, then
the caravel sails west, the soldier lands and the pioneer founds Jamestown (as in
verify_lifted.py), a few turns, and the reports again, with their clickable parts. RECOL_KEEP=dir
keeps the game folder, the script and its screenshots in dir (the screenshots are worth comparing
with those of a build without the replacements: what the reports draw is not checked otherwise,
as they wait for the player)."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def click(x, y, wait=2):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


def reports(tag):
    """F1 to F10 on the map (F1 the Colonizopedia's entry for the terrain under the cursor, F10
    the score), each shown, then closed (Return: a report of several pages takes a key for each;
    after the Continental Congress's report the Congress itself is shown). The labor adviser's
    report is clicked on a specialty first, which shows where its colonists are."""
    out = []
    for f in range(1, 11):
        out += keys('F%d' % f, wait=2) + shot('%s_f%02d' % (tag, f))
        if f == 4:
            out += click(20, 30) + shot('%s_f04_detail' % tag) + keys('Return', wait=2)
        out += keys('Return', wait=1.5) + shot('%s_f%02d_next' % (tag, f)) + keys('Return', 'Return', wait=1)
    return out


# The captain's advice; the reports at the start (no colony yet).
lines += keys('Return', wait=2)
lines += reports('start')
# The caravel sails west to the coast in four turns; the soldier and the pioneer make landfall;
# the natives are met at the end of the turn (their messages); in the next turn the pioneer founds
# a colony (b, the name accepted) and its screen opens; Escape closes it.
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + click(90, 161)
lines += keys('Down', 'space', *['Return'] * 7, wait=3)
lines += click(70, 127) + keys('Return', wait=2)
lines += keys('Left', 'b', 'Return', 'space', 'Return', 'Return', 'b', 'Return', 'Return', wait=3)
lines += keys('Return', 'Return', 'Return', 'Return', 'space', 'b', 'Return', 'Return', wait=3)
lines += keys('b', wait=3) + keys('Return', wait=5) + shot('colony') + keys('Escape', wait=3) + shot('map')
lines += reports('colony')

# (the Colonizopedia's part comes here)

lines.append('quit\n')

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_VERIFY=os.environ.get('RECOL_VERIFY', 'all'), RECOL_SEED='1',
               RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0',
               RECOL_NO_AUDIO='1')   # (no audio thread: the sound card's state moves only with the game)
    limit = 1200
    try:
        result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol')), copy], env=env,
                                stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
    except subprocess.TimeoutExpired as expired:
        stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
        result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
        print('the game did not finish within %d s: killed' % limit)
    if os.environ.get('RECOL_KEEP'):
        shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
        shutil.copytree(work, os.environ['RECOL_KEEP'], ignore=shutil.ignore_patterns('game'))
report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
differing = [l for l in report if l.startswith('verify ')]
print('\n'.join([l for l in report if not l.startswith('verify ')][-400:] + differing))
print('exit code %d, %d differing calls' % (result.returncode, len(differing)))
sys.exit(1 if differing or result.returncode else 0)
