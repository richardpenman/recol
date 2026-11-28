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
