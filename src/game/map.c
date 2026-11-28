/* The map (segments 037f and 03e4): width x height tiles in four layers of a byte per tile,
 * each layer in its own block of memory, reached by a far pointer in the data segment. */
#include "game.h"
#include "lift.h"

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
    VIEW_MODE = 0x5390,              /* word: 1 in view mode, where the cursor moves freely
                                        (otherwise it is on the selected unit) */
    CURSOR_X = 0x8540,               /* words: the cursor's tile */
    CURSOR_Y = 0x853e,
    CURSOR_SHOWN = 0x929c,           /* word: the cursor blinks (map_cursor_blink) */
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
    VIEW_UNKNOWN_15A = 0x15a,        /* word: when 0, the drawn area is the whole map */
    VIEW_SPRITE_SCALE = 0x186,       /* word: 100 >> zoom, the sprites' size in percent
                                        (sprite_draw_scaled below 100) */
    VIEW_UNKNOWN_188 = 0x188,        /* word: (5 << zoom) + 5 */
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
};

/* Flags layer. */
enum {
    TILE_HAS_UNITS = 0x01,
    TILE_HAS_SETTLEMENT = 0x02,      /* a colony or a native village */
    TILE_UNKNOWN_08 = 0x08,
    TILE_WORKED = 0x10,              /* a colonist works it (selected_colony_tile_worked) */
    TILE_UNKNOWN_40 = 0x40,
};

/* Occupation layer: the low 4 bits are the land region (water: 0), the high 4 bits the nation
 * whose units or settlement are on the tile (15: none; 0-3 the European nations). */
enum {
    NO_NATION = 15,
};

static int16_t map_width(void) { return (int16_t)data_word(MAP_WIDTH); }
static int16_t map_height(void) { return (int16_t)data_word(MAP_HEIGHT); }

static FarPointer tile_pointer(uint16_t layer, int16_t x, int16_t y)
{
    FarPointer base = data_far_pointer(layer);
    return far_pointer(base.segment, (uint16_t)(base.offset + y * map_width() + x));
}

static uint8_t tile_byte(uint16_t layer, int16_t x, int16_t y) { return far_byte(tile_pointer(layer, x, y), 0); }

int is_inner_tile(int16_t x, int16_t y)
{
    return x >= 1 && y >= 1 && x < map_width() - 1 && y < map_height() - 1;
}

int is_water(int16_t x, int16_t y)
{
    uint8_t type = tile_byte(MAP_TERRAIN_LAYER, x, y) & TERRAIN_TYPE_MASK;
    return type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE;
}

/* The nation on the tile, or -1. */
int16_t occupant_nation(int16_t x, int16_t y)
{
    int nation = tile_byte(MAP_OCCUPATION_LAYER, x, y) >> 4;
    return (int16_t)(nation == NO_NATION ? -1 : nation);
}

static void return_tile_pointer(uint16_t layer)
{
    FarPointer pointer = tile_pointer(layer, (int16_t)arg_far(0), (int16_t)arg_far(1));
    AX = pointer.offset;
    DX = pointer.segment;
    lift_result_long = 1;
}

LIFTED_FAR(map_is_inner_tile) /* int (int x, int y): on the map, and not on its edge */
{
    AX = (uint16_t)is_inner_tile((int16_t)arg_far(0), (int16_t)arg_far(1));
}

LIFTED_FAR(map_tile_in_view) /* int (int x, int y): shown on the screen */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    AX = (int16_t)data_word(VIEW_LEFT) <= x && x <= (int16_t)data_word(VIEW_RIGHT) &&
         (int16_t)data_word(VIEW_TOP) <= y && y <= (int16_t)data_word(VIEW_BOTTOM);
}

LIFTED_FAR(map_terrain_pointer) { return_tile_pointer(MAP_TERRAIN_LAYER); }
LIFTED_FAR(map_flags_pointer) { return_tile_pointer(MAP_FLAGS_LAYER); }
LIFTED_FAR(map_occupation_pointer) { return_tile_pointer(MAP_OCCUPATION_LAYER); }
LIFTED_FAR(map_visibility_pointer) { return_tile_pointer(MAP_VISIBILITY_LAYER); }

