"""The HD layer (docs/HD.md) against the 8-bit picture: hd_test.py GAME_DIR [--art DIR] [--keep DIR]

Plays a scripted game (the opening menus, a new game, the voyage, the map zoomed out and in with
Shift+X and Shift+Z, out as far as the sea drawn beyond the map's edges, and scrolled in view mode,
Jamestown founded and its colony screen, five turns with the reports, Europe: as far as the
script's keys land, which differs between the wide screen and the 320 x 200 one) in
build/recol-independent (RECOL_BINARY names another):

  1. RECOL_HD=0: the 8-bit screenshots (the reference);
  2. RECOL_HD=4 without HD art: the same 8-bit screenshots (the HD layer changes nothing the game
     sees), every presented HD frame checked in the game (RECOL_HD_CHECK: sampled at the middle of
     each 4 x 4 block it must equal the 8-bit frame exactly), and the fallbacks counted (pixels the
     HD layer found written by code it does not know);
  3. RECOL_HD=4 with the HD art of --art (default: build/hd-demo, made by tools/make_hd_demo.py if
     missing): the same 8-bit screenshots, the fallbacks counted, the HD screenshots kept (with
     --keep, as PNG).

Each run is in the resizable screen's map mode (RECOL_SCREEN=480x270: the map fills a wide screen;
the other screens 320x200 with their sides), plus run 2 again with RECOL_RESIZABLE=0 (the 320x200
screen of the verification). Then the pointer in a side bar (sidebar()): the opening menu with the
pack's files and the art in a wider window, the system's mouse moved beside the picture: the HD
frame must go on being shown, without the game's pointer. Fails on any differing screenshot, any
frame failing the check, a fallback in run 2, or a failed side bar check."""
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
    return out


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
        m = re.match(r'hd report: \d+x, (\d+) frames, (\d+) with fallbacks, (\d+) pixels fell back at presenting, '
                     r'(\d+) in copies', line)
        if m:
            report.update(frames=int(m[1]), fallback_frames=int(m[2]), fallbacks=int(m[3]), copy_fallbacks=int(m[4]))
        m = re.match(r'hd check: (\d+) frames checked, (\d+) differ from the 8-bit frame \((\d+) pixels\)', line)
        if m:
            report.update(checked=int(m[1]), bad_frames=int(m[2]), bad_pixels=int(m[3]))
    print('%s: exit code %d, %s' % (name, code, report or 'no HD report'))
    if code not in (0, 108):
        print('\n'.join(stderr.splitlines()[-20:]))
    return code, shots, report, stderr


SIDEBAR_SCRIPT = """wait 6
move 200 120
wait 1.5
shot sb_in
window_mouse 20 300
wait 1.5
shot sb_out
wait 1.5
shot sb_out2
window_mouse 640 300
wait 1.5
shot sb_back
move 40 40
wait 1.5
shot sb_far
quit
"""


