"""The standalone build with no Colonization on the paths tests/pack_run.py does not take:
pack_paths.py [war] [diplomacy] [load] [--saves GAME_DIR] [--keep DIR] [--freecol FOLDER]

Each game runs build/recol-standalone on an empty folder with the free asset pack (assets/), so
every file comes from the pack, without FreeCol's files (RECOL_FREECOL=none: their music would
change the game's course, since the game draws a random number for each piece it starts, and the
scripts' moves are for the games played without; --freecol FOLDER plays with them). Each must end as its script ends (exit code 0, or 108: the game's own exit), take every
screenshot its script asks for, and never reach a call without C (the standalone build ends the
program then: "has no C function").

  war        independence: a new game (England, the defaults) to Jamestown, the game's cheat mode,
             Advance Revolution Status three times (the war of succession, the Declaration signed,
             the foreign intervention), the game saved (the fourth slot), then a turn of the war
             (tests/verify_independence.py's moves)
  load       a new run on the war's folder: the opening menu's LOAD Game, the war's save loaded and
             a turn of the war played from it (with war)
  diplomacy  a new game to Jamestown, the cheat mode; a Dutch soldier and an English scout made
             next to each other (Create Unit), the scout moved: the English and the Dutch meet, the
             Dutch envoy talks with the player (nations_negotiate: the meeting's woodcut, the
             demands, the treaty), and the Dutch anthem is asked for (the files' driver's trace)
  --saves GAME_DIR  also loads each of the saved games in that folder (COLONYnn.SAV: the player's
             own) with the pack and ends a turn in each

--keep DIR keeps the games' folders and screenshots (as PNG) in DIR/NAME."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(__file__))
from scripted_game import REPO  # noqa: E402


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def held(modifier, name, wait=1.5):
    """A key pressed while a modifier is held down (the game reads the modifier with the key)."""
    return ['down %s\nwait 0.3\n' % modifier, 'key %s\nwait 0.5\n' % name, 'wait %s\nup %s\nwait 0.5\n' % (wait, modifier)]


def shot(name):
    return ['shot %s\n' % name]


NEW_GAME = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
            if not line.startswith('shot')]
NEW_GAME = NEW_GAME[:NEW_GAME.index(next(l for l in NEW_GAME if l.startswith('wait 50'))) + 1]

# As tests/verify_independence.py: four turns west, the soldier and the pioneer land; the natives'
# messages; the cheat mode.
LANDING = list(NEW_GAME)
LANDING += keys('Return', wait=1)
for turn in range(4):
    LANDING += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
LANDING += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
LANDING += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
LANDING += keys('Return', wait=4) + keys('Escape', wait=2)
LANDING += keys('Return', 'Return', 'Return', wait=2) + shot('landed')
LANDING += held('Alt_L', 'w') + held('Alt_L', 'i') + held('Alt_L', 'n')

EXIT_COLONY = ['click 311 183\nwait 2\n']
FREECOL = 'none'


def menu(y):
    """The GAME menu's line at y (63: Save Game, 71: Load Game)."""
    return ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 3\n' % y]


def save(slot):
    return menu(63) + keys(*['Down'] * slot, wait=0.5) + keys('Return', wait=4) + keys('Return', wait=2)


