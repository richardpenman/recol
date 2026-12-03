/* The map (segments 037f and 03e4): width x height tiles in four layers of a byte per tile,
 * each layer in its own block of memory, reached by a far pointer in the data segment. */
#include "game.h"
#include "lift.h"
#include "helpers.h"
#include "native.h"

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

NATIVE_FAR int16_t map_is_inner_tile_native(int16_t x, int16_t y) /* on the map, and not on its edge */
{
    return (int16_t)is_inner_tile(x, y);
}

NATIVE_FAR int16_t map_tile_in_view_native(int16_t x, int16_t y) /* shown on the screen */
{
    return (int16_t)data_word(VIEW_LEFT) <= x && x <= (int16_t)data_word(VIEW_RIGHT) &&
           (int16_t)data_word(VIEW_TOP) <= y && y <= (int16_t)data_word(VIEW_BOTTOM);
}

/* Far pointers to the tile's byte in each layer. */
NATIVE_FAR FarPointer map_terrain_pointer_native(int16_t x, int16_t y)
{
    return tile_pointer(MAP_TERRAIN_LAYER, x, y);
}
NATIVE_FAR FarPointer map_flags_pointer_native(int16_t x, int16_t y)
{
    return tile_pointer(MAP_FLAGS_LAYER, x, y);
}
NATIVE_FAR FarPointer map_occupation_pointer_native(int16_t x, int16_t y)
{
    return tile_pointer(MAP_OCCUPATION_LAYER, x, y);
}
NATIVE_FAR FarPointer map_visibility_pointer_native(int16_t x, int16_t y)
{
    return tile_pointer(MAP_VISIBILITY_LAYER, x, y);
}

/* The tile's byte in each layer. */
NATIVE_FAR uint8_t map_terrain_native(int16_t x, int16_t y)
{
    return tile_byte(MAP_TERRAIN_LAYER, x, y);
}
NATIVE_FAR uint8_t map_flags_native(int16_t x, int16_t y)
{
    return tile_byte(MAP_FLAGS_LAYER, x, y);
}
NATIVE_FAR uint8_t map_occupation_native(int16_t x, int16_t y)
{
    return tile_byte(MAP_OCCUPATION_LAYER, x, y);
}
NATIVE_FAR uint8_t map_visibility_native(int16_t x, int16_t y)
{
    return tile_byte(MAP_VISIBILITY_LAYER, x, y);
}

/* Sets (`on`) or clears the flags of the tile. */
NATIVE_FAR void map_set_flags_native(int16_t x, int16_t y, uint16_t flags, uint16_t on)
{
    FarPointer tile = tile_pointer(MAP_FLAGS_LAYER, x, y);
    uint8_t value = far_byte(tile, 0);
    set_far_byte(tile, 0, on ? (uint8_t)(value | (uint8_t)flags) : (uint8_t)(value & ~(uint8_t)flags));
}

/* The tile's region (a char). */
NATIVE_FAR uint8_t map_region_native(int16_t x, int16_t y)
{
    return tile_byte(MAP_OCCUPATION_LAYER, x, y) & 0x0f;
}

NATIVE_FAR void map_set_region_native(int16_t x, int16_t y, uint16_t region)
{
    FarPointer tile = tile_pointer(MAP_OCCUPATION_LAYER, x, y);
    set_far_byte(tile, 0, (uint8_t)((far_byte(tile, 0) & 0xf0) | (region & 0x0f)));
}

/* The nation on the tile, or -1 (a char). */
NATIVE_FAR int8_t map_occupant_nation_native(int16_t x, int16_t y)
{
    return (int8_t)occupant_nation(x, y);
}

int16_t land_region(int16_t x, int16_t y)
{
    return (int16_t)(is_inner_tile(x, y) && !is_water(x, y) ? tile_byte(MAP_OCCUPATION_LAYER, x, y) & 0x0f : -1);
}

