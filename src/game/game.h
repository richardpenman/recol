/* The game's data and the hand-written functions shared between the files of src/game. */
#ifndef RECOL_GAME_H
#define RECOL_GAME_H

#include <stdint.h>

/* ---- the map (map.c) ---- */
int is_inner_tile(int16_t x, int16_t y);        /* on the map, not on its edge */
int is_water(int16_t x, int16_t y);             /* ocean or sea lane */
int16_t occupant_nation(int16_t x, int16_t y);  /* the nation on the tile, or -1 */
int16_t unit_nation_at(int16_t x, int16_t y);   /* the nation whose units are on the tile, or -1 */
int16_t land_region(int16_t x, int16_t y);      /* the region of a land tile, or -1 */
int has_rumour(int16_t x, int16_t y);           /* a Lost City Rumour on the tile */

/* The map's data (map.c, terrain.c). */
enum {
    MAP_WIDTH = 0x853a,              /* words */
    MAP_HEIGHT = 0x853c,
    MAP_TERRAIN_LAYER = 0x015c,      /* far pointers to the layers */
    MAP_FLAGS_LAYER = 0x0160,
    MAP_OCCUPATION_LAYER = 0x0164,
    MAP_VISIBILITY_LAYER = 0x0168,
    VIEW_LEFT = 0x8328,              /* the tiles shown on the screen: words */
    VIEW_TOP = 0x832e,
    VIEW_RIGHT = 0x8804,
    VIEW_BOTTOM = 0x8806,
    /* map_view_layout works these out (the view is 15 x 12 tiles of 16 pixels at zoom 0, twice as
     * many tiles of half the size per zoom level, centred on VIEW_CENTRE_X/Y within the map): */
    VIEW_ZOOM = 0x184,               /* word */
    VIEW_CENTRE_X = 0x17c,           /* words: the tile the view is centred on */
    VIEW_CENTRE_Y = 0x17e,
    VIEW_HIDDEN_TERRAIN = 0x18e,     /* word: 1 to 3 while map_view_show_hidden_terrain steps */
    NATION_VIEWS = 0x948e,           /* per nation 3 words: its view's centre x, y and zoom */
    TERRAIN_SPRITES = 0x16c,         /* far pointer: TERRAIN.SS (16x16 tiles) */
    BACKGROUND_PATTERN = 0x82c,      /* word: a surface record tiled behind the minimap, the panel */
    NATION_COLORS = 0x848,           /* a byte per nation: its colour (the minimap's dots) */
    MINIMAP_LEFT = 0x9ccc,           /* words: the map tile at the minimap's top left (56 x 39 shown) */
    MINIMAP_TOP = 0x9cca,
    MINIMAP_COLORS = 0xa576,         /* a byte per terrain type (0x1d) */
    /* map_view_draw_terrain: the tile being drawn */
    DRAW_TILE_FLAGS = 0xa594,        /* far pointers to its bytes in the map's layers */
    DRAW_TILE_TERRAIN = 0xa598,
    DRAW_TILE_VISIBILITY = 0xa59c,
    DRAW_TILE_X = 0xa5a0,            /* words: the tile */
    DRAW_TILE_Y = 0xa5a2,
    DRAW_TILE_PIXEL_X = 0xa5a4,      /* words: the x of its centre, the y of its bottom row */
    DRAW_TILE_PIXEL_Y = 0xa5a6,
    DRAW_TILE_PARITY = 0xa5a8,       /* word: 0 and 1 in turn across a row */
    DRAW_VISIBILITY_MASK = 0xa89e,   /* byte: 0x10 << the nation drawn for (0: all visible) */
    DRAW_TILE_FLAG_BITS = 0xa89f,    /* bytes: the tile's flags, visibility and terrain */
    DRAW_TILE_VISIBILITY_BITS = 0xa8a0,
    DRAW_TILE_TERRAIN_BITS = 0xa8a1, /* (a coast tile's: a land neighbour's type, see below) */
    DRAW_TILE_TYPE = 0xa8a2,         /* byte: the terrain type shown (terrain_type_shown) */
    DRAW_LAND_NEIGHBOURS = 0xa8a3,   /* byte: the land tiles around a water tile */
    DRAW_LAND_NEIGHBOUR_BITS = 0xa8a6,   /* byte: which (1 << direction, DIRECTION_DX order) */
    DRAW_COAST_CORNERS = 0x2d24,     /* 4 bytes: per corner of a water tile (north-west, north-east,
                                        south-east, south-west) its land: 1 the side before it
                                        clockwise, 2 the diagonal, 4 the side after it */
    DRAW_SPRITE_OFFSET_X = 0x1ea4,   /* bytes: added to a full-size PHYS0 sprite's position (the */
    DRAW_SPRITE_OFFSET_Y = 0x1ea5,   /* quarters of a coast tile) */
    VIEW_MODE = 0x5390,              /* word: 1 in view mode, where the cursor moves freely
                                        (otherwise it is on the selected unit) */
    CURSOR_X = 0x8540,               /* words: the cursor's tile */
    CURSOR_Y = 0x853e,
    CURSOR_SHOWN = 0x929c,           /* word: the cursor blinks (map_cursor_blink) */
    SELECTED_UNIT_BLINKS = 0x1ea2,   /* word: the selected unit is drawn blinking (off while
                                        unit_select_next redraws around it: drawn as any unit) */
    TINY_FONT = 0x89e,               /* far pointers to the fonts (their first byte the height):
                                        FONTTINY */
    LARGE_FONT = 0x268a,             /* FONTINTR */
    VIEW_WIDTH = 0x8544,             /* words: in tiles */
    VIEW_HEIGHT = 0x8546,
    VIEW_TILE_PIXELS = 0x8326,       /* word: 16 >> zoom (copied at DS:5ad4) */
    VIEW_MARGIN_X = 0x832a,          /* words: tiles left empty when the map is smaller than the view */
    VIEW_MARGIN_Y = 0x832c,
    VIEW_DRAW_LEFT = 0x854c,         /* words: the area drawn (the view and a tile around it) */
    VIEW_DRAW_TOP = 0x854e,
    VIEW_DRAW_WIDTH = 0x8548,
    VIEW_DRAW_HEIGHT = 0x854a,
    VIEW_PIXEL_WIDTH = 0x8550,       /* words: the view's area on the screen, from y = 8 */
    VIEW_PIXEL_HEIGHT = 0x8552,
    VIEW_SCREEN_TOP = 8,             /* below the top line */
    VIEW_TILE_PIXELS_COPY = 0x5ad4,  /* word: VIEW_TILE_PIXELS again (the horizontal one) */
    VIEW_SMALL = 0x18a,              /* word: a 5 x 5 view (zoom 0) instead */
    MAP_LARGE = 0x15a,               /* word: the map has more than 12000 tiles (map_update_large_flag);
                                        when 0, the drawn area is the whole map */
    VIEW_SPRITE_SCALE = 0x186,       /* word: 100 >> zoom, the sprites' size in percent
                                        (sprite_draw_scaled below 100) */
    VIEW_SCROLL_STEP = 0x188,        /* word: (5 << zoom) + 5, the tiles the view moves by when
                                        scrolled with the keys (map_handle_key) */
    RUMOUR_SEED = 0x0190,            /* word: where the Lost City Rumours are (0: none) */
};

/* Terrain layer: the low 5 bits are the terrain type (@UNFORESTED, @FORESTED and @OTHER in
 * NAMES.TXT), unless the tile is hills or mountains. */
enum {
    TERRAIN_TYPE_MASK = 0x1f,
    TERRAIN_FIRST_FORESTED = 8,
    TERRAIN_ARCTIC = 0x18,
    TERRAIN_OCEAN = 0x19,
    TERRAIN_SEA_LANE = 0x1a,
    TERRAIN_MOUNTAINS = 0x1b,
    TERRAIN_HILLS = 0x1c,
    TERRAIN_RAISED = 0x20,          /* hills, or with TERRAIN_HIGH mountains */
    TERRAIN_HIGH = 0x80,
    TERRAIN_RIVER = 0x40,
    TERRAIN_MAJOR_RIVER = 0x80,     /* with TERRAIN_RIVER */
};

/* Flags layer. */
enum {
    TILE_HAS_UNITS = 0x01,
    TILE_HAS_SETTLEMENT = 0x02,      /* a colony or a native village */
    TILE_RESOURCE_USED_UP = 0x04,    /* the special resource is gone (a silver deposit becomes a
                                        depleted mine: map_special_resource) */
    TILE_ROAD = 0x08,                /* a road (drawn joining others and settlements; path finding
                                        costs it 1) */
    TILE_WORKED = 0x10,              /* a colonist works it (selected_colony_tile_worked) */
    TILE_PLOWED = 0x40,              /* a pioneer plowed the tile: drawn with PHYS0 sprite 0x96; adds
                                        to the crops (0 to 3) a tile makes (selected_colony_tile_production) */
};

/* Occupation layer: the low 4 bits are the land region (water: 0), the high 4 bits the nation
 * whose units or settlement are on the tile (15: none; 0-3 the European nations). */
enum {
    NO_NATION = 15,
};

/* ---- the game header and the players (read from the save file) ---- */
enum {
    HEADER_FLAGS = 0x5382,      /* word */
    HEADER_FLAG_INDEPENDENCE = 0x01,    /* independence declared (the rebels and tories get names) */
    HEADER_FLAG_INTERVENTION = 0x02,    /* the foreign intervention has come */
    HEADER_FLAG_AMBUSH_HINT = 0x04,     /* the AMBUSHHINT and CONSIDER hint shown */
    YEAR = 0x538a,              /* word: the game's year (compared with 1600, 1790 ...) */
    SEASON = 0x538c,            /* word: the season (its name a string table index at DS:9800) */
    PLAYING_NATION = 0x5394,    /* byte: the nation whose turn it is */
    REVEAL_MAP = 0x53a2,        /* word: the whole map drawn, as no nation sees it (cheat mode) */
    DIFFICULTY = 0x53a6,        /* byte: the difficulty level (@DIFFICULTY in NAMES.TXT) */
    DIFFICULTY_NAMES = 0x8394,  /* a word per level: string table indices */
    CURRENT_FORM = 0x896,       /* far pointer: the form being built or shown (form_add_option) */
    VIEWING_NATION = 0x5396,    /* byte: the nation whose turn is shown */
    PLAYER_NATION = 0x5398,     /* word: the human player's nation (its people become the Rebels) */
    VILLAGE_COUNT = 0x539a,     /* word */
    TORY_NATION = 0x53d2,       /* word */
    FIRST_EVENTS = 0x540a,      /* 32 bits: the game's "firsts" already shown (first_event_show) */
    PLAYERS = 0x540e,           /* the 4 European players: 52-byte records */
    PLAYER_SIZE = 0x34,
    PLAYER_COUNTRY_NAME = 0x18, /* a string */
    PLAYER_CONTROL = 0x31,      /* byte: 0 for a human player */
};

/* ---- names from NAMES.TXT and LABELS.TXT: words holding string table indices ---- */
enum {
    NATIONALITY_NAMES = 0x8d0a,     /* the 4 Europeans' @NATIONALITY ("English") */
    TRIBE_NAMES = 0x8d12,           /* the 8 tribes' @TRIBES: 6 bytes each */
    TRIBE_NAMES_SIZE = 6,
    TRIBE_NAME_PLURAL = 0x00,       /* "Incas" */
    TRIBE_NAME_ADJECTIVE = 0x02,    /* "Inca" */
    TRIBE_NAME_TREASURE = 0x04,     /* "Jewelled Relics" */
    COUNTRY_NAMES = 0x8d42,         /* the 4 Europeans' @COUNTRY ("England") */
    /* (NAMES.TXT @ACTIONS) words: string table indices of the lines of the menu shown entering a village: trade,
       hostile trade, establish a mission, denounce (a format for the mission's people), learn,
       speak with the chief, incite, demand tribute, attack, leave */
    VILLAGE_ACTION_LABELS = 0x932a,
    /* a word per European nation: string table indices (NAMES.TXT @MISSION; MISSION0's first string) */
    MISSION_NATION_NAMES = 0x97f8,
    OTHER_NAMES = 0x2db0,           /* NAMES.TXT @OTHER_NAMES: Forest, River, Major River, Minor
                                       River, Unexplored (LABELS.TXT's words follow at 0x2dba) */
    LABEL_END_OF_TURN = 0x2dbe,
    LABEL_EXPERT = 0x2dc2,
    LABEL_LAKE = 0x2e0a,
    LABEL_HIGH_SEAS = 0x2e32,
    LABEL_VETERAN = 0x2e3c,
    LABEL_NOTHING = 0x2dfa,         /* LABELS.TXT: "Nothing" */
    LABEL_THE = 0x2e02,             /* "The" */
    LABEL_REBEL = 0x2e44,
    LABEL_TORY = 0x2e46,
    LABEL_REBELS = 0x2e66,
    LABEL_TORIES = 0x2e68,
};

/* The screen: the game draws on a 320x200 surface in memory, then copies parts to the VGA. */
enum {
    SCREEN_SURFACE = 0x2da8,        /* the surface record (its width at +2, pixels at +4) */
    BACKGROUND_SURFACE = 0x839e,    /* a second one: what is under the map view, pictures shown in
                                       steps (the voyage) */
};

/* The VGA's memory (segment A000) past the screen's 64,000 bytes is not all pixels. The original
 * keeps the mouse pointer's save-under there (A000:FA00 and FB00: mouse.c), which is the
 * renderer's like the screen before it (A000:0000-FBFF), and from A000:FC00 data: the game's
 * palette (768 bytes: palette_set after a picture with a palette of its own, start.c, options.c,
 * fathers.c ...), a portrait's palette and a scratch area while a message shows one
 * (message_boxes.c), and the colours of the palette's area A000:FF00 kept at FD50
 * (palette_area_save). That part is plain memory, read and written as data, never drawn: the
 * renderer has no target there (docs/RENDERER.md). */
enum {
    VGA_MEMORY_SEGMENT = 0xa000,
    VGA_RENDERED = 0xfc00,              /* the end of the renderer's part */
    KEPT_PALETTE = 0xfc00,              /* the game's palette (768 bytes) */
    KEPT_PALETTE_AREA_SAVED = 0xfd50,   /* palette_area_save's copy of ... */
    KEPT_PALETTE_AREA = 0xff00,         /* ... these 96 bytes */
};

/* A surface (draw.c): a rectangle of 8-bit pixels, as the game's surface record describes it:
 * +0 its height, +2 its width (the bytes per row), +4 a far pointer to its pixels. */
typedef struct {
    int16_t height, width;
    uint16_t segment, offset;       /* the pixels */
    uint8_t *host;                  /* a host surface's pixels (segment HOST_SEGMENT), or NULL */
    int32_t stride;                 /* a host surface's bytes per row */
} Surface;
Surface surface_record(uint16_t segment, uint16_t offset);     /* a record in the emulated memory */
/* The same from the record's four words (as they are pushed when it is passed by value). */
Surface surface_words(uint16_t height, uint16_t width, uint16_t offset, uint16_t segment);
/* Sets a pixel (clipped), on either kind of surface. */
void surface_put_pixel(const Surface *surface, int16_t x, int16_t y, uint8_t colour);

/* ---- the resizable screen (widescreen.c) ----
 * Host surfaces: a surface record whose pixel pointer's segment is HOST_SEGMENT has its pixels in
 * host memory, the offset being a handle; its record gives the size the game sees. The drawing
 * primitives (draw.c) handle both kinds; the original code must never touch a host surface's
 * pixels (it would reach the emulated memory from HOST_SEGMENT:0, a trap with RECOL_HOST_TRAP).
 * In the map mode (the map screen shown, with the resizable screen on) the screen and background
 * surfaces are host surfaces of the window's size: the map fills it, the status panel and the
 * minimap stand at its right edge, the menu bar goes across. */
enum { HOST_SEGMENT = 0xFFFF };   /* (the handles from 0x10: the pixels pointer reaches past 1 MB, which nothing else uses) */
/* The pixels of a host surface (its row 0, column 0), its bytes per row and where it is on the
 * display (a view of the screen has an origin). NULL for an unknown handle. */
uint8_t *host_surface_pixels(uint16_t handle, int32_t *stride, int *origin_x, int *origin_y);
int wide_enabled(void);                 /* the resizable screen is on */
int wide_map_mode(void);
int wide_width(void);                   /* the map mode's screen size */
int wide_height(void);
int wide_view_pixel_width(void);        /* the map view's area (from y = VIEW_SCREEN_TOP) */
int wide_view_pixel_height(void);
int wide_panel_shift(void);             /* how far right of its 320x200 place the panel is (0 outside the map mode) */
/* The screen surface's size as drawn on now (the map mode's, a view's within it), else 320x200. */
int wide_screen_width(void);
int wide_screen_height(void);
void wide_enter_map_mode(void);
void wide_leave_map_mode(void);
/* Copies a rectangle of a host surface to the display (surface_copy_to_vga). */
void wide_show(const Surface *surface, int x, int y, int to_x, int to_y, int width, int height);
/* The status panel's drawing: the screen and background surfaces are views 320 wide whose x 240 is
 * the panel's left on the real screen, nested calls allowed. */
/* At the map screen's waits (a blink): if the window's size changed, the screen is laid out and
 * redrawn at the new size (returns 1). */
int wide_redraw_if_resized(void);
/* Within a view (a message box's), the whole screen for a while (the map redrawn): returns
 * whether it began, for wide_whole_screen_end. */
int wide_whole_screen_begin(void);
void wide_whole_screen_end(int begun);
void wide_panel_begin(void);
void wide_panel_end(void);

/* ---- zoom in the map mode (zoom.c) ----
 * The map's tiles can be drawn at sizes between the original 16, 8, 4 and 2 pixels (zoom 0 to
 * 3): 14, 12, 10 and 6 pixels, reduced from the same tiles and sprites drawn at full size. The
 * game's VIEW_ZOOM then holds a nearby original level (what is drawn on the tiles and how far the
 * view scrolls follow it); VIEW_TILE_PIXELS and VIEW_SPRITE_SCALE the real size. */
int zoom_tile_pixels(void);             /* the map mode's tile size (16 >> VIEW_ZOOM unless zoomed finer) */
int zoom_is_fine(void);                 /* the map mode at a tile size of no original zoom level */
int zoom_full_size(void);               /* the terrain is being drawn at full size, to be reduced */
/* The resizable screen's map mode, the view larger than the map: the sea beyond the map's edges is
 * drawn in the margins (terrain.c). */
int terrain_beyond_map_shown(void);
/* A rectangle of tiles drawn (clipped to the view), widened to the tiles beyond the map's edges
 * drawn with it (those of the margins beside it, where it reaches the view's edges). */
void terrain_beyond_map_extent(int16_t *left, int16_t *top, int16_t *right, int16_t *bottom);
int zoom_colonies_named(void);          /* the colonies' names are shown on the map (zoom 0, or tiles of 10 pixels or more) */
uint16_t zoom_sprite_scale(int tile);   /* VIEW_SPRITE_SCALE for a tile size */
/* The terrain of the tiles x, y, width x height drawn at full size, then reduced onto the
 * background surface (terrain.c's draw_terrain, which it calls back). */
void zoom_draw_terrain_reduced(void (*draw)(int16_t x, int16_t y, int16_t width, int16_t nation, int16_t height),
                               int16_t x, int16_t y, int16_t width, int16_t nation, int16_t height);
uint8_t *zoom_surface_pixels(uint16_t handle, int32_t *stride);    /* its host surfaces, or NULL */
void zoom_mouse_restore(void);          /* the mouse's real place, if map_view_handle_click changed it */
void zoom_cursor_blink(void);           /* map_cursor_blink at a fine tile size */

/* The functions widescreen.c and zoom.c lift for the map mode, as the originals (run with the
 * machine state of the call, without the final return, which their replacement makes). */
void map_view_zoom_to_body(void);       /* map_input.c */
void map_view_handle_click_body(void);
void menu_command_execute_body(void);   /* menu_commands.c */
void unit_draw_body(void);              /* icons.c; the *_plain ones return as the originals (retf n) */
void unit_draw_plain(void);
void village_draw_body(void);
void village_draw_plain(void);
void colony_draw_body(void);
void colony_draw_plain(void);
void screen_redraw_all_body(void);      /* map_cursor.c */
void map_cursor_blink_body(void);
void picture_load_body(void);           /* sprites.c */
void picture_load_into_surface_body(void);
void form_draw_bar_body(void);          /* forms.c */
void message_run_body(void);            /* message_boxes.c (message_run removes its argument: retf 4) */
void screen_dissolve_body(void);        /* screen_effects.c */
void status_panel_draw_body(void);      /* status_panel.c */
void status_panel_show_body(void);
void status_panel_draw_terrain_line_body(void);
void status_panel_draw_feature_line_body(void);
void status_panel_draw_end_of_turn_body(void);
void status_panel_draw_cargo_body(void);
void status_panel_draw_background_body(void);

/* The status line (segment 0009): text gathered word by word, then shown at the top. */
enum {
    STATUS_TEXT = 0x2d54,           /* the text */
    STATUS_SEPARATOR = 0x4d,        /* " " */
    STATUS_VISIBLE = 0x4a,          /* byte */
    STATUS_WAIT_FOR_BUTTONS = 0x4b, /* byte: shown while a button was down: kept until released */
    STATUS_KIND = 0x4c,             /* byte: status_show's argument */
    STATUS_HIDE_TIME = 0x2da4,      /* long: the clock when it goes */
    STATUS_AREA_WIDTH = 0x2cc6,     /* words: where it is shown */
    STATUS_AREA_HEIGHT = 0x2cc8,
    STATUS_AREA_X = 0x2cca,
    STATUS_AREA_Y = 0x2ccc,
    STATUS_BACKGROUND = 0x14ba,     /* word: a surface record under the status line, or 0 */
};

/* Sound: the options (GAME.TXT's SOUNDOPTIONS, kept in the header's byte 0x5386) and the music,
 * which plays tracks of a mood (1 to 7) chosen at random. */
enum {
    EVENT_MUSIC_ON = 0xa0,          /* word */
    BACKGROUND_MUSIC_ON = 0xa2,     /* word */
    SOUND_EFFECTS_ON = 0xa4,        /* word */
    SOUND_EVENT_MUSIC = 0x20,       /* sound commands needing the event music on */
    SOUND_EFFECT = 0x40,            /* sound commands needing the sound effects on */
    SOUND_NEXT_TRACK = 1,           /* the command that ends the track (the next one starts) */
    MUSIC_REQUESTED_TRACK = 0x94,   /* word */
    MUSIC_TRACK = 0x96,             /* word: the track playing */
    MUSIC_MOOD_AFTER = 0x98,        /* word: the mood after the next track */
    MUSIC_NEXT_MOOD = 0x9a,         /* word */
    MUSIC_MOOD = 0x9c,              /* word: the mood playing */
    MUSIC_PLAY_ONCE = 0x9e,         /* word: event music without the background music: once */
};

/* Input. */
enum {
    QUIT_REQUESTED = 0x828,         /* byte: Alt+X or Alt+Q was pressed */
    WAIT_TIMES_OUT = 0x826,         /* word: wait_for_key_or_click gives up after WAIT_TICKS */
    WAIT_TICKS = 120,
    KEY_ALT_Q = 0x110,              /* key_read's codes (the scan code in the high byte) */
    KEY_ALT_X = 0x12d,
    MOUSE_X = 0x7e8,                /* word: the mouse position (mouse_poll) */
    MOUSE_Y = 0x7ea,
    MOUSE_BUTTONS = 0x7e6,          /* word: the buttons down (bit 0: left) */
    MOUSE_RIGHT_PRESS = 0x7e4,      /* word: the last press was not with the left button */
    MOUSE_PRESSED = 0x7ec,          /* word: a button went down at the last poll */
    MOUSE_PREVIOUS_BUTTONS = 0x7ee, /* word */
    MOUSE_CHANGED = 0x7f0,          /* word: moved, pressed or released at the last poll */
    MOUSE_HELD = 0x7f2,             /* word: pressed and not released yet */
    MOUSE_RELEASED = 0x7f4,         /* word: released at the last poll */
    MOUSE_ACTIVE = 0x7f6,           /* word: a button down or just released */
    MOUSE_PREVIOUS_X = 0x7f8,       /* word: before the last poll (-1: none) */
    MOUSE_PREVIOUS_Y = 0x7fa,
    MOUSE_POLL_TIME = 0x7fc,        /* long: the clock at the last poll */
    MOUSE_POINTER_LEVEL = 0xa899,   /* signed byte: shown at 0, hidden below (mouse_pointer_hide) */
    MOUSE_POINTER_DRAWN = 0x92f8,   /* word: the game draws the pointer itself, not the driver */
    TIMER_TICKS = 0x8338,           /* long: counted by the game's timer interrupt (timer_ticks) */
};

/* Colony report options, screen state, the natives' land claims, labels, the sound card and the
   timer's hooks, the mouse pointer's procedures, madspack I/O, tribe and nation statistics. */
