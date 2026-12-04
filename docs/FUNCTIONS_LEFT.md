# The functions left

None: every function the recompiler emits (1,333) has a C replacement in `src/game`, registered
with the LIFTED macros, and the standalone build has C for every named function (no stand-ins).
This page records how the last ones were found and written: what the recompiler emitted under
several names, the 182 emitted functions that had no C (34 real functions, 148 that were not
functions), and three entries of `exit` found on the way.

## One function per piece of code

The recompiler used to emit the same code under several names. Since this change it emits each
piece of code once, under one name, and every caller calls that name:

- **Entry stubs** (a far jump to a function as the stub's first instruction: the overlays' jump
  tables that their near calls go through, and `crt_malloc`/`crt_free`, which jump to
  `crt_nmalloc`/`crt_nfree`) are not functions. A call to a stub calls its target, and the
  stub's address goes into `recomp_table` with the target, for calls through pointers. These
  were the 546 `NAME_from_ovlNN[_xxxx]` functions.
- **Spellings of one address**: a function reached through another segment:offset spelling of
  the same linear address is the same function. Its first spelling, met from the program's entry,
  the thunks and `re/entry_points.txt`, is its own. These were the 87 `*_alias` names, plus
  `nation_has_founding_father_2`, `bios_key_available`, `res_0009_0420`, `res_0984_06b4`,
  `ovl07_0000_10ee`, `ovl07_0000_3076`, `ovl07_0000_4fd0`, `ovl07_0000_dce6`, `ovl25_0000_0ec4` and
  `ovl28_0000_046a`. Almost all of them came from Ghidra's function list (`build/decomp/functions.tsv`),
  which spells overlay addresses from the overlay's first segment.
