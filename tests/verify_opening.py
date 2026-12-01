"""Check the opening and the ending in C (src/game/opening.c, closing.c: OPENING.EXE and
CLOSING.EXE reconstructed) against the originals run from the player's files:
verify_opening.py GAME_DIR [opening|skip|closing|chain ...]

The originals run in build/recol-independent's interpreter (RECOL_DOS_PROGRAM: the program loaded
alone, all its code interpreted, none of reCol's C in its place), the C in the build RECOL_BINARY
names (default build/recol-independent), both on the virtual clock (RECOL_VCLOCK). Each run
records, at each of the program's readings of its 60 Hz clock that finds a new value, the screen
(the VGA's pixels and palette, hashed: RECOL_FRAMES) and what it asks of the sound driver
(RECOL_SOUND_LOG); it ends where VICEROY.EXE would start (RECOL_STOP_AT_GAME), with the command the
program chained to and the screen it leaves.

  opening  "opening -g", as COLONIZE.BAT starts it, played to its end: the logo (fades), the
           voyage, the credits, the animations, the game's logo. Every distinct screen of the
           original, in order, must be the C's (the longest common sequence), but for the
           screens of a fade (the logo's fade in and out: the pace of their steps comes from the
           retrace's timing, which the two runs' clocks do not share) and the one between the logo
           and the voyage (the original's loading takes it two ticks, the C's none); the screens
           at the same tick are counted; the screen it leaves must be the same; the driver's
           commands the same, in the same order (their ticks are shown); the chained command
           "viceroy -o".
  skip     the same with a mouse click during the logo and Escape during the voyage: straight to
           the game's logo and "Loading Game...": the screen it leaves must be the same.
  closing  "closing -gok", as VICEROY.EXE runs it when the game is won (RECOL_FIRST_PROGRAM in
           the C's run), to its end: the screens (no fades but the palette's first setting) and
           the commands as above; "viceroy -ow".
  chain    the game itself chaining: VICEROY.EXE started as a demonstration that ends at once
           ("-dz"): it runs "opening -od" through DOS's EXEC (or the standalone build's execv),
           the C plays, and chains to "viceroy -od".

All by default. Exit 0 when every check passes. RECOL_KEEP=dir keeps the runs' files."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
args = sys.argv[1:]
if not args:
    sys.exit(__doc__)
game = os.path.abspath(args.pop(0))
CASES = ('opening', 'skip', 'closing', 'chain')
chosen = args or list(CASES)
for case in chosen:
    if case not in CASES:
        sys.exit('unknown case %s (%s)' % (case, ', '.join(CASES)))
reference = os.environ.get('RECOL_REFERENCE', os.path.join(REPO, 'build', 'recol-independent'))
binary = os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent'))
for path in (reference, binary):
    if not os.path.exists(path):
        sys.exit('%s is missing: make it first' % path)

# The originals' addresses (from their debugging information): the clock's reading routine
# (timer_read), the clock (_timer_60_low), the sound library's driver set-up, command and shutdown.
ORIGINALS = {
    'OPENING.EXE': dict(RECOL_FRAME_CALL='031b:0006', RECOL_FRAME_CLOCK='0b31:5cb6',
                        RECOL_SOUND_CALLS='init=076e:0000,command=076e:0004,shutdown=076e:0059'),
    'CLOSING.EXE': dict(RECOL_FRAME_CALL='024a:0002', RECOL_FRAME_CLOCK='0a5d:4f4c',
                        RECOL_SOUND_CALLS='init=068e:000e,command=068e:0012,shutdown=068e:0067'),
}
FINAL = 0xffffffff

work = tempfile.mkdtemp(prefix='recol-opening-', dir=os.environ.get('TMPDIR'))
folder = os.path.join(work, 'game')
os.makedirs(folder)
for name in os.listdir(game):
    if not name.upper().endswith('.SAV'):
        os.symlink(os.path.join(game, name), os.path.join(folder, name))


def run(name, program, extra, script=None, timeout=1800):
    """A run: its screens [(clock, hash)], its sound log [(clock, what, argument)], the command it
    chained to."""
    out = os.path.join(work, name)
    os.makedirs(out, exist_ok=True)
    env = dict(os.environ, RECOL_VCLOCK='1', RECOL_SEED='1', RECOL_FIXES='none', RECOL_STOP_AT_GAME='1',
               RECOL_FRAMES=os.path.join(out, 'frames.txt'), RECOL_SOUND_LOG=os.path.join(out, 'sound.txt'),
               SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', **extra)
    for key in ('RECOL_SCRIPT', 'RECOL_OPENING', 'RECOL_FIRST_PROGRAM', 'RECOL_DOS_PROGRAM', 'RECOL_COMMAND_LINE',
                'RECOL_VERIFY', 'RECOL_ORIGINAL'):
        if key not in extra:
            env.pop(key, None)
    if script:
        with open(os.path.join(out, 'script.txt'), 'w') as f:
            f.write(script)
        env['RECOL_SCRIPT'] = os.path.join(out, 'script.txt')
    result = subprocess.run([program, folder], env=env, capture_output=True, text=True, timeout=timeout)
    with open(os.path.join(out, 'output.txt'), 'w') as f:
        f.write(result.stdout + result.stderr)
    chained = ''
    for line in result.stderr.splitlines():
        if line.startswith('recol: chains to '):
            chained = line[len('recol: chains to '):]
    frames = []
    if os.path.exists(env['RECOL_FRAMES']):
        for line in open(env['RECOL_FRAMES']):
            clock, value = line.split()
            frames.append((int(clock), value))
    sound = []
    if os.path.exists(env['RECOL_SOUND_LOG']):
        for line in open(env['RECOL_SOUND_LOG']):
            fields = line.split()
            sound.append((int(fields[0]), fields[1], int(fields[2], 16)))
    return frames, sound, chained


def original(name, exe, command_line, script=None):
    return run(name, reference, dict(ORIGINALS[exe], RECOL_DOS_PROGRAM=exe, RECOL_COMMAND_LINE=command_line),
               script)


def distinct(frames):
    screens = []
    for clock, value in frames:
        if clock != FINAL and (not screens or screens[-1][1] != value):
            screens.append((clock, value))
    return screens


def common_sequence(a, b):
    """The longest common subsequence of two lists: the indexes in a of its items."""
    n, m = len(a), len(b)
    table = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            table[i][j] = table[i + 1][j + 1] + 1 if a[i] == b[j] else max(table[i + 1][j], table[i][j + 1])
    i = j = 0
    taken = []
    while i < n and j < m:
        if a[i] == b[j]:
            taken.append(i)
            i += 1
            j += 1
        elif table[i + 1][j] >= table[i][j + 1]:
            i += 1
        else:
            j += 1
    return taken


def commands(sound):
    """The driver's calls, the polls of whether the music still plays (command 8) as one."""
    out = []
    for clock, what, argument in sound:
        if what == 'command' and argument == 8 and out and out[-1][1:] == ('command', 8):
            continue
        out.append((clock, what, argument))
    return out


