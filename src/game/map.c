/* The map (segments 037f and 03e4): width x height tiles in four layers of a byte per tile,
 * each layer in its own block of memory, reached by a far pointer in the data segment. */
#include "game.h"
#include "lift.h"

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
    if (tile_byte(MAP_FLAGS_LAYER, x, y) & (TILE_ROAD | TILE_PLOWED)) {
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
    /* the resizable screen's map mode: as many tiles as fill the view's area (the last row
     * partly shown) */
    int wide = wide_map_mode() && !word_at(VIEW_SMALL);
    int tile = 16 >> zoom;
    if (wide) {
        /* (zoomed between the original levels, zoom.c: tiles of other sizes, the last column
         * then partly shown too) */
        tile = zoom_tile_pixels();
        width = (int16_t)((wide_view_pixel_width() + tile - 1) / tile);
        height = (int16_t)((wide_view_pixel_height() + tile - 1) / tile);
        set_word(VIEW_PIXEL_WIDTH, (int16_t)wide_view_pixel_width());
        set_word(VIEW_PIXEL_HEIGHT, (int16_t)wide_view_pixel_height());
    }
    int fine = wide && zoom_is_fine();
    int16_t full_width = width, full_height = height;
    if (word_at(VIEW_SMALL)) {
        width = height = 5;
        set_word(VIEW_ZOOM, 0);
    }
    zoom = data_byte(VIEW_ZOOM) & 31;
    set_word(VIEW_WIDTH, width);
    set_word(VIEW_HEIGHT, height);
    /* (the terrain drawn at full size to be reduced: 16-pixel tiles) */
    int16_t tile_pixels = (int16_t)(!fine ? 16 >> zoom : zoom_full_size() ? 16 : tile);
    set_word(VIEW_TILE_PIXELS, tile_pixels);
    set_word(VIEW_TILE_PIXELS_COPY, tile_pixels);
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
    if (!word_at(MAP_LARGE)) {
        set_word(VIEW_DRAW_WIDTH, map_width);
        set_word(VIEW_DRAW_HEIGHT, map_height);
    } else if (!word_at(VIEW_SMALL)) {
        set_word(VIEW_DRAW_WIDTH, (int16_t)(wide ? full_width + 2 : (15 << zoom) + 2));
        set_word(VIEW_DRAW_HEIGHT, (int16_t)(wide ? full_height + 2 : (12 << zoom) + 2));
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
    if (!fine) {
        set_word(VIEW_SPRITE_SCALE, (int16_t)(100 >> zoom));
        set_word(VIEW_SCROLL_STEP, (int16_t)((5 << zoom) + 5));
    } else {
        set_word(VIEW_SPRITE_SCALE, (int16_t)(zoom_full_size() ? 100 : zoom_sprite_scale(tile)));
        set_word(VIEW_SCROLL_STEP, (int16_t)(5 * 16 / tile + 5));
    }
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

enum {
    ILLEGAL_VILLAGE_ENTRY_TEXT = 0x1cc,  /* "Illegal entry into village" */
    ILLEGAL_VILLAGE_ENTRY_ERROR = 0xffac, /* error_report's code (-84), its severity and module */
    ILLEGAL_VILLAGE_ENTRY_SEVERITY = 1,
    ILLEGAL_VILLAGE_ENTRY_MODULE = 0x2d,
    BUG_SAVE_SLOT = 5,                   /* game_save_slot's slot for the game as the bug found it */
};

/* Sets the nation whose units or settlement are on the tile (the occupation layer's high 4 bits).
 * A European nation on a native village's tile is a bug: reported (debug_warning), the game saved
 * in slot 5, and an error of severity 1 (which ends the program only at a low threshold); the
 * nation is set all the same. */
LIFTED_FAR(map_set_occupant_nation) /* void (int x, int y, int nation) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1), nation = (int16_t)arg_far(2);
    if (nation < EUROPEAN_NATION_COUNT && (int16_t)call_far_function(map_village_nation, 2, (uint16_t)x, (uint16_t)y) >= 0) {
        call_far_function(debug_warning, 4, ILLEGAL_VILLAGE_ENTRY_TEXT, (uint16_t)nation, (uint16_t)x, (uint16_t)y);
        call_far_function(game_save_slot, 1, BUG_SAVE_SLOT);
        AX = ILLEGAL_VILLAGE_ENTRY_ERROR;
        DX = ILLEGAL_VILLAGE_ENTRY_SEVERITY;
        BX = ILLEGAL_VILLAGE_ENTRY_MODULE;
        call_far_function_popping(error_report, 4, (uint16_t)y, (uint16_t)(y >> 15), (uint16_t)x, (uint16_t)(x >> 15));
    }
    call_far_function(map_occupation_pointer, 2, (uint16_t)x, (uint16_t)y);
    FarPointer tile = far_pointer(DX, AX);
    uint8_t value = (uint8_t)((far_byte(tile, 0) & 0x0f) | (uint8_t)(nation << 4));
    set_far_byte(tile, 0, value);
    AX = (uint16_t)((AX & 0xff00) | value);
    return_nothing();
}

/* The special resource on the tile (enum Resource), or -1: like the Lost City Rumours, they
 * follow from the position and the seed at RUMOUR_SEED, two tiles of each 4x4 block (forest
 * types shifted by one); the resource is the terrain type's (TERRAIN_RESOURCES, 0: minerals).
 * None on a village. A used-up silver deposit is a depleted mine; other used-up resources are
 * gone. */
LIFTED_FAR(map_special_resource) /* int (int x, int y) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1), resource = -1;
    if (data_word(RUMOUR_SEED) && (int16_t)call_far_function(map_village_nation, 2, (uint16_t)x, (uint16_t)y) < 0) {
        uint16_t terrain = (uint8_t)call_far_function(map_terrain, 2, (uint16_t)x, (uint16_t)y) & 0x3f;
        int forested = terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC;
        uint16_t place = (uint16_t)(((x & 3) << 2) + (y & 3));
        uint16_t pattern = (uint8_t)((y >> 2) * 3 + (x >> 2) - forested + data_word(RUMOUR_SEED)) & 0x0f;
        if (pattern == place || (pattern ^ 0x0a) == place) {
            uint16_t type = call_far_function(map_terrain_type, 2, (uint16_t)x, (uint16_t)y);
            resource = (int16_t)data_word((uint16_t)(TERRAIN_RESOURCES + type * 2));
            if (resource == 0)
                resource = MINERALS;
            if (call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & TILE_RESOURCE_USED_UP)
                resource = resource == SILVER_DEPOSIT ? DEPLETED_MINE : -1;
        }
    }
    AX = (uint16_t)resource;
}

/* The terrain type drawn (the low 5 bits of the terrain layer's byte) while
 * map_view_show_hidden_terrain steps (VIEW_HIDDEN_TERRAIN): at step 2 the forests as forest types
 * 8 to 15, at step 3 without them. The argument becomes the type (and AH what the original's
 * switch left in it). */
LIFTED_FAR(terrain_type_shown) /* char (int terrain) */
{
    uint16_t type = arg_far(0) & TERRAIN_TYPE_MASK, step = data_word(VIEW_HIDDEN_TERRAIN);
    if (step == 2 && type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC)
        type = (type & 7) | TERRAIN_FIRST_FORESTED;
    else if (step == 3 && type < TERRAIN_ARCTIC)
        type &= 7;
    set_arg_far(0, type);
    AX = (uint16_t)((step == 2 || step == 3 ? 0 : (uint16_t)(step - 3) & 0xff00) | type);
}
