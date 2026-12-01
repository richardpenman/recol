"""Check the making of the map (overlay 20), the path finding (overlay 19) and the map view's
drawing steps (overlay 21) against the recompiled originals: verify_mapgen.py GAME_DIR

New games are started to the map with fixed seeds: New Worlds (with other seeds, other maps) and
the map of America, then a few turns are played (the computer players' units find their paths).
The replacements are checked against the originals (RECOL_VERIFY): map_generate as a whole, which
compares the world made, every byte of it, with the original's (from the same state, so from the
same random numbers); then with map_generate and the other callers left unchecked, so that what
they call is checked on its own calls (a call made while another is checked is not checked itself).
One game runs the original map_view_draw_terrain (RECOL_ORIGINAL), whose drawing steps are then
checked on their own calls (the replacement does not call them).
RECOL_KEEP=dir keeps the last game's folder, script and screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

newgame = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
           if not line.startswith('shot')]
newgame = newgame[:newgame.index(next(l for l in newgame if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def turns(count):
    lines = keys('Return', wait=1)
    for turn in range(count):
        lines += keys('Return', 'space', 'space', 'space', 'Return', wait=1)
        lines.append('shot turn%02d\n' % turn)
    return lines


# America: the second choice of the opening menu, then the original map (the first choice), then
# the same questions as a New World.
america = ['wait 6\n'] + keys('Down', wait=1) + newgame[1:2] + ['wait 4\n'] + keys('Return', wait=4) + newgame[2:]

OVERLAY_20 = ['map_generate', 'map_generate_add_landmass', 'map_generate_walk_diagonal', 'map_generate_walk_wide',
              'map_generate_walk_narrow', 'map_generate_plot_land', 'map_generate_try_lake', 'map_generate_river',
              'map_label_regions', 'path_build_coarse_grid', 'path_grid_cell_tile', 'map_compute_site_values',
              'map_generate_villages']
OVERLAY_19 = ['path_local_search', 'path_local_distance', 'path_coarse_search', 'path_coarse_cell_near_tile',
              'path_coarse_cell_find_tile', 'direction_from_delta', 'unit_goto_direction']
TILES = ['map_tile_orthogonal_neighbours_with_flags', 'map_tile_neighbours_with_terrain_bits',
         'map_tile_neighbours_with_raised_terrain', 'map_tile_forest_at_offset', 'map_tile_forest_neighbours',
         'map_tile_neighbour_flags_mask', 'map_tile_count_land_neighbours', 'map_tile_draw_phys0_sprite',
         'map_tile_draw_phys0_sprite_behind', 'map_tile_draw_terrain_sprite', 'map_tile_draw_terrain_sprite_behind',
         'map_tile_draw_neighbour_edges', 'map_view_draw_terrain_tile', 'map_clear_occupant_nations']
# Left unchecked in the second kind of game, so that their callees are checked.
CALLERS = ['map_generate', 'map_generate_add_landmass', 'map_generate_walk_diagonal', 'map_generate_walk_wide',
           'path_build_coarse_grid', 'unit_goto_direction', 'path_coarse_search', 'path_coarse_cell_near_tile',
           'path_local_distance']
CALLEES = 'all,' + ','.join('-' + n for n in CALLERS)

GAMES = [
    ('new world, seed 1', '1', newgame + turns(3), 'all', {}),
    ('new world, seed 1, callees', '1', newgame + turns(2), CALLEES, {}),
    ('new world, seed 7, callees', '7', newgame + turns(1), CALLEES, {}),
    ('new world, seed 12', '12', newgame + turns(2), 'all', {}),
    ('america, seed 3', '3', america + turns(2), 'all', {}),
    ('america, seed 3, callees', '3', america, CALLEES, {}),
    ('new world, seed 5, the original terrain drawing', '5', newgame + turns(1), 'all',
     {'RECOL_ORIGINAL': 'map_view_draw_terrain'}),
]

total = 0
failed = False
seen = {}
for title, seed, lines, verify, extra in GAMES:
    lines = lines + ['shot end\n', 'quit\n']
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
        copy = os.path.join(work, 'game')
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED=seed, RECOL_VCLOCK='1',
                   RECOL_SCRIPT=script, RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen')
        env.update(extra)
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=900)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('%s: the game did not finish within 900 s: killed' % title)
        if os.environ.get('RECOL_KEEP'):
            shutil.rmtree(os.environ['RECOL_KEEP'], ignore_errors=True)
            shutil.copytree(work, os.environ['RECOL_KEEP'])
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing = [l for l in report if l.startswith('verify ')]
    ours = [l for l in report if l.startswith('verified ') and l.split()[1].rstrip(':') in OVERLAY_20 + OVERLAY_19 + TILES]
    for line in ours:
        name, checked = line.split()[1].rstrip(':'), int(line.split()[2])
        seen[name] = seen.get(name, 0) + checked
    print('== %s: exit code %d, %d differing calls' % (title, result.returncode, len(differing)))
    print('\n'.join(ours))
    if differing:
        print('\n'.join(differing[:20]))
    total += len(differing)
    failed |= bool(differing) or result.returncode != 0
missing = [n for n in OVERLAY_20 + OVERLAY_19 + TILES if not seen.get(n)]
if missing:
    print('never checked: %s' % ' '.join(missing))
print('exit code %d, %d differing calls' % (1 if failed else 0, total))
sys.exit(1 if failed else 0)
