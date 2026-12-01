"""Start new games through every choice screen (overlay 25) with every hand-written replacement
checked against the recompiled original (RECOL_VERIFY=all): verify_new_game_choices.py GAME_DIR

The games, each on a fresh scratch copy of the game folder, a fixed seed:
  america     Start a Game in AMERICA (the original map: AMER2.MP, map_load), the difficulty and
              the nation moved with the keys (all of them), to the map
  customize   CUSTOMIZE New World: the options changed with the keys and the mouse, the difficulty
              and the nation clicked, to the map
  options     the command line's options (RECOL_COMMAND_LINE: see OPTIONS), New World, to the
              nation screen (with -k a fifth box can be clicked) and past it
  missing     CUSTOMIZ.PIK, DIFFICUL.PIK and NATIONS.PIK removed: the choices asked in messages
  nested      the America game with the options again, checking only the functions the others
              reach inside checked calls (NESTED: a call made during a check is not checked itself)
The choose functions themselves wait for the player (unchecked); what they call is checked.
RECOL_KEEP=dir keeps each game's folder, script and screenshots in dir/NAME."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

# -K multi-player environment, -L, -O, -M:name (a map name, replaced by "viceroy"), -C: (no sound
# card), -Z, "/l" (the other prefix), "x" (no prefix: ignored). Not -D (the demonstration), -W
# (loads save 10) or -P (the game's folder).
OPTIONS = '-k -l -o -m:nomap -c:none /z x -Q'


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def click(x, y, wait=1.5):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


def world_option_box(option, choice):
    return option * 0x4c + 10 + 36, choice * 0x3c + 0x10 + 24


def difficulty_box(level):
    place = level + 1
    return (place % 3) * 0x69 + 0x17 + 34, (place // 3) * 0x60 + 7 + 45


def nation_box(nation):
    return (nation % 2) * 0x63 + 0x70 + 44, (nation // 2) * 0x5b + 0xd + 41


# After the nation: the name asked, the country, its advantage, the King's audience, the voyage.
TO_THE_MAP = (keys('Return', wait=4) * 3 + keys('Return', wait=6) * 2 + ['wait 50\n'] + shot('map')
              + keys('Return', wait=3))

games = {}
# AMERICA: the menu's second line; the original map (the question's first answer).
lines = ['wait 6\n'] + keys('Down', wait=1) + keys('Return', wait=4) + shot('america') + keys('Return', wait=4)
lines += shot('difficulty') + keys('Right', 'Tab', 'space', 'Down', 'Left', 'Up', 'BackSpace', 'Right', wait=1)
lines += shot('difficulty_moved') + keys('Return', wait=4)
lines += shot('nation') + keys('Right', 'Down', 'Tab', 'space', 'Left', 'Up', 'BackSpace', 'Right', wait=1)
lines += shot('nation_moved') + keys('Return', wait=4) + TO_THE_MAP
games['america'] = (lines, {}, [])

# CUSTOMIZE New World: the third line.
lines = ['wait 6\n'] + keys('Down', 'Down', wait=1) + keys('Return', wait=4) + shot('world_options')
lines += keys('Down', 'Up', 'space', 'Right', 'Down', 'Tab', 'Up', 'Left', 'BackSpace', 'Down', wait=1)
for option, choice in [(0, 2), (1, 1), (2, 0), (3, 2), (3, 0), (0, 0)]:
    lines += click(*world_option_box(option, choice), wait=1)
lines += shot('world_options_chosen') + click(160, 190, wait=4)
lines += shot('difficulty')
for level in [4, 0, 3, 1, 2]:
    lines += click(*difficulty_box(level), wait=1)
lines += shot('difficulty_chosen') + click(60, 50, wait=4)
lines += shot('nation')
for nation in [3, 1, 2, 0, 2]:
    lines += click(*nation_box(nation), wait=1)
lines += shot('nation_chosen') + click(50, 100, wait=4) + TO_THE_MAP
games['customize'] = (lines, {}, [])

# The command line's options; New World; the nation screen's fifth box (-k), then stop.
lines = ['wait 6\n'] + keys('space', wait=4) + keys('Return', wait=4) + shot('nation')
lines += click(150, 197, wait=1) + click(*nation_box(1), wait=1) + shot('nation_chosen') + keys('Return', wait=4)
lines += shot('after_nation')
games['options'] = (lines, {'RECOL_COMMAND_LINE': OPTIONS}, [])

# The pictures missing: each choice asked in a message (its first answer taken).
lines = ['wait 6\n'] + keys('Down', 'Down', wait=1) + keys('Return', wait=4) + shot('no_world_options')
lines += keys('Return', wait=4) + shot('after') + keys('space', wait=4) + shot('difficulty_message')
lines += keys('Down', 'Return', wait=4) + shot('nation_message') + keys('Down', 'Return', wait=4) + TO_THE_MAP
games['missing'] = (lines, {}, ['CUSTOMIZ.PIK', 'DIFFICUL.PIK', 'NATIONS.PIK'])

NESTED = ('argument_skip_past,map_update_large_flag,map_allocate_layers,map_layers_init_surfaces,'
          'world_options_box_position,difficulty_box_position,player_nation_box_position')
games['nested'] = (games['america'][0], {'RECOL_COMMAND_LINE': OPTIONS, 'RECOL_VERIFY': NESTED}, [])

only = os.environ.get('RECOL_GAMES')
failed = False
total = 0
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
for name, (lines, extra, removed) in games.items():
    if only and name not in only.split(','):
        continue
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')
        shutil.copytree(game, copy)
        for picture in removed:
            os.remove(os.path.join(copy, picture))
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines + ['quit\n'])
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY='all', RECOL_SEED='1',
                   RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='offscreen')
        env.update(extra)
        env.pop('COLONIZE', None)
        limit = 600
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('%s: the game did not finish within %d s: killed' % (name, limit))
        if os.environ.get('RECOL_KEEP'):
            keep = os.path.join(os.environ['RECOL_KEEP'], name)
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep, ignore=shutil.ignore_patterns('game'))
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    print('== %s' % name)
    print('\n'.join(report[-400:]))
    differing = [l for l in report if l.startswith('verify ')]
    print('%s: exit code %d, %d differing calls' % (name, result.returncode, len(differing)))
    total += len(differing)
    failed = failed or bool(differing) or result.returncode != 0
print('exit code %d, %d differing calls' % (1 if failed else 0, total))
sys.exit(1 if failed else 0)
