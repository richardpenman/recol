"""Play the same scripted game in the standalone build (docs/STANDALONE.md) and in a reference build
that runs the original code (build/recol-independent unless RECOL_REFERENCE names another), and
compare their screenshots.  Usage: standalone_compare.py GAME_DIR [CYCLES]

The script is tests/verify_lifted.py's (a new game, England, the defaults, a fixed seed: to the
coast, Jamestown founded, CYCLES turns with the reports every fifth), without the verification.
The reference runs with the built-in data segment, as the standalone build does, and both play
the music and the sound effects with the sound driver in C (src/game/sound_c_driver.h; RECOL_WAV
records them, tests/verify_sound_driver.py compares them). Without the verification's pace the
script's keys do not land where verify_lifted.py's do, and the game may end before the script
does (exit code 108 in both, the game's normal exit to DOS, as after Exit to DOS in
tests/verify_resident.py): the standalone run must end as the reference's and take every
screenshot the reference takes; the screenshots that differ are listed (timing makes a few differ at
times: the clock runs differently in the start-up, which the reference interprets).
RECOL_KEEP=dir keeps both runs' folders and screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

from scripted_game import script_lines

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]
cycles = int(sys.argv[2]) if len(sys.argv) > 2 else 3

lines = script_lines(cycles)


def run(binary, folder, work, extra):
    copy = os.path.join(folder, 'game')     # the game saves (autosaves) into its folder
    shutil.copytree(game, copy, ignore=shutil.ignore_patterns('VICEROY.EXE', 'viceroy.exe')
                    if 'standalone' in binary else None)
    shots = os.path.join(folder, 'shots')
    os.makedirs(shots)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_SCRIPT=os.path.join(work, 'script.txt'),
               RECOL_SHOTS=shots, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', **extra)
    env.pop('RECOL_VERIFY', None)
    limit = 300 + 60 * cycles
    try:
        result = subprocess.run([binary, copy], env=env, stderr=subprocess.PIPE, text=True, errors='replace',
                                timeout=limit)
        code, stderr = result.returncode, result.stderr
    except subprocess.TimeoutExpired as expired:
        stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
        code = -9
        print('%s did not finish within %d s: killed' % (binary, limit))
    return code, stderr, shots


standalone = os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-standalone'))
reference = os.environ.get('RECOL_REFERENCE', os.path.join(REPO, 'build', 'recol-independent'))
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    open(os.path.join(work, 'script.txt'), 'w').writelines(lines)
    os.makedirs(os.path.join(work, 'standalone'))
    os.makedirs(os.path.join(work, 'reference'))
    code, stderr, shots = run(standalone, os.path.join(work, 'standalone'), work, {})
    print('standalone: exit code %d' % code)
    for line in stderr.splitlines()[-30:]:
        print('  ' + line)
    ref_code, ref_stderr, ref_shots = run(reference, os.path.join(work, 'reference'), work,
                                          {'RECOL_BUILTIN_DATA': '1'})
    print('reference (%s): exit code %d' % (os.path.basename(reference), ref_code))
    differing, missing = [], []
    for name in sorted(os.listdir(ref_shots)):
        mine = os.path.join(shots, name)
        if not os.path.exists(mine):
            missing.append(name)
            continue
        a, b = open(mine, 'rb').read(), open(os.path.join(ref_shots, name), 'rb').read()
        if a != b:
            pixels = sum(x != y for x, y in zip(a, b)) + abs(len(a) - len(b))
            differing.append('%s (%d bytes)' % (name, pixels))
    total = len(os.listdir(ref_shots))
    print('screenshots: %d, the same: %d, differing: %s, missing in the standalone run: %s' % (
        total, total - len(differing) - len(missing), ', '.join(differing) or 'none', ', '.join(missing) or 'none'))
    if os.environ.get('RECOL_KEEP'):
        shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
        shutil.copytree(work, os.environ['RECOL_KEEP'])
sys.exit(1 if code != ref_code or missing else 0)