LIFTED_FAR(map_terrain) { return_byte(tile_byte(MAP_TERRAIN_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1))); }
LIFTED_FAR(map_flags) { return_byte(tile_byte(MAP_FLAGS_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1))); }
LIFTED_FAR(map_occupation) { return_byte(tile_byte(MAP_OCCUPATION_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1))); }
LIFTED_FAR(map_visibility) { return_byte(tile_byte(MAP_VISIBILITY_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1))); }

LIFTED_FAR(map_set_flags) /* void (int x, int y, int flags, int on) */
{
    FarPointer tile = tile_pointer(MAP_FLAGS_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1));
    uint8_t flags = (uint8_t)arg_far(2);
    uint8_t value = far_byte(tile, 0);
    set_far_byte(tile, 0, arg_far(3) ? (uint8_t)(value | flags) : (uint8_t)(value & ~flags));
    return_nothing();
}

LIFTED_FAR(map_region) /* char (int x, int y) */
{
    return_byte(tile_byte(MAP_OCCUPATION_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1)) & 0x0f);
}

LIFTED_FAR(map_set_region) /* void (int x, int y, int region) */
{
    FarPointer tile = tile_pointer(MAP_OCCUPATION_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1));
    set_far_byte(tile, 0, (uint8_t)((far_byte(tile, 0) & 0xf0) | (arg_far(2) & 0x0f)));
    return_nothing();
}

LIFTED_FAR(map_occupant_nation) /* char (int x, int y): the nation on the tile, or -1 */
{
    return_byte((uint8_t)occupant_nation((int16_t)arg_far(0), (int16_t)arg_far(1)));
}

int16_t land_region(int16_t x, int16_t y)
{
    return (int16_t)(is_inner_tile(x, y) && !is_water(x, y) ? tile_byte(MAP_OCCUPATION_LAYER, x, y) & 0x0f : -1);
}

LIFTED_FAR(map_land_region) /* int (int x, int y): the region of a land tile, or -1 */
{
    AX = (uint16_t)land_region((int16_t)arg_far(0), (int16_t)arg_far(1));
}

int16_t unit_nation_at(int16_t x, int16_t y)
{
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_UNITS))
        return occupant_nation(x, y);
    return -1;
}

LIFTED_FAR(map_unit_nation) /* int (int x, int y): the nation whose units are on the tile, or -1 */
{
    AX = (uint16_t)unit_nation_at((int16_t)arg_far(0), (int16_t)arg_far(1));
}

LIFTED_FAR(map_colony_nation) /* int (int x, int y): the European nation whose colony is on the tile, or -1 */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t nation = -1;
    if (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT) {
        nation = (int8_t)occupant_nation(x, y);
        if (nation >= EUROPEAN_NATION_COUNT)
            nation = -1;
    }
    AX = (uint16_t)nation;
}

LIFTED_FAR(map_is_water) /* int (int x, int y): ocean or sea lane */
{
    AX = (uint16_t)is_water((int16_t)arg_far(0), (int16_t)arg_far(1));
}

static uint16_t terrain_type(uint8_t terrain)
{
    if (terrain & TERRAIN_RAISED)
        return (terrain & TERRAIN_HIGH) ? TERRAIN_MOUNTAINS : TERRAIN_HILLS;
    return terrain & TERRAIN_TYPE_MASK;
}

LIFTED_FAR(terrain_type_of) /* int (int terrain): the terrain type of a terrain layer byte */
{
    AX = terrain_type((uint8_t)arg_far(0));
}

LIFTED_FAR(map_terrain_type) /* int (int x, int y): ocean off the map */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    AX = is_inner_tile(x, y) ? terrain_type(tile_byte(MAP_TERRAIN_LAYER, x, y)) : TERRAIN_OCEAN;
}

