"""The opening's and the ending's videos (src/game/video.c, docs/ASSETS.md): video_test.py [GAME_DIR]

Short MPEG-1 + MP2 clips are made for the run (tools/mpeg1_clip.py: exact colours, a tone or
silence; never kept, never in the repository) and played by build/recol-standalone (RECOL_BINARY
names another) with an empty game folder and the free asset pack (assets/), on the virtual clock:

  absent    no video anywhere: the opening runs as before (no video; the pack lacks its files, so
            it fails with its own message) and the game starts as without it ("viceroy", not
            "viceroy -o": it sets the screen up itself), its menu shown (the screen lit);
  opening   the pack's video/OPENING.MPG (red, then blue, with a tone) and OPENING-L.MPG (640 x 400:
            green, then magenta): at the HD renderer's default 4x the large one plays, its frames
            decoded (all 48) and shown full colour through the HD frame (the HD screenshots: green
            0.6 s in, magenta 1.6 s in), its tone in the game's sound output (RECOL_WAV), to its
            end, then "viceroy -o";
  opening1x the same at RECOL_HD=0 (the HD renderer at the game's resolution): the 320 x 200 one
            (red, then blue);
  skip      a ten-second video stopped by Escape after a second: back to the game ("viceroy -o")
            at once, the game's logo over the coast kept under its menu (the screen not black);
            and by a mouse click;
  pointer   the same video with the game's pointer drawn (the script's pointer_cover, as a program
            that ended with it shown leaves it) and the system's mouse beside the picture (a
            1280 x 600 window), at 4x and at RECOL_HD=0: the window shows the video's frame as it
            is, never the pixels under the game's pointer put over it;
  ending    the custom folder's video/CLOSING.MPG (silent: the program's music plays over it),
            "closing -gok" (RECOL_FIRST_PROGRAM) to its end, then "viceroy -ow";
  ffmpeg    when ffmpeg is installed, a clip of its own encoders (testsrc and a sine) plays too.

With GAME_DIR (the player's Colonization) also: the standalone build with it and the pack's video
plays the classic animation (the install's), but the custom folder's video; and the build that
runs the original's code (build/recol-independent, a test build) never plays one.

Exit 0 when every check passes."""
import array
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import mpeg1_clip  # noqa: E402

RED, BLUE, GREEN, MAGENTA, GREY = 0xff0000, 0x0000ff, 0x00ff00, 0xff00ff, 0x808080
failures = []


def check(case, condition, message):
    print('  %s %s' % ('ok  ' if condition else 'FAIL', message))
    if not condition:
        failures.append('%s: %s' % (case, message))


