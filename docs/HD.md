# The HD layer

A full-colour picture at N times the game's resolution, drawn alongside the 8-bit one, so that
full-colour, high-resolution art (generated pictures and sprites) can be seen in the game:
`RECOL_HD=4` (the default; 0 off, the output exactly as before; 2, 3, 4, 6 or 8). A 320 x 200
screen becomes 1280 x 800 at 4x; the map mode's screen of the window's size likewise.

The game still draws as DOS did, 8-bit colour numbers into 320 x 200 surfaces in the emulated
memory, and that picture stays the authority: the tests compare it byte for byte with the
original, and much of the game depends on it (palette fades, colour cycling, per-picture palettes,
colour 0 as transparency, nation colours as colour numbers, text colours). The HD layer only
watches and follows it.

## Shadows

Every byte of memory the game draws pixels into has a **shadow** (`src/game/hd.c`): the emulated
memory as a whole (the screen and background surfaces, the VGA's memory, the save-under buffers,
the sprite and tile buffers, everything), and the host surfaces of the resizable screen and the
zoomed map, registered when they are made. A shadow is

- the colour number the HD layer **believes** is in the byte, and
- either nothing more: a **plain** pixel, shown as that colour enlarged to N x N, or an N x N
  **block** of HD pixels (a **rich** pixel), kept in pages made only where rich pixels are.

An HD pixel is a premultiplied colour *over* a colour number:
`shown = colour * fade + palette[number] * (1 - alpha)`. Art that covers its pixel is full colour;
what shows through a soft edge, and every plain pixel, is a colour number looked up in the current
palette when the frame is presented. So colour cycling, the pictures' own palettes and palette
changes go on working, under the art as everywhere else.

Shadowing bytes rather than surfaces means the HD layer needs no knowledge of which surface is
which: a copy from anywhere to anywhere copies shadows, whatever the surfaces' sizes and
addressing, and art drawn into an off-screen buffer (a terrain tile page, the pointer's image)
travels with its pixels.

## The primitives

The primitives keep the shadows as they draw (`hd.h`):

- **`hd_plain`**, after writing colour numbers: those pixels are plain, believed what they hold
  (fills, lines, pixels, text, the 8-bit sprites, dithering, the mode set's clear, the cinematics'
  frames);
- **`hd_copy`**, before copying: the shadows go with the pixels (blits, copies to the VGA, scrolls,
  the tiled pattern, the terrain tiles from their pages, the dissolve, the pointer's save-under,
  the display of the map mode, the menu bar and panel extended across a wide screen, the sea
  beyond the map's edges);
- **`hd_art_pixel`**: a sprite or picture with HD art puts its N x N block over the pixel (over
  what was there: soft edges keep the background), mirrored, scaled (`sprite_draw_scaled`: the art
  resampled to the size drawn, once per size), in one colour (silhouettes), or behind (only where
  colour 0 was);
- **`hd_recolour`**: a colour replaced in place (`surface_replace_color`: the opening picture's
  colours 7, 8 and 15 made 6, 9 and 14, `start.c`) tints rich pixels by the change of colour;
- **`hd_reduce_pixel`, `hd_reduce_sprite_pixel`**: the zoomed map's reductions (`zoom.c`) average
  the full-size HD pixels each reduced pixel stands for, so the HD art is resampled to the tile
  size, not dropped a row and column at a time as the 8-bit pixels are;
- **`hd_overlay`**: the pointer's image over what is under it (`mouse_pointer_compose`).

Wired in: only the 8-bit renderer, `render_vga.c`, calls these (docs/RENDERER.md): every pixel
the game draws goes through it. What `draw.c`'s primitives draw (`fill_rectangle`, `surface_fill`,
`surface_blit`, `surface_copy_rectangle`, `surface_blit_tiled`, `surface_set_pixel`,
`surface_put_pixel`, the horizontal and vertical lines, `draw_rectangle_outline`, `sprite_draw`,
`sprite_draw_silhouette`, `sprite_draw_scaled`, `sprite_draw_behind`, `sprite_draw_scaled_behind`,
the four `terrain_tile_draw*`, `font_draw_text`, `surface_copy_to_vga`, and the host surfaces'
versions of each); the minimap's pixels; the sprite sets' names as they load and the pictures read
by `picture_load*` with their art (`sprites.c`); the pointer's save-under, its drawing, the merge
into `screen_show`'s source and `mouse_pointer_compose` (`mouse.c`); `surface_replace_color`;
`surface_copy_enlarged_dithered`, the dissolve and its measuring (`screen_effects.c`); the map
mode's surfaces, `wide_show`, the panel's and menu bar's extensions and the redraw's clear
(`widescreen.c`); the zoom's surfaces, the terrain's and the sprites' reductions and the colony
names (`zoom.c`); the sea beyond the map's edges (`terrain.c`); the rows of the screen kept in a
temporary file under a dialog (`files.c`); the cinematics' frames (`cinematics.c`); the mode
set's clear of the VGA's memory (`src/dos/bios.c`); presenting (`hd_present`, `hd_init`).

The sea beyond the map's edges (the map mode zoomed out, `terrain.c`'s `draw_beyond_map`) used
to be copied with `memcpy`, which the HD layer did not see: the tiles there fell back to plain
pixels at presenting (their HD art lost), and so did the tile drawn and put back at the
background's top left. Drawn through the renderer, they keep their art now. The 8-bit picture is
the same as before; only the HD picture changed (an HD-only fix: the original has no HD layer, so
it is not in docs/FIXES.md). The cinematics' frames, written straight to the VGA's memory before,
are plain pixels now instead of fallbacks (the same picture).

