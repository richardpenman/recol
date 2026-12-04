# The renderer interface

The goal: every pixel the game draws goes through one interface, with the 8-bit 320 x 200 surfaces
as one implementation of it and the HD full-colour layer (docs/HD.md) as another. Normal play then
uses the HD renderer alone; the 8-bit one stays in the test builds, where it is the reference for
the call-by-call checks against the original (`RECOL_VERIFY`).

Before the 8-bit layer can leave normal play, nothing the game decides may depend on the pixels
it drew. This page is the audit of that (what draws, and what reads pixels back), the interface
proposed, how the checks keep working, and where the work stands.

## 1. The drawing primitives

Every function of the program is C (docs/FUNCTIONS_LEFT.md), so "the drawing" is a closed list.
What writes pixels into a surface or the screen:

**The resident primitives** (`src/game/draw.c`; the original's segments 0a4e-0c56, 0101, 0d11).
They take a surface record (height, width, far pointer to the pixels: game.h's `Surface`):

| primitive | what it draws | C callers |
|---|---|---|
| `fill_rectangle`, `surface_fill` | a rectangle (the whole surface) in a colour, clipped | 30 |
| `surface_blit`, `surface_copy_rectangle` | a rectangle copied between surfaces (or within one), unclipped | 22 |
| `surface_blit_tiled` | a rectangle tiled with a pattern surface | 8 |
| `surface_set_pixel` | a pixel (only the map generator, on the map's layers) | 18 (`frame.h`'s `surface_put`) |
| `surface_draw_horizontal_line`, `surface_draw_vertical_line`, `draw_rectangle_outline` | lines and outlines, clipped | 24 |
| `sprite_draw`, `sprite_draw_silhouette` | a sprite of a sprite set (.SS), mirrored by the index's top bit; in one colour | 23 |
| `sprite_draw_scaled` | a sprite reduced to a percentage (source rows and columns left out) | 8 |
| `sprite_draw_behind`, `sprite_draw_scaled_behind` | the same, only over pixels of colour 0 | 2 |
| `terrain_tile_draw` (and `_behind`, `_scaled`, `_scaled_behind`) | a 16 x 16 terrain tile, or sampled at zoom 1-3; only over colour 0 | 6 |
| `font_draw_text` (+ `font_set_colors`) | a string in a font (.FF), its 2-bit pixels in 4 colours | 15 |
| `surface_copy_to_vga` | a rectangle of a surface to the VGA's memory: what is shown (`screen_show_rectangle`, 33 callers) | 1 |

**Other writers of pixels** (each its own routine in the original, or an inlined loop; all of
them draw through the renderer now, section 5):

- `surface_replace_color` (`surface_tools.c`): a colour replaced by another in a rectangle (the
  opening picture's colours, `start.c`).
- `surface_copy_enlarged_dithered` (`screen_effects.c`): a rectangle enlarged by half again,
  each pixel moved within its colour ramp by an ordered dither (the colony screen's terrain,
  `colony_screen.c`).
- `screen_dissolve` (`screen_effects.c`, `widescreen.c`): the screen surface onto the VGA a
  pixel at a time in an LFSR's order (`screen_show_bytes`, the voyage).
- the pictures (`sprites.c` `picture_load*`; `widescreen.c` around them): a .PIK file's pixels
  read straight into a surface by `madspack_read`.
- the mouse pointer (`mouse.c`): `mouse_pointer_set_image*` draws the pointer's sprite into a
  16 x 16 (17 x 17) surface; `mouse_pointer_draw_vga` saves the VGA's pixels under it,
  `mouse_pointer_compose` puts the image over them, `vga_copy_rows` copies to and from the VGA;
  `mouse_pointer_hide_if_in_area` merges it into `screen_show`'s source.
- the minimap (`mapview.c` `minimap_draw_tiles`): a pixel per tile written at the screen
  surface's address (the original's inlined loop).
- the map mode's own drawing (`widescreen.c`, `zoom.c`, `terrain.c`): the display copied from the
  host screen (`wide_show`), the menu bar's and the panel's extension across a wide screen, the
  reduced terrain and sprites of the finer zoom levels, the tiles beyond the map's edge.
- the cinematics (`cinematics.c`): the opening's and the ending's frames written to the VGA's
  memory directly; the mode set's clear (`src/dos/bios.c`).
- surfaces over the VGA's memory itself, drawn on with the primitives: `MAP_NUMBER_SURFACE`
  (`map_tile_draw_number`), `PATH_DEBUG_SURFACE` (the path finder's debug text).
- the saves under menus and message boxes (`memory.c` `surface_save_area`, `surface_restore_area`:
  a blit into `PRESERVED_SURFACE`, or `files.c`'s rows written to and read from a temporary file).
- the palette: `palette_set`, `palette_write_range`, the cycling (`vga.c`), the fades; read back by
  `palette_read_vga` (`hardware.c`).

Not pixels, though they use the primitives: **the map's layers** (data now in the standalone
build, section 5). Terrain, flags, occupation and the
map generator's scratch layer are byte arrays with surface records over them
(`TERRAIN_LAYER_SURFACE`, `FLAGS_LAYER_SURFACE`, `OCCUPATION_LAYER_SURFACE`,
`MAPGEN_SCRATCH_SURFACE`, `map_layers.c`), which the map generator fills, outlines, sets and reads
with the drawing primitives.

## 2. Reading pixels back

Every place the game reads a pixel of a surface or of the screen, and what for. Class **(a)**:
presentational, the renderer can own it. Class **(b)**: game logic depending on pixel values (or
data kept where pixels are), which must move to data before the 8-bit pixels can go.

| where | what it reads | for | class |
|---|---|---|---|
| `map_generate.c` (19 reads: `surface_pixel`, i.e. `surface_get_pixel`) | the terrain, flags and scratch layers | generating the map: islands, rivers, coasts, the walks | **(b)**: data in surface form. It is data already (the layers are the map); what has to change is that it is reached through the drawing primitives. |
| `map_generate.c`, `map_layers.c` (18 `surface_put`, 8 `surface_clear`, 14 `surface_fill_rectangle`, 5 `surface_outline` on the layers) | (writes) | the same | **(b)**: the same; these calls must not go to a renderer that has no 8-bit pixels |
| `mouse.c` `mouse_pointer_set_image` | the pointer's sprite drawn into a 17 x 17 surface filled with 0xff: its row 16 and column 16 | the pointer's **hot spot** (the last row whose column 16 is drawn, the last column whose row 16 is) | **(b)**: input behaviour from pixels; take it from the sprite's data (its last row and column decoded) |
| VGA memory past the screen, A000:FA00-FFFF (`start.c`, `options.c`, `fathers.c`, `new_game_choices.c`, `independence.c`, `reports_score.c`, `pedia_woodcut.c`, `message_boxes.c`: `palette_set(A000:FC00)`; `vga.c` `palette_area_save`: A000:FF00 <-> A000:FD50; `message_boxes.c` `message_load_portrait`: a portrait's palette at A000:FC00) | the game's palette and the palette area kept in the video memory beyond the 64,000 bytes of the screen | the palette set again after pictures, the portraits' palettes | **(b)**: data, not pixels, kept in video memory. It needs the A000 segment to stay plain memory (it does: the emulated memory has it whatever draws) |
| `screen_effects.c` `dissolve_measure` | copies picture bytes onto A000:FFFF | timing the dissolve (nothing shown) | (a): timing only |
| `mouse.c` `mouse_pointer_compose`, `surface_tools.c` `surface_replace_color` | the last pixel handled is left in a register (AL, BL) | nothing: only the call-by-call check sees the registers | (a), but see 4: the check compares them |
| `draw.c` `sprite_draw_behind`, `sprite_draw_scaled_behind`, the two `terrain_tile_draw*_behind` | the destination pixel: drawn only where it is colour 0 | drawing a sprite or tile behind what is there (the terrain's blends, forests, hills) | (a): a drawing mode; the renderer must know where colour 0 is |
| `surface_tools.c` `surface_replace_color` | each pixel compared with `from` | recolouring | (a) |
| `screen_effects.c` `surface_copy_enlarged_dithered` | the source's colour numbers, moved within their ramps | the colony screen's terrain | (a): a drawing operation on colour numbers |
| `surface_blit`, `surface_copy_rectangle`, `surface_blit_tiled` (everywhere) | the source surface | composing: the map view kept on the background and copied to the screen under the units (`map_view_copy_background_area`, the cursor's blink), the save-under of a sliding unit (`UNIT_SLIDE_SAVE_SURFACE`, `zoom.c` `slide_unit`), the background patterns, the pointer's image (`MOUSE_POINTER_SURFACE`) | (a): copies between render targets |
| `memory.c` `surface_save_area` / `surface_restore_area`, `files.c` `surface_area_write_temp_file` / `_read_temp_file` | a rectangle of the screen, kept in `PRESERVED_SURFACE` or written to a temporary file | the screen under a pull-down menu or a message box | (a): save/restore under a dialog |
| `mouse.c` `mouse_pointer_draw_vga`, `mouse_pointer_erase_vga`, `mouse_pointer_hide_if_in_area` | the VGA's pixels under the pointer | the pointer's save-under, and its merge into what `screen_show` copies | (a) |
| `screen_effects.c` `dissolve`, `screen_show_bytes` | the screen surface | the dissolve | (a) |
| `zoom.c` `draw_reduced` (sprites drawn twice at full size, on colour 0 and on colour 255; where both agree, drawn), `zoom_draw_terrain_reduced` | the full-size pictures | the finer zoom levels' reductions | (a): the renderer's own resampling |
| `terrain.c` `draw_beyond_map` | a tile drawn at the background's top left, kept and copied | the sea beyond the map's edge, drawn once per kind | (a): a cache of drawn pixels |
| `widescreen.c` (`form_draw_bar`, `extend_panel_background`) | the menu bar's last column, the panel's row 199 | extending them across a wide screen | (a) |
| `hardware.c` `palette_read_vga` (`start.c`, `pedia_woodcut.c`, `hardware.c`) | the DAC's palette | saving it before a fade or a picture with its own palette | (a): the palette is the renderer's state |
| `src/dos/bios.c` `present`, `hd.c` `hd_present` (the reconciliation), `wide_display`, the screenshots | the VGA's memory, the map mode's display | showing the frame | (a) |

No hit-testing reads pixels: the mouse is tested against rectangles and places kept as data
(`mouse_within_bounds`, `mouse_screen_area`, the colony and Europe screens' tables), and nothing
looks at a colour on the screen to decide what was clicked.

So class (b) is three things: the map's layers reached through the drawing primitives, the
pointer's hot spot found in its drawn image, and the palette kept in video memory past the
screen. The first two must move to data; the third only needs the A000 segment to stay memory.
All three are done (section 5).

Also seen: `aux_surface_plot` (`map_cursor.c`, a pixel on the record at `AUX_SURFACE`) had no
caller in the C, nor in the original (it was in `re/entry_points.txt` only from Ghidra's list):
removed, its name and entry point with it (docs/FUNCTIONS_LEFT.md).

## 3. The interface

`src/game/renderer.h`: a table of functions, `Renderer`, and the one in use, `renderer`. The
targets are the game's surface records (`Surface`); the calls take the places and sizes as the
primitives have them once their own argument handling is done.

Implemented (this slice):

| call | takes | 8-bit implementation (`render_vga.c`) |
|---|---|---|
| `fill` | target, x, y, width, height (clipped by the caller), colour | `rep stosw` rows at the original's addresses (the segment moved on at 0x8000), or the host surface's rows |
| `copy` | target and x, y; source and x, y; width, height | the original's row copies (a word at a time where they overlap), or clipped to both host surfaces |
| `set_pixel` | target, x, y, colour | at the original's address, unclipped (16-bit offset) |
| `put_pixel` | target, x, y, colour | inside the surface, or nothing |
| `get_pixel` | source, x, y | the colour number (only the map generator calls it: see 2) |
| `horizontal_line`, `vertical_line` | target, the ends (clipped by the caller), colour | the original's `loopne` runs (backwards ends make the long run) |
| `sprite` | target, `RenderSprite`: the sprite set, the index (mirroring bit), the top left, full size or a percentage, a silhouette colour or none, behind or not | the .SS rows decoded, clipped; the HD art put over them |
| `terrain_tile` | target, the tile sheet, the tile, the top left, full size or a zoom, behind or not | the original's unclipped 16-bit loops, including its slip in the scaled `behind` case |
| `glyph` | target, the font, the character, the top left, the rows skipped and drawn, the 4 colours | the 2-bit pixels, 16-bit row offsets as the original's |
| `picture` | target, the rectangle, the picture's name | the file's reader has written the pixels: only the HD layer's art |
| `sprite_set_loaded` | the sprite set's address, its file's name | the HD layer's names for the art |
| `show` | source, its rectangle, where on the display | to the VGA's memory (the original's segment stepping), or to the map mode's display (`wide_show`) |

What stays on the game's side, in `draw.c`: the primitives' calling conventions (the results the
original leaves, `fill_rectangle`'s uninitialised result when nothing is left, the clipped height
and the scaled sprite's top row written back into the call's frame, the registers), the clipping
that decides a result, the tiling loop, the placement of a scaled sprite or tile, a string's
layout (its characters, their widths, the right edge, the copy of the string with its overflow
into the colours). The geometry of the sprites (`sprite_frame`, `sprite_scale_keep`: which source
rows and columns a reduced sprite keeps) is the game's too, used by both sides.

Added in the second slice, routing the other writers (section 5):

| call | takes | 8-bit implementation | used by |
|---|---|---|---|
| `recolour` | target, rectangle, from, to; returns the last pixel compared | the original's loop (a row's offsets wrapping in the segment, the segment moved on at 0x8000), `hd_recolour` | `surface_replace_color` (its BL) |
| `copy_pixel` | target and offset, source and offset (16-bit) | a byte copied with its shadow | the dissolve and its measuring |
| `copy_rows` | target, source (their records' widths the row lengths), width, height | `vga_copy_rows`'s copy: each row's offsets wrapping in its segment | the pointer's save-under, its drawing, the merge into `screen_show`'s source and back |
| `pointer_compose` | the composed, the under, the image (16 x 16 records); returns the last pixel | the image over what is under it, `hd_overlay` | `mouse_pointer_compose` (its AL) |
| `pointer_cover` | where the pointer is drawn, its save-under | `hd_pointer_cover` | `mouse_pointer_draw_vga`, `_erase_vga` |
| `picture_read` | target, rectangle, name, the file's reader | the reader given the original's address; the art | `picture_load*` (`madspack_read`) |
| `reduce_pixel`, `reduce_sprite_pixel` | target pixel, full-size source(s), the pixel picked and those stood for | the picked pixel (where both passes agree, for a sprite), `hd_reduce_*` | `zoom.c`'s terrain and sprites |
| `area_row_saved`, `area_row_restored` | target, place, slot, row | `hd_stash`, `hd_unstash` (the file's code moves the 8-bit pixels) | `files.c`'s temporary files under dialogs |
| `host_target`, `host_target_gone` | host memory, size | `hd_register`, `hd_unregister` | the map mode's surfaces and display, the zoom's full-size pictures, the tiles beyond the map |
| `display_write`, `display_cleared` | pixels to the VGA's picture; the mode set | written and plain (A000:0000-FBFF) | the cinematics; `src/dos/bios.c` |
| `palette_write_index`, `palette_write`, `palette_read_index`, `palette_read`, `palette_load` | the DAC's index and bytes; a whole palette | the emulated DAC's ports (in their order); `vga_dac` | `vga.c`, `hardware.c` (the game's), the cinematics |
| `init`, `presents`, `present` | the frame to show | `hd_init`, `hd_present` | `src/dos/bios.c` |

The machine's side (`src/dos/bios.c`) and the cinematics reach the last ones through
`render_display.h` (plain functions: they do not use the game's headers). `copy_enlarged_dithered`
was not needed: the dither is the game's arithmetic on colour numbers, and each pixel it writes
goes through `set_pixel` (at the original's address: the same offsets as its DI). Nor were a
`dissolve` or `save_area` / `restore_area` as whole operations: the dissolve's timing loops and
`memory.c`'s blits stay the game's, their pixels go through `copy_pixel` and `copy`.

Still to come: target lifetime for the emulated memory's surfaces (`surface_allocate*` /
`surface_free`, `memory.c`): the 8-bit renderer needs nothing there (the whole memory is
shadowed); the HD renderer of step 3 will, to keep its pixels per target.

The HD implementation then sits behind the same table. Today it is a shadow inside the 8-bit one
(`hd_plain`, `hd_copy`, `hd_art_pixel` ... called where the 8-bit pixels are written, and
reconciled with them at each present). As its own implementation it keeps, per target, what the
shadow keeps per byte now: a colour number per game pixel (palette effects, colour 0 for `behind`,
`recolour`, the dither need them) and N x N full-colour blocks where art was drawn, in host
memory, drawn directly by the calls above; presenting composes them as `hd_present` does. It
writes nothing into the emulated memory's surfaces.

## 4. Keeping the call-by-call checks

The checks (`RECOL_VERIFY`, `lift_verify_call`) run the original and the C from the same state and
compare the registers and the **emulated memory**, which holds the surfaces' pixels: a primitive is
checked by the pixels it wrote, and so is every function that draws. So:

- **Test builds always run the 8-bit implementation.** `build/recol` and `build/recol-independent`
  (and the standalone build when it is compared with them, `tests/standalone_compare.py`) keep
  `renderer_vga`, with or without the HD renderer beside it. With `RECOL_VERIFY` or
  `RECOL_ORIGINAL`, the 8-bit renderer is forced on: the original writes 8-bit pixels and the C
  must too.
- **The HD renderer is checked against the 8-bit one**, in place of today's reconciliation: a
  test build runs both (a "tee" renderer: each call to both), and at each present the HD frame
  with no art, sampled at the middle of each N x N block, must equal the 8-bit frame (what
  `RECOL_HD_CHECK` does today), and the HD renderer's colour numbers must equal the 8-bit
  surfaces' for every target (a stronger check, possible once it keeps its own per target).
  `tests/hd_test.py` becomes that test.
- **Normal builds** (the standalone build as shipped, the browser, Windows, macOS) compile with the
  HD renderer only: `render_vga.c` behind a build flag (say `RECOL_RENDER_8BIT`, set by the test
  builds' rules), `RECOL_HD=0` then meaning the HD renderer at N = 1 (the same picture). The game
  writes no pixels into the emulated memory there; the surfaces may stay allocated (their
  addresses are part of the memory layout the game's data keeps) and shrink later.
- The registers that carry pixel values out of a call (`mouse_pointer_compose`'s AL,
  `surface_replace_color`'s BL) are compared by the check: the renderer's call returns the last
  pixel handled (`pointer_compose`, `recolour`), and the game's side leaves it in the register,
  the rest of the loop's registers (its pointer, counts) worked out without the pixels.
- The screenshots (`RECOL_SHOTS`) come from the 8-bit frame in the test builds as now; in normal
  builds from the HD renderer's colour numbers at 1x (the same picture).

## 5. Where it stands

Done in this slice (no change in behaviour):

- `src/game/renderer.h` (the interface) and `src/game/render_vga.c` (the 8-bit implementation:
  the pixel code moved out of `draw.c` unchanged, with the HD layer's shadow calls).
- Routed: all the resident primitives of `draw.c` (fills, copies, tiling, pixels, lines,
  outlines, the five sprite drawers, the four terrain tile drawers, text a glyph at a time, the
  copy to the VGA); `surface_put_pixel` (the map mode's reductions in `zoom.c`); the minimap's
  pixels (`mapview.c`, formerly written at the address directly); the pictures' and sprite sets'
  loading (`sprites.c`: the HD layer's hooks are now renderer calls).
- The HD layer stays as it is for now: a shadow kept inside the 8-bit implementation (and in the
  writers not routed yet). It becomes an implementation of its own in step 3 below.
- Checked: `RECOL_HD=0` and `RECOL_HD=4` (with and without art, wide and 320 x 200) give
  byte-identical 8-bit and HD screenshots before and after (`tests/hd_test.py`'s scripted game,
  both builds), and the whole test run (the verify runs with 0 differing calls).

Done in the second slice (steps 1 and 2 of the plan below; no change in the 8-bit output):

- **The other writers routed** (section 3's second table): `surface_replace_color` (`recolour`,
  its BL from the call), `surface_copy_enlarged_dithered` (each pixel through `set_pixel`), the
  dissolve and its measuring (`copy_pixel`), the pictures' reading (`picture_read`: the renderer
  gives `madspack_read` the place), the mouse pointer (`copy_rows` for `vga_copy_rows`,
  `pointer_compose` with its AL, `pointer_cover`), the map mode's drawing (`widescreen.c`: the
  surfaces as `host_target`s, `wide_show`'s copy to the display, the menu bar's and the panel's
  extensions and the redraw's clear as `copy` and `fill` on the host surfaces; `zoom.c`: its
  full-size pictures as targets, their clearing, the terrain's and sprites' reductions;
  `terrain.c`: the tiles beyond the map's edges, drawn and kept in a target of their own), the
  saves under dialogs (`memory.c`'s were blits already; `files.c`'s temporary files tell the
  renderer of each row, `area_row_saved` / `_restored`), the cinematics' frames and dissolve
  (`display_write`) and palette (`palette_load`), the mode set's clear (`display_cleared`), the
  game's DAC writes and reads (`palette_*`), and presenting (`present`). Nothing outside
  `render_vga.c` writes the game's pixels or calls `hd_*` now (the HD layer's own files, `hd.c`
  and `hd_art.c`, aside).
- **Class (b) moved to data:**
  - the map's layers: `map_generate.c` reaches them through `layer_pixel`, `layer_put`,
    `layer_clear`, `layer_fill_rectangle` and `layer_outline` (`frame.h`). In the standalone build
    these are byte grids of their own (`map_layers.c`: the primitives' arithmetic, 16-bit offsets,
    clipping, the vertical line's forgotten offset), never the renderer; in the builds that check
    against the original they are the drawing primitives' calls as before, so every call is still
    checked (`tests/verify_mapgen.py`), and `tests/standalone_compare.py` compares the two ways'
    games;
  - the pointer's hot spot: from the sprite's data (`sprite_unpack`, `draw.c`: the rows decoded and
    clipped as the drawers do, onto 17 x 17 of colour 0xff), not read back from the drawn pixels.
    The sprite is still drawn into the frame's surface, as the original's memory has it (checked);
  - the palette past the screen: `game.h` names the VGA memory's parts: the renderer's
    A000:0000-FBFF (the screen, the pointer's save-under) and the data from A000:FC00 (the game's
    palette `KEPT_PALETTE`, the portraits' scratch, `KEPT_PALETTE_AREA` and its copy). The mode
    set clears the renderer's part through the renderer and the rest as plain memory
    (`src/dos/bios.c`); nothing draws there.
- **Fixed in the HD layer** (docs/HD.md): the sea beyond the map's edges (`draw_beyond_map` used
  `memcpy`) lost its HD art, and the HD layer counted every such pixel as a fallback (47,424
  pixels in copies in `tests/hd_test.py`'s wide game, which now zooms out that far and fails on
  them); the cinematics' frames were fallbacks too. Both draw through the renderer now.
- `aux_surface_plot` removed (dead in the original and the C).
- Checked: the 8-bit and HD screenshots against the first slice's (`tests/hd_test.py`'s scripted
  game: RECOL_HD=0, RECOL_HD=4 with and without art, wide and 320 x 200, `build/recol-independent`
  and the standalone build): every 8-bit screenshot byte-identical, every HD one too but the
  zoomed-out map's (`zoom_out_far.hd.bmp`, the sea beyond the edges with its art), and no
  fallback left where the first slice had 47,424; the whole test run (the verify runs with 0
  differing calls).

Left of steps 1 and 2: presenting the 8-bit picture stays the machine's (`src/dos/bios.c`'s
`present`, with `wide_draw_pointer` drawing the pointer on the map mode's display as it is
presented), and the cinematics' off-screen buffers (`cinematics.c`'s own, like the CineBuffer
fills and copies) are theirs: both belong with step 4, when the 8-bit picture leaves normal play.

Next, in order:

1. ~~Route the other writers~~ (done, above).
2. ~~Move class (b) to data~~ (done, above).
3. **The HD renderer as an implementation**: its targets per surface (a colour-number plane and
   rich blocks), the calls drawn directly, the tee renderer and its check against the 8-bit one.
4. **HD alone in normal play**: `render_vga.c` only in the test builds; `RECOL_HD=0` as N = 1;
   HD fonts (docs/HD.md, "Not done yet") once glyphs are drawn by the HD renderer itself.