/* The region of a land tile, or -1. */
NATIVE_FAR int16_t map_land_region_native(int16_t x, int16_t y)
{
    return land_region(x, y);
}

int16_t unit_nation_at(int16_t x, int16_t y)
{
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_UNITS))
        return occupant_nation(x, y);
    return -1;
}

/* The nation whose units are on the tile, or -1. */
NATIVE_FAR int16_t map_unit_nation_native(int16_t x, int16_t y)
{
    return unit_nation_at(x, y);
}

/* The European nation whose colony is on the tile, or -1. */
NATIVE_FAR int16_t map_colony_nation_native(int16_t x, int16_t y)
{
    int16_t nation = -1;
    if (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT) {
        nation = (int8_t)occupant_nation(x, y);
        if (nation >= EUROPEAN_NATION_COUNT)
            nation = -1;
    }
    return nation;
}

/* Ocean or sea lane. */
NATIVE_FAR int16_t map_is_water_native(int16_t x, int16_t y)
{
    return (int16_t)is_water(x, y);
}

static uint16_t terrain_type(uint8_t terrain)
{
    if (terrain & TERRAIN_RAISED)
        return (terrain & TERRAIN_HIGH) ? TERRAIN_MOUNTAINS : TERRAIN_HILLS;
    return terrain & TERRAIN_TYPE_MASK;
}

/* The terrain type of a terrain layer byte. */
NATIVE_FAR uint16_t terrain_type_of_native(uint16_t terrain)
{
    return terrain_type((uint8_t)terrain);
}

/* The tile's terrain type: ocean off the map. */
NATIVE_FAR uint16_t map_terrain_type_native(int16_t x, int16_t y)
{
    return is_inner_tile(x, y) ? terrain_type(tile_byte(MAP_TERRAIN_LAYER, x, y)) : TERRAIN_OCEAN;
}

NATIVE_FAR int16_t map_is_forested_native(int16_t x, int16_t y)
{
    int type = tile_byte(MAP_TERRAIN_LAYER, x, y) & TERRAIN_TYPE_MASK;
    return type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC;
}

/* The distance the game uses: the longer side and half the shorter. */
NATIVE_FAR int16_t map_distance_native(int16_t dx, int16_t dy)
{
    if (dx <= 0)
        dx = (int16_t)-dx;
    if (dy <= 0)
        dy = (int16_t)-dy;
    return (int16_t)(dy < dx ? dx + (dy >> 1) : dy + (dx >> 1));
}

/* The tribe whose village is on the tile, or -1. */
NATIVE_FAR int16_t map_village_nation_native(int16_t x, int16_t y)
{
    int16_t nation = -1;
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT)) {
        nation = (int8_t)occupant_nation(x, y);
        if (nation < EUROPEAN_NATION_COUNT)
            nation = -1;
    }
    return nation;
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

NATIVE_FAR int16_t map_has_rumour_native(int16_t x, int16_t y)
{
    return (int16_t)has_rumour(x, y);
}

/* The nation whose settlement (colony or village) is on the tile, or -1. */
static int16_t settlement_nation_at(int16_t x, int16_t y)
{
    if (is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & TILE_HAS_SETTLEMENT))
        return (int8_t)occupant_nation(x, y);
    return -1;
}

NATIVE_FAR int16_t map_settlement_nation_native(int16_t x, int16_t y)
{
    return settlement_nation_at(x, y);
}

/* The nation whose settlement is on the tile, else whose units are, or -1. */
NATIVE_FAR int16_t map_owner_nation_native(int16_t x, int16_t y)
{
    int16_t nation = settlement_nation_at(x, y);
    return nation >= 0 ? nation : unit_nation_at(x, y);
}

/* The European nation on the tile that has a peace treaty with `nation` (when the tile has the
 * flag 0x08 or 0x40, whose meaning is not known yet), or -1. */
