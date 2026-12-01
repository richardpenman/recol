"""Check the sound drivers in C (src/game/sound_c_driver.h: adlib_driver.c, pas_driver.c,
midi_driver.c, sound_digitized.c) against the original drivers interpreted from the player's
*SOUND.COL: verify_sound_driver.py GAME_DIR [CYCLES] [DRIVER...]

DRIVER: adlib (ASOUND.COL, the music card AdLib: RECOL_MUSIC=adlib, CONFIG.COL's 0x10), pas
(PSOUND.COL: RECOL_MUSIC=sb16, the Sound Blaster 16's OPL3 at 220h, 0x20), roland (RSOUND.COL:
RECOL_MUSIC=roland, an MT-32 on the MPU-401 at 330h, 0x30), gm (GSOUND.COL: RECOL_MUSIC=gm, General
MIDI on the MPU-401, 0x38); all four by default. The digitized sounds are on the player's configured
card (a Sound Blaster) with each.

For each, the scripted game of tests/standalone_compare.py (a new game, England, the defaults, a
fixed seed: the voyage, Jamestown founded, CYCLES turns, Europe) played:

1. in build/recol-independent with the original driver (RECOL_ORIGINAL=<name>: its x86 code
   interpreted) and with the C, both recording the sound ports' writes with their time
   (RECOL_PORT_LOG: the OPL's, the MPU-401's, the Sound Blaster's, the DMA controllers', the
   interrupt masks') and the sound (RECOL_WAV): the two must be the same, write for write and
   sample for sample (the C does what the original does, its interrupt polls included, so the two
   games run the same);
2. in build/recol-independent with every call of the driver checked against the original
   (RECOL_VERIFY: <name>_command, _tick, _service, _irq, _irq_test; each call run twice from the
   same state, the registers, the memory, the sound ports' writes and the interrupt polls
   (RECOL_VERIFY_POLLS) compared): no call may differ;
3. in build/recol-standalone (no VICEROY.EXE, no interpreter), recording its sound: the music's
   writes and the sound effects must be there, and are compared with the independent build's (the
   two builds' clocks differ from the start-up on, which the independent build interprets, so the
   music starts at another time: the comparison is of the sound ports' writes without their time,
   and of the recordings' loudness).

The MIDI drivers' music goes out of the emulated MPU-401 as MIDI bytes, which reCol does not
synthesize (src/dos/midi.c): their recordings hold the digitized sounds only.

RECOL_KEEP=dir keeps the runs' folders, logs and recordings in dir."""
import array
import os
import shutil
import subprocess
import sys
import tempfile
import wave

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
args = sys.argv[1:]
game = args.pop(0)
cycles = int(args.pop(0)) if args and args[0].isdigit() else 2

OPL = ('388', '389', '38a', '38b')
DRIVERS = {
    # RECOL_MUSIC, the C's name, the music's ports (as RECOL_PORT_LOG writes them)
    'adlib': ('adlib', 'adlib_driver', OPL, 'OPL'),
    'pas': ('sb16', 'pas_driver', OPL + ('220', '221', '222', '223'), 'OPL3'),
    'roland': ('roland', 'roland_driver', ('330', '331'), 'MPU-401'),
    'gm': ('gm', 'gm_driver', ('330', '331'), 'MPU-401'),
}
chosen = args or list(DRIVERS)
for name in chosen:
    if name not in DRIVERS:
        sys.exit('unknown driver %s (%s)' % (name, ', '.join(DRIVERS)))

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2)
for cycle in range(cycles):
    lines += keys('Return', 'p', 'Return', 'space', 'space', 'Return')
lines += keys('e', wait=3) + keys('Escape', wait=3)
lines.append('quit\n')

independent = os.environ.get('RECOL_REFERENCE', os.path.join(REPO, 'build', 'recol-independent'))
standalone = os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-standalone'))


def run(binary, folder, script, extra):
    copy = os.path.join(folder, 'game')     # the game saves (autosaves) into its folder
    shutil.copytree(game, copy, ignore=shutil.ignore_patterns('VICEROY.EXE', 'viceroy.exe')
                    if 'standalone' in binary else None)
    log, wav = os.path.join(folder, 'ports.log'), os.path.join(folder, 'sound.wav')
    env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_PORT_LOG=log,
               RECOL_WAV=wav, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', **extra)
    for name in ('RECOL_VERIFY', 'RECOL_ORIGINAL', 'RECOL_NO_SOUND_DRIVER'):
        if name not in extra:
            env.pop(name, None)
    limit = 900 + 120 * cycles
    try:
        result = subprocess.run([binary, copy], env=env, stderr=subprocess.PIPE, text=True, errors='replace',
                                timeout=limit)
        code, stderr = result.returncode, result.stderr
    except subprocess.TimeoutExpired as expired:
        stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
        code = -9
        print('%s did not finish within %d s: killed' % (os.path.basename(binary), limit))
    return code, stderr, log, wav


def read_log(path):
    try:
        return [line.split() for line in open(path)]
    except OSError:
        return []


def samples(path):
    try:
        with wave.open(path) as w:
            data = array.array('h', w.readframes(w.getnframes()))
    except (OSError, EOFError, wave.Error):
        return array.array('h')
    return data