enum {
    /* word: colony_report_options_dialog: a bit per GAME.TXT @COLONYOPTIONS line (set: that report
       is off), bits 0x3ff */
    COLONY_REPORT_OPTIONS = 0x5384,
    /* byte: toggled by colony_screen_toggle_numbers and the key handler; copied into
       ICON_ROW_SHOW_NUMBERS while the colony screen draws icon rows */
    COLONY_SCREEN_SHOW_NUMBERS = 0x0336,
    /* word: icon_row_draw/icon_rows_draw also draw the amounts as numbers when set (colony screen,
       reports set it around their drawing) */
    ICON_ROW_SHOW_NUMBERS = 0x0070,
    /* word: colony_screen_set_job_tile sets it; selected_colony_approve_job_change checks the tile's
       native claim and clears it */
    COLONY_SCREEN_JOB_TILE_SET = 0x0bb8,
    /* word: the tile offset (0..4) around the colony, see DS:0bb8 */
    COLONY_SCREEN_JOB_TILE_X = 0x9cce,
    /* word: the y of COLONY_SCREEN_JOB_TILE_X */
    COLONY_SCREEN_JOB_TILE_Y = 0x9cd0,
    /* byte[25]: 5x5 around the colony (5 * x + y, from the top left): the tribe claiming the tile
       or -1; written by
       selected_colony_compute_native_claims, cleared to 0xff when the land is bought
       (approve_job_change), read by colony_screen_draw_land and the tile placement */
    SELECTED_COLONY_NATIVE_CLAIMS = 0x8d9e,
    /* byte[25]: a copy selected_colony_compute_native_claims makes (kept when the land is bought) */
    SELECTED_COLONY_NATIVE_CLAIMS_FOUND = 0x8d84,
    /* word: set while colony_screen_colonist_job_menu runs: a colonist joining then does not get
       Sieur de La Salle's free stockade (selected_colony_set_colonist_job) */
    COLONY_SCREEN_JOB_MENU_OPEN = 0x035c,
    /* byte: selected_colony_tile_production counts the mining of minerals and silver deposits in
       it (selected_colony_compute_production sets it first; colony_process_turn counts it down:
       probably the resources' depletion) (less certain) */
    RESOURCE_MINING = 0xa896,
    /* selected_colony_compute_production: what the colony's own tile makes (shown by
       colony_screen_draw_land): bytes, its food, its other goods (signed: a cargo, -1 none) and
       their amount */
    COLONY_TILE_FOOD = 0xa891,
    COLONY_TILE_OTHER_CARGO = 0xa893,
    COLONY_TILE_OTHER_AMOUNT = 0xa894,
    /* byte: the food the fishermen make (colony_screen_draw_population) */
    FISHERMEN_FOOD = 0xa895,
    /* byte: liberty bells added to the production (selected_colony_building_output; cleared by
       selected_colony_compute_production) (less certain) */
    EXTRA_BELLS = 0xa892,
    /* word: selected_colony_place_colonist_on_best_tile's result: the chosen tile's production;
       ai_colony_plan and colony_screen_colonist_job_menu read it */
    BEST_TILE_PRODUCTION = 0x8dbe,
    /* word: its best score (ai_colony_plan rescales and compares it) */
    BEST_TILE_SCORE = 0x8dc0,
    /* byte: 1 while selected_colony_place_colonist_on_best_tile tries tiles;
       selected_colony_set_tile_worker tests it (less certain) */
    COLONY_TRIAL_PLACEMENT = 0x034d,
    /* word: 1 during ai_colony_plan's placement (set at 17a9, cleared at 2a63); the tile placement
       scores differently while set (less certain) */
    AI_COLONY_PLANNING = 0x035e,
    /* word: cleared by europe_screen_click_exit and when a ship sails (europe_ship_set_sail), set by
       the key handler (less certain) */
    EUROPE_SCREEN_RUNNING = 0x9e38,
    /* word: 0 market, 1 docks, 2 dock units: which europe_screen_blink redraws; set by the click
       handlers, cycled by the key handler (COLONY_SCREEN_FOCUS's twin) */
    EUROPE_SCREEN_FOCUS = 0x0f9a,
    /* word: toggled by europe_screen_blink, tested by the three draw functions */
    EUROPE_SCREEN_BLINK = 0x9e40,
    /* word: the y of the next line of the buy/sell receipt (europe_screen_receipt_clear/_next_line) */
    EUROPE_SCREEN_RECEIPT_Y = 0x0fc8,
    /* word: set before choice lists (train, recruit, purchase, job and production menus, next
       father); message_draw_help_hint shows "(F1 for Help)" and message_run handles the key */
    MESSAGE_HELP_AVAILABLE = 0x1f66,
    /* word: LABELS.TXT "(F1 for Help)" (calibrated with LABEL_REBELS = 0x2e66: line 15 + (addr -
       0x2dba)/2) */
    LABEL_F1_FOR_HELP = 0x2f34,
    /* word: LABELS.TXT @CTITLE "BUY" (the colony production box's first button) */
    LABEL_BUY = 0x93a2,
    /* word: @CTITLE "CHANGE" */
    LABEL_CHANGE = 0x93a4,
    /* byte[6][4]: {building, output, input, output}: armory tools->muskets, blacksmith's house
       ore->tools, fur trader's house furs->coats, distiller sugar->rum, tobacconist tobacco->cigars,
       weaver cotton->cloth; ai_colony_needs_better_factory */
    AI_FACTORY_CHAINS = 0x0864,
    /* byte[29]: nation_count_specialties: the nation's units and colonists per specialty */
    SPECIALTY_COUNTS = 0x9430,
    /* byte[8]: tribe_gather_statistics: the sum of the tribe's villages' populations (next to
       TRIBE_VILLAGE_COUNTS 0x962a) */
    TRIBE_POPULATIONS = 0x9622,
    /* byte[16]: tribe_gather_statistics: the tribe's villages per land region */
    REGION_VILLAGE_COUNTS = 0x947e,
    /* byte[12]: per nation (tribes at +4): summed unit_combat_strength (byte_add_capped);
       selected_colony_place_colonist_on_best_tile compares it (less certain) */
    NATION_STRENGTH = 0x9180,
    /* byte[12][16]: the same per land region (less certain) */
    NATION_REGION_STRENGTH = 0x918c,
    /* byte: set by sound_driver_link, read by sound_driver_linked */
    SOUND_DRIVER_LINKED = 0x26a2,
    /* byte[16][8]: {id, port word, irq, dma, ?, driver letter, 0}: 0 none 'N', 1 'I', 0x10.. AdLib
       'A', 0x20.. 'P', 0x30.. 'R', 0x38 'G'; 0xff ends; sound_card_driver_letter/_index */
    SOUND_CARDS = 0x26f0,
    /* word: timer_set_sound_driver: the driver's segment; timer_interrupt calls sound_driver_tick
       every 5 ticks while set */
    TIMER_SOUND_DRIVER = 0x92f6,
    /* word: set by timer_interrupt from sound_driver_tick's result; while set the interrupt calls
       sound_driver_service */
    TIMER_SOUND_SERVICE = 0x92f4,
    /* byte: timer_interrupt counts it down from 5 */
    TIMER_SOUND_COUNTDOWN = 0x0376,
    /* word: near procedure set by mouse_initialize (mouse_pointer_erase_vga); also 07dc draw
       (mouse_pointer_draw_vga), 07de screen_show_merge_pointer, 07e0 screen_show_copy_rows, 07e2 the
       redraw */
    MOUSE_POINTER_ERASE_PROC = 0x07da,
    /* word: see DS:07da */
    MOUSE_POINTER_DRAW_PROC = 0x07dc,
    /* byte: mouse_pointer_hold/_release set and clear it; mouse_driver_callback only records the
       position while set */
    MOUSE_POINTER_HELD = 0x058a,
    /* word: with MOUSE_POINTER_X (0x92fc): the pointer's position (mouse_driver_callback) */
    MOUSE_POINTER_Y = 0x92fe,
    /* byte[256]: the 16x16 pointer composed by mouse_pointer_compose (0xff transparent) */
    MOUSE_POINTER_IMAGE = 0x06d4,
    /* long: bytes written by madspack_write_memory/_file */
    MADSPACK_OUTPUT_COUNT = 0xa628,
    /* long: bytes the output may still take (-1: unlimited) */
    MADSPACK_OUTPUT_LIMIT = 0xa62c,
    /* long: bytes left to read (-1: unlimited) */
    MADSPACK_INPUT_LIMIT = 0xa630,
    /* long: bytes read */
    MADSPACK_INPUT_COUNT = 0xa634,
    /* far: madspack_write_memory's destination */
    MADSPACK_OUTPUT_POINTER = 0xa63e,
    /* far: madspack_read_memory's source */
    MADSPACK_INPUT_POINTER = 0xa648,
    /* far: madspack_set_work_buffer's second argument (the first, the buffer, at DS:245a);
       madspack_release_work_buffer calls it */
    MADSPACK_WORK_BUFFER_RELEASE = 0x245e,
};

/* The colony and Europe screens' input state, the C library's files and vectors, the game's
   folder, the string table and others. */
enum {
    /* word: colony_screen_area_at_mouse's result kept at a press (0 population, 1 land, 2 buildings,
       3 tabs, 4 information, 5 goods, 6 a dragged colonist, 7 dragged goods, 8 port, 9 exit, 10
       name); DS:8d56 a copy */
    COLONY_SCREEN_MOUSE_AREA = 0x8d54,
    /* word: set by colony_screen_drag_colonist/_goods (pointer image changed), cleared by
       colony_screen_end_drag */
    COLONY_SCREEN_DRAGGING = 0x0344,
    /* word: colony_screen_run loops while set (1 at entry); colony_screen_click_exit and the Escape
       key clear it */
    COLONY_SCREEN_RUNNING = 0x0346,
    /* word: tested after colony_screen_run's loop: colony_delete(SELECTED_COLONY) (an abandoned
       colony) (less certain) */
    COLONY_SCREEN_DELETE_COLONY = 0x0348,
    /* word: the land panel's cursor tile offset (selected_colony_colonist_tile's x, DS:0332 the y)
       used by colony_screen_put_colonist_on_tile and the key handler */
    COLONY_SCREEN_LAND_CURSOR_X = 0x0330,
    /* word: see DS:0330 */
    COLONY_SCREEN_LAND_CURSOR_Y = 0x0332,
    /* word: europe_screen_area_at_mouse's result at a press (8 a dragged ship, 9 a ship at sea, 10
       dragged goods, 0xf none); DS:9e3c a copy */
    EUROPE_SCREEN_MOUSE_AREA = 0x9e3a,
    /* word: set by europe_screen_drag_goods/_ship (pointer image changed) */
    EUROPE_SCREEN_DRAGGING = 0x9e3e,
    /* word: unit_find_nearest_of_nation stores the distance (map_distance) to the unit found (9999
       none) */
    NEAREST_UNIT_DISTANCE = 0x8cf8,
    /* byte: unit_defence_strength ORs 8 (village), 0x10 (tribe level > 1), 0x20 (village flag 4) ...
       for combat_show_analysis (less certain) */
    DEFENCE_BONUS_FLAGS = 0x8d02,
    /* bytes: indexed by selected_colony_town_hall_level: the number of COLONY_TILE_DX/DY tiles a
       colony covers (selected_colony_covers_tile, ai code) (less certain) */
    TOWN_HALL_TILE_COUNTS = 0x0329,
    /* records: Microsoft C _iob: 8-byte FILE records (ptr, count, base, flags +6, handle +7) to
       DS:2a4e; DS:2916 stdout (crt_putchar), DS:291e stderr, DS:292e stdprn (crt_stbuf); per-handle
       extra at DS:29ae + (FILE - DS:290e) */
    CRT_IOB = 0x290e,
    /* bytes: Microsoft C _osfile: a byte per DOS handle (0x40 device, 2 ...) tested by crt_ftbuf,
       cleared by crt_rewind */
    CRT_HANDLE_FLAGS = 0x27bb,
    /* word: crt_fseek sets 0x16 (EINVAL) for a bad origin */
    CRT_ERRNO = 0x27ac,
    /* chars: "$MPOP.$" copied by surface_area_write_temp_file / surface_area_read_temp_file before
       the digit (DS:263e: a byte per slot 0-9 in use) */
    TEMP_FILE_NAME = 0x2634,
    /* word: palette_write_range writes at most this many colours per vertical retrace (less certain) */
    PALETTE_COLORS_PER_RETRACE = 0x0806,
    /* word: european_nations_init random_reseed(DS:83a6) before choosing the prices (less certain) */
    GAME_RANDOM_SEED = 0x83a6,
    /* chars: the game's folder: program_run_opening / program_run_closing append " -p:" and it when
       DS:036c is set (also the file paths' prefix, per re/names.txt's header) */
    GAME_FOLDER = 0x84fe,
    /* word: tested before appending GAME_FOLDER to the chained programs' command lines and to file
       names */
    GAME_FOLDER_SET = 0x036c,
    /* word: the colonist under the mouse at the press (colony_screen_click_population), set with
       COLONY_SCREEN_SELECTED_COLONIST by colony_screen_drag_colonist */
    COLONY_SCREEN_PRESSED_COLONIST = 0x8d7e,
    /* long: colony_screen_run: clock_ticks + 8 at a press; colony_screen_click_population starts
       dragging once the clock passes it */
    COLONY_SCREEN_DRAG_TIME = 0x8d5e,
    /* byte: colony_screen_update: when set after the mouse handling, colony_screen_draw_buildings */
    COLONY_SCREEN_REDRAW_BUILDINGS = 0x0b9b,
    /* byte: colony_screen_update: colony_screen_draw_goods */
    COLONY_SCREEN_REDRAW_GOODS = 0x0b9d,
    /* byte: colony_screen_update: colony_screen_draw_land */
    COLONY_SCREEN_REDRAW_LAND = 0x0b9f,
    /* word: europe_screen_click_ships_at_sea: the ship picked up (with DS:9e44 the area it came
       from), moved by unit_move_to / unit_stack_move_to on the drop (less certain) */
    EUROPE_SCREEN_DRAGGED_UNIT = 0x9e42,
    /* word: the mouse area (DS:9e3a) a ship was dragged from (less certain) */
    EUROPE_SCREEN_DRAG_SOURCE = 0x9e44,
    /* struct: string_table_create: arena_create of the string table's block into this record;
       DS:2d52 its used size reset to 0 (less certain) */
    STRING_TABLE_ARENA = 0x2d40,
    /* word: set to 0 by string_table_create (less certain) */
    STRING_TABLE_USED = 0x2d52,
    /* word: passed by crt_execv as the environment to the exec code (Microsoft C environ) (less
       certain) */
    CRT_ENVIRON = 0x27d3,
    /* far pointer: crt_restore_vectors: INT 21h AX=2500h with DS:DX from it (the divide-error vector
       saved at start-up) */
    CRT_SAVED_INT0 = 0x279e,
    /* far pointer: crt_restore_vectors calls it (BX=2) when DS:2b28 (its segment) is nonzero (less
       certain) */
    CRT_TERMINATE_HOOK = 0x2b26,
};

/* Start-up, the map file, the world options, icon rows, ship lifts, the mouse driver, the timer,
   palette cycling, the sound driver, XMS and the stack. */
enum {
    /* word: program_run/tile_sheet_load set it to the start-up step being done (0x13-0x1e, 0x321,
       0x322); program_main prints it as "Exit value: %d" */
    STARTUP_ERROR = 0x0822,
    /* chars: "viceroy" (program_main) or the command line's; map_load/map_save put ".MP" on it
       (file_name_set_extension), new_game_create copies "AMER2.MP" */
    MAP_FILE_NAME = 0x8554,
    /* long: the size of each map layer map_allocate_layers allocates and game_save_file writes */
    MAP_LAYER_BYTES = 0x0180,
    /* records: 16-byte records per terrain type from NAMES.TXT (names_read_terrain_type): +0 the
       name (string table), +2 the movement cost byte (read by ovl07's move code)... */
    TERRAIN_TYPES = 0x2f74,
    TERRAIN_TYPE_YIELDS = 0x07,     /* bytes: what a colonist makes there, by outdoor job (0 to 8) */
    /* words: a string table index per European nation (NAMES.TXT HOMEPORT): status_show_unit_sailing
       "Sailing For <port>" */
    HOME_PORT_NAMES = 0x838c,
    /* words: the CUSTOMIZE NEW WORLD choice (0-2) per option (Land Mass, Land Form, Temperature,
       Climate); world_options_choose, opening_menu randomises them */
    WORLD_OPTIONS = 0x1e7e,
    /* words: string table indices of "Land Mass" ... "Climate" (LABELS.TXT), drawn by
       world_options_draw_choice */
    WORLD_OPTION_NAMES = 0x2eda,
    /* words: 3 per option: "Small", "Moderate", "Large", "Archipelago" ... (index option*3+choice) */
    WORLD_OPTION_CHOICE_NAMES = 0x2ee2,
    /* word: the entries icon_rows_add put in the three arrays below (icon_rows_clear: 0) */
    ICON_ROWS_COUNT = 0x2ce0,
    /* words: per entry the number of icons (icon_rows_add's DX) */
    ICON_ROWS_AMOUNTS = 0x2cce,
    /* words: per entry the icons shown crossed (icon_rows_add's BX) */
    ICON_ROWS_DEFICITS = 0x2ce2,
    /* words: per entry the ICONS.SS sprite (low 12 bits) and flags 0x4000/0x8000 */
    ICON_ROWS_ICONS = 0x2cf4,
    /* word: set while ship_lift_with_passengers runs (against recursion) */
    SHIP_LIFT_ACTIVE = 0x0200,
    /* byte: set once selected_colony_cache_tiles_in_reach filled DS:8df0 */
    SELECTED_COLONY_REACH_CACHED = 0x034c,
    /* bytes: 5x5 bytes: selected_colony_tile_in_reach of each tile around the selected colony */
    SELECTED_COLONY_TILE_REACH = 0x8df0,
    /* word: selected_colony_count_carriers (set by selected_colony_check_tiles) */
    SELECTED_COLONY_CARRIER_COUNT = 0x033c,
    /* words: reset to 0 with the carrier count: the ship in port whose holds the colony screen
       shows, and the one the port panel's keyboard cursor is on (colony_screen_draw_port) */
    COLONY_SCREEN_SELECTED_SHIP = 0x033e,
    COLONY_SCREEN_SHIP_CURSOR = 0x0340,
    /* word: the unit selected among the units on the colony's tile (not ships) shown in the
       information panel (colony_screen_draw_units_present); reset when it reaches their count
       (selected_colony_count_tile_units) */
    COLONY_SCREEN_SELECTED_UNIT = 0x8d7a,
    /* long: saved with the game; with a colony's position it seeds the random numbers
       (selected_colony_seed_random); DS:917a the value random_reseed gets first */
    WORLD_RANDOM_SEED = 0x8d80,
    RANDOM_RESEED_VALUE = 0x917a,
    /* word: the mode video_set_mode was last given; program_run passes it to mouse_initialize when
       shutting down */
    VIDEO_MODE = 0x83aa,
    /* word: mouse_initialize: -1 when the INT 33h driver answered and the mouse is enabled, else 0 */
    MOUSE_PRESENT = 0x83ac,
    /* record: surface record 16x16 (pixels at 1c6a:06d4) the pointer image is drawn into
       (mouse_pointer_set_image) */
    MOUSE_POINTER_SURFACE = 0x9300,
    /* word: mouse_pointer_set_hot_spot (0-15); DS:0592 the y */
    MOUSE_HOT_SPOT_X = 0x0590,
    /* word: the pointer position the event handler stores (DS:92fe the y) */
    MOUSE_POINTER_X = 0x92fc,
    /* far pointer: the function the timer interrupt calls (timer_set_callback; palette_cycle_step) */
    TIMER_CALLBACK = 0x92e4,
    /* word: -1 after timer_install, 0 after timer_uninstall */
    TIMER_INSTALLED = 0x0379,
    /* word: palette_cycle_reset's argument: palette_cycle_step rotates colours while set */
    PALETTE_CYCLING = 0x0372,
    /* far pointer: the palette palette_cycle_step rotates and writes */
    PALETTE_CYCLE_PALETTE = 0x036e,
    /* struct: CYCLE.DAT (0x22 bytes, palette_cycles_load): a word count, then 4-byte cycles (first
       colour, length, ...) at DS:92a0 */
    PALETTE_CYCLES = 0x929e,
    /* word: the loaded sound driver's segment (sound_driver_load), 0 when none */
    SOUND_DRIVER_SEGMENT = 0x2604,
    /* far pointers: 5 far pointers into the sound driver (sound_driver_link): init, command,
       shutdown, ... */
    SOUND_DRIVER_ENTRIES = 0xa654,
    /* byte: replaces '#' in "#SOUND.COL" (sound_initialize); set by a command line option */
    SOUND_DRIVER_LETTER = 0x2608,
    /* word: nonzero when the XMS driver's entry (far pointer DS:26e8) can be called */
    XMS_AVAILABLE = 0x26e4,
    /* far pointer: the XMS driver's entry point (called with AH = function) */
    XMS_ENTRY = 0x26e8,
    /* word: the UMB segments kept at DS:a66a (16 at most) */
    XMS_UPPER_BLOCK_COUNT = 0x2770,
    /* word: the stack's lowest address: stack_clear_unused / stack_measure_unused work from it to SP */
    STACK_LIMIT = 0x27e6,
    /* word: PIT ticks per vertical retrace, measured by palette_measure_speed */
    RETRACE_TICKS = 0x0802,
    /* word: 1 while palette_read_vga reads the DAC (palette_cycle_step waits) */
    PALETTE_READING = 0x0808,
    /* word: 1 when COLONIZE=MULTI in the environment or the command line option says so
       (program_main) */
    MULTI_ENVIRONMENT = 0x201e,
};

/* The voyage from Europe at the start of a game: the pictures LEVN0001 to LEVN0010. */
enum {
    VOYAGE_DONE = 0x8a,             /* word: the last picture, a key or a click */
    VOYAGE_FRAME = 0x8c,            /* word: the picture shown, 1 to 10 */
    VOYAGE_FRAME_TIME = 0x90,       /* long: the clock when it was shown (negative: not yet) */
    VOYAGE_FRAMES = 10,
    VOYAGE_FRAME_TICKS = 570,       /* how long each is shown */
};

/* The text files (overlay 24): the one open, the line read and the field being read from it. */
enum {
    TEXT_FILE = 0x2014,             /* word: the FILE of the open text file, or 0 (text_file_close) */
    TEXT_FILE_LINE = 0x833c,        /* 80 chars: the last line read */
    TEXT_FILE_CURSOR = 0xa608,      /* word: where text_file_read_field continues in the line */
    TEXT_FILE_FIELD = 0xa5b8,       /* chars: the field text_file_read_field copied (up to ',') */
};

/* Sprite sheets (overlay 27): the sprite arena (0x13880 bytes) and the sheets kept loaded. */
enum {
    SPRITE_ARENA = 0x23c6,          /* far pointer: the block (sprite_arena_create) */
    SPRITE_ARENA_NEXT = 0xa616,     /* far pointer: where the next sheet goes */
    SPRITE_ARENA_FREE = 0x23ca,     /* long: bytes left */
    SPRITE_ARENA_COUNT = 0x23ce,    /* word: the sheets in it */
    SPRITE_ARENA_SIZE = 0x13880,
    PHYS0_SPRITES = 0x174,          /* far pointers to sprite sheets: PHYS0.SS */
    ICON_SPRITES = 0x83e,           /* ICONS.SS */
    BUILDING_SPRITES = 0x842,       /* BUILDING.SS */
    SPRITE_LOAD_ERROR = 0x23f0,     /* word: -1 not opened, -2 not read, -4 no memory (sprite_sheet_load) */
    SPRITE_PALETTE_DESTINATION = 0x23f2,    /* far pointer: where sprite_sheet_load puts the palette */
    MADSPACK_COMPRESSION = 0x26ca,  /* word: the current entry's compression (0: stored) */
    PRESERVED_SURFACE = 0x2d28,     /* surface record: the screen under a pull-down menu or a message
                                       ("$preserv", surface_save_area) */
};

/* The colours of the menu bar (MENUCOLR.SS, form_load_colors) and of the messages (TEXTCOLR.SS,
 * message_load_colors): a word per sprite 1 to 7. */
enum {
    MENU_COLORS = 0x149c,
    MESSAGE_COLORS = 0x1f3c,
};

/* How the next message is made (overlay 23), and the text and number typed into one. */
enum {
    MESSAGE_NEXT_FLAGS = 0x1f56,    /* word, reset when used: 4 check boxes, 8 the screen not saved,
                                       0x10 transparent, 0x20 shown later */
    MESSAGE_NEXT_X = 0x1f58,        /* words: where the next box goes (-1: centred) */
    MESSAGE_NEXT_Y = 0x1f5a,
    MESSAGE_HIGHLIGHT = 0x1f62,     /* word: text drawn in the highlight colour ('{' to '}') */
    MESSAGE_TRANSPARENT = 0x1f8a,   /* word: no box: what is under it is BACKGROUND_SURFACE */
    MESSAGE_FONT = 0x1f9e,          /* far pointer: the font of message_load's messages */
    MESSAGE_ARENA_SIZE = 0x1fa2,    /* word */
    MESSAGE_INPUT_MODE = 0x2008,    /* word: 1 while message_show_text_input runs */
    MESSAGE_INPUT_DEFAULT = 0xa5b4, /* word: near pointer to the text first shown */
    MESSAGE_INPUT_LENGTH = 0xa5b6,  /* word: the most characters */
    MESSAGE_INPUT_NUMBER = 0x9cc8,  /* word: the number typed (message_show_number_input) */
    MESSAGE_INPUT_TEXT = 0x9820,    /* chars: the text typed (message_show_text_input) */
};

