# Native signatures

Every function of the program has C in `src/game` (docs/FUNCTIONS_LEFT.md), but most of it still
keeps the original's calling convention: an entry `void NAME(void)` that reads its arguments from
the emulated stack (`arg_far(n)`), returns in the emulated registers (`AX`, `DX:AX`), and calls the
other functions through the emulated machine (`CALLF(NAME, ...)`, `call_far_function`, ...): each
such call pushes the arguments on the emulated stack and runs the callee's entry. This page is the
plan for giving the functions typed C signatures and direct C calls, function by function, without
losing the check of each function against the original (`RECOL_VERIFY`), and without changing what
the program does: the game's data stays in the emulated memory where it is; only the calling
convention changes.

## The scheme

A converted function is written with its C signature, marked with the kind of entry it had
(`src/game/lift.h`):

```c
/* The tile's terrain type: ocean off the map. */
NATIVE_FAR uint16_t map_terrain_type_native(int16_t x, int16_t y)
{
    return is_inner_tile(x, y) ? terrain_type(tile_byte(MAP_TERRAIN_LAYER, x, y)) : TERRAIN_OCEAN;
}
```

`NATIVE_FAR`, `NATIVE_NEAR`, `NATIVE_FAR_UNCHECKED` and `NATIVE_NEAR_UNCHECKED` expand to nothing:
they mark the definitions for `tools/native_glue.py`, which makes from them (the Makefile runs it
when a file of `src/game` changes; both files are committed, generated, not to be edited):

- **the entry** `NAME`, in `src/game/native_adapters.c`: the `LIFTED_` macro of its kind, as
  before, whose body reads the arguments from the emulated stack, calls `NAME_native` and puts the
  result where the original puts it, saying what the check compares (`native_result_word`,
  `_byte`, `_long`, `_far`, `_void`). It is what the original's code calls (the recompiled
  originals, the interpreted code, calls through pointers and tables);

  ```c
  LIFTED_FAR(map_terrain_type) /* uint16_t map_terrain_type_native(int16_t x, int16_t y) */
  {
      native_result_word(map_terrain_type_native((int16_t)arg_far(0), (int16_t)arg_far(1)));
  }
  ```

- **the call** `c_NAME`, in `src/game/native.h` (with the prototype of `NAME_native`): what C
  callers call, `c_map_terrain_type(x, y)` in place of `CALLF(map_terrain_type, U16(x), U16(y))`.

So a function has three names: `NAME_native` (its C), `NAME` (its entry, the name of
`re/names.txt`, which the recompiler, `tools/lift_table.py` and the address tables use) and
`c_NAME` (the typed call).

The types: arguments `int16_t`, `uint16_t` (a word; a near pointer is a `uint16_t`), `int32_t`,
`uint32_t` (two words, the low first), `FarPointer` (offset, then segment) and `Surface` (a
surface record passed by value: its four words, height, width, the pixels' offset and segment;
`surface_record(DS, record)` or `surface_words(...)` make one); results `void`, `int16_t`,
`uint16_t`, `int8_t`, `uint8_t` (a `char`: the check compares AL only), `int32_t`, `uint32_t`
(DX:AX) and `FarPointer` (DX:AX). The signature is on one line; `native_glue.py` refuses a
`NATIVE_` line it does not understand.

### Arguments in registers

The program's assembly routines take their first arguments in registers (and many remove their
stack arguments themselves, `retf n`). Their kind names the registers, in the order of the first
parameters; the others are on the stack:

```c
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t fill_rectangle_native(int16_t x, int16_t y, int16_t width,
                                                               uint16_t colour, int16_t height, Surface surface)
NATIVE_FAR_REGISTERS(AX) uint16_t key_alt_to_letter_native(uint16_t key)
NATIVE_FAR_POPPING() int32_t crt_long_divide_native(int32_t dividend, int32_t divisor)
```

