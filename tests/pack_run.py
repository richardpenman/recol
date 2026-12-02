"""The standalone build with no Colonization at all: pack_run.py [CYCLES] [--install GAME_DIR] [--keep DIR]

Plays the scripted new game (tests/scripted_game.py: the title's menu, the difficulty, the
nation, the leader's name, the King's audience, the voyage, the map, founding a colony, CYCLES
turns, Europe) in build/recol-standalone with an empty game folder: every picture, sprite, font,
palette and text comes from the free asset pack (assets/, docs/ASSETS.md). The run must end as
the script ends (exit code 0, or 108: the game's own exit to DOS), take every screenshot, read no
file from anywhere but the pack and the empty folder, and save its games into that folder.

--install GAME_DIR plays the same with the player's Colonization as the game folder (the classic
files first, the pack only for what the folder lacks) and lists the files the pack supplied.
Then (unless --no-save-load) a game saved into the fourth slot and loaded back, and in a new run
on the same folder the opening menu's LOAD Game: the saves work with the pack too.
--keep DIR keeps the folder and the screenshots (as PNG). --america starts the game in America
(the map AMER2.MP: FreeCol's, converted, from build/freecol; without it the game says it cannot
start the game).

The sound is recorded (RECOL_WAV) and the music and effects files the files' driver plays listed
(src/game/files_driver.c, RECOL_TRACE_MUSIC): with FreeCol's files (build/freecol, found next to
the program; RECOL_FREECOL=none runs without them) the new game must play music; with the files'
driver loaded (the pack has effects) the active unit is fortified and an effect must play (0x58),
and the recording must not be silent."""
import argparse
import array
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(__file__))
from scripted_game import REPO, script_lines  # noqa: E402

def script(cycles, america=False):
    lines = script_lines(cycles)
    if america:
        # the opening menu's second choice, "Start a Game in AMERICA", then its first, the map of
        # America (AMER2.MP)
        at = next(i for i, l in enumerate(lines) if l.startswith('key space'))
        lines[at:at + 1] = ['key Down\n', 'wait 1\n', 'key space\n', 'wait 4\n', 'key Return\n']
        # then, from the landing, turns ended as tests/verify_mapgen.py ends them (the New World's
        # moves to found a colony are for its own map)
        lines = lines[:lines.index('shot start\n') + 1] + keys('Return', wait=1)
        for turn in range(cycles):
            lines += keys('Return', 'space', 'space', 'space', 'Return', wait=1) + ['shot turn%02d\n' % turn]
        lines.append('quit\n')
    else:
        # the active unit fortified: a sound effect (0x58, the pack's own file: FreeCol has none)
        at = lines.index('shot colony\n') + 1
        lines[at:at] = ['wait 2\n', 'key f\n', 'wait 3\n']
    out, waits = [], 0
    names = ['title', 'difficulty', 'nation', 'name', 'nation2', 'advantage']
    if america:
        names[1:1] = ['america', 'map']
    for line in lines:
        out.append(line)
        # a screenshot after each of the first waits: the menus before the King's audience
        if line.startswith('wait') and waits < len(names):
            out.append('shot %s\n' % names[waits])
            waits += 1
    out.insert(len(out) - 1, 'shot end\n')
    return out


def freecol_present(binary):
    """Whether the program finds FreeCol's files (RECOL_FREECOL, else freecol/ next to it, one
    folder up or in the current folder: docs/ASSETS.md)."""
    where = os.environ.get('RECOL_FREECOL')
    if where == 'none':
        return False
    here = os.path.dirname(os.path.abspath(binary))
    folders = [where] if where else [os.path.join(d, 'freecol') for d in (here, os.path.dirname(here), os.getcwd())]
    return any(os.path.exists(os.path.join(f, 'CREDITS.txt')) for f in folders)


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def save_load_scripts():
    """A new game saved into the fourth slot from the GAME menu and loaded back; then, in a new run
    on the same folder, the opening menu's LOAD Game (tests/verify_start_save_load.py's moves)."""
    new = ['wait 6\n'] + keys('Return', wait=4) + keys('Return', wait=4) + keys('Return', wait=4) + \
        keys('Return', wait=4) + keys('Return', 'Return', wait=6) + keys('Return', 'Return', wait=6) + \
        ['wait 50\n'] + keys('Return', wait=3)
    menu = lambda y: ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 3\n' % y]  # noqa: E731
    first = new + ['shot ingame\n'] + menu(63) + ['shot save_list\n'] + keys('Down', 'Down', 'Down', wait=0.5) + \
        keys('Return', wait=4) + ['shot saved\n'] + keys('Return', wait=2) + menu(71) + ['shot load_list\n'] + \
        keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=6) + ['shot loaded\n'] + keys('Return', wait=3) + \
        ['quit\n']
    second = ['wait 6\n'] + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4) + \
        ['shot opening_load_list\n'] + keys('Return', wait=8) + ['shot opening_loaded\n'] + keys('Return', wait=4) + \
        ['shot opening_game\n', 'quit\n']
    return first, second


