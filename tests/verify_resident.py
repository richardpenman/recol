"""Exercise the resident code's hardware and support routines (timer.c, vga.c, mouse.c, keyboard.c,
strings.c, files.c, sound_driver.c, madspack_fab.c, system.c, sort.c, surface_tools.c and the
sprites drawn behind in draw.c) checked against the recompiled originals, each on its own calls:
only they are checked (RECOL_VERIFY lists them), so that their callers, being unchecked, do not
hide them. At 320x200: verify_resident.py GAME_DIR

A new game (England, the defaults, a fixed seed): the mouse moved over the map (the pointer the
game draws, erased and drawn again by the driver's callback), the caravel sails for Europe at
once; in London goods and a unit are dragged (the pointer's images), the ship sails back; the
game is saved and loaded back from the GAME menu; then Exit to DOS (the timer and the
sound driver shut down). Played twice: with the routines checked, then with those that call others
unchecked (CALLERS), so that what they call is checked on its own calls. The routines never checked are listed (several have no callers left in the game, or
only in cases the game does not reach: the FAB decoders, XMS, the temporary files).
RECOL_KEEP=dir keeps the game folder, the script and its screenshots in dir."""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
game = sys.argv[1]

ROUTINES = '''
palette_cycle_reset palette_cycle_step palette_area_save palette_set palette_write_range wait_vertical_retrace
video_set_mode vga_pixel_address bios_set_display_adapter
timer_interrupt timer_install timer_uninstall timer_set_sound_driver timer_set_callback timer_set_divisor
clock_ticks bios_timer_ticks timer_ticks
mouse_driver_callback mouse_event_handler mouse_pointer_redraw mouse_pointer_erase mouse_pointer_erase_vga
mouse_pointer_draw mouse_pointer_draw_vga mouse_pointer_hide_if_in_area screen_show_merge_pointer
mouse_pointer_show screen_show_copy_rows mouse_within_bounds mouse_pointer_set_image
mouse_pointer_set_image_centred screen_show_init
bios_key_available key_available key_read keys_discard key_alt_to_letter
string_cut_at_newline string_append_newline string_trim string_trim_right string_parse_number string_parse_hex
string_parse_binary file_name_add_default_extension file_name_set_extension file_path_directory file_path_join
file_read_far_block game_file_test_open file_read_string file_write_string surface_area_write_temp_file
surface_area_read_temp_file console_write_line stack_clear_unused stack_measure_unused
surface_replace_color font_text_width sprite_scaled_rectangle sprite_draw_behind sprite_draw_scaled_behind
sort_keys_with_bytes sort_byte_keys_with_bytes
sound_driver_load sound_driver_link sound_driver_unload sound_driver_no_entry sound_driver_unlink
sound_driver_linked sound_driver_init sound_driver_command sound_driver_shutdown sound_driver_tick
sound_driver_service sound_card_driver_letter sound_card_index
madspack_read_memory madspack_write_memory madspack_read_file madspack_write_file madspack_init_methods
madspack_fab_decode_streams madspack_fab_refill_input madspack_fab_flush_output madspack_fab_decode_to_memory
madspack_fab_refill_input_2 madspack_fab_decode_memory
xms_initialize xms_largest_upper_block xms_allocate_upper_block xms_free_upper_block
'''.split()

lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
         if not line.startswith('shot')]
lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def drag(x0, y0, x1, y1, wait=3):
    return ['press %d %d\nwait 0.5\n' % (x0, y0), 'move %d %d\nwait 0.5\n' % ((x0 + x1) // 2, (y0 + y1) // 2),
            'release %d %d\nwait %s\n' % (x1, y1, wait)]


def click(x, y, wait=2):
    return ['click %d %d\nwait %s\n' % (x, y, wait)]


def shot(name):
    return ['shot %s\n' % name]


def game_menu(y):
    """The GAME menu pulled down by a click on its name, an option clicked (Save Game 63, Load Game
    71)."""
    return ['click 20 3\nwait 1.5\n', 'click 40 %d\nwait 3\n' % y]


# The captain's advice; the mouse moved over the map; the caravel sails for Europe (as in
# verify_europe.py: its screen's places).
lines += keys('Return', wait=3)
for x, y in [(40, 40), (120, 90), (200, 150), (5, 5), (315, 195), (100, 100)]:
    lines.append('move %d %d\nwait 1\n' % (x, y))
lines += shot('map') + keys('Right', wait=2) + keys('Return', 'Return', 'Return', wait=3) + shot('europe')
TRADE_GOODS, HOLD_1, SILVER, DOCK_UNIT, SHIP, BOUND = (257, 190), (153, 170), (143, 190), (238, 145), (150, 153), \
    (107, 150)
for x, y in [(30, 190), DOCK_UNIT, SHIP, BOUND, HOLD_1]:
    lines.append('move %d %d\nwait 1\n' % (x, y))
lines += drag(*TRADE_GOODS, *HOLD_1) + keys('Return', wait=2)
lines += drag(*HOLD_1, *SILVER) + keys('Return', wait=2)
lines += drag(*DOCK_UNIT, *SHIP)
lines += drag(*SHIP, *BOUND) + shot('sail') + keys('Return', wait=3)
# Saved into the fourth slot, loaded back.
lines += game_menu(63) + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4) + shot('saved')
lines += keys('Return', wait=2)
lines += game_menu(71) + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=6) + shot('loaded')
lines += keys('Return', wait=3)
for x, y in [(60, 60), (160, 100)]:
    lines.append('move %d %d\nwait 1\n' % (x, y))
# Exit to DOS (the GAME menu's last option, yes): the timer and the sound driver shut down.
lines += game_menu(111) + keys('Down', wait=0.5) + shot('exit') + keys('Return', wait=10)
lines.append('quit\n')

# The second pass: these unchecked, so that what they call is checked on its own calls.
CALLERS = '''
timer_interrupt timer_install mouse_driver_callback mouse_event_handler mouse_pointer_erase mouse_pointer_draw
mouse_pointer_hide_if_in_area mouse_pointer_show mouse_pointer_redraw mouse_pointer_set_image
mouse_pointer_set_image_centred string_trim string_parse_number sound_driver_unload xms_initialize
madspack_fab_decode_streams madspack_fab_decode_to_memory palette_cycle_step
'''.split()

os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
passes = [os.environ['RECOL_VERIFY']] if os.environ.get('RECOL_VERIFY') else \
    [','.join(ROUTINES), ','.join(name for name in ROUTINES if name not in CALLERS)]
returncode, differing, verified = 0, [], []
for number, verify in enumerate(passes):
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:   # not /tmp: often small
        copy = os.path.join(work, 'game')      # the game saves into its folder
        shutil.copytree(game, copy)
        script = os.path.join(work, 'script.txt')
        open(script, 'w').writelines(lines)
        env = dict(os.environ, RECOL_FIXES='none', RECOL_VERIFY=verify, RECOL_SEED='1', RECOL_VCLOCK='1', RECOL_SCRIPT=script,
                   RECOL_SHOTS=work, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='offscreen', RECOL_SCREEN='320x200',
                   RECOL_RESIZABLE='0')
        limit = 900
        try:
            result = subprocess.run([os.environ.get('RECOL_BINARY', os.path.join(REPO, 'build', 'recol-independent')), copy],
                                    env=env, stderr=subprocess.PIPE, text=True, errors='replace', timeout=limit)
        except subprocess.TimeoutExpired as expired:
            stderr = expired.stderr.decode('latin-1') if isinstance(expired.stderr, bytes) else expired.stderr or ''
            result = subprocess.CompletedProcess(expired.cmd, -9, stderr=stderr)
            print('the game did not finish within %d s: killed' % limit)
        if os.environ.get('RECOL_KEEP'):
            keep = os.environ['RECOL_KEEP'] + ('-callers-unchecked' if number else '')
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(work, keep)
    report = [l for l in result.stderr.splitlines() if l.startswith('verif')]
    differing += [l for l in report if l.startswith('verify ')]
    verified += ['%s (%s)' % (l, 'callers unchecked' if number else 'all') for l in report
                 if l.startswith('verified ') and ' 0 of ' not in l]
    returncode = returncode or result.returncode
checked = {l.split()[1].rstrip(':') for l in verified}
print('\n'.join(differing[:100] + verified))
print('never checked: %s' % ' '.join(name for name in ROUTINES if name not in checked))
# (the game exits with 108 after Exit to DOS)
returncode = 0 if returncode == 108 else returncode
print('exit code %d, %d differing calls' % (returncode, len(differing)))
sys.exit(1 if differing or returncode else 0)
