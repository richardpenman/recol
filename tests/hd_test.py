"""The HD renderer (docs/HD.md, docs/RENDERER.md) against the 8-bit one:
hd_test.py GAME_DIR [--art DIR] [--keep DIR]

Plays a scripted game (the opening menus, a new game, the voyage, the map zoomed out and in with
Shift+X and Shift+Z, out as far as the sea drawn beyond the map's edges, and scrolled in view mode,
Jamestown founded and its colony screen, five turns with the reports, Europe: as far as the
script's keys land, which differs between the wide screen and the 320 x 200 one) in
build/recol-independent (RECOL_BINARY names another):

  1. RECOL_HD=0: the 8-bit renderer alone: the 8-bit screenshots (the reference);
  2. RECOL_HD=4 without HD art: the tee (render_tee.c: the 8-bit and the HD renderer side by
     side): the same 8-bit screenshots, and the tee's check of every presented frame
     (RECOL_HD_CHECK): the HD renderer's colour numbers the 8-bit frame's, its HD frame sampled
     at the middle of each 4 x 4 block the 8-bit frame's colours, the calls' results the same;
  3. RECOL_HD=4 with the HD art of --art (default: build/hd-demo, made by tools/make_hd_demo.py if
     missing): the same 8-bit screenshots, the tee's check of the colour numbers, the HD
     screenshots kept (with --keep, as PNG).

Each run is in the resizable screen's map mode (RECOL_SCREEN=480x270: the map fills a wide screen;
the other screens 320x200 with their sides), plus run 2 again with RECOL_RESIZABLE=0 (the 320x200
screen of the verification). Then normal play (standalone()): the standalone build, which has the
HD renderer alone, against the same build with the 8-bit renderer compiled in, and its pointer
(the system's, normal play) against the game's drawn one (pointer_follows). Then the pointer in a
side bar (sidebar()): the opening menu with the pack's files and the art in a wider window, the
system's mouse moved beside the picture: the system's pointer the same there as over the picture;
with RECOL_POINTER=drawn the HD frame must go on being shown, without the game's pointer. Fails on
any differing screenshot, any check failed, or a failed side bar check."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from scripted_game import REPO, keys, script_lines  # noqa: E402


def script():
    lines = script_lines(5)
    out = []
    names = iter(['title', 'difficulty', 'nation', 'name', 'nation2', 'advantage'])
    waits = 0
    for line in lines:
        out.append(line)
        if line.startswith('wait') and waits < 6:
            out.append('shot %s\n' % next(names))
            waits += 1
    # on the map, the captain's advice read: zoomed out and in (Shift+X, Shift+Z: the resizable
    # screen's finer steps), back to full size, the view moved about in view mode (V, then M)
    at = out.index('shot start\n') + 2
    out[at:at] = (keys('Shift_L+x', wait=1.5) + ['shot zoom_out1\n'] + keys('Shift_L+x', wait=1.5) +
                  ['shot zoom_out2\n'] +
                  # further out (4-pixel tiles): the map narrower than the view, the sea drawn beyond
                  # its edges (terrain.c's draw_beyond_map), then back
                  keys('Shift_L+x', 'Shift_L+x', 'Shift_L+x', 'Shift_L+x', wait=1.5) + ['shot zoom_out_far\n'] +
                  keys('Shift_L+z', 'Shift_L+z', 'Shift_L+z', 'Shift_L+z', wait=1.5) +
                  keys('Shift_L+z', 'Shift_L+z', 'Shift_L+z', wait=1.5) + ['shot zoom_in\n'] +
                  keys('v', wait=1) + keys('Left', 'Left', 'Left', 'Left', 'Left', 'Left', 'Up', 'Up', wait=0.5) +
                  ['shot scrolled\n'] + keys('m', wait=1))
    # the system's pointer logged before every shot (pointer_follows)
    return [('pointer %s' % line[5:]) + line if line.startswith('shot ') else line for line in out]


def run(binary, game, work, name, extra):
    folder = os.path.join(work, name)
    os.makedirs(folder)
    copy = os.path.join(folder, 'game')
    shutil.copytree(game, copy)
    shots = os.path.join(folder, 'shots')
    os.makedirs(shots)
    env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1',
               RECOL_SCRIPT=os.path.join(work, 'script.txt'), RECOL_SHOTS=shots, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='480x270', RECOL_HD_REPORT='1')
    env.update(extra)
    for k in ('RECOL_VERIFY', 'RECOL_HD_ART'):
        if k not in extra:
            env.pop(k, None)
    for k in [k for k, v in env.items() if v is None]:
        del env[k]
    try:
        result = subprocess.run([binary, copy], env=env, stderr=subprocess.PIPE, text=True, errors='replace',
                                timeout=1500)
        code, stderr = result.returncode, result.stderr
    except subprocess.TimeoutExpired as expired:
        code, stderr = -9, expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else ''
    report = {}
    for line in stderr.splitlines():
        m = re.match(r'hd report: \d+x, (\d+) frames', line)
        if m:
            report.update(frames=int(m[1]))
        m = re.match(r'render check: (\d+) frames checked, (\d+) with colour numbers differing from the 8-bit '
                     r"renderer's \((\d+) pixels\), (\d+) whose HD frame downscaled differs \((\d+) pixels\), "
                     r'(\d+) results differing', line)
        if m:
            report.update(checked=int(m[1]), number_frames=int(m[2]), number_pixels=int(m[3]),
                          colour_frames=int(m[4]), colour_pixels=int(m[5]), results=int(m[6]))
    print('%s: exit code %d, %s' % (name, code, report or 'no HD report'))
    if code not in (0, 108):
        print('\n'.join(stderr.splitlines()[-20:]))
    return code, shots, report, stderr


SIDEBAR_SCRIPT = """wait 6
move 200 120
wait 1.5
pointer sb_in
shot sb_in
window_mouse 20 300
wait 1.5
pointer sb_out
shot sb_out
wait 1.5
shot sb_out2
window_mouse 640 300
wait 1.5
pointer sb_back
shot sb_back
move 40 40
wait 1.5
shot sb_far
quit
"""


def sidebar(work, art, keep=None):
    """The opening menu (a 320 x 200 screen) in a 1280 x 600 window, in build/recol-standalone
    with an empty game folder (the pack's files: $RECOL_STANDALONE names another) and the HD art of
    `art` (its own HD picture), the game's pointer at 200,120: the system's mouse moved into a side
    bar (window_mouse), back, then the game's pointer moved away.

    Normal play (the system's pointer shows the game's): the system's pointer in use and shown, the
    same (its size the picture's scale: 40 x 48) over the picture and in the side bar, and the
    window the same wherever the mouse is (no pointer drawn in it); the HD art shown.

    RECOL_POINTER=drawn (the game's pointer drawn): with RECOL_HD=4 the window shown with the mouse
    in the side bar must be the HD frame without the pointer: the same as with the mouse back,
    except where the pointer is (not the 8-bit picture enlarged, which differs from it everywhere
    the art is), and the same as with the pointer moved away, where the pointer was; with the
    mouse back the pointer is there again."""
    import numpy as np
    from PIL import Image
    binary = os.environ.get('RECOL_STANDALONE', os.path.join(REPO, 'build', 'recol-standalone'))
    game = os.path.join(work, 'empty')
    os.makedirs(game, exist_ok=True)
    script_path = os.path.join(work, 'sidebar.txt')
    open(script_path, 'w').write(SIDEBAR_SCRIPT)
    shots, logs = {}, {}
    for pointer in ('system', 'drawn'):
        for hd in ('0', '4'):
            extra = {'RECOL_HD': hd, 'RECOL_CLASSIC': '0', 'RECOL_HD_ART': os.path.abspath(art),
                     'RECOL_SCRIPT': script_path, 'RECOL_WINDOW': '1280x600', 'RECOL_WINDOW_SHOTS': '1',
                     'RECOL_SCREEN': None, 'RECOL_SCRIPT_QUIT': '1',
                     'RECOL_POINTER': 'drawn' if pointer == 'drawn' else None}
            key = pointer + hd
            code, folder, _, stderr = run(binary, game, work, 'sidebar-%s-hd%s' % (pointer, hd), extra)
            shots[key] = {}
            logs[key] = {m[1]: m[2] for m in re.finditer(r'pointer (\S+): (.*)', stderr)}
            for name in ('sb_in', 'sb_out', 'sb_out2', 'sb_back', 'sb_far'):
                path = os.path.join(folder, name + '.bmp')
                if not os.path.exists(path):
                    print('sidebar: %s, RECOL_HD=%s: no %s' % (pointer, hd, name))
                    return False
                shots[key][name] = np.asarray(Image.open(path).convert('RGB')).astype(int)
            if keep:
                os.makedirs(keep, exist_ok=True)
                for name in shots[key]:
                    Image.open(os.path.join(folder, name + '.bmp')).save(
                        os.path.join(keep, '%s-%s-hd%s.png' % (name, pointer, hd)))

    def box(a, b):
        ys, xs = np.nonzero((a != b).any(axis=2))
        return (int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())) if len(xs) else None

    def outside(a, b, bounds, margin=4):
        """pixels differing between a and b outside bounds (grown by margin)"""
        d = (a != b).any(axis=2)
        if bounds:
            x0, y0, x1, y1 = bounds
            d[max(0, y0 - margin):y1 + margin + 1, max(0, x0 - margin):x1 + margin + 1] = False
        return int(d.sum())

    checks = []
    for hd in ('0', '4'):
        s, log = shots['system' + hd], logs['system' + hd]

        def shown(name):
            """the pointer's log at `name` without its image's hash: in use, shown, its size, hot spot and
            pixels' hash"""
            return re.sub(r' image \S+', '', log.get(name, 'not logged'))
        state = shown('sb_in')
        checks += [
            ('RECOL_HD=%s, the system\'s pointer in use and shown over the picture at its scale (%s)' % (hd, state),
             re.match(r'active 1 visible 1 size 40x48 ', state) is not None),
            ('RECOL_HD=%s, the same in the side bar (%s) and back (%s)' % (hd, shown('sb_out'), shown('sb_back')),
             shown('sb_out') == state and shown('sb_back') == state),
            ('RECOL_HD=%s, the window the same with the mouse over the picture, beside it and back (%d, %d pixels '
             'differ)' % (hd, int((s['sb_in'] != s['sb_out']).any(axis=2).sum()),
                          int((s['sb_in'] != s['sb_back']).any(axis=2).sum())),
             (s['sb_in'] == s['sb_out']).all() and (s['sb_out'] == s['sb_out2']).all() and
             (s['sb_in'] == s['sb_back']).all()),
        ]
    art_vs_8bit = int((shots['system0']['sb_in'] != shots['system4']['sb_in']).any(axis=2).sum())
    checks.append(('the HD art shown (the HD window differs from the 8-bit one: %d pixels)' % art_vs_8bit,
                   art_vs_8bit > 10000))

    s = shots['drawn4']
    pointer = box(s['sb_in'], s['sb_out'])     # the game's pointer, taken out
    art_vs_8bit = int((shots['drawn0']['sb_out'] != s['sb_out']).any(axis=2).sum())
    checks += [
        ('drawn: the game\'s pointer taken out with the mouse in the side bar', pointer is not None),
        ('drawn: the HD art shown (the HD window differs from the 8-bit one: %d pixels)' % art_vs_8bit,
         art_vs_8bit > 10000),
        ('drawn: in the side bar, the HD frame: the same as with the mouse in, but for the pointer (%d other '
         'pixels)' % outside(s['sb_in'], s['sb_out'], pointer), outside(s['sb_in'], s['sb_out'], pointer) == 0),
        ('drawn: still so a moment later (%d pixels differ)' % int((s['sb_out'] != s['sb_out2']).any(axis=2).sum()),
         (s['sb_out'] == s['sb_out2']).all()),
        ('drawn: the mouse back: the pointer shown again (%d pixels differ from before)'
         % int((s['sb_in'] != s['sb_back']).any(axis=2).sum()), (s['sb_in'] == s['sb_back']).all()),
        ('drawn: the system\'s pointer not in use (%s)' % logs['drawn4'].get('sb_in', 'not logged'),
         logs['drawn4'].get('sb_in', '').startswith('active 0 ')),
    ]
    if pointer:
        # where the pointer was, the side bar's frame is the HD frame without it (the pointer moved
        # away to 40,40, far from 200,120)
        x0, y0, x1, y1 = pointer
        region = (s['sb_out'][y0:y1 + 1, x0:x1 + 1] != s['sb_far'][y0:y1 + 1, x0:x1 + 1]).any(axis=2).sum()
        checks.append(('drawn: under the pointer, the HD pixels of the screen without it (%d pixels differ)'
                       % region, region == 0))
    ok = True
    for what, good in checks:
        print('sidebar: %s %s' % ('ok  ' if good else 'FAIL', what))
        ok = ok and bool(good)
    return ok


def checked(name, report, art):
    """The tee's check of the HD renderer against the 8-bit one (render_tee.c): every frame's colour
    numbers the 8-bit frame's, and without art its HD frame downscaled the 8-bit frame's colours; what
    the calls return the same."""
    good = bool(report.get('checked')) and report.get('number_frames', 1) == 0 and report.get('results', 1) == 0
    if not art:
        good = good and report.get('colour_frames', 1) == 0
    print('%s: the tee\'s check %s' % (name, 'passed' if good else 'FAILED'))
    return good


def compare(reference, other, name):
    names = sorted(f for f in os.listdir(reference) if f.endswith('.bmp') and not f.endswith('.hd.bmp') and
                   not f.endswith('.pointer.bmp'))
    differ = [f for f in names if not os.path.exists(os.path.join(other, f)) or
              open(os.path.join(reference, f), 'rb').read() != open(os.path.join(other, f), 'rb').read()]
    print('%s: %d of %d 8-bit screenshots differ from the reference%s' % (name, len(differ), len(names),
          (': ' + ', '.join(differ)) if differ else ''))
    return differ, names


def same_files(reference, other, name, suffix):
    """The files NAME + suffix of two runs' screenshots byte for byte: the names differing."""
    names = sorted(f for f in os.listdir(reference) if f.endswith(suffix) and not f.endswith('.pointer.bmp') and
                   (suffix == '.hd.bmp' or not f.endswith('.hd.bmp')))
    differ = [f for f in names if not os.path.exists(os.path.join(other, f)) or
              open(os.path.join(reference, f), 'rb').read() != open(os.path.join(other, f), 'rb').read()]
    print('%s: %d of %d %s screenshots differ%s' % (name, len(differ), len(names), suffix,
          (': ' + ', '.join(differ)) if differ else ''))
    return not differ and bool(names)


def standalone(game, work, art):
    """Normal play (docs/RENDERER.md, section 4): the standalone build draws with the HD renderer
    alone. Its pictures against those of the same build with the 8-bit renderer compiled in
    (build/recol-standalone-8bit, made if missing): the 8-bit renderer's screenshots
    (RECOL_RENDERER=vga) the reference; the HD renderer alone at the game's resolution (RECOL_HD=0)
    and at 4x with the art, in the map mode's wide screen and in the 320 x 200 one, must give the
    same 8-bit screenshots (its colour numbers); its HD screenshots at 4x the same as the tee's
    (RECOL_RENDERER=tee: the HD renderer beside the 8-bit one, checked frame by frame)."""
    hd_only = os.environ.get('RECOL_STANDALONE', os.path.join(REPO, 'build', 'recol-standalone'))
    eight = os.path.join(REPO, 'build', 'recol-standalone-8bit')
    subprocess.run(['make', '-s', 'build/recol-standalone-8bit'], cwd=REPO, check=True)
    art = {'RECOL_HD_ART': os.path.abspath(art), 'RECOL_HD_SHOTS': '1'}
    ok = True
    for mode, extra in (('wide', {}), ('320', {'RECOL_RESIZABLE': '0'})):
        _, reference, _, _ = run(eight, game, work, 'sa8-vga-' + mode, dict(extra, RECOL_RENDERER='vga', RECOL_HD='0'))
        _, hd1, _, hd1_stderr = run(hd_only, game, work, 'sa-hd0-' + mode, dict(extra, RECOL_HD='0'))
        ok = same_files(reference, hd1, 'standalone, HD alone at 1x, ' + mode, '.bmp') and ok
        _, drawn, _, _ = run(hd_only, game, work, 'sa-hd0-drawn-' + mode, dict(extra, RECOL_HD='0', RECOL_POINTER='drawn'))
        ok = pointer_follows(hd1, drawn, hd1_stderr, 'standalone, ' + mode) and ok
        _, tee, report, _ = run(eight, game, work, 'sa8-tee-' + mode,
                                dict(extra, RECOL_RENDERER='tee', RECOL_HD='4', RECOL_HD_CHECK='1', **art))
        ok = same_files(reference, tee, 'standalone, the tee, ' + mode, '.bmp') and ok
        ok = checked('standalone, the tee, ' + mode, report, art=True) and ok
        _, hd4, _, _ = run(hd_only, game, work, 'sa-hd4-' + mode, dict(extra, RECOL_HD='4', **art))
        ok = same_files(reference, hd4, 'standalone, HD alone at 4x, ' + mode, '.bmp') and ok
        ok = same_files(tee, hd4, 'standalone, HD alone at 4x against the tee, ' + mode, '.hd.bmp') and ok
    return ok


def shots_of(folder):
    return sorted(f[:-4] for f in os.listdir(folder) if f.endswith('.bmp') and f.count('.') == 1)


def pointer_follows(system, drawn, stderr, name):
    """Normal play's pointer, the system's (src/game/system_pointer.c), against the game's drawn one
    (RECOL_POINTER=drawn) in the same scripted game at the game's resolution: at every screenshot
    the system's pointer is shown exactly when the drawn run has the pointer in its picture (the
    pictures otherwise the same: the system's run has none in it), and then its image (logged with
    the script's `pointer`) is the drawn pointer's pixels, at the mouse less the hot spot."""
    import numpy as np
    from PIL import Image
    logs = {}
    for m in re.finditer(r'pointer (\S+): active (\d+) visible (\d+) size (\d+)x(\d+) hot (\d+),(\d+) game hot '
                         r'(\d+),(\d+) n (\d+)', stderr):
        logs[m[1]] = dict(active=int(m[2]), visible=int(m[3]), hot=(int(m[8]), int(m[9])), n=int(m[10]))
    mouse, at = {}, (160, 100)
    for line in ''.join(script()).splitlines():
        words = line.split()
        if words and words[0] in ('move', 'click', 'press', 'release'):
            at = (int(words[1]), int(words[2]))
        elif words and words[0] == 'shot':
            mouse[words[1]] = at
    shown = hidden = 0
    bad = []
    for shot in shots_of(system):
        log = logs.get(shot)
        if not os.path.exists(os.path.join(drawn, shot + '.bmp')) or not log:
            bad.append('%s (%s)' % (shot, 'not logged' if not log else 'not in the drawn run'))
            continue
        a = np.asarray(Image.open(os.path.join(system, shot + '.bmp')).convert('RGB')).astype(int)
        b = np.asarray(Image.open(os.path.join(drawn, shot + '.bmp')).convert('RGB')).astype(int)
        if a.shape != b.shape:
            bad.append('%s (sizes)' % shot)
            continue
        differ = (a != b).any(axis=2)
        if not log['visible']:
            hidden += 1
            if differ.any():
                bad.append('%s (hidden, but drawn in the other run: %d pixels)' % (shot, differ.sum()))
            continue
        shown += 1
        if not log['active'] or log['n'] != 1:
            bad.append('%s (not in use: %s)' % (shot, log))
            continue
        image = np.asarray(Image.open(os.path.join(system, shot + '.pointer.bmp')).convert('RGBA')).astype(int)
        left, top = mouse[shot][0] - log['hot'][0], mouse[shot][1] - log['hot'][1]
        mask = np.zeros(differ.shape, bool)
        wrong = 0
        for y in range(16):
            for x in range(16):
                px, py = left + x, top + y
                if image[y, x, 3] == 0 or not (0 <= px < a.shape[1] and 0 <= py < a.shape[0]):
                    continue
                mask[py, px] = True
                wrong += int((b[py, px] != image[y, x, :3]).any())
        stray = int((differ & ~mask).sum())
        if wrong or stray or not differ.any():
            bad.append('%s (shown: %d pixels of the image not drawn so, %d drawn elsewhere, %d drawn)'
                       % (shot, wrong, stray, differ.sum()))
    good = not bad and shown > 0
    print('%s: the system\'s pointer against the drawn one: %d screenshots with it shown, %d hidden, %s'
          % (name, shown, hidden, 'all as drawn' if good else 'FAILED: ' + ', '.join(bad or ['none shown'])))
    return good


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('game')
    parser.add_argument('--art', default=os.path.join(REPO, 'build', 'hd-demo'))
    parser.add_argument('--keep')
    args = parser.parse_args()
    if not os.path.isdir(args.art):
        subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'make_hd_demo.py'), args.art], check=True)
    binary = os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent'))
    failed = False
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
        open(os.path.join(work, 'script.txt'), 'w').writelines(script())
        _, reference, _, _ = run(binary, args.game, work, 'hd0', {'RECOL_HD': '0'})
        code, plain, report, stderr = run(binary, args.game, work, 'hd4', {'RECOL_HD': '4', 'RECOL_HD_CHECK': '1',
                                                                             'RECOL_HD_DEBUG': '1'})
        differ, names = compare(reference, plain, 'hd4')
        if differ or not checked('hd4', report, art=False):
            failed = True
            print('\n'.join(l for l in stderr.splitlines() if l.startswith('render check:'))[:4000])
        _, reference_320, _, _ = run(binary, args.game, work, 'hd0-320', {'RECOL_HD': '0', 'RECOL_RESIZABLE': '0'})
        code, plain_320, report_320, stderr = run(binary, args.game, work, 'hd4-320',
                                                  {'RECOL_HD': '4', 'RECOL_HD_CHECK': '1', 'RECOL_RESIZABLE': '0'})
        differ_320, _ = compare(reference_320, plain_320, 'hd4-320')
        if differ_320 or not checked('hd4-320', report_320, art=False):
            failed = True
        code, art_shots, report_art, stderr = run(binary, args.game, work, 'hd4-art',
                                                  {'RECOL_HD': '4', 'RECOL_HD_ART': os.path.abspath(args.art),
                                                   'RECOL_HD_SHOTS': '1', 'RECOL_HD_CHECK': '1'})
        differ_art, _ = compare(reference, art_shots, 'hd4-art')
        if differ_art or not checked('hd4-art', report_art, art=True):
            failed = True
        if not standalone(args.game, work, args.art):
            failed = True
        if not sidebar(work, args.art, os.path.join(args.keep, 'sidebar') if args.keep else None):
            failed = True
        if args.keep:
            from PIL import Image
            os.makedirs(args.keep, exist_ok=True)
            for folder, suffix in ((art_shots, ''), (plain, '-noart')):
                for f in sorted(os.listdir(folder)):
                    if f.endswith('.bmp'):
                        Image.open(os.path.join(folder, f)).save(
                            os.path.join(args.keep, f[:-4].replace('.hd', '-hd') + suffix + '.png'))
    print('hd test: %s' % ('FAILED' if failed else 'passed'))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