`_REGISTERS(...)`: the caller removes the stack arguments (entry `LIFTED_FAR`); `_POPPING(...)`:
the function does (entry `LIFTED_FAR_POPPING(name, n)`, n the stack arguments' bytes), with no
register or more. (`NATIVE_NEAR_...` and `..._UNCHECKED_...` likewise; `NATIVE_NEAR_UNCHECKED_POPPING`
has the entry `LIFTED_NEAR_UNCHECKED_POPPING(name, n)`, for `error_print_message`.) The registers are AX, BX,
CX, DX, SI and DI; a `uint8_t` one is its low byte only (AL...), for the callers that set only
that. The entry reads the registers into the parameters; `c_NAME` sets them (as the original's
callers did) before it calls `NAME_native` or the entry, so the registers are as before in both
paths. `native_callers.py` takes the register assignments just before such a call as its
arguments (the call a statement of its own, an assignment, a return or a `for` loop's first
clause, with a 16-bit cast or not); a call inside a larger expression is rewritten by hand.

A far pointer result the original leaves in ES:DI rather than DX:AX is marked after the kind:

```c
NATIVE_FAR_REGISTERS(CX, DX) NATIVE_RESULT(ES, DI) FarPointer vga_pixel_address_native(uint16_t x, uint16_t y)
```

(the entry puts it in ES:DI with `native_result_far_in`, and the check compares AX, which the
original leaves as it was, and DI as always; `c_NAME` sets ES:DI as the entry does.)

### Checked on some calls only

A function whose entry was `LIFTED_FAR_CHECKED_WHEN(name, condition)` names a function of its
file that gives the condition, `int when(void)`:

```c
static long clock_ticks_calls;
int clock_ticks_checked(void) { return ++clock_ticks_calls <= 4000; }
NATIVE_FAR_CHECKED_WHEN(clock_ticks_checked) uint32_t clock_ticks_native(void)
```

The entry is `LIFTED_FAR_CHECKED_WHEN(clock_ticks, clock_ticks_checked())` as before: the
condition is evaluated at the entry, where `arg_far` reads the call's arguments, so a condition on
the arguments works too. `c_NAME` routes the call to the entry whenever `RECOL_VERIFY` names the
function (the entry then checks the calls the condition picks and runs the others unchecked), so
the calls checked are the same as before.

The registers of the first arguments follow the condition's function, and `_POPPING` marks one
that removes its stack arguments itself (the entry `LIFTED_FAR_CHECKED_WHEN_POPPING(name, n,
when())`); the condition can read the registers, as the entry has them:

```c
int unit_goto_direction_checked(void) { return !goto_reported((int16_t)AX); }
NATIVE_FAR_CHECKED_WHEN(unit_goto_direction_checked, AX) int16_t unit_goto_direction_native(int16_t unit)
NATIVE_FAR_CHECKED_WHEN_POPPING(path_coarse_search_checked, AX, DX, BX) uint16_t path_coarse_search_native(int16_t x, int16_t y, int16_t to_x, int16_t to_y)
```

A function that was `LIFTED_FAR_UNCHECKED` and checked itself with `check_unless_asking` on the
calls that ask nothing (`report_score`, `score_show_exploits`) is `NATIVE_FAR_CHECKED_WHEN` with
that condition. The condition may simulate the call to know whether it would ask: it runs at the
entry, before the check, on the arguments there, and puts back what it changed (the data and the
arguments in the frame), as `check_unless_asking`'s argument did. So `europe_screen_market.c`'s
`european_market_adjust_prices_checked` runs the price changes with `simulate` set and restores
the prices, volumes and selling prices; `nation_change_tax_rate_checked` works out the change
(which the original keeps in its argument) and puts the rate and the argument back:

```c
int nation_change_tax_rate_checked(void)
{
    return !(tax_rate_change() != 0 && europe_nation_is_human());
}
NATIVE_FAR_CHECKED_WHEN(nation_change_tax_rate_checked) void nation_change_tax_rate_native(uint16_t section, int16_t change_asked)
```

### A result on some paths only

A function whose original returns a value on some paths and leaves AX as it was on others (the
entry said `return_nothing()` on those, so the check compared no result there) is marked after its
kind:

```c
NATIVE_FAR_CHECKED_WHEN(unit_attack_checked) NATIVE_RESULT_SOMETIMES int16_t unit_attack_native(...)
{
    ...
    return (int16_t)last_result;            /* a result: compared */
done:
    SP = saved;
    return native_no_result(AX);            /* none: AX as it was, not compared */
}
```

`native_no_result(AX)` sets a flag (`native_result_omitted`, `lift.c`) and returns AX unchanged;
the entry then says void for that call (`native_result_void`), word otherwise; `c_NAME` clears the
flag after the direct call and sets AX to the value returned, which is AX as it was. A 16-bit
result only.

An uninitialised local the original returns on one path is returned as it is: its word below the
call's frame, which `c_NAME` makes as the original's call did (`unit_load_cargo` returns its
`[bp - 2]`, `RW(SS, SP - 4)` at the entry, when all the goods went into holds in use; as
`selected_colony_load_unit` does). The check then compares it as before on the other paths, and on
that one too (the original reads the same word).

A native function may still use the call's frame on the emulated stack, which `c_NAME` makes as
the original's call did (`SP` is the same in both paths): the uninitialised words below it, and
the arguments some functions write back in place where no caller reads them again (the clipped
height of `fill_rectangle`, the top row of `sprite_draw_scaled`, the magnitudes of
`crt_long_divide`, the mode pointer of `crt_openfile`), each with a comment.

### What `c_NAME` does

```c
static inline uint16_t c_map_terrain_type(int16_t x, int16_t y)
{
    uint16_t sp = SP;
    PUSH((uint16_t)y);                  /* the original's call, on the emulated stack */
    PUSH((uint16_t)x);
    NATIVE_RETURN_ADDRESS_FAR();
    static int routed = -1;
    uint16_t result;
    if (NATIVE_ROUTED(&routed, map_terrain_type)) {   /* RECOL_VERIFY or RECOL_ORIGINAL names it */
        map_terrain_type();             /* through the entry: checked, or the original runs */
        result = AX;
    } else {
        LIFT_POLL();
        result = map_terrain_type_native(x, y);       /* the direct call */
        AX = (uint16_t)result;
    }
    SP = sp;
    return result;
}
```

1. **The frame.** It pushes the arguments and a zero return address on the emulated stack as the
   original's call did (as `call_far_function` did), and the function runs with `SP` where its
   entry would have it. The emulated stack is still where the functions keep the locals they pass
   by address and where the original's frames are (`frame_enter_saving`): a callee that still uses
   it finds it as before, and the words below `SP` (which some functions read uninitialised, as
   the original does: `colonies.c`, `units.c`, `draw.c`) hold what they held. This costs a few
   word writes per call; it goes when no function reads the stack below `SP` any more (the locals
   in C variables), with a `NATIVE_` option per function.
2. **The routing.** When `RECOL_VERIFY` names the function (`all`, a list, `all,-name`) or
   `RECOL_ORIGINAL` does, the call goes through the entry `NAME`, exactly as the call through the
   machine did: the entry checks it against the original, or runs the original. Otherwise it calls
   `NAME_native` directly. (The `_UNCHECKED` kinds route only for `RECOL_ORIGINAL`.) In the
   standalone build the routing is compiled out (`NATIVE_ROUTED` is 0).
3. **The poll.** `LIFT_POLL()` as the entry does, so that the host's events and the screen are
   looked at on the same calls as before.
4. **The result** is also left in `AX` (`DX:AX`), as the entry leaves it, for the callers that
   still read the registers after a call. Registers the original leaves set besides the result,
   which a few entries set on purpose (`clamp` leaves the value in DX too, `map_distance_max` in
   CX), are set by `NAME_native` itself, with a comment.

### How the check still works

`RECOL_VERIFY` checks the entries, as before (`lift_verify_call`, `src/game/lift.c`): the original
(recompiled, or interpreted in the independent build) and the replacement run from the same state
and the registers the callers can see and the memory are compared. The replacement is now the
generated adapter, which runs `NAME_native`; so each call checks the adapter (the arguments read
and the result written) and the C.

Every call reaches the entry when the function is checked: the original's calls (by address), and
the C callers' through `c_NAME`'s routing, with the stack as the call through the machine had it.
Under `RECOL_VERIFY=all` the program makes the same calls, in the same way, as before the
conversion; the summary (`verified NAME: x of y calls`) counts the same calls. Within a checked
call the nested calls are not checked (the memory snapshots are in use), as before; with
`RECOL_VERIFY=all,-caller` they are checked on their own. `RECOL_ORIGINAL=NAME` runs the original
for every call too.

The adapters say exactly what they return (`native_result_*` sets all of `lift_result_long`,
`_byte` and `_void`), so what a nested call said of its own result no longer leaks into its
caller's check.

Without `RECOL_VERIFY` and `RECOL_ORIGINAL` (playing), the calls are direct, with the same stack,
the same polls and the same results in the registers: the game plays the same.
`tests/standalone_compare.py` compares the standalone build (direct calls only) with
`build/recol-independent`.

### The three builds

- **`build/recol`** (recompiled): the entries are `LIFTED_` macros in `native_adapters.c`, which
  `tools/recomp/lifted.py` finds as before, so the recompiler still generates each original as
  `orig_NAME`; the recompiled code calls the entries by name. Converting a function does not
  change the set of replaced functions, so it does not make the recompiler run again.
- **`build/recol-independent`**: the same; `tools/lift_table.py` finds the entries in
  `native_adapters.c` and places them at their addresses.
- **`build/recol-standalone`**: `c_NAME` calls `NAME_native` directly (no routing, no
  `orig_NAME`); the entries are still in `standalone_functions` for the calls by address.

The browser, Windows and macOS builds compile the same `src/game` and need nothing more.

## Converting a file

1. Pick the next file (`python tools/native_progress.py --order`, below).
2. For each function: `LIFTED_FAR(NAME) /* int (int x, int y) */` becomes
   `NATIVE_FAR int16_t NAME_native(int16_t x, int16_t y)` (the kind kept: `LIFTED_NEAR` ->
   `NATIVE_NEAR`, `LIFTED_FAR_UNCHECKED` -> `NATIVE_FAR_UNCHECKED`); `arg_far(n)` the parameters;
   `AX = v`, `result_word(v)`, `return_long(v)`, `return_byte(v)` and `return_far_pointer(p)`
   become `return`; `return_nothing()` and `result_none()` go (the type says `void`). A result's type
   is what the check compares: `uint8_t`/`int8_t` for a `char` (`return_byte`), 32-bit or
   `FarPointer` for `return_long`, `void` for `return_nothing`, a 16-bit type otherwise. Keep
   the registers the entry set besides the result (with a comment).
3. Its calls of converted functions become `c_NAME(...)`.
4. `python tools/native_glue.py` (or `make`) writes the glue; `python tools/native_callers.py
   NAME ...` rewrites the callers in all of `src/game` (below).
5. Check: `tests/verify_lifted.py` with both builds ("exit code 0, 0 differing calls"), the
   `tests/verify_*.py` that reach the file, `tests/standalone_compare.py`, `tests/pack_run.py`,
   `tests/pack_paths.py --saves`.

What is left as it is for now (the entry stays a `LIFTED_` macro written by hand): 40 functions, all
of the C library and the machine's routines; the game's code is all native.

- register routines whose results are in the carry flag, SI or CX, or whose state is in
  registers: `crt_io.c`'s near heap (`crt_heap_search`, `crt_heap_last_block`,
  `crt_heap_grow_dos_block`, `crt_heap_grow`), `crt_sopen_attribute`, `crt_write_flush`;
  `madspack_fab.c`'s refill and flush procedures (`madspack_fab_refill_input`, `_refill_input_2`,
  `madspack_fab_flush_output`: their state in DS, SI, DI, BP); `screen_dissolve_frame_pixels` (its
  result in CX);
