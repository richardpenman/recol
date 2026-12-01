"""Exercise the trade routes (overlay 18) with every hand-written replacement checked against the
recompiled original (RECOL_VERIFY=all), at 320x200: verify_trade_routes.py GAME_DIR

A new game (England, the defaults, a fixed seed) as tests/verify_lifted.py starts it: the caravel
sails west, the soldier lands. Then the game's cheat mode (Alt-W, Alt-I, Alt-N), the whole map
shown (Shift-F4) and its Create Unit (Shift-F1) in the view mode: a colonist founds Jamestown at
(40, 41), another Plymouth at (40, 39) (inland: confirmed), and a wagon train is made (on the
soldier's tile) and selected. The TRADE menu's Create Trade Route: the first stop (Jamestown), the
kind (a land route), the name proposed (accepted), the second stop (Plymouth). The editor: goods
loaded at the first stop and unloaded at the second from the menus of goods, one removed with a
click on its icon (a click that opens no menu: checked), a third stop added, changed, then
deleted, the name clicked (and kept), OK. Edit Trade Route (the route chosen from TRADESELECT's
menu, the editor closed with Return); the wagon train given the route (T: the route, its first
stop); the special view off and four turns ended, the wagon train following the route between
the colonies (unit_follow_trade_route reading the stops); Delete Trade Route (SUREDELETE: yes).

The menus and the editor wait for the player, so they are not checked call by call. The game is
played three times: every replacement checked; then (up to the editor's OK) with the editor's
click handler left unchecked, so that the stops' rows' clicks are checked on their own; then with
that unchecked too, so that the cargo's clicks are. RECOL_VERIFY overrides (the first game only).
RECOL_KEEP=dir keeps the first game's folder, script and screenshots in dir; RECOL_BINARY picks the
binary."""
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


def held(modifier, name, wait=1.5):
    """A key pressed while a modifier is held down (the game reads the modifier with the key)."""
    return ['down %s\nwait 0.3\n' % modifier, 'key %s\nwait 0.5\n' % name, 'wait %s\nup %s\nwait 0.5\n' % (wait, modifier)]


def click(x, y, wait=2):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


# The menu bar's TRADE menu: opened while the button is held on it, the line chosen where the
# button is let go (Edit, Create, Delete Trade Route).
TRADE_MENU = (170, 3)
TRADE_LINES = {'edit': 15, 'create': 23, 'delete': 31}


def trade_menu(line):
    x, y = TRADE_MENU
    return ['press %d %d\nwait 2\n' % (x, y), 'move %d %d\nwait 2\n' % (x, TRADE_LINES[line]),
            'release %d %d\nwait 3\n' % (x, TRADE_LINES[line])]


# The editor (320x200): the stops' rows from y 61, 20 pixels each; the columns: the stop (x < 115),
# the cargo unloaded (to 198), loaded; the route's name at y 25 to 35; OK below y 170.
def row(stop):
    return 71 + 20 * stop


COLONY_X, UNLOAD_X, LOAD_X = 50, 160, 260

