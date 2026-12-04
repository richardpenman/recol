"""Smoke test of the browser's standalone build without Colonization: serve build/web-standalone
(make web-standalone), start the page with no folder (the free asset pack built into it), click
"Play with experimental assets", screenshot the title's menu and the difficulty screen; with
GAME_DIR, then choose the player's folder (as the folder picker would), play with the classic
assets, play with the experimental ones again though the folder is there (the screens must be the
pack's, not the classic ones), and remove the folder's files.
With freecol.data next to the page (make web-freecol), FreeCol's sounds must be in the browser's
files and the files' sound driver loaded; the music is not in freecol.data but fetched piece by
piece (freecol/sound/music/, tools/freecol_web.py): the page's start must fetch none, and once a
new game is under way a piece must be fetched (all of it, its size as sound/music/remote.txt says)
and played by the files' driver. The start-up's download is printed. The page runs recol-jspi.js
where Chromium has JSPI; RECOL_WEB_ASYNCIFY=1 makes it run recol.js (the ASYNCIFY build).
A video (docs/ASSETS.md) is played in a page of its own (a browser context of its own): a
ten-second clip made for the run (tools/mpeg1_clip.py: red, with a tone; never kept) put where
the page's files have the custom folder (/game/custom/video/OPENING.MPG), the page started; its
frames must be shown on the canvas (red there), its sound fed to the output without a sample
dropped, Escape must stop it, and the game must go on to its menu (the screen lit). Every
screenshot of a menu must have at least 8 colours: a blank canvas fails.
Usage: web_pack_smoke.py OUT_PREFIX [GAME_DIR] (Playwright's Chromium)."""
import base64
import functools
import http.server
import os
import re
import sys
import tempfile
import threading

from playwright.sync_api import sync_playwright

out = sys.argv[1]
game = sys.argv[2] if len(sys.argv) > 2 else None
root = os.environ.get('RECOL_WEB_DIR', os.path.join(os.path.dirname(__file__), '..', 'build', 'web-standalone'))


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


httpd = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=root))
threading.Thread(target=httpd.serve_forever, daemon=True).start()
url = 'http://127.0.0.1:%d/index.html' % httpd.server_address[1]
failures = []


