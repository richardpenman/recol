/* The map view's terrain (overlay 21): map_view_draw_terrain draws a rectangle of tiles on the
 * background surface, tile by tile: the terrain type (TERRAIN.SS), then on it PHYS0.SS sprites
 * for what joins the tile to its neighbours (the edges blended into theirs, forests, hills and
 * mountains, rivers, roads, coasts), the plowing, special resources and Lost City Rumours.
 *
 * A tile is drawn with its centre at DRAW_TILE_PIXEL_X and its bottom row at DRAW_TILE_PIXEL_Y,
 * 16 pixels square at zoom 0 and half the size per zoom level (most details only at zoom 0; at the
 * map mode's sizes between the levels, zoom.c, drawn at zoom 0 on a full-size picture and reduced). Its
 * neighbours are read through the DRAW_TILE_* pointers into the map's layers, a row being
 * VIEW_DRAW_WIDTH bytes long. */
#include <string.h>

#include "game.h"
#include "lift.h"
#include "platform/platform.h"

/* The 4 sides of a tile: north, east, south, west (signed bytes). */
enum {
    SIDE_DX = 0xa8,
    SIDE_DY = 0xae,
    SIDE_COUNT = 4,
};

/* Bits for the 4 sides (map_tile_forest_neighbours and the like). */
enum {
    NORTH_BIT = 8,
    SOUTH_BIT = 4,
    WEST_BIT = 2,
    EAST_BIT = 1,
    ALL_SIDES = 0xf,
};

/* TERRAIN.SS: the terrain types (TERRAIN_TYPE_MASK, forests drawn as their unforested type) and: */
enum {
    TERRAIN_DESERT = 1,
    TERRAIN_SPRITE_SCRUB_FOREST = 0x11, /* forested desert, a sprite of its own (no forest on it) */
};

/* PHYS0.SS: sprites drawn on the terrain. */
enum {
    SPRITE_MAJOR_RIVER = 0x01,      /* + the sides with river (none: all 4) */
    SPRITE_MINOR_RIVER = 0x11,
    SPRITE_MOUNTAINS = 0x21,        /* + the sides with the same (NORTH_BIT ...) */
    SPRITE_HILLS = 0x31,
    SPRITE_FOREST = 0x41,           /* + the sides with forest */
    SPRITE_ROAD_ALONE = 0x51,
    SPRITE_ROAD = 0x52,             /* + the direction (DIRECTION_DX order) of a road or settlement */
    SPRITE_SPECIAL_RESOURCE = 0x5a, /* + map_special_resource */
    SPRITE_RUMOUR = 0x68,
    SPRITE_EDGE = 0x69,             /* + the side: where a neighbour's terrain shows */
    SPRITE_COAST_QUARTER = 0x6d,    /* + the corner + 4 * its land (DRAW_COAST_CORNERS) */
    SPRITE_MAJOR_RIVER_MOUTH = 0x8d,    /* + the side */
    SPRITE_MINOR_RIVER_MOUTH = 0x91,
    SPRITE_UNEXPLORED = 0x95,
    SPRITE_PLOWED = 0x96,           /* TILE_PLOWED */
    SPRITE_COAST_BAY = 0x97,        /* + the bay's shape (coast_bay_shape) */
};

enum {
    FULL_SIZE = 100,                /* VIEW_SPRITE_SCALE at zoom 0 */
    SPRITE_CENTRE_X = 8,            /* a 16x16 sprite's position: its top left */
    SPRITE_BOTTOM_Y = 15,
    QUARTER_PIXELS = 8,
    NO_RESOURCE = 0xffff,           /* map_special_resource */
};

/* The most a feature is drawn at: from zoom 0 to this level. */
enum {
    ROADS_MAX_ZOOM = 1,
    HILLS_MAX_ZOOM = 2,
    FORESTS_MAX_ZOOM = 3,
    RIVERS_MAX_ZOOM = 3,
};

static int16_t word_at(uint16_t offset) { return (int16_t)data_word(offset); }
/* (drawn at full size to be reduced to a tile size between the original levels, zoom.c: all of
 * zoom 0's details) */
static int16_t zoom(void) { return zoom_full_size() ? 0 : word_at(VIEW_ZOOM); }
static int16_t row_length(void) { return word_at(VIEW_DRAW_WIDTH); }
static int8_t table_byte(uint16_t table, int i) { return (int8_t)data_byte((uint16_t)(table + i)); }
static int16_t absolute(int16_t value) { return (int16_t)(value > 0 ? value : -value); }

/* The offset from the drawn tile to a neighbour (dx and dy -1 to 1) in the layers. */
static uint16_t neighbour_offset(int8_t dx, int8_t dy)
{
    int16_t row = dy < 0 ? (int16_t)-row_length() : dy > 0 ? row_length() : 0;
    return (uint16_t)(dx + row);
}

static uint8_t layer_byte(uint16_t pointer, uint16_t offset) { return far_byte(data_far_pointer(pointer), offset); }

/* The terrain type shown (terrain_type_shown): map_view_show_hidden_terrain's step 2 shows the
 * forests as forest types 8 to 15, step 3 without them. */
static uint8_t shown_type(uint8_t terrain)
{
    uint8_t type = terrain & TERRAIN_TYPE_MASK;
    switch (word_at(VIEW_HIDDEN_TERRAIN)) {
    case 2:
        if (type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC)
            type = (uint8_t)((type & 7) | TERRAIN_FIRST_FORESTED);
        break;
    case 3:
        if (type < TERRAIN_ARCTIC)
            type &= 7;
        break;
    }
    return type;
}