LIFTED_FAR(map_is_forested) /* int (int x, int y) */
{
    int type = tile_byte(MAP_TERRAIN_LAYER, (int16_t)arg_far(0), (int16_t)arg_far(1)) & TERRAIN_TYPE_MASK;
    AX = type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC;
}

/* The distance the game uses: the longer side and half the shorter. */
LIFTED_FAR(map_distance) /* int (int dx, int dy) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1);
    if (dx <= 0)
        dx = (int16_t)-dx;
    if (dy <= 0)
        dy = (int16_t)-dy;
    AX = (uint16_t)(dy < dx ? dx + (dy >> 1) : dy + (dx >> 1));
}

LIFTED_FAR(map_village_nation) /* int (int x, int y): the tribe whose village is on the tile, or -1 */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t nation = -1;
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT)) {
        nation = (int8_t)occupant_nation(x, y);
        if (nation < EUROPEAN_NATION_COUNT)
            nation = -1;
    }
    AX = (uint16_t)nation;
}

/* Whether the tile has a Lost City Rumour: the rumours are not stored but follow from the
 * position and a seed, on unoccupied land (not arctic). */
int has_rumour(int16_t x, int16_t y)
{
    uint16_t seed = data_word(RUMOUR_SEED);
    if (!seed)
        return 0;
    uint16_t type = is_inner_tile(x, y) ? terrain_type(tile_byte(MAP_TERRAIN_LAYER, x, y)) : TERRAIN_OCEAN;
    if (type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE || type == TERRAIN_ARCTIC)
        return 0;
    if ((int8_t)occupant_nation(x, y) >= 0)
        return 0;
    uint16_t pattern = (uint16_t)((y >> 2) * 0x13 + (x >> 2) * 0x11 + seed + 8) & 0x1f;
    return (int16_t)(pattern - (x & 3) * 4) == (y & 3);
}

LIFTED_FAR(map_has_rumour) /* int (int x, int y) */
{
    AX = (uint16_t)has_rumour((int16_t)arg_far(0), (int16_t)arg_far(1));
}

/* The nation whose settlement (colony or village) is on the tile, or -1. */
static int16_t settlement_nation_at(int16_t x, int16_t y)
{
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT))
        return (int8_t)occupant_nation(x, y);
    return -1;
}

LIFTED_FAR(map_settlement_nation) /* int (int x, int y) */
{
    AX = (uint16_t)settlement_nation_at((int16_t)arg_far(0), (int16_t)arg_far(1));
}

/* The nation whose settlement is on the tile, else whose units are, or -1. */
LIFTED_FAR(map_owner_nation) /* int (int x, int y) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t nation = settlement_nation_at(x, y);
    AX = (uint16_t)(nation >= 0 ? nation : unit_nation_at(x, y));
}

/* The European nation on the tile that has a peace treaty with `nation` (when the tile has the
 * flag 0x08 or 0x40, whose meaning is not known yet), or -1. */
LIFTED_FAR(map_nation_at_peace_on_tile) /* int (int x, int y, int nation) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1), nation = (int16_t)arg_far(2);
    int16_t found = -1;
    if (!is_inner_tile(x, y)) {
        AX = 0xffff;
        return;
    }
    if (tile_byte(MAP_FLAGS_LAYER, x, y) & (TILE_UNKNOWN_08 | TILE_UNKNOWN_40)) {
        int16_t other = (int8_t)occupant_nation(x, y);
        if (other >= 0 && other < EUROPEAN_NATION_COUNT && other != nation &&
            data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + other)) &
                RELATION_PEACE)
            found = other;
    }
    AX = (uint16_t)found;
}

LIFTED_FAR(map_has_flags) /* int (int x, int y, int flags) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    AX = is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & (uint8_t)arg_far(2));
}

static int terrain_between(int16_t x, int16_t y, uint8_t low, uint8_t high)
{
    if (!is_inner_tile(x, y))
        return 0;
    uint8_t terrain = tile_byte(MAP_TERRAIN_LAYER, x, y) & 0x1f;
    return terrain >= low && terrain <= high;
}

LIFTED_FAR(map_terrain_between) /* int (int x, int y, int low, int high): the terrain's low 5 bits */
{
    AX = (uint16_t)terrain_between((int16_t)arg_far(0), (int16_t)arg_far(1), (uint8_t)arg_far(2), (uint8_t)arg_far(3));
}

