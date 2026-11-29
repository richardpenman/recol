"""Exercise the natives, diplomacy and combat (overlays 12, 15, 16) with every hand-written
replacement checked against the recompiled original (RECOL_VERIFY=all), at 320x200:
verify_natives_combat.py GAME_DIR [TURNS_SECONDS]

A new game (England, the defaults, a fixed seed) as tests/verify_lifted.py starts it: the
caravel sails west, the soldier lands, meeting the Arawaks and the Apaches. Then the game's cheat
mode (Alt-W, Alt-I, Alt-N): a scout is created next to an Arawak village, enters it and speaks
with the chief (the human player's visit: unit_enter_village, unit_speak_with_chief ...); then Set
Human Player (Shift-F5): no human player, the game
automated, so that the computer plays every nation for a while (TURNS_SECONDS of the game's clock,
default 150): the natives' turns, their villages growing and moving braves, the Europeans meeting
the tribes and each other, battles, raids and the destruction of villages, all without waiting
for the player (so all checked). Escape is pressed every few seconds: it closes what the automated
game leaves open for the player's nation (the colony screen's first hint). RECOL_KEEP=dir keeps
the game folder, the script and its screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]
seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 150

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def held(modifier, name, wait=1.5):
    """A key pressed while a modifier is held down (the game reads the modifier with the key)."""
    return ['down %s\nwait 0.3\n' % modifier, 'key %s\nwait 0.5\n' % name, 'wait %s\nup %s\nwait 0.5\n' % (wait, modifier)]


def shot(name):
    return ['shot %s\n' % name]


# As tests/verify_lifted.py: four turns west, the soldier lands, the pioneer founds Jamestown.
lines += keys('Return', wait=1)
for turn in range(4):
    lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
lines += keys('Return', wait=4) + keys('Escape', wait=2)
# The natives' messages; the cheat mode; Set Human Player: None (the last line), automated: yes.
lines += keys('Return', 'Return', 'Return', wait=2) + shot('landed')
lines += held('Alt_L', 'w') + held('Alt_L', 'i') + held('Alt_L', 'n')
# The whole map shown (Shift-F4: Complete Map); a scout created (Shift-F1) next to the Arawak
# village at (41, 46), south-east of the caravel (the view mode's cursor starts on it): selected
# with a click in the move mode, it enters the village and speaks with the chief.
lines += held('Shift_L', 'F4', wait=2) + keys('Return', wait=3)
lines += keys('v', wait=1) + keys('Right', 'Down', 'Down', 'Down', wait=1)
lines += held('Shift_L', 'F1', wait=2) + keys('Down', 'Down', 'Down', 'Down', wait=1) + keys('Return', wait=3)
lines += keys('m', wait=2) + ['click 88 160\nwait 2\n'] + keys('KP_2', wait=3) + shot('village')
lines += keys('Return', wait=3) + shot('chief') + keys('Return', 'Return', 'Return', wait=3)
# The map as the player sees it again (No Special View): otherwise every nation's turn is shown.
lines += held('Shift_L', 'F4', wait=2) + keys('Down', wait=1) + keys('Return', wait=3)
lines += held('Shift_L', 'F5', wait=2) + keys('Up', wait=1) + keys('Return', wait=3) + keys('Return', wait=3)
for i in range(seconds // 3):
    lines += keys('Escape', wait=3)
    if i % 10 == 9:
        lines += shot('automated%02d' % (i // 10))
lines.append('quit\n')

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
    copy = os.path.join(work, 'game')      # the game saves (autosaves) into its folder
    shutil.copytree(game, copy)
    script = os.path.join(work, 'script.txt')
    open(script, 'w').writelines(lines)
    env = dict(os.environ, RECOL_VERIFY=os.environ.get('RECOL_VERIFY', 'all'), RECOL_SEED='1',
               RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
               SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
    limit = 1500
    try:
        result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol')), copy], env=env,
                                stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
    except subprocess.TimeoutExpired as expired:
        stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
        result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
        print('the game did not finish within %d s: killed' % limit)
    if os.environ.get('RECOL_KEEP'):
        shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
        shutil.copytree(work, os.environ['RECOL_KEEP'])
report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
differing = [l for l in report if l.startswith('verify ')]
print('\n'.join(differing[:100] + [l for l in report if l.startswith('verified')]))
print('exit code %d, %d differing calls' % (result.returncode, len(differing)))
sys.exit(1 if differing or result.returncode else 0)