/* The type shown without its forest (the low 3 bits of a land type below arctic). */
static uint8_t unforested_type_shown(uint8_t terrain)
{
    uint8_t type = terrain & TERRAIN_TYPE_MASK;
    if (type < TERRAIN_ARCTIC)
        type &= 7;
    return shown_type(type);
}

static int is_water_type(uint8_t type) { return type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE; }

static int is_forested(uint8_t type) { return type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC; }

/* Whether the nation drawn for has not seen a tile (with these visibility bits). */
static int unseen(uint8_t visibility)
{
    uint8_t mask = data_byte(DRAW_VISIBILITY_MASK);
    return mask && !(mask & visibility);
}

/* map_tile_draw_phys0_sprite: a PHYS0 sprite on the tile (moved by DRAW_SPRITE_OFFSET_X/Y at full
 * size), scaled to the zoom. */
static void draw_phys0_sprite(uint16_t sprite)
{
    FarPointer sheet = data_far_pointer(PHYS0_SPRITES);
    int16_t x = word_at(DRAW_TILE_PIXEL_X), y = word_at(DRAW_TILE_PIXEL_Y);
    AX = sprite;
    BX = BACKGROUND_SURFACE;
    if (word_at(VIEW_SPRITE_SCALE) >= FULL_SIZE) {
        DX = (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_X) + x - SPRITE_CENTRE_X);
        call_far_function_popping(sprite_draw, 3, (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_Y) + y - SPRITE_BOTTOM_Y),
                                  sheet.offset, sheet.segment);
    } else {
        DX = (uint16_t)x;
        call_far_function_popping(sprite_draw_scaled, 4, data_word(VIEW_SPRITE_SCALE), (uint16_t)y, sheet.offset,
                                  sheet.segment);
    }
}

/* map_tile_draw_terrain_sprite(_behind): a TERRAIN.SS tile, over the tile or (behind) only where
 * nothing is drawn yet (colour 0). */
static void draw_terrain_sprite(uint16_t sprite, int behind)
{
    FarPointer sheet = data_far_pointer(TERRAIN_SPRITES);
    int16_t x = word_at(DRAW_TILE_PIXEL_X), y = word_at(DRAW_TILE_PIXEL_Y);
    if (zoom() == 0)
        call_far_function(behind ? terrain_tile_draw_behind : terrain_tile_draw, 6, sheet.offset, sheet.segment,
                          sprite, BACKGROUND_SURFACE,
                          (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_X) + x - SPRITE_CENTRE_X),
                          (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_Y) + y - SPRITE_BOTTOM_Y));
    else
        call_far_function(behind ? terrain_tile_draw_scaled_behind : terrain_tile_draw_scaled, 7, sheet.offset,
                          sheet.segment, sprite, BACKGROUND_SURFACE, (uint16_t)x, (uint16_t)y, (uint16_t)zoom());
}

/* map_tile_count_land_neighbours, for a water tile: the land tiles around it, which (in
 * DRAW_LAND_NEIGHBOUR_BITS) and at which corners (DRAW_COAST_CORNERS). The terrain drawn under
 * the coast becomes the last land neighbour's on a side (DRAW_TILE_TERRAIN_BITS and _TYPE). Only
 * at zoom 0 (elsewhere none). */
static uint16_t count_land_neighbours(void)
{
    set_data_byte(DRAW_LAND_NEIGHBOURS, 0);
    set_data_byte(DRAW_LAND_NEIGHBOUR_BITS, 0);
    for (int corner = 0; corner < 4; corner++)
        set_data_byte((uint16_t)(DRAW_COAST_CORNERS + corner), 0);
    if (zoom() == 0) {
        for (int i = 0; i < DIRECTION_COUNT; i++) {
            uint8_t terrain = layer_byte(DRAW_TILE_TERRAIN,
                                         neighbour_offset(table_byte(DIRECTION_DX, i), table_byte(DIRECTION_DY, i)));
            terrain &= TERRAIN_TYPE_MASK;
            if (terrain < TERRAIN_ARCTIC)
                terrain &= 7;
            if (is_water_type(shown_type(terrain)))
                continue;
            set_data_byte(DRAW_LAND_NEIGHBOUR_BITS, (uint8_t)(data_byte(DRAW_LAND_NEIGHBOUR_BITS) | (1 << i)));
            set_data_byte(DRAW_LAND_NEIGHBOURS, (uint8_t)(data_byte(DRAW_LAND_NEIGHBOURS) + 1));
            /* the directions go clockwise from the north, the corners from the north-west */
            if (i & 1) {
                uint16_t corner = (uint16_t)(DRAW_COAST_CORNERS + (((i + 1) & 6) >> 1));
                set_data_byte(corner, data_byte(corner) | 2);
            } else {
                uint16_t before = (uint16_t)(DRAW_COAST_CORNERS + (i >> 1));
                uint16_t after = (uint16_t)(DRAW_COAST_CORNERS + (((i >> 1) + 1) & 3));
                set_data_byte(DRAW_TILE_TERRAIN_BITS, terrain);
                set_data_byte(before, data_byte(before) | 4);
                set_data_byte(after, data_byte(after) | 1);
            }
        }
    }
    set_data_byte(DRAW_TILE_TYPE, shown_type(data_byte(DRAW_TILE_TERRAIN_BITS)));
    return data_byte(DRAW_LAND_NEIGHBOURS);
}