NATIVE_FAR int16_t map_nation_at_peace_on_tile_native(int16_t x, int16_t y, int16_t nation)
{
    if (!is_inner_tile(x, y))
        return -1;
    if (tile_byte(MAP_FLAGS_LAYER, x, y) & (TILE_ROAD | TILE_PLOWED)) {
        int16_t other = (int8_t)occupant_nation(x, y);
        if (other >= 0 && other < EUROPEAN_NATION_COUNT && other != nation &&
            data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + other)) &
                RELATION_PEACE)
            return other;
    }
    return -1;
}

NATIVE_FAR int16_t map_has_flags_native(int16_t x, int16_t y, uint16_t flags)
{
    return is_inner_tile(x, y) && (tile_byte(MAP_FLAGS_LAYER, x, y) & (uint8_t)flags);
}

static int terrain_between(int16_t x, int16_t y, uint8_t low, uint8_t high)
{
    if (!is_inner_tile(x, y))
        return 0;
    uint8_t terrain = tile_byte(MAP_TERRAIN_LAYER, x, y) & 0x1f;
    return terrain >= low && terrain <= high;
}

/* Whether the terrain's low 5 bits are between low and high. */
NATIVE_FAR int16_t map_terrain_between_native(int16_t x, int16_t y, uint16_t low, uint16_t high)
{
    return (int16_t)terrain_between(x, y, (uint8_t)low, (uint8_t)high);
}

NATIVE_FAR int16_t map_count_neighbours_with_terrain_between_native(int16_t x, int16_t y, uint16_t low, uint16_t high)
{
    int16_t count = 0;
    for (int i = 0; i < DIRECTION_COUNT; i++)
        count = (int16_t)(count + terrain_between((int16_t)(x + table_byte(DIRECTION_DX, i)),
                                                  (int16_t)(y + table_byte(DIRECTION_DY, i)), (uint8_t)low, (uint8_t)high));
    return count;
}

NATIVE_FAR int16_t map_count_neighbours_with_flags_native(int16_t x, int16_t y, uint16_t flags)
{
    int16_t count = 0;
    for (int i = 0; i < DIRECTION_COUNT; i++) {
        int16_t nx = (int16_t)(x + table_byte(DIRECTION_DX, i)), ny = (int16_t)(y + table_byte(DIRECTION_DY, i));
        count = (int16_t)(count + (is_inner_tile(nx, ny) && (tile_byte(MAP_FLAGS_LAYER, nx, ny) & (uint8_t)flags)));
    }
    return count;
}

/* Whether a tile next to (x, y) has units or a colony of the nation. */
static int nation_adjacent(int16_t x, int16_t y, int16_t nation)
{
    if (!is_inner_tile(x, y))
        return 0;
    for (int i = 0; i < DIRECTION_COUNT; i++) {
        int16_t nx = (int16_t)(x + table_byte(DIRECTION_DX, i)), ny = (int16_t)(y + table_byte(DIRECTION_DY, i));
        if (unit_nation_at(nx, ny) == nation || c_map_colony_nation(nx, ny) == nation)
            return 1;
    }
    return 0;
}

NATIVE_FAR int16_t map_nation_adjacent_native(int16_t x, int16_t y, int16_t nation)
{
    return (int16_t)nation_adjacent(x, y, nation);
}

/* The "seen by" bits (0x10 << nation) for a tile: the nation on it (when `nation` is European)
 * and each European nation next to it. */