def video(browser):
    """The opening's video in the browser (the custom folder's): its frames, its sound, the skip,
    then the game."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
    import mpeg1_clip
    with tempfile.TemporaryDirectory(prefix='recol-web-video-') as work:
        clip = os.path.join(work, 'OPENING.MPG')
        mpeg1_clip.make(clip, 320, 200, 24, 10.0, (0xff0000,), 'tone')
        data = base64.b64encode(open(clip, 'rb').read()).decode('ascii')
    ctx = browser.new_context(viewport={'width': 960, 'height': 600})
    if os.environ.get('RECOL_WEB_ASYNCIFY'):
        ctx.add_init_script('delete WebAssembly.Suspending;')
    page = ctx.new_page()
    errors, console = [], []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.on('console', lambda m: console.append(m.text))
    page.goto(url + '?RECOL_TRACE_VIDEO=1&RECOL_TRACE_PROGRAMS=1')
    page.wait_for_selector('#play-free', state='visible', timeout=60000)
    page.evaluate("""(data) => {
        const bytes = Uint8Array.from(atob(data), (c) => c.charCodeAt(0));
        FS.mkdirTree('/game/custom/video');
        FS.writeFile('/game/custom/video/OPENING.MPG', bytes);
    }""", data)
    page.click('#play-free')
    page.wait_for_selector('#canvas', state='visible', timeout=10000)
    page.wait_for_timeout(3000)               # three seconds of the video
    page.locator('#canvas').screenshot(path='%s-video.png' % out)
    page.locator('#canvas').focus()
    page.keyboard.press('Escape')             # stopped
    traced = []
    for _ in range(40):
        traced = [t for t in console if t.startswith('recol: video ')]
        if traced:
            break
        page.wait_for_timeout(250)
    page.wait_for_timeout(12000)              # the game: its title, its menu
    page.locator('#canvas').screenshot(path='%s-video-menu.png' % out)
    ctx.close()
    from PIL import Image
    shot = Image.open('%s-video.png' % out).convert('RGB')
    r, g, b = shot.getpixel((shot.width // 2, shot.height // 2))
    menu = Image.open('%s-video-menu.png' % out).convert('RGB')
    pixels = menu.tobytes()
    lit = sum(1 for i in range(0, len(pixels), 3) if pixels[i:i + 3] != b'\0\0\0') / float(menu.width * menu.height)
    shown = colours('%s-video-menu.png' % out)
    line = traced[0] if traced else ''
    print('video: %s' % (line or 'not played'))
    numbers = dict((word, int(n)) for n, word in re.findall(r'(\d+) (frames decoded|shown|samples fed|dropped)', line))
    print('video: the canvas %02x%02x%02x 3 s in; the menu after it %.0f%% lit, %d colours; %s' %
          (r, g, b, lit * 100, shown, ', '.join(t for t in console if t.startswith('recol: running ')) or 'no program'))
    wanted = [
        ('played, with its sound, stopped by Escape', 'its sound' in line and 'stopped by a key' in line),
        ('frames shown (%s)' % numbers.get('shown'), numbers.get('shown', 0) >= 5),
        ('its sound fed (%s samples, %s dropped)' % (numbers.get('samples fed'), numbers.get('dropped')),
         numbers.get('samples fed', 0) > 44100 and numbers.get('dropped', 1) == 0),
        ('its frame on the canvas (red)', r > 200 and g < 50 and b < 50),
        ('on to the game ("viceroy -o")', any(t.startswith('recol: running viceroy -o') for t in console)),
        ('the game\'s menu shown after it', lit > 0.3 and shown >= 8),
        ('no page errors (%s)' % '; '.join(errors), not errors),
    ]
    for what, good in wanted:
        print('video: %s %s' % ('ok  ' if good else 'FAIL', what))
        if not good:
            failures.append('video: ' + what)


def play(page, name, button):
    page.wait_for_selector(button, state='visible', timeout=60000)
    page.click(button)
    page.wait_for_selector('#canvas', state='visible', timeout=10000)
    page.wait_for_timeout(12000)          # the title's menu
    page.locator('#canvas').screenshot(path='%s-%s-menu.png' % (out, name))
    page.locator('#canvas').focus()
    page.keyboard.press('Space')          # "Start a Game in NEW WORLD": the difficulty screen
    page.wait_for_timeout(5000)
    page.locator('#canvas').screenshot(path='%s-%s-difficulty.png' % (out, name))
    for screen in ('menu', 'difficulty'):
        shown = colours('%s-%s-%s.png' % (out, name, screen))
        print('%s: the %s screen: %d colours' % (name, screen, shown))
        if shown < 8:
            failures.append('%s: the %s screen is blank (%d colours on the canvas)' % (name, screen, shown))
    return open('%s-%s-difficulty.png' % (out, name), 'rb').read()


def colours(path):
    """How many distinct colours the screenshot has (a blank canvas: one or two)."""
    from PIL import Image
    data = Image.open(path).convert('RGB').tobytes()
    return len(set(data[i:i + 3] for i in range(0, len(data), 3)))


with sync_playwright() as p:
    b = p.chromium.launch(channel='chromium')
    ctx = b.new_context(viewport={'width': 960, 'height': 600})
    if os.environ.get('RECOL_WEB_ASYNCIFY'):
        # the page as in a browser without JSPI: the ASYNCIFY build (recol.js)
        ctx.add_init_script('delete WebAssembly.Suspending;')
    page = ctx.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    console = []
    page.on('console', lambda m: console.append(m.text))
    page.on('console', lambda m: print('console:', m.text[:200]) if 'error' in m.text.lower() else None)
    responses = []          # (url, bytes)

    def response(r):
        try:
            responses.append((r.url, int(r.header_value('content-length') or 0)))
        except Exception:
            responses.append((r.url, 0))
    page.on('response', response)
    page.goto(url)
    page.wait_for_selector('#play-free', state='visible', timeout=60000)
    page.wait_for_timeout(1000)
    startup = list(responses)
    print('start-up download: %.1f MB in %d files (%s)' % (
        sum(n for _, n in startup) / 1e6, len(startup),
        ', '.join('%s %.1f MB' % (u.rsplit('/', 1)[-1], n / 1e6) for u, n in startup if n > 1e6)))
    if any('/sound/music/' in u and u.endswith('.ogg') for u, _ in startup):
        failures.append('the start-up fetched music')
    pack = play(page, 'pack', '#play-free')
    # FreeCol's music and sounds (make web-freecol: freecol.data next to the page): in the browser's
    # files, and played by the files' driver
    if os.path.exists(os.path.join(root, 'freecol.data')):
        music = page.evaluate("(() => { try { return FS.readdir('/freecol/sound/music').length - 2; } "
                              "catch (e) { return -1; } })()")
        driver = [t for t in console if 'the music and sound effects from files' in t]
        print('freecol.data: %d music files in /freecol/sound/music; %s' %
              (music, driver[0] if driver else "the files' driver not loaded"))
        if music <= 0 or not driver:
            failures.append("FreeCol's files are not in the page or not played")
        remote = page.evaluate("(() => { try { return FS.readFile('/freecol/sound/music/remote.txt', "
                               "{encoding: 'utf8'}); } catch (e) { return ''; } })()")
        sizes = dict(l.split()[:2] for l in remote.splitlines() if l.strip() and not l.startswith('#'))
        if not sizes:
            failures.append('no sound/music/remote.txt in freecol.data')
        # a new game, to the voyage: the game plays a piece, its file is fetched, then played
        page.locator('#canvas').focus()
        playing = []
        for _ in range(5):
            page.keyboard.press('Enter')      # difficulty, nation, name, nation, advantage
            page.wait_for_timeout(4000)
        for _ in range(60):
            playing = [t for t in console if t.startswith('recol: playing ') and '(fetched)' in t]
            if playing:
                break
            page.keyboard.press('Enter')      # the King's audience, the voyage
            page.wait_for_timeout(2000)
        fetched = [(u, n) for u, n in responses if '/freecol/sound/music/' in u and u.endswith('.ogg')]
        print('music: %d of %d pieces fetched (%s); %s' % (
            len(fetched), len(sizes), ', '.join('%s %.2f MB' % (u.rsplit('/', 1)[-1], n / 1e6) for u, n in fetched),
            playing[0] if playing else 'none played'))
        if not playing:
            failures.append('no fetched piece of music played')
        else:
            path = playing[0].split()[2]
            name = path.rsplit('/', 1)[-1]
            size = page.evaluate("(p) => { try { return FS.stat(p).size; } catch (e) { return -1; } }", path)
            if str(size) != sizes.get(name):
                failures.append('%s: %s bytes in the files, remote.txt says %s' % (path, size, sizes.get(name)))
        if len(fetched) > 3:
            failures.append('%d pieces fetched: the game should fetch only what it plays' % len(fetched))
        page.close()        # (the game under way: not to slow the pages below)
    if game:
        page = ctx.new_page()
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(url)
        page.wait_for_selector('#play-classic', state='visible', timeout=60000)
        page.set_input_files('#folder', game)
        try:
            page.wait_for_selector("#classic-have", state="visible", timeout=120000)
        except Exception:
            print("status:", page.inner_text("#status"), "| haveGame:", page.evaluate("haveGame()"), "| files:", page.evaluate("FS.readdir(\"/game\").length"))
            raise
        classic = play(page, 'install', '#play-classic')
        page = ctx.new_page()
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(url)
        experimental = play(page, 'experimental', '#play-free')
        # the same screens as the pack alone (no classic art), not the classic ones
        from PIL import Image, ImageChops, ImageStat
        def shot(name):
            return Image.open('%s-%s-difficulty.png' % (out, name)).convert('L')
        def apart(a, b):
            return ImageStat.Stat(ImageChops.difference(shot(a), shot(b))).mean[0]
        print('difference from the pack alone: experimental %.1f, classic %.1f' % (apart('experimental', 'pack'),
                                                                                    apart('install', 'pack')))
        if apart('experimental', 'pack') > 8 or apart('install', 'pack') < 8:
            failures.append('"experimental" with the folder there does not show the pack screens')
        page = ctx.new_page()
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(url)
        page.wait_for_selector('#forget', state='visible', timeout=60000)
        page.click('#forget')
        page.wait_for_selector('#classic-note', state='visible', timeout=30000)
        if not page.is_hidden('#classic-have'):
            failures.append("the folder's files are still offered after removing them")
    ctx.close()             # (the games above stopped: the video's page alone)
    video(b)
    b.close()
if errors:
    failures.append('page errors: %s' % '; '.join(errors))
print('\n'.join(failures) or 'ok')
sys.exit(1 if failures else 0)