static int8_t direction(uint16_t table, int i) { return (int8_t)data_byte((uint16_t)(table + i)); }

LIFTED_FAR(map_count_neighbours_with_terrain_between) /* int (int x, int y, int low, int high) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1), count = 0;
    for (int i = 0; i < DIRECTION_COUNT; i++)
        count = (int16_t)(count + terrain_between((int16_t)(x + direction(DIRECTION_DX, i)),
                                                  (int16_t)(y + direction(DIRECTION_DY, i)),
                                                  (uint8_t)arg_far(2), (uint8_t)arg_far(3)));
    AX = (uint16_t)count;
}

LIFTED_FAR(map_count_neighbours_with_flags) /* int (int x, int y, int flags) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1), count = 0;
    for (int i = 0; i < DIRECTION_COUNT; i++) {
        int16_t nx = (int16_t)(x + direction(DIRECTION_DX, i)), ny = (int16_t)(y + direction(DIRECTION_DY, i));
        count = (int16_t)(count + (is_inner_tile(nx, ny) && (tile_byte(MAP_FLAGS_LAYER, nx, ny) & (uint8_t)arg_far(2))));
    }
    AX = (uint16_t)count;
}

/* Whether a tile next to (x, y) has units or a colony of the nation. */
static int nation_adjacent(int16_t x, int16_t y, int16_t nation)
{
    if (!is_inner_tile(x, y))
        return 0;
    for (int i = 0; i < DIRECTION_COUNT; i++) {
        int16_t nx = (int16_t)(x + direction(DIRECTION_DX, i)), ny = (int16_t)(y + direction(DIRECTION_DY, i));
        if (unit_nation_at(nx, ny) == nation ||
            (int16_t)call_far_function(map_colony_nation, 2, (uint16_t)nx, (uint16_t)ny) == nation)
            return 1;
    }
    return 0;
}

LIFTED_FAR(map_nation_adjacent) /* int (int x, int y, int nation) */
{
    AX = (uint16_t)nation_adjacent((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2));
}

/* The "seen by" bits (0x10 << nation) for a tile: the nation on it (when `nation` is European)
 * and each European nation next to it. */
LIFTED_FAR(map_seen_by_mask) /* int (int x, int y, int nation) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    uint16_t mask = 0;
    if ((int16_t)arg_far(2) < EUROPEAN_NATION_COUNT)
        mask = (uint16_t)(0x10u << ((uint8_t)occupant_nation(x, y) & 31));
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (nation_adjacent(x, y, nation))
            mask |= (uint16_t)(0x10 << nation);
    AX = mask;
}

/* Whether an offset is within a radius: 1 the 4 nearest tiles, 2 the 3x3 square, 3 adds the
 * tiles 2 away in a line, more the 5x5 square without its corners. (The absolute values are left
 * in the arguments.) */
LIFTED_FAR(map_offset_within_radius) /* int (int dx, int dy, int radius) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1), radius = (int16_t)arg_far(2);
    if (dx <= 0)
        dx = (int16_t)-dx;
    if (dy <= 0)
        dy = (int16_t)-dy;
    set_arg_far(0, (uint16_t)dx);
    set_arg_far(1, (uint16_t)dy);
    int within = dx + dy <= 1;
    if (radius != 1) {
        within |= dx < 2 && dy < 2;
        if (radius != 2) {
            within |= dx + dy <= 2;
            if (radius != 3)
                within |= dx < 2 || dy < 2;
        }
    }
    AX = (uint16_t)within;
}

static int16_t word_at(uint16_t offset) { return (int16_t)data_word(offset); }
static void set_word(uint16_t offset, int16_t value) { set_data_word(offset, (uint16_t)value); }

/* Works out the map view: its size in tiles (15 x 12 at zoom 0, the size doubling per zoom level,
 * or 5 x 5 for VIEW_SMALL), the tile size in pixels, its position (centred on VIEW_CENTRE_X/Y,
 * one tile inside the map's edges), margins when the map is smaller than the view, the area
 * drawn, and its right and bottom edges. */
