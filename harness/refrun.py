"""Run the original Colonization in DOSBox-X on a virtual X display, drive it with scripted
input (XTEST) and take screenshots (Xvfb's framebuffer).  The reference side of the harness.

    refrun.py SCRIPT OUTDIR [--game run/ref-game]

A script is a text file of commands, one per line (# starts a comment):
    wait SECONDS            let the game run
    key NAME [NAME...]      press and release keys (X keysym names: Return, Escape, Left, a, F1 ...)
    type TEXT               type text
    click X Y [right]       click at the game's 320x200 coordinates
    move X Y                move the mouse there
    shot NAME               save the game screen as OUTDIR/NAME.png (320x200)
"""
import argparse, os, shutil, subprocess, sys, tempfile, time
sys.path.insert(0, os.path.dirname(__file__))
from xwd import read_xwd
from PIL import Image
from Xlib import X, XK, display
from Xlib.ext import xtest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
WIN = (640, 400)  # DOSBox-X shows the 320x200 screen doubled

CONF = """[sdl]
output=surface
windowresolution={w}x{h}
autolock=false
showmenu=false
[dosbox]
captures={captures}
machine=svga_s3
memsize=30
fastbioslogo=true
startbanner=false
[video]
memory io optimization 1=false
[cpu]
core=normal
cputype=386
cycles=fixed 10000
[mixer]
nosound=false
[speaker]
pcspeaker=false
[sblaster]
sbtype=sb16
sbbase=220
irq=7
dma=1
hdma=5
oplmode=auto
[midi]
mpu401=intelligent
mididevice=none
{log}
[autoexec]
mount c "{game}"
{cdrom}
c:
{command}
exit
"""

TRACE_LOG = """[log]
files=true
exec=true
int21=true
fileio=true
mouse=true
int10=true
"""

def cdrom_line(game):
    """GOG's copy has the music as a CD image (COLONIZE.DAT, a cue sheet over COLONIZE.GOG): mount it as D:."""
    for name in os.listdir(game):
        if name.upper() == 'COLONIZE.DAT' and any(n.upper() == 'COLONIZE.GOG' for n in os.listdir(game)):
            return 'imgmount d "%s" -t iso' % os.path.join(os.path.abspath(game), name)
    return ''

def free_display():
    """A display number no X server (another harness, another project) is using."""
    for n in range(140, 200):
        if not os.path.exists('/tmp/.X%d-lock' % n) and not os.path.exists('/tmp/.X11-unix/X%d' % n):
            return n
    raise RuntimeError('no free X display')

class Ref:
    def __init__(self, game, command='viceroy', trace=False):
        self.tmp = tempfile.mkdtemp(prefix='recol-ref-')
        self.fb = os.path.join(self.tmp, 'fb')
        os.mkdir(self.fb)
        self.display = free_display()
        self.xvfb = subprocess.Popen(['Xvfb', ':%d' % self.display, '-screen', '0', '%dx%dx24' % WIN,
                                      '-fbdir', self.fb, '-nolisten', 'tcp'],
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if os.path.exists(os.path.join(self.fb, 'Xvfb_screen0')):
                break
            if self.xvfb.poll() is not None:
                raise RuntimeError('Xvfb did not start')
            time.sleep(0.05)
        else:
            raise RuntimeError('Xvfb did not start')
        conf = os.path.join(self.tmp, 'dosbox.conf')
        self.captures = os.path.join(self.tmp, 'capture')
        os.mkdir(self.captures)
        open(conf, 'w').write(CONF.format(w=WIN[0], h=WIN[1], game=os.path.abspath(game), command=command,
                                          captures=self.captures, cdrom=cdrom_line(game),
                                          log=TRACE_LOG if trace else ''))
        # Sound is emulated (the game waits for the sound card) but played to no device.
        env = dict(os.environ, DISPLAY=':%d' % self.display, SDL_AUDIODRIVER='dummy')
        self.log = open(os.path.join(self.tmp, 'dosbox.log'), 'w')
        self.dosbox = subprocess.Popen(['dosbox-x', '-conf', conf, '-fastlaunch', '-nomenu', '-nogui'],
                                       env=env, stdout=self.log, stderr=subprocess.STDOUT)
        self.d = display.Display(':%d' % self.display)
        time.sleep(2)

    def screen(self):
        return read_xwd(os.path.join(self.fb, 'Xvfb_screen0'), (0, 0) + WIN).resize((320, 200), Image.NEAREST)

    def _keycode(self, name):
        sym = XK.string_to_keysym(name)
        if not sym and len(name) == 1:
            sym = ord(name)
        code = self.d.keysym_to_keycode(sym)
        if not code:
            raise ValueError('no key ' + name)
        return code

    def key(self, name, hold=0.08):
        """Press a key, or a combination such as Control_L+F5."""
        codes = [self._keycode(k) for k in name.split('+')]
        for c in codes:
            xtest.fake_input(self.d, X.KeyPress, c); self.d.sync(); time.sleep(0.02)
        time.sleep(hold)
        for c in reversed(codes):
            xtest.fake_input(self.d, X.KeyRelease, c); self.d.sync(); time.sleep(0.02)
        time.sleep(0.08)

    def move(self, x, y):
        xtest.fake_input(self.d, X.MotionNotify, x=x * 2 + 1, y=y * 2 + 1); self.d.sync(); time.sleep(0.1)

    def click(self, x, y, button=1):
        self.move(x, y)
        xtest.fake_input(self.d, X.ButtonPress, button); self.d.sync(); time.sleep(0.1)
        xtest.fake_input(self.d, X.ButtonRelease, button); self.d.sync(); time.sleep(0.1)

    def close(self, keep_log=None):
        for p in (self.dosbox, self.xvfb):
            p.terminate()
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
        self.log.close()
        if keep_log:
            shutil.copy(os.path.join(self.tmp, 'dosbox.log'), keep_log)
            for f in os.listdir(self.captures):
                shutil.copy(os.path.join(self.captures, f), os.path.dirname(keep_log))
        shutil.rmtree(self.tmp, ignore_errors=True)

def run_script(ref, lines, out):
    os.makedirs(out, exist_ok=True)
    for n, line in enumerate(lines, 1):
        line = line.split('#', 1)[0].strip()
        if not line:
            continue
        cmd, *args = line.split()
        if cmd == 'wait':
            time.sleep(float(args[0]))
        elif cmd == 'key':
            for k in args:
                ref.key(k)
        elif cmd == 'type':
            for ch in line.split(None, 1)[1]:
                ref.key('space' if ch == ' ' else ch)
        elif cmd == 'click':
            ref.click(int(args[0]), int(args[1]), 3 if args[2:] == ['right'] else 1)
        elif cmd == 'move':
            ref.move(int(args[0]), int(args[1]))
        elif cmd == 'shot':
            ref.screen().save(os.path.join(out, args[0] + '.png'))
            print('shot', args[0])
        else:
            raise SystemExit('line %d: unknown command %s' % (n, cmd))

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('script')
    ap.add_argument('out')
    ap.add_argument('--game', default=os.path.join(ROOT, 'run', 'ref-game'))
    ap.add_argument('--command', default='viceroy')
    ap.add_argument('--trace', action='store_true', help="log the program's DOS calls and file I/O")
    a = ap.parse_args()
    ref = Ref(a.game, a.command, a.trace)
    try:
        run_script(ref, open(a.script).read().splitlines(), a.out)
    finally:
        ref.close(os.path.join(a.out, 'dosbox.log'))