/* The sides' neighbours (NORTH_BIT ...) for which `has` is true, up to a zoom level. */
static uint16_t side_neighbours(uint16_t layer, int16_t max_zoom, int (*has)(uint8_t value, uint16_t bits),
                                uint16_t bits)
{
    if (zoom() > max_zoom)
        return 0;
    uint16_t found = 0;
    if (has(layer_byte(layer, (uint16_t)-row_length()), bits))
        found += NORTH_BIT;
    if (has(layer_byte(layer, (uint16_t)row_length()), bits))
        found += SOUTH_BIT;
    if (has(layer_byte(layer, 0xffff), bits))
        found += WEST_BIT;
    if (has(layer_byte(layer, 1), bits))
        found += EAST_BIT;
    return found;
}

/* map_tile_neighbours_with_terrain_bits: any of the bits. */
static int has_any_bits(uint8_t terrain, uint16_t bits) { return (terrain & bits) != 0; }
/* map_tile_neighbours_with_raised_terrain: the same hills or mountains (bits: the terrain's
 * TERRAIN_RAISED | TERRAIN_HIGH). */
static int has_same_height(uint8_t terrain, uint16_t bits) { return (terrain & (TERRAIN_RAISED | TERRAIN_HIGH)) == bits; }
/* map_tile_forest_at_offset: forest, but not scrub forest (drawn as a tile of its own). */
static int has_forest(uint8_t terrain, uint16_t bits)
{
    (void)bits;
    uint8_t type = terrain & TERRAIN_TYPE_MASK;
    return type < TERRAIN_ARCTIC && (type & 7) != TERRAIN_DESERT && type >= TERRAIN_FIRST_FORESTED;
}

/* map_tile_neighbour_flags_mask: the 8 neighbours (1 << direction) with any of the flags. */
static uint16_t neighbour_flags(uint8_t flags, int16_t max_zoom)
{
    uint16_t found = 0;
    if (zoom() > max_zoom)
        return 0;
    for (int i = 0; i < DIRECTION_COUNT; i++)
        if (layer_byte(DRAW_TILE_FLAGS, neighbour_offset(table_byte(DIRECTION_DX, i), table_byte(DIRECTION_DY, i))) &
            flags)
            found |= (uint16_t)(1 << i);
    return found;
}

static int within_small_view(int16_t x, int16_t y)
{
    uint16_t radius = data_word(VIEW_SMALL);
    return call_far_function(map_offset_within_radius, 3, (uint16_t)absolute((int16_t)(x - word_at(VIEW_CENTRE_X))),
                             (uint16_t)absolute((int16_t)(y - word_at(VIEW_CENTRE_Y))), radius) != 0;
}

/* map_tile_draw_neighbour_edges: at each side where the neighbour's terrain differs, its
 * terrain shows through an edge (SPRITE_EDGE, then the neighbour's tile behind it).
 * - tile_hidden: an unexplored tile, its seen neighbours' terrain showing at its edges;
 * - tile_is_water: water neighbours count as such (otherwise, for a land tile, a water
 *   neighbour shows a land tile next to it, if any, on a side; if none no edge is drawn);
 * - water_edges: open water, whose water neighbours' edges are drawn too. */
static void draw_neighbour_edges(int tile_hidden, int tile_is_water, int water_edges)
{
    uint16_t parity = data_word(DRAW_TILE_PARITY);
    set_data_word(DRAW_TILE_PARITY, 0);
    for (int side = 0; side < SIDE_COUNT; side++) {
        int8_t dx = table_byte(SIDE_DX, side), dy = table_byte(SIDE_DY, side);
        int16_t x = (int16_t)(word_at(DRAW_TILE_X) + dx), y = (int16_t)(word_at(DRAW_TILE_Y) + dy);
        int off_map = !is_inner_tile(x, y);
        if (word_at(VIEW_SMALL))
            off_map |= !within_small_view(x, y);
        uint16_t offset = neighbour_offset(dx, dy);
        uint8_t type = unforested_type_shown(layer_byte(DRAW_TILE_TERRAIN, offset));
        int hidden = unseen(layer_byte(DRAW_TILE_VISIBILITY, offset)) || off_map;
        if (tile_hidden && hidden)
            continue;
        if (is_water_type(type) && !tile_is_water) {
            for (int i = DIRECTION_COUNT - 1; is_water_type(type) && i >= 0; i--) {
                int16_t nx = (int16_t)(x + table_byte(DIRECTION_DX, i)), ny = (int16_t)(y + table_byte(DIRECTION_DY, i));
                if ((i & 1) || nx < 0 || ny < 0 || nx >= word_at(MAP_WIDTH) || ny >= word_at(MAP_HEIGHT))
                    continue;
                type = unforested_type_shown((uint8_t)call_far_function(map_terrain, 2, (uint16_t)nx, (uint16_t)ny));
            }
            if (is_water_type(type))
                continue;
        }
        if (is_water_type(type) && !water_edges && !tile_hidden && !hidden)
            continue;
        if (unforested_type_shown(data_byte(DRAW_TILE_TYPE)) == type && !tile_hidden && !hidden)
            continue;
        draw_phys0_sprite((uint16_t)(SPRITE_EDGE + side));
        draw_terrain_sprite(type, 1);
    }
    set_data_word(DRAW_TILE_PARITY, parity);
}

static void draw_special_resource(int not_in_small_view)
{
    uint16_t resource = call_far_function(map_special_resource, 2, data_word(DRAW_TILE_X), data_word(DRAW_TILE_Y));
    if (resource != NO_RESOURCE && !(not_in_small_view && word_at(VIEW_SMALL)))
        draw_phys0_sprite((uint16_t)(resource + SPRITE_SPECIAL_RESOURCE));
}

