"""Exercise the Colonizopedia (overlay 22) and the reports with every hand-written replacement
checked against the recompiled original (RECOL_VERIFY=all), at 320x200: verify_reports_pedia.py
GAME_DIR

A new game (England, the defaults, a fixed seed). On the map: F1 (the terrain under the cursor's
page), then the COLONIZOPEDIA menu's categories one after the other: each index browsed (the
arrows, Tab, the keypad's keys), entries opened with Return and with a click, their pages closed
with a key; Escape and "(Exit)" leave. The caravel then sails west to the coast, the soldier lands
and the pioneer founds a colony (the woodcuts of these firsts). The reports (F1-F10) come at the
end (reports()). Then the same game again with only the entries' helpers checked (LEAVES).
RECOL_KEEP=dir keeps the script and the screenshots of the first game in dir."""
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


# The menu bar: COLONIZOPEDIA at its right. Its menu (opened while the button is held on it, the
# option chosen where the button is let go) shows Cargo Types, Unit Types, Terrain Types, a line,
# Colonist Skills, Colony Buildings, Founding Fathers (Miscellaneous and Complete are hidden).
PEDIA_MENU = (290, 3)
CATEGORIES = [('cargo', 17), ('units', 24), ('terrain', 31), ('skills', 48), ('buildings', 58), ('fathers', 65)]


def open_category(y):
    return ['press %d %d\nwait 2\n' % PEDIA_MENU, 'move %d %d\nwait 2\n' % (PEDIA_MENU[0], y),
            'release %d %d\nwait 4\n' % (PEDIA_MENU[0], y)]


def page(name):
    """The entry selected opened, shown, closed with a key (back to the index, at its start)."""
    return keys('Return', wait=4) + shot(name) + keys('space', wait=4)


lines += keys('Return', wait=3)                         # the captain's advice
# The terrain under the cursor (F1 on the map).
lines += keys('F1', wait=2.5) + shot('f1_terrain') + keys('space', wait=2.5)
for name, y in CATEGORIES:
    lines += open_category(y) + shot('index_' + name)
    lines += page(name + '_first')                       # the first entry
    # down a few (the keypad's 2 and 8 too), open; to the next column and around the ends, open
    lines += keys('Down', '2', 'Down', 'Down', '8', wait=0.3) + page(name + '_second')
    lines += keys('Up', 'Up', 'Right', 'Left', '4', 'Tab', '6', wait=0.3) + shot(name + '_moved') + page(name + '_third')
    # an entry clicked (the second row of the first column)
    lines += click(50, 33, wait=4) + shot(name + '_clicked') + keys('space', wait=4)
    if name == 'buildings':
        lines += ['move 300 8\nwait 2\n'] + shot('exit_pointed') + click(300, 8, wait=4)     # (Exit)
    else:
        lines += keys('Escape', wait=4)
    lines += shot('left_' + name)
lines += shot('after_pedia')

# The caravel sails west to the coast; the soldier lands (a woodcut), the pioneer founds Jamestown
# (another), as in verify_lifted.py.
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + click(90, 161) + keys('Down', 'Return', wait=2)
lines += shot('woodcut_landing') + keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return')
lines += keys('b', wait=2) + shot('woodcut_colony') + keys('Return', wait=4) + keys('Escape', wait=2)
lines += shot('colony_founded')


def reports():
    """The reports (F1-F10, overlay 05): each opened and closed. (The place for their own checks.)"""
    out = []
    for f in range(1, 11):
        out += keys('F%d' % f, wait=2) + shot('report_f%d' % f) + keys('Escape', wait=1) + keys('Return', wait=0.5)
    return out


lines += reports()
lines.append('quit\n')
assert len([l for l in ''.join(lines).splitlines() if l.split('#')[0].strip()]) <= 512, 'the script runner reads 512 lines'

# The entries' helpers that only the checked index functions call (whose checks run the callees'
# replacements alone) are checked in a second, shorter game where only they are (unless RECOL_VERIFY
# names what to check).
LEAVES = 'pedia_add_entry,pedia_swap_entries,pedia_entry_position,pedia_entry_name'


def run(verify, keep):
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_VERIFY=verify, RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
        limit = int(os.environ.get('RECOL_LIMIT', 2400))
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if keep:
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep, ignore=shutil.ignore_patterns('game'))
    return result.returncode, [l for l in result.stderr.splitlines() if l.startswith('verif')]


returncode, report = run(os.environ.get('RECOL_VERIFY', 'all'), os.environ.get('RECOL_KEEP'))
if 'RECOL_VERIFY' not in os.environ and not returncode:
    returncode, more = run(LEAVES, None)
    report += more
print('\n'.join(report[-400:]))
differing = [l for l in report if l.startswith('verify ')]
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