def run(binary, game, work, name, env_extra, script, timeout=300):
    out = os.path.join(work, name)
    shots = os.path.join(out, 'shots')
    os.makedirs(shots)
    script_path = os.path.join(out, 'script.txt')
    with open(script_path, 'w') as f:
        f.write(script)
    env = dict(os.environ, RECOL_VCLOCK='1', RECOL_SEED='1', RECOL_FIXES='none', RECOL_TRACE_VIDEO='1',
               RECOL_TRACE_PROGRAMS='1', RECOL_OPENING='1', RECOL_SCRIPT=script_path, RECOL_SHOTS=shots,
               RECOL_HD_SHOTS='1', RECOL_ASSETS=os.path.join(REPO, 'assets'), RECOL_WAV=os.path.join(out, 'out.wav'),
               SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', TMPDIR=work, RECOL_FREECOL='none')
    for key in ('RECOL_VERIFY', 'RECOL_CUSTOM', 'RECOL_HD', 'RECOL_VIDEO', 'RECOL_FIRST_PROGRAM', 'RECOL_STOP_AT_GAME',
                'RECOL_RESIZABLE', 'RECOL_SCREEN', 'RECOL_CLASSIC'):
        env.pop(key, None)
    env.update(env_extra)
    try:
        r = subprocess.run([binary, game], env=env, capture_output=True, text=True, errors='replace', timeout=timeout)
        code, err = r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        code, err = -9, ''
    with open(os.path.join(out, 'output.txt'), 'w') as f:
        f.write(err)
    videos = [l for l in err.splitlines() if l.startswith('recol: video ')]
    chained = [l.split('recol: chains to ', 1)[1] for l in err.splitlines() if l.startswith('recol: chains to ')]
    programs = [l.split('recol: running ', 1)[1] for l in err.splitlines() if l.startswith('recol: running ')]
    return dict(code=code, err=err, videos=videos, chained=chained[-1] if chained else '', programs=programs,
                shots=shots, wav=os.path.join(out, 'out.wav'))


def pixel(shots, name, hd=True):
    """The colour at the middle of a screenshot (the HD one: NAME.hd.bmp), 0xRRGGBB, or None."""
    path = os.path.join(shots, name + ('.hd.bmp' if hd else '.bmp'))
    if not os.path.exists(path):
        return None
    from PIL import Image
    im = Image.open(path).convert('RGB')
    r, g, b = im.getpixel((im.width // 2, im.height // 2))
    return r << 16 | g << 8 | b


def lit(shots, name):
    """The share of the 8-bit screenshot's pixels that are not black."""
    path = os.path.join(shots, name + '.bmp')
    if not os.path.exists(path):
        return 0
    from PIL import Image
    data = Image.open(path).convert('RGB').tobytes()
    count = len(data) // 3
    return sum(1 for i in range(count) if data[3 * i:3 * i + 3] != b'\0\0\0') / float(count)


def off_colour(shots, name, wanted, box, tolerance=24):
    """How many pixels of the window's screenshot NAME.bmp in box (x0, y0, x1, y1) are not near
    the colour (None: no screenshot)."""
    path = os.path.join(shots, name + '.bmp')
    if not os.path.exists(path):
        return None
    from PIL import Image
    im = Image.open(path).convert('RGB').crop(box)
    return sum(1 for c in im.getdata() if not near(c[0] << 16 | c[1] << 8 | c[2], wanted, tolerance))


def near(colour, wanted, tolerance=24):
    return colour is not None and all(abs((colour >> s & 255) - (wanted >> s & 255)) <= tolerance for s in (16, 8, 0))


def loud(wav, start, end):
    """The root mean square of the recording (22,050 Hz mono, 16 bits) from start to end seconds."""
    if not os.path.exists(wav) or os.path.getsize(wav) <= 44:
        return 0
    samples = array.array('h', open(wav, 'rb').read()[44:])
    window = samples[int(start * 22050):int(end * 22050)]
    return (sum(v * v for v in window) / len(window)) ** 0.5 if window else 0


def field(line, word):
    """The number before `word` in the video's trace line ("48 frames decoded")."""
    parts = line.replace(',', ' ').split()
    for i in range(1, len(parts)):
        if parts[i] == word and parts[i - 1].isdigit():
            return int(parts[i - 1])
    return -1


def pack_with(work, name, files):
    """A pack folder: assets/'s entries linked, with video/ holding the files {name: path}."""
    pack = os.path.join(work, name)
    os.makedirs(os.path.join(pack, 'video'))
    for entry in os.listdir(os.path.join(REPO, 'assets')):
        os.symlink(os.path.join(REPO, 'assets', entry), os.path.join(pack, entry))
    for file, source in files.items():
        shutil.copy(source, os.path.join(pack, 'video', file))
    return pack


def custom_with(work, name, files):
    custom = os.path.join(work, name)
    os.makedirs(os.path.join(custom, 'video'))
    for file, source in files.items():
        shutil.copy(source, os.path.join(custom, 'video', file))
    return custom


def ffmpeg_clip(path):
    if not shutil.which('ffmpeg'):
        return False
    cmd = ['ffmpeg', '-y', '-loglevel', 'error', '-f', 'lavfi', '-i', 'testsrc=size=320x200:rate=24:duration=2',
           '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=44100:duration=2', '-c:v', 'mpeg1video', '-q:v', '3',
           '-c:a', 'mp2', '-b:a', '96k', '-f', 'mpeg', path]
    return subprocess.run(cmd).returncode == 0 and os.path.exists(path)


def main():
    args = sys.argv[1:]
    game_dir = os.path.abspath(args[0]) if args else None
    binary = os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-standalone'))
    if not os.path.exists(binary):
        sys.exit('%s is missing: make standalone first' % binary)
    os.makedirs(os.path.join(REPO, 'build', 'tmp'), exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='recol-video-', dir=os.environ.get('TMPDIR') or
                                     os.path.join(REPO, 'build', 'tmp')) as work:
        clips = os.path.join(work, 'clips')
        os.makedirs(clips)
        clip = lambda name, *a, **k: (mpeg1_clip.make(os.path.join(clips, name), *a, **k),  # noqa: E731
                                      os.path.join(clips, name))[1]
        small = clip('small.mpg', 320, 200, 24, 2.0, (RED, BLUE), 'tone')
        large = clip('large.mpg', 640, 400, 24, 2.0, (GREEN, MAGENTA), 'tone')
        long_ = clip('long.mpg', 320, 200, 24, 10.0, (GREY,), 'silent')
        ending = clip('ending.mpg', 320, 200, 24, 1.5, (BLUE,), 'silent')
        game = os.path.join(work, 'game')
        os.makedirs(game)

        print('absent: no video')
        r = run(binary, game, work, 'absent', dict(RECOL_STOP_AT_GAME='1'), 'wait 30\nquit\n')
        check('absent', not r['videos'], 'no video played (%s)' % (r['videos'] or 'none'))
        check('absent', 'the opening: exit value' in r['err'], 'the opening as before (its own message: %s)' %
              ([l for l in r['err'].splitlines() if 'the opening' in l] or 'none'))
        check('absent', r['chained'] == 'viceroy', 'chained to "%s"' % r['chained'])
        r = run(binary, game, work, 'absent-menu', {}, 'wait 15\nshot menu\nquit\n')
        share = lit(r['shots'], 'menu')
        check('absent', share > 0.3, 'the game\'s menu shown after it (%.0f%% of the screen lit)' % (share * 100))

        pack = pack_with(work, 'pack', {'OPENING.MPG': small, 'OPENING-L.MPG': large})
        shots_script = 'wait 0.6\nshot first\nwait 1.0\nshot second\nwait 30\nquit\n'
        for case, hd, size, colours in (('opening', None, '640x400', (GREEN, MAGENTA)),
                                        ('opening1x', '0', '320x200', (RED, BLUE))):
            print('%s: the pack\'s video, RECOL_HD=%s' % (case, hd or '(default)'))
            extra = dict(RECOL_ASSETS=pack, RECOL_STOP_AT_GAME='1')
            if hd is not None:
                extra['RECOL_HD'] = hd
            r = run(binary, game, work, case, extra, shots_script)
            line = r['videos'][0] if r['videos'] else ''
            check(case, len(r['videos']) == 1, 'one video played: %s' % (line or 'none'))
            check(case, size in line and ('-L.MPG' in line) == (size == '640x400'), 'the %s one' % size)
            check(case, field(line, 'frames') == 48, 'every frame decoded (%d of 48)' % field(line, 'frames'))
            check(case, field(line, 'shown') >= 2, 'frames shown (%d)' % field(line, 'shown'))
            check(case, 'ended' in line and 'its sound' in line, 'to its end, with its sound')
            first, second = pixel(r['shots'], 'first'), pixel(r['shots'], 'second')
            check(case, near(first, colours[0]) and near(second, colours[1]),
                  'the HD frames shown: %s then %s (wanted %06x, %06x)' %
                  (first is not None and '%06x' % first, second is not None and '%06x' % second, *colours))
            level = loud(r['wav'], 0.3, 1.7)
            check(case, level > 1000, 'its sound in the output (RMS %d)' % level)
            check(case, r['chained'] == 'viceroy -o', 'chained to "%s"' % r['chained'])

        pack = pack_with(work, 'pack-long', {'OPENING.MPG': long_})
        for case, action in (('skip', 'key Escape'), ('skip-click', 'click 160 100')):
            print('%s: a ten-second video stopped after a second (%s)' % (case, action))
            r = run(binary, game, work, case, dict(RECOL_ASSETS=pack, RECOL_HD='0'),
                    'wait 1\n%s\nwait 5\nshot menu\nquit\n' % action)
            line = r['videos'][0] if r['videos'] else ''
            check(case, 'stopped by a key' in line and 'silent' in line, 'stopped: %s' % (line or 'none'))
            check(case, 0 < field(line, 'frames') < 72, 'stopped early (%d frames of 240)' % field(line, 'frames'))
            check(case, 'viceroy -o' in r['programs'], 'on to the game (%s)' % ', '.join(r['programs']))
            share = lit(r['shots'], 'menu')
            check(case, share > 0.3, 'the coast and the logo under the menu (%.0f%% of the screen lit)' % (share * 100))
            check(case, r['code'] == 0, 'exit code %d' % r['code'])

        # the game's pointer drawn (as a program that ended with it shown leaves it: pointer_cover)
        # and the system's mouse beside the picture: the frame shown as it is, never the pixels
        # under the game's pointer put over it
        for case, hd in (('pointer', None), ('pointer1x', '0')):
            print('%s: the mouse beside the picture while the video plays, RECOL_HD=%s' % (case, hd or '(default)'))
            extra = dict(RECOL_ASSETS=pack, RECOL_WINDOW='1280x600', RECOL_WINDOW_SHOTS='1', RECOL_SIDES='black')
            if hd is not None:
                extra['RECOL_HD'] = hd
            r = run(binary, game, work, case, extra, 'wait 0.5\npointer_cover 150 90\nwait 0.5\nshot inside\n'
                    'window_mouse 20 300\nwait 0.5\nshot beside\nwait 0.5\nshot beside2\nwindow_mouse 640 300\n'
                    'wait 0.5\nshot back\nkey Escape\nwait 3\nquit\n')
            line = r['videos'][0] if r['videos'] else ''
            check(case, 'stopped by a key' in line, 'played, stopped: %s' % (line or 'none'))
            for name in ('inside', 'beside', 'beside2', 'back'):
                share = off_colour(r['shots'], name, GREY, (240, 60, 1040, 600))
                check(case, share == 0, '%s: the picture all the video\'s grey under its bar (%s pixels not)' %
                      (name, 'no screenshot:' if share is None else share))

        print('ending: the custom folder\'s video/CLOSING.MPG, "closing -gok"')
        custom = custom_with(work, 'custom', {'CLOSING.MPG': ending})
        r = run(binary, game, work, 'ending', dict(RECOL_CUSTOM=custom, RECOL_FIRST_PROGRAM='closing -gok',
                                                   RECOL_STOP_AT_GAME='1'), 'wait 30\nquit\n')
        line = r['videos'][0] if r['videos'] else ''
        check('ending', 'CLOSING.MPG' in line and 'silent' in line and 'ended' in line, 'played: %s' % (line or 'none'))
        check('ending', field(line, 'frames') == 36, 'every frame decoded (%d of 36)' % field(line, 'frames'))
        check('ending', r['chained'] == 'viceroy -ow', 'chained to "%s"' % r['chained'])

        made = os.path.join(clips, 'ffmpeg.mpg')
        if ffmpeg_clip(made):
            print('ffmpeg: a clip of ffmpeg\'s encoders')
            r = run(binary, game, work, 'ffmpeg', dict(RECOL_CUSTOM=custom_with(work, 'custom-ff', {'OPENING.MPG': made}),
                                                       RECOL_STOP_AT_GAME='1', RECOL_HD='0'), 'wait 30\nquit\n')
            line = r['videos'][0] if r['videos'] else ''
            check('ffmpeg', field(line, 'frames') >= 46 and 'its sound' in line and 'ended' in line,
                  'played: %s' % (line or 'none'))
        else:
            print('ffmpeg: not installed (skipped)')

        if game_dir:
            install = os.path.join(work, 'install')
            os.makedirs(install)
            for name in os.listdir(game_dir):
                if not name.upper().endswith('.SAV'):
                    os.symlink(os.path.join(game_dir, name), os.path.join(install, name))
            print('install: the player\'s Colonization with the pack\'s video, then the custom folder\'s')
            pack = pack_with(work, 'pack-install', {'OPENING.MPG': small})
            r = run(binary, install, work, 'install-pack', dict(RECOL_ASSETS=pack, RECOL_STOP_AT_GAME='1'),
                    'wait 1\nkey Escape\nwait 1\nkey Escape\nwait 60\nquit\n', timeout=900)
            check('install', not r['videos'], 'the pack\'s video not played: the classic animation (%s)' %
                  (r['videos'] or 'none'))
            check('install', r['chained'] == 'viceroy -o', 'chained to "%s"' % r['chained'])
            custom = custom_with(work, 'custom-install', {'OPENING.MPG': small})
            r = run(binary, install, work, 'install-custom', dict(RECOL_CUSTOM=custom, RECOL_STOP_AT_GAME='1'),
                    'wait 30\nquit\n')
            check('install', len(r['videos']) == 1, 'the custom folder\'s video played (%s)' % (r['videos'] or 'none'))
            test_build = os.path.join(REPO, 'build', 'recol-independent')
            if os.path.exists(test_build):
                r = run(test_build, install, work, 'test-build', dict(RECOL_CUSTOM=custom, RECOL_STOP_AT_GAME='1'),
                        'wait 1\nkey Escape\nwait 1\nkey Escape\nwait 60\nquit\n', timeout=900)
                check('test build', not r['videos'] and r['chained'] == 'viceroy -o',
                      'build/recol-independent plays no video (%s), chained to "%s"' % (r['videos'] or 'none',
                                                                                       r['chained']))
            else:
                print('test build: build/recol-independent missing (skipped)')

    print('OK' if not failures else 'FAILED: %s' % '; '.join(failures))
    sys.exit(0 if not failures else 1)


if __name__ == '__main__':
    main()