/* A bay: the coast's land around one corner only (0 north-west, 1 north-east, 2 south-west,
 * 3 south-east; -1 none), from the land neighbours' bits (1 << direction, clockwise from the
 * north): the two sides and diagonal there land, the opposite three water. */
static int16_t coast_bay_shape(uint8_t land)
{
    int16_t shape = -1;
    if ((land & 0xdd) == 0xc1)  /* west, north-west, north */
        shape = 0;
    if ((land & 0x77) == 0x07)  /* north, north-east, east */
        shape = 1;
    if ((land & 0x77) == 0x70)  /* south, south-west, west */
        shape = 2;
    if ((land & 0xdd) == 0x1c)  /* east, south-east, south */
        shape = 3;
    return shape;
}

/* The coast of a water tile next to land (the land drawn first): its corners, the water behind
 * them, rivers flowing into it and its special resource. */
static void draw_coast(uint8_t water, uint8_t rivers)
{
    int16_t shape = coast_bay_shape(data_byte(DRAW_LAND_NEIGHBOUR_BITS));
    if (shape < 0) {
        for (int corner = 0; corner < 4; corner++) {
            /* north-west, north-east, south-east, south-west */
            set_data_byte(DRAW_SPRITE_OFFSET_X, ((corner + 1) & 2) ? QUARTER_PIXELS : 0);
            set_data_byte(DRAW_SPRITE_OFFSET_Y, (corner & 2) ? QUARTER_PIXELS : 0);
            uint8_t land = data_byte((uint16_t)(DRAW_COAST_CORNERS + corner));
            draw_phys0_sprite((uint16_t)(land * 4 + corner + SPRITE_COAST_QUARTER));
        }
        set_data_byte(DRAW_SPRITE_OFFSET_Y, 0);
        set_data_byte(DRAW_SPRITE_OFFSET_X, 0);
    } else {
        set_data_byte(DRAW_SPRITE_OFFSET_Y, 0);
        set_data_byte(DRAW_SPRITE_OFFSET_X, 0);
        draw_phys0_sprite((uint16_t)(shape + SPRITE_COAST_BAY));
    }
    draw_terrain_sprite(water, 1);
    if (rivers) {
        uint16_t mouth = (rivers & TERRAIN_MAJOR_RIVER) ? SPRITE_MAJOR_RIVER_MOUTH : SPRITE_MINOR_RIVER_MOUTH;
        for (int side = 0; side < SIDE_COUNT; side++) {
            uint8_t terrain = layer_byte(DRAW_TILE_TERRAIN, neighbour_offset(table_byte(SIDE_DX, side),
                                                                             table_byte(SIDE_DY, side)));
            if ((terrain & TERRAIN_RIVER) && !is_water_type(shown_type(terrain)))
                draw_phys0_sprite((uint16_t)(mouth + side));
        }
    }
    if (zoom() == 0 && !word_at(VIEW_SMALL))
        draw_special_resource(0);
}

/* map_view_draw_terrain_tile: the tile at the DRAW_TILE_* pointers (hidden: drawn as unexplored,
 * as are tiles the nation drawn for has not seen). */
static void draw_terrain_tile(int hidden)
{
    uint8_t flags = layer_byte(DRAW_TILE_FLAGS, 0);
    uint8_t terrain = layer_byte(DRAW_TILE_TERRAIN, 0);
    uint8_t visibility = layer_byte(DRAW_TILE_VISIBILITY, 0);
    set_data_byte(DRAW_TILE_FLAG_BITS, flags);
    set_data_byte(DRAW_TILE_TERRAIN_BITS, terrain);
    set_data_byte(DRAW_TILE_VISIBILITY_BITS, visibility);
    set_data_byte(DRAW_TILE_TYPE, shown_type(terrain));
    hidden = unseen(visibility) || hidden;
    uint8_t rivers = terrain & (TERRAIN_RIVER | TERRAIN_MAJOR_RIVER);
    if (hidden) {
        draw_phys0_sprite(SPRITE_UNEXPLORED);
        if (zoom() == 0)
            draw_neighbour_edges(1, is_water_type(data_byte(DRAW_TILE_TYPE)), 0);
        return;
    }

    int coast = 0;
    uint8_t water = TERRAIN_OCEAN;
    uint16_t land_neighbours = 0;
    if (is_water_type(data_byte(DRAW_TILE_TYPE))) {
        water = data_byte(DRAW_TILE_TYPE);
        land_neighbours = count_land_neighbours();
        coast = 1;
    }
    if (coast && land_neighbours == 0) {
        /* open water */
        draw_terrain_sprite(water, 0);
        if (zoom() != 0)
            return;
        draw_special_resource(1);
        draw_neighbour_edges(0, 1, 1);
        return;
    }

    /* land, or the land under a coast */
    uint8_t type = data_byte(DRAW_TILE_TYPE);
    uint16_t land = type < TERRAIN_ARCTIC ? (type & 7) : type;
    int forested = is_forested(type);
    draw_terrain_sprite(land == TERRAIN_DESERT && forested ? TERRAIN_SPRITE_SCRUB_FOREST : land, 0);
    if (zoom() == 0)
        draw_neighbour_edges(0, coast, 0);
    if (land != TERRAIN_DESERT && is_forested(data_byte(DRAW_TILE_TYPE)))
        draw_phys0_sprite((uint16_t)(SPRITE_FOREST +
                                     side_neighbours(DRAW_TILE_TERRAIN, FORESTS_MAX_ZOOM, has_forest, 0)));
    if (data_byte(DRAW_TILE_FLAG_BITS) & TILE_PLOWED)
        draw_phys0_sprite(SPRITE_PLOWED);
    terrain = data_byte(DRAW_TILE_TERRAIN_BITS);
    if ((terrain & TERRAIN_RAISED) && !coast) {
        uint16_t height = terrain & (TERRAIN_RAISED | TERRAIN_HIGH);
        uint16_t sides = side_neighbours(DRAW_TILE_TERRAIN, HILLS_MAX_ZOOM, has_same_height, height);
        draw_phys0_sprite((uint16_t)(sides + ((terrain & TERRAIN_HIGH) ? SPRITE_MOUNTAINS : SPRITE_HILLS)));
    }
    if ((terrain & TERRAIN_RIVER) && !coast) {
        uint16_t sprite = (terrain & TERRAIN_MAJOR_RIVER) ? SPRITE_MAJOR_RIVER : SPRITE_MINOR_RIVER;
        uint16_t sides = side_neighbours(DRAW_TILE_TERRAIN, RIVERS_MAX_ZOOM, has_any_bits, TERRAIN_RIVER);
        draw_phys0_sprite((uint16_t)(sprite + (sides ? sides : ALL_SIDES)));
    }
    if (zoom() == 0 && !word_at(VIEW_HIDDEN_TERRAIN)) {
        draw_special_resource(1);
        if (has_rumour(word_at(DRAW_TILE_X), word_at(DRAW_TILE_Y)))
            draw_phys0_sprite(SPRITE_RUMOUR);
    }
    if ((data_byte(DRAW_TILE_FLAG_BITS) & (TILE_HAS_SETTLEMENT | TILE_ROAD)) && !coast &&
        !word_at(VIEW_HIDDEN_TERRAIN)) {
        uint16_t roads = neighbour_flags(TILE_HAS_SETTLEMENT | TILE_ROAD, ROADS_MAX_ZOOM);
        if (!roads)
            draw_phys0_sprite(SPRITE_ROAD_ALONE);
        else
            for (int i = 0; i < DIRECTION_COUNT; i++)
                if (roads & (1 << i))
                    draw_phys0_sprite((uint16_t)(SPRITE_ROAD + i));
    }
    if (coast)
        draw_coast(water, rivers);
}