/* The colony and Europe screens: the panel with the keyboard focus, which blinks; what is shown. */
enum {
    COLONY_SCREEN_OPEN = 0x890,     /* word: while colony_screen_run runs (the map in its land
                                       panel: colonies drawn without their labels) */
    COLONY_SCREEN_FOCUS = 0x32e,    /* word: 0 land, 1 population, 2 port, 3 information, 4 goods */
    COLONY_SCREEN_BLINK = 0x334,    /* word: the focused panel's blink phase */
    COLONY_SCREEN_INFO_MODE = 0x337,    /* byte: the information panel: 0 production, 1 the units
                                           there, 2 what is being built */
    COLONY_SCREEN_BLINK_TIME = 0x8d5a,  /* long: the clock at the next blink */
    COLONY_SCREEN_SELECTED_COLONIST = 0x8d7c,   /* word */
    EUROPE_SCREEN_BLINK_TIME = 0x9e30,  /* long */
    EUROPE_DOCK_UNIT_COUNT = 0x9e2a,    /* word: the units (not ships) on the docks */
    EUROPE_DOCK_SCROLL = 0x9e2c,    /* word: the first dock unit shown */
    EUROPE_BUTTON_HIGHLIGHT = 0x9e2e,   /* word: the button under the mouse: 0 recruit, 1 purchase, 2 train */
    EUROPE_SHIP_COUNT = 0xfa2,      /* word: the nation's ships in Europe */
    EUROPE_UNIT_COUNTS = 0x945a,    /* a byte per European nation: its units in Europe */
    NEAREST_DISTANCE = 0x8db8,      /* word: the distance to what colony_find_nearest found */
    SCORE_ICON_X = 0x2d0e,          /* words: where score_draw_next_icon draws */
    SCORE_ICON_Y = 0x2d10,
};

/* The turn and the keyboard (overlays 01, 07). */
enum {
    HUMAN_TURN_ACTIVE = 0x53c4,     /* word: the player's turn goes on while set */
    END_OF_TURN = 0x53c6,           /* word: no unit wants orders ("End of Turn" shown) */
    END_OF_TURN_Y = 0x9e56,         /* word: where "End of Turn" is in the status panel */
    KEY_PRESSED = 0x981e,           /* word: the last key read on the map (upper case) */
    MOVE_REFUSAL = 0x9e4e,          /* word: why unit_check_move refused (0: it did not) */
    DEBUG_FLAGS = 0x894,            /* word: 7 bits (the cheat menu's debug_flags_dialog) */
};

/* The Colonizopedia (overlay 22): its 216 entries. */
enum {
    PEDIA_ENTRY_NAMES = 0x1ea6,     /* far pointers: a word per entry, a string table index */
    PEDIA_ENTRY_KINDS = 0x1eaa,     /* a byte per entry: 0 goods, 1 unit, 2 terrain, 3 job, 4 building,
                                       5 founding father, 6 others */
    PEDIA_ENTRY_SUBTYPES = 0x1eae,  /* a byte per entry: which of its kind */
    PEDIA_ENTRY_COUNT = 0xa5aa,     /* word */
    PEDIA_FIRST_COLUMN = 0xa5ac,    /* word: the first of the 3 columns of 24 shown */
    PEDIA_CONCEPT_NAMES = 0x935c,   /* a word per game concept (the "other" entries, PEDIA.TXT's MISCELLANEOUS):
                                       string table indices */
    PEDIA_CONCEPT_COUNT = 0x846,    /* word: their number */
    /* the overlay's strings */
    PEDIA_TEXT_SECTION = 0x1eb2,    /* "PEDIA": the categories' names in PEDIA.TXT */
    PEDIA_TEXT_FILE = 0x1eb8,       /* "PEDIA" */
    PEDIA_MESSAGE_FILE = 0x1ebe,    /* "PEDIA": the pages' texts */
    WOOD_PANEL_PICTURE = 0x1ec4,    /* "WOODPANL" */
    PEDIA_SECTION_CARGO = 0x1ecd,   /* "CARGO", "UNIT" ...: the pages' messages, with the number */
    PEDIA_SECTION_UNIT = 0x1ed3,
    PEDIA_SLASH = 0x1ed8,           /* "/" (twice) */
    PEDIA_SLASH_2 = 0x1eda,
    PEDIA_SECTION_TERRAIN = 0x1edc,
    PEDIA_FOREST_SPRITES = 0x1ee4,  /* 3x3 bytes: the PHYS0.SS forest (hills, mountains) sprite of each
                                       place of the terrain page's picture, from 0x41 (0x31, 0x21) */
    PEDIA_SECTION_JOB = 0x1eed,
    PEDIA_SECTION_BUILDING = 0x1ef1,
    PEDIA_SECTION_FATHER = 0x1efa,
    PEDIA_SECTION_MISC = 0x1f01,
    WOODCUT_PICTURE_PREFIX = 0x1f06,    /* "WDCUT" (the event's number in 2 digits follows) */
    WOODCUT_PICTURE_EXTENSION = 0x1f0c, /* "SS" */
    WOODCUT_FONT_NAME = 0x1f0f,     /* "FONT-NP" */
    WOODCUT_FRAME_NAME = 0x1f17,    /* "WOODFRAM" */
    WOODCUT_PLATE_NAME = 0x1f20,    /* "NAMEPLAT" */
    WOODCUT_TEXT_SECTION = 0x1f29,  /* "WOODCUT" */
    WOODCUT_TEXT_FILE = 0x1f31,     /* "WOODCUT" */
    WOODCUT_YEAR_SEPARATOR = 0x1f39,    /* ": " */
    /* LABELS.TXT words (string table indices) */
    LABEL_AND = 0x2e8e,
    LABEL_PEDIA_TITLE = 0x2e92,     /* "ENCYCLOPEDIA OF COLONIZATION" */
    LABEL_PEDIA_MORE = 0x2e94,      /* "(More)" */
    LABEL_PEDIA_EXIT = 0x2e96,      /* "(Exit)" */
    LABEL_FISH = 0x2f1c,
    LABEL_WITH = 0x2f1e,
    LABEL_COMBAT = 0x2f20,
    LABEL_ATTACK = 0x2f22,
    LABEL_CARGO_HOLDS = 0x2f24,
    LABEL_MOVES = 0x2f26,
    LABEL_PLOW = 0x2f28,
    LABEL_RIVER = 0x2f2a,
    LABEL_COAST = 0x2f2c,
    LABEL_MOVE_COST = 0x2f2e,
    LABEL_DEFENCE_BONUS = 0x2f30,   /* "Defense or Ambush Bonus" */
    LABEL_PREREQUISITE = 0x2f32,
    LABEL_PRIME = 0x2f4a,           /* (the name of special resource 4) */
    LABEL_DAMAGED = 0x2f4c,
    RESOURCE_NAMES = 0x930c,        /* a word per special resource: string table indices */
    /* colours (bytes) */
    TEXT_COLOR_DEFAULT = 0x830,
    TEXT_COLOR_HIGHLIGHT = 0x831,
    FRAME_COLOR_INNER = 0x837,      /* the terrain page's picture's double frame */
    FRAME_COLOR_OUTER = 0x839,
    /* the terrain types' records (TERRAIN_TYPES) */
    TERRAIN_TYPE_MOVE_COST = 0x02,  /* byte */
    TERRAIN_TYPE_DEFENCE = 0x03,    /* byte: the defence bonus in quarters */
};
/* The woodcuts (widescreen.c lifts woodcut_show and runs this, pedia_woodcut.c). */
void woodcut_show_body(void);

/* Colonies, founding fathers, independence (overlays 03, 06). */
enum {
    COLONY_ZOOM_REQUESTED = 0xa898,     /* byte: a colony message asked to show the colony */
    NATION_COLONY_COUNTS = 0x9298,      /* a byte per European nation */
    NATION_UNIT_TYPE_COUNTS = 0x924c,   /* per nation 19 bytes: the units of each type built */
    FATHERS = 0x9652,                   /* 25 records of 6 bytes: +0 the name (string table), +2 the
                                           category (0 to 4), +3 to +5 a weight per era */
    FATHER_SIZE = 6,
    FATHER_FIRST_NATION = 0x53a9,       /* a signed byte per father: the first nation he joined */
    FATHER_DISPLAY_ORDER = 0x123a,      /* a byte per father: the Continental Congress's order */
    FATHER_CATEGORY_NAMES = 0x96e8,     /* a word per category: string table indices */
    REBEL_PERCENT = 0x53d0,             /* word: the player's (TOOTORY below 50) */
    REBEL_PERCENT_ANNOUNCED = 0x53d8,   /* word: its tens last announced (REBELUP, REBELDOWN) */
    INTERVENTION_NATION = 0x53d4,       /* word: the nation that intervenes (CONSIDER) */
    MERCENARY_NATION = 0x53d6,          /* word: the nation offering mercenaries */
    MERCENARY_FORCE = 0x9e46,           /* 4 words: regulars, cavalry, men-of-war, artillery offered */
    REF_UNIT_COUNTS = 0x53da,           /* 4 words: the Royal Expeditionary Force, the same kinds */
    MULTIPLAYER_FLAGS = 0x5381,         /* byte: 0x80 a multi-player game */
};

/* The natives (overlays 11, 12). */
enum {
    TRIBE_VILLAGE_COUNTS = 0x962a,      /* a byte per tribe (0: extinct) */
    VILLAGE_CARGO_SCORES = 0x9e78,      /* a word per cargo: what the selected village pays */
    /* selected_village_compute_trade_values: a word per cargo, from the land around, the people
       and the tribe; VILLAGE_CARGO_SCORES grows with what the village has, this with its needs */
    VILLAGE_CARGO_DEMAND = 0x9e58,
};

/* Trade routes (overlay 18): 74-byte records (the name, +0x21 the stop count, from +0x22 stops of
 * 10 bytes: a colony or 999 for Europe, then the cargo loaded and unloaded). */
enum {
    TRADE_ROUTE_COUNT = 0x53a0,         /* word, in the game header (at most 12) */
    SELECTED_TRADE_ROUTE = 0x9e14,      /* far pointer: trade_route_select's record */
    SELECTED_TRADE_ROUTE_INDEX = 0xa15c,
    SELECTED_TRADE_ROUTE_STOP = 0x9e18, /* far pointer: trade_route_select_stop's */
    SELECTED_TRADE_ROUTE_STOP_INDEX = 0xa15e,
    TRADE_ROUTE_EDITOR_RUNNING = 0xa89d,    /* byte */
};

/* Path finding (overlay 19): a local search, and coarse grids of 4x4 tiles (15 x 18 cells, a bit
 * per direction to a neighbouring cell that can be reached). */
enum {
    PATH_UNIT_TYPE = 0x1dd2,            /* word: the unit type moving */
    PATH_FLAT_COST = 0x1dd4,            /* word: every step costs 1 (as on a road) */
    PATH_NATION = 0x1dd6,               /* word: the nation moving (-1: none) */
    PATH_TARGET_X = 0xa14e,             /* words: where to */
    PATH_TARGET_Y = 0xa14c,
    PATH_DISTANCE = 0xa370,             /* word: the score of the path found */
    PATH_LAND_GRID = 0x85e8,            /* 0x10e bytes */
    PATH_SEA_GRID = 0x86f6,
    REGION_TILE_COUNTS = 0x85c8,        /* 16 words: the land tiles of each land region */
    REGION_FARMLAND_COUNTS = 0x945e,    /* 16 words: those of plains, prairie, grassland, savannah */
    WATER_NEIGHBOUR_X = 0x8dba,         /* words: the water tile tile_next_to_water found */
    WATER_NEIGHBOUR_Y = 0x8dbc,
};

/* ---- the palette, the sound driver, the debug log (overlay 30, hardware.c) ---- */
enum {
    PALETTE_FAST_WRITES = 0x080a,       /* word: the DAC takes a palette with rep outsb (0 after
                                           palette_measure_speed: written a byte at a time) */
    PALETTE_COLOURS_PER_RETRACE = 0x0804,   /* words: palette_measure_speed's result: the palette */
    PALETTE_BYTES_PER_RETRACE = 0x0806,     /* written in one retrace (colours x 14, bytes x 3) */
    PALETTE_SPEED_MEASURED = 0x0800,    /* word */
    MAP_NUMBER_SURFACE = 0x25ac,        /* a surface record over the VGA screen (map_tile_draw_number) */
    READ_BINARY_MODE = 0x25f2,          /* "rb" (palette_load) */
    CYCLES_FILE_MODE = 0x25f6,          /* "rb" */
    CYCLES_FILE_NAME = 0x25f9,          /* "CYCLE.DAT" */
    SOUND_DRIVER_PATH_GIVEN = 0x2606,   /* word: the driver's name is a path (not in the game's folder) */
    DEBUG_LOG_OPENED = 0x25f0,          /* byte: VICEROY.LOG was made this run (appended to after) */
    DEBUG_LOG_NAME = 0x25c4,            /* "VICEROY.LOG", opened "wt" (DEBUG_LOG_CREATE_MODE) */
    DEBUG_LOG_CREATE_MODE = 0x25c1,
    DEBUG_LOG_NAME_AGAIN = 0x25d3,      /* "VICEROY.LOG", opened "at" */
    DEBUG_LOG_APPEND_MODE = 0x25d0,
    DEBUG_LOG_FORMAT = 0x25df,          /* "(%d, %d, %d) %s\n" */
};

/* ---- MADSPACK files (overlay 28: madspack_files.c, madspack_entries.c) ---- */
/* A MADSPACK file's record. */
enum {
    MADSPACK_OPEN = 0x00,           /* word: the file is open */
    MADSPACK_READ_ONLY = 0x02,      /* word: the header is not written back when closed */
    MADSPACK_IN_MEMORY = 0x04,      /* byte: 1 or 2: the "file" is in memory */
    MADSPACK_FILE = 0x06,           /* word: its FILE */
    MADSPACK_POSITION = 0x0c,       /* long: (in memory) */
    MADSPACK_REMAINING = 0x10,      /* long: (in memory: 0x4000ffff) */
    MADSPACK_HEADER = 0x1a,         /* the header written back (0xb0 bytes) */
    MADSPACK_HEADER_SIZE = 0xb0,
    MADSPACK_ENTRY_COMPRESSION = 0x2b,  /* byte */
    MADSPACK_UNKNOWN_08 = 0x08,         /* word: -1 when opened */
    MADSPACK_TOTAL_SIZE = 0x14,         /* long: the entries' sizes added (when read) */
    MADSPACK_NEXT_ENTRY = 0x18,         /* word: the entry madspack_read reads next */
    MADSPACK_ENTRY_COUNT = 0x28,        /* word (in the header) */
    MADSPACK_ENTRIES = 0x2a,            /* 10-byte records (in the header): */
    MADSPACK_ENTRY_RECORD = 10,
    MADSPACK_ENTRY_KIND = 0,            /* byte: the compression (0: stored) */
    MADSPACK_ENTRY_SIZE = 2,            /* long */
    MADSPACK_ENTRY_PACKED_SIZE = 6,     /* long: in the file */
    MADSPACK_HEADER_FIRST_BYTES = 0x10, /* the header's bytes read first (the signature) */
    MADSPACK_SIGNATURE_LENGTH = 12,
};

enum {
    MADSPACK_WORK_BUFFER = 0x245a,  /* far pointer: a buffer the caller lends (0: allocate one) */
    MADSPACK_BUFFER = 0xa622,       /* far pointer: the work buffer in use */
    MADSPACK_BUFFER_SIZE = 0xa626,  /* word */
    MADSPACK_WRITE_PROC = 0xa63a,   /* far pointers: the procedures moving the data out, */
    MADSPACK_READ_PROC = 0xa644,    /*   in */
    MADSPACK_FAB_STATE = 0x26c6,    /* the FAB coder's state */
    /* far pointers to the coders' entries: compressing (stored, FAB), decompressing (stored, FAB
       to a file, to memory from a file, from memory) */
    MADSPACK_COMPRESS_STORED = 0x26cc,
    MADSPACK_DECOMPRESS_STORED = 0x26d0,
    MADSPACK_COMPRESS_FAB = 0x26d4,
    MADSPACK_DECOMPRESS_FAB = 0x26d8,
    MADSPACK_DECOMPRESS_FAB_TO_FILE = 0x26dc,
    MADSPACK_DECOMPRESS_FAB_FROM_MEMORY = 0x26e0,
    MADSPACK_COPY_FAILED = 4,
    MADSPACK_INPUT_FILE = 0xa642,       /* words: the FILEs read from and written to (madspack_transfer) */
    MADSPACK_OUTPUT_FILE = 0xa638,
    MADSPACK_SIGNATURE = 0x240a,        /* "MADSPACK 2.0\x1a": a file's header starts with it, */
    MADSPACK_NEW_SIGNATURE = 0x2418,    /* and a new file's (the same) */
    MADSPACK_LAST_NAME = 0x244c,        /* 13 chars: the file madspack_open opened last */
    MADSPACK_FILES_OPENED = 0x242e,     /* long */
    MADSPACK_BUFFER_NAME = 0x2462,      /* "$pack$": the work buffer's memory_allocate_named name */
    /* the procedures moving the data (resident thunks: their segment and offsets) */
    MADSPACK_PROC_SEGMENT = 0x1b2f,
    MADSPACK_READ_MEMORY_PROC = 0xf10,
    MADSPACK_READ_FILE_PROC = 0xf06,
    MADSPACK_WRITE_MEMORY_PROC = 0xefc,
    MADSPACK_WRITE_FILE_PROC = 0xef2,
    MADSPACK_ERROR_CODER_MISSING = 0xffe3,  /* error_report's codes */
    MADSPACK_ERROR_CODER_FAILED = 0xffe4,
};


/* ---- messages loaded from text files (overlay 23, message_boxes.c) ---- */
enum {
    MESSAGE_SECTION_LOADED = 0x2478,    /* chars: the section message_load loaded last (printed by
                                           error_print_message) */
    MESSAGE_DIRECTIVE_OPTIONS = 0x1fc7, /* message_load's directives (after '@'): "OPTIONS", */
    MESSAGE_DIRECTIVE_PROMPT = 0x1fcf,  /* "PROMPT", "TEXT", "SMALLFONT", "Y", "X", "WIDTH", */
    MESSAGE_DIRECTIVE_TEXT = 0x1fd6,    /* "LENGTH", "CHECKBOX", "DEFAULT" */
    MESSAGE_DIRECTIVE_SMALL_FONT = 0x1fdb,
    MESSAGE_DIRECTIVE_Y = 0x1fe5,
    MESSAGE_DIRECTIVE_X = 0x1fe7,
    MESSAGE_DIRECTIVE_WIDTH = 0x1fe9,
    MESSAGE_DIRECTIVE_LENGTH = 0x1fef,
    MESSAGE_DIRECTIVE_CHECKBOX = 0x1ff6,
    MESSAGE_DIRECTIVE_DEFAULT = 0x1fff,
};

/* ---- path finding (overlay 19, path_finding.c) ---- */
enum {
    PATH_COSTS = 0xa270,                /* 16 x 16 bytes: the local search's costs, from the target
                                           (+1), by (x - target x + 8) * 16 + y - target y + 8 */
    PATH_QUEUE_X = 0xa372,              /* 256 bytes each: the searches' queue of tiles (or cells) */
    PATH_QUEUE_Y = 0xa472,
    PATH_QUEUE_HEAD = 0x2d18,           /* words */
    PATH_QUEUE_TAIL = 0x2d16,
    PATH_COSTS_TARGET_X = 0x2d1a,       /* words: the target PATH_COSTS were found for */
    PATH_COSTS_TARGET_Y = 0x2d1c,
    PATH_CELL_STEPS = 0xa162,           /* 15 x 18 bytes: the coarse search's steps from the target
                                           cell (+1) */
    PATH_START_CELL_X = 0xa572,         /* words: the coarse search's start cell */
    PATH_START_CELL_Y = 0xa574,
    PATH_DEBUG_LOCAL = 0x1df2,          /* words: show the local search's (the coarse search's) */
    PATH_DEBUG_COARSE = 0x1df4,         /* costs on the map (cleared after each step) */
    PATH_DEBUG_LOCAL_FORMAT = 0x1dd8,   /* "(%d,%d)-(%d,%d) %d == %d" */
    PATH_DEBUG_COARSE_FORMAT = 0x1df6,  /* "Far: %d(%d,%d) to (%d,%d) / (%d, %d) off (%d, %d)" */
    PATH_DEBUG_SURFACE = 0x1dca,        /* a surface record over the VGA screen (the debug text) */
    PATH_DEBUG_TWO = 0x1e28,            /* debug_warning's formats for unit_goto_direction's */
    PATH_DEBUG_THREE = 0x1e2c,          /* outcomes: "Two" ... "Seven" */
    PATH_DEBUG_FOUR = 0x1e32,
    PATH_DEBUG_FIVE = 0x1e37,
    PATH_DEBUG_SIX = 0x1e3c,
    PATH_DEBUG_SEVEN = 0x1e40,
    DEBUG_SHOW_LOCAL_PATHS = 0x10,      /* DEBUG_FLAGS bits */
    DEBUG_SHOW_COARSE_PATHS = 0x20,
    DEBUG_REPORT_GOTO_STEPS = 0x40,
};

/* The computer players (overlays 13, 14): goals of 4 bytes (x, y, kind (0xff: none), priority),
 * sorted by priority. */
enum {
    AI_GOALS = 0x98b0,                  /* 4 nations x 64 */
    AI_LOCAL_GOALS = 0x9eaa,            /* 4 nations x 16 */
    AI_CANDIDATES = 0xa0dc,             /* 16 of 6 bytes: word key (-1: none), word priority */
    NATION_RANKS = 0x917c,              /* a byte per European nation: its place */
    AI_GOAL_SIZE = 4,
    AI_GOAL_X = 0, AI_GOAL_Y = 1, AI_GOAL_KIND = 2, AI_GOAL_PRIORITY = 3,  /* bytes (priority signed) */
    AI_CANDIDATE_SIZE = 6,
    AI_CANDIDATE_KEY = 0, AI_CANDIDATE_PRIORITY = 2,                       /* words */
    /* NAMES.TXT @LEADERNAME's three columns: per European nation 3 signed bytes */
    LEADER_TRAITS = 0x9566,
    LEADER_TRAITS_SIZE = 3,
    LEADER_AGGRESSION = 0,              /* 1 aggressive, -1 friendly */
    LEADER_EXPANSION = 1,               /* 1 expansionist, -1 perfectionist */
    LEADER_MILITARISM = 2,              /* 1 militaristic, -1 civilizing */
    /* nation_gather_statistics: a byte per nation (capped at 255) unless said; the "region"
       arrays are per nation 16 bytes, one per land region */
    NATION_COLONIST_UNITS = 0x9408,     /* its units of the Colonist type */
    NATION_POPULATION = 0x940c,         /* the colonists in its colonies */
    NATION_PEOPLE = 0x9410,             /* those and its units with a job (colonists, soldiers ...) */
    NATION_SHIP_HOLDS = 0x9414,
    NATION_SHIP_COUNT = 0x9418,
    NATION_ATTACK = 0x941c,             /* word: unit_combat_strength(unit, 1) summed */
    NATION_WARSHIPS = 0x9424,           /* ships with an attack */
    NATION_FIELD_STRENGTH = 0x942c,     /* that of its units outside settlements */
    NATION_AVERAGE_COLONY_SIZE = 0x944e,    /* word */
    NATION_SHIPS_TO_EUROPE = 0x9456,    /* its ships sailing to or from Europe */
    REGION_UNIT_COUNTS = 0x94a6,
    REGION_COLONY_COUNTS = 0x94e6,
    REGION_PEOPLE = 0x9526,
    REGION_ATTACK = 0x9572,
    REGION_FIELD_STRENGTH = 0x95b2,
    REGION_FLAGS = 0x95f2,              /* a byte per region, for the nation gathered last: 1
                                           villages, 2 other Europeans' units, 4 other nations'
                                           colonies, 8 its armed units fortified outside colonies */
    EUROPEAN_NATION_LAST_COLONY_TURN = 0x46,    /* word: TURN when it last founded a colony */
    AI_ADJACENT_EUROPEAN_SETTLEMENT = 0x9ea8,   /* word: ai_find_adjacent_enemy's (-1: none) */
    EUROPEAN_NATION_LANDING_X = 0x32,   /* bytes: where the units it buys in Europe are bound */
    EUROPEAN_NATION_LANDING_Y = 0x33,
    AI_PURCHASES = 0x978d,              /* what a computer player may buy in Europe: 6-byte records */
    AI_PURCHASE_SIZE = 6,
    AI_PURCHASE_TYPE = 0,               /* byte: the unit type */
    AI_PURCHASE_PRICE = 3,              /* word */
    AI_STUCK_UNIT = 0x2d12,             /* word: the unit ai_nation_turn moved last (-1 at first) */
    AI_STUCK_COUNT = 0x2d14,            /* word: how often in a row: past 20 its moves are used up */
    AI_UNKNOWN_1740 = 0x1740,           /* word: cleared at each computer player's turn */
    AI_CARGO_NEEDS = 0xa0cc,            /* a signed byte per cargo: the nation's colonies wanting it
                                           (and lacking muskets, horses, tools) less what its ships
                                           carry (and its pioneers, tools) */
    AI_CARGO_NEEDS_BEFORE_SHIPS = 0xa0bc,   /* the same before the ships' cargo is counted */
    AI_FORTIFIED_REGIONS = 0xa89c,      /* byte: regions with REGION_FLAGS 8 */
    AI_DEMONSTRATION_KEEP_GOING = 0x82b,    /* byte: J was pressed during the demonstration */
    EUROPEAN_NATION_AI_STANCES = 0x3c,  /* a byte per European nation (flags; less certain) */
    EUROPEAN_NATION_AI_COUNTDOWNS = 0x48,   /* a byte per European nation: counted down each turn */
    AI_COLONIES_NEAR_SHIPS = 0xa89a,    /* bytes: nation_gather_statistics: the nation's colonies */
    AI_COLONIES_NEAR_PRIVATEERS = 0xa89b,   /* with foreign ships (privateers) within 5 tiles */
    AI_POPULATION_NEAR_SHIPS = 0x9e54,  /* words: their colonists */
    AI_POPULATION_NEAR_PRIVATEERS = 0x9e52,
    AI_VETERAN_CHANCES = 0x9428,        /* a byte per European nation: a soldier recruited with a
                                           college is a veteran if this is at least a random number
                                           up to its soldiers and dragoons (less certain) */
    AI_REGIONS_TO_TAKE = 0x173c,        /* words: a bit per land region: foreign colonies the nation
                                           may take over (soldiers wanted), */
    AI_REGIONS_TO_SETTLE = 0x173e,      /* or settle next to (settlers wanted) */
    AI_COLONIES_WITH_GOODS = 0x1734,    /* a word per European nation: counted up for each colony
                                           with goods to carry; ai_unit_plan takes passengers on
                                           while it is below 25 and resets it */
    AI_COARSE_MAP = 0x9faa,             /* 18 x 15 bytes, a byte per 4 x 4 tiles ((x >> 2) * 18 +
                                           (y >> 2)): 1 the nation's units, 4 colonists, 2 colonies */
    AI_COARSE_MAP_SIZE = 0x10e,
    AI_REGION_SETTLERS = 0xa13c,        /* a byte per land region: settlers sent there this turn */
    AI_REGION_THREATS = 0x9e98,         /* a byte per land region: the largest foreign colony there,
                                           or the foreign units (at most 4); adds 8 each to how far
                                           a settler looks */
    AI_CARGO_VALUES = 0x84bc,           /* per European nation a byte per cargo: what it is worth */
    AI_CARGO_COSTS = 0x84b4,            /* read as nation * 16 + cargo from here, subtracted from the
                                           values (less certain) */
    AI_FREE_REGION_COUNT = 0x9650,      /* word (nation_gather_statistics): regions with farmland
                                           and none of the nation's colonies */
    RESOURCE_TILE_VALUES = 0x97b2,      /* a byte per special resource: its tile's worth */
    JOB_CARGOS = 0x2b6,                 /* a signed byte per job: the goods it makes (-1: none) */
    AI_GOAL_KIND_SHIP = 0, AI_GOAL_KIND_SETTLE = 1, AI_GOAL_KIND_STACK = 2, AI_GOAL_KIND_DEFEND = 3,
    AI_GOAL_KIND_ATTACK = 4, AI_GOAL_KIND_CAPTURE = 7,  /* AI_GOAL_KIND values */
    AI_EXPANDING = 0xa0b8,              /* a byte per European nation: set by ai_nation_turn (less
                                           certain) */
};

