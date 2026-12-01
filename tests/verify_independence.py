"""Exercise the founding fathers, the liberty bells and independence (overlay 06) with every
hand-written replacement checked against the recompiled original (RECOL_VERIFY=all), at 320x200:
verify_independence.py GAME_DIR [TURNS_SECONDS]

Three games, each new (England, the defaults, a fixed seed), started as tests/verify_lifted.py does
(the caravel sails west, the soldier and the pioneer land):
  war        the soldier founds Jamestown; a few turns (the bells' first father elected, the
             Continental Congress); then the game's cheat mode (Alt-W, Alt-I, Alt-N) and its
             Advance Revolution Status (Shift-F7) three times: the war of succession, the
             declaration of independence (the Declaration signed, the other nations withdrawn,
             the units in Europe seized), the foreign intervention; two turns of the war (the
             Continental Army mobilized, the King's force lands next to Jamestown, captures the
             units there and takes the colony; the intervention lands). The computer players' unit
             turns are not checked there (the battles wait for the clock), what they call is.
  war-original  the same with the originals of the replacements that wait for the player
             (RECOL_ORIGINAL=WAITING): its screenshots must be those of the war.
  automated  Set Human Player (Shift-F5): none, the computer plays every nation for
             TURNS_SECONDS of the game's clock (default 300): their bells, the fathers they elect
             and who join, their rebels; checked with the callers left unchecked (CALLERS), so that
             what they call is checked on its own calls.
The messages, the election's menu, the Congress and the Declaration wait for the player: those
calls are not checked (see src/game/fathers.c and independence.c), what they call is. With
RECOL_VERIFY set, the games check what it names. RECOL_KEEP=dir keeps the games' folders, scripts
and screenshots in dir/war, dir/war-original and dir/automated."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]
seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 300

NEW_GAME = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
            if not line.startswith('shot')]
NEW_GAME = NEW_GAME[:NEW_GAME.index(next(l for l in NEW_GAME if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def held(modifier, name, wait=1.5):
    """A key pressed while a modifier is held down (the game reads the modifier with the key)."""
    return ['down %s\nwait 0.3\n' % modifier, 'key %s\nwait 0.5\n' % name, 'wait %s\nup %s\nwait 0.5\n' % (wait, modifier)]


def shot(name):
    return ['shot %s\n' % name]


# As tests/verify_lifted.py: four turns west, the soldier and the pioneer land.
LANDING = list(NEW_GAME)
LANDING += keys('Return', wait=1)
for turn in range(4):
    LANDING += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
LANDING += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
LANDING += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
LANDING += keys('Return', wait=4) + keys('Escape', wait=2)
# The natives' messages; the cheat mode.
LANDING += keys('Return', 'Return', 'Return', wait=2) + shot('landed')
LANDING += held('Alt_L', 'w') + held('Alt_L', 'i') + held('Alt_L', 'n')

# ---- the war of independence ----
EXIT_COLONY = ['click 311 183\nwait 2\n']
WAR = list(LANDING)
# The turn ends (the caravel skipped); in the next, the soldier founds Jamestown on the coast (b,
# the name accepted, its woodcut; Escape closes its screen's hint, then the screen).
WAR += keys('space', 'Return', 'Return', wait=2) + shot('next_turn')
WAR += keys('b', wait=3) + keys('Return', wait=5) + keys('Return', wait=4) + shot('colony') + keys('Escape', 'Escape', wait=3)
# The units sentried: none waits for orders (Return on Jamestown's tile would open the colony). The Continental Congress's report, then the Congress (a key each).
WAR += keys('s', 's', 's', wait=2) + keys('F3', wait=3) + shot('congress_report') + keys('Return', wait=3)
WAR += shot('congress') + keys('Return', wait=2)
# A few turns: the messages (the first father's election: its menu's first line).
# (A message's first choice may open Jamestown's screen: a click on its Exit button closes it; on
# the map the click falls on the status panel.)
for turn in range(4):
    WAR += keys('s', 's', 'Return', 'Return', 'Return', wait=1.5) + EXIT_COLONY
WAR += shot('before')
# Advance Revolution Status: 75% rebels and the war of succession (its message); then the
# declaration (the Declaration signed, a key; the messages); then the intervention.
WAR += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + shot('succession') + keys('Return', 'Return', wait=2)
WAR += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + ['wait 20\n'] + shot('declaration')
WAR += keys('Return', wait=4) + keys('Return', 'Return', 'Return', 'Return', wait=2) + shot('declared')
WAR += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + shot('intervention') + keys('Return', 'Return', 'Return', wait=2)
# The war's turns: the messages answered (the first line of a choice), new units sentried.
# Two turns: the King's force lands and takes Jamestown in the second (the script quits before the
# game ends with it).
for turn in range(2):
    WAR += keys('s', 's', 'Return', 'Return', 'Return', 'Return', wait=1.5) + EXIT_COLONY
    WAR += shot('war%02d' % turn)
WAR.append('quit\n')

# ---- the computer players ----
AUTOMATED = list(LANDING)
AUTOMATED += held('Shift_L', 'F5', wait=2) + keys('Up', wait=1) + keys('Return', wait=3) + keys('Return', wait=3)
for i in range(seconds // 3):
    AUTOMATED += keys('Escape', wait=3)
    if i % 20 == 19:
        AUTOMATED += shot('automated%02d' % (i // 20))
AUTOMATED.append('quit\n')

# The callers left unchecked in the automated game: a call made while another is checked is not
# checked itself, so their callees are checked on their own calls.
CALLERS = ['nation_add_liberty_bells', 'nation_update_rebel_sentiment', 'ai_colony_turn', 'colony_process_turn',
           'ai_nation_plan', 'ai_unit_plan', 'natives_process_turn', 'tribe_process_turn', 'village_process_turn',
           'unit_attack', 'nations_negotiate', 'nations_update_relations', 'unit_check_contacts']
# The replacements that wait for the player (never checked, or only in their quiet cases): the war
# is played again with their originals (RECOL_ORIGINAL), and the screenshots of the two games must
# be the same.
WAITING = ['continental_congress_show', 'nation_add_founding_father', 'nation_choose_next_father',
           'nation_add_liberty_bells', 'nation_seize_units_in_europe', 'war_of_succession', 'tile_capture_rebel_units',
           'tory_uprising', 'ref_land_invasion', 'foreign_force_arrive', 'intervention_declare_war',
           'declaration_of_independence_show', 'nation_declare_independence', 'nation_king_expand_ref',
           'nation_mobilize_continental_army', 'war_of_independence_turn', 'mercenaries_offer',
           'nation_update_rebel_sentiment', 'menu_declare_independence']
# In the war, the computer players' unit turns (the Tories') attack the human player's units: the
# battles wait for the clock, so those turns are not checked, what they call is.
WAR_VERIFY = os.environ.get('RECOL_VERIFY', 'all,-ai_unit_turn')
GAMES = [('war', WAR, WAR_VERIFY, None),
         ('war-original', WAR, WAR_VERIFY, ','.join(WAITING)),
         ('automated', AUTOMATED, os.environ.get('RECOL_VERIFY', 'all,' + ','.join('-' + n for n in CALLERS)), None)]
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
returncode, differing, verified = 0, [], []
shots = {}
only = os.environ.get('RECOL_GAMES')    # (development: a comma-separated list of the games to play)
for tag, lines, verify, original in GAMES:
    if only and tag not in only.split(','):
        continue
    assert len(lines) <= 512, '%s: %d script lines (the runner reads 512)' % (tag, len(lines))
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
        env.pop('RECOL_ORIGINAL', None)
        if original:
            env['RECOL_ORIGINAL'] = original
        limit = 2400
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        shots[tag] = {name: open(os.path.join(work, name), 'rb').read()
                      for name in sorted(os.listdir(work)) if name.endswith('.bmp')}
        if os.environ.get('RECOL_KEEP'):
            keep = os.path.join(os.environ['RECOL_KEEP'], tag)
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, tag) for l in report if l.startswith('verified')]
    returncode = returncode or result.returncode
# The war with and without the waiting replacements: the same screens.
if 'war' in shots and 'war-original' in shots:
    for name in sorted(set(shots['war']) | set(shots['war-original'])):
        if shots['war'].get(name) != shots['war-original'].get(name):
            differing.append('screenshot %s differs from the originals\' game' % name)
    verified.append('screenshots: %d of the war compared with the originals\' game' % len(shots['war']))
print('\n'.join(differing[:100] + verified))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