/* ---- beyond the map's edges ----
 * In the resizable screen's map mode the view can be wider or taller than the map (zoomed out):
 * the margins left show the sea that surrounds the world instead of the background pattern. A
 * tile there is drawn as the nearest tile inside the map's edge looks: unexplored where that one
 * is (for the nation drawn for), else its water (ocean, or high seas), else ocean. The tiles are
 * alike, so each kind is drawn once and copied. */

int terrain_beyond_map_shown(void)
{
    return wide_map_mode() && !word_at(VIEW_SMALL) && (word_at(VIEW_MARGIN_X) || word_at(VIEW_MARGIN_Y));
}

/* The tiles of the whole view, the margins included (relative to the map). */
static void view_with_margins(int16_t *left, int16_t *top, int16_t *right, int16_t *bottom)
{
    int16_t tile = (int16_t)zoom_tile_pixels();
    *left = (int16_t)(word_at(VIEW_LEFT) - word_at(VIEW_MARGIN_X));
    *top = (int16_t)(word_at(VIEW_TOP) - word_at(VIEW_MARGIN_Y));
    *right = (int16_t)(*left + (word_at(VIEW_PIXEL_WIDTH) + tile - 1) / tile - 1);
    *bottom = (int16_t)(*top + (word_at(VIEW_PIXEL_HEIGHT) + tile - 1) / tile - 1);
}

void terrain_beyond_map_extent(int16_t *left, int16_t *top, int16_t *right, int16_t *bottom)
{
    if (!terrain_beyond_map_shown() || *right < *left || *bottom < *top)
        return;
    int16_t all_left, all_top, all_right, all_bottom;
    view_with_margins(&all_left, &all_top, &all_right, &all_bottom);
    if (*left == word_at(VIEW_LEFT))
        *left = all_left;
    if (*top == word_at(VIEW_TOP))
        *top = all_top;
    if (*right == word_at(VIEW_RIGHT))
        *right = all_right;
    if (*bottom == word_at(VIEW_BOTTOM))
        *bottom = all_bottom;
}

enum { BEYOND_UNEXPLORED, BEYOND_OCEAN, BEYOND_SEA_LANE, BEYOND_KINDS, BEYOND_MAX_TILE = 16 };

static int beyond_kind(int16_t x, int16_t y)
{
    if (word_at(MAP_LARGE))     /* (its layers hold the drawn area only) */
        return BEYOND_OCEAN;
    int16_t width = word_at(MAP_WIDTH), height = word_at(MAP_HEIGHT);
    int16_t nearest_x = x < 1 ? 1 : x > width - 2 ? (int16_t)(width - 2) : x;
    int16_t nearest_y = y < 1 ? 1 : y > height - 2 ? (int16_t)(height - 2) : y;
    uint16_t at = (uint16_t)(nearest_y * width + nearest_x);
    if (unseen(far_byte(data_far_pointer(MAP_VISIBILITY_LAYER), at)))
        return BEYOND_UNEXPLORED;
    uint8_t type = shown_type(far_byte(data_far_pointer(MAP_TERRAIN_LAYER), at));
    return type == TERRAIN_SEA_LANE ? BEYOND_SEA_LANE : BEYOND_OCEAN;
}

/* The tiles beyond the map's edges that go with the tiles left..right, top..bottom of the view
 * (drawn as they are now), on the background surface. */