def loudness(data):
    """The recording's mean absolute amplitude, and its share of non-silent seconds."""
    if not data:
        return 0.0, 0.0
    total = sum(abs(x) for x in data) / len(data)
    second = 22050
    loud = [any(abs(x) > 64 for x in data[i:i + second]) for i in range(0, len(data), second)]
    return total, sum(loud) / len(loud)


def check(driver, work, script):
    music, name, music_ports, music_label = DRIVERS[driver]
    failures = []

    def ports_summary(log):
        n = sum(1 for t, port, v in log if port in music_ports)
        dsp = sum(1 for t, port, v in log if port == '22c')
        return '%d writes (%d %s, %d Sound Blaster DSP)' % (len(log), n, music_label, dsp)

    runs = {}
    for run_name, binary, extra in (('original', independent, {'RECOL_ORIGINAL': name}),
                                    ('c', independent, {}),
                                    ('verify', independent, {'RECOL_VERIFY_POLLS': '1', 'RECOL_VERIFY': ','.join(
                                        name + '_' + entry for entry in ('command', 'tick', 'service', 'irq', 'irq_test'))}),
                                    ('standalone', standalone, {})):
        folder = os.path.join(work, driver, run_name)
        os.makedirs(folder)
        code, stderr, log, wav = run(binary, folder, script, dict(extra, RECOL_MUSIC=music))
        runs[run_name] = code, stderr, read_log(log), samples(wav)
        mean, share = loudness(runs[run_name][3])
        print('%s %s: exit code %d; sound ports: %s; recording: %.1f s, mean amplitude %.0f, %.0f%% of its seconds '
              'not silent' % (driver, run_name, code, ports_summary(runs[run_name][2]), len(runs[run_name][3]) / 22050,
                              mean, share * 100))
        for line in stderr.splitlines():
            if 'sound driver' in line or line.startswith('recol:'):
                print('  ' + line)

    # 1. the original driver and the C: the same game, the same writes at the same times
    original, c = runs['original'], runs['c']
    if original[0] != c[0]:
        failures.append('exit codes: original %d, C %d' % (original[0], c[0]))
    first = next((i for i, (a, b) in enumerate(zip(original[2], c[2])) if a != b), None)
    if first is None and len(original[2]) != len(c[2]):
        first = min(len(original[2]), len(c[2]))
    if first is not None:
        failures.append('the sound ports\' writes differ from write %d: original %s, C %s' % (
            first, ' '.join(original[2][first]) if first < len(original[2]) else 'none',
            ' '.join(c[2][first]) if first < len(c[2]) else 'none'))
    else:
        print('%s: original and C: the same %d sound port writes, at the same times' % (driver, len(c[2])))
    if original[3] != c[3]:
        failures.append('the recordings differ (%d and %d samples)' % (len(original[3]), len(c[3])))
    else:
        print('%s: original and C: the same recording (%d samples)' % (driver, len(c[3])))
    if not any(port in music_ports for t, port, v in c[2]):
        failures.append('no %s writes: no music' % music_label)
    if not any(port == '22c' for t, port, v in c[2]):
        failures.append('no Sound Blaster DSP writes: no digitized sound effects')

    # 2. every call checked
    verify = runs['verify']
    differing = [l for l in verify[1].splitlines() if l.startswith('verify ')]
    verified = [l for l in verify[1].splitlines() if l.startswith('verified ' + name)]
    print('\n'.join(differing[:50] + verified))
    # (the checked game is slower: the script's quit may end it before the game does, exit code 0)
    if differing or verify[0] not in (0, c[0]) or not verified:
        failures.append('checked calls: exit code %d, %d differing' % (verify[0], len(differing)))

    # 3. the standalone build
    alone = runs['standalone']
    if alone[0] != c[0]:
        failures.append('exit codes: standalone %d, independent %d' % (alone[0], c[0]))
    if not any(port in music_ports for t, port, v in alone[2]):
        failures.append('the standalone build wrote nothing to the %s: no music' % music_label)
    if not any(port == '22c' for t, port, v in alone[2]):
        failures.append('the standalone build wrote no DSP commands: no digitized sound effects')
    untimed_c = [(p, v) for t, p, v in c[2]]
    untimed_alone = [(p, v) for t, p, v in alone[2]]
    same = next((i for i, (a, b) in enumerate(zip(untimed_c, untimed_alone)) if a != b), min(len(untimed_c), len(untimed_alone)))
    print('%s: standalone and independent: their first %d sound port writes the same (of %d, %d); recordings %s' % (
        driver, same, len(untimed_alone), len(untimed_c), 'the same' if alone[3] == c[3] else 'different (the clocks differ)'))
    mean_c, share_c = loudness(c[3])
    mean_alone, share_alone = loudness(alone[3])
    if share_alone < share_c * 0.5 or mean_alone < mean_c * 0.5:
        failures.append('the standalone recording is much quieter than the independent build\'s')
    return ['%s: %s' % (driver, failure) for failure in failures]


failures = []
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    for driver in chosen:
        failures += check(driver, work, script)
    if os.environ.get('RECOL_KEEP'):
        shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
        shutil.copytree(work, os.environ['RECOL_KEEP'])
print('\n'.join(failures) if failures else 'the C drivers play as the originals (%s)' % ', '.join(chosen))
print('%d failures' % len(failures))
sys.exit(1 if failures else 0)