/* What a computer player's unit is doing (UNIT_AI_PLAN): letters. */
enum AiPlan {
    AI_PLAN_SAIL_TO_EUROPE = 'E',
    AI_PLAN_NONE = 'X',                 /* (new units) */
};

/* Making the map (overlay 20). */
enum {
    MAPGEN_LEFT = 0x2d20,               /* bytes: land is made strictly inside these */
    MAPGEN_TOP = 0x2d21,
    MAPGEN_RIGHT = 0x2d1e,
    MAPGEN_BOTTOM = 0x2d1f,
    MAPGEN_LAND_TILES = 0x2d22,         /* word: the land made so far */
    TERRAIN_LAYER_SURFACE = 0x85a8,     /* a surface record over the terrain layer */
    MAPGEN_SCRATCH_SURFACE = 0x85c0,    /* one over the visibility layer, used as scratch */
};

/* ---- making the map (overlay 20, map_generate.c) ---- */
enum {
    FLAGS_LAYER_SURFACE = 0x85b0,       /* surface records over the flags layer (map_generate counts */
    OCCUPATION_LAYER_SURFACE = 0x85b8,  /* the walks over each tile there) and the occupation layer */
    ORTHOGONAL_DX = 0xa8,               /* signed bytes: the 4 orthogonal directions (north, east, */
    ORTHOGONAL_DY = 0xae,               /* south, west) */
    WORLD_LAND_MASS = 0,                /* WORLD_OPTIONS' words: their indices */
    WORLD_LAND_FORM = 1,
    WORLD_TEMPERATURE = 2,
    WORLD_CLIMATE = 3,
    WORLD_HILLS = 4,                    /* a fifth word, 0 (no choice sets it): more hills */
    AMERICA_MAP = 0x5388,               /* word (game header): the game is on the map of America */
    CUSTOM_MAP_CHOSEN = 0x2174,         /* word: a map file other than AMER2.MP was chosen, */
    CHOSEN_MAP_NAME = 0x2166,           /* its name ("AMER2.MP" otherwise) */
    TILE_PACIFIC = 0x20,                /* flags layer: the water west of the land (the Pacific) */
    TERRAIN_TYPE_SITE_VALUE = 0x05,     /* TERRAIN_TYPES' byte: the tile's worth to a colony */
    REGION_LABELS_FULL_TEXT = 0x1e46,   /* "Bachunga\n": printed when the region labels run out */
    TRIBES_SECTION_NAME = 0x1e88,       /* "TRIBES" (of NAMES.TXT) */
    TRIBES_NAMES_FILE_NAME = 0x1e8f,    /* "NAMES" */
    TRIBE_FILE_NAME = 0x1e95,           /* "TRIBE.TXT": America's villages */
    TRIBE_FILE_SUFFIX = 0x1e9f,         /* "P": a chosen map's villages are in its file name + P */
    VILLAGE_SITES_X = 0xa372,           /* bytes: the sites found for a village in a 5 x 5 cell */
    VILLAGE_SITES_Y = 0xa472,
};

/* Messages (overlay 23): a section of a text file shown in a box, with a portrait. */
enum {
    GAME_TEXT_FILE = 0x87c,         /* "GAME": GAME.TXT */
    MESSAGE_TRIBE = 0x1f5c,         /* word: the tribe whose leader is shown (above 7: the king) */
    MESSAGE_KING = 8,
    MESSAGE_ADVISOR = 0x1f5e,       /* word: the advisor shown (MSSn.SS) */
    MESSAGE_EUROPEAN = 0x1f60,      /* word: the European nation whose portrait is shown (MYRn.SS) */
    MESSAGE_FLAGS = 0x1f54,         /* word: flags 1 to 16 (message_set_flag) */
    MESSAGE_NUMBERS = 0x9cb0,       /* longs: the numbers a message shows (%NUMBERn) */
    MESSAGE_STRINGS = 0x9cd2,       /* 64-byte strings: the texts a message shows (%STRINGn) */
    MESSAGE_STRING_SIZE = 64,
    DEBUG_TEXT_FILE = 0x25bb,       /* "DEBUG": DEBUG.TXT */
    DEBUG_WARNING_SECTION = 0x25b4, /* "DANGER" */
};

/* The 8 directions, clockwise from north: signed bytes. */
enum {
    DIRECTION_DX = 0xb4,
    DIRECTION_DY = 0xbe,
    DIRECTION_COUNT = 8,
    ADJACENT_FOREIGN_NATION = 0x8cfa,   /* word: the nation map_find_adjacent_foreign_nation found */
};

/* The tiles around a colony (the 5x5 square without its corners and centre), nearest first. */
enum {
    COLONY_TILES = 20,
    COLONY_TILE_DX = 0xc8,          /* a signed byte per tile: its x offset (-2 to 2) */
    COLONY_TILE_DY = 0xde,          /* its y offset */
};

/* Special resources (map_special_resource): computed from the position and the seed at DS:0190,
 * as the Lost City Rumours are. In the order of @RESOURCE in NAMES.TXT. resource_production_bonus
 * gives a resource's bonus to a job (-1 for the prime crops' planters: probably doubled). */
enum Resource {
    DEPLETED_MINE, OASIS, WHEAT, PRIME_COTTON, PRIME_TOBACCO, PRIME_SUGAR, MINERALS, FISHERY,
    BEAVER, GAME, PRIME_TIMBER, PRIME_TIMBER_2, SILVER_DEPOSIT, ORE_DEPOSIT, RESOURCE_COUNT
};
enum {
    TERRAIN_RESOURCES = 0x192,      /* a word per terrain type: its special resource (0: 6) */
};

/* The C run-time library's character classes (Microsoft C's _ctype, by character). */
enum {
    CTYPE_CLASSES = 0x27ed,
    CTYPE_UPPER = 0x01,
    CTYPE_NUMERAL = 0x04,
    CTYPE_LOWER = 0x02,
};

/* ---- colonies (colonies.c): 202-byte records ---- */
enum {
    COLONIES = 0x5d46,
    COLONY_SIZE = 0xca,
    COLONY_X = 0x00,            /* byte */
    COLONY_Y = 0x01,            /* byte */
    COLONY_NAME = 0x02,         /* 24 chars (colony_screen_rename_colony: up to 0x17 and the 0) */
    COLONY_NATION = 0x1a,       /* byte */
    COLONY_POPULATION = 0x1f,   /* signed byte: the colonists working in it */
    COLONY_EXPERIENCE = 0x60,   /* 4 bits per colonist (0 to 15), the low ones first: probably the
                                   experience in its job (toward becoming an expert) */
    COLONY_TILE_WORKERS = 0x70, /* a signed byte per tile around it (COLONY_TILES): the colonist
                                   working it, or -1 */
    COLONY_JOBS = 0x20,         /* a byte per colonist: its job (@JOB) */
    COLONY_SPECIALTIES = 0x40,  /* a byte per colonist: its specialty (enum Specialty) */
    COLONY_BUILDINGS = 0x84,    /* a bit per building */
    COLONY_CUSTOM_HOUSE_EXPORTS = 0x8a, /* a bit per cargo (enum Cargo) the custom house sells */
    COLONY_GOODS = 0x9a,                /* a word per cargo (enum Cargo): the goods stored */
    COLONY_PRODUCING = 0x94,            /* byte: what it builds (a production number) */
    COLONY_STORAGE_LEVEL = 0x95,        /* byte: the goods kept are 100 * (this + 1) (warehouses) */
    COLONY_HAMMERS = 0x92,              /* word */
    COLONY_FLAGS = 0x1c,                /* byte: COLONY_FLAG_* */
    COLONY_FLAG_WAGON_TRAIN = 0x20,     /* a computer player's wagon train belongs to it */
    COLONY_AI_FLAGS = 0x1b,             /* byte: 1 a ship near it, 2 a privateer near it
                                           (nation_gather_statistics), 0x10 ... */
    COLONY_FLAG_COASTAL = 0x40,
    COLONY_FLAG_CHOOSE_PRODUCTION = 0x80,   /* the colony screen's CHANGE button blinks (cleared when
                                               the production is chosen) (less certain) */
    COLONY_HAMMERS_BOUGHT = 0x98,       /* word: hammers paid for (selected_colony_buy_production)
                                           (less certain) */
    COLONY_UNKNOWN_1E = 0x1e,           /* byte: counted down with COLONY_AI_DEFENDERS_WANTED */
    COLONY_AI_DEFENDERS_WANTED = 0x8e,  /* signed byte: soldiers a computer player's colony wants */
    COLONY_AI_GOODS_BONUS = 0x8f,       /* signed byte: added (x 8) to its goods' worth */
    COLONY_KEPT_GOODS = 0x90,           /* word: a bit per cargo (tools, muskets) kept, not sold */
    COLONY_UNKNOWN_8C = 0x8c,           /* signed byte: a computer player's colony builds a road
                                           step only on terrain costing at most this - 2 */
    COLONY_AI_WANTED_CARGO = 0x8d,      /* byte: the cargo a computer player's colony wants brought
                                           (0xff: none) */
    COLONY_UNKNOWN_96 = 0x96,           /* byte: a level drawn on building 30 (the capitol) */
    COLONY_POPULATION_SEEN = 0xba,      /* a byte per nation: the population it last saw */
    COLONY_STOCKADE_SEEN = 0xbe,        /* a byte per nation: the stockade level it last saw */
    COLONY_LIBERTY_NUMERATOR = 0xc2,    /* long: the liberty percentage is 100 * this / ... */
    COLONY_LIBERTY_DENOMINATOR = 0xc6,  /* long (100 in a new colony) */
    COLONY_COUNT = 0x539e,      /* word, in the game header */
    SELECTED_COLONY = 0x8dc6,   /* word: the index colony_select was given */
    SELECTED_COLONY_RECORD = 0x8542,    /* word: its record */
    SELECTED_COLONY_IS_PLAYERS = 0xa897,    /* byte: it is the human player's */
    SELECTED_COLONY_TILE_UNITS = 0x8d78,    /* word: the first unit on its tile, or -1 */
    SELECTED_COLONY_TILE_COLONISTS = 0x8d72,    /* word: units on its tile that could join (50 at most) */
    SELECTED_COLONY_TILE_UNIT_COUNT = 0x8d74,   /* word: all the units on its tile */
    SELECTED_COLONY_TILE_NON_CARRIERS = 0x8d76, /* word: those without cargo holds */
    UNIT_TYPE_JOBS = 0x30e,     /* a signed byte per unit type: the job of such a unit standing
                                   in a colony (Colonist, Soldier...), -1 if it cannot join one */
    JOB_BUILDINGS = 0x2f4,      /* a signed byte per job below 19: the building it is done in
                                   (Distiller: Rum Distiller's House ...), -1 outdoors */
    JOB_UNIT_TYPES = 0x2f5,     /* a signed byte per job: for the jobs Colonist to Missionary, the
                                   unit type */
};

/* ---- the colony screen (colony_screen.c, overlay 02) ---- */
enum ColonyScreenArea {     /* colony_screen_area_at_mouse (COLONY_SCREEN_MOUSE_AREA) */
    AREA_POPULATION, AREA_LAND, AREA_BUILDINGS, AREA_TABS, AREA_INFORMATION, AREA_GOODS,
    AREA_DRAGGED_COLONIST, AREA_DRAGGED_GOODS, AREA_PORT, AREA_EXIT, AREA_NAME
};
enum ColonyScreenFocus {    /* COLONY_SCREEN_FOCUS: the panel that blinks */
    FOCUS_LAND, FOCUS_POPULATION, FOCUS_PORT, FOCUS_INFORMATION, FOCUS_GOODS
};
enum ColonyScreenInfoMode { /* COLONY_SCREEN_INFO_MODE: the information panel shows */
    INFO_SUMMARY, INFO_UNITS, INFO_BUILDING
};
enum {
    COLONY_SCREEN_PICTURE_NAME = 0xba0,     /* chars: "COLONY" (COLONY.PIK) */
    COLONY_SCREEN_VIEW_ONLY = 0xb98,        /* word: a foreign colony looked at (unit_scout_colony):
                                               no selection, cursor or tabs */
    COLONY_SCREEN_INFO_TAB_PRESSED = 0x339, /* byte: the tab shown pressed (draw_info_tabs) */
    COLONY_SCREEN_MOUSE_AREA_COPY = 0x8d56, /* word */
    LAND_PANEL_PATTERN = 0x835,             /* byte: the pattern behind the land panel (less certain) */
    MOUSE_ARROW_SPRITES = 0x83a,            /* far pointer: the sheet whose sprite 1 is the pointer */
    COLONY_NAME_SECTION = 0xd30,            /* "RENAMECOLONY" (GAME.TXT) */
    COLONY_SHORTAGE_SECTION = 0xbad,        /* "TUTORIAL16" (GAME.TXT): goods running short */
    CUSTOM_HOUSE_SECTION = 0xcb9,           /* "CUSTOM" (GAME.TXT) */
    /* GAME.TXT sections of selected_colony_approve_job_change */
    KEEP_STOCKADE_SECTION = 0xbba, MORE_THAN_THREE_SECTION = 0xbc7, ONE_ENTER_SECTION = 0xbd5,
    ONE_LEAVE_SECTION = 0xbdf, FULL_SECTION = 0xbe9, ABANDON_SECTION = 0xbee,
    ABANDON_SECTION_SUFFIX = 0xbf6,         /* "2": ABANDON2, the nation's last colonies early on */
    GRADUATE_SECTION = 0xbf8, DROPOUT_SECTION = 0xc01, NO_MATCH_SECTION = 0xc09,
    NO_SCHOOL_SECTION = 0xc11, UNIVERSITY_FULL_SECTION = 0xc1a, COLLEGE_FULL_SECTION = 0xc20,
    SCHOOLHOUSE_FULL_SECTION = 0xc29, NOT_A_TEACHER_SECTION = 0xc31, NEEDS_COLLEGE_SECTION = 0xc3b,
    NEEDS_UNIVERSITY_SECTION = 0xc47, ASSEMBLY_SECTION = 0xc56, TOWN_HALL_SECTION = 0xc5f,
    MEETING_HALL_SECTION = 0xc68, NO_DOCKS_SECTION = 0xc74, SIEGE_SECTION = 0xc7c,
    INDIAN_LAND_SECTION = 0xc82, INDIAN_BRIBE_SECTION = 0xc8d, STOCKADE_TUTORIAL_SECTION = 0xc99,
    HEADER_TUTORIAL_SHOWN_2 = 0x5387,       /* byte: more tutorial hints given */
    TUTORIAL_STOCKADE = 0x04,               /* TUTORIAL7 */
    TUTORIAL_SHIP_IN_PORT = 0x80,           /* TUTORIAL12 */
    HEADER_TUTORIAL_SHOWN_3 = 0x5386,       /* byte (with the sound options): bit 0x80 */
    TUTORIAL_COLONY_SCREEN = 0x80,          /* TUTORIAL4 */
    COLONY_TUTORIAL_SECTION = 0xd3d,        /* "TUTORIAL4" */
    SHIP_TUTORIAL_SECTION = 0xd47,          /* "TUTORIAL12" */
    COLONY_SCREEN_NEW_BUILDING = 0x34a,     /* word: a building just completed, shown appearing when
                                               the colony screen opens (-1: none) */
    DEMONSTRATION_RUNNING = 0x53c2,         /* word: cleared when a key or click ends the
                                               demonstration (QUIT_REQUESTED's byte set) (less certain) */
    COLONY_SCREEN_JOINED_COLONIST = 0x34e,  /* word: the colonist a unit on the tile became when it
                                               joined (-1 when one left) (less certain) */
    PRODUCTION_MENU_SEPARATOR = 0xd1d,      /* "|   " (a tab stop in a message line) */
    PRODUCTION_MENU_SEPARATOR_2 = 0xca3,    /* "|   " again (the job menu's) */
    JOB_MENU_EQUALS = 0xca8,                /* " = " */
    JOB_MENU_SLASH = 0xcac,                 /* "/" */
    DEMOTE_SECTION = 0xcae,                 /* "LOBOTOMIZE" (GAME.TXT): an expert no longer one */
    LABEL_JOB_MENU_TITLE = 0x93ae,          /* word: @CTITLE: the job menu's title */
    LABEL_DEMOTE = 0x2e12,                  /* word: LABELS.TXT: the job menu's demotion line */
    BUY_SECTION = 0xd22,                    /* "BUYME1" (GAME.TXT) */
    BUY_UNAFFORDABLE_SECTION = 0xd29,       /* "BUYME0" */
    LABEL_PRODUCTION_TITLE = 0x93a6,        /* words: @CTITLE: the production menu's title */
    LABEL_PRODUCE_NOTHING = 0x93a8,         /* its "nothing" line */
    LABEL_MORE = 0x93aa,                    /* its previous/more page lines */
    LABEL_ALREADY_BUILT = 0x2eb8,           /* word: LABELS.TXT (less certain) */
    MESSAGE_HELP_REQUESTED = 0x1f68,        /* word: message_run ended with F1 (less certain) */
    EXCLAMATION_MARK = 0xcc0,               /* "!" */
    EXCLAMATION_MARK_2 = 0xcc2,             /* "!" again */
    LOAD_AMOUNT_SECTION = 0xcc4,            /* "HOWMUCH1" (GAME.TXT): goods to load */
    UNLOAD_AMOUNT_SECTION = 0xccd,          /* "HOWMUCH2": to unload */
    WAREHOUSE_FULL_SECTION = 0xcd6,         /* "WAREHOUSEFULL" */
    TRANSFER_AMOUNT_SECTION = 0xce4,        /* "HOWMUCH3": to move between ships */
    COLONY_UNIT_SECTION = 0xced,            /* "COLONYUNIT" (GAME.TXT): a unit's orders menu */
    SHIP_OPTIONS_SECTION = 0xcf8,           /* "SHIPOPTIONS" */
    COLONY_UNIT_SECTION_2 = 0xd06,          /* "COLONYUNIT" again */
    UNIT_OPTIONS_SECTION = 0xd11,           /* "UNITOPTIONS" */
    DESCRIPTION_SEPARATOR_RIVER = 0xba7,    /* "/" (colony_screen_describe_tile) */
    DESCRIPTION_SEPARATOR_ROAD = 0xba9,     /* "/" */
    DESCRIPTION_SEPARATOR_PLOWED = 0xbab,   /* "/" */
    HEADER_FLAG_TUTORIAL = 0x80,            /* HEADER_FLAGS' low byte: the tutorial's hints are on */
    HEADER_TUTORIAL_SHOWN = 0x5380,         /* byte: tutorial hints already given */
    TUTORIAL_SHORTAGE = 0x10,               /* TUTORIAL16 */
    SEASON_NAMES = 0x9800,                  /* words: string table indices */
    LABEL_AI_PLAN = 0x2e38,                 /* word: a LABELS.TXT word in the computer colonies' title */
    LABEL_TREASURY = 0x93a0,                /* word: @CTITLE's first label (the treasury's) */
    AI_REGION_VALUES = 0x9870,              /* bytes: per European nation 16, one per land region
                                               (shown in the title of the computer's colonies) */
    LABEL_LOADING = 15,                     /* COLONY_MESSAGE_LABELS */
    LABEL_UNLOADING = 16,
    /* What a building makes beyond the cargo (PRODUCTION's words after the goods). */
    PRODUCTION_HAMMERS = 16,
    PRODUCTION_CROSSES = 17,
    PRODUCTION_BELLS = 18,
    /* The buildings' places: BUILDING_SLOTS slots, each with its x and y (words), a layout (a size:
     * 5 kinds, with 6-byte tables of the positions of what is drawn in a building) and the
     * building shown there (-1: an empty lot). colony_screen_place_buildings deals out the slots
     * of each layout to the buildings' families. */
    COLONY_SCREEN_PRESSED_BUTTON = 0x342,   /* word: the production button under the mouse (0 BUY,
                                               1 CHANGE) */
    COLONY_SCREEN_SELECTED_GOODS = 0x33a,   /* byte: the cargo framed in the goods row */
    /* bytes: what was described while hovering (0xfe: nothing), each before its REDRAW flag */
    COLONY_SCREEN_DESCRIBED_BUILDING = 0xb9a,
    COLONY_SCREEN_DESCRIBED_GOODS = 0xb9c,
    COLONY_SCREEN_DESCRIBED_TILE = 0xb9e,   /* y * 8 + x */
    LABEL_NO_SPECIALTY = 0x2dc0,            /* word: LABELS.TXT: a colonist without specialty */
    COLONY_SCREEN_DRAG_ARMED = 0x8d58,      /* word: a press on a colonist may become a drag */
    COLONY_SCREEN_TABS_PRESS = 0xa88a,      /* signed byte: the press was on the tabs (0) or not (-1) */
    COLONY_SCREEN_PREVIOUS_INFO_MODE = 0x338,   /* byte: shown again by a click on the tab shown */
    COLONY_SCREEN_DRAG_FROM_COLONY = 0xa88c,    /* byte: the goods dragged come from the colony (not
                                                   from a ship's hold) */
    COLONY_SCREEN_DRAGGED_CARGO = 0xa88d,   /* byte */
    COLONY_SCREEN_DRAGGED_AMOUNT = 0xa88e,  /* byte */
    COLONY_SCREEN_DRAGGED_HOLD = 0xa88f,    /* byte: the hold they come from */
    COLONY_SCREEN_SHIP_AT_PRESS = 0xd04,    /* word: the selected ship when the button went down */
    LABEL_EMPTY_LOT = 0x2eae,               /* word: LABELS.TXT: an empty building lot (less certain) */
    LABEL_BUILDING_LOT = 0x2eb0,            /* word: LABELS.TXT: after the name in layout 3 (less certain) */
    LABEL_GOODS_UNITS = 0x2e2e,             /* word: LABELS.TXT: after the goods' amount */
    LABEL_ROAD = 0x2df8,                    /* word: LABELS.TXT */
    LABEL_PLOWED = 0x2e60,                  /* word: LABELS.TXT */
    LABEL_PORT_EMPTY = 0x2dd0,              /* word: LABELS.TXT: the port panel's title without ships */
    LABEL_PORT_SHIP = 0x2de8,               /* word: LABELS.TXT: before the selected ship's type */
    COLONY_SCREEN_PORT_CARGO_PRESSED = 0xa88b,  /* byte: the press on the port was on a hold
                                                   (colony_screen_click_port) (less certain) */
    POPULATION_ICON_SPACING = 0xa890,       /* signed byte: between the population's icons */
    LABEL_NEEDS = 0x2e10,                   /* word: LABELS.TXT, before the tools needed (less certain) */
    LABEL_UNITS_PRESENT = 0x939a,           /* word: @CTITLE: the units panel's title (less certain) */
    LABEL_COLONY_EXIT = 0x2f5e,             /* word: LABELS.TXT: the word at the goods row's right end */
    BUILDING_SLOTS = 15,
    BUILDING_SLOT_POSITIONS = 0x266,
    BUILDING_SLOT_LAYOUTS = 0x8d62,         /* bytes */
    BUILDING_SLOT_BUILDINGS = 0x8e82,       /* signed bytes */
    BUILDING_PLACE_SLOTS = 0x8e92,          /* signed bytes: per place (layout's first slot + n)
                                               the slot that got it */
    BUILDING_LAYOUT_SLOT_COUNTS = 0x224,    /* bytes per layout */
    BUILDING_LAYOUT_FIRST_SLOTS = 0x22a,
    BUILDING_LAYOUT_WIDTH = 0x230,          /* signed bytes per layout: the building's size */
    BUILDING_LAYOUT_HEIGHT = 0x236,
    BUILDING_LAYOUT_WORKERS_X = 0x23c,      /* where its workers are drawn */
    BUILDING_LAYOUT_WORKERS_Y = 0x242,
    BUILDING_LAYOUT_ROW_WIDTH = 0x248,      /* the workers' row's width */
    BUILDING_LAYOUT_OUTPUT_X = 0x24e,       /* where what it makes is drawn */
    BUILDING_LAYOUT_OUTPUT_Y = 0x254,
    BUILDING_LAYOUT_OUTPUT_WIDTH = 0x25a,
    BUILDING_LAYOUT_EMPTY_SPRITE = 0x260,   /* BUILDING.SS sprite of an empty lot (0: none) */
};