- **Copies**: the same code at another address, whose calls reach the same functions. These are
  `re/names.txt` lines `ADDRESS NAME copy`. The recompiler checks each one (same instructions at
  the same places, calls to the same functions, no jump table, indirect jump or CS-relative data)
  and treats the copy's address like a stub. `tools/lift_table.py` puts the copy's address in the
  independent and standalone builds' tables with the function's C. The six groups:
  `empty_function` (three `retf`: the opening menu's hook, overlay 16's and overlay 25's),
  `screen_clear` (overlay 22's `screen_clear_and_show`), `status_show_and_draw` (the map's,
  the colony screen's and Europe's status line), `screen_restore_background`,
  `status_show_message_label` and `status_append_message_label` (the colony screen's and
  Europe's).
- **No Ghidra seeds**: the recompiler no longer reads `build/decomp/functions.tsv`, so the
  output no longer depends on whether `make decomp` was run. The 57 named functions that only
  Ghidra's list reached (nothing in the program calls them by address; C replaces them) are in
  `re/entry_points.txt`.

| (VICEROY.EXE, GOG 3.0) | before (607506f) | one name each | all in C |
|---|---|---|---|
| functions emitted (with `build/decomp/functions.tsv`) | 2,124 | 1,331 | 1,334 |
| functions emitted (without it) | 1,758 | 1,331 | 1,334 |
| distinct names | 2,124 | 1,331 | 1,334 |
| entry stubs emitted as functions (`_from_ovlNN`, `crt_malloc`, `crt_free`) | 548 | 0 | 0 |
| `_alias` and other second spellings of one address | 169 | 0 | 0 |
| copies emitted as separate functions | 9 | 0 | 0 |
| addresses that are only table entries (stubs, copies) | 0 | 487 | 487 |
| names in `re/names.txt` | 1,404 | 1,331 (+9 copy lines) | 1,334 (+9 copy lines) |
| LIFTED registrations in `src/game` | 1,341 | 1,297 | 1,334 |

("All in C": the 34 real functions below and the three other entries of `exit`; the three are
the 1,334 - 1,331.)

Since then one has gone: `aux_surface_plot` (0984:0040, a pixel on the surface record at DS:0360),
which nothing in the program reaches, by a call, a jump or a pointer: it was in
`re/entry_points.txt` only because Ghidra's list had it. Its C had no callers either
(docs/RENDERER.md), so its name, its entry point and its C were removed: 1,333 functions.

The remaining single-`ljmp` functions are `sound_driver_init`, `sound_driver_shutdown`,
`sound_driver_tick` and `sound_driver_service`: their far jumps are patched at run time to point
into the loaded sound driver, so they are code of their own, not stubs.

## The 182 functions without C

An audit at 607506f listed 182 emitted functions without a C replacement. Each was checked against the
code that the recompiler reaches from the program's entry, the thunks and `re/entry_points.txt`.
The recompiler emits each function's instructions, so linear addresses show whether an entry
falls on another function's instruction, in the middle of one, or outside the code. The
callers come from the recompiler's call graph.

| class | count |
|---|---|
| (a) real function, run in the recompiled and independent builds | 17 |
| (b) real function, only called by originals that C replaces | 17 |
| (c) not a function | 148 |

None of the 148 is emitted now. The 34 real ones have names (26 of them were unnamed) and C
(below: "In C").

### (a) Real, reached at run time (17)

The C library's start, end, `execv` and run-time errors.

| address | name | what | reached from |
|---|---|---|---|
| 0d1d:0150 | `crt_start` | `_astart`: stack, heap, BSS, then main and exit | the program's entry |
| 0d1d:0248 | `crt_cinit` | `_cinit`: divide error vector, `_C_FILE_INFO`, device flags | `crt_start` |
| 0d1d:128e | `crt_setargv` | `_setargv`: argc/argv from the PSP | `crt_start` |
| 0d1d:1420 | `crt_setenvp` | `_setenvp`: environ | `crt_start` |
| 0d1d:030d | `crt_exit` | `exit`: atexit and library tables, then DOS exit | `crt_start`, `program_chain`, `error_print_message`, `voyage_step` (C) |
| 0d1d:126a | `crt_null_check` | the check of the data segment's start for null pointer writes (R6001) | `crt_exit` |
| 0d1d:0390 | `crt_restore_vectors` | the interrupt vectors put back | `crt_exit`, `crt_dos_exec` |
| 0d1d:0223 | `crt_fatal_error` | `_amsg_exit`: run-time error message and exit 255 (reached by jumps; error path) | `crt_divide_error_handler`, `crt_malloc_or_exit`, `crt_chkstk` (C) |
| 0d1d:1242 | `crt_runtime_error_banner` | "run-time error " (error path) | the run-time error paths |
| 0d1d:149e | `crt_runtime_message_text` | a run-time error's message by number (error path) | `crt_runtime_message_write`, `crt_dos_exec` |
| 0d1d:14c9 | `crt_runtime_message_write` | writes it to stderr (error path) | the run-time error paths |
| 0d1d:0e2c | `crt_execv` | `execv` (OPENING.EXE / CLOSING.EXE in place of this program) | `program_chain` (C) |
| 0d1d:2586 | `crt_spawn_search_path` | the PATH search | `crt_execv` |
| 0d1d:2b32 | `crt_spawn_try_extensions` | .COM/.EXE/.BAT tried | `crt_spawn_search_path` |
| 0d1d:299e | `crt_spawn_file` | the file opened, header read | `crt_spawn_try_extensions` |
| 0d1d:2c8e | `crt_spawn_build_blocks` | the command tail and environment blocks | `crt_spawn_file` |
| 0d1d:2f06 | `crt_dos_exec` | DOS exec (int 21h 4Bxx) | `crt_spawn_file` |

The run-time error functions run only on an error (a stack overflow, no memory at the start, a
division by zero, a null pointer write found at the exit), and `crt_execv` and its chain run only
when the opening choices leave the game.

### (b) Real, only called by originals that C replaces (17)

The C of their callers does the work itself, so these run only when the original runs: under
`RECOL_VERIFY` checks and with `RECOL_ORIGINAL`.

| address | name | what | called by (originals) |
|---|---|---|---|
| 0d1d:0016 | `screen_dissolve_pixels` | the dissolve's pixel copy in pseudo-random order | `screen_dissolve` |
| 0d1d:00ca | `screen_dissolve_calibrate` | pixels per frame measured | `screen_dissolve_pixels` |
| 0d1d:00ff | `screen_dissolve_frame_pixels` | pixels copied during one vertical retrace | `screen_dissolve_calibrate` |
| 0d1d:1d79 | `crt_output_next_word` | printf: the next int argument | `crt_output` |
| 0d1d:1d81 | `crt_output_next_long` | the next long argument | `crt_output` |
| 0d1d:1d8d | `crt_output_next_pointer` | the next pointer (near or far) | `crt_output` |
| 0d1d:1daa | `crt_output_put_char` | a character to the stream (`_flsbuf` when full) | `crt_output_put_chars`, `crt_output_put_repeated` |
| 0d1d:1dd4 | `crt_output_put_chars` | n characters | `crt_output` |
| 0d1d:1df2 | `crt_output_put_repeated` | a character n times (padding) | `crt_output` |
| 0d1d:1e0e | `crt_output_convert_number` | a long's digits in a radix, backwards | `crt_output` |
| 0d1d:20b2 | `crt_write_flush` | write's translated buffer to DOS | `crt_write` |
| 0d1d:2922 | `crt_heap_search` | a free block of the near heap (merging free neighbours) | `crt_nmalloc`, `crt_heap_free_total` |
| 0d1d:221b | `crt_heap_last_block` | the heap's last block | `crt_heap_grow`, `crt_memmax` |
| 0d1d:24c6 | `crt_heap_free_total` | free bytes, largest free block | `crt_memmax` |
| 0d1d:2510 | `crt_heap_room_to_grow` | room left above the heap | `crt_memmax` |
| 0d1d:21ca | `crt_heap_grow_dos_block` | the DOS block resized for the heap (int 21h 4Ah) | `crt_heap_grow` |
| 0d1d:28f1 | `crt_sopen_attribute` | the read-only attribute from the umask | `crt_sopen` |

### Three more: exit's other entries

`exit` (0d1d:030d) shares its code with three entries the recompiler did not emit, because no call
reaches them: `_exit` at 0d1d:0314 (`crt_exit_quick`), which `_amsg_exit` reaches through the near
pointer at `DS:2774`; and `_cexit` at 0d1d:031c (`crt_cexit`) and `_c_exit` at 0d1d:0326
(`crt_cexit_quick`), which nothing reaches (no call, no pointer to them in the program). They are
in `re/entry_points.txt` now, so their originals are emitted for the C to replace.

### In C

All 37 are in C in every build:

- `src/game/crt_start.c`: the start (`crt_start`, the program's entry in every build: the
  recompiled build calls it as `RECOMP_ENTRY`, the independent and standalone builds by its
  address), `crt_setenvp`, `crt_setargv`, `crt_cinit`, the four entries of exit, the null pointer
  check, the vectors put back, `_amsg_exit` and the run-time error messages. It replaces
  `src/game/standalone.c`, whose start-up it took over (the standalone build no longer has C of
  its own: `STANDALONE_FAR` is gone).
- `src/game/crt_spawn.c`: `crt_execv` and its spawning, down to DOS's exec. The loader the
  original copies to the top of memory (from the library's code, at run time) is copied as the
  original copies it, and what it does (DOS's load overlay, 4B03h, its message on failure, the
  new program started) is done in C. The emulated DOS loads no other program, so `program_chain`
  (OPENING.EXE, CLOSING.EXE) ends the program with the library's exec failure message and 255,
  in every build (the standalone build used to end with its own message and 0). `src/dos/dos.c`
  answers the three DOS functions the exec uses that it did not have: 29h (parse a file name:
  left blank), 52h (the list of lists: only the first MCB's segment) and 67h (the handle count).
- `src/game/crt_io.c`: `_output`'s register routines, `write`'s flush, the near heap's search,
  last block, free total, room to grow and growth of the DOS block (`heap_search`, which the C
  allocator uses, is now the register routine itself), sopen's attribute.
- `src/game/screen_effects.c`: the dissolve's routine, its measure of a frame and its
  calibration, which `screen_dissolve`'s C now calls.

How they are checked (`tests/verify_crt.py`, which runs the originals of `_output`, `write`,
`malloc`, `_memmax`, the heap's growth and `sopen` in place of their C, RECOL_ORIGINAL, so that
those originals call the internal routines):

| | checked against the original, 0 differing calls |
|---|---|
| `crt_setenvp`, `crt_cinit`, `crt_null_check`, `crt_restore_vectors` | yes (the start; Exit to DOS) |
| `crt_setargv` | yes, in the recompiled build only (`RECOL_BINARY=build/recol`): its original returns by a far jump to its return address, which the independent build's interpreter would follow into the rest of the original start |
| `crt_heap_search`, `crt_heap_last_block`, `crt_heap_grow_dos_block`, `crt_sopen_attribute` | yes |
| `crt_start`, `crt_exit`, `crt_exit_quick`, `crt_fatal_error` | not checked: they do not return (`crt_start` and `crt_exit` run in every test) |
| `crt_execv`, `crt_spawn_search_path`, `crt_spawn_try_extensions`, `crt_spawn_file`, `crt_dos_exec` | not checked: they end the program; no test chains to another program |
| `crt_spawn_build_blocks` | checked (LIFTED_FAR), but no test reaches it |
| `crt_cexit`, `crt_cexit_quick` | checked, but nothing reaches them |
| `crt_runtime_error_banner`, `crt_runtime_message_text`, `crt_runtime_message_write` | checked, but no test has a run-time error |
| the seven `crt_output_*` | checked, but no test reaches them: `_output` (printf, sprintf) runs only in the game's debugging and cheat-mode texts and when the program fails to start or to chain |
| `crt_write_flush` | checked, but no test reaches it: only text-mode writes use it, the game writes in binary |
| `crt_heap_free_total`, `crt_heap_room_to_grow` | checked, but no test reaches them: only `_memmax` calls them, and nothing in the game calls `_memmax` |
| `screen_dissolve_pixels`, `screen_dissolve_calibrate`, `screen_dissolve_frame_pixels` | not checked: they time the display (as `screen_dissolve` is not checked) |

### status_show_and_draw

`status_show_and_draw` (the map's `map_status_show_now` and its copies in the colony screen and
Europe) is checked only when no status line is visible (or a mouse button is held). In the other
calls `status_show` waits for the clock to take the visible status line away, and the check holds
the interrupts, so the clock does not move: checking them would wait for ever. The colony
screen's and Europe's callers take the status line away first (`status_hide`, or
`status_show_message_label`, which hides it), so all their calls are still checked; the calls that
are not are the map's, where a status line can still be shown.

## The 148 that are not functions

All 148 came from Ghidra's function list: 138 were its seeds and 10 were reached only from those seeds
(`ovl07_0000_2eec`...`ovl07_0000_dce6`, called only from `ovl07_0000_10ee`, itself a
wrong spelling of `selected_unit_move_by`). The table gives what each one is, with the function
that holds it and the entry's distance in bytes from that function's own entry.

The earlier note that "res_0d1d >= 0x3f00 duplicates res_110d" is true (0d1d:3f00 is 110d:0000,
.RTLink's run-time), but none of the 182 is in that range: the recompiler already left .RTLink's
code out.

### (c) 1: another spelling of a function's entry (8)

| emitted as | is |
|---|---|
| `ovl07_0000_10ee` | the entry of `selected_unit_move_by` (the same linear address) |
| `ovl07_0000_3076` | the entry of `byte_add_capped` (the same linear address) |
| `ovl07_0000_4fd0` | the entry of `form_font_height` (the same linear address) |
| `ovl07_0000_dce6` | the entry of `unit_set_ai_goto` (the same linear address) |
| `ovl25_0000_0ec4` | the entry of `command_line_option` (the same linear address) |
| `ovl28_0000_046a` | the entry of `madspack_stream_handle` (the same linear address) |
| `res_0009_0420` | the entry of `text_append_space` (the same linear address) |
| `res_0984_06b4` | the entry of `random_initial_seed` (the same linear address) |

### (c) 2: an entry in the middle of a function, at an instruction (84)

| emitted as | inside (function + bytes from its entry) |
|---|---|
| `ovl01_0000_3b48` | `selected_unit_follow_orders+62` |
| `ovl02_0000_2c5a` | `colony_screen_draw_info_tabs+1e` |
| `ovl02_0000_2c6e` | `colony_screen_draw_info_tabs+32` |
| `ovl02_0000_60d0` | `colony_screen_click_info_panel+1a` |
| `ovl03_0000_0004` | `selected_colony_show_message+4` |
| `ovl04_0000_0006` | `european_nation_select+6` |
| `ovl05_0000_0b70` | `report_continental_congress+4a0` |
| `ovl05_0000_2d76` | `report_score+1d4` |
| `ovl05_0000_2d90` | `report_score+1ee` |
| `ovl05_0000_2da4` | `report_score+202` |
| `ovl05_0000_2db8` | `report_score+216` |
| `ovl06_0000_0004` | `nation_set_founding_father+4` |
| `ovl06_0000_0108` | `nation_count_fathers_in_category+28` |
| `ovl06_0000_05ea` | `nation_add_founding_father+2a8` |
| `ovl06_0000_05fa` | `nation_add_founding_father+2b8` |
| `ovl06_0000_060a` | `nation_add_founding_father+2c8` |
| `ovl06_0000_0654` | `nation_add_founding_father+312` |
| `ovl06_0000_06a6` | `nation_add_founding_father+364` |
| `ovl06_0000_1106` | `tile_capture_rebel_units+d4` |
| `ovl06_0000_14fe` | `ref_land_invasion+5c` |
| `ovl06_0000_1528` | `ref_land_invasion+86` |
| `ovl06_0000_1596` | `ref_land_invasion+f4` |
| `ovl06_0000_1d42` | `foreign_force_arrive+132` |
| `ovl06_0000_2358` | `declaration_of_independence_show+22e` |
| `ovl06_0000_24d6` | `declaration_of_independence_show+3ac` |
| `ovl07_0000_0006` | `unit_try_move_to+6` |
| `ovl07_0000_002c` | `unit_try_move_to+2c` |
| `ovl07_0000_049e` | `unit_try_move_to+49e` |
| `ovl07_0000_2eec` | `nation_advance_voyages+b2` |
| `ovl07_0000_2f46` | `nation_advance_voyages+10c` |
| `ovl07_0000_2f64` | `nation_advance_voyages+12a` |
| `ovl08_0000_051a` | `unit_work_plow+374` |
| `ovl08_0000_06b6` | `unit_work_road+190` |
| `ovl08_0000_0762` | `unit_work_road+23c` |
| `ovl08_0000_076b` | `unit_work_road+245` |
| `ovl16_0000_31ea` | `unit_attack+16dc` |
| `ovl16_0000_36fe` | `unit_attack+1bf0` |
| `ovl20_0000_0040` | `map_label_regions+40` |
| `ovl20_0000_009c` | `map_label_regions+9c` |
| `ovl20_0000_0214` | `map_label_regions+214` |
| `ovl20_0000_021c` | `map_label_regions+21c` |
| `ovl20_0000_022e` | `map_label_regions+22e` |
| `ovl20_0000_02a8` | `map_label_regions+2a8` |
| `ovl20_0000_03e4` | `path_build_coarse_grid+c` |
| `ovl20_0000_06cd` | `map_compute_site_values+11` |
| `ovl20_0000_08c0` | `map_compute_site_values+204` |
| `ovl20_0000_08cf` | `map_compute_site_values+213` |
| `ovl21_0000_0004` | `minimap_sprite_color+4` |
| `ovl21_0000_0052` | `minimap_terrain_color+1e` |
| `ovl21_0000_00c8` | `minimap_init_colors+60` |
| `ovl21_0000_00ea` | `minimap_centre_on_view+12` |
| `ovl21_0000_0102` | `minimap_centre_on_view+2a` |
| `ovl21_0000_0132` | `minimap_draw_area+1a` |
| `ovl21_0000_0224` | `minimap_draw_area+10c` |
| `ovl21_0000_023c` | `minimap_draw_area+124` |
| `ovl21_0000_0342` | `minimap_draw_area+22a` |
| `ovl21_0000_04bc` | `minimap_redraw+36` |
| `ovl21_0000_10be` | `map_view_layout+92` |
| `ovl25_0000_000a` | `world_options_box_position+a` |
| `ovl25_0000_0246` | `world_options_draw_title+a2` |
| `ovl26_0000_0034` | `menu_bar_create+34` |
| `ovl26_0000_0288` | `menu_bar_create+288` |
| `ovl26_0000_030a` | `menu_bar_create+30a` |
| `ovl26_0000_0840` | `menu_bar_create+840` |
| `ovl26_0000_10ae` | `game_save_dialog+1c4` |
| `ovl26_0000_1238` | `file_choose_dialog+58` |
| `ovl26_0000_12c0` | `file_choose_dialog+e0` |
| `ovl26_0000_1388` | `file_choose_dialog+1a8` |
| `ovl26_0000_13dc` | `file_choose_dialog+1fc` |
| `ovl26_0000_20e2` | `game_load_file+5c2` |
| `ovl26_0000_2778` | `buildings_init+14c` |
| `ovl28_0000_0004` | `madspack_open+4` |
| `ovl30_0000_0004` | `palette_write_timed+4` |
| `ovl31_0000_0006` | `surface_save_area+6` |
| `ovl31_0000_01a0` | `surface_allocate_named+4` |
| `res_0ae7_0032` | `keys_discard+6` |
| `res_0d1d_1264` | `crt_cinit+101c` |
| `res_0d1d_1500` | `crt_remove+6b6` |
| `res_0d1d_1508` | `crt_dos_read+672` |
| `res_0d1d_1515` | `crt_write+-ae9` |
| `res_0d1d_1e3f` | `crt_output+4d1` |
| `res_0d1d_20fc` | `crt_write+fe` |
| `res_0d1d_210a` | `crt_write+10c` |
| `res_0d1d_2526` | `crt_ltoa+1c10` |

### (c) 3: an entry in the middle of an instruction: bytes decoded out of step (42)

| emitted as | inside (function + bytes from its entry) |
|---|---|
| `ovl02_0000_2c50` | `colony_screen_draw_info_tabs+12` |
| `ovl03_0000_00f2` | `selected_colony_show_message+f1` |
| `ovl03_0000_0442` | `selected_colony_fire_on_ships+4b` |
| `ovl05_0000_0092` | `report_draw_ok_button+7` |
| `ovl05_0000_14a8` | `report_economic_colony_goods_title+6d` |
| `ovl05_0000_2d72` | `report_score+1cc` |
| `ovl05_0000_2d7c` | `report_score+1d9` |
| `ovl05_0000_2d81` | `report_score+1dc` |
| `ovl06_0000_10f0` | `tile_capture_rebel_units+bc` |
| `ovl06_0000_2244` | `declaration_of_independence_show+117` |
| `ovl06_0000_2424` | `declaration_of_independence_show+2f9` |
| `ovl06_0000_2564` | `nation_declare_independence+1d` |
| `ovl07_0000_00d0` | `unit_try_move_to+cf` |
| `ovl07_0000_2f00` | `nation_advance_voyages+c5` |
| `ovl07_0000_2f0a` | `nation_advance_voyages+ce` |
| `ovl07_0000_2f14` | `nation_advance_voyages+d8` |
| `ovl07_0000_2f19` | `nation_advance_voyages+dd` |
| `ovl08_0000_007a` | `nation_next_colony_name+78` |
| `ovl08_0000_0346` | `unit_work_plow+19f` |
| `ovl12_0000_4062` | `unit_demand_tribute+240` |
| `ovl15_0000_0662` | `unit_meet_tribe+433` |
| `ovl21_0000_00c0` | `minimap_init_colors+57` |
| `ovl21_0000_03f6` | `minimap_redraw_area+94` |
| `ovl21_0000_0d6c` | `map_view_draw_units+7f` |
| `ovl21_0000_10ae` | `map_view_layout+81` |
| `ovl22_0000_0062` | `pedia_allocate_entries+9` |
| `ovl23_0000_02de` | `message_load_portrait+1c4` |
| `ovl25_0000_025a` | `world_options_draw_title+b5` |
| `ovl26_0000_1380` | `file_choose_dialog+19e` |
| `ovl26_0000_1418` | `message_style_set_game+32` |
| `ovl26_0000_144c` | `message_style_set_opening+1e` |
| `ovl26_0000_1770` | `game_save_file+305` |
| `ovl26_0000_2324` | `new_game_choose_settings+95` |
| `ovl26_0000_2758` | `buildings_init+12b` |
| `ovl26_0000_2d28` | `names_load+3d4` |
| `ovl26_0000_2d46` | `names_load+3f4` |
| `ovl27_0000_0002` | `sprite_arena_reset+0` |
| `ovl28_0000_000c` | `madspack_open+b` |
| `ovl30_0000_00e2` | `palette_measure_speed+75` |
| `ovl31_0000_000e` | `surface_save_area+c` |
| `ovl31_0000_0118` | `surface_restore_area+58` |
| `ovl31_0000_0182` | `surface_allocate+1f` |

### (c) 4: data decoded as code (14)

In the data segment (DGROUP, image segment 1B5A: the program's strings and tables): `res_1b5a_1fc0`, `res_1b5a_30ce`, `res_1b5a_3130`, `res_1b5a_3145`, `res_1b5a_4965`, `res_1b5a_9825`, `res_1b5a_982f`, `res_1b5a_985c`, `res_1b5a_988e`, `res_1b5a_9893`, `res_1b5a_98b6`, `res_1b5a_9933`, `res_1b5a_9951`, `res_1b5a_995b`.