# As tests/verify_lifted.py: four turns west, the soldier lands.
lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2)
lines += keys('Return', 'Return', 'Return', wait=2)
# The cheat mode; the whole map shown.
lines += held('Alt_L', 'w') + held('Alt_L', 'i') + held('Alt_L', 'n')
lines += held('Shift_L', 'F4', wait=2) + keys('Return', wait=3)
# Jamestown: in the view mode, a click on (40, 41) (the view centred on it), a colonist created
# there; in the move mode, clicked (its hint closed), B: the name, the woodcut, the colony screen's
# hint, Escape.
lines += keys('v', wait=1) + click(72, 96)
lines += held('Shift_L', 'F1', wait=2) + keys('Return', wait=3)
lines += keys('m', wait=2) + click(120, 112) + keys('Return', wait=2)
lines += keys('b', wait=3) + keys('Return', wait=4) + keys('Return', wait=4)
lines += keys('Return', wait=3) + keys('Escape', wait=3) + shot('jamestown')
# Plymouth: the view mode's cursor (on the caravel, C centres the view on it) three tiles up, at
# (40, 39); the colonist created, selected, B (no access to the ocean: "that is what I had in
# mind"), the name, Escape.
lines += keys('v', wait=1) + keys('c', wait=2) + keys('Up', 'Up', 'Up', wait=1) + keys('c', wait=2)
lines += held('Shift_L', 'F1', wait=2) + keys('Return', wait=3)
lines += keys('m', wait=2) + click(120, 112)
lines += keys('b', wait=3) + keys('Down', 'Return', wait=3) + keys('Return', wait=4) + keys('Escape', wait=3)
lines += shot('plymouth')
# A wagon train (the menu's seventh line) where the view mode's cursor is now (the soldier's
# tile, (40, 43)), selected from the tile's stack.
lines += keys('v', wait=1) + keys('c', wait=2) + keys('Down', wait=1) + keys('c', wait=2)
lines += held('Shift_L', 'F1', wait=2) + keys(*['Down'] * 6, wait=0.5) + keys('Return', wait=3)
lines += keys('m', wait=2) + click(120, 112) + keys('Return', wait=3) + shot('wagon_train')
# Create Trade Route: Jamestown, a land route, the name proposed, Plymouth.
lines += trade_menu('create') + shot('first_stop') + keys('Return', wait=3)
lines += shot('kind') + keys('Down', 'Return', wait=3)
lines += shot('name') + keys('Return', wait=3)
lines += keys('Down', wait=1) + shot('second_stop') + keys('Return', wait=3) + shot('editor')
# The editor: goods loaded at the first stop (two), unloaded at the second; the first loaded removed.
lines += click(LOAD_X, row(0), wait=3) + shot('load_menu') + keys('Down', 'Down', 'Return', wait=3)
lines += click(LOAD_X, row(0), wait=3) + keys('Down', 'Down', 'Down', 'Down', 'Return', wait=3)
lines += click(UNLOAD_X, row(1), wait=3) + keys('Down', 'Return', wait=3) + shot('cargo')
lines += click(211, row(0), wait=3) + shot('cargo_removed')
# A third stop (the menu of destinations), changed to the next colony, then deleted (the last line).
lines += click(COLONY_X, row(2), wait=3) + keys('Return', wait=3)
lines += click(COLONY_X, row(2), wait=3) + keys('Down', 'Return', wait=3) + shot('third_stop')
lines += click(COLONY_X, row(2), wait=3) + shot('delete_stop') + keys('Down', 'Return', wait=3) + shot('stop_deleted')
# The name clicked (TRADENAME), kept; OK.
lines += click(COLONY_X, 28, wait=3) + shot('rename') + keys('Return', wait=3)
lines += click(300, 180, wait=3)
EDITED = len(lines)
# Edit Trade Route: the route chosen, the editor closed with Return.
lines += trade_menu('edit') + shot('select') + keys('Return', wait=3) + keys('Return', wait=3)
# The wagon train (still the active unit) given the route: T, the route, its first stop.
lines += keys('t', wait=3) + shot('routes') + keys('Return', wait=3) + shot('stops') + keys('Return', wait=3)
# The special view off (No Special View), so that the other nations' turns are not shown; four
# turns, the wagon train following the route.
lines += held('Shift_L', 'F4', wait=2) + keys('Down', wait=1) + keys('Return', wait=3)
for turn in range(4):
    lines += keys('space', 'space', 'space', 'space', wait=1) + keys('Return', wait=3) + shot('turn%d' % turn)
# Delete Trade Route: the route, SUREDELETE's yes.
lines += trade_menu('delete') + keys('Return', wait=3) + shot('sure') + keys('Return', wait=3) + shot('deleted')
lines.append('quit\n')
assert len([l for l in ''.join(lines).splitlines() if l.split('#')[0].strip()]) <= 512, 'the script runner reads 512 lines'

# Three games: every replacement checked; then (to the editor's OK) the editor's click handler
# unchecked, then the stops' rows' too (a call made while another is checked is not checked itself).
CLICKS = ['trade_route_editor_handle_click', 'trade_route_editor_click_stop_row']
if os.environ.get('RECOL_VERIFY'):
    passes = [(os.environ['RECOL_VERIFY'], lines)]
else:
    passes = [('all', lines), ('all,-' + CLICKS[0], lines[:EDITED] + ['quit\n']),
              ('all,-' + ',-'.join(CLICKS), lines[:EDITED] + ['quit\n'])]
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
returncode, differing, verified = 0, [], []
for verify, script_lines in passes:
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(script_lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0',
                   RECOL_NO_AUDIO='1')
        limit = int(os.environ.get('RECOL_LIMIT', 1500))
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if os.environ.get('RECOL_KEEP') and verify == passes[0][0]:
            shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
            shutil.copytree(work, os.environ['RECOL_KEEP'])
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, verify) for l in report if l.startswith('verified') and
                 ('trade_route' in l or 'destination' in l or 'rumour' in l)]
    returncode = returncode or result.returncode
print('\n'.join(differing[:100] + verified))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