failures = []


def check(case, condition, message):
    print('  %s %s' % ('ok  ' if condition else 'FAIL', message))
    if not condition:
        failures.append('%s: %s' % (case, message))


def compare(case, ref, c, allowed_missing, expected_command):
    (ref_frames, ref_sound, ref_chained), (c_frames, c_sound, c_chained) = ref, c
    ref_screens, c_screens = distinct(ref_frames), distinct(c_frames)
    check(case, len(ref_screens) > 0 and len(c_screens) > 0,
          'screens recorded: original %d ticks (%d distinct screens), C %d ticks (%d)' %
          (len(ref_frames), len(ref_screens), len(c_frames), len(c_screens)))
    taken = set(common_sequence([v for _, v in ref_screens], [v for _, v in c_screens]))
    missing = [ref_screens[i][0] for i in range(len(ref_screens)) if i not in taken]
    unexplained = [clock for clock in missing if not any(lo <= clock <= hi for lo, hi in allowed_missing)]
    check(case, not unexplained,
          '%d of the original\'s %d distinct screens are the C\'s, in the same order (not: %s%s)' %
          (len(taken), len(ref_screens), missing[:12] or 'none', '; unexplained %s' % unexplained[:12]
           if unexplained else ''))
    by_clock = dict(c_frames)
    same_tick = [clock for clock, value in ref_frames if clock != FINAL and by_clock.get(clock) == value]
    print('       the same screen at the same tick: %d of %d ticks' % (len(same_tick), len(ref_frames)))
    ref_final, c_final = dict(ref_frames).get(FINAL), by_clock.get(FINAL)
    check(case, ref_final is not None and ref_final == c_final, 'the screen it leaves: original %s, C %s' %
          (ref_final, c_final))
    a, b = commands(ref_sound), commands(c_sound)
    # (the arguments of the set-up and the commands; the shutdown's are none, the original's stack)
    def calls(log):
        return [(what, argument if what != 'shutdown' else 0) for _, what, argument in log]
    check(case, calls(a) == calls(b), 'the sound driver\'s calls: %s' %
          ', '.join('%s %04x (tick %d / %d)' % (x[1], x[2], x[0], y[0]) for x, y in zip(a, b)))
    check(case, ref_chained == expected_command and c_chained == expected_command,
          'chained to "%s" (original "%s")' % (c_chained, ref_chained))


