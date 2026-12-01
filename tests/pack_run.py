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
--keep DIR keeps the folder and the screenshots (as PNG)."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(__file__))
from scripted_game import REPO, script_lines  # noqa: E402

def script(cycles):
    lines = script_lines(cycles)
    out, waits = [], 0
    names = ['title', 'difficulty', 'nation', 'name', 'nation2', 'advantage']
    for line in lines:
        out.append(line)
        # a screenshot after each of the first waits: the menus before the King's audience
        if line.startswith('wait') and waits < len(names):
            out.append('shot %s\n' % names[waits])
            waits += 1
    out.insert(len(out) - 1, 'shot end\n')
    return out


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
               RECOL_SHOTS=shots, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', TMPDIR=work)
    for k in ('RECOL_VERIFY', 'RECOL_CUSTOM'):
        env.pop(k, None)
    try:
        r = subprocess.run([binary, game], env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        code, err = r.returncode, r.stderr
    except subprocess.TimeoutExpired as e:
        code, err = -9, (e.stderr or b'').decode('latin-1') if isinstance(e.stderr, bytes) else (e.stderr or '')
    return code, err, shots


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cycles', nargs='?', type=int, default=3)
    ap.add_argument('--install')
    ap.add_argument('--keep')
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
        lines = script(a.cycles)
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
        required = [s for s in wanted if not s.startswith('turn') and s not in ('europe', 'end')]
        missing = [s for s in required if s + '.bmp' not in taken]
        saves = sorted(f for f in os.listdir(game) if f.upper().endswith('.SAV'))
        print('new game: exit code %d' % code)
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