static void draw_beyond_map(int16_t left, int16_t top, int16_t right, int16_t bottom)
{
    int16_t first_x = left, first_y = top, last_x = right, last_y = bottom;
    terrain_beyond_map_extent(&first_x, &first_y, &last_x, &last_y);
    if (first_x == left && first_y == top && last_x == right && last_y == bottom)
        return;
    Surface surface = surface_record(DS, BACKGROUND_SURFACE);
    int16_t tile_width = word_at(VIEW_TILE_PIXELS_COPY), tile_height = word_at(VIEW_TILE_PIXELS);
    if (!surface.host || tile_width > BEYOND_MAX_TILE || tile_height > BEYOND_MAX_TILE)
        return;
    uint8_t pictures[BEYOND_KINDS][BEYOND_MAX_TILE * BEYOND_MAX_TILE];
    int drawn[BEYOND_KINDS] = {0};
    uint16_t pixel_x = data_word(DRAW_TILE_PIXEL_X), pixel_y = data_word(DRAW_TILE_PIXEL_Y);
    for (int16_t y = first_y; y <= last_y; y++)
        for (int16_t x = first_x; x <= last_x; x++) {
            if (x >= left && x <= right && y >= top && y <= bottom)
                continue;
            int at_x = (word_at(VIEW_MARGIN_X) + x - word_at(VIEW_LEFT)) * tile_width;
            int at_y = (word_at(VIEW_MARGIN_Y) + y - word_at(VIEW_TOP)) * tile_height;
            int kind = beyond_kind(x, y);
            if (!drawn[kind]) {
                /* drawn once, at the surface's top left (redrawn after), and kept */
                uint8_t kept[BEYOND_MAX_TILE * BEYOND_MAX_TILE];
                for (int row = 0; row < tile_height; row++)
                    memcpy(kept + row * tile_width, surface.host + (int32_t)row * surface.stride, (size_t)tile_width);
                for (int row = 0; row < tile_height; row++)
                    memset(surface.host + (int32_t)row * surface.stride, 0, (size_t)tile_width);
                set_data_word(DRAW_TILE_PIXEL_X, (uint16_t)(tile_width >> 1));
                set_data_word(DRAW_TILE_PIXEL_Y, (uint16_t)(tile_height - 1));
                if (kind == BEYOND_UNEXPLORED)
                    draw_phys0_sprite(SPRITE_UNEXPLORED);
                else
                    draw_terrain_sprite(kind == BEYOND_SEA_LANE ? TERRAIN_SEA_LANE : TERRAIN_OCEAN, 0);
                for (int row = 0; row < tile_height; row++) {
                    memcpy(pictures[kind] + row * tile_width, surface.host + (int32_t)row * surface.stride,
                           (size_t)tile_width);
                    memcpy(surface.host + (int32_t)row * surface.stride, kept + row * tile_width, (size_t)tile_width);
                }
                drawn[kind] = 1;
            }
            /* (clipped to the surface) */
            int columns = tile_width, skip = 0;
            if (at_x < 0)
                skip = -at_x;
            if (at_x + columns > surface.width)
                columns = surface.width - at_x;
            for (int row = 0; row < tile_height && at_y + row < surface.height; row++)
                if (at_y + row >= 0 && columns > skip)
                    memcpy(surface.host + (int32_t)(at_y + row) * surface.stride + at_x + skip,
                           pictures[kind] + row * tile_width + skip, (size_t)(columns - skip));
        }
    set_data_word(DRAW_TILE_PIXEL_X, pixel_x);
    set_data_word(DRAW_TILE_PIXEL_Y, pixel_y);
}

static void set_draw_pointer(uint16_t global, FarPointer pointer)
{
    set_data_word(global, pointer.offset);
    set_data_word((uint16_t)(global + 2), pointer.segment);
}

static void advance_draw_pointer(uint16_t global, uint16_t bytes)
{
    set_data_word(global, (uint16_t)(data_word(global) + bytes));
}

/* Draws the tiles x, y, width x height (clipped to the view; the height argument is left
 * clipped) as the nation sees them (-1: all of them), working out the view first. Tiles on the
 * map's edge, and outside VIEW_SMALL's radius, are drawn unexplored. */
