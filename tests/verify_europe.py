"""Exercise the Europe screen (overlay 04) with every hand-written replacement checked against
the recompiled original (RECOL_VERIFY=all), at 320x200: verify_europe.py GAME_DIR

A new game (England, the defaults, a fixed seed): the caravel sails for Europe at once and arrives
with the soldier and the pioneer, who land on the docks. In London: hovering over the panels,
buying trade goods (dragged from the market to a hold) and selling them back, buying horses, the
dock unit's and the ship's menus, recruiting, the training and purchase menus, the keys, sailing
for the New World; Europe opened again from the map, its ships at sea clicked, left with the Exit
button; then a few turns (the Europe turn: immigrants, prices). RECOL_KEEP=dir keeps the game
folder, the script and its screenshots in dir."""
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


def drag(x0, y0, x1, y1, wait=3):
    """The left button pressed at (x0, y0), held while moving, let go at (x1, y1)."""
    return ['press %d %d\nwait 0.5\n' % (x0, y0), 'move %d %d\nwait 0.5\n' % ((x0 + x1) // 2, (y0 + y1) // 2),
            'release %d %d\nwait %s\n' % (x1, y1, wait)]


def click(x, y, wait=2):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


# The screen (320x200): the market's 16 goods along the bottom (y 190, 19 pixels apart from x 10),
# the ship in port at (150, 153) with its holds below (y 170, from x 153), the docks' units at
# (238, 145), the boxes of the ships expected and bound for the New World at (35, 150) and
# (107, 150), the buttons Recruit (298, 93), Purchase (298, 104) and Train (298, 115), Exit at
# (313, 190).
TRADE_GOODS, HORSES, SILVER = (257, 190), (162, 190), (143, 190)
SHIP, HOLD_1, HOLD_2 = (150, 153), (153, 170), (163, 170)
DOCK_UNIT = (238, 145)
EXPECTED, BOUND = (35, 150), (107, 150)
RECRUIT, PURCHASE, TRAIN, EXIT = (298, 93), (298, 104), (298, 115), (313, 190)

# The captain's advice; the caravel moves east onto the high seas and sails for Europe (yes); it
# arrives at the end of the turn and Europe opens, with its first-time introduction.
lines += keys('Return', wait=3) + keys('Right', wait=2) + keys('Return', 'Return', 'Return', wait=3)
lines += shot('europe')
for x, y in [(30, 190), DOCK_UNIT, SHIP, EXPECTED, BOUND, RECRUIT, EXIT, HOLD_1]:
    lines.append('move %d %d\nwait 1\n' % (x, y))
lines += drag(*TRADE_GOODS, *HOLD_1) + shot('bought') + keys('Return', wait=2)
lines += drag(*HOLD_1, *SILVER) + shot('sold') + keys('Return', wait=2)
lines += drag(*HORSES, *HOLD_2) + keys('Return', wait=2)
lines += click(*DOCK_UNIT) + shot('dock_unit_menu') + keys('Return', wait=2)
lines += drag(*DOCK_UNIT, *SHIP)
lines += click(*SHIP) + shot('ship_menu') + keys('Return', wait=2)
lines += click(*HOLD_2)
lines += click(*RECRUIT) + shot('recruit_menu') + keys('Down', wait=0.5) + keys('Return', wait=3)
lines += keys('Return', wait=2)
lines += click(*TRAIN) + shot('train_menu') + keys('Down', wait=0.5) + keys('Return', wait=3)
lines += keys('Return', wait=2)
lines += click(*PURCHASE) + shot('purchase_menu') + keys('Return', wait=2)
lines += keys('Tab', 'Right', 'Tab', 'Right', 'Left', 'Tab', wait=1) + shot('keys')
# The ship sails for the New World (dragged to the box, yes): Europe closes.
lines += drag(*SHIP, *BOUND) + shot('sail') + keys('Return', wait=3)
# Europe again from the map: the ship at sea, the keys, the Exit button.
lines += keys('e', wait=3) + shot('europe_again') + click(*BOUND) + shot('at_sea') + keys('Return', wait=2)
lines += keys('Tab', 'Left', 'Tab', wait=1) + click(*EXIT, wait=3) + keys('Return', wait=2)
# Turns: the Europe turn runs for each nation.
for turn in range(3):
    lines += keys('space', wait=3) + keys('Return', 'Return', wait=2)
lines += keys('e', wait=3) + shot('europe_last') + click(*EXIT, wait=3)
lines.append('quit\n')

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=os.environ.get('RECOL_VERIFY', 'all'), RECOL_SEED='1',
               RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
    limit = 900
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
