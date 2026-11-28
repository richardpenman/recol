# A map that fills the window

The goal: the map fills the window, whatever its size, at the current zoom level: no stretching
and no bars at the sides. A bigger window (or a smaller zoom) shows more of the world.

## The constraint

The game draws everything into *surfaces*: records of a height, a row length and a far pointer
to the pixels (`SCREEN_SURFACE` at DS:2da8, `BACKGROUND_SURFACE` at DS:839e, ...), then copies
parts of the screen surface to the VGA memory (`screen_show_rectangle`). Its drawing code
addresses a surface's pixels with 16-bit offsets, so no surface it draws into can be larger than
64 KB: 320 x 200 is 64,000 bytes. A screen of 640 x 360 (a 1920 x 1080 window at 3 window pixels
per game pixel) cannot be drawn by the original code.

## The plan

1. **The drawing primitives in C** (`src/game/draw.c`): filling and outlining rectangles, lines,
   pixels, copies and blits, sprites (plain, scaled, in one colour), text, the terrain tiles, and
   showing the screen. Every surface access goes through one set of surface helpers.
2. **The map's drawing in C** (`src/game/terrain.c`, `src/game/mapview.c`): the terrain, units,
   colonies, villages, the minimap, the view's redraw.
3. **Host surfaces.** The screen and background surfaces live in host memory, of any size: their
   records point at a marker the C surface helpers recognise. Only C code draws into them, which
   1 and 2 make true for the map screen; anything else found touching them is moved to C too.
4. **The screen follows the window.** The platform's screen is the window's size divided by a
   whole number of window pixels per game pixel (so pixels stay square and sharp); a resize
   changes it. `map_view_layout` (C) fills the screen with tiles, minus the status panel and the
   minimap, which stay against the right edge, and the menu bar along the top. Message boxes
   and menus centre on the real width.
5. **The other screens** (the colony, Europe, the reports, the Colonizopedia) are 320 x 200
   pictures: they are drawn as they are, centred, over a background.
6. **Zoom** becomes a tile size chosen by the C renderer: between the original 16, 8 and 4
   pixels, from the same tiles (scaled) or from larger custom ones (see the custom folder).

Mouse positions are given to the game in the screen's coordinates, so the game's own code finds
the tile under the pointer from the view's layout, as it does now.

## What has to change (found so far)

- `draw.c`: surface records whose pixels are on the host (a marker in the record), with their
  real size; the screen and background surfaces become such surfaces in the map's mode.
- `video_present` and the platform: show the host screen surface at its size (the window's
  size over a whole number of window pixels per game pixel); in the other screens' mode, the
  320 x 200 screen centred.
- `map_view_layout`: the view's tiles (15 x 12 at zoom 0 today) and `VIEW_PIXEL_WIDTH/HEIGHT`
  (DS:8550/8552, set to 240 x 192 once at start, overlay 25) from the screen's size.
- The status panel (overlay 09) and the minimap (x 0xfc) against the right edge; the menu bar
  (`form_draw_bar`, 320 wide) across the whole width.
- Input: `mouse_screen_area` tells the map, the minimap, the panel and the menu bar apart by
  fixed x values (0xfc, 0x134); `minimap_handle_click` takes the minimap's x as fixed. Map
  clicks become tiles through the view's variables, so they follow the layout.
- Message boxes and pull-down menus centre and clamp on 320 x 200 (`message_layout`,
  `form_item_dropdown_rectangle`).

## Where it stands (step 3: the map fills the window)

On by default (`RECOL_RESIZABLE=0` keeps the 320 x 200 screen at 4:3, which is also the default
while the replacements are verified, `RECOL_VERIFY`, since the checks compare the emulated memory
only; `RECOL_SCREEN=WxH` forces a screen size). The game's screen is the window's size over the
scale (3 window pixels per game pixel, as wide as today's pixels), at least 320 x 200: at first
960 x 720, a 320 x 240 screen; 1920 x 1080 gives 640 x 360.

- **Host surfaces** (`draw.c`, `game.h`): a record whose pixel pointer's segment is
  `HOST_SEGMENT` (0xFFFF) has its pixels on the host, the offset a handle (from 0x10, so that the
  pointer reaches past 1 MB, which nothing else uses). Every primitive handles both kinds, the
  host one clipped to the record's size. Built with `-DRECOL_HOST_TRAP` (the independent build),
  any access of the original code to that memory is reported with where the interpreter was.
- **The map mode** (`widescreen.c`): `screen_redraw_all` starts it (the screen and background
  records become host surfaces of the window's size); a picture loaded into either
  (`picture_load*`: the colony, Europe, the reports, the Colonizopedia) or a woodcut
  (`woodcut_show`) ends it, and the 320 x 200 VGA is then shown centred over black. The display
  (what `surface_copy_to_vga` copies to) is the window's size; `screen_dissolve` from a host
  surface shows it at once.
- **Layout**: `map_view_layout` fills the screen with tiles: the view's width is a whole number of
  16-pixel tiles (the panel takes the 80 to 95 pixels left), its height the rest of the screen (the
  last row partly shown). `VIEW_PIXEL_WIDTH/HEIGHT` follow, and go back to 240 x 192 when the map
  mode ends.
- **The panel** (overlay 09) is drawn on a *view* of the screen and background surfaces (a host
  surface 320 wide whose x 240 is the panel's left); below y 200 and right of it the background
  pattern goes on. The minimap moves with it. The menu bar's last column is repeated across;
  the status line takes the whole width. `mouse_screen_area` and `minimap_handle_click` are in C
  with the real places.
- **Message boxes** asking to be centred (`message_run`) run on a 320 x 200 view at the screen's
  centre, the mouse given in the view's coordinates. Pull-down menus open under the menu bar as
  before.
- **The mouse pointer**: the game's own pointer is drawn on the VGA's memory, clipped by
  arithmetic that fails further out (it would write over the palette kept at A000:FC00); in the
  map mode the game works as with a driver's pointer and the pointer is drawn on the display.
- **Resizing**: at the map's waits (the selected unit's blink, the cursor's) a new window size
  redraws the screen at it. Scripts (`src/dos/script.c`) can resize (`screen WxH`) and drag
  (`press X Y`, `move X Y`, `release X Y`); their mouse positions are the screen's (the map mode's,
  or the 320 x 200 one's). `RECOL_WIDE_DEBUG` logs the map mode's starts and ends.

Not done yet: zoom with other tile sizes (step 6), the minimap larger than 56 x 39; messages with
a fixed place (near a unit, the captain's first advice) are where the 320 x 200 screen had them;
the menu bar's titles stay at the left (COLONIZOPEDIA where it was).