static void draw_terrain(int16_t x, int16_t y, int16_t width, int16_t nation, int16_t height)
{
    set_data_byte(DRAW_VISIBILITY_MASK, nation >= 0 ? (uint8_t)(1u << ((nation + 4) & 31)) : 0);
    call_far_function(map_view_layout, 0);
    if (word_at(VIEW_RIGHT) < x || word_at(VIEW_BOTTOM) < y)
        return;
    int16_t right = (int16_t)(width + x - 1), bottom = (int16_t)(height + y - 1);
    if (right > word_at(VIEW_RIGHT))
        right = word_at(VIEW_RIGHT);
    if (x < word_at(VIEW_LEFT))
        x = word_at(VIEW_LEFT);
    if (bottom > word_at(VIEW_BOTTOM))
        bottom = word_at(VIEW_BOTTOM);
    if (y < word_at(VIEW_TOP))
        y = word_at(VIEW_TOP);
    set_arg_far(1, (uint16_t)(bottom - y + 1));
    int16_t column = (int16_t)(x - word_at(VIEW_LEFT)), row = (int16_t)(y - word_at(VIEW_TOP));

    /* the first tile's bytes in the layers, and a row's length */
    FarPointer terrain, flags, visibility;
    uint16_t stride;
    if (word_at(MAP_LARGE)) {
        /* the layers hold the drawn area only (from VIEW_DRAW_LEFT/TOP) */
        uint16_t first = (uint16_t)((row + 1) * row_length() + column + 1);
        terrain = far_pointer_add(data_far_pointer(MAP_TERRAIN_LAYER), first);
        flags = far_pointer_add(data_far_pointer(MAP_FLAGS_LAYER), first);
        visibility = far_pointer_add(data_far_pointer(MAP_VISIBILITY_LAYER), first);
        stride = (uint16_t)row_length();
    } else {
        /* the whole map, from the first tile inside its edge */
        int16_t first_x = x < 1 ? 1 : x, first_y = y < 1 ? 1 : y;
        uint16_t first = (uint16_t)(first_y * word_at(MAP_WIDTH) + first_x);
        terrain = far_pointer_add(data_far_pointer(MAP_TERRAIN_LAYER), first);
        flags = far_pointer_add(data_far_pointer(MAP_FLAGS_LAYER), first);
        visibility = far_pointer_add(data_far_pointer(MAP_VISIBILITY_LAYER), first);
        stride = data_word(MAP_WIDTH);
    }

    int16_t tile_width = word_at(VIEW_TILE_PIXELS_COPY), tile_height = word_at(VIEW_TILE_PIXELS);
    int16_t distance_y = 0;
    set_data_word(DRAW_TILE_PIXEL_Y, (uint16_t)((word_at(VIEW_MARGIN_Y) + row + 1) * tile_height - 1));
    for (int16_t ty = y; ty <= bottom; ty++) {
        set_data_word(DRAW_TILE_Y, (uint16_t)ty);
        set_draw_pointer(DRAW_TILE_TERRAIN, terrain);
        set_draw_pointer(DRAW_TILE_FLAGS, flags);
        set_draw_pointer(DRAW_TILE_VISIBILITY, visibility);
        int inner_row = ty > 0 && ty < word_at(MAP_HEIGHT) - 1;
        if (word_at(VIEW_SMALL))
            distance_y = absolute((int16_t)(ty - word_at(VIEW_CENTRE_Y)));
        set_data_word(DRAW_TILE_PARITY, 0);
        set_data_word(DRAW_TILE_PIXEL_X,
                      (uint16_t)((word_at(VIEW_MARGIN_X) + column) * tile_width + (tile_width >> 1)));
        for (int16_t tx = x; tx <= right; tx++) {
            set_data_word(DRAW_TILE_X, (uint16_t)tx);
            int inner = inner_row && tx > 0 && tx < word_at(MAP_WIDTH) - 1;
            int hidden = !inner;
            if (word_at(VIEW_SMALL))
                hidden |= !call_far_function(map_offset_within_radius, 3,
                                             (uint16_t)absolute((int16_t)(tx - word_at(VIEW_CENTRE_X))),
                                             (uint16_t)distance_y, data_word(VIEW_SMALL));
            draw_terrain_tile(hidden);
            set_data_word(DRAW_TILE_PIXEL_X, (uint16_t)(word_at(DRAW_TILE_PIXEL_X) + word_at(VIEW_TILE_PIXELS_COPY)));
            if (inner) {
                advance_draw_pointer(DRAW_TILE_TERRAIN, 1);
                advance_draw_pointer(DRAW_TILE_FLAGS, 1);
                advance_draw_pointer(DRAW_TILE_VISIBILITY, 1);
            }
            set_data_byte(DRAW_TILE_PARITY, data_byte(DRAW_TILE_PARITY) ^ 1);
        }
        set_data_word(DRAW_TILE_PIXEL_Y, (uint16_t)(word_at(DRAW_TILE_PIXEL_Y) + word_at(VIEW_TILE_PIXELS)));
        if (inner_row) {
            terrain.offset = (uint16_t)(terrain.offset + stride);
            flags.offset = (uint16_t)(flags.offset + stride);
            visibility.offset = (uint16_t)(visibility.offset + stride);
        }
    }
    if (terrain_beyond_map_shown())
        draw_beyond_map(x, y, right, bottom);
}

LIFTED_FAR_POPPING(map_view_draw_terrain, 4) /* void (int x: AX, int y: DX, int width: BX, int nation, int height) */
{
    uint64_t profile = plat_profile_start();
    if (zoom_is_fine() && !zoom_full_size())
        zoom_draw_terrain_reduced(draw_terrain, (int16_t)AX, (int16_t)DX, (int16_t)BX, (int16_t)arg_far(0),
                                  (int16_t)arg_far(1));
    else
        draw_terrain((int16_t)AX, (int16_t)DX, (int16_t)BX, (int16_t)arg_far(0), (int16_t)arg_far(1));
    plat_profile_stop("map_view_draw_terrain", profile);
    /* (the functions called may have set these) */
    lift_result_byte = 0;
    lift_result_long = 0;
    return_nothing();
}

/* ---- the drawing steps, as the original map_view_draw_terrain calls them ----
 *
 * The replacement above does not call them (it uses the helpers directly); the original does, so
 * they are checked when it runs (RECOL_ORIGINAL=map_view_draw_terrain: tests/verify_map_tiles.py).
 * Their frames are the originals' sizes. Near functions: AX, DX and the stack as noted. */

static void tile_frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
}
static void tile_frame_leave(void)
{
    SP = BP;
    BP = POP();
}
static void tile_result(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}
static void tile_no_result(void)
{
    lift_result_long = 0;
    lift_result_byte = 0;
    return_nothing();
}

LIFTED_NEAR(map_tile_orthogonal_neighbours_with_flags) /* int (int flags in AX, int max_zoom in DX) */
{
    uint16_t flags = AX;
    int16_t max_zoom = (int16_t)DX;
    tile_frame_enter(2);
    PUSH(AX);
    PUSH(SI);
    uint16_t found = side_neighbours(DRAW_TILE_FLAGS, max_zoom, has_any_bits, flags);
    SI = POP();
    tile_frame_leave();
    tile_result(found);
}