def war_lines():
    lines = list(LANDING)
    lines += keys('space', 'Return', 'Return', wait=2) + shot('next_turn')
    lines += keys('b', wait=3) + keys('Return', wait=5) + keys('Return', wait=4) + shot('colony')
    lines += keys('Escape', 'Escape', wait=3)
    lines += keys('s', 's', 's', wait=2) + keys('F3', wait=3) + shot('congress_report') + keys('Return', wait=3)
    lines += shot('congress') + keys('Return', wait=2)
    for turn in range(4):
        lines += keys('s', 's', 'Return', 'Return', 'Return', wait=1.5) + EXIT_COLONY
    lines += shot('before')
    lines += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + shot('succession') + keys('Return', 'Return', wait=2)
    lines += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + ['wait 20\n'] + shot('declaration')
    lines += keys('Return', wait=4) + keys('Return', 'Return', 'Return', 'Return', wait=2) + shot('declared')
    lines += EXIT_COLONY + held('Shift_L', 'F7', wait=3) + shot('intervention') + keys('Return', 'Return', 'Return', wait=2)
    lines += EXIT_COLONY + save(3) + shot('saved')
    # a turn of the war: the King's force lands (and, with the pack's quick game, takes the colony
    # and ends the game: the script may end there)
    lines += keys('s', 's', 'Return', 'Return', 'Return', 'Return', wait=1.5) + EXIT_COLONY + shot('war00')
    lines.append('quit\n')
    return lines


def load_lines(slot, turns=1):
    """The opening menu's LOAD Game (its fourth line), the save in `slot`, then `turns` turns."""
    lines = ['wait 6\n'] + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4) + shot('load_list')
    lines += keys(*['Down'] * slot, wait=0.5) + keys('Return', wait=8) + shot('loaded')
    for turn in range(turns):
        lines += keys('Return', wait=3) + keys('s', 's', 'Return', 'Return', 'Return', 'Return', wait=1.5)
        lines += EXIT_COLONY + shot('turn%02d' % turn)
    lines.append('quit\n')
    return lines


def diplomacy_lines():
    """Jamestown founded (the first father chosen), then the cheat mode's Create Unit: a Dutch
    soldier (Foreign Unit, the Dutch) two tiles west of the soldier, an English scout between them;
    the scout selected (a click on it in the move mode) moves north, next to the Dutch soldier: the
    two nations meet (unit_check_contacts, nations_negotiate): the woodcut, the Dutch envoy, his
    demands and offers (the first answer each time)."""
    lines = list(LANDING)
    lines += keys('space', 'Return', 'Return', wait=2)
    lines += keys('b', wait=3) + keys('Return', wait=5) + keys('Return', wait=4)
    lines += keys('Escape', 'Escape', wait=3) + keys('s', 's', 's', wait=2) + keys('Return', wait=3) + shot('colony')
    lines += keys('v', wait=2) + keys('Left', 'Left', wait=1)
    lines += held('Shift_L', 'F1', wait=2) + keys(*['Down'] * 13, wait=0.3) + keys('Return', wait=2)   # Foreign Unit
    lines += keys('Down', 'Down', 'Down', wait=0.3) + keys('Return', wait=2)                           # the Dutch
    lines += keys('Down', 'Down', wait=0.3) + keys('Return', wait=2) + shot('dutch')                   # a soldier
    lines += keys('Right', wait=1) + held('Shift_L', 'F1', wait=2) + keys(*['Down'] * 4, wait=0.3)
    lines += keys('Return', wait=2) + shot('scout')                                                     # a scout
    lines += keys('m', wait=2) + ['click 56 112\nwait 2\n'] + keys('KP_8', wait=3) + shot('meeting')
    for i in range(5):
        lines += keys('Return', wait=3) + shot('talk%d' % i)
    lines.append('quit\n')
    return lines


