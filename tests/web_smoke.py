"""Smoke test of the browser build: serve build/web, give the page the game's files (as the
folder picker would), start it and screenshot the canvas.  Usage: web_smoke.py GAME_DIR OUT.png"""
import functools, http.server, os, sys, threading
from playwright.sync_api import sync_playwright

game, out = sys.argv[1], sys.argv[2]
root = os.path.join(os.path.dirname(__file__), '..', 'build', 'web')
class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass
handler = functools.partial(Quiet, directory=root)
httpd = http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler)
threading.Thread(target=httpd.serve_forever, daemon=True).start()
url = 'http://127.0.0.1:%d/index.html' % httpd.server_address[1]

with sync_playwright() as p:
    b = p.chromium.launch(channel='chromium')  # full Chromium in headless mode
    page = b.new_page(viewport={'width': 960, 'height': 600})
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(url)
    page.wait_for_function('typeof FS !== "undefined" && FS.analyzePath("/game").exists', timeout=30000)
    page.set_input_files('#folder', game)  # the folder picker, as a player uses it
    page.wait_for_selector('#canvas', state='visible', timeout=60000)
    page.wait_for_timeout(2500)
    page.locator('#canvas').screenshot(path=out)
    page.keyboard.press('ArrowRight')
    page.wait_for_timeout(1000)
    page.locator('#canvas').screenshot(path=out.replace('.png', '-next.png'))
    b.close()
httpd.shutdown()
if errors:
    print('page errors:', errors)
    sys.exit(1)
print('ok', out)