/* What selected_colony_tile_in_reach says of a tile around the selected colony (bits; 0: it can
 * be worked). */
enum TileReach {
    REACH_RUMOUR = 0x02,                /* a Lost City Rumour */
    REACH_VILLAGE = 0x04,               /* a native village */
    REACH_COLONY_TILE = 0x08,           /* the colony's own tile */
    REACH_OUT_OF_REACH = 0x10,          /* off the map, beyond the town hall's radius or unseen */
    REACH_COLONY = 0x20,                /* another colony */
    REACH_WORKED_BY_OTHER_COLONY = 0x40,
    REACH_FORTIFIED_FOREIGNERS = 0x80,  /* another European nation's fortified units */
};

/* ---- units (units.c): 28-byte records in the data segment ---- */
enum {
    UNITS = 0x3144,
    UNIT_SIZE = 0x1c,
    UNIT_X = 0x00,              /* byte */
    UNIT_Y = 0x01,              /* byte */
    UNIT_TYPE = 0x02,           /* byte: the order of @UNIT in NAMES.TXT */
    UNIT_NATION = 0x03,         /* low 4 bits; the high 4: a bit (0x10 << n) per European nation
                                   that has seen the unit (judging by its use) */
    UNIT_STATUS = 0x04,         /* byte: flags, 0 when created */
    UNIT_STATUS_DAMAGED = 0x80, /* damaged artillery (2 less strength); ships: not counted as holds */
    UNIT_MOVES_USED = 0x05,     /* byte: the movement points spent this turn (a unit can move while
                                   this is below unit_movement_points) */
    UNIT_HOME_VILLAGE = 0x06,   /* signed byte: a native unit's village, or -1 (when created: the
                                   colony on its tile, or -1) */
    UNIT_UNKNOWN_07 = 0x07,     /* byte: 0x58 when created */
    UNIT_AI_PLAN = 0x07,        /* the same byte for the computer players: what the unit is doing
                                   (enum AiPlan) */
    UNIT_ORDERS = 0x08,         /* byte: the order of @ORDERS in NAMES.TXT (0: none) */
    ORDERS_NONE = 0,
    ORDERS_SENTRY = 1,
    ORDERS_TRADE_ROUTE = 2,
    ORDERS_GO_TO = 3,
    ORDERS_FORTIFY = 5,
    ORDERS_FORTIFIED = 6,
    ORDERS_BUILD_COLONY = 7,
    ORDERS_PLOW = 8,
    ORDERS_ROAD = 9,
    ORDERS_AI_GO_TO = 11,       /* (NAMES.TXT: "reserved for AI") towards UNIT_GOTO_X, UNIT_GOTO_Y */
    UNIT_AI_DIRECTION = 0x0b,   /* byte: the direction a computer player's plan last chose (8: none) */
    UNIT_AI_SEARCH_SCORE = 0x10,    /* bytes of a computer player's settler: how long it has searched, */
    UNIT_AI_SEARCH_WAIT = 0x11,     /* turns left before it searches again, */
    UNIT_AI_SEARCH_DIRECTION = 0x12,    /* the colony tile direction it searches farther in (-1) */
    UNIT_AI_CARRIES = 0x14,     /* byte: a computer player's wagon train carries goods for trade */
    UNIT_GOTO_X = 0x09,         /* bytes: where a unit going somewhere goes */
    UNIT_GOTO_Y = 0x0a,
    UNIT_CARGO_COUNT = 0x0c,    /* byte: the holds in use */
    UNIT_CARGO_TYPES = 0x0d,    /* 4 bits per hold (enum Cargo): the low ones first */
    UNIT_CARGO_AMOUNTS = 0x10,  /* a byte per hold (6), up to 100 */
    UNIT_UNKNOWN_12 = 0x12,     /* byte 0xff when created (a native unit: the TURN it was made) */
    UNIT_TOOLS = 0x15,          /* byte: a pioneer's tools (100 when created; the last hold's amount) */
    UNIT_WORK_TURNS = 0x16,     /* byte: 0 when created; a pioneer's turns of work on its tile (also
                                   UNIT_VOYAGE_TURNS) */
    UNIT_NATIVE_TRIES = 0x16,   /* a brave's moves tried this turn (at most 20) */
    UNIT_NATIVE_VISIT_TURN = 0x12,  /* word: the TURN a brave set out to visit a nation */
    UNIT_STATUS_NATIVE_VISITING = 0x08, /* a brave visiting: it meets the nation's units next */
    UNIT_SPECIALTY = 0x17,      /* byte: the order of @JOB in NAMES.TXT (enum Specialty); a ship's
                                   trade route (low nibble) and next stop (high nibble) */
    UNIT_PREVIOUS_ON_TILE = 0x18,   /* word: unit index, or -1 */
    UNIT_NEXT_ON_TILE = 0x1a,       /* word: unit index, or -1 */
    UNIT_COUNT = 0x539c,        /* word, in the game header */
    /* Places off the map where units are put aside (x = y = these) while a stack is rearranged:
     * unit_stack_sort's, a ship and its passengers being lifted, a ship's stack being searched. */
    ASIDE_SORTING = -3,
    ASIDE_LIFTED = -2,
    ASIDE_SEARCHING = -4,
    HEADER_UNIT_INDEX = 0x5392,  /* word: a unit index the header keeps (kept up to date on deletion) */
    EUROPEAN_UNIT_COUNTERS = 0x8cfc,    /* a byte per European nation, decremented on deletion;
                                           no new units above 200 */
    HOLD_AMOUNT = 0x8dc4,       /* word: the amount in the hold unit_unload_hold emptied or unit_find_cargo found */
    MAXIMUM_UNIT_COUNT = 300,   /* the size of the table; computer players stop at 292 */
    TURN = 0x538e,              /* word: the turns played (once per round, after the player's) */
};

/* What unit_stack_total adds up over the units on a tile. */
enum StackTotal {
    STACK_VALUE = 0,            /* the unit types' "cost" column */
    STACK_UNITS = 2,
    STACK_PIONEERS = 3,
    STACK_SOLDIERS = 4,         /* soldiers, dragoons and the regular and continental units */
    STACK_SCOUTS = 5,
    STACK_SOLDIERS_AND_VETERANS = 6,    /* also veteran soldiers in other units */
    STACK_ARMED_LAND_UNITS = 10,        /* land units with an attack above 1 */
    STACK_ATTACK_STRENGTH = 11, /* of the units in their element (ships at sea, the others on land) */
    STACK_ARTILLERY = 12,
    STACK_CARGO_HOLDS = 13,     /* of the ships */
    STACK_LARGEST_HOLDS = 14,   /* the most holds of one (undamaged) ship */
};

/* The unit types, in the order of @UNIT in NAMES.TXT. */
enum UnitType {
    COLONIST, SOLDIER, PIONEER, MISSIONARY, DRAGOON, SCOUT, REGULAR, CONTINENTAL_CAVALRY,
    CAVALRY, CONTINENTAL_ARMY, TREASURE, ARTILLERY, WAGON_TRAIN, CARAVEL, MERCHANTMAN, GALLEON,
    PRIVATEER, FRIGATE, MAN_O_WAR, BRAVE, ARMED_BRAVE, MOUNTED_BRAVE, MOUNTED_WARRIOR,
    UNIT_TYPE_COUNT
};

/* The goods, in the order of @CARGO in NAMES.TXT. */
enum Cargo {
    FOOD, SUGAR, TOBACCO, COTTON, FURS, LUMBER, ORE, SILVER, HORSES, RUM, CIGARS, CLOTH, COATS,
    TRADE_GOODS, TOOLS, MUSKETS, CARGO_COUNT
};

/* The buildings, in the order of @BUILDING in NAMES.TXT (a colony has a bit for each). */
enum Building {
    STOCKADE, FORT, FORTRESS, ARMORY, MAGAZINE, ARSENAL, DOCKS, DRYDOCK, SHIPYARD,
    TOWN_HALL, TOWN_HALL_2, TOWN_HALL_3, SCHOOLHOUSE, COLLEGE, UNIVERSITY, WAREHOUSE,
    WAREHOUSE_EXPANSION, STABLE, CUSTOM_HOUSE, PRINTING_PRESS, NEWSPAPER, WEAVERS_HOUSE,
    WEAVERS_SHOP, TEXTILE_MILL, TOBACCONISTS_HOUSE, TOBACCONISTS_SHOP, CIGAR_FACTORY,
    RUM_DISTILLERS_HOUSE, RUM_DISTILLERY, RUM_FACTORY, CAPITOL, CAPITOL_EXPANSION,
    FUR_TRADERS_HOUSE, FUR_TRADING_POST, FUR_FACTORY, CARPENTERS_SHOP, LUMBER_MILL, CHURCH,
    CATHEDRAL, BLACKSMITHS_HOUSE, BLACKSMITHS_SHOP, IRON_WORKS, BUILDING_COUNT
};

/* The buildings' records (12 bytes, from @BUILDING); the levels of a building (stockade, fort,
 * fortress) are linked both ways. */
enum {
    BUILDINGS = 0x8f82,
    BUILDING_SIZE = 12,
    BUILDING_NAME = 0x00,           /* word: string table index */
    BUILDING_UNKNOWN_02 = 0x02,     /* byte: 0xff */
    BUILDING_PREVIOUS_LEVEL = 0x03, /* signed byte: a building, or -1 */
    BUILDING_NEXT_LEVEL = 0x04,     /* signed byte: a building, or -1 */
    BUILDING_SIZE_CLASS = 0x05,     /* byte: the "size" column */
    BUILDING_FAMILY = 0x06,         /* byte: the same for all the levels of a building */
    BUILDING_TOOLS = 0x07,          /* byte: the tools it costs, in tens */
    BUILDING_MINIMUM_POPULATION = 0x08, /* byte: the colony size it needs */
    BUILDING_UPKEEP = 0x09,         /* byte */
    BUILDING_COST = 0x0a,           /* word: hammers */
};

/* What a colony produces is a number: the buildings, then the units a colony can build. */
enum {
    PRODUCTION_FIRST_UNIT = 42,     /* artillery; then the wagon train, caravel ... frigate */
    PRODUCTION_UNIT_COUNT = 7,
};
enum ProductionKind { PRODUCING_NOTHING, PRODUCING_BUILDING, PRODUCING_UNIT };

/* The goods' names: a word per cargo, string table indices (colony_screen_status_transfer, the
 * Europe screen). DS:93b2 holds LABELS.TXT's @CMESSAGE labels ("bought for" ... 15 "Loading",
 * 16 "Unloading"), which status_append_message_label appends. */
enum { CARGO_NAMES = 0x97c0, COLONY_MESSAGE_LABELS = 0x93b2 };

/* What each kind of goods is made from: a signed byte per cargo (rum: sugar ... muskets: tools;
 * horses: horses), -1 for raw goods. */
enum { CARGO_MADE_FROM = 0x2a2 };

/* The colony production being worked out: a word per cargo. */
enum {
    PRODUCTION = 0x8dc8,            /* made this turn */
    DEMAND = 0x8e0a,                /* used this turn */
    DEMAND_BEYOND_PRODUCTION = 0x8e32,
    DEMAND_BEYOND_STOCK = 0x8e5a,   /* beyond what is made and stored: not met */
};

/* The job done in each building: a signed byte per building (stockade: Soldier, church:
 * Preacher ...), -1 for none (docks, warehouses ...). */
enum { BUILDING_JOBS = 0x2ca };

/* The jobs of @JOB in NAMES.TXT: 8-byte records (by specialty). */
enum {
    JOBS = 0x8ea2,
    JOB_SIZE = 8,
    JOB_NAME = 0x00,            /* word: string table index ("Farmer") */
    JOB_EXPERT_NAME = 0x02,     /* word: string table index ("Expert Farmers") */
    JOB_SKILL = 0x04,           /* word */
    JOB_EXPERT_PRICE = 0x06,    /* word */
};

/* A colonist's specialty, in the order of @JOB in NAMES.TXT (the expert of each job). */
enum Specialty {
    EXPERT_FARMER, MASTER_SUGAR_PLANTER, MASTER_TOBACCO_PLANTER, MASTER_COTTON_PLANTER,
    EXPERT_FUR_TRAPPER, EXPERT_LUMBERJACK, EXPERT_ORE_MINER, EXPERT_SILVER_MINER,
    EXPERT_FISHERMAN, MASTER_DISTILLER, MASTER_TOBACCONIST, MASTER_WEAVER, MASTER_FUR_TRADER,
    MASTER_CARPENTER, MASTER_BLACKSMITH, MASTER_GUNSMITH, FIREBRAND_PREACHER, ELDER_STATESMAN,
    EXPERT_TEACHER, FREE_COLONIST, HARDY_PIONEER, VETERAN_SOLDIER, SEASONED_SCOUT,
    VETERAN_DRAGOON, JESUIT_MISSIONARY, INDENTURED_SERVANT, PETTY_CRIMINAL, INDIAN_CONVERT,
    NO_SPECIALTY      /* past the list: what new units other than colonists get */
};

/* The jobs (@JOB, numbered as enum Specialty) of the units on a colony's tile: from FREE_COLONIST
 * (0x13) up, the jobs that are not in the colony. */
enum {
    JOB_SOLDIER = VETERAN_SOLDIER,
    JOB_DRAGOON = VETERAN_DRAGOON,
    JOB_MISSIONARY = JESUIT_MISSIONARY,
};
/* What selected_colony_job_change_kind says of a job change (less certain). */
enum { JOB_CHANGE_LEAVING = 2, JOB_CHANGE_JOINING = 3 };
/* Why a colonist cannot take a job (selected_colony_job_change_problem); each its GAME.TXT section. */
enum JobChangeProblem {
    PROBLEM_NONE, PROBLEM_LEAVING_ONE, PROBLEM_ENTERING_ONE, PROBLEM_ABANDON, PROBLEM_FULL,
    PROBLEM_GRADUATE, PROBLEM_DROPOUT, PROBLEM_UNIVERSITY_FULL, PROBLEM_COLLEGE_FULL,
    PROBLEM_SCHOOLHOUSE_FULL, PROBLEM_MEETING_HALL, PROBLEM_TOWN_HALL, PROBLEM_ASSEMBLY,
    PROBLEM_NO_DOCKS, PROBLEM_NO_MATCH, PROBLEM_NO_SCHOOL, PROBLEM_NOT_A_TEACHER,
    PROBLEM_NEEDS_COLLEGE, PROBLEM_NEEDS_UNIVERSITY, PROBLEM_UNUSED_19, PROBLEM_SIEGE,
    PROBLEM_KEEP_STOCKADE, PROBLEM_MORE_THAN_THREE
};

/* ---- native villages: 18-byte records ---- */
enum {
    VILLAGES = 0x54ec,
    VILLAGE_SIZE = 0x12,
    VILLAGE_X = 0x00,           /* byte */
    VILLAGE_Y = 0x01,           /* byte */
    VILLAGE_NATION = 0x02,      /* byte: the tribe's nation (4 to 11) */
    VILLAGE_FLAGS = 0x03,       /* byte */
    VILLAGE_POPULATION = 0x04,  /* byte: village_create sets village_max_population; summed per tribe */
    VILLAGE_FLAGS_WANTS_BRAVE = 0x01,   /* VILLAGE_FLAGS: its next growth trains a brave */
    VILLAGE_FLAGS_CAPITAL = 0x04,       /* the tribe's capital (more people, more weight) */
    VILLAGE_MISSION = 0x05,     /* signed byte: the nation of its mission (low 4 bits), -1: none */
    VILLAGE_MISSION_JESUIT = 0x10,      /* its missionary is a Jesuit */
    VILLAGE_GROWTH = 0x06,      /* signed byte: grows by the population each turn, up to 20 */
    VILLAGE_FLAGS_TAUGHT = 0x02,        /* it taught a colonist its skill */
    VILLAGE_FLAGS_VISITED = 0x08,       /* a scout spoke with its chief */
    VILLAGE_FLAGS_ROBBED = 0x10,        /* it paid a tribute */
    VILLAGE_HAGGLED_CARGO = 0x07,   /* signed byte: the cargo last haggled over (-2: haggling
                                       refused, -1: none) */
    VILLAGE_LAST_SOLD = 0x08,   /* signed byte: the cargo a European last sold it (-1: none) */
    VILLAGE_LAST_BOUGHT = 0x09, /* signed byte: the cargo a European last bought there */
    VILLAGE_ALARM = 0x0a,       /* a word per European nation: the village's own alarm */
    MAXIMUM_VILLAGE_COUNT = 84,
    SELECTED_VILLAGE = 0x8d4c,  /* word: the index village_select was given */
    SELECTED_VILLAGE_RECORD = 0x8d4a,   /* word */
};

/* Unit types: 14-byte records, in the order of @UNIT in NAMES.TXT. */
enum {
    UNIT_TYPES = 0x5230,
    UNIT_TYPE_SIZE = 14,
    UNIT_TYPE_NAME = 0x00,      /* word: string table index */
    UNIT_TYPE_ICON = 0x02,      /* byte */
    UNIT_TYPE_MOVES = 0x04,     /* byte */
    UNIT_TYPE_COMBAT = 0x05,    /* byte */
    UNIT_TYPE_ATTACK = 0x06,    /* byte */
    UNIT_TYPE_CARGO = 0x07,     /* byte: cargo holds */
    UNIT_TYPE_TRANSPORT_SIZE = 0x08,    /* byte: holds it takes on a ship (99: none) */
    UNIT_TYPE_COST = 0x09,      /* byte: the hammers to build one, in 32s */
    UNIT_TYPE_TOOLS = 0x0a,     /* byte */
    UNIT_TYPE_GUNS = 0x0b,      /* byte */
    UNIT_TYPE_HULL = 0x0c,      /* byte */
    UNIT_TYPE_AI_ROLES = 0x0d,  /* byte: a bit per role (NAMES.TXT) */
};

/* ---- nations (nations.c) ---- */
enum {
    EUROPEAN_NATION_COUNT = 4,
    EUROPEAN_NATIONS = 0x8808,      /* 316-byte records */
    EUROPEAN_NATION_SIZE = 0x13c,
    EUROPEAN_NATION_RELATIONS = 0x34,   /* a byte per nation: RELATION_ flags */
    RELATION_MET = 0x20,            /* (seen only with a treaty so far) */
    RELATION_PEACE = 0x40,          /* a peace treaty (GAME.TXT's HAVETREATY breaks it) */
    TRIBES = 0x5ad6,                /* the 8 native tribes: 78-byte records */
    TRIBE_SIZE = 0x4e,
    TRIBE_LEVEL = 0x02,             /* byte: @TRIBES' fourth column (0: nomadic to 3: the Incas) */
    TRIBE_LAND_SALES = 0x05,        /* byte: land bought from the tribe, added to the price (less certain) */
    TRIBE_FLAGS = 0x03,             /* byte: */
    TRIBE_FLAGS_SIDED_WITH_KING = 0x20, /* has sided with the King after independence (INDIANGRUDGE) */
    TRIBE_FLAGS_SIDES_WITH_KING = 0x40, /* will side with him whatever its alarm */
    TRIBE_FLAGS_EXTINCT = 0x80,     /* its last village destroyed */
    TRIBE_MUSKETS = 0x07,           /* signed byte: an armed brave uses one up (1 in difficulty+1) */
    TRIBE_HORSE_HERDS = 0x08,       /* signed byte: the horses added each turn */
    TRIBE_HORSES = 0x0a,            /* word: 50 make a brave mounted */
    TRIBE_SILVER = 0x0c,            /* word: shared among its villages' silver to trade (less certain) */
    TRIBE_GOODS_TRADED = 0x0e,      /* a word per cargo: fades by the level + 1 each turn */
    TRIBE_MOOD = 0x2e,              /* a word per European nation: 0, 1 (a brave set out against it, a trade demand), 2 (after a visit: the braves leave it alone); cleared each natives' turn */
    TRIBE_TENSION = 0x36,           /* a signed byte per European nation: each 8 move the alarm */
    TRIBE_RELATIONS = 0x3a,
    TRIBE_ALARM = 0x46,             /* a word per European nation: the alarm, in percent (the
                                       leader's mood in messages is its quarter) */
    SELECTED_TRIBE = 0x8d52,        /* word: the index tribe_select was given */
    SELECTED_TRIBE_NATION = 0x8d50, /* word */
    SELECTED_TRIBE_RECORD = 0x8d4e, /* word */
    EUROPEAN_NATION_TAX_RATE = 0x01,    /* byte: percent (the king raises it, compared with 60) */
    EUROPEAN_NATION_FATHERS = 0x07,     /* a bit per founding father */
    EUROPEAN_NATION_BELLS_TOWARD_FATHER = 0x0c, /* word: liberty bells toward the next founding father */
    EUROPEAN_NATION_BELLS = 0x0e,       /* word */
    EUROPEAN_NATION_FATHER_ELECTED = 0x12,  /* word: the founding father being elected */
    EUROPEAN_NATION_FATHER_COUNT = 0x14,    /* word: the founding fathers who joined */
    EUROPEAN_NATION_REBEL_PERCENT = 0x19,   /* byte */
    EUROPEAN_NATION_ROYAL_FUND = 0x22,  /* long: the King's military fund */
    EUROPEAN_NATION_GOLD = 0x2a,        /* long: 0 to MAXIMUM_GOLD */
    EUROPEAN_NATION_BOYCOTTS = 0x20,    /* word: a bit per cargo (probably the boycotted goods) */
    EUROPE_POSITION = -20,
    MARKET_SPREADS = 0x9700,            /* 9-byte records per cargo; the first: a signed byte, the
                                           buying price above the selling price (judging by its use) */
    MARKET_RECORD_SIZE = 9,              /* a nation's units in Europe are at x = y = this + nation */
    EUROPEAN_NATION_IMMIGRANT_SEQUENCE = 0x44,  /* byte: a 5-bit LFSR state (europe_random_immigrant) */
    EUROPEAN_NATION_IMMIGRANT_OFFSET = 0x45,    /* byte: added to it, & 31, retried until below 25 */
    EUROPEAN_NATION_PRICES = 0x4c,      /* a signed byte per cargo: the price in its market (the
                                           selling price is one less; buying adds the spread) */
    MAXIMUM_GOLD = 999999,
    SELECTED_EUROPEAN_NATION = 0x9e12,  /* word: the nation european_nation_select was given */
    SELECTED_EUROPEAN_NATION_RECORD = 0x84fc,   /* word: its record */
};

/* The founding fathers, in the order of @FATHERS in NAMES.TXT. */
enum FoundingFather {
    ADAM_SMITH, JAKOB_FUGGER, PETER_MINUIT, PETER_STUYVESANT, JAN_DE_WITT,
    FERDINAND_MAGELLAN, FRANCISCO_CORONADO, HERNANDO_DE_SOTO, HENRY_HUDSON, SIEUR_DE_LA_SALLE,
    HERNAN_CORTES, GEORGE_WASHINGTON, PAUL_REVERE, FRANCIS_DRAKE, JOHN_PAUL_JONES,
    THOMAS_JEFFERSON, POCAHONTAS, THOMAS_PAINE, SIMON_BOLIVAR, BENJAMIN_FRANKLIN,
    WILLIAM_BREWSTER, WILLIAM_PENN, JEAN_DE_BREBEUF, JUAN_DE_SEPULVEDA, BARTOLOME_DE_LAS_CASAS,
    FOUNDING_FATHER_COUNT
};

