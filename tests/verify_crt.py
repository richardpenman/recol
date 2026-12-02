"""Exercise the C library's start, end and internal routines in C (src/game/crt_start.c,
crt_spawn.c, crt_io.c's register routines, screen_effects.c's dissolve) checked against the
recompiled originals, each on its own calls: only they are checked (RECOL_VERIFY lists them).
The internal routines are only called by the originals of functions whose C does their work
itself (_output, write, malloc, _memmax, the heap's growth, sopen, the dissolve): those originals
are run in place of their C (RECOL_ORIGINAL), so that the routines are called, and checked.
verify_crt.py GAME_DIR

A new game (England, the defaults, a fixed seed), the reports, a turn, the game saved and loaded
back from the GAME menu, then Exit to DOS (exit, the check for null pointer writes, the vectors
put back). Played twice: with all the routines checked, then with only the internal ones (their
callers unchecked: a call made while another is checked is not). The routines never checked are
listed (the run-time errors' messages, execv's spawning, _cexit and _c_exit are not
reached: no run-time error, no chaining to another program; crt_setargv is checked only in the
recompiled build, RECOL_BINARY=build/recol). RECOL_KEEP=dir keeps the game folder, the script and
its screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

ROUTINES = '''
crt_start crt_setenvp crt_setargv crt_cinit crt_exit crt_exit_quick crt_cexit crt_cexit_quick crt_null_check
crt_restore_vectors crt_fatal_error crt_runtime_error_banner crt_runtime_message_text crt_runtime_message_write
crt_execv crt_spawn_search_path crt_spawn_try_extensions crt_spawn_file crt_spawn_build_blocks crt_dos_exec
crt_output_next_word crt_output_next_long crt_output_next_pointer crt_output_put_char crt_output_put_chars
crt_output_put_repeated crt_output_convert_number crt_write_flush crt_heap_search crt_heap_last_block
crt_heap_free_total crt_heap_room_to_grow crt_heap_grow_dos_block crt_sopen_attribute
screen_dissolve_pixels screen_dissolve_calibrate screen_dissolve_frame_pixels
'''.split()
# the callers whose originals call the internal routines
ORIGINALS = 'crt_output crt_write crt_nmalloc crt_memmax crt_heap_grow crt_sopen'.split()

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def game_menu(y):
    """The GAME menu pulled down by a click on its name, an option clicked (Save Game 63, Load Game
    71, Exit to DOS 111)."""
    return ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 3\n' % y]


lines += keys('Return', wait=3)
for report in ('F1', 'F2', 'F3', 'F6', 'F9'):
    lines += keys(report, wait=3) + keys('Escape', 'Return', wait=1.5)
lines += keys('space', 'Return', 'Return', wait=3)
lines += game_menu(63) + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4) + ['shot saved\n']
lines += keys('Return', wait=2)
lines += game_menu(71) + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=6) + ['shot loaded\n']
lines += keys('Return', wait=3)
lines += game_menu(111) + keys('Down', wait=0.5) + ['shot exit\n'] + keys('Return', wait=10)
lines.append('quit\n')

INTERNAL = [name for name in ROUTINES if not name.startswith(('crt_start', 'crt_set', 'crt_cinit', 'crt_exit',
                                                                'crt_cexit', 'crt_null', 'crt_restore'))]
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
passes = [os.environ['RECOL_VERIFY']] if os.environ.get('RECOL_VERIFY') else [','.join(ROUTINES), ','.join(INTERNAL)]
returncode, differing, verified = 0, [], []
for number, verify in enumerate(passes):
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_ORIGINAL=','.join(ORIGINALS),
                   RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work,
                   SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
        limit = 900
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')),
                                     copy], env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if os.environ.get('RECOL_KEEP'):
            keep = os.environ['RECOL_KEEP'] + ('-internal' if number else '')
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, 'internal' if number else 'all') for l in report
                 if l.startswith('verified ') and ' 0 of ' not in l]
    # (the game exits with 108 after Exit to DOS)
    returncode = returncode or (0 if result.returncode == 108 else result.returncode)
checked = {l.split()[1].rstrip(':') for l in verified}
print('\n'.join(differing[:100] + verified))
print('never checked: %s' % ' '.join(name for name in ROUTINES if name not in checked))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