LIFTED_FAR(map_view_layout) /* void (void) */
{
    int zoom = data_byte(VIEW_ZOOM) & 31;
    int16_t width = (int16_t)(15 << zoom), height = (int16_t)(12 << zoom);
    if (word_at(VIEW_SMALL)) {
        width = height = 5;
        set_word(VIEW_ZOOM, 0);
    }
    zoom = data_byte(VIEW_ZOOM) & 31;
    set_word(VIEW_WIDTH, width);
    set_word(VIEW_HEIGHT, height);
    set_word(VIEW_TILE_PIXELS, (int16_t)(16 >> zoom));
    set_word(VIEW_TILE_PIXELS_COPY, (int16_t)(16 >> zoom));
    int16_t map_width = word_at(MAP_WIDTH), map_height = word_at(MAP_HEIGHT);
    int16_t left = (int16_t)(word_at(VIEW_CENTRE_X) - (width >> 1));
    int16_t top = (int16_t)(word_at(VIEW_CENTRE_Y) - (height >> 1));
    if (!word_at(VIEW_SMALL)) {
        if (left < 1)
            left = 1;
        if (left > map_width - width - 1)
            left = (int16_t)(map_width - width - 1);
        if (top < 1)
            top = 1;
        if (top > map_height - height - 1)
            top = (int16_t)(map_height - height - 1);
    }
    set_word(VIEW_MARGIN_X, 0);
    set_word(VIEW_MARGIN_Y, 0);
    if (map_width - 2 < width) {
        left = 1;
        set_word(VIEW_MARGIN_X, (int16_t)((width - map_width + 2) >> 1));
        width = (int16_t)(map_width - 2);
    }
    if (map_height - 2 < height) {
        top = 1;
        set_word(VIEW_MARGIN_Y, (int16_t)((height - map_height + 2) >> 1));
        height = (int16_t)(map_height - 2);
    }
    set_word(VIEW_LEFT, left);
    set_word(VIEW_TOP, top);
    set_word(VIEW_WIDTH, width);
    set_word(VIEW_HEIGHT, height);
    set_word(VIEW_DRAW_LEFT, (int16_t)(left - 1));
    set_word(VIEW_DRAW_TOP, (int16_t)(top - 1));
    if (!word_at(VIEW_UNKNOWN_15A)) {
        set_word(VIEW_DRAW_WIDTH, map_width);
        set_word(VIEW_DRAW_HEIGHT, map_height);
    } else if (!word_at(VIEW_SMALL)) {
        set_word(VIEW_DRAW_WIDTH, (int16_t)((15 << zoom) + 2));
        set_word(VIEW_DRAW_HEIGHT, (int16_t)((12 << zoom) + 2));
    } else {
        int16_t draw_left = word_at(VIEW_DRAW_LEFT), draw_top = word_at(VIEW_DRAW_TOP);
        int16_t right = (int16_t)(map_width - 1 > draw_left + 6 ? draw_left + 6 : map_width - 1);
        int16_t bottom = (int16_t)(map_height - 1 > draw_top + 6 ? draw_top + 6 : map_height - 1);
        if (draw_left < 0)
            draw_left = 0;
        if (draw_top < 0)
            draw_top = 0;
        set_word(VIEW_DRAW_LEFT, draw_left);
        set_word(VIEW_DRAW_TOP, draw_top);
        set_word(VIEW_DRAW_WIDTH, (int16_t)(right - draw_left + 1));
        set_word(VIEW_DRAW_HEIGHT, (int16_t)(bottom - draw_top + 1));
    }
    set_word(VIEW_SPRITE_SCALE, (int16_t)(100 >> zoom));
    set_word(VIEW_UNKNOWN_188, (int16_t)((5 << zoom) + 5));
    set_word(VIEW_RIGHT, (int16_t)(width + left - 1));
    set_word(VIEW_BOTTOM, (int16_t)(height + top - 1));
    AX = data_word(VIEW_BOTTOM);
}