/* ---- the advisers' reports (overlay 05, reports*.c) ---- */
enum {
    REPORT_PICTURE_NAME = 0x11a2,           /* "REPORT": REPORTn.PIK */
    REPORT_OF_FORMAT = 0x11a9,              /* "(%d of %d)" */
    REPORT_DOLLAR = 0x11b4,                 /* "$" */
    FOREIGN_NOT_AVAILABLE_SECTION = 0x11b6, /* "FOREIGNNOTAVAIL" (GAME.TXT) */
    /* LABELS.TXT words */
    LABEL_WORD_IN = 0x2dee,                 /* "in" */
    LABEL_MISSION = 0x2df0,
    LABEL_MISSIONS = 0x2df2,
    LABEL_INDIAN_ADVISER_REPORT = 0x2df4,
    LABEL_RELIGIOUS_ADVISER_REPORT = 0x2df6,
    LABEL_CONTINENTAL_CONGRESS_ACTIVITIES = 0x2e04,
    LABEL_HORSE_HERDS = 0x2e14,
    LABEL_OK = 0x2e16,
    LABEL_LABOR_ADVISER_REPORT = 0x2e1c,
    LABEL_ECONOMIC_ADVISER_REPORT = 0x2e1e,
    LABEL_COLONY_ADVISER_REPORT = 0x2e20,
    LABEL_NAVAL_ADVISER_REPORT = 0x2e22,
    LABEL_OFF_MAPBOARD = 0x2e24,            /* then "On Mapboard", "In Colonies" */
    LABEL_CLICK_TO_ZOOM = 0x2e2a,           /* "(Click on item to zoom)" */
    LABEL_THOUSANDS = 0x2e2c,               /* "K" */
    LABEL_GOLD = 0x2e30,
    LABEL_SHIP = 0x2e34,
    LABEL_CARGO = 0x2e36,
    LABEL_LOCATION = 0x2e38,                /* (also named LABEL_AI_PLAN) */
    LABEL_DESTINATION = 0x2e3a,
    LABEL_SENTIMENT = 0x2e48,
    LABEL_EXPEDITIONARY_FORCE = 0x2e64,
    LABEL_FOUNDING_FATHERS = 0x2e6c,
    LABEL_FOREIGN_AFFAIRS_REPORT = 0x2e74,
    LABEL_POSSESSIVE = 0x2e76,              /* "'s" */
    LABEL_COLONIES = 0x2e78,
    LABEL_POPULATION = 0x2e7a,
    LABEL_AVERAGE_COLONY = 0x2e7c,
    LABEL_MILITARY_POWER = 0x2e7e,
    LABEL_NAVAL_POWER = 0x2e80,
    LABEL_MERCHANT_MARINE = 0x2e82,
    LABEL_WAR = 0x2e84,
    LABEL_PEACE = 0x2e86,
    LABEL_INTERVENTION_FORCE = 0x2e98,
    LABEL_NEXT_CONGRESS_SESSION = 0x2e9a,
    LABEL_INTERVENTION = 0x2e9c,
    LABEL_EXTINCT = 0x2ebe,
    LABEL_WITHDRAWN = 0x2f36,               /* "(Withdrawn from New World)" */
    LABEL_FREE = 0x2f38,                    /* "Free" (before an independent nation's name) */
    LABEL_PRESS = 0x2f4e,
    LABEL_BID_PRICE = 0x2f50,
    LABEL_ASK_PRICE = 0x2f52,
    LABEL_EUROPEAN_TRADE = 0x2f56,
    LABEL_CARGO_IN_PORT = 0x2f58,
    LABEL_MILITARY_GARRISONS = 0x2f5a,
    LABEL_SONS_OF_LIBERTY = 0x2f5c,
    /* NAMES.TXT @LEVELS: per tribe level the level's name, a settlement, settlements (words) */
    TRIBE_LEVEL_NAMES = 0x9632,
    TRIBE_LEVEL_NAMES_SIZE = 6,
    /* the tribes' and villages' records, more fields */
    INTERVENTION_UNIT_COUNTS = 0x53e2,      /* 4 words: the intervention force (as REF_UNIT_COUNTS) */
};

/* ---- the Europe screen (overlay 04, europe_screen*.c) ---- */
/* (drawing: europe_screen_draw.c) */
enum {
    EUROPE_SCREEN_SELECTED_SHIP = 0x9e1c,   /* word: the ship in port selected (europe_nth_ship's n): its
                                               holds are shown */
    EUROPE_SCREEN_SHIP_CURSOR = 0x9e20,     /* word: the ship in port the docks' focus is on */
    EUROPE_DAMAGED_SHIP_COUNT = 0x0fa4,     /* word: europe_count_ships' ships under repair */
    EUROPE_SCREEN_SELECTED_GOODS = 0x0f9e,  /* byte: the goods outlined in the market */
    EUROPE_PICTURE_NAME = 0x0fba,           /* chars: the picture's name (EUROPE.PIK) */
    EUROPE_PRICE_SEPARATOR = 0x0fc1,        /* chars: between the market's two prices ("/") */
    EUROPE_STATUS_TEXT_BEFORE_GOLD = 0x0fc3,    /* chars: europe_screen_status_trade's text before the
                                                   treasury, and after it (probably the parentheses) */
    EUROPE_STATUS_TEXT_AFTER_GOLD = 0x0fc5,
    EUROPE_BUTTON_LABELS = 0x93d8,          /* 3 words: the buttons' labels (Recruit, Purchase, Train) */
    LABEL_WORDS = 0x2dba,                   /* words: LABELS.TXT's words (europe_screen_status_ship's) */
    LABEL_EXPECTED_SOON = 0x2dcc,           /* word: LABELS.TXT: the ships sailing to Europe */
    LABEL_BOUND_FOR = 0x2dce,               /* word: LABELS.TXT: the ships sailing to the New World */
    LABEL_ASKING = 0x2eb2,                  /* word: LABELS.TXT: before the buying price */
    LABEL_BIDDING = 0x2eb4,                 /* word: LABELS.TXT: before the selling price */
    LABEL_BOYCOTTED = 0x2ec0,               /* word: LABELS.TXT: instead of the prices */
    LABEL_TITLE_TAX = 0x93b0,               /* word: @CTITLE: before the tax rate in the title */
    LABEL_TRADE_FOR = 12,                   /* COLONY_MESSAGE_LABELS: europe_screen_status_trade's (judging */
    LABEL_TRADE_BUYING = 13,                /* by their use) */
    LABEL_TRADE_SELLING = 14,
    /* the places off the map (x = y = this + nation) of the ships at sea */
    EUROPE_OUTBOUND_POSITION = -28,         /* sailing to the New World */
    EUROPE_OUTBOUND_POSITION_2 = -24,
    EUROPE_INBOUND_POSITION = -16,          /* sailing to Europe */
    EUROPE_INBOUND_POSITION_2 = -12,
};
/* (the market: europe_screen_market.c) */
/* The market's 9-byte records per cargo (MARKET_SPREADS is the third byte's address): signed bytes.
 * Purchases push a nation's EUROPEAN_NATION_PRICE_PRESSURE down, sales up, and every turn it moves
 * by the drift; at -100 * the rise threshold the price goes up, at 100 * the fall threshold down. */
enum {
    MARKET_RECORDS = 0x96fe,
    MARKET_MINIMUM_PRICE = 0,
    MARKET_MAXIMUM_PRICE = 1,           /* (the AI's target for tools and muskets starts here) */
    MARKET_SPREAD = 2,
    MARKET_RISE_THRESHOLD = 3,
    MARKET_FALL_THRESHOLD = 4,
    MARKET_DRIFT = 5,                   /* added to the pressure every turn */
    MARKET_VOLUME_SHIFT = 6,            /* a purchase or sale weighs amount << this */
    EUROPEAN_NATION_PRICE_PRESSURE = 0x5c,  /* a word per cargo (see above) */
    EUROPEAN_NATION_TRADE_GOLD = 0x7c,  /* a long per cargo: sales (after tax) less purchases */
    EUROPEAN_NATION_TRADE_VOLUME = 0xbc,    /* a long per cargo: the amount sold less bought
                                               (nation_change_tax_rate's choice of goods) */
    EUROPEAN_NATION_MARKET_VOLUME = 0xfc,   /* a long per cargo: the same (summed over the nations,
                                               european_market_adjust_prices) */
    EUROPEAN_NATION_TRADE_INCOME = 0x26,    /* long: sales after tax (the tax goes to the royal fund) */
    MARKET_FOREIGN_VOLUME = 0x53ea,     /* a word per cargo: added to the nations' volumes; less
                                           1/128 of the total at each of nation 0's turns */
    EUROPEAN_SELL_PRICES = 0x84bc,      /* 16 bytes per European nation: its selling prices */
    /* word: set while europe_screen_run runs (COLONY_SCREEN_OPEN's twin) */
    EUROPE_SCREEN_OPEN = 0x892,
    /* LABELS.TXT words of the receipt: "Sold", "Bought", "at", "/ton", "Price", "Tax", "Net" */
    LABEL_SOLD = 0x2ec8, LABEL_BOUGHT = 0x2eca, LABEL_AT = 0x2ecc, LABEL_PER_TON = 0x2ece,
    LABEL_PRICE = 0x2ed0, LABEL_TAX = 0x2ed2, LABEL_NET = 0x2ed4,
    /* strings of the data segment: GAME.TXT sections and punctuation */
    PRICE_UP_SECTION = 0xfa8,           /* "PRICEUP" */
    PRICE_DOWN_SECTION = 0xfb0,         /* "PRICEDOWN" */
    EUROPE_NO_SHIP_MARK = 0xfca,        /* "!" */
    EUROPE_NO_ROOM_MARK = 0xfcc,        /* "!" */
    BUY_AMOUNT_SECTION = 0xfce,         /* "HOWMUCH4" */
    EUROPE_OPEN_PARENTHESIS = 0xfd7,    /* "(" */
    EUROPE_CLOSE_PARENTHESIS = 0xfd9,   /* ")" */
    NOT_ENOUGH_GOLD_SECTION = 0xfdb,    /* "TUTORIAL18" */
    SELL_AMOUNT_SECTION = 0xfe6,        /* "HOWMUCH5" */
    EUROPE_FULL_STOP = 0xfef,           /* "." */
    EUROPE_TRANSFER_NO_ROOM_MARK = 0xff1,   /* "!" */
    EUROPE_TRANSFER_AMOUNT_SECTION = 0xff3, /* "HOWMUCH3" */
    LIFT_BOYCOTT_SECTION = 0x1033,      /* "KISSUP" */
    LIFT_BOYCOTT_UNAFFORDABLE_SECTION = 0x103a, /* "KISSSORRY" */
    TAX_OPTIONS_SECTION = 0x105f,       /* "TAXOPTIONS" */
    TEA_PARTY_SECTION = 0x106a,         /* "TEAPARTY" */
};
/* (clicks, menus, keys: europe_screen_input.c) */
/* What europe_screen_area_at_mouse finds under the mouse (EUROPE_SCREEN_MOUSE_AREA). */
enum EuropeScreenArea {
    EUROPE_AREA_MARKET = 0, EUROPE_AREA_PORT = 1,      /* the market's goods; the ships in port */
    EUROPE_AREA_OUTBOUND = 2, EUROPE_AREA_INBOUND = 3,  /* the ships bound for the New World, expected */
    EUROPE_AREA_DOCK_UNITS = 4, EUROPE_AREA_BUTTONS = 5,
    EUROPE_AREA_DRAGGED_SHIP = 8,        /* a ship in port being dragged */
    EUROPE_AREA_DRAGGED_SHIP_AT_SEA = 9, /* a ship at sea being dragged */
    EUROPE_AREA_DRAGGED_GOODS = 10,
    EUROPE_AREA_EXIT = 11,
    EUROPE_AREA_NONE = 0xf,
};
/* The panel with the keyboard focus (EUROPE_SCREEN_FOCUS). */
enum { EUROPE_FOCUS_MARKET = 0, EUROPE_FOCUS_DOCKS = 1, EUROPE_FOCUS_DOCK_UNITS = 2 };
enum {
    EUROPE_DRAGGED_HOLD = 0x9e1e,       /* word: the hold goods are dragged from */
    EUROPE_DRAG_FROM_MARKET = 0x9e22,   /* word: the goods dragged come from the market (0: a ship) */
    EUROPE_DRAGGED_CARGO = 0x9e24,      /* word: the goods dragged */
    EUROPE_DRAGGED_AMOUNT = 0x9e26,     /* word */
    EUROPE_PORT_PRESS = 0x9e28,         /* word: the press in the port was on the holds (1) or the ships (0) */
    EUROPE_SCREEN_MOUSE_AREA_COPY = 0x9e3c, /* word */
    EUROPE_SCREEN_DRAG_TIME = 0x9e34,   /* long: the clock + 8 at the last press */
    EUROPE_PRESSED_SHIP = 0x1044,       /* word: EUROPE_SELECTED_SHIP at the press on a ship */
    EUROPE_MARKET_DESCRIBED = 0xfa6,    /* byte: the goods described while hovered (0xfe: none) */
    EUROPE_MARKET_HOVERED = 0xfa7,      /* byte: set while the mouse hovers over the market (the
                                           market is not blinked then) */
    HEADER_FLAGS_HIGH = 0x5383,         /* byte: HEADER_FLAGS' high byte */
    HEADER_FLAG_CHEAT_MODE = 0x20,      /* in it: the cheat keys work */
    TUTORIAL_EUROPE = 0x20,             /* HEADER_TUTORIAL_SHOWN: TUTORIAL17 */
    LABEL_IN = 0x2dc8,                  /* LABELS.TXT: "in" ("English Caravel in London") */
    /* GAME.TXT sections */
    SAIL_AWAY_SECTION = 0xffc,          /* "SAILAWAY" */
    EUROPE_SHIP_CLICK_SECTION = 0x1005, /* "EUROPESHIPCLICK" */
    EUROPE_SHIP_OPTIONS_SECTION = 0x1015,   /* "EUROPESHIPOPTIONS" */
    SOME_BOYCOTT_SECTION = 0x1027,      /* "SOMEBOYCOTT" */
    EUROPE_ARM_SECTION = 0x104a,        /* "EUROPEARM" */
    ARM_OPTIONS_SECTION = 0x1054,       /* "ARMOPTIONS" */
    EUROPE_TUTORIAL_SECTION = 0x1129,   /* "TUTORIAL17" */
    EUROPE_ARM_OPEN_PARENTHESIS = 0x1046,   /* "(" (the dock unit's description) */
    EUROPE_ARM_CLOSE_PARENTHESIS = 0x1048,  /* ")" */
};
/* (the king, recruiting, the Europe turn: europe_screen_king.c) */
enum {
    /* The European nation's record (EUROPEAN_NATIONS), more fields. */
    EUROPEAN_NATION_FLAGS = 0x00,           /* byte */
    EUROPEAN_NATION_FLAG_NO_WAR = 0x04,     /* the king declares no war on it (less certain) */
    EUROPEAN_NATION_FLAG_20 = 0x20,         /* cleared at each Europe turn */
    EUROPEAN_NATION_FLAG_IMMIGRATED = 0x40, /* an immigrant came (nation_europe_turn); then units in
                                               Europe with a job cost crosses (nation_crosses_needed) */
    EUROPEAN_NATION_DOCK_RECRUITS = 0x02,   /* 3 bytes: the specialties waiting on the docks (recruits;
                                               NO_SPECIALTY: a free colonist) */
    DOCK_RECRUIT_COUNT = 3,
    EUROPEAN_NATION_TAX_DEMANDS = 0x05,     /* byte: the king's demands for money met with a tax rise
                                               (king_demand_tax_increase) */
    EUROPEAN_NATION_RECRUITS_BOUGHT = 0x06, /* byte: recruits paid for (up to 180): the price rises */
    EUROPEAN_NATION_TAX_CHANGE = 0x10,      /* word: the last change king_raise_tax made */
    EUROPEAN_NATION_ARTILLERY_BOUGHT = 0x1e,    /* word: artillery bought: each costs 100 more */
    EUROPEAN_NATION_CROSSES = 0x2e,         /* word: crosses toward the next immigrant */
    EUROPEAN_NATION_CROSSES_NEEDED = 0x30,  /* word: nation_crosses_needed's last result */
    EUROPEAN_NATION_NEW_UNIT_09 = 0x32,     /* 2 bytes: copied to the bytes 9 and 10 of the units bought
                                               in Europe (europe_purchase) (less certain) */
    RELATION_WAR = 0x10,                    /* the king declared war (king_declare_war: instead of
                                               RELATION_PEACE) (less certain) */
    WAR_DECLARED_TURNS = 0x53c8,            /* a word per European nation: the TURN the king last
                                               declared war on it */
    KING_WIFE_ORDINAL = 0x53a7,             /* signed byte: the king's marriages (KINGWIFE, ORDINAL) */
    KING_WAR_COUNTRY = 0x53a8,              /* signed byte: the country the king fights (COUNTRIES's
                                               line, from 1: KINGWAR, KINGVICTORY) */
    /* nation_gather_statistics's bytes and words per European nation (less certain) */
    NATION_TAX_FACTOR = 0x9410,             /* byte: adds to king_raise_tax's roll */
    NATION_WAR_FACTOR = 0x941c,             /* word: king_declare_war sums it over the nations at war */
    NATION_MILITARY = 0x942c,               /* byte: the bigger, the more units the king sends to a war */
    EUROPE_HUMAN_HAS_SHIP = 0x14c,          /* word: set by nation_europe_turn when the human player
                                               has a ship in Europe (less certain) */
    MARKET_INITIAL_PRICE_LOW = 0x96fc,      /* bytes, in MARKET_RECORD_SIZE records per cargo: the */
    MARKET_INITIAL_PRICE_HIGH = 0x96fd,     /* range of a new game's prices (european_nations_init) */
    PURCHASES = 0x978d,                     /* 6 records of 6 bytes: what Europe sells (europe_purchase) */
    PURCHASE_SIZE = 6,
    PURCHASE_COUNT = 6,
    PURCHASE_UNIT_TYPE = 0,                 /* byte */
    PURCHASE_PRICE = 3,                     /* word */
    LABEL_COST = 0x2dd4,                    /* word: LABELS.TXT "(Cost:" */
    LABEL_COST_END = 0x2dd6,                /* ")" */
    COST_SEPARATOR = 0x107f,                /* "|   " (the train menu's lines) */
    COST_SEPARATOR_2 = 0x111a,              /* "|   " (the purchase menu's) */
    /* GAME.TXT sections */
    KING_RECRUIT_SECTION = 0x1073,          /* "KINGRECRUIT": the train menu */
    KING_NO_SECTION = 0x1084,               /* "KINGNO" */
    KING_FUND_SECTION = 0x108b,             /* "KINGFUND" */
    KING_TAX_SECTION = 0x1094,              /* "KINGTAX" */
    KING_NOTHING_SECTION = 0x109c,          /* "KINGNOTHING" */
    KING_LOWER_SECTION = 0x10a8,            /* "KINGLOWER" */
    KING_RAISE_SECTION = 0x10b2,            /* "KINGRAISE" */
    LOST_CITY_RECRUIT_SECTION = 0x10f1,     /* "LOSTCITY0" */
    RECRUIT_CHOOSE_SECTION = 0x10fb,        /* "RECRUITCHOOSE" */
    RECRUIT_SECTION = 0x1109,               /* "RECRUIT" */
    PURCHASE_SECTION = 0x1111,              /* "PURCHASE" */
    REALLY_BUY_SECTION = 0x111f,            /* "REALLYBUY" */
    KING_NEW_WAR_SECTION = 0x1134,          /* "KINGNEWWAR" */
    KING_VICTORY_SECTION = 0x113f,          /* "KINGVICTORY" */
    COUNTRIES_SECTION = 0x114b,             /* "COUNTRIES" */
    KING_WIFE_SECTION = 0x1155,             /* "KINGWIFE" */
    ORDINAL_SECTION = 0x115e,               /* "ORDINAL" */
    KING_WAR_SECTION = 0x1166,              /* "KINGWAR" */
    COUNTRIES_SECTION_2 = 0x116e,           /* "COUNTRIES" */
    KING_NAVIGATION_ACT_SECTION = 0x1178,   /* "KINGNAVACT" */
    KING_STAMP_ACT_SECTION = 0x1183,        /* "KINGSTAMPACT" */
    UNREST_SECTION = 0x1190,                /* "UNREST" */
    IMMIGRANT_TUTORIAL_SECTION = 0x1197,    /* "TUTORIAL5" */
    TUTORIAL_IMMIGRANT = 0x01,              /* HEADER_TUTORIAL_SHOWN_2: TUTORIAL5 */
    /* message_add_element's lines of the train menu beyond the specialties */
    MENU_PREVIOUS_PAGE = 0x62,
    MENU_NEXT_PAGE = 0x63,
};

/* ---- diplomacy (overlay 15, diplomacy*.c) ---- */
enum {
    NATION_RANK_ORDER = 0xa150,         /* 4 bytes: the European nations by rank (european_nations_rank);
                                           the last: the one nation_wants_war_with never fights */
    EUROPEAN_NATION_PEACE_TERM = 0x40,  /* a byte per European nation: 1 after a treaty between computer
                                           players, 0 after a war (nations_update_relations); after a
                                           talk in peace with the human player, (6 - difficulty) * 2
                                           (halved with Franklin) (less certain) */
};

/* The score and the Hall of Fame (overlay 05, reports_score.c) */
enum {
    TEXT_COLOR_SHADOW = 0x833,              /* byte: the large font's shadow */
    SCORE_BAR_BACKGROUND_COLOR = 0x835,     /* byte: behind the score's bar (also LAND_PANEL_PATTERN) */
    /* the year independence was declared (less certain): a signed byte of hundreds and one of
       the rest (the same bytes as KING_WIFE_ORDINAL and KING_WAR_COUNTRY) */
    INDEPENDENCE_YEAR_HIGH = 0x53a7,
    INDEPENDENCE_YEAR_LOW = 0x53a8,
    HEADER_FLAG_INDEPENDENCE_WON = 0x08,    /* HEADER_FLAGS: independence achieved (less certain) */
    HEADER_FLAG_SCORING_COMPLETE = 0x10,    /* HEADER_FLAGS: the score is final ("SCORING COMPLETE") */
    EUROPEAN_NATION_VILLAGES_BURNED = 0x18, /* byte */
    /* LABELS.TXT words */
    LABEL_OF_THE = 0x2de0,
    LABEL_COLONIZATION_SCORE = 0x2e9e,
    LABEL_CITIZENS = 0x2ea0,
    LABEL_INDEPENDENCE = 0x2ea2,
    LABEL_VILLAGES_BURNED = 0x2ea4,
    LABEL_ACHIEVED = 0x2ea8,
    LABEL_TOTAL_SCORE = 0x2eac,
    LABEL_SCORING_COMPLETE = 0x2eb6,
    LABEL_CONTINENTAL_CONGRESS = 0x2ec6,
    LABEL_EARLY_REVOLUTION = 0x2ed6,
    LABEL_PRIOR_NATIONS = 0x2ed8,
    LABEL_HALL_OF_FAME = 0x2f3a,            /* "COLONIZATION HALL OF FAME" */
    LABEL_TO = 0x2f3c,
    LABEL_AD = 0x2f3e,                      /* "A.D." */
    LABEL_PRESIDENT = 0x2f40,
    LABEL_GENERAL = 0x2f42,                 /* "General, Continental Army" */
    LABEL_LEADER = 0x2f44,
    LABEL_SCORE = 0x2f46,
    LABEL_COLONIZATION_RATING = 0x2f48,
    /* strings */
    SCORE_PICTURE_NAME = 0x11c6,            /* "WOODPANL" */
    EXPLOITS_SPRITE_PREFIX = 0x11cf,        /* "SCORE": SCORE01.SS to SCORE24.SS */
    EXPLOITS_SPRITE_ZERO = 0x11d5,          /* "0" */
    EXPLOITS_PICTURE_NAME = 0x11d7,         /* "WOODPAN2" */
    EXPLOITS_SECTION = 0x11e0,              /* "EXPLOITS" (GAME.TXT) */
    EXPLOITS_RANKS_SECTION = 0x11e9,        /* "SCORE" (GAME.TXT): the 24 ranks */
    HALL_OF_FAME_READ_MODE = 0x11ef,        /* "rb" */
    HALL_OF_FAME_FILE = 0x11f2,             /* "HALLFAME.DAT" */
    HALL_OF_FAME_PICTURE_NAME = 0x11ff,     /* "WOODPANL" */
    INDEPENDENT_SECTION = 0x1208,           /* "INDEPENDENT" (NAMES.TXT) */
    NAMES_FILE_NAME = 0x1214,               /* "NAMES" */
    HALL_OF_FAME_RATING_BEFORE = 0x121a,    /* "--- " */
    HALL_OF_FAME_RATING_AFTER = 0x121f,     /* " ---" */
    HALL_OF_FAME_WRITE_MODE = 0x1224,       /* "wb" */
    HALL_OF_FAME_FILE_2 = 0x1227,           /* "HALLFAME.DAT" */
};

/* Overlay 08: the units' actions (pioneers' work, colonies founded, going somewhere, trade
 * routes, loading and unloading), the voyages to and from Europe, and the statistics the
 * computer players and the advisers use (unit_actions.c, unit_trade_routes.c, voyages.c, statistics.c). */
