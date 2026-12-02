"""Smoke test of the browser's standalone build without Colonization: serve build/web-standalone
(make web-standalone), start the page with no folder (the free asset pack built into it), click
Play, screenshot the title's menu and the difficulty screen; with GAME_DIR, then choose the
player's folder (as the folder picker would), check the page offers to forget it, and play again.
With freecol.data next to the page (make web-freecol), FreeCol's music and sounds must be in the
browser's files and the files' sound driver loaded.
Usage: web_pack_smoke.py OUT_PREFIX [GAME_DIR] (Playwright's Chromium)."""
import functools
import http.server
import os
import sys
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


def play(page, name):
    page.wait_for_selector('#play', state='visible', timeout=60000)
    page.click('#play')
    page.wait_for_selector('#canvas', state='visible', timeout=10000)
    page.wait_for_timeout(12000)          # the title's menu
    page.locator('#canvas').screenshot(path='%s-%s-menu.png' % (out, name))
    page.locator('#canvas').focus()
    page.keyboard.press('Space')          # "Start a Game in NEW WORLD": the difficulty screen
    page.wait_for_timeout(5000)
    page.locator('#canvas').screenshot(path='%s-%s-difficulty.png' % (out, name))


with sync_playwright() as p:
    b = p.chromium.launch(channel='chromium')
    ctx = b.new_context(viewport={'width': 960, 'height': 600})
    page = ctx.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    console = []
    page.on('console', lambda m: console.append(m.text))
    page.on('console', lambda m: print('console:', m.text[:200]) if 'error' in m.text.lower() else None)
    page.goto(url)
    play(page, 'pack')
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
    if game:
        page = ctx.new_page()
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(url)
        page.wait_for_selector('#play', state='visible', timeout=60000)
        page.set_input_files('#folder', game)
        page.wait_for_function('document.getElementById("status").textContent.includes("Colonization files")',
                               timeout=120000)
        if page.is_hidden('#forget'):
            failures.append('the page does not offer to forget the folder')
        play(page, 'install')
    b.close()
if errors:
    failures.append('page errors: %s' % '; '.join(errors))
print('\n'.join(failures) or 'ok')
sys.exit(1 if failures else 0)