/* Clips a rectangle (pointers to its edges, inclusive) to the tiles in view. */
LIFTED_FAR(map_view_clip) /* void (int *left, int *top, int *right, int *bottom) */
{
    static const struct { uint16_t bound; int is_maximum; } edges[] = {
        {VIEW_LEFT, 0}, {VIEW_TOP, 0}, {VIEW_RIGHT, 1}, {VIEW_BOTTOM, 1},
    };
    for (int i = 0; i < 4; i++) {
        uint16_t edge = arg_far(i);
        int16_t value = (int16_t)data_word(edge), bound = (int16_t)data_word(edges[i].bound);
        if (edges[i].is_maximum ? value > bound : value < bound)
            value = bound;
        set_data_word(edge, (uint16_t)value);
    }
    return_nothing();
}

/* Clips a rectangle (pointers to its position and size, in tiles) to the tiles in view; the size
 * stays 0 or more. */
LIFTED_FAR(map_view_clip_area) /* void (int *x, int *y, int *width, int *height) */
{
    uint16_t px = arg_far(0), py = arg_far(1), pwidth = arg_far(2), pheight = arg_far(3);
    int16_t right = (int16_t)(word_at(px) + word_at(pwidth) - 1), bottom = (int16_t)(word_at(py) + word_at(pheight) - 1);
    if (right > word_at(VIEW_RIGHT))
        right = word_at(VIEW_RIGHT);
    if (word_at(px) < word_at(VIEW_LEFT))
        set_word(px, word_at(VIEW_LEFT));
    int16_t width = (int16_t)(right - word_at(px) + 1);
    if (bottom > word_at(VIEW_BOTTOM))
        bottom = word_at(VIEW_BOTTOM);
    if (word_at(py) < word_at(VIEW_TOP))
        set_word(py, word_at(VIEW_TOP));
    int16_t height = (int16_t)(bottom - word_at(py) + 1);
    set_word(pwidth, width < 0 ? 0 : width);
    set_word(pheight, height < 0 ? 0 : height);
    AX = (uint16_t)(width < 0 ? 0 : width);
}

/* Copies the whole map view from the screen surface to the display. */
LIFTED_FAR(map_view_show) /* void (void) */
{
    AX = 0;
    DX = VIEW_SCREEN_TOP;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, data_word(VIEW_PIXEL_HEIGHT), data_word(VIEW_PIXEL_WIDTH),
                              VIEW_SCREEN_TOP);
    return_nothing();
}

/* Copies a rectangle of the map view (in tiles) to the display. */
LIFTED_FAR(map_view_show_area) /* void (int x, int y, int width, int height) */
{
    int16_t tile_width = word_at(VIEW_TILE_PIXELS_COPY), tile_height = word_at(VIEW_TILE_PIXELS);
    int16_t x = (int16_t)((word_at(VIEW_MARGIN_X) - word_at(VIEW_LEFT) + (int16_t)arg_far(0)) * tile_width);
    int16_t y = (int16_t)((word_at(VIEW_MARGIN_Y) - word_at(VIEW_TOP) + (int16_t)arg_far(1)) * tile_height +
                          VIEW_SCREEN_TOP);
    int16_t width = (int16_t)((int16_t)arg_far(2) * tile_width), height = (int16_t)((int16_t)arg_far(3) * tile_height);
    AX = BX = (uint16_t)x;
    DX = (uint16_t)y;
    call_far_function_popping(screen_show_rectangle, 3, (uint16_t)height, (uint16_t)width, (uint16_t)y);
    return_nothing();
}