enum {
    UNIT_VOYAGE_TURNS = 0x16,       /* byte: the turns left of a voyage leg to or from Europe */
    UNIT_HOME_COLONY = 0x06,        /* signed byte: a European unit's colony (colony_at its tile when
                                       nation_gather_statistics finds -1) */
    TERRAIN_TYPE_WORK_TURNS = 0x04, /* byte: a pioneer's turns of work for a road (plowing: 2 more) */
    PLAYER_COLONY_NAMES_USED = 0x32,    /* word: the COLONY.TXT names the nation has given */
    EUROPE_ARRIVING_POSITION = -32, /* where the ships back from Europe wait to be landed (with
                                       EUROPE_POSITION, relative to the nation's index) */
    HEADER_FLAG_SHOW_EUROPEAN_TURNS = 0x4000,   /* HEADER_FLAGS: with REVEAL_MAP, the European */
    HEADER_FLAG_SHOW_NATIVE_TURNS = 0x8000,     /* and the natives' turns are drawn */
    CARGO_LOADING_FIRST = 6,        /* trade_route_stop_cargo: the goods to load from here */
    /* LABELS.TXT @MISC lines (status_append_label, status_show_label) */
    STATUS_LABEL_NO_CARGO_READY = 0x14,     /* "No cargo ready for transport!" */
    STATUS_LABEL_NO_HOLDS = 0x15,           /* "No cargo holds available!" */
    STATUS_LABEL_NO_CARGO = 0x16,           /* "No cargo on board!" */
    STATUS_LABEL_LOADING = 0x17,            /* "Loading" */
    STATUS_LABEL_UNLOADING = 0x18,          /* "Unloading" */
    STATUS_LABEL_ONTO = 0x19,               /* "onto" */
    STATUS_LABEL_IN = 0x1a,                 /* "in" */
    STATUS_LABEL_KIND = 3,                  /* status_show_label's kind */
    /* strings and GAME.TXT sections */
    COLONY_NAME_UNKNOWN = 0x1434,           /* "?": a colony's name when COLONY.TXT has none */
    COLONY_NAMES_ENGLISH = 0x1436,          /* "ENGLISH": the sections of COLONY.TXT */
    COLONY_NAMES_FRENCH = 0x143e,
    COLONY_NAMES_SPANISH = 0x1445,
    COLONY_NAMES_DUTCH = 0x144d,
    COLONY_NAMES_FILE = 0x1453,             /* "COLONY": COLONY.TXT */
    USED_UP_TOOLS_SECTION = 0x145a,         /* "USEDUPTOOLS" */
    CLEAR_CUT_SECTION = 0x1466,             /* "CLEARCUT": lumber from the forest cleared */
    NAME_COLONY_SECTION = 0x146f,           /* "COLONY": the new colony's name asked */
    ROUTE_LOOP_SECTION = 0x1476,            /* "ROUTELOOP": a trade route with one stop */
    WAREHOUSE_FULL_SECTION_2 = 0x1480,      /* "WAREHOUSEFULL" (WAREHOUSE_FULL_SECTION: the colony screen's) */
    LOOT_CASH_SECTION = 0x148e,             /* "LOOTCASH": a treasure arrives in Europe */
    COLONY_NAME_LENGTH = 0x17,              /* the characters of a colony's name (and the 0) */
    TREASURE_MUSIC = 0x24,                  /* music_play_track's track for a treasure cashed */
    FOUND_COLONY_SOUND = 0x54,              /* sound_command */
    FIRST_EVENT_COLONY = 2,                 /* first_event_show: the first colony founded */
    FIRST_EVENT_CARGO_IN_EUROPE = 9,        /* a ship with cargo arrived in Europe */
    EUROPE_HUMAN_SHIP = 0x14e,              /* word: the ship EUROPE_HUMAN_HAS_SHIP is about */
    FATHER_PETER_MINUIT = 2,                /* nation_has_founding_father: the natives' land is free */
    FATHER_FERDINAND_MAGELLAN = 5,          /* the voyages are shorter */
};

/* ---- the founding fathers, the liberty bells and independence (overlay 06: fathers.c,
 * independence.c) ---- */
enum {
    FATHER_CATEGORY = 0x02,                 /* FATHERS: byte, 0 to 4 (@FOUNDING in NAMES.TXT) */
    FATHER_WEIGHTS = 0x03,                  /* FATHERS: a byte per era (founding_father_era) */
    /* word: @FOUNDING's sixth line, "Independence" (a string table index; after the 5 categories) */
    FATHER_CATEGORY_INDEPENDENCE_NAME = 0x96f2,
    LABEL_ADVISER = 0x2e88,                 /* LABELS.TXT "Adviser" */
    CONGRESS_SPRITE_PREFIX = 0x1234,        /* "CC-": CC-00.SS to CC-24.SS, the fathers' portraits */
    CONGRESS_SPRITE_ZERO = 0x1238,          /* "0" */
    CONGRESS_PICTURE_NAME = 0x1253,         /* "CCBKGD" */
    /* GAME.TXT sections */
    FREEDOM_SECTION = 0x125a,               /* "FREEDOM": a father joins */
    WHICH_FREEDOM_SECTION = 0x1262,         /* "WHICHFREEDOM": the election's menu */
    AMBUSH_HINT_SECTION = 0x126f,           /* "AMBUSHHINT" */
    CONSIDER_SECTION = 0x127a,              /* "CONSIDER" */
    SEIZURE_SECTION = 0x1284,               /* "SEIZURE": the King seizes a ship in Europe */
    SUCCESSION_SECTION = 0x128c,            /* "SUCCESSION": the war of succession */
    SEIZURE_SEA_SECTION = 0x1297,           /* "SEIZURESEA" */
    SEIZURE_LAND_SECTION = 0x12a2,          /* "SEIZURELAND" */
    TORY_UPRISING_SECTION = 0x12ae,         /* "TORYUPRISING" */
    INVASION_SECTION = 0x12bb,              /* "INVASION": the King's force lands */
    INTERVENE_SECTION = 0x12c4,             /* "INTERVENE": the intervention force lands */
    MERCS_SECTION = 0x12ce,                 /* "MERCS": the mercenaries land */
    FRIEND_SECTION = 0x12d4,                /* "FRIEND": a line per nation */
    INTERVENTION_SECTION = 0x12db,          /* "INTERVENTION": the intervening nation declares war */
    INDEPENDENCE_SECTION = 0x130b,          /* "INDEPENDENCE": independence declared */
    KING_BUY_SECTION = 0x1318,              /* "KINGBUY": the King adds to his force */
    KING_MOBILIZE_SECTION = 0x1320,         /* "KINGMOBILIZE" */
    MOBILIZE_SECTION = 0x132d,              /* "MOBILIZE": a unit joins the Continental Army */
    MOBILIZE_2_SECTION = 0x1336,            /* "MOBILIZE2": several */
    MERCENARIES_SECTION = 0x1340,           /* "MERCENARIES": during the war */
    MERCENARIES_SECTION_2 = 0x134c,         /* "MERCENARIES": before the declaration */
    REBEL_UP_50_SECTION = 0x1358,           /* "REBELUP50" */
    REBEL_UP_SECTION = 0x1362,              /* "REBELUP" */
    REBEL_DOWN_SECTION = 0x136a,            /* "REBELDOWN" */
    ALREADY_REVOLUTION_SECTION = 0x1374,    /* "ALREADYREVOLUTION" */
    TOO_TORY_SECTION = 0x1386,              /* "TOOTORY" */
    MULTI_REVOLUTION_SECTION = 0x138e,      /* "MULTIREV" */
    DECLARE_SECTION = 0x1397,               /* "DECLARE": the declaration confirmed */
    /* the Declaration of Independence's picture and sprites */
    DECLARATION_PICTURE_NAME = 0x12e8,      /* "DECOIND" */
    DECLARATION_UPPER_SPRITE = 0x12f0,      /* "DEC-UPP0": DEC-UPPA.SS ... (the 8th character set) */
    DECLARATION_LOWER_SPRITE = 0x12f9,      /* "DEC-LOW0" */
    DECLARATION_FLOURISH_SPRITE = 0x1302,   /* "DEC-SQIG" */
    PLAYER_LEADER_NAME = 0x00,              /* PLAYERS: a string (the leader's name) */
    COLONY_FLAG_TORY_UPRISING = 0x01,       /* COLONY_FLAGS: the Tories have risen near it */
    /* EUROPEAN_NATION_FLAGS: the Continental Army mobilized (war_of_independence_turn; the
       combat's COMBAT_NATION_CONTINENTAL_ARMY) */
    EUROPEAN_NATION_FLAG_ARMY_MOBILIZED = 0x08,
    EUROPEAN_NATION_UNKNOWN_16 = 0x16,      /* word: cleared at the declaration (rebels and Tories) */
};

/* ---- trade routes (overlay 18, trade_routes.c) ---- */
enum {
    /* the routes' records (SELECTED_TRADE_ROUTE's segment): VICEROY.EXE's paragraph 0x1b22 */
    TRADE_ROUTES_SEGMENT = 0x1c32,
    TRADE_ROUTE_SIZE = 0x4a,
    TRADE_ROUTE_MAXIMUM = 12,
    TRADE_ROUTE_NAME = 0x00,            /* 32 chars (TRADENAME's input: up to 31) */
    TRADE_ROUTE_BY_SEA = 0x20,          /* byte: 1 a route of ships, 0 one of wagon trains */
    TRADE_ROUTE_STOP_COUNT = 0x21,      /* byte: up to 4 (the editor's rows) */
    TRADE_ROUTE_STOPS = 0x22,           /* the stops, 10 bytes each: */
    TRADE_STOP_SIZE = 10,
    TRADE_STOP_COLONY = 0x00,           /* word: a colony, or TRADE_STOP_EUROPE */
    TRADE_STOP_EUROPE = 999,
    TRADE_STOP_CARGO_COUNTS = 0x02,     /* byte: the low nibble the cargo unloaded, the high one loaded */
    TRADE_STOP_LOAD_CARGO = 0x03,       /* 3 bytes: the cargo loaded (slots 6 to 11), a nibble each,
                                           the low nibble first */
    TRADE_STOP_UNLOAD_CARGO = 0x06,     /* 3 bytes: the cargo unloaded (slots 0 to 5) */
    TRADE_STOP_LOAD_SLOTS = 6,          /* the first slot of the cargo loaded */
    TRADE_ROUTE_EDITOR_UNIT = 0xa160,   /* word: the unit display_unit_create made for the editor's
                                           menus of stops (deleted when the editor closes) */
    TRADE_ROUTE_LAST_EDITED = 0x1d69,   /* signed byte: the route the editor last opened */
    /* LABELS.TXT words: the editor's title, "Name", "Type", "by sea" ... (TRADE_ROUTE_LABEL_*) */
    TRADE_ROUTE_LABELS = 0x93de,
    TRADE_ROUTE_LABEL_TITLE = 0,
    TRADE_ROUTE_LABEL_NAME = 1,
    TRADE_ROUTE_LABEL_TYPE = 2,
    TRADE_ROUTE_LABEL_SEA = 3,
    TRADE_ROUTE_LABEL_LAND = 4,
    TRADE_ROUTE_LABEL_STOP = 5,         /* the columns' headings: the stop, the cargo unloaded, loaded */
    TRADE_ROUTE_LABEL_UNLOAD = 6,
    TRADE_ROUTE_LABEL_LOAD = 7,
    LABEL_DELETE_STOP = 0x93ee,         /* the menu of destinations' line removing the stop (less certain) */
    /* unit_choose_destination's menu lines besides the colonies (their numbers, 1 more than the
       results) */
    DESTINATION_PREVIOUS_PAGE = 0x3e5,
    DESTINATION_NEXT_PAGE = 0x3e6,
    DESTINATION_EUROPE = 0x3e8,
    DESTINATION_DELETE_STOP = 0x3e9,
    /* GAME.TXT sections */
    SAIL_PORT_SECTION = 0x1cee,         /* "SAILPORT": a ship's destination */
    TRAVEL_PLACE_SECTION = 0x1cf7,      /* "TRAVELPLACE": a land unit's */
    TRADE_START_SECTION = 0x1d03,       /* "TRADESTART": a new route's stops */
    TRADE_NONE_SECTION = 0x1d0e,        /* "TRADENONE" */
    TRADE_NONE_OF_TYPE_SECTION = 0x1d18,    /* "TRADENONE2" */
    STOP_SAIL_PORT_SECTION = 0x1d23,    /* "SAILPORT" again (trade_route_choose_stop) */
    STOP_TRAVEL_PLACE_SECTION = 0x1d2c, /* "TRAVELPLACE" again */
    TRADE_STOP_NUMBER_WIDTH_TEXT = 0x1d38,  /* "0.  ": the stop numbers' width */
    CARGO_LOAD_SECTION = 0x1d3d,        /* "CARGOLOAD" */
    CARGO_UNLOAD_SECTION = 0x1d47,      /* "CARGOUNLOAD" */
    TRADE_RENAME_SECTION = 0x1d53,      /* "TRADENAME" (the editor's name clicked) */
    TRADE_SELECT_SECTION = 0x1d5d,      /* "TRADESELECT" */
    TRADE_MANY_SECTION = 0x1d6a,        /* "TRADEMANY" */
    TRADE_TYPE_SECTION = 0x1d74,        /* "TRADETYPE" */
    TRADE_NAMES_SECTION = 0x1d7e,       /* "TRADENAMES": the names given to new routes */
    TRADE_NAME_SUFFIX = 0x1d89,         /* " A": after a name already taken (then B, C ...) */
    TRADE_NAME_SECTION = 0x1d8c,        /* "TRADENAME" */
    TRADE_DELETE_SECTION = 0x1d96,      /* "TRADEDELETE" */
    SURE_DELETE_SECTION = 0x1da2,       /* "SUREDELETE" */
};

/* ---- the Lost City Rumours (overlay 18, rumours.c) ---- */
enum {
    RUMOURS_EXPLORED = 0x1dc6,          /* byte: the rumours explored (and rolls again), all nations */
    LOST_CITIES_FOUND = 0x1dc7,         /* byte: the treasures of lost cities found (at most 7) */
    PLAYER_FLAGS = 0x30,                /* byte of a PLAYERS record */
    PLAYER_FLAG_MOUNDS_FOUND = 0x40,    /* a rumour has turned into burial mounds (LOSTCITY4): the
                                           first that would have lost the unit (LOSTCITY5) does */
    LOST_CITY_SECTION = 0x1dae,         /* "LOSTCITY": LOSTCITY1 to LOSTCITY9 (GAME.TXT) */
    BURIAL_SECTION = 0x1db7,            /* "BURIAL": BURIAL1 to BURIAL3, the mounds dug */
    SCREWED_SECTION = 0x1dbe,           /* "SCREWED": the mounds were the natives' */
};

/* ---- saving and loading (overlay 26, saves.c) ----
 * A save file (COLONY00.SAV ... COLONY09.SAV) holds the signature "COLONIZE", the version (a
 * word), the map's width and height, the game header, the players, the nations' views, the
 * colonies, units, European nations, villages and tribes, the tables of the nations and regions
 * (the blocks of saves.c), the map's four layers, the path finding's grids, the seeds and the
 * trade routes. */
enum {
    SAVE_VERSION = 0x81a,                   /* word: a file of another version is refused */
    TRADE_ROUTES_SIZE = 0x378,              /* the trade routes' records: 12 of 0x4a bytes at
                                               TRADE_ROUTES_SEGMENT's offset 0 */
    GAME_HEADER = 0x5380,                   /* the game header: 0x8e bytes (YEAR, SEASON ...) */
    GAME_HEADER_SIZE = 0x8e,
    PLAYERS_SIZE = 4 * PLAYER_SIZE,
    SAVED_AI_STATE = 0x9184,                /* 8 bytes kept with the computer players' tables (less certain) */
    AI_REGION_PLANS = 0x91cc,               /* 8 x 16 bytes: per nation and land region (the computer
                                               players', less certain) */
    SAVE_SLOT_FILLED = 0xa60c,              /* a byte per slot: the save slots' list found a game there */
    SAVE_SLOTS = 8,                         /* the slots offered when saving (10 when loading: the */
    LOAD_SLOTS = 10,                        /*   last two are the autosaves) */
    /* strings and GAME.TXT sections */
    SAVE_FILE_PREFIX = 0x20e2,              /* "COLONY" */
    SAVE_FILE_SUFFIX = 0x20e9,              /* ".SAV" */
    SAVE_SLOT_EMPTY = 0x20ee,               /* "(EMPTY)" */
    SAVE_GAME_SECTION = 0x20f6,             /* "SAVEGAME": the save slots' list */
    SAVE_GOOD_SECTION = 0x20ff,             /* "SAVEGOOD" */
    SAVE_MEMORY_SECTION = 0x2108,           /* "SAVEMEM" */
    SAVE_ERROR_SECTION = 0x2110,            /* "SAVEERROR" */
    LOAD_GAME_SECTION = 0x211a,             /* "LOADGAME" */
    LOAD_GOOD_SECTION = 0x2123,             /* "LOADGOOD" */
    LOAD_NOT_SECTION = 0x212c,              /* "LOADNOT": not a save file (or a newer one) */
    LOAD_OLD_SECTION = 0x2134,              /* "LOADOLD": an older version's */
    LOAD_SIZE_SECTION = 0x213c,             /* "LOADSIZE": a map of another size */
    LOAD_MEMORY_SECTION = 0x2145,           /* "SAVEMEM" */
    LOAD_ERROR_SECTION = 0x214d,            /* "LOADERROR" */
    FILE_LIST_PREVIOUS = 0x2158,            /* "(More)": file_choose_dialog's previous page */
    FILE_LIST_NEXT = 0x215f,                /* "(More)": its next page */
    FILE_MODE_WRITE = 0x2176,               /* "wb" */
    SAVE_FILE_SIGNATURE = 0x217a,           /* "COLONIZE" */
    FILE_MODE_READ = 0x2183,                /* "rb" */
    FILE_MODE_READ_2 = 0x2186,              /* "rb" */
    /* game_save_file's and game_load_file's results */
    SAVE_OK = 0, SAVE_FAILED = 1, SAVE_NO_MEMORY = 2,
    LOAD_OK = 0, LOAD_FAILED = 1, LOAD_NOT_A_SAVE = 2, LOAD_OLD_VERSION = 3, LOAD_WRONG_SIZE = 4,
    LOAD_NO_MEMORY = 5,
};

/* ---- the names read at the start (names.c): NAMES.TXT's, LABELS.TXT's and PEDIA.TXT's sections ---- */
enum {
    NAMES_TEXT_FILE = 0x882,                /* "NAMES" */
    LABELS_TEXT_FILE = 0x888,               /* "LABELS" */
    PEDIA_TEXT_FILE_2 = 0x22ec,             /* "PEDIA" (names_load's) */
    STRING_TABLE_SIZE = 0x1a2c,             /* string_table_create's: the bytes of the names */
    TERRAIN_TYPE_SIZE = 16,
    TERRAIN_TYPE_BEST_YIELD = 0x06,         /* byte: the most a colonist makes there of the goods 1 to 8,
                                               weighted by the goods' MARKET_INITIAL_PRICE_HIGH */
    NATION_ABBREVIATIONS = 0x97f0,          /* words: @NATIONABBREV */
    UNIT_CLASSES = 0x9602,                  /* 8 records of 4 bytes: @CLASS's name, a number */
    ORDER_NAMES = 0x9804,                   /* 13 words: @ORDERS */
    ORDER_LETTERS = 0x54de,                 /* 13 bytes: their keys */
    VALUE_NAMES = 0x9340,                   /* 4 words: @VALUES */
    ATTITUDE_NAMES = 0x9348,                /* 5 words: @ATTITUDE */
    ATTITUDINAL_NAMES = 0x9352,             /* 5 words: @ATTITUDINAL */
    GAME_COLORS = 0x830,                    /* 10 bytes: @COLORS (TEXT_COLOR_DEFAULT ...; +6 unused) */
    INFO_LABELS = 0x96f4,                   /* 4 words: LABELS.TXT @INFO */
    ROUTE_LABELS = 0x93de,                  /* 9 words: @ROUTE */
    COLONY_MISC_LABELS = 0x9398,            /* 3 words: @CMISC */
    COLONY_TITLE_LABELS = 0x939e,           /* 10 words: @CTITLE */
    NAMES_SEASONS_SECTION = 0x21ac,         /* "SEASONS" */
    NAMES_UNFORESTED_SECTION = 0x21b4,      /* "UNFORESTED" */
    NAMES_FORESTED_SECTION = 0x21bf,        /* "FORESTED" */
    NAMES_OTHER_SECTION = 0x21c8,           /* "OTHER" */
    NAMES_OTHER_NAMES_SECTION = 0x21ce,     /* "OTHER_NAMES" */
    NAMES_RESOURCE_SECTION = 0x21da,        /* "RESOURCE" */
    NAMES_COUNTRY_SECTION = 0x21e3,         /* "COUNTRY" */
    NAMES_NATIONALITY_SECTION = 0x21eb,     /* "NATIONALITY" */
    NAMES_NATION_ABBREVIATION_SECTION = 0x21f7, /* "NATIONABBREV" */
    NAMES_HOME_PORT_SECTION = 0x2204,       /* "HOMEPORT" */
    NAMES_COLONY_NAME_SECTION = 0x220d,     /* "COLONYNAME" */
    NAMES_LEADER_NAME_SECTION = 0x2218,     /* "LEADERNAME" */
    NAMES_MISSION_SECTION = 0x2223,         /* "MISSION" */
    NAMES_DIFFICULTY_SECTION = 0x222b,      /* "DIFFICULTY" */
    NAMES_CLASS_SECTION = 0x2236,           /* "CLASS" */
    NAMES_BUILDING_SECTION = 0x223c,        /* "BUILDING" */
    NAMES_SCENARIO_SECTION = 0x2245,        /* "SCENARIO" */
    NAMES_JOB_SECTION = 0x224e,             /* "JOB" */
    NAMES_CARGO_SECTION = 0x2252,           /* "CARGO" */
    NAMES_UNIT_SECTION = 0x2258,            /* "UNIT" */
    NAMES_ORDERS_SECTION = 0x225d,          /* "ORDERS" */
    NAMES_ACTIONS_SECTION = 0x2264,         /* "ACTIONS" */
    NAMES_VALUES_SECTION = 0x226c,          /* "VALUES" */
    NAMES_ATTITUDE_SECTION = 0x2273,        /* "ATTITUDE" */
    NAMES_ATTITUDINAL_SECTION = 0x227c,     /* "ATTITUDINAL" */
    NAMES_LEVELS_SECTION = 0x2288,          /* "LEVELS" */
    NAMES_TRIBES_SECTION = 0x228f,          /* "TRIBES" */
    NAMES_FOUNDING_SECTION = 0x2296,        /* "FOUNDING" */
    NAMES_FATHERS_SECTION = 0x229f,         /* "FATHERS" */
    NAMES_COLORS_SECTION = 0x22a7,          /* "COLORS" */
    LABELS_INFO_SECTION = 0x22ae,           /* "INFO" */
    LABELS_MISC_SECTION = 0x22b3,           /* "MISC" */
    LABELS_ROUTE_SECTION = 0x22b8,          /* "ROUTE" */
    LABELS_COLONY_MISC_SECTION = 0x22be,    /* "CMISC" */
    LABELS_COLONY_TITLE_SECTION = 0x22c4,   /* "CTITLE" */
    LABELS_COLONY_MESSAGE_SECTION = 0x22cb, /* "CMESSAGE" */
    LABELS_EUROPE_SECTION = 0x22d4,         /* "EUROLABEL" */
    PEDIA_MISCELLANEOUS_SECTION = 0x22de,   /* "MISCELLANEOUS" */
};

