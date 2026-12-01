"""Exercise the advisers' reports and the score (overlay 05) and the Colonizopedia (overlay 22)
with every hand-written replacement checked against the recompiled original (RECOL_VERIFY=all), at
320x200: verify_reports_pedia.py GAME_DIR

Three games, each new (England, the defaults, a fixed seed); the script runner reads at most 512
lines, hence more than one:
  reports  the reports F1 to F10 on the map at once (no colony yet), then the caravel sails west,
           the soldier and the pioneer land, the natives are met and the pioneer founds a colony
           (its woodcut), and the reports again (the labor adviser's clicked on a specialty).
  pedia    F1 on the map (the terrain under the cursor's page), then the COLONIZOPEDIA menu's
           categories one after the other: each index browsed (the arrows, Tab, the keypad's
           keys), entries opened with Return and with a click, their pages closed with a key;
           Escape and "(Exit)" leave. Then the landing (the woodcuts of these firsts).
  leaves   the pedia game again with only the entries' helpers checked: those only the checked
           index functions call (whose checks run the callees' replacements alone).
The reports and the pages wait for the player, so they are not checked call by call: what they
draw is worth comparing with a build without the replacements (RECOL_KEEP=dir keeps the scripts
and the screenshots of the first two games in dir/reports and dir/pedia; RECOL_BINARY picks the
binary). With RECOL_VERIFY set, only the first two games run, checking what it names."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

NEW_GAME = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
            if not line.startswith('shot')]
NEW_GAME = NEW_GAME[:NEW_GAME.index(next(l for l in NEW_GAME if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def click(x, y, wait=2):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


# ---- the reports ----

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


REPORTS = list(NEW_GAME)
# The captain's advice; the reports at the start (no colony yet).
REPORTS += keys('Return', wait=2)
REPORTS += reports('start')
# The caravel sails west to the coast in four turns; the soldier and the pioneer make landfall;
# the natives are met at the end of the turn (their messages); in the next turn the pioneer founds
# a colony (b, the name accepted) and its screen opens; Escape closes its first message.
for turn in range(4):
    REPORTS += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
REPORTS += keys('Left', 'Down', wait=2) + click(90, 161)
REPORTS += keys('Down', 'space', *['Return'] * 7, wait=3)
REPORTS += click(70, 127) + keys('Return', wait=2)
REPORTS += keys('Left', 'b', 'Return', 'space', 'Return', 'Return', 'b', 'Return', 'Return', wait=3)
REPORTS += keys('Return', 'Return', 'Return', 'Return', 'space', 'b', 'Return', 'Return', wait=3)
REPORTS += keys('b', wait=3) + keys('Return', wait=5) + shot('colony') + keys('Escape', wait=3) + shot('map')
REPORTS += reports('colony')
REPORTS.append('quit\n')

# ---- the Colonizopedia ----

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


PEDIA = list(NEW_GAME)
PEDIA += keys('Return', wait=3)                         # the captain's advice
# The terrain under the cursor (F1 on the map).
PEDIA += keys('F1', wait=2.5) + shot('f1_terrain') + keys('space', wait=2.5)
for name, y in CATEGORIES:
    PEDIA += open_category(y) + shot('index_' + name)
    PEDIA += page(name + '_first')                       # the first entry
    # down a few (the keypad's 2 and 8 too), open; to the next column and around the ends, open
    PEDIA += keys('Down', '2', 'Down', 'Down', '8', wait=0.3) + page(name + '_second')
    PEDIA += keys('Up', 'Up', 'Right', 'Left', '4', 'Tab', '6', wait=0.3) + shot(name + '_moved') + page(name + '_third')
    # an entry clicked (the second row of the first column)
    PEDIA += click(50, 33, wait=4) + shot(name + '_clicked') + keys('space', wait=4)
    if name == 'buildings':
        PEDIA += ['move 300 8\nwait 2\n'] + shot('exit_pointed') + click(300, 8, wait=4)     # (Exit)
    else:
        PEDIA += keys('Escape', wait=4)
    PEDIA += shot('left_' + name)
PEDIA += shot('after_pedia')
# The caravel sails west to the coast; the soldier lands (a woodcut), the pioneer founds a colony.
for turn in range(4):
    PEDIA += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
PEDIA += keys('Left', 'Down', wait=2) + click(90, 161) + keys('Down', 'Return', wait=2)
PEDIA += shot('woodcut_landing') + keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return')
PEDIA += keys('b', wait=2) + shot('woodcut_colony') + keys('Return', wait=4)
PEDIA += shot('colony_founded')
PEDIA.append('quit\n')

for script in (REPORTS, PEDIA):
    assert len([l for l in ''.join(script).splitlines() if l.split('#')[0].strip()]) <= 512, \
        'the script runner reads 512 lines'

# The entries' helpers that only the checked index functions call.
LEAVES = 'pedia_add_entry,pedia_swap_entries,pedia_entry_position,pedia_entry_name'


def run(lines, verify, keep):
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0',
                   RECOL_NO_AUDIO='1')   # (no audio thread: the sound card's state moves only with the game)
        limit = int(os.environ.get('RECOL_LIMIT', 2400))
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if keep:
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep, ignore=shutil.ignore_patterns('game'))
    return result.returncode, [l for l in result.stderr.splitlines() if l.startswith('verif')]


keep = os.environ.get('RECOL_KEEP')
verify = os.environ.get('RECOL_VERIFY', 'all')
returncode, report = 0, []
for name, lines in (('reports', REPORTS), ('pedia', PEDIA)):
    code, lines_out = run(lines, verify, keep and os.path.join(keep, name))
    returncode = returncode or code
    report += lines_out
if 'RECOL_VERIFY' not in os.environ and not returncode:
    returncode, more = run(PEDIA, LEAVES, None)
    report += more
differing = [l for l in report if l.startswith('verify ')]
print('\n'.join([l for l in report if not l.startswith('verify ')][-400:] + differing))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