def run(binary, game, work, name, lines, limit):
    shots = os.path.join(work, 'shots-' + name)
    os.makedirs(shots)
    script_path = os.path.join(work, 'script-%s.txt' % name)
    open(script_path, 'w').writelines(lines)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_TRACE_DOS='1',
               RECOL_ASSETS=os.path.join(REPO, 'assets'), RECOL_SCRIPT=script_path,
               RECOL_SHOTS=shots, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', TMPDIR=work,
               RECOL_WAV=os.path.join(work, name + '.wav'), RECOL_TRACE_MUSIC='1')
    for k in ('RECOL_VERIFY', 'RECOL_CUSTOM'):
        env.pop(k, None)
    try:
        r = subprocess.run([binary, game], env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        code, err = r.returncode, r.stderr
    except subprocess.TimeoutExpired as e:
        code, err = -9, (e.stderr or b'').decode('latin-1') if isinstance(e.stderr, bytes) else (e.stderr or '')
    return code, err, shots


def sound_report(err, wav):
    """What the files' driver played (its pieces of music and effects, in order) and how much of the
    recording (by tenths of a second) is not silent."""
    played = [l.split('files_driver: ', 1)[1] for l in err.splitlines() if l.startswith('files_driver: ')]
    pieces = [p for p in played if p.startswith(('music', 'effect')) and 'no file' not in p]
    loud = total = 0
    if os.path.exists(wav) and os.path.getsize(wav) > 44:
        samples = array.array('h', open(wav, 'rb').read()[44:])
        step = 2205
        for at in range(0, len(samples) - step, step):
            window = samples[at:at + step]
            total += 1
            loud += sum(v * v for v in window) / step > 100 ** 2
    return played, pieces, loud, total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cycles', nargs='?', type=int, default=3)
    ap.add_argument('--install')
    ap.add_argument('--keep')
    ap.add_argument('--america', action='store_true',
                    help='start a game in America (its map AMER2.MP from FreeCol\'s files: make freecol-assets)')
    ap.add_argument('--no-save-load', action='store_true')
    ap.add_argument('--binary', default=os.path.join(REPO, 'build', 'recol-standalone'))
    a = ap.parse_args()
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    ok = True
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
        game = os.path.join(work, 'game')
        if a.install:
            shutil.copytree(a.install, game, ignore=shutil.ignore_patterns('VICEROY.EXE', 'viceroy.exe', '*.SAV'))
        else:
            os.makedirs(game)
        lines = script(a.cycles, a.america)
        code, err, shots = run(a.binary, game, work, 'newgame', lines, 300 + 60 * a.cycles)
        opened = {}
        for line in err.splitlines():
            if line.startswith('dos: open '):
                f = line.split()
                opened[f[2]] = f[-1]
        wanted = [l.split()[1] for l in lines if l.startswith('shot ')]
        taken = sorted(os.listdir(shots))
        # (without the verification's pace the game may leave before the turns: as in
        # tests/standalone_compare.py, the later screenshots are reported, not required)
        required = [s for s in wanted if (a.america or not s.startswith('turn')) and s not in ('europe', 'end')]
        missing = [s for s in required if s + '.bmp' not in taken]
        saves = sorted(f for f in os.listdir(game) if f.upper().endswith('.SAV'))
        played, pieces, loud, total = sound_report(err, os.path.join(work, 'newgame.wav'))
        driver = any(p.startswith('loaded') for p in played)
        print('new game: exit code %d' % code)
        print('sound: %s; %d of %d tenths of a second not silent' %
              ('the files\' driver, which played: ' + '; '.join(
                  p.split(': ', 1)[0] + ' ' + os.path.basename(p.split(': ', 1)[-1]) for p in pieces[:12])
               if driver else 'no files\' driver (no music or effects files)', loud, total))
        print('files opened: %d (%s)' % (len(opened), ', '.join(sorted(n for n, s in opened.items() if s == 'ok'))))
        print('not found (optional): %s' % ', '.join(sorted(n for n, s in opened.items() if s != 'ok')))
        if a.install:
            own = {f.upper() for f in os.listdir(game)}
            from_pack = sorted(n for n, s in opened.items() if s == 'ok' and n.upper() not in own)
            print('from the pack (missing in the folder): %s' % (', '.join(from_pack) or 'none'))
        print('screenshots: %s; required missing: %s' % (', '.join(s[:-4] for s in taken), ', '.join(missing) or 'none'))
        print('saved games in the folder: %s' % (', '.join(saves) or 'none'))
        for line in [l for l in err.splitlines() if not l.startswith(('dos:', 'int21'))][-6:]:
            print('  ' + line)
        ok = code in (0, 108) and not missing and bool(saves)
        if driver:
            # the pack's effects (the fortified unit's) play; FreeCol's files add the music
            ok = ok and loud > 0 and (a.america or any(p.startswith('effect') for p in pieces))
            if freecol_present(a.binary):
                ok = ok and any(p.startswith('music') for p in pieces)
        all_shots = [shots]
        if not a.no_save_load:
            first, second = save_load_scripts()
            for name, script_lines_ in (('save-load', first), ('load-from-menu', second)):
                code, err, s = run(a.binary, game, work, name, script_lines_, 600)
                taken = sorted(f[:-4] for f in os.listdir(s))
                wanted = [l.split()[1] for l in script_lines_ if l.startswith('shot ')]
                missing = [w for w in wanted if w not in taken]
                print('%s: exit code %d, screenshots: %s; missing: %s' % (name, code, ', '.join(taken),
                                                                          ', '.join(missing) or 'none'))
                for line in [l for l in err.splitlines() if not l.startswith(('dos:', 'int21'))][-4:]:
                    print('  ' + line)
                ok = ok and code in (0, 108) and not missing
                all_shots.append(s)
            saves = sorted(f for f in os.listdir(game) if f.upper().endswith('.SAV'))
            print('saved games in the folder: %s' % ', '.join(saves))
            ok = ok and 'COLONY03.SAV' in [f.upper() for f in saves]
        if a.keep:
            from PIL import Image
            shutil.rmtree(a.keep, ignore_errors=True)
            os.makedirs(a.keep)
            for d in all_shots:
                for f in os.listdir(d):
                    Image.open(os.path.join(d, f)).save(os.path.join(a.keep, f[:-4] + '.png'))
            shutil.copytree(game, os.path.join(a.keep, 'game'))
    print('OK' if ok else 'FAILED')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