if 'opening' in chosen:
    print('opening: "opening -g" to its end')
    ref = original('opening-original', 'OPENING.EXE', '-g')
    c = run('opening-c', binary, dict(RECOL_OPENING='1'))
    # the logo's fade in (from its 32nd step of 6 ticks) and out (196th), the start of the voyage
    logo = [(31 * 6, 31 * 6 + 40), (195 * 6, 195 * 6 + 40)]
    compare('opening', ref, c, logo + [(228 * 6, 230 * 6)], 'viceroy -o')

if 'skip' in chosen:
    print('skip: a click during the logo, Escape during the voyage')
    script = 'wait 8\nclick 160 100\nwait 6\nkey Escape\n'
    ref = original('skip-original', 'OPENING.EXE', '-g', script)
    c = run('skip-c', binary, dict(RECOL_OPENING='1'), script)
    ticks = [max(clock for clock, _ in frames if clock != FINAL) for frames in (ref[0], c[0])]
    check('skip', all(tick < 1500 for tick in ticks), 'skipped: ended at tick %d / %d (of about 8,500)' % tuple(ticks))
    ref_final, c_final = dict(ref[0]).get(FINAL), dict(c[0]).get(FINAL)
    check('skip', ref_final == c_final and ref_final, 'the screen it leaves (the game\'s logo, "Loading Game..."): '
          '%s / %s' % (ref_final, c_final))
    check('skip', ref[2] == c[2] == 'viceroy -o', 'chained to "%s" (original "%s")' % (c[2], ref[2]))

if 'closing' in chosen:
    print('closing: "closing -gok" to its end')
    ref = original('closing-original', 'CLOSING.EXE', '-gok')
    c = run('closing-c', binary, dict(RECOL_FIRST_PROGRAM='closing -gok'))
    first = [clock for clock, _ in distinct(ref[0])][:1]
    compare('closing', ref, c, [(first[0], first[0])] if first else [], 'viceroy -ow')

if 'chain' in chosen:
    print('chain: VICEROY.EXE\'s demonstration ending, "opening -od", back to the game')
    frames, sound, chained = run('chain', binary, dict(RECOL_OPENING='0', RECOL_COMMAND_LINE='-dz',
                                                       RECOL_TRACE_PROGRAMS='1'))
    output = open(os.path.join(work, 'chain', 'output.txt')).read()
    check('chain', 'recol: running opening -od' in output.replace('OPENING.EXE', 'opening').lower() or
          'running opening' in output.lower(), 'the game ran the opening: %s' %
          [line for line in output.splitlines() if line.startswith('recol: running')])
    check('chain', chained == 'viceroy -od', 'the opening chained to "%s"' % chained)
    check('chain', len(distinct(frames)) > 100, 'the opening played: %d distinct screens' % len(distinct(frames)))

if os.environ.get('RECOL_KEEP'):
    shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
    shutil.copytree(work, os.environ['RECOL_KEEP'], symlinks=True)
shutil.rmtree(work, ignore_errors=True)
if failures:
    print('FAILED: %d check(s)' % len(failures))
    for failure in failures:
        print('  ' + failure)
    sys.exit(1)
print('all checks passed: %s' % ', '.join(chosen))