## Reconciliation

When a frame is presented, each pixel's real colour number is compared with the believed one. A
pixel that differs was written by code the HD layer does not know about: it **falls back** to a
plain pixel of what it holds (its N x N block shows the 8-bit pixel enlarged), so the HD layer can
never show what the game did not draw. The same check is made on a copy's source as it is copied
(where the stray write is found nearer to where it happened). `RECOL_HD_DEBUG=1` logs each
fallback (the frame and the rectangle, or the copy) and the art loaded; the counts are reported at
exit (with `RECOL_HD_DEBUG`, `RECOL_HD_CHECK` or `RECOL_HD_REPORT`).

A stray write of the very colour number believed is not seen (the old block stays); none is known.

## Palette effects

- Colour numbers (plain pixels, and what shows through art) are looked up in the DAC's palette at
  each present: cycling and palette changes as before.
- Full-colour pixels follow fades: the HD layer keeps a reference palette (the last one set that
  is not a dimmed copy of the one before) and, while the DAC is the reference scaled down (a fade:
  `palette_fade_out` and the like), multiplies the art by the same brightness.
- A colour replaced in place tints the art (above); a darkened sprite set (`BDARK`) has art of its
  own (`tools/import_art.py` derives it from the building's).
- Colour 0's transparency and the sprites' colour 253 are alpha in the art.

## Presenting

`src/dos/bios.c` hands the frame to the renderer (`render_present`: `hd_present`): the VGA's
320 x 200 memory, or in the map mode the display with the pointer drawn over it from its image's
shadow (the HD pointer). The HD frame
goes to the platform (`plat_present_hd`) as one texture (linear filtering when the window's size is
not N x), shown exactly as the 8-bit picture is: the 320 x 200 screens fitted at 4:3 with their
sides (blurred from the HD frame, or its edges carried outwards), the map mode at the window's
size. The screenshots stay 8-bit (`RECOL_HD_SHOTS=1` adds `NAME.hd.bmp`).

The pointer cover: when the mouse is outside a 320 x 200 picture (in a side bar of a wider window,
or out of the window), the system's pointer shows and the game's own must go from the picture.
The game records where it drew its pointer and its save-under (`mouse_pointer_draw_vga`:
`plat_set_pointer_cover` for the 8-bit picture, the renderer's `pointer_cover`, that is
`hd_pointer_cover`, for the HD layer). Each `hd_present` composes the save-under's shadows, the HD pixels under the pointer, into a small
block (`plat_set_hd_pointer_cover`); while the mouse is outside, `plat_present_hd` puts that block
over the pointer on the HD texture (the frame itself is untouched) and, when the mouse comes back
or the pointer moves, uploads those rows from the frame again. So the picture stays HD as the
mouse crosses the edge (before, the 8-bit picture enlarged was shown meanwhile). Without the HD
block (a mismatch), the save-under's colour numbers enlarged stand in. `make test-pointer` checks
it (the HD frame in a side bar has the HD colours under the pointer, not the 8-bit ones).

Plain pixels can be smoothed instead of enlarged as squares: `RECOL_HD_SMOOTH=1` (Scale2x and
Scale3x steps over the colour numbers, so the palette still applies).

## HD art

See docs/ASSETS.md, "HD art": `hd/pictures/NAME.png` and `hd/sprites/NAME/nnn.png` at any size of
at least N times the original's, in the custom folder's `hd/`, `$RECOL_HD_ART` or the pack's
`assets/hd/`; `tools/import_art.py` keeps a full-colour copy of everything it imports there;
`tools/make_hd_demo.py` makes demonstration art; `tools/art_preview.py --hd N` shows art in place.

## Tests

`tests/hd_test.py GAME_DIR` plays a scripted game (the menus, a new game, the voyage, the map
scrolled and zoomed, out as far as the sea beyond the map's edges, a colony, five turns with the
reports, Europe) with `RECOL_HD=0`, with
`RECOL_HD=4` and no art (the 8-bit screenshots identical; every presented HD frame, sampled at the
middle of each N x N block, equal to the 8-bit frame; no fallback), the same in the 320 x 200 screen,
and with the demonstration art.

Results (a classic install, 2 cores, the offscreen SDL driver): no fallback in any run (the wide
screen's 881 frames, the 320 x 200 screen's 1,572, with and without art), no frame differing from
the 8-bit one, the 8-bit screenshots identical to RECOL_HD=0's; `tests/verify_lifted.py` with
RECOL_HD=4 still 0 differing calls. Composing a 4x frame takes 0.4 to 1.3 ms on average (only the
rows that changed); uploading it is the cost (1920 x 1080 at 480 x 270 game pixels: 9 to 19 ms a
frame with SDL's software renderer, far less on a GPU). The browser build paints at the display's
rate at RECOL_HD=0, 2 and 4 alike (`tests/web_hd_perf.py`).

## Not done yet

- HD fonts (the text is the 8-bit glyphs enlarged; text drawn over HD art stays sharp-edged).
- A pixel overwritten by unknown code with the very colour number believed keeps its old block.
- Rich pages are never given back while their memory is in use for other things (bounded by the
  memory shadowed: at 4x at most 80 bytes per byte drawn into).