- routines that work in their caller's frame through BP: `crt_io.c`'s `crt_output_next_word`,
  `_next_long`, `_next_pointer`, `_put_char`, `_put_chars`, `_put_repeated`,
  `_convert_number` and `crt_output` (printf's engine, its arguments a `va_list`), `mouse.c`'s
  `screen_show_merge_pointer` and `screen_show_copy_rows`;
- routines that move or replace the stack: `crt_chkstk`, `crt_setargv`, `crt_start` (the program's
  entry), `crt_spawn.c`'s `crt_dos_exec` (the loader: SS:SP moved, the new program started);
- routines reached by jumps, which return for their caller: `crt_start.c`'s `crt_fatal_error`,
  `mouse.c`'s pointer routines (`mouse_pointer_redraw`, `_erase`, `_draw`, `_show`,
  `_hide_if_in_area`, `_erase_vga`, `_draw_vga`), and those called with the original's return
  address on the mouse handler's own stack (`vga_copy_rows`, `mouse_pointer_compose`:
  `near_call_at`), whose arguments are in AH/AL, DS:SI and ES:DI;
- the variadic `crt_sprintf`, `crt_printf` and `crt_fprintf` (their callers push different counts;
  `crt_sopen` keeps one caller through the machine, `crt_spawn_file`, which passes three words);
