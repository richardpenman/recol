"""How smoothly the browser's standalone build runs with the HD layer: web_hd_perf.py [OUT_PREFIX]

Serves build/web-standalone (make web-standalone), starts it with the free asset pack at
RECOL_HD=0, 2 and 4 (the page passes RECOL_* settings from its address), and for each plays the
title's menu and the difficulty screen while counting the frames the browser paints and the
longest gap between two (requestAnimationFrame): a page that keeps painting at the display's rate
with short gaps runs smoothly. Screenshots: OUT_PREFIX-hdN.png (default build/web-hd)."""
import functools
import http.server
import os
import sys
import threading

from playwright.sync_api import sync_playwright

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'build', 'web-hd')
root = os.environ.get('RECOL_WEB_DIR', os.path.join(os.path.dirname(__file__), '..', 'build', 'web-standalone'))


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


httpd = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=root))
threading.Thread(target=httpd.serve_forever, daemon=True).start()
base = 'http://127.0.0.1:%d/index.html' % httpd.server_address[1]

MEASURE = '''() => new Promise((done) => {
  const gaps = []; let last = performance.now(); const end = last + 8000;
  function tick(now) { gaps.push(now - last); last = now; if (now < end) requestAnimationFrame(tick); else done(gaps); }
  requestAnimationFrame(tick);
})'''

with sync_playwright() as p:
    b = p.chromium.launch(channel='chromium')
    for hd in (0, 2, 4):
        ctx = b.new_context(viewport={'width': 1280, 'height': 800})
        page = ctx.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto('%s?RECOL_HD=%d' % (base, hd))
        page.wait_for_selector('#play', state='visible', timeout=60000)
        page.click('#play')
        page.wait_for_selector('#canvas', state='visible', timeout=10000)
        page.wait_for_timeout(10000)        # the title's menu
        page.locator('#canvas').focus()
        page.keyboard.press('Space')        # the difficulty screen (a dissolve, then still)
        gaps = page.evaluate(MEASURE)
        page.locator('#canvas').screenshot(path='%s-hd%d.png' % (out, hd))
        gaps = sorted(gaps[1:])
        print('RECOL_HD=%d: %d frames painted in 8 s (%.1f a second), median gap %.1f ms, 95th %.1f ms, longest %.1f ms%s'
              % (hd, len(gaps), len(gaps) / 8, gaps[len(gaps) // 2], gaps[int(len(gaps) * 0.95)], gaps[-1],
                 ('; errors: ' + '; '.join(errors)) if errors else ''))
        ctx.close()
    b.close()