def run(binary, game, work, name, lines, limit, pack=True, extra=None):
    """Plays `lines` in `binary` on the folder `game`: with the asset pack (`pack`), else on the
    folder's own files alone; `extra`: more environment. Returns (good, the screenshots' folder,
    the standard error)."""
    count = len([l for l in ''.join(lines).splitlines() if l.split('#')[0].strip()])
    assert count <= 4096, '%s: %d script lines (the runner reads 4096: src/dos/script.c)' % (name, count)
    shots = os.path.join(work, 'shots-' + name)
    os.makedirs(shots)
    script_path = os.path.join(work, 'script-%s.txt' % name)
    open(script_path, 'w').writelines(lines)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1',
               RECOL_ASSETS=os.path.join(REPO, 'assets'), RECOL_SCRIPT=script_path, RECOL_SHOTS=shots,
               SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', TMPDIR=work,
               RECOL_SCREEN='320x200', RECOL_RESIZABLE='0', RECOL_TRACE_MUSIC='1')
    for k in ('RECOL_VERIFY', 'RECOL_CUSTOM'):
        env.pop(k, None)
    env['RECOL_FREECOL'] = FREECOL
    if not pack:
        env.pop('RECOL_ASSETS')
    env.update(extra or {})
    try:
        r = subprocess.run([binary, game], env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        code, err = r.returncode, r.stderr
    except subprocess.TimeoutExpired as e:
        code, err = -9, (e.stderr or b'').decode('latin-1') if isinstance(e.stderr, bytes) else (e.stderr or '')
    wanted = [l.split()[1] for l in lines if l.startswith('shot ')]
    taken = sorted(f[:-4] for f in os.listdir(shots))
    missing = [w for w in wanted if w not in taken]
    no_c = [l for l in err.splitlines() if 'has no C function' in l or 'Assertion' in l]
    print('%s: exit code %d, screenshots: %s; missing: %s' % (name, code, ', '.join(taken), ', '.join(missing) or 'none'))
    for line in no_c[:3] + [l for l in err.splitlines() if not l.startswith(('dos:', 'int21', 'files_driver'))][-4:]:
        print('  ' + line)
    return code in (0, 108) and not missing and not no_c, shots, err


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('games', nargs='*', default=['war', 'load', 'diplomacy'])
    ap.add_argument('--saves')
    ap.add_argument('--keep')
    ap.add_argument('--binary', default=os.path.join(REPO, 'build', 'recol-standalone'))
    ap.add_argument('--freecol', default='none', help='FreeCol\'s files\' folder (default: none)')
    a = ap.parse_args()
    global FREECOL
    FREECOL = a.freecol
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    ok, kept = True, {}
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
        war_game = os.path.join(work, 'war')
        os.makedirs(war_game)
        if 'war' in a.games or 'load' in a.games:
            good, kept['war'], _ = run(a.binary, war_game, work, 'war', war_lines(), 1500)
            saves = sorted(f.upper() for f in os.listdir(war_game) if f.upper().endswith('.SAV'))
            print('  saved games: %s' % (', '.join(saves) or 'none'))
            ok = ok and good and 'COLONY03.SAV' in saves
        if 'load' in a.games:
            good, kept['load'], _ = run(a.binary, war_game, work, 'load', load_lines(3), 600)
            ok = ok and good
        if 'diplomacy' in a.games:
            game = os.path.join(work, 'diplomacy')
            os.makedirs(game)
            good, kept['diplomacy'], err = run(a.binary, game, work, 'diplomacy', diplomacy_lines(), 900)
            # the Dutch leader's talk starts with their anthem (sound command 0x8023)
            anthem = any(l.startswith('files_driver: music 8023') for l in err.splitlines())
            print('  the Dutch anthem (0x8023) asked for: %s' % ('yes' if anthem else 'no'))
            ok = ok and good and anthem
        if a.saves:
            for f in sorted(os.listdir(a.saves)):
                u = f.upper()
                if not (u.startswith('COLONY') and u.endswith('.SAV') and u[6:8].isdigit()):
                    continue
                game = os.path.join(work, 'saved-' + u[:8])
                os.makedirs(game)
                shutil.copy(os.path.join(a.saves, f), os.path.join(game, u))
                good, kept[u[:8]], _ = run(a.binary, game, work, u[:8], load_lines(int(u[6:8])), 600)
                ok = ok and good
        if a.keep:
            from PIL import Image
            for name, d in kept.items():
                out = os.path.join(a.keep, name)
                shutil.rmtree(out, ignore_errors=True)
                os.makedirs(out)
                for f in os.listdir(d):
                    Image.open(os.path.join(d, f)).save(os.path.join(out, f[:-4] + '.png'))
    print('OK' if ok else 'FAILED')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