NATIVE_FAR uint16_t map_seen_by_mask_native(int16_t x, int16_t y, int16_t nation)
{
    uint16_t mask = 0;
    if (nation < EUROPEAN_NATION_COUNT)
        mask = (uint16_t)(0x10u << ((uint8_t)occupant_nation(x, y) & 31));
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if (nation_adjacent(x, y, other))
            mask |= (uint16_t)(0x10 << other);
    return mask;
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

/* Works out the map view: its size in tiles (15 x 12 at zoom 0, the size doubling per zoom level,
 * or 5 x 5 for VIEW_SMALL), the tile size in pixels, its position (centred on VIEW_CENTRE_X/Y,
 * one tile inside the map's edges), margins when the map is smaller than the view, the area
 * drawn, and its right and bottom edges. */
/* (its result: VIEW_BOTTOM) */
NATIVE_FAR uint16_t map_view_layout_native(void)
{
    int zoom = data_byte(VIEW_ZOOM) & 31;
    int16_t width = (int16_t)(15 << zoom), height = (int16_t)(12 << zoom);
    /* the resizable screen's map mode: as many tiles as fill the view's area (the last row
     * partly shown) */
    int wide = wide_map_mode() && !data_int(VIEW_SMALL);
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
    if (data_int(VIEW_SMALL)) {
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
    int16_t map_width = data_int(MAP_WIDTH), map_height = data_int(MAP_HEIGHT);
    int16_t left = (int16_t)(data_int(VIEW_CENTRE_X) - (width >> 1));
    int16_t top = (int16_t)(data_int(VIEW_CENTRE_Y) - (height >> 1));
    if (!data_int(VIEW_SMALL)) {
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
    if (!data_int(MAP_LARGE)) {
        set_word(VIEW_DRAW_WIDTH, map_width);
        set_word(VIEW_DRAW_HEIGHT, map_height);
    } else if (!data_int(VIEW_SMALL)) {
        set_word(VIEW_DRAW_WIDTH, (int16_t)(wide ? full_width + 2 : (15 << zoom) + 2));
        set_word(VIEW_DRAW_HEIGHT, (int16_t)(wide ? full_height + 2 : (12 << zoom) + 2));
    } else {
        int16_t draw_left = data_int(VIEW_DRAW_LEFT), draw_top = data_int(VIEW_DRAW_TOP);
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
    return data_word(VIEW_BOTTOM);
}

/* Clips a rectangle (pointers to its edges, inclusive) to the tiles in view. */
NATIVE_FAR void map_view_clip_native(uint16_t left, uint16_t top, uint16_t right, uint16_t bottom)
{
    const uint16_t pointers[] = {left, top, right, bottom};
    static const struct { uint16_t bound; int is_maximum; } edges[] = {
        {VIEW_LEFT, 0}, {VIEW_TOP, 0}, {VIEW_RIGHT, 1}, {VIEW_BOTTOM, 1},
    };
    for (int i = 0; i < 4; i++) {
        uint16_t edge = pointers[i];
        int16_t value = (int16_t)data_word(edge), bound = (int16_t)data_word(edges[i].bound);
        if (edges[i].is_maximum ? value > bound : value < bound)
            value = bound;
        set_data_word(edge, (uint16_t)value);
    }
}

/* Clips a rectangle (pointers to its position and size, in tiles) to the tiles in view; the size
 * stays 0 or more. */
NATIVE_FAR uint16_t map_view_clip_area_native(uint16_t px, uint16_t py, uint16_t pwidth, uint16_t pheight)
{
    int16_t right = (int16_t)(data_int(px) + data_int(pwidth) - 1), bottom = (int16_t)(data_int(py) + data_int(pheight) - 1);
    if (right > data_int(VIEW_RIGHT))
        right = data_int(VIEW_RIGHT);
    if (data_int(px) < data_int(VIEW_LEFT))
        set_word(px, data_int(VIEW_LEFT));
    int16_t width = (int16_t)(right - data_int(px) + 1);
    if (bottom > data_int(VIEW_BOTTOM))
        bottom = data_int(VIEW_BOTTOM);
    if (data_int(py) < data_int(VIEW_TOP))
        set_word(py, data_int(VIEW_TOP));
    int16_t height = (int16_t)(bottom - data_int(py) + 1);
    set_word(pwidth, width < 0 ? 0 : width);
    set_word(pheight, height < 0 ? 0 : height);
    return (uint16_t)(width < 0 ? 0 : width);
}

/* Copies the whole map view from the screen surface to the display. */
NATIVE_FAR void map_view_show_native(void)
{
    AX = 0;
    DX = VIEW_SCREEN_TOP;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, data_word(VIEW_PIXEL_HEIGHT), data_word(VIEW_PIXEL_WIDTH),
                              VIEW_SCREEN_TOP);
}

/* Copies a rectangle of the map view (in tiles) to the display. */
NATIVE_FAR void map_view_show_area_native(int16_t tile_x, int16_t tile_y, int16_t tiles_wide, int16_t tiles_high)
{
    int16_t tile_width = data_int(VIEW_TILE_PIXELS_COPY), tile_height = data_int(VIEW_TILE_PIXELS);
    int16_t x = (int16_t)((data_int(VIEW_MARGIN_X) - data_int(VIEW_LEFT) + tile_x) * tile_width);
    int16_t y = (int16_t)((data_int(VIEW_MARGIN_Y) - data_int(VIEW_TOP) + tile_y) * tile_height +
                          VIEW_SCREEN_TOP);
    int16_t width = (int16_t)(tiles_wide * tile_width), height = (int16_t)(tiles_high * tile_height);
    AX = BX = (uint16_t)x;
    DX = (uint16_t)y;
    call_far_function_popping(screen_show_rectangle, 3, (uint16_t)height, (uint16_t)width, (uint16_t)y);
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
NATIVE_FAR void map_set_occupant_nation_native(int16_t x, int16_t y, int16_t nation)
{
    if (nation < EUROPEAN_NATION_COUNT && c_map_village_nation(x, y) >= 0) {
        call_far_function(debug_warning, 4, ILLEGAL_VILLAGE_ENTRY_TEXT, (uint16_t)nation, (uint16_t)x, (uint16_t)y);
        call_far_function(game_save_slot, 1, BUG_SAVE_SLOT);
        AX = ILLEGAL_VILLAGE_ENTRY_ERROR;
        DX = ILLEGAL_VILLAGE_ENTRY_SEVERITY;
        BX = ILLEGAL_VILLAGE_ENTRY_MODULE;
        call_far_function_popping(error_report, 4, (uint16_t)y, (uint16_t)(y >> 15), (uint16_t)x, (uint16_t)(x >> 15));
    }
    FarPointer tile = c_map_occupation_pointer(x, y);
    uint8_t value = (uint8_t)((far_byte(tile, 0) & 0x0f) | (uint8_t)(nation << 4));
    set_far_byte(tile, 0, value);
    /* (AL: the value, as the original leaves it; AH the pointer's) */
    AX = (uint16_t)((tile.offset & 0xff00) | value);
}

/* The special resource on the tile (enum Resource), or -1: like the Lost City Rumours, they
 * follow from the position and the seed at RUMOUR_SEED, two tiles of each 4x4 block (forest
 * types shifted by one); the resource is the terrain type's (TERRAIN_RESOURCES, 0: minerals).
 * None on a village. A used-up silver deposit is a depleted mine; other used-up resources are
 * gone. */
NATIVE_FAR int16_t map_special_resource_native(int16_t x, int16_t y)
{
    int16_t resource = -1;
    if (data_word(RUMOUR_SEED) && c_map_village_nation(x, y) < 0) {
        uint16_t terrain = c_map_terrain(x, y) & 0x3f;
        int forested = terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC;
        uint16_t place = (uint16_t)(((x & 3) << 2) + (y & 3));
        uint16_t pattern = (uint8_t)((y >> 2) * 3 + (x >> 2) - forested + data_word(RUMOUR_SEED)) & 0x0f;
        if (pattern == place || (pattern ^ 0x0a) == place) {
            uint16_t type = c_map_terrain_type(x, y);
            resource = (int16_t)data_word((uint16_t)(TERRAIN_RESOURCES + type * 2));
            if (resource == 0)
                resource = MINERALS;
            if (c_map_flags(x, y) & TILE_RESOURCE_USED_UP)
                resource = resource == SILVER_DEPOSIT ? DEPLETED_MINE : -1;
        }
    }
    return resource;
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
