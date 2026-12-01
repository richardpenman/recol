"""Exercise the units' actions and the voyages (overlay 08) with the hand-written replacements
checked against the recompiled original: verify_unit_actions.py GAME_DIR [TURNS]

A new game (England, the defaults, a fixed seed) as tests/verify_lifted.py starts it: the caravel
sails west, the soldier lands and the pioneer founds Jamestown. Then TURNS turns (default 16) in
which the active unit is told to plow, build a road or fortify, while the computer players' units
work, go somewhere, found colonies and sail to and from Europe. A human player plays, so that
the computer players' turns are not shown and their units' moves are checked; the replacements
that call those of overlay 08 are left unchecked (CALLERS: a call made while another is checked
is not checked itself); a second game leaves overlay 08's own callers unchecked too.
RECOL_VERIFY overrides (one game).
RECOL_KEEP=dir keeps the game folder, the script and its screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]
turns = int(sys.argv[2]) if len(sys.argv) > 2 else 16

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def shot(name):
    return ['shot %s\n' % name]


# As tests/verify_lifted.py: four turns west, the soldier lands, the pioneer founds Jamestown.
lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2) + shot('colony')
# Then turns: the messages dismissed, the active unit plows (p), builds a road (r) or fortifies
# (f), or the order is refused; the other units wait (space).
for turn in range(turns):
    order = 'p' if turn % 3 == 0 else 'r' if turn % 3 == 1 else 'f'
    lines += keys('Return', order, 'Return', 'space', 'space', 'Return')
    lines += shot('turn%02d' % turn)
lines.append('quit\n')

# The replacements calling overlay 08's functions (checked, they would hide them).
CALLERS = ['ai_unit_turn', 'ai_unit_plan', 'ai_nation_plan', 'ai_colony_plan', 'ai_colony_turn',
           'ai_colony_build_road_to_neighbour', 'ai_nation_buy_in_europe', 'europe_ship_set_sail',
           'natives_process_turn', 'tribe_process_turn', 'village_process_turn', 'unit_attack',
           'unit_check_contacts', 'nations_negotiate', 'colony_screen_handle_key', 'europe_screen_handle_key']
# (the first game leaves nation_advance_voyages unchecked too, for the ships landed from Europe;
# tests/verify_lifted.py and verify_natives_combat.py check it.) In a second game, overlay 08's
# own callers too, so that what they call is checked on its own
# calls (a colony's name, the tools used up, the natives' land bought, a voyage's legs).
INNER = ['unit_found_colony', 'unit_work_plow', 'unit_work_road', 'unit_follow_goto', 'unit_follow_trade_route',
         'nation_advance_voyages', 'voyage_land_arriving_ships', 'unit_sail_from_europe']
passes = [os.environ['RECOL_VERIFY']] if os.environ.get('RECOL_VERIFY') else [
    'all,' + ','.join('-' + n for n in CALLERS + ['nation_advance_voyages']),
    'all,' + ','.join('-' + n for n in CALLERS + INNER)]
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
returncode, differing, verified = 0, [], []
for verify in passes:
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1', RECOL_VCLOCK='1',
                   RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen')
        limit = 300 + 60 * turns
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if os.environ.get('RECOL_KEEP'):
            keep = os.environ['RECOL_KEEP'] + ('' if verify == passes[0] else '-inner-unchecked')
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, 'pass %d' % (passes.index(verify) + 1)) for l in report if l.startswith('verified')]
    returncode = returncode or result.returncode
print('\n'.join(differing[:100] + verified))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
