"""Exercise the Colonizopedia (overlay 22) and the reports with every hand-written replacement
checked against the recompiled original (RECOL_VERIFY=all), at 320x200: verify_reports_pedia.py
GAME_DIR

A new game (England, the defaults, a fixed seed). On the map: F1 (the terrain under the cursor's
page), then the COLONIZOPEDIA menu's categories one after the other: each index browsed (the
arrows, Tab, the keypad's digits), entries opened with Return and with a click, their pages closed
with a key; Escape and "(Exit)" leave. The caravel then
sails west to the coast, the soldier lands (the first landing's woodcut) and the pioneer founds a
colony (the first colony's woodcut). The reports (F1-F10) come at the end (reports()).
RECOL_KEEP=dir keeps the game folder, the script and its screenshots in dir."""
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
CATEGORIES = [('cargo', 16), ('units', 23), ('terrain', 30), ('skills', 44), ('buildings', 51), ('fathers', 58)]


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
    # down a few (the keypad's 2 too), open; to the second column and around the ends, open
    lines += keys('Down', '2', 'Down', wait=0.5) + page(name + '_second')
    lines += keys('Down', 'Down', 'Down', 'Down', 'Down', 'Down', '8', wait=0.3) + page(name + '_third')
    lines += keys('Right', 'Down', '6', wait=0.5) + shot(name + '_moved') + page(name + '_fourth')
    lines += keys('Up', 'Up', 'Left', '4', 'Tab', wait=0.3) + page(name + '_fifth')
    # an entry clicked (the second row of the first column), the last one (up from the first)
    lines += click(50, 33, wait=4) + shot(name + '_clicked') + keys('space', wait=4)
    lines += keys('Up', wait=0.5) + page(name + '_last')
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

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_VERIFY=os.environ.get('RECOL_VERIFY', 'all'), RECOL_SEED='1',
               RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
    limit = int(os.environ.get("RECOL_LIMIT", 2400))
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
print('\n'.join(report[-400:]))
differing = [l for l in report if l.startswith('verify ')]
print('exit code %d, %d differing calls' % (result.returncode, len(differing)))
sys.exit(1 if differing or result.returncode else 0)