LIFTED_NEAR(map_tile_neighbours_with_terrain_bits) /* int (int bits in AX, int max_zoom in DX) */
{
    uint16_t bits = AX;
    int16_t max_zoom = (int16_t)DX;
    tile_frame_enter(2);
    PUSH(AX);
    PUSH(SI);
    uint16_t found = side_neighbours(DRAW_TILE_TERRAIN, max_zoom, has_any_bits, bits);
    SI = POP();
    tile_frame_leave();
    tile_result(found);
}

LIFTED_NEAR(map_tile_neighbours_with_raised_terrain) /* int (int height bits in AX, int max_zoom in DX) */
{
    uint16_t bits = AX;
    int16_t max_zoom = (int16_t)DX;
    tile_frame_enter(4);
    PUSH(AX);
    PUSH(SI);
    uint16_t found = side_neighbours(DRAW_TILE_TERRAIN, max_zoom, has_same_height, bits);
    SI = POP();
    tile_frame_leave();
    tile_result(found);
}

LIFTED_NEAR(map_tile_forest_at_offset) /* int (int unused, int offset) */
{
    uint16_t offset = arg_near(1);
    tile_frame_enter(4);
    PUSH(SI);
    uint16_t forest = has_forest(layer_byte(DRAW_TILE_TERRAIN, offset), 0) ? 1 : 0;
    SI = POP();
    tile_frame_leave();
    tile_result(forest);
}

LIFTED_NEAR(map_tile_forest_neighbours) /* int (int max_zoom in DX) */
{
    int16_t max_zoom = (int16_t)DX;
    tile_frame_enter(2);
    PUSH(AX);
    uint16_t found = side_neighbours(DRAW_TILE_TERRAIN, max_zoom, has_forest, 0);
    tile_frame_leave();
    tile_result(found);
}

LIFTED_NEAR(map_tile_neighbour_flags_mask) /* int (int flags in AX, int max_zoom in DX) */
{
    uint8_t flags = (uint8_t)AX;
    int16_t max_zoom = (int16_t)DX;
    tile_frame_enter(0xa);
    PUSH(AX);
    PUSH(SI);
    uint16_t found = neighbour_flags(flags, max_zoom);
    SI = POP();
    tile_frame_leave();
    tile_result(found);
}

LIFTED_NEAR(map_tile_count_land_neighbours) /* int (void) */
{
    tile_frame_enter(0x10);
    PUSH(SI);
    uint16_t count = count_land_neighbours();
    SI = POP();
    tile_frame_leave();
    tile_result(count);
}

LIFTED_NEAR(map_tile_draw_phys0_sprite) /* void (int sprite in AX) */
{
    uint16_t sprite = AX;
    tile_frame_enter(4);
    draw_phys0_sprite(sprite);
    tile_frame_leave();
    tile_no_result();
}

/* A PHYS0 sprite on the tile, only where nothing is drawn yet. */
LIFTED_NEAR(map_tile_draw_phys0_sprite_behind) /* void (int sprite in AX) */
{
    uint16_t sprite = AX;
    tile_frame_enter(4);
    FarPointer sheet = data_far_pointer(PHYS0_SPRITES);
    int16_t x = word_at(DRAW_TILE_PIXEL_X), y = word_at(DRAW_TILE_PIXEL_Y);
    AX = sprite;
    BX = BACKGROUND_SURFACE;
    if (word_at(VIEW_SPRITE_SCALE) >= FULL_SIZE) {
        DX = (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_X) + x - SPRITE_CENTRE_X);
        call_far_function_popping(sprite_draw_behind, 3,
                                  (uint16_t)(data_byte(DRAW_SPRITE_OFFSET_Y) + y - SPRITE_BOTTOM_Y), sheet.offset,
                                  sheet.segment);
    } else {
        DX = (uint16_t)x;
        call_far_function_popping(sprite_draw_scaled_behind, 4, data_word(VIEW_SPRITE_SCALE), (uint16_t)y,
                                  sheet.offset, sheet.segment);
    }
    tile_frame_leave();
    tile_no_result();
}

LIFTED_NEAR(map_tile_draw_terrain_sprite) /* void (int sprite in AX) */
{
    uint16_t sprite = AX;
    tile_frame_enter(4);
    draw_terrain_sprite(sprite, 0);
    tile_frame_leave();
    tile_no_result();
}

LIFTED_NEAR(map_tile_draw_terrain_sprite_behind) /* void (int sprite in AX) */
{
    uint16_t sprite = AX;
    tile_frame_enter(4);
    draw_terrain_sprite(sprite, 1);
    tile_frame_leave();
    tile_no_result();
}

LIFTED_NEAR(map_tile_draw_neighbour_edges) /* void (int tile_hidden, int tile_is_water, int water_edges) */
{
    int tile_hidden = arg_near(0) != 0, tile_is_water = arg_near(1) != 0, water_edges = arg_near(2) != 0;
    tile_frame_enter(0x2c);
    PUSH(SI);
    draw_neighbour_edges(tile_hidden, tile_is_water, water_edges);
    SI = POP();
    tile_frame_leave();
    tile_no_result();
}

LIFTED_NEAR(map_view_draw_terrain_tile) /* void (int hidden in AX) */
{
    int hidden = AX != 0;
    tile_frame_enter(0x24);
    PUSH(AX);
    PUSH(SI);
    draw_terrain_tile(hidden);
    SI = POP();
    tile_frame_leave();
    tile_no_result();
}