def sidebar(work, art, keep=None):
    """The opening menu (a 320 x 200 screen) in a 1280 x 600 window, in build/recol-standalone
    with an empty game folder (the pack's files: $RECOL_STANDALONE names another) and the HD art of `art` (its own HD picture), the game's pointer at 200,120:
    the system's mouse moved into a side bar (window_mouse), back, then the game's pointer moved
    away. With RECOL_HD=4 the window shown with the mouse in the side bar must be the HD frame
    without the pointer: the same as with the mouse back, except where the pointer is (not the
    8-bit picture enlarged, which differs from it everywhere the art is), and the same as with the
    pointer moved away, where the pointer was; with the mouse back the pointer is there again."""
    import numpy as np
    from PIL import Image
    binary = os.environ.get('RECOL_STANDALONE', os.path.join(REPO, 'build', 'recol-standalone'))
    game = os.path.join(work, 'empty')
    os.makedirs(game, exist_ok=True)
    script_path = os.path.join(work, 'sidebar.txt')
    open(script_path, 'w').write(SIDEBAR_SCRIPT)
    shots = {}
    for hd in ('0', '4'):
        extra = {'RECOL_HD': hd, 'RECOL_CLASSIC': '0', 'RECOL_HD_ART': os.path.abspath(art), 'RECOL_SCRIPT': script_path,
                 'RECOL_WINDOW': '1280x600', 'RECOL_WINDOW_SHOTS': '1', 'RECOL_SCREEN': None,
                 'RECOL_SCRIPT_QUIT': '1'}
        code, folder, _, _ = run(binary, game, work, 'sidebar-hd' + hd, extra)
        shots[hd] = {}
        for name in ('sb_in', 'sb_out', 'sb_out2', 'sb_back', 'sb_far'):
            path = os.path.join(folder, name + '.bmp')
            if not os.path.exists(path):
                print('sidebar: RECOL_HD=%s: no %s' % (hd, name))
                return False
            shots[hd][name] = np.asarray(Image.open(path).convert('RGB')).astype(int)
        if keep:
            os.makedirs(keep, exist_ok=True)
            for name in shots[hd]:
                Image.open(os.path.join(folder, name + '.bmp')).save(os.path.join(keep, '%s-hd%s.png' % (name, hd)))
    s = shots['4']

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

    pointer = box(s['sb_in'], s['sb_out'])     # the game's pointer, taken out
    far = box(s['sb_far'], s['sb_back'])       # the pointer moved: where it was and where it is
    art_vs_8bit = int((shots['0']['sb_out'] != s['sb_out']).any(axis=2).sum())
    checks = [
        ('the game\'s pointer taken out with the mouse in the side bar', pointer is not None),
        ('the HD art shown (the HD window differs from the 8-bit one: %d pixels)' % art_vs_8bit, art_vs_8bit > 10000),
        ('in the side bar, the HD frame: the same as with the mouse in, but for the pointer (%d other pixels)'
         % outside(s['sb_in'], s['sb_out'], pointer), outside(s['sb_in'], s['sb_out'], pointer) == 0),
        ('still so a moment later (%d pixels differ)' % int((s['sb_out'] != s['sb_out2']).any(axis=2).sum()),
         (s['sb_out'] == s['sb_out2']).all()),
        ('the mouse back: the pointer shown again (%d pixels differ from before)'
         % int((s['sb_in'] != s['sb_back']).any(axis=2).sum()), (s['sb_in'] == s['sb_back']).all()),
    ]
    if pointer:
        # where the pointer was, the side bar's frame is the HD frame without it (the pointer moved
        # away to 40,40, far from 200,120)
        x0, y0, x1, y1 = pointer
        region = (s['sb_out'][y0:y1 + 1, x0:x1 + 1] != s['sb_far'][y0:y1 + 1, x0:x1 + 1]).any(axis=2).sum()
        checks.append(('under the pointer, the HD pixels of the screen without it (%d pixels differ)' % region,
                       region == 0))
    ok = True
    for what, good in checks:
        print('sidebar: %s %s' % ('ok  ' if good else 'FAIL', what))
        ok = ok and bool(good)
    return ok


def compare(reference, other, name):
    names = sorted(f for f in os.listdir(reference) if f.endswith('.bmp') and not f.endswith('.hd.bmp'))
    differ = [f for f in names if not os.path.exists(os.path.join(other, f)) or
              open(os.path.join(reference, f), 'rb').read() != open(os.path.join(other, f), 'rb').read()]
    print('%s: %d of %d 8-bit screenshots differ from the reference%s' % (name, len(differ), len(names),
          (': ' + ', '.join(differ)) if differ else ''))
    return differ, names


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
        if differ or report.get('bad_frames', 1) or report.get('fallbacks', 1) or report.get('copy_fallbacks', 1):
            failed = True
            print('\n'.join(l for l in stderr.splitlines() if l.startswith('hd:'))[:4000])
        _, reference_320, _, _ = run(binary, args.game, work, 'hd0-320', {'RECOL_HD': '0', 'RECOL_RESIZABLE': '0'})
        code, plain_320, report_320, stderr = run(binary, args.game, work, 'hd4-320',
                                                  {'RECOL_HD': '4', 'RECOL_HD_CHECK': '1', 'RECOL_RESIZABLE': '0'})
        differ_320, _ = compare(reference_320, plain_320, 'hd4-320')
        if differ_320 or report_320.get('bad_frames', 1) or report_320.get('fallbacks', 1) or \
                report_320.get('copy_fallbacks', 1):
            failed = True
        code, art_shots, report_art, stderr = run(binary, args.game, work, 'hd4-art',
                                                  {'RECOL_HD': '4', 'RECOL_HD_ART': os.path.abspath(args.art),
                                                   'RECOL_HD_SHOTS': '1'})
        differ_art, _ = compare(reference, art_shots, 'hd4-art')
        if differ_art:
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