/* ---- starting the program and a game (overlay 26, start.c) ---- */
enum {
    UNIT_SLIDE_SAVE_SURFACE = 0x8330,       /* a surface record (32 x 32): what is under a sliding unit */
    MAP_GENERATED = 0x18c,                  /* word: the map is generated (its size not read from a .MP file) */
    MAP_TILE_COUNT = 0x85a4,                /* long: the map's width x height */
    MAP_ERROR = 0x158,                      /* word: map_load's failing step (new_game_create copies it to
                                               STARTUP_ERROR) */
    NEW_WORLD_MAP_WIDTH = 0x3a,             /* a generated map's size */
    NEW_WORLD_MAP_HEIGHT = 0x48,
    AMERICA_MAP_NAME = 0x2166,              /* chars: "AMER2.MP", or the .MP file the player chose */
    MAP_FILE_CHOSEN = 0x2174,               /* word: another map file than AMER2.MP was chosen */
    GAME_LOADED = 0x829,                    /* byte: the game was loaded, not created (game_loop clears it) */
    EXTRA_RANDOM_SEED = 0x83a8,             /* word: a third seed program_run takes from the clock */
    MESSAGE_STYLE_COLORS = 0x1f40,          /* words 0x1f40-0x1f52: the message boxes' colours (MESSAGE_TEXT_COLORS
                                               at 0x1f4a among them) */
    MESSAGE_GAME_STYLE = 0x1f64,            /* word: 1 with the game's style, 0 with the opening's */
    MESSAGE_BOX_BACKGROUND = 0x1f6c,        /* word: the surface record tiled behind a message (the
                                               message boxes' MESSAGE_BACKGROUND) */
    GAME_MESSAGE_BACKGROUND = 0x93f0,       /* surface records of 32 x 24: "woodtile", */
    PARCHMENT_BACKGROUND = 0x93f8,          /*   "parch", */
    OPENING_MESSAGE_BACKGROUND = 0x9400,    /*   "opentile" (its pixels in UNIT_SLIDE_SAVE_SURFACE's) */
    BACKGROUND_PATTERN_2 = 0x82e,           /* word: a surface record (PARCHMENT_BACKGROUND) */
    TEXT_INPUT = 0x9820,                    /* chars: what message_show_text_input's player typed */
    MULTIPLAYER_FLAG = 0x80,                /* in MULTIPLAYER_FLAGS */
    PLAYER_CONTROL_COMPUTER = 1,            /* PLAYER_CONTROL: (0 the human player) */
    PLAYER_CONTROL_WITHDRAWN = 2,           /*   not in the game */
    PLAYER_UNKNOWN_30 = 0x30,               /* byte: cleared for a new game */
    NATION_CHOICE_MULTIPLAYER = 4,          /* player_nation_choose's choice after the four nations */
    /* the opening's choices (BEGINMENU) */
    BEGIN_NEW_WORLD = 1, BEGIN_CUSTOM_WORLD = 3, BEGIN_AMERICA = 2, BEGIN_LOAD = 4, BEGIN_HALL_OF_FAME = 5,
    CONTINUE_SLOT = 10,                     /* COLONY10.SAV */
    DEMONSTRATION_SLOT = 5,                 /* COLONY05.SAV: loaded when the game runs by itself (a game
                                               before 1700) */
    /* strings, file names and GAME.TXT sections */
    TERRAIN_SHEET_NAME = 0x20da,            /* "terrain" */
    WOOD_PANEL_PICTURE_3 = 0x2189,          /* "WOODPANL" (new_game_choose_settings') */
    WOOD_PANEL_PICTURE_2 = 0x236b,          /* "WOODPANL" */
    LEADER_NAME_SECTION = 0x2192,           /* "LEADERNAME" */
    NATION_INTRODUCTION_SECTION = 0x219d,   /* "NATION0A": the nation's digit and the letter (A, B) added */
    MULTIPLAYER_SECTION = 0x21a6,           /* "MULTI" */
    KING_BACKGROUND_PICTURE = 0x22f2,       /* "KINGLSS" (and the first argument) */
    KING_COUNTRY_SHEETS = 0x22fa,           /* "ENGLND", "FRANCE" (0x2301), "SPAIN" (0x2308), "DUTCH" (0x230e) */
    KING_SHEET = 0x2314,                    /* "KING1" */
    KING_LOSE_SHEET = 0x231a,               /* "KINGLOSE" */
    KING_WIN_SHEET = 0x2323,                /* "KINGWIN" */
    KING_FONT_NAME = 0x232b,                /* "FONTKING" */
    VICEROY_SECTION = 0x2334,               /* "VICEROY" (the Dutch: "VICEROY2") */
    OPENING_PICTURE = 0x233c,               /* "OPENMENU" */
    OPENING_PICTURE_2 = 0x2374,             /* "OPENMENU" */
    BEGIN_MENU_SECTION = 0x2345,            /* "BEGINMENU" */
    AMERICA_SECTION = 0x234f,               /* "AMERICA": the America map or another file */
    MAP_FILE_PATTERN = 0x2357,              /* "*.MP" */
    MAP_TO_LOAD_SECTION = 0x235c,           /* "MAPTOLOAD" */
    GAME_TEXT_FILE_2 = 0x2366,              /* "GAME" */
    PALETTE_FILE_NAME = 0x237d,             /* "viceroy.pal" */
    LARGE_FONT_NAME = 0x2389,               /* "fontintr" */
    TINY_FONT_NAME = 0x2392,                /* "fonttiny" */
    MOUSE_ARROW_SHEET_NAME = 0x239b,        /* "cursor" */
    WOOD_TILE_SHEET_NAME = 0x23a2,          /* "woodtile" */
    PARCHMENT_SHEET_NAME = 0x23ab,          /* "parch" */
    OPENING_TILE_SHEET_NAME = 0x23b1,       /* "opentile" */
    SOUND_DRIVER_FILE_NAME = 0x23ba,        /* "#SOUND.COL" */
    /* STARTUP_ERROR's values */
    STARTUP_NO_PALETTE = 0x13, STARTUP_NO_SURFACE = 0x14, STARTUP_NO_LARGE_FONT = 0x15,
    STARTUP_NO_TINY_FONT = 0x16, STARTUP_NO_MOUSE_ARROW = 0x17, STARTUP_NO_SPRITE_ARENA = 0x18,
    STARTUP_NO_SPRITES = 0x19, STARTUP_NO_WOOD_TILE = 0x1a, STARTUP_NO_PARCHMENT = 0x1b,
    STARTUP_NO_WOOD_TILE_SHEET = 0x1c, STARTUP_NO_PARCHMENT_SHEET = 0x1d, STARTUP_NO_OPENING_TILE_SHEET = 0x1e,
    STARTUP_NO_TILE_MEMORY = 0x321, STARTUP_NO_TILE_SHEET = 0x322,
};

/* ---- overlay 25 ---- */
/* The start of the program (program_start.c: the command line, CONFIG.COL), the new game's
 * choices (new_game_choices.c: CUSTOMIZE NEW WORLD, the difficulty level, the European power) and
 * the map file and layers (map_layers.c). */
enum {
    /* word: the row the keyboard moves among on the choice screens (world_options_choose: the
       option drawn in yellow); reset to 0 by each *_choose */
    CHOICE_CURSOR = 0xa60a,
    /* the pictures, and the GAME.TXT sections shown instead when they are missing */
    WORLD_OPTIONS_PICTURE = 0x2022,         /* "CUSTOMIZ" */
    DIFFICULTY_PICTURE = 0x202d,            /* "DIFFICUL" */
    DIFFICULTY_SECTION = 0x2036,            /* "DIFFICULTY" */
    PLAYER_NATION_PICTURE = 0x2043,         /* "NATIONS" */
    PLAYER_NATION_SECTION = 0x204b,         /* "PICKNATION" (both in GAME_TEXT_FILE) */
    WORLD_OPTION_COLON = 0x2020,            /* ":" after a world option's name (and after the */
    DIFFICULTY_COLON = 0x202b,              /* difficulty's and the nation's) */
    PLAYER_NATION_COLON = 0x2041,
    /* words: LABELS.TXT */
    LABEL_CUSTOMIZE_NEW_WORLD = 0x2efa,     /* "CUSTOMIZE NEW WORLD" */
    LABEL_CLICK_WHEN_FINISHED = 0x2efc,     /* "Click Here When Finished" */
    LABEL_CHOOSE = 0x2efe,                  /* "Choose" */
    LABEL_DIFFICULTY_LEVEL = 0x2f00,        /* "Difficulty Level" */
    DIFFICULTY_DESCRIPTIONS = 0x2f04,       /* a word per level: "Easiest" ... "Toughest" */
    LABEL_SELECT = 0x2f0e,                  /* "Select" */
    LABEL_EUROPEAN_POWER = 0x2f10,          /* "European Power" */
    NATION_ADVANTAGES = 0x2f14,             /* a word per nation: "Immigration", "Cooperation",
                                               "Conquest", "Trade" */

    /* CONFIG.COL: 7 words read in turn (config_load): sound_initialize's DX (the first) and stack
       arguments; the second is the sound card (sound_card_driver_letter: SOUND_DRIVER_LETTER) */
    SOUND_CONFIG = 0x260a,
    SOUND_CONFIG_CARD = 0x260c,
    SOUND_CONFIG_WORDS = 7,
    CONFIG_FILE_NAME = 0x2059,              /* "CONFIG.COL" */
    CONFIG_READ_MODE = 0x2056,              /* "rb" */
    /* program_main: COLONIZE=MULTI in the environment sets MULTI_ENVIRONMENT */
    ENVIRONMENT_NAME = 0x2064,              /* "COLONIZE" */
    ENVIRONMENT_MULTI = 0x206d,             /* "MULTI" */
    OPTION_PREFIXES = 0x2073,               /* "-/": what starts an argument of options */
    PROGRAM_MAP_NAME = 0x2076,              /* "viceroy": MAP_FILE_NAME before program_run */
    EXIT_VALUE_FORMAT = 0x207e,             /* "Exit value: %d\n" */
    /* word: set by program_main: xms_initialize does not look for XMS (XMS_AVAILABLE stays 0) */
    XMS_DISABLED = 0x26e6,
    UNKNOWN_081C = 0x081c,                  /* word: cleared by program_main (nothing else uses it) */
    /* the command line's options (command_line_option: a letter, upper or lower case) */
    OPTION_L = 0x2606,                      /* word: -L, passed on as "l" to OPENING.EXE and CLOSING.EXE */
    OPTION_MAP_GIVEN = 0x081e,              /* word: -M or -M:name (the name in MAP_FILE_NAME, which
                                               program_main then replaces with "viceroy") */
    OPTION_O = 0x082a,                      /* byte: -O (program_run and new_game_create test it) */
    /* word: -W (also set in overlay 03): program_run reloads save 10 and game_loop shows the
       score (less certain: the game resumed after CLOSING.EXE) */
    OPTION_W = 0x0104,

    /* The map file: MAP_FILE_NAME with the extension "mp": the width and height (words), a version
       word, then the terrain, flags and occupation layers (MAP_TILE_COUNT bytes each). */
    MAP_FILE_EXTENSION = 0x0154,            /* "mp" */
    MAP_LOAD_MODE = 0x208e,                 /* "rb" (map_load) */
    MAP_SAVE_MODE = 0x2091,                 /* "wb" (map_save) */
    MAP_SIZE_READ_MODE = 0x2094,            /* "rb" (map_load_size_and_allocate) */
    MAP_FILE_VERSION = 4,
    /* MAP_ERROR's values (overlay 26's names: MAP_ERROR, MAP_TILE_COUNT, MAP_GENERATED) */
    MAP_ERROR_NOT_OPENED = 1,
    MAP_ERROR_HEADER = 2,                   /* the size or the version not read (written) */
    MAP_ERROR_VERSION = 3,
    MAP_ERROR_TERRAIN = 4,                  /* a layer not read (written) */
    MAP_ERROR_FLAGS = 5,
    MAP_ERROR_OCCUPATION = 6,
    MAP_ERROR_NO_MEMORY = 0x13,
    MAP_ERROR_TOO_LARGE = 9999,             /* map_update_large_flag */
    /* word: the map file's version (map_load accepts another than 4 only while it is negative) */
    MAP_VERSION = 0x0152,
    MAP_LARGE_TILES = 12000,                /* more tiles in MAP_TILE_COUNT: MAP_LARGE */
    /* map_allocate_layers: each layer's bytes when MAP_LARGE is set, and when its AX argument is */
    MAP_LARGE_LAYER_BYTES = 0x2eb4,
    MAP_SMALL_LAYER_BYTES = 0x2ee0,
    MAP_DEFAULT_WIDTH = 0x78,               /* map_load_size_and_allocate without a map file */
    MAP_DEFAULT_HEIGHT = 0x4b,
    /* surface records over the layers (map_layers_init_surfaces): TERRAIN_LAYER_SURFACE (0x85a8),
       these two, MAPGEN_SCRATCH_SURFACE (0x85c0, the visibility layer) */
    MAP_EMPTY_TERRAIN = 0x19,               /* map_create_empty fills the terrain layer with it */
};

/* ---- colony and nation turns (overlay 03, colony_turn.c) ---- */
enum {
    LABEL_CONTINUE_TURN = 0x2dfe,           /* word: LABELS.TXT "Continue turn." */
    LABEL_ZOOM_TO_COLONY = 0x2e00,          /* "Zoom to colony." */
    NO_MORE_WAREHOUSE_SECTION = 0xd52,      /* "NOMOREWAREHOUSE" */
    NO_MORE_WAGONS_SECTION = 0xd62,         /* "NOMOREWAGONS" */
    BUILT_SECTION = 0xd6f,                  /* "BUILT" */
    DEPLETION_SECTION = 0xd75,              /* "DEPLETION" */
    FORT_FIRE_SECTION = 0xd7f,              /* "FORTFIRE" */
    COLONY_CREATE_TOO_MANY_SECTION = 0xed1, /* "TOOMANYCOLONIES" (colony_create's) */
    DEAD_CONVERTS_SECTION = 0xee2,          /* "DEADCONVERTS" */
    MAXIMUM_COLONY_COUNT = 48,
    COLONY_UNKNOWN_1D = 0x1d,               /* byte: 0 in a new colony */
    COLONY_MINING = 0x97,                   /* byte: the mining of its deposits, counted up to 50: then
                                               they are depleted (selected_colony_deplete_mines) */
    /* the unit type of the guns of a colony's fort (colony_gun_unit_create): its record is filled
       in for each shot (the fort's name, its strength as the guns) */
    COLONY_GUN = 23,
    EUROPEAN_NATION_AI_ARTILLERY_BUILT = 0x48,  /* byte: a computer player's colonies built artillery
                                                   (the first of EUROPEAN_NATION_AI_COUNTDOWNS) */
    REFIT_SECTION = 0xeef,                  /* "REFIT": a damaged ship repaired */
    REFIT_SOUND = 0x54,                     /* sound_command's */
    KING_FRIGATE_SECTION = 0xef5,           /* "KINGFRIGATE" */
    KING_FRIGATE_TAX_SECTION = 0xf01,       /* "KINGTAX" (nation_process_turn's) */
    KING_FRIGATE_MUSIC = 0x3e,              /* music_play_track's */
    UNIT_STATUS_KING_FRIGATE = 0x40,        /* UNIT_STATUS: the frigate the King gave (less certain) */
    /* colony_process_turn */
    COLONY_FLAG_REBELS_UNANIMOUS = 0x02,    /* COLONY_FLAGS: REBELUNANIMOUS told (TORYMINORITY clears it) */
    COLONY_FLAG_REBEL_MAJORITY = 0x04,      /* REBELMAJORITY told (TORYMAJORITY clears it) */
    COLONY_FLAG_INEFFICIENT = 0x08,         /* INEFFICIENT told (EFFICIENT clears it) */
    /* COLONY_REPORT_OPTIONS' bits (set: the report is off) */
    COLONY_REPORT_NO_CARGO_READY = 0x04,
    COLONY_REPORT_NO_INEFFICIENCY = 0x08,
    COLONY_REPORT_NO_TOOLS_NEEDED = 0x10,
    COLONY_REPORT_NO_RAW_MATERIALS = 0x20,
    COLONY_REPORT_NO_FOOD_LOW = 0x40,
    COLONY_REPORT_NO_TRAINING = 0x80,
    COLONY_REPORT_NO_SONS = 0x100,
    COLONY_REPORT_NO_REBELS = 0x200,
    LABEL_SELLS = 0x2e18,                   /* word: LABELS.TXT "sells" */
    LABEL_FOR = 0x2e1a,                     /* "for" */
    FULL_STOP_TEXT = 0xd88,                 /* "." */
    CMESSAGE_TAX = 0x11,                    /* status_append_message_label's: before the tax */
    CMESSAGE_NET = 0x12,                    /* before what the nation gets */
    TRAINING_SOUND = 0x8025,                /* selected_colony_show_message's sound for the training */
    TUTORIAL_CARGO_READY = 0x02,            /* HEADER_TUTORIAL_SHOWN_2: TUTORIAL6 */
    /* bytes and words of a computer player's nation record (less certain) */
    EUROPEAN_NATION_AI_SURPLUS_MUSKETS = 0x49,  /* byte: its colonies' muskets above the capacity, in 50s */
    EUROPEAN_NATION_AI_SURPLUS_HORSES = 0x4a,   /* word: its colonies' horses above the capacity */
    REBEL_MAJORITY_SECTION = 0xd8a,         /* "REBELMAJORITY" */
    REBEL_UNANIMOUS_SECTION = 0xd98,        /* "REBELUNANIMOUS" */
    TORY_MINORITY_SECTION = 0xda7,          /* "TORYMINORITY" */
    TORY_MAJORITY_SECTION = 0xdb4,          /* "TORYMAJORITY" */
    SONS_UP_SECTION = 0xdc1,                /* "SONSUP" */
    SONS_DOWN_SECTION = 0xdc8,              /* "SONSDOWN" */
    INEFFICIENT_SECTION = 0xdd1,            /* "INEFFICIENT" */
    EFFICIENT_SECTION = 0xddd,              /* "EFFICIENT" */
    TRAIN_FAIL_SECTION = 0xde7,             /* "TRAINFAIL" */
    TRAIN_CRIMINAL_SECTION = 0xdf1,         /* "TRAINCRIMINAL" */
    TRAIN_INDENTURED_SECTION = 0xdff,       /* "TRAININDENTURED" */
    TRAIN_PROFESSION_SECTION = 0xe0f,       /* "TRAINPROFESSION" */
    TRAIN_NATIVE_SECTION = 0xe1f,           /* "TRAINPROFESSION" (learnt beside the natives) */
    NEW_COLONIST_SECTION = 0xe2f,           /* "NEWCOLONIST" */
    FOOD_1_SECTION = 0xe3b,                 /* "FOOD1" */
    FOOD_2_SECTION = 0xe41,                 /* "FOOD2" */
    VANISH_SECTION = 0xe47,                 /* "VANISH" */
    STARVE_1_SECTION = 0xe4e,               /* "STARVE1" */
    STARVE_2_SECTION = 0xe56,               /* "STARVE2" */
    FOOD_LOW_SECTION = 0xe5e,               /* "FOODLOW" */
    LUMBER_SECTION = 0xe66,                 /* "LUMBER" */
    COTTON_SECTION = 0xe6d,                 /* "COTTON" */
    TOBACCO_SECTION = 0xe74,                /* "TOBACCO" */
    CANE_SUGAR_SECTION = 0xe7c,             /* "CANESUGAR" */
    FURS_SECTION = 0xe86,                   /* "FURS" */
    ORE_SECTION = 0xe8b,                    /* "ORE" */
    TOOLS_SECTION = 0xe8f,                  /* "TOOLS" */
    ALREADY_HAVE_SECTION = 0xe95,           /* "ALREADYHAVE" */
    NEED_TOOLS_SECTION = 0xea1,             /* "NEEDTOOLS" */
    NEED_TOOLS_NONE_SUFFIX = 0xeab,         /* "0": NEEDTOOLS0 when there are none */
    SPOIL_1_SECTION = 0xead,                /* "SPOIL1" (the digit + 2 with a warehouse expansion) */
    SPOIL_2_SECTION = 0xeb4,                /* "SPOIL2" */
    CARGO_READY_SECTION = 0xebb,            /* "CARGOREADY0" (the digit at the capacity: 1, 2) */
    CARGO_READY_TUTORIAL_SECTION = 0xec7,   /* "TUTORIAL6" */
    /* game_check_end_conditions */
    HEADER_FLAG_KING_SURRENDERS = 0x20,     /* HEADER_FLAGS: the war of independence counts as won
                                               (less certain) */
    HEADER_FLAG_TORY_CAPTURE = 0x40,        /* HEADER_FLAGS: the Tories took a colony (combat.h's
                                               COMBAT_HEADER_TORY_CAPTURE): 8 regulars left still lose */
    INDEPENDENCE_WON_PENDING = 0x104,       /* word: set when the war is won (its caller then goes on) */
    EUROPEAN_NATION_REBELS_TOLD = 0x1a,     /* byte: the rebels' percentage OTHERMIGHT, OTHERLESS last told */
    LOSE_NO_COLONIES_SECTION = 0xf09,       /* "LOSENOCOLONIES" */
    WINNING_SECTION = 0xf18,                /* "WINNING" */
    KING_LOSE_SECTION = 0xf20,              /* "KINGLOSE" */
    LOSING_SECTION = 0xf29,                 /* "LOSING0" (the digit: why) */
    KING_WIN_SECTION = 0xf31,               /* "KINGWIN" */
    WARN_SECTION = 0xf39,                   /* "WARN0" (the digit: why) */
    OTHER_COUNTRY_NAMES_SECTION = 0xf3f,    /* "INDEPENDENT": a line per nation */
    OTHER_COUNTRY_NAMES_FILE = 0xf4b,       /* "NAMES": NAMES.TXT */
    OTHER_GRANTED_SECTION = 0xf51,          /* "OTHERGRANTED" */
    OTHER_MIGHT_SECTION = 0xf5e,            /* "OTHERMIGHT" */
    OTHER_LESS_SECTION = 0xf69,             /* "OTHERLESS" */
    SOON_RETIRING_SECTION = 0xf73,          /* "SOONRETIRING" (0 or 1 appended) */
    RETIRING_SECTION = 0xf80,               /* "RETIRING" */
    RETIRING_2_SECTION = 0xf89,             /* "RETIRING2" */
    SCORED_SECTION = 0xf93,                 /* "SCORED" */
};

/* The resident code's hardware and support routines (timer.c, vga.c, mouse.c, madspack_fab.c):
 * the data segment, the timer interrupt's state, the palette's colour cycles. */
enum {
    DATA_SEGMENT = 0x1c6a,          /* DGROUP: where DS points */
    TIMER_SAVED_SS = 0x037d,        /* words: the interrupted stack (the handler runs on DS:0484) */
    TIMER_SAVED_SP = 0x037b,
    TIMER_CALLBACK_SAVED_SS = 0x0381,   /* words: the same kept while the callback runs (on DS:0384) */
    TIMER_CALLBACK_SAVED_SP = 0x037f,
    TIMER_BIOS_COUNTDOWN = 0x0377,  /* byte: counts down from 3: the BIOS's handler is called at 0 */
    TIMER_UNUSED_COUNTDOWN = 0x0378,    /* byte: set to 1 by timer_install, not used */
    TIMER_CLOCK = 0x92e8,           /* long: the game's clock, every 10th interrupt (about 61 a
                                       second); CLOCK_SOURCE points at it once installed */
    TIMER_CHAIN_PENDING = 0x92ec,   /* word: the BIOS's handler is due at the next interrupt (the
                                       callback ran instead) */
    TIMER_CALLBACK_MISSED = 0x92ee, /* word: the times the callback was still running */
    TIMER_CALLBACK_SET = 0x92f0,    /* word: nonzero when TIMER_CALLBACK is set */
    TIMER_CALLBACK_RUNNING = 0x92f2,    /* word */
    CLOCK_SOURCE = 0x267a,          /* far pointer: the long clock_ticks reads (TIMER_CLOCK, or the
                                       BIOS's 0040:006c) */
    PALETTE_CYCLE_RECORDS = 0x92a0, /* 4 bytes per cycle (PALETTE_CYCLES' count): */
    PALETTE_CYCLE_POSITION = 1,     /*   byte 0 the colours, 1 the position reached, 2 the first */
    PALETTE_CYCLE_FIRST = 2,        /*   colour, 3 the clock ticks between steps */
    PALETTE_CYCLE_DELAY = 3,
    PALETTE_CYCLE_TIMES = 0x92c4,   /* longs[8]: the clock at each cycle's last step */
    PALETTE_CYCLE_COLORS = 0x92c2,  /* word: the cycles' colours (written from the first cycle's) */
    PALETTE_CYCLE_DIVIDER = 0x92c0, /* word: palette_cycle_step works at every this many calls (3
                                       with more than 16 colours) */
    PALETTE_CYCLE_CALLS = 0x0374,   /* word: the calls since */
    PALETTE_CYCLE_SAVED = 0x2d06,   /* 3 bytes: the colour moved round */
    MADSPACK_METHODS_READY = 0x26c9,    /* byte: madspack_init_methods ran */
};

/* ---- the last of the resident code and overlays 04, 07, 25: the status line, the icon rows,
 * the units' icons, distances, the first events, the game loop, the map revealed, the colonies'
 * defence, the map view's cursor and its status lines ---- */
enum {
    STATUS_BACKGROUND_COLOUR = 0x22,        /* the status line's usual background (STATUS_BACKGROUND
                                               tiled instead when there is one) */
    /* the game loop (game_loop.c) */
    DEMONSTRATION_MODE = 0x828,             /* byte: the computer plays every nation (QUIT_REQUESTED's
                                               byte: a key or a click ends the demonstration) */
    FIXED_VIEWING_NATION = 0x53a4,          /* word: the nation always shown (debugging), or -1 */
    HEADER_AUTOSAVE = 0x04,                 /* HEADER_FLAGS_HIGH: save the game each turn */
    GAME_WON_SECTION = 0x130,               /* "SCORED": after the war of independence is won */
    MULTINEXT_SECTION = 0x137,              /* "MULTINEXT": the next human player's turn */
    SEASONS_BEGIN_SECTION = 0x141,          /* "TIMECHANGE": in 1600 (two turns a year from now on) */
    CHAIN_FAILED_TEXT = 0xf4,               /* "Chain failed.\n" */
    OPENING_PROGRAM_TEXT = 0x106,           /* "opening " */
    OPENING_OPTIONS_TEXT = 0x10f,           /* "-o" */
    OPENING_OPTION_L_TEXT = 0x112,          /* "l" */
    OPENING_OPTION_D_TEXT = 0x114,          /* "d" (a demonstration) */
    OPENING_OPTION_P_TEXT = 0x116,          /* " -p:" (then GAME_FOLDER) */
    CLOSING_PROGRAM_TEXT = 0x11b,           /* "closing " */
    CLOSING_OPTIONS_TEXT = 0x124,           /* "-gok" */
    CLOSING_OPTION_L_TEXT = 0x129,          /* "l" */
    CLOSING_OPTION_P_TEXT = 0x12b,          /* " -p:" */
    /* the voyage's pictures (screen_effects.c) */
    VOYAGE_PICTURE_PREFIX = 0x72,           /* "LEVN00" (then "0" below 10, and the number) */
    VOYAGE_PICTURE_ZERO = 0x79,             /* "0" */
    MY_LEADER_SECTION = 0x7b,               /* "MYLEADER": a line per nation */
    VOYAGE_TEXT_PREFIX = 0x84,              /* "BUILD" (then the number: BUILD1 ... BUILD10) */
    /* (moved here from message_boxes.c) */
    MESSAGE_TEXT_COLORS = 0x1f4a,           /* 5 words: the text style's colours */
    MESSAGE_SHOW_LATER = 0x1f6a,            /* word: boxes flagged MESSAGE_LATER are not shown at once */
    /* the map revealed (reveal.c) */
    PACIFIC_SEEN = 0x1e8,                   /* word: a human player's unit has been next to the Pacific */
    FIRST_EVENT_PACIFIC = 6,                /* first_event_show: the Pacific Ocean */
    /* the map view's cursor and the status line about units (map_cursor.c) */
    TURN_INDICATOR_X = 0x13b,               /* the turn indicator's box: 5 x 3 pixels */
    TURN_INDICATOR_Y = 0xc5,
    LABEL_SAILING_TO = 5,                   /* LABEL_WORDS: status_show_unit_sailing's (less certain) */
    LABEL_INBOUND_FROM = 6,                 /* status_show_unit_inbound's (less certain) */
    LABEL_ARRIVING_IN = 7,                  /* status_show_unit_arriving's (less certain) */
    /* numbers with leading zeros (game_files.c) */
    ZERO_TEXT = 0x368,                      /* "0" */
};

#endif
