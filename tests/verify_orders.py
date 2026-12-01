"""Exercise the player's orders to units (overlay 01, and the units' work in overlay 08) with every
hand-written replacement checked against the recompiled original (RECOL_VERIFY=all), at 320x200:
verify_orders.py GAME_DIR

A new game (England, the defaults, a fixed seed) as tests/verify_lifted.py starts it: the caravel
sails west and the soldier and the pioneer land. The GAME menu's dialogs are opened (the tutorial's
hints turned off: they would wait for the player when a unit is selected). Then the cheat mode
(Alt-W, Alt-I, Alt-N) creates a pioneer, a wagon train and a colonist on the soldier's tile
(Shift-F1, in the view mode), and the units are given orders from the keyboard as they come:
fortify, sentry, wait, plow, a road, no orders, a colony founded (its name asked), load and unload
in it, goods overboard, join it, a trade route (none), disband (not confirmed); then turns go by
(the units' work goes on: selected_unit_follow_orders). The game is played twice: with
every replacement checked (but status_panel_draw: see UNCHECKED), then with the callers of other
replacements unchecked (CALLERS), so that what they call is checked on its own calls. Which keys
reach which unit depends on the game: the screenshots show it. RECOL_VERIFY overrides (one game).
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


def held(modifier, name, wait=1.5):
    """A key pressed while a modifier is held down (the game reads the modifier with the key)."""
    return ['down %s\nwait 0.3\n' % modifier, 'key %s\nwait 0.5\n' % name, 'wait %s\nup %s\nwait 0.5\n' % (wait, modifier)]


def shot(name):
    return ['shot %s\n' % name]


# As tests/verify_lifted.py: four turns west, the soldier lands, the pioneer founds Jamestown.
lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2)
lines += keys('Return', 'Return', 'Return', wait=2) + shot('landed')
# The GAME menu's dialogs (the menu pulled down by a click on its name, an option clicked): the
# tutorial's hints turned off in the game options (they would show and wait), the music's second menu.
lines += ['click 20 3\nwait 1.5\n', 'click 40 15\nwait 2\n', 'click 90 148\nwait 1\n'] + shot('dialog_options')
lines += keys('Return', wait=2)
for y, name in [(23, 'colony_options'), (39, 'sound'), (47, 'music')]:
    lines += ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 2\n' % y] + shot('dialog_' + name) + keys('Return', wait=2)
lines += keys('Return', wait=2) + shot('closed_dialogs')
# The cheat mode; units created on the soldier's tile, south of the caravel (Shift-F1 in the view mode, its menu of unit
# types), then the turns: each unit asks for orders in turn.
lines += held('Alt_L', 'w') + held('Alt_L', 'i') + held('Alt_L', 'n') + shot('cheat')
lines += keys('v', wait=1) + keys('Down', wait=1) + shot('view')
for row, name in [(1, 'pioneer'), (6, 'wagon'), (0, 'colonist')]:
    lines += held('Shift_L', 'F1', wait=2) + keys(*(['Down'] * row), wait=0.5) + keys('Return', wait=2) + shot('created_' + name)
lines += keys('space', wait=2) + shot('moving')
# Orders to the units as they come: fortify, sentry, wait, plow, a road, no orders; the colonist founds
# Jamestown (B: its name, the woodcut, its screen closed), then the soldier fortifies there (the turn
# ends: the Continental Congress's choice) and the others take orders in the colony: the wagon train
# loads, unloads, throws nothing overboard; join the colony (B), plow, a road, a trade route (none:
# TRADENONE), sentry, wait.
orders = ['f', 's', 'w', 'p', 'r', 'space', 'b', 'Return', 'Return', 'Escape', 'f', 'Return', 'l', 'u', 'o',
          'space', 'b', 'p', 'r', 't', 'Return', 's', 'w', 'space', 'space']
for i, key in enumerate(orders):
    lines += keys(key, wait=2) + shot('order%02d_%s' % (i, key))
lines += held('Shift_L', 'd', wait=2) + shot('disband') + keys('Down', 'Return', wait=2) + shot('disband_no')
# The turns go by: the units' work goes on (the pioneer plowing, the road), the next unit each time.
for i in range(6):
    lines += keys('space', 'space', wait=2) + shot('turn%02d' % i)
lines.append('quit\n')

CALLERS = ['selected_unit_plow', 'selected_unit_build_road', 'selected_unit_build_colony', 'selected_unit_fortify',
           'selected_unit_sail_to_europe', 'selected_unit_load_cargo', 'selected_unit_unload_cargo',
           'unit_stack_choose_active', 'selected_unit_wait', 'selected_unit_no_orders', 'selected_unit_disband',
           'selected_unit_dump_cargo', 'view_mode_enter', 'orders_menu_update', 'unit_select_next']
# status_panel_draw (widescreen.c) reaches a message waiting for the player in this game, with the
# original orders as with these: it is left unchecked here.
UNCHECKED = ['status_panel_draw']
passes = [os.environ['RECOL_VERIFY']] if os.environ.get('RECOL_VERIFY') else \
    ['all,' + ','.join('-' + n for n in UNCHECKED), 'all,' + ','.join('-' + n for n in UNCHECKED + CALLERS)]
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
returncode, differing, verified = 0, [], []
for verify in passes:
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
        limit = 900
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if os.environ.get('RECOL_KEEP'):
            keep = os.environ['RECOL_KEEP'] + ('' if verify == passes[0] else '-callers-unchecked')
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, 'all' if verify == passes[0] else 'callers unchecked') for l in report if l.startswith('verified')]
    returncode = returncode or result.returncode
print('\n'.join(differing[:100] + verified))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
