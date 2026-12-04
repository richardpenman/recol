# The HD renderer

A full-colour picture at N times the game's resolution, so that full-colour, high-resolution art
(generated pictures and sprites) can be seen in the game: `RECOL_HD=4` (the default; 2, 3, 4, 6
or 8; 0: in the test builds the 8-bit renderer alone, the output exactly as before, in the
normal builds the HD renderer at the game's resolution, the 8-bit picture). A 320 x 200 screen
becomes 1280 x 800 at 4x; the map mode's screen of the window's size likewise.

The game still draws as DOS did, in 8-bit colour numbers on 320 x 200 surfaces, through the
renderer interface (docs/RENDERER.md). The HD renderer (`src/game/render_hd.c`) is one
implementation of it: it draws every call into pixels of its own, in host memory. The 8-bit
renderer (`render_vga.c`), which writes the colour numbers into the emulated memory as the
original does, is the authority the tests compare with the original; only the builds that run
the original's code have it, and there the HD renderer runs beside it (the tee, `render_tee.c`)
and is checked against it frame by frame. The normal builds (the standalone build, the
browser's, Windows', macOS') have the HD renderer alone.

## Planes and blocks

For every render target the HD renderer keeps (`src/game/hd.c`) a **plane**: a colour number for
each game pixel, drawn by the same code as the 8-bit renderer's (`render_core.c`) and so exactly
the same colour numbers. There is one plane for the emulated memory as a whole (its surfaces, the
screen and background, the VGA's memory, the save-under buffers, the sprite and tile buffers,
addressed as the original addresses them, with its 16-bit quirks), one for each host target (the
host surfaces of the resizable screen and the zoomed map, registered when they are made), and the
stashes of the rows saved under dialogs. Many things need the colour numbers: palette fades,
colour cycling, per-picture palettes, colour 0 as transparency (`behind`), nation colours,
recolouring, the colony screen's dither.

Beside the plane, a pixel is either **plain** (shown as its colour enlarged to N x N) or
**rich**: an N x N block of HD pixels, kept in pages made only where rich pixels are (and given
back when a surface is freed and its page has none left). An HD pixel is a premultiplied colour
*over* a colour number: `shown = colour * fade + palette[number] * (1 - alpha)`. Art that covers
its pixel is full colour; what shows through a soft edge, and every plain pixel, is a colour
number looked up in the current palette when the frame is presented. So colour cycling, the
pictures' own palettes and palette changes go on working, under the art as everywhere else.

Keeping the emulated memory's plane as one, addressed like the memory, means the HD renderer
needs no knowledge of which surface is which: a copy from anywhere to anywhere copies colour
numbers and blocks, whatever the surfaces' sizes and addressing, and art drawn into an off-screen
buffer (a terrain tile page, the pointer's image) travels with its pixels.

## The drawing

`render_core.c` draws the colour numbers and calls the HD side (`hd.h`) as it goes:

- **`hd_plain_run`**, after writing colour numbers: those pixels are plain (fills, lines, pixels,
  text, the 8-bit sprites, dithering, the mode set's clear, the cinematics' frames);
- **`hd_copy_run`**, as it copies: the blocks go with the colour numbers (blits, copies to the
  VGA, scrolls, the tiled pattern, the terrain tiles from their pages, the dissolve, the pointer's
  save-under, the display of the map mode, the menu bar and panel extended across a wide screen,
  the sea beyond the map's edges, the stashes);
- **`hd_art_pixel`**: a sprite or picture with HD art puts its N x N block over the pixel (over
  what was there, the pixels' colours before the sprite kept for it: soft edges keep the
  background), mirrored, scaled (`sprite_draw_scaled`: the art resampled to the size drawn, once
  per size), in one colour (silhouettes), or behind (only where colour 0 was);
- **`hd_recolour`**: a colour replaced in place (`surface_replace_color`: the opening picture's
  colours 7, 8 and 15 made 6, 9 and 14, `start.c`) tints rich pixels by the change of colour;
- **`hd_reduce_pixel`, `hd_reduce_sprite_pixel`**: the zoomed map's reductions (`zoom.c`) average
  the full-size HD pixels each reduced pixel stands for, so the HD art is resampled to the tile
  size, not dropped a row and column at a time as the 8-bit pixels are;
- **`hd_overlay`**: the pointer's image over what is under it (`mouse_pointer_compose`).

The pictures' pixels are read by the file's code into the emulated memory (at the surface's
address, as the original), then copied into the plane, with the picture's art over them
(`hd_picture_loaded`). The sprite sets' names come with their loading (`sprite_set_loaded`), the
host targets with `host_target`, the emulated memory's surfaces' lifetime with `target_created`
and `target_freed` (`surface_allocate*`, `surface_free`: the blocks their memory had dropped).

The sea beyond the map's edges (the map mode zoomed out, `terrain.c`'s `draw_beyond_map`) used
to be copied with `memcpy`, which the HD layer did not see: the tiles there fell back to plain
pixels at presenting (their HD art lost), and so did the tile drawn and put back at the
background's top left. Drawn through the renderer, they keep their art now. The 8-bit picture is
the same as before; only the HD picture changed (an HD-only fix: the original has no HD layer, so
it is not in docs/FIXES.md). The cinematics' frames, written straight to the VGA's memory before,
are plain pixels now instead of fallbacks (the same picture).

## The check (the tee)

The HD renderer used to be a shadow inside the 8-bit renderer, which believed a colour for every
byte and, at each present and copy, compared it with the real one, falling back to a plain pixel
where they differed (so it could never show what the game did not draw, but hid where it had
gone wrong). Now it never looks at the 8-bit pixels: in the test builds the tee runs both
renderers and, at each presented frame, counts the pixels whose colour numbers differ from the
8-bit frame's and those whose HD colour, sampled at the middle of each N x N block, is not the
8-bit frame's colour (exact without art), and the calls whose results differ (`recolour`,
`pointer_compose`). `RECOL_HD_CHECK`, `RECOL_HD_DEBUG` or `RECOL_HD_REPORT` report the counts at
exit; `RECOL_HD_DEBUG=1` logs each frame whose colour numbers differ (2: also those whose
colours do).

## Palette effects

- Colour numbers (plain pixels, and what shows through art) are looked up in the DAC's palette at
  each present: cycling and palette changes as before.
- Full-colour pixels follow fades: the HD renderer keeps a reference palette (the last one set that
  is not a dimmed copy of the one before) and, while the DAC is the reference scaled down (a fade:
  `palette_fade_out` and the like), multiplies the art by the same brightness.
- A colour replaced in place tints the art (above); a darkened sprite set (`BDARK`) has art of its
  own (`tools/import_art.py` derives it from the building's).
- Colour 0's transparency and the sprites' colour 253 are alpha in the art.

## Presenting

`src/dos/bios.c` hands the frame to the renderer (`render_present`: `hd_present`): the VGA's
320 x 200 picture, or in the map mode the display with the pointer's image over it (the HD
pointer), from their planes. The HD frame goes to the platform (`plat_present_hd`) as one texture
(linear filtering when the window's size is not N x), shown exactly as the 8-bit picture is: the
320 x 200 screens fitted at 4:3 with their sides (blurred from the HD frame, or its edges carried
outwards), the map mode at the window's size. The screenshots are the colour numbers of the frame
(`RECOL_HD_SHOTS=1` adds `NAME.hd.bmp`). At N = 1 (`RECOL_HD=0` in a normal build) the platform
shows the frame as it shows the 8-bit picture, from the HD renderer's colour numbers
(`render_pixels_of`: the VGA's picture, the map mode's display, the pointer's image drawn over
it by `wide_draw_pointer`).

In the normal builds, where the HD renderer is alone, the 8-bit picture is not drawn anywhere:
what needed it now takes the renderer's colour numbers (`render_pixels_of`): presenting at N = 1,
the screenshots, the frames' hashes (`RECOL_FRAMES`), the pointer drawn over the map mode's
display, the pointer cover below, and the minimap's colours, which the game takes from the
centre of a terrain tile or sprite drawn on a scratch surface (`mapview.c`'s `sample_center`,
now `render_get_pixel`). (Should one of those sprites leave its centre transparent, the 8-bit
renderer would give the scratch memory's byte under it and the HD renderer what its plane has
there; none does.)

The pointer cover: when the mouse is outside a 320 x 200 picture (in a side bar of a wider window,
or out of the window), the system's pointer shows and the game's own must go from the picture.
The game records where it drew its pointer and its save-under (`mouse_pointer_draw_vga`: the
renderer's `pointer_cover`, which tells the platform, `plat_set_pointer_cover`, with the
renderer's colour numbers of the save-under, and the HD renderer, `hd_pointer_cover`). Each
`hd_present` composes the save-under's HD pixels under the pointer into a small block
(`plat_set_hd_pointer_cover`); while the mouse is outside, `plat_present_hd` puts that block over
the pointer on the HD texture (the frame itself is untouched) and, when the mouse comes back or
the pointer moves, uploads those rows from the frame again. So the picture stays HD as the mouse
crosses the edge. `make test-pointer` checks it (the HD frame in a side bar has the HD colours
under the pointer, not the 8-bit ones). In normal play the pointer cover has nothing to do: the
system's pointer is the game's (below).

## The pointer in normal play: the system's

The game draws its pointer itself: into the 320 x 200 picture (`mouse.c`: a save-under, the
image composed over it, copied to the screen; `screen_show` merges it into what it copies), and
in the map mode on the display as it is presented (`wide_draw_pointer`, `wide_pointer_image`).
Beside a 320 x 200 picture (its side bars, a map smaller than the window) the system's pointer
showed instead, and the two never looked alike: another shape, size and smoothness at every
window size. In normal play the system's pointer is now the game's, everywhere in the window
(`src/game/system_pointer.c`):

- At each present `system_pointer_present` gives the platform the pointer's image as the
  renderer drew it (the 16 x 16 at `MOUSE_POINTER_IMAGE`: in full colour from the HD layer's
  plane with its art, `hd_pointer_image`, 16 N x 16 N, else the palette's colours; colour 0xff
  transparent), its hot spot (`MOUSE_HOT_SPOT_X`, `_Y`: computed from the sprite's data when the
  game sets its image, docs/RENDERER.md) and whether the game shows it: its show/hide count
  (`MOUSE_POINTER_LEVEL`: shown at 0 and above, hidden below; the moment `mouse_pointer_release`
  sets it to 0x80 changes nothing), in mode 0x13 with the pointer's procedures set up for it,
  and no video playing (hidden then).
- The platform (`plat_set_system_pointer`) makes a colour cursor of it (`SDL_CreateColorCursor`)
  at the scale the picture is shown at in the window (16 x 16 game pixels as many window pixels
  as the picture's: a 320 x 200 screen fitted at 4:3, the map mode at its scale; the image's
  pixels averaged where it is reduced, so the HD art stays smooth and the plain pixels sharp), the
  hot spot scaled with it; cursors are kept per shape and size (8), made again when the window's
  scale changes. It shows it over the whole window while the game shows its pointer and hides it
  everywhere while the game hides it; it no longer hides the system's pointer over the picture
  nor covers the game's beside it. In the browser SDL sets the canvas's CSS cursor to the image
  (a PNG data URL with the hot spot); browsers take cursors of at most 128 x 128 pixels: in a
  window that would need a larger one the game's pointer is drawn as before (the system's beside
  the picture), and so natively above 256 x 256.
- The game's drawing leaves the pointer out: `mouse_pointer_compose` composes as before (its
  result, the last pixel, as the original's) and then copies what is under the pointer over the
  composed image (`render_copy_rows`), so every routine that draws, erases, redraws or merges the
  pointer runs as before and puts the picture under it on the screen; the map mode's present does
  not draw it (`src/dos/bios.c`).
- Not in the runs that check the replacements against the original (`RECOL_VERIFY`,
  `RECOL_ORIGINAL`, `RECOL_DOS_PROGRAM`): there the pointer is drawn as the original draws it, byte
  for byte. `RECOL_POINTER=drawn` keeps the drawn pointer in normal play too (the escape hatch).
- The screenshots of normal play (`RECOL_SHOTS`) have no pointer in them; `RECOL_SHOT_POINTER=1`
  draws the system's pointer over the window's screenshots (`RECOL_WINDOW_SHOTS`) where the
  system's mouse is (pictures of it: no screenshot has the system's pointer). The scripts'
  `pointer NAME` logs it (in use, shown, its size, hot spot, a hash of its pixels) and saves the
  image it was made from (`NAME.pointer.bmp`).

`make test-pointer` checks the platform's side (the game's pointer the same over a 320 x 200
picture and in its side bar, at the picture's scale, its hot spot scaled, hidden everywhere while
the game hides it, the picture not covered beside it); `tests/hd_test.py` the game's (below).

Plain pixels can be smoothed instead of enlarged as squares: `RECOL_HD_SMOOTH=1` (Scale2x and
Scale3x steps over the colour numbers, so the palette still applies).

## The videos

The opening's and the ending's videos (docs/ASSETS.md, "The opening and the ending: video": the
standalone build only) are full colour and are not drawn through the renderer's calls: while one
plays, the machine presents its frame instead of the VGA's picture (`src/dos/bios.c`'s `present`
asks `cine_video_present`), and `hd_present_picture` (`src/game/hd.c`) hands it to the platform as
an HD frame (`plat_present_hd_picture`: as `plat_present_hd`, but never with the pixels under
the game's pointer put over it, the pointer not being in it) of its own N (a 320 x 200 video at 1x, a 640 x 400 one at 2x,
another size resampled), which the platform fits to the window as any 320 x 200 frame (linear
filtering). The frame is a copy the HD layer keeps (the screenshots read it: `RECOL_HD_SHOTS`'s
`NAME.hd.bmp` is the video's frame); the 8-bit frame it stands for is the VGA's, black. After it,
the next `hd_present` composes the whole frame again (the platform's texture held the video's).
This is the same at every N, `RECOL_HD=0` included (there the 8-bit picture comes back after the
video). The test builds never play a video, so the tee's check never meets one.

## HD art

See docs/ASSETS.md, "HD art": `hd/pictures/NAME.png` and `hd/sprites/NAME/nnn.png` at any size of
at least N times the original's, in the custom folder's `hd/`, `$RECOL_HD_ART` or the pack's
`assets/hd/`; `tools/import_art.py` keeps a full-colour copy of everything it imports there;
`tools/make_hd_demo.py` makes demonstration art; `tools/art_preview.py --hd N` shows art in place.

## Tests

`tests/hd_test.py GAME_DIR` plays a scripted game (the menus, a new game, the voyage, the map
scrolled and zoomed, out as far as the sea beyond the map's edges, a colony, five turns with the
reports, Europe):

- in `build/recol-independent` with `RECOL_HD=0` (the 8-bit renderer alone: the reference), with
  `RECOL_HD=4` (the tee) without art and with the demonstration art, in the wide screen and in the
  320 x 200 one: the 8-bit screenshots identical to the reference's, the tee's check passed (no
  frame whose colour numbers differ; without art, none whose HD frame downscaled differs);
- in the standalone build (the HD renderer alone) against `build/recol-standalone-8bit` (the same
  with the 8-bit renderer compiled in): `RECOL_RENDERER=vga` the reference; the HD renderer alone
  at `RECOL_HD=0` (N = 1) and at 4x with the art the same 8-bit screenshots; the tee in that build
  checked; the HD screenshots of the HD renderer alone the same as the tee's;
- the side bar (below the pointer cover, above) in the standalone build: the system's pointer
  in use and the same over the picture and in the side bar, the window the same wherever the
  mouse is; with `RECOL_POINTER=drawn` the pointer cover's checks;
- the system's pointer against the drawn one (`RECOL_POINTER=drawn`) in the standalone build's
  scripted game at `RECOL_HD=0`, in the wide screen and the 320 x 200 one: at every screenshot it
  is shown exactly when the drawn run has the pointer in its picture (the pictures otherwise
  identical), and then its image is the drawn pointer's pixels at the mouse less its hot spot.

Results (a classic install, 2 cores, the offscreen SDL driver): every check passed; the tee
checked 700 to 800 frames in the wide screen and 1,150 to 1,300 in the 320 x 200 one (the number
presented depends on the host's timing); the HD screenshots (with and without art, the side
bar's) byte-identical to those of the shadowing HD layer before it (which had found no fallback
to make in this game, so hid no art). Composing a 4x frame takes 0.4 to 1.3 ms on
average (only the rows that changed); uploading it is the cost (1920 x 1080 at 480 x 270 game
pixels: 9 to 19 ms a frame with SDL's software renderer, far less on a GPU). The browser build
paints at the display's rate at RECOL_HD=0, 2 and 4 alike (`tests/web_hd_perf.py`).

## Not done yet

- HD fonts (the text is the 8-bit glyphs enlarged; text drawn over HD art stays sharp-edged): the
  glyphs are drawn by the HD renderer now (`glyph`), which can draw them from outlines instead.
- The emulated memory's surfaces stay allocated in the normal builds, unused but for the
  pictures' file reading.