- `LIFTED_INTERRUPT`: `timer_interrupt`, `crt_divide_error_handler`, `critical_error_handler`;
- calls that push more words than the signature has: two callers of `random_seed` push a long,
  `reports.h`'s `tiny_width` pushes three words to `tiny_text_width`; they keep calling through
  the machine, which still works (the entry is there).

None of these has a kind that expresses it as it is: each would need its own (a result in the
carry flag or CX, a body that runs in its caller's frame, a variable argument count, an entry
reached by a jump).

Some converted functions still work in the call's frame, which `c_NAME` makes as the original's
call did (each says so in a comment): `widescreen.c`'s entries run the other files' bodies
(`status_panel_*_body`, `picture_load_body`, `form_draw_bar_body`, `message_run_body`,
`screen_dissolve_body`, `woodcut_show_body`), which read their arguments there (and
`picture_load` changes the surface's words in place); `surface_save_area` and
`surface_restore_area` clip their rectangle in place; `madspack_transfer` counts its limit down
in place; `tribe_change_alarm` halves its delta in place; `crt_exit` reads (and changes) its
status there; `first_event_set`, `first_event_seen`, `form_draw_text`, `form_item_pull_down`,
`pedia_draw_cargo_row`, `selected_colony_building_family_slot`, `colony_reveal_area`,
`status_panel_draw_cargo` and `surface_copy_enlarged_dithered` change an argument in place as the
originals do, and so do the fifth slice's `message_add_line` (its text moved past the marks),
`icon_row_draw` (its x), `icon_row_draw_number` (its y), `icon_row_icon_at` (its x, through
`icon_row_spacing`), `icon_rows_draw` (its gap), `unit_set_cargo_type` (its cargo),
`unit_stack_swap` and `unit_stack_sort`; `message_layout`, `message_load`, `saves.c`'s,
`voyages.c`'s, `program_main`, `report_foreign_affairs` and `path_finding.c`'s keep the original's
frame (`frame_enter`, the registers pushed there) and read their arguments in it. In the sixth
slice: `colonies.c`'s `colony_select`, `specialty_or_free_colonist`, the building levels
(`selected_colony_building_level`, `colony_building_level`, `building_top_level`,
`building_base_level`, `selected_colony_highest_level`), `colony_tile_number`, the tile positions
of `selected_colony_tile_worked` and `_set_tile_worked`, `colony_find_nearest`'s region,
`selected_colony_set_colonist_experience`, `_set_colonist_specialty` and `_colonist_icon` change
their arguments in place; `selected_colony_load_unit`, `_unload_unit_hold`,
`_set_colonist_job`, `european_market_sell` and `unit_lose_battle` read the original's
uninitialised words below the frame; `mapview.c`'s drawing entries clip their rectangles in
place, `report_draw_ok_button`, `colony_screen_draw_tile_colonists`, `_draw_building_workers`,
`_draw_building`, `colony_screen_colonist_job_menu`, `ai_colony`'s
`selected_colony_set_wanted_cargo`, `unit_stack_lose_battle`, `hall_of_fame_show`,
`trade_route_edit` and `combat_show_analysis` change and read arguments there; `zoom.c`'s
`unit_draw`, `village_draw` and `colony_draw` set the registers again for the bodies of
`icons.c`, which read them and the frame; and the frame-keeping files (`trade_routes.c`,
`unit_moves.c`, the reports, `unit_actions.c`, `colony_best_tile.c`, `path_finding.c`'s searches)
keep their bodies reading the frame. Functions whose entry left a value in AX that the check
compared (no `return_nothing`) return it (`selected_colony_set_building`'s bit,
`trade_route_select_stop`'s offset, with DX set as the original leaves it, ...); those that did
call `return_nothing` are `void`, the AX they happened to leave dropped. A function whose callers push a word more than it reads takes it as a parameter it
does not read (`tribe_change_alarm`'s `kind`), or the caller pushes it by hand around the call
(`text_file_read_line`'s callers in the colony and Europe screens).

In the seventh slice the functions that change their arguments in place were converted the same
way, the change made in the call's frame (`set_arg_far`) where the original makes it, since no C
caller reads it back: `tribe_select` and `village_select` (an index out of range becomes 0),
`map_offset_within_radius` (the absolute offsets), `terrain_type_shown` (the type),
`unit_stack_find_settler` (the walk's last unit), `unit_load_cargo` (the amount left),
`message_expand_text` (its source advances; it returns what the original leaves in AX, the
destination when the text's last part is not empty), `nation_change_tax_rate` (the change),
`europe_screen_run` (the unit becomes the nation argument), `crt_spawn_build_blocks` (a null envp
becomes environ); and the bodies that read their arguments in the frame where they change them keep
doing so, the parameters unread (`unit_attack`'s attacker, `nations_negotiate`'s and
`unit_meet_tribe`'s unit and direction, `selected_colony_show_message`'s x and y, `map_generate.c`'s
walks). Where the other bodies read an argument once at their start (`frame_int(0)` after
`frame_enter`), they take it as a parameter. An entry that compared AX with
`result_word_keeping_void` (the result compared unless a nested call had said void) returns it and
the check compares it always. Two entries whose original is void, ending with a call whose AX they
left (`ai_unit_turn`, `ai_colony_turn`), are `void`: that AX is no longer compared (as for the
entries that said `return_nothing`). Callers that push a word more than the function reads:
`nation_add_founding_father` and `ai_buy_unit` take it as a parameter they do not read;
`empty_function`'s callers in `combat_attack.c` and `rumours.c` push it by hand around the call.
`independence.c`'s two calls of `unit_stack_total` (which pushed its second argument before
`stack_at`'s call) and `unit_try_move.c`'s calls with the tile's `XY` macro are direct calls now.

### `tools/native_callers.py`

For each converted function (all, or the names given), the calls in `src/game`, `CALLF(NAME, a,
b)`, `CALLF0(NAME)`, `CF(...)`, `call_far_function(NAME, 2, a, b)`, `call_near_function(...)`,
become `c_NAME(a, b)`: a `U16()` or `(uint16_t)` around an argument that is a name or a call is
dropped, two words of a far pointer become `far_pointer(segment, offset)`, the two words of a long
one value (the variable itself when they are its low and high words or its sign).

The call through the machine gave AX, a `uint16_t`; `c_NAME` gives the function's own type. Where
a signed result could change what the caller computes (it is not cast, nor used as a truth value,
masked, stored in 16 bits, passed on as an argument, or compared with a constant from 0 to 0x7fff)
the call is left as `U16(c_NAME(...))` and listed, to look at by hand (most are harmless: drop the
`U16`; a comparison with a variable that may be -1 keeps it). The other references (a call with the
arguments pushed by hand, a macro that hides some arguments, the function's address passed to a
helper) are listed: rewrite them by hand. Then read what follows each call that is a statement:
code that read `AX`/`DX` after it should take the result instead (`far_pointer_result()` after a
`c_` call that returns a `FarPointer`, `(uint32_t)DX << 16 | AX` after one that returns a long).

## The order

Leaves first, by the call graph: a function is converted once what it calls is native, so that
its C makes direct calls only, and its callers' conversion removes the most calls through the
machine. `python tools/native_progress.py --order` lists the files still to convert: first those
whose callees (the functions of `re/names.txt` they name that other files define) are all native,
then by the number of callees still to convert; among equals the most called first. After the
seventh slice all of it is done but for the functions listed above as left for now (the C
library's and the machine's routines, the last rows of `--order`):

| order | files | why |
|---|---|---|
| 1 | `draw.c`, `keyboard.c`, `sound_driver.c`, `ai_goals.c`, `sort.c`, `system.c` | no callees left (done) |
| 2 | `crt.c`, `sound.c`, `crt_io.c`, `timer.c`, `vga.c` | the C library and the machine (done) |
| 3 | `text.c`, `messages.c`, `strings.c`, `mouse.c`, `surface_tools.c`, `madspack_files.c`, `terrain.c`, `game_files.c`, `files.c`, `europe.c`, `ai_settling.c` | the text, the files and the screen's tools (done) |
| 4 | `text_files.c`, `madspack_fab.c`, `madspack_entries.c`, `memory.c`, `errors.c`, `hardware.c`, `crt_start.c`, `status.c`, `input.c`, `screen.c`, `tribes.c`, `widescreen.c`, `sprites.c`, `forms.c`, the pedia's files, ... | no callees left or one or two (done) |
| 5 | `message_boxes.c`, `icons.c`, `map_cursor.c`, `units.c`, `combat_rewards.c`, `voyages.c`, `saves.c`, `europe_screen_draw.c`, `colonies.c`, `unit_moves.c`, `trade_routes.c`, `mapview.c`, `zoom.c`, ... | the game's records (done) |
| 6 | the screens (`colony_screen*.c`, `europe_screen_input.c`, `europe_screen_market.c`), the AI's turns (`ai_turn.c`, `ai_colony_plan.c`, ...), `independence.c`, `colony_turn.c`, `natives.c`, `fathers.c`, `map_generate.c`, `start.c`, `game_loop.c` | the callers at the top, last (done) |
| 7 | `crt_io.c`, `mouse.c`, `madspack_fab.c`, `crt_start.c`, `crt_spawn.c`'s `crt_dos_exec`, the interrupts | the routines left for now (above) |

The files with the most emulated-register and stack references (`mouse.c`, `crt_io.c`,
`madspack_fab.c`, `message_boxes.c`, `ai_nation_plan.c`) are register routines or keep the
original's frames: their conversion is also the work of moving their locals into C variables,
which the frame (above) makes safe to do one function at a time.

## Progress

`python tools/native_progress.py` counts, in the hand-written C of `src/game` (comments and
strings left out, the generated glue left out):

- **registers**: the emulated registers (`AX` ... `SS`, `AL` ... `DH`, `cpu.x`) and the helpers
  that set a result in them (`return_long`, `result_word`, ...);
- **stack**: the emulated stack (`arg_far`, `frame_arg`, `frame_enter`, `local_word`, `PUSH`,
  `POP`, `RET_FAR`, ...);
- **calls**: the calls through the machine (`CALLF`, `call_far_function`, `cpu_call_far`,
  `RUN_ORIGINAL`, a plain `NAME()` of a function of `re/names.txt`);
- **functions**: the functions converted (`NATIVE_`) and those whose C still takes the machine's
  arguments (a `LIFTED_` macro written by hand);

with the counts at the commit before the first conversion (`1016b74`) and the percentage removed
since. `--files` gives each file's counts. (Macros that hide a reference, such as a file's own
`L(offset)` for `local_int`, count once, at their definition.)

| | before (`1016b74`) | after the first slice | after the second | after the third | after the fourth | after the fifth | after the sixth | after the seventh |
|---|---|---|---|---|---|---|---|---|
| functions native | 0 of 1,334 | 70 (5.2%) | 234 (17.5%) | 369 (27.7%) | 589 (44.2%) | 752 (56.4%) | 1,132 (84.9%) | 1,294 (97.0%) |
| registers | 9,610 | 9,509 (1.1% removed) | 8,934 (7.0% removed) | 8,395 (12.6% removed) | 7,802 (18.8% removed) | 7,313 (23.9% removed) | 6,725 (30.0% removed) | 6,511 (32.2% removed) |
| stack | 8,611 | 8,476 (1.6% removed) | 8,202 (4.7% removed) | 8,004 (7.0% removed) | 7,677 (10.8% removed) | 7,441 (13.6% removed) | 6,931 (19.5% removed) | 6,751 (21.6% removed) |
| calls | 5,852 | 4,898 (16.3% removed) | 4,056 (30.7% removed) | 3,140 (46.3% removed) | 2,413 (58.8% removed) | 1,691 (71.1% removed) | 383 (93.5% removed) | 91 (98.4% removed) |
| all | 24,073 | 22,883 (4.9% removed) | 21,192 (12.0% removed) | 19,539 (18.8% removed) | 17,892 (25.7% removed) | 16,445 (31.7% removed) | 14,039 (41.7% removed) | 13,353 (44.5% removed) |

The first slice: `map.c` (40 of its 42 functions: the map's layers, the tiles' nations, regions
and terrain, the view's layout and clipping), `distances.c` (5), `nations.c` (20 of 22: relations,
names, gold) and `numbers.c` (5: `random_between`, `clamp`, the seeds), and their callers in all of
`src/game` (some 950 calls through the machine became direct C calls).

The second slice (164 functions; some 840 calls through the machine became direct C calls), with
the register kinds and the `Surface` type: `draw.c` (all 26: rectangles, lines, copies, sprites,
terrain tiles, text, the VGA copy), `keyboard.c` (4), `sound_driver.c` (13), `ai_goals.c` (12),
`sort.c` (2), `system.c` (6), `crt.c` (39 of 40: strings, memory, numbers, the long arithmetic),
`sound.c` (6), `crt_io.c` (43 of 66: the files and streams, the near heap's entries), `timer.c` (5
of 9) and `vga.c` (8 of 9). Left in them: `crt_divide_error_handler` and `timer_interrupt`
(interrupts), `clock_ticks`, `bios_timer_ticks` and `timer_ticks` (`LIFTED_FAR_CHECKED_WHEN`),
`vga_pixel_address` (its result in ES:DI), and in `crt_io.c` the register routines with results
in the carry flag or SI (the near heap's, `crt_dos_map_error`, `crt_write_flush`,
`crt_sopen_attribute`, `crt_malloc_or_exit`, `crt_call_far_pointer_table`, `crt_chkstk`), those
that work in their caller's frame (`crt_output_*`, `crt_output`) and the variadic `crt_sprintf`,
`crt_printf` and `crt_fprintf`.

The third slice (135 functions; some 920 calls through the machine became direct C calls), with
`NATIVE_FAR_CHECKED_WHEN` and `NATIVE_RESULT(ES, DI)`: `timer.c` (the three clocks), `vga.c`
(`vga_pixel_address`), `text.c` (all 33: the appending functions, the string table, the tiny and
large texts' widths and drawing), `messages.c` (16 of 17: the message variants, flags, strings and
numbers, the text and number inputs), `mouse.c` (18 of 29: the pointer's hide, show, hold and
release, the hot spot and image, the mouse's state, the driver's callbacks, screen_show's
settings), `terrain.c` (all 14), `strings.c` (all 11), `madspack_files.c` (all 7), `files.c` (7 of
8: the far blocks read, the strings, the temporary files, the console), `ai_settling.c` (7 of 8),
`game_files.c` (5), `europe.c` (5), `crt_io.c` (5 more: `crt_dos_map_error`, `crt_malloc_or_exit`,
`crt_call_far_pointer_table`, `crt_heap_free_total`, `crt_heap_room_to_grow`), `surface_tools.c`
(2) and `screen.c`'s `far_pointer_normalize`. `file_write_far_block` and `file_read_far_block`
take their size's two words in AX and DX (`size_low`, `size_high`), as their callers set them.

The fourth slice (220 functions; some 730 calls through the machine became direct C calls):
`text_files.c` (all 9), `memory.c` (all 17: the blocks, the arenas, the surfaces, the saved
areas), `madspack_fab.c` (8: the three decoders, the four procedures that feed them, the coders'
entries), `madspack_entries.c` (all 4), `errors.c` (4: `error_report` with the database lines, the
warning file and the shutdown), `hardware.c` (all 11), `crt_start.c` (11: the run-time messages,
the exits, the environment, `_cinit`), `status_panel_text.c` (2), `pedia_terrain.c`,
`pedia_jobs.c` (2), `pedia_entries.c` (all 7), `pedia.c` (all 11), `pedia_unit.c`,
`pedia_woodcut.c`'s `woodcut_draw_centred`, `map_layers.c` (all 7), `names.c` (all 5),
`screen.c`'s `screen_show_rectangle`, `status.c` (all 14), `input.c` (all 10), `tribes.c` (all
7), `widescreen.c` (all 17), `sprites.c` (all 6), `new_game_choices.c` (all 12),
`screen_effects.c` (15 of 16), `forms.c` (all 23), `combat_strength.c` (3),
`colony_buildings.c` (4), `menu_bar.c`, `reveal.c` (all 4), `voyage.c` and `overlay_leftovers.c`.
Sizes in DX:AX are two register parameters (`size_low`, `size_high`), as for
`file_read_far_block`; a function whose condition of `LIFTED_FAR_CHECKED_WHEN` was an expression
names a function of its file that evaluates it (`status_wait_checked`, `tribe_change_alarm_checked`,
...).

The fifth slice (163 functions; some 720 calls through the machine became direct C calls), with
`NATIVE_NEAR_UNCHECKED_POPPING`: `message_boxes.c` (all 43: the elements, portraits, text,
drawing, layout and loading; `message_load`'s callers pass the section, file and default choice
in place of AX, BX and DX), `errors.c`'s `error_print_message`, `combat_rewards.c` (all 3),
`icons.c` (all 11), `map_cursor.c` (all 15), `units.c` (61 of 62: the tile lists, the cargo, the
stacks, the units around a tile; all but `unit_load_cargo`), `voyages.c` (all 9), `combat.c`'s
`unit_stack_choose_defender`, `saves.c` (all 9), `program_start.c` (all 4), `path_finding.c` (4
of 7: the coarse cells, `direction_from_delta`, `path_local_distance`), `tutorial.c` and
`reports_foreign.c`. The callers of `units.c`'s register routines (`AX = unit;
call_far_function(unit_next_on_tile, 0)` and the like) pass the unit as an argument.

The sixth slice (380 functions; some 1,300 calls through the machine became direct C calls), with
`NATIVE_FAR_CHECKED_WHEN(when, registers...)` and `NATIVE_FAR_CHECKED_WHEN_POPPING`:
`europe_screen_draw.c` (all 34: the Europe screen's panels, ships, docks, buttons and dragging),
`colonies.c` (all 84: the selected colony's colonists, jobs, tiles, buildings, production and
goods), `unit_moves.c` (all 8), `trade_routes.c` (all 24), `path_finding.c`'s three searches
(the last of the file), `mapview.c` (all 29), `zoom.c` (all 7: the unit, village and colony
drawings, the slide, the click, the zoom), `colony_screen.c` (all 40), `colony_screen_panels.c`
(all 9), `colony_screen_input.c` (all 19), `colony_screen_cargo.c` (3),
`colony_screen_production.c` (3), `colony_screen_jobs.c` (3), `colony_screen_job_menu.c`,
`colony_best_tile.c`, `europe_screen_king.c` (all 11), `europe_screen_market.c` (11 of 15),
`orders.c` (all 12), `orders_menu.c` (3), `options.c` (all 13), `reports.c` (all 7),
`reports_score.c` (all 6), `reports_economy.c`, `reports_labor.c`, `reports_naval.c`,
`reports_colonies.c`, `statistics.c` (all 4), `ai_colony.c` (all 6), `combat_losses.c` (all 4),
`natives_trade.c` (2), `unit_actions.c` (all 9), `diplomacy.c` (all 13), `rumours.c` and
`combat_analysis.c`. The calls of `unit_try_move.c` that passed the tile as its `XY` macro's two
words (`colony_at`, `unit_animate_move`, `unit_explore_rumour`, `unit_check_contacts`) pass x and
y. A call that used the AX a void function left (`map_view_draw_area`'s in `combat_attack.c`,
`map_view_handle_click`'s in `map_input.c`) reads AX after the `c_` call, as before.

The seventh slice (162 functions; some 290 calls through the machine became direct C calls), with
`NATIVE_RESULT_SOMETIMES` and the simulating conditions of `NATIVE_FAR_CHECKED_WHEN`: the blockers
(`nations.c`'s `tribe_select` and `village_select`, `map.c`'s `map_offset_within_radius` and
`terrain_type_shown`, `ai_settling.c`'s `unit_stack_find_settler`, `units.c`'s `unit_load_cargo`,
`messages.c`'s `message_expand_text`, `europe_screen_market.c`'s last 4), then the rest of the
game: `independence.c` (all 21), `fathers.c` (all 13), `natives.c` (all 9), `natives_visit.c` (all
8), `orders_stack.c` (all 4), `unit_trade_routes.c` (all 4), `map_input.c` (all 10),
`diplomacy_negotiations.c`, `diplomacy_meetings.c`, `ai_colony_plan.c`, `ai_nation_plan.c`,
`ai_europe.c`, `ai_unit_plan.c`, `unit_try_move.c`, `combat_attack.c`, `colony_screen_keys.c`,
`ai_turn.c` (all 6, `unit_set_ai_goto` with its registers), `colony_turn.c` (all 14),
`europe_screen_input.c` (all 16), `map_generate.c` (all 13, `path_grid_cell_tile` with its
registers), `start.c` (all 13), `game_loop.c` (all 6) and `crt_spawn.c` (5 of 6: all but
`crt_dos_exec`). The game's code is all native; what is left is the C library's and the machine's
routines (above).
