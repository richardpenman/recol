"""Exercise starting, saving and loading games (overlays 25 and 26) with every hand-written
replacement checked against the recompiled original it replaces (RECOL_VERIFY), at 320x200:
verify_start_save_load.py GAME_DIR

The games, each on a scratch copy of the game folder (the saves go there):
- newworld: a New World game at the second level as the Spanish, saved into the fourth slot from
  the GAME menu, loaded back, then the bundled saves of the first and the ninth slots loaded;
- america: an America game (the original map) at the fourth level as the Dutch (the King's audience
  has its own text for them);
- opening: the opening menu's LOAD Game (no map yet: the game's map allocated for the file);
- french: a New World game at the easiest level (the tutorial's hints on) as the French;
- mapfile: an America game from a map file chosen in the list of the .MP files (AMER2.MP).
Each is played twice: with every replacement checked, then with the callers of other replacements
unchecked (CALLERS), so that what they call is checked on its own calls. Then the newworld game is
played twice more without the checks, with the replacements and with the originals of the saving
functions (RECOL_ORIGINAL), and the two save files must be the same, byte for byte.
RECOL_VERIFY overrides (one pass); RECOL_GAMES=name,name plays only those (and no comparison
unless "compare" is among them); RECOL_KEEP=dir keeps the game folders, scripts and screenshots."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def shot(name):
    return ['shot %s\n' % name]


def new_game(begin_downs=0, difficulty_downs=0, nation_keys=(), america=False, map_file=False):
    """The opening's choice, the difficulty, the nation (the flags in two rows: England, France;
    Spain, the Netherlands), the leader's name, the nation's two introductions, the King's
    audience, the voyage, the captain's advice."""
    lines = ['wait 6\n'] + keys(*(['Down'] * begin_downs), wait=0.5) + keys('Return', wait=4)
    if map_file:                                # a map prepared with the map editor: the first file
        lines += keys('Down', wait=0.5) + keys('Return', wait=4) + shot('map_files') + keys('Return', wait=4)
    elif america:
        lines += keys('Return', wait=4)         # the original Americas map
    lines += keys(*(['Down'] * difficulty_downs), wait=0.5) + keys('Return', wait=4) + shot('difficulty')
    lines += keys(*nation_keys, wait=0.5) + keys('Return', wait=4) + shot('nation')
    lines += keys('Return', wait=4) + shot('name')
    lines += keys('Return', 'Return', wait=6) + shot('king')
    lines += keys('Return', 'Return', wait=6) + ['wait 50\n'] + shot('start') + keys('Return', wait=3)
    return lines


def game_menu(y):
    """The GAME menu pulled down by a click on its name, an option clicked (Save Game 63, Load Game
    71)."""
    return ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 3\n' % y]


def save(slot):
    return game_menu(63) + shot('save_list') + keys(*(['Down'] * slot), wait=0.5) + keys('Return', wait=4) + \
        shot('saved_%d' % slot) + keys('Return', wait=2)


def load(slot):
    return game_menu(71) + shot('load_list') + keys(*(['Down'] * slot), wait=0.5) + keys('Return', wait=6) + \
        shot('loaded_%d' % slot) + keys('Return', wait=3)


SAVE_SLOT = 3
GAMES = {
    'newworld': new_game(0, 1, ['Down']) + save(SAVE_SLOT) + load(SAVE_SLOT) + load(0) + load(8),
    'america': new_game(1, 3, ['Down', 'Right'], america=True) + shot('america'),
    'opening': ['wait 6\n'] + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4) + shot('load_list') +
    keys('Return', wait=8) + shot('loaded') + keys('Return', wait=4) + shot('game'),
    'french': new_game(0, 0, ['Right']) + shot('french'),
    'mapfile': new_game(1, 2, [], map_file=True) + shot('mapfile'),
}

# The callers of other replacements (what they call is not checked while they are).
CALLERS = ['names_load', 'names_load_alias', 'buildings_init', 'terrain_sprites_load', 'screen_prepare_for_game',
           'screen_prepare_for_opening', 'game_save_slot', 'save_slots_message_create', 'menu_bar_create',
           'game_load_file', 'game_save_file', 'game_save_file_alias', 'map_load_size_and_allocate']
# The saving functions run as the originals for the comparison of the files.
SAVING = ['save_file_name', 'game_save_slot', 'save_slots_message_create', 'game_save_dialog', 'game_save_file',
          'game_save_file_alias', 'save_file_read_header']


def run(name, lines, verify, original=None):
    """The game played: (exit code, report lines, the save file's bytes or None)."""
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines + ['quit\n'])
        env = dict(os.environ, RECOL_FIXES='none', RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_SCRIPT=script, RECOL_SHOTS=work,
                   SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200', RECOL_RESIZABLE='0')
        env.pop('RECOL_VERIFY', None)
        if verify:
            env['RECOL_VERIFY'] = verify
        if original:
            env['RECOL_ORIGINAL'] = ','.join(original)
        limit = 900
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('%s: the game did not finish within %d s: killed' % (name, limit))
        saved = os.path.join(copy, 'COLONY%02d.SAV' % SAVE_SLOT)
        data = open(saved, 'rb').read() if os.path.exists(saved) else None
        if os.environ.get('RECOL_KEEP'):
            keep = os.path.join(os.environ['RECOL_KEEP'], name)
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    return result.returncode, report, data


os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
passes = [('', os.environ['RECOL_VERIFY'])] if os.environ.get('RECOL_VERIFY') else \
    [('', 'all'), ('-callers-unchecked', 'all,' + ','.join('-' + n for n in CALLERS))]
returncode, differing, verified = 0, [], []
chosen = os.environ.get('RECOL_GAMES', ','.join(GAMES) + ',compare').split(',')
for name, lines in GAMES.items():
    if name not in chosen:
        continue
    for suffix, verify in passes:
        code, report, _ = run(name + suffix, lines, verify)
        differing += ['%s%s: %s' % (name, suffix, l) for l in report if l.startswith('verify ')]
        verified += ['%s%s: %s' % (name, suffix, l) for l in report if l.startswith('verified')]
        returncode = returncode or code
# The save file written by the replacements and by the originals.
if 'compare' in chosen:
    code_c, _, saved_c = run('newworld-replacements', GAMES['newworld'], None)
    code_o, _, saved_o = run('newworld-originals', GAMES['newworld'], None, SAVING)
    returncode = returncode or code_c or code_o
if 'compare' not in chosen:
    pass
elif saved_c is None or saved_o is None:
    differing.append('save file: COLONY%02d.SAV not written (%s)' % (
        SAVE_SLOT, 'replacements' if saved_c is None else 'originals'))
elif saved_c != saved_o:
    first = next(i for i in range(min(len(saved_c), len(saved_o))) if saved_c[i] != saved_o[i]) \
        if saved_c[:min(len(saved_c), len(saved_o))] != saved_o[:min(len(saved_c), len(saved_o))] else min(len(saved_c), len(saved_o))
    differing.append('save file: COLONY%02d.SAV differs (%d and %d bytes, from byte %d)' % (
        SAVE_SLOT, len(saved_c), len(saved_o), first))
else:
    verified.append('save file: COLONY%02d.SAV the same with the replacements and the originals (%d bytes)' % (
        SAVE_SLOT, len(saved_c)))
print('\n'.join(differing[:100] + verified))
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
