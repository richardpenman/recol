/* Making the New World (overlay 20): the land masses, the terrain by latitude and climate, hills,
 * mountains, lakes, forests, rivers, the sea lanes and the arctic rows; the regions (land masses
 * and seas, labelled); where the Europeans arrive; the coarse grids path finding uses; what each
 * tile is worth to a colony; the native villages and their braves.
 *
 * The map is made in the layers through the surface records over them (map_generate works on the
 * terrain layer, keeps marks in the flags layer and draws each walk in the visibility layer, used
 * as scratch). The walks and lakes take random steps: every random number is drawn in the
 * original's order, so that a seed makes the same world. The voyage from Europe is shown between
 * the steps (voyage_step).
 *
 * All are checked against the originals, map_generate as a whole (the world it makes, every byte). */
#include "frame.h"

/* The four orthogonal directions (north, east, south, west): signed bytes. */
static inline int8_t orthogonal_dx(int d) { return (int8_t)data_byte((uint16_t)(ORTHOGONAL_DX + d)); }
static inline int8_t orthogonal_dy(int d) { return (int8_t)data_byte((uint16_t)(ORTHOGONAL_DY + d)); }
static inline int8_t colony_tile_dx(int i) { return (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + i)); }
static inline int8_t colony_tile_dy(int i) { return (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + i)); }

/* Land is made strictly inside MAPGEN_LEFT ... MAPGEN_BOTTOM (signed bytes). */
static int inside_land_bounds(int16_t x, int16_t y)
{
    return (int8_t)data_byte(MAPGEN_LEFT) < x && (int8_t)data_byte(MAPGEN_RIGHT) > x &&
           (int8_t)data_byte(MAPGEN_TOP) < y && (int8_t)data_byte(MAPGEN_BOTTOM) > y;
}

/* ---- the regions ---- */

/* The regions labelled: the water tiles first, then the land, each connected group of inner tiles
 * (orthogonally and diagonally) gets a label. A scan from right to left, top to bottom gives each
 * tile its right neighbour's label or those of the three above, merging labels when they meet
 * (labels and their tile counts in the sprite arena, used as scratch: counts at its start, labels
 * 0x8000 bytes on); land on the top and bottom rows takes labels from 17 on. Then the labels are
 * numbered again from 1 as they come, up to 15 (region 15 takes the rest: a bit per class in the
 * result), into the occupation layer's low 4 bits (the high ones cleared). The counts of the
 * first 16 land labels go to REGION_TILE_COUNTS. */
static uint16_t label_offset(uint16_t base, int16_t index) { return (uint16_t)(base + (uint16_t)(index << 1)); }

static void label_regions_body(void)
{
    uint16_t overflow = 0;
    FarPointer counts = data_far_pointer(SPRITE_ARENA);
    uint16_t labels = (uint16_t)(counts.offset + 0x8000);
    uint16_t segment = counts.segment;
#define COUNT(n) ((int16_t)RW(segment, label_offset(counts.offset, (n))))
#define SET_COUNT(n, v) WW(segment, label_offset(counts.offset, (n)), (uint16_t)(v))
#define LABEL(i) ((int16_t)RW(segment, label_offset(labels, (i))))
#define SET_LABEL(i, v) WW(segment, label_offset(labels, (i)), (uint16_t)(v))
    surface_clear(OCCUPATION_LAYER_SURFACE, 0);
    for (int16_t water = 1; water >= 0; water--) {
        CALLF(crt_far_memset, counts.offset, counts.segment, 0, 0x8000);
        CALLF(crt_far_memset, labels, segment, 0, (uint16_t)(data_word(MAP_HEIGHT) * data_word(MAP_WIDTH) * 2));
        int16_t next = 0, current = 0, run = 0;
        for (int16_t y = 1; map_height() - 1 > y; y++) {
            for (int16_t x = (int16_t)(map_width() - 2); x >= 1; x--) {
                if (!inner_tile(x, y) || (int16_t)CALLF(map_is_water, U16(x), U16(y)) != water) {
                    run = 0;
                    current = 0;
                    continue;
                }
                for (int16_t e = -1; e <= 1; e++) {
                    int16_t above = LABEL((int16_t)((y - 1) * map_width() + x + e));
                    if (above == 0)
                        continue;
                    if (current != 0 && above != current) {
                        /* two labels meet: the higher one becomes the lower one */
                        int16_t high = above >= current ? above : current;
                        int16_t low = above <= current ? above : current;
                        int16_t moved = COUNT(high);
                        SET_COUNT(low, COUNT(low) + moved);
                        SET_COUNT(high, 0);
                        for (int16_t row = 1; row <= y; row++)
                            for (int16_t col = 1; col <= map_width(); col++) {
                                int16_t i = (int16_t)(map_width() * row + col);
                                if (LABEL(i) == high)
                                    SET_LABEL(i, low);
                            }
                        above = low;
                    }
                    current = above;
                }
                if (current == 0) {
                    if (run == 0) {
                        next = 0;
                        if ((y == 1 || map_height() - y == 2) && water == 0)
                            next = 0x10;
                        do
                            next++;
                        while (COUNT(next) != 0 && next < 0x4002);
                        if (next >= 0x4000) {
                            next = 0x3fff;
                            CALLF(crt_printf, REGION_LABELS_FULL_TEXT);
                            CALLF0(key_read);
                        }
                    }
                    current = next;
                }
                SET_LABEL((int16_t)(map_width() * y + x), current);
                SET_COUNT(current, COUNT(current) + 1);
                run = 1;
            }
            show_voyage();
        }
        /* the labels numbered again, into the occupation layer */
        uint16_t label = labels;
        FarPointer occupation = data_far_pointer(MAP_OCCUPATION_LAYER);
        for (int16_t y = 0; map_height() > y; y++) {
            for (int16_t x = 0; x < map_width(); x++, label += 2, occupation.offset++) {
                uint16_t value = RW(segment, label);
                if (value == 0)
                    continue;
                if (value > 0xf) {
                    int16_t count = COUNT((int16_t)value);
                    if (count > 0) {
                        int16_t free = 0;
                        do
                            free++;
                        while (COUNT(free) != 0);
                        if (free > 0xf) {
                            overflow |= (uint16_t)(1 << water);
                            WW(segment, label, 0xf);
                        } else {
                            SET_COUNT(free, COUNT((int16_t)value));
                            SET_COUNT((int16_t)value, -free);
                            WW(segment, label, U16(free));
                        }
                    } else
                        WW(segment, label, U16(-count));
                }
                set_far_byte(occupation, 0, (uint8_t)RW(segment, label));
            }
            show_voyage();
        }
    }
    for (int i = 0; i < 16; i++)
        set_data_word((uint16_t)(REGION_TILE_COUNTS + 2 * i), U16(COUNT(i)));
#undef COUNT
#undef SET_COUNT
#undef LABEL
#undef SET_LABEL
    CALLF0(sprite_arena_reload);
    result_word(overflow);
}

LIFTED_FAR(map_label_regions) /* int (void): a bit per class (1 land, 2 water) whose labels ran out */
{
    frame_enter(0x2e);
    PUSH(SI);
    label_regions_body();
    SI = POP();
    frame_leave();
}

/* ---- the coarse grids of path finding ---- */

/* In the 2 x 2 tiles from (x, y) (column by column), the first of the class (water or land) and,
 * for water, of region 1 (the high seas): its position to *x_out, *y_out (near pointers); the
 * region of the last tile of the class looked at (-1: none). */
LIFTED_NEAR_POPPING(path_grid_cell_tile, 4) /* int (int x in AX, int y in DX, int *x_out in BX;
                                              int water, int *y_out) */
{
    int16_t x0 = (int16_t)AX, y0 = (int16_t)DX;
    uint16_t x_out = BX;
    frame_enter(0xa);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    int16_t water = near_int(0);
    uint16_t y_out = RW(SS, (uint16_t)(BP + 6));
    int16_t region = -1;
    int found = 0;
    for (int16_t x = x0; x0 + 1 >= x && !found; x++)
        for (int16_t y = y0; y0 + 1 >= y && !found; y++) {
            if ((int16_t)CALLF(map_is_water, U16(x), U16(y)) != water)
                continue;
            region = region_at(x, y);
            if (water == 0 || region == 1) {
                set_data_word(x_out, U16(x));
                set_data_word(y_out, U16(y));
                found = 1;
            }
        }
    SI = POP();
    DI = POP();
    frame_leave();
    result_word(U16(region));
}

/* The coarse grids, for land and for water: a cell per 4 x 4 tiles (15 columns of 18), a bit per
 * direction (DIRECTION_DX's order) to the neighbouring cell (looked at north, north-east, east and
 * south-east; the neighbour gets the opposite bit) when a tile of the same region in
 * each is reached in under 8 steps (path_local_distance, every step costing 1); then the land
 * regions' tiles counted (REGION_TILE_COUNTS) and their farmland (REGION_FARMLAND_COUNTS: plains,
 * grassland, prairie, savannah, forested or not). */
static void build_coarse_grid_body(void)
{
    enum { CELL_X = 0x18, CELL_Y = 0x1a, NEIGHBOUR_X = 0x1c, NEIGHBOUR_Y = 0x1e };
    set_data_word(PATH_FLAT_COST, 1);
    for (int16_t sea = 0; sea < 2; sea++) {
        uint16_t grid = sea ? PATH_SEA_GRID : PATH_LAND_GRID;
        int16_t water = sea ? 1 : 0;
        CALLF(crt_memset, grid, 0, 0x10e);
        int16_t column = 0, column_offset = 0;
        for (int16_t tile_x = 1; tile_x < 0x3d; tile_x += 4, column++, column_offset += 0x12) {
            int16_t row = 0;
            for (int16_t tile_y = 1; tile_y < 0x49; tile_y += 4, row++) {
                AX = U16(tile_x);
                DX = U16(tile_y);
                BX = local_address(CELL_X);
                int16_t region = (int16_t)call_near_function_popping(path_grid_cell_tile, 2, U16(water), local_address(CELL_Y));
                if (region < 0)
                    continue;
                for (int d = 0; d < 4; d++) {
                    int16_t ny = (int16_t)(direction_dy(d) * 4 + tile_y);
                    int16_t nx = (int16_t)(direction_dx(d) * 4 + tile_x);
                    if (!inner_tile(nx, ny))
                        continue;
                    AX = U16(nx);
                    DX = U16(ny);
                    BX = local_address(NEIGHBOUR_X);
                    if ((int16_t)call_near_function_popping(path_grid_cell_tile, 2, U16(water), local_address(NEIGHBOUR_Y)) != region)
                        continue;
                    AX = local_word(CELL_X);
                    DX = local_word(CELL_Y);
                    BX = local_word(NEIGHBOUR_X);
                    int16_t distance = (int16_t)call_far_function_popping(path_local_distance, 3, 9, U16(water), local_word(NEIGHBOUR_Y));
                    if (distance <= 0 || distance >= 8)
                        continue;
                    uint16_t cell = (uint16_t)(grid + row + column_offset);
                    set_data_byte(cell, (uint8_t)(data_byte(cell) | 1 << d));
                    int16_t ncolumn = (int16_t)(direction_dx(d) + column), nrow = (int16_t)(direction_dy(d) + row);
                    if (ncolumn >= 0 && nrow >= 0 && ncolumn < 0xf && nrow < 0x12) {
                        uint16_t other = (uint16_t)(grid + ncolumn * 0x12 + nrow);
                        set_data_byte(other, (uint8_t)(data_byte(other) | 1 << ((d + 4) & 7)));
                    }
                }
            }
            show_voyage();
        }
    }
    set_data_word(PATH_FLAT_COST, 0);
    for (int i = 0; i < 16; i++) {
        set_data_word((uint16_t)(REGION_FARMLAND_COUNTS + 2 * i), 0);
        set_data_word((uint16_t)(REGION_TILE_COUNTS + 2 * i), 0);
    }
    /* (the rows up to the height: the last one is off the map) */
    for (int16_t y = 0; map_height() >= y; y++) {
        for (int16_t x = (int16_t)(map_width() - 1); x >= 0; x--) {
            if (!inner_tile(x, y))
                continue;
            int16_t type = terrain_type_at(x, y);
            int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
            if (region < 0)
                continue;
            if (type < TERRAIN_ARCTIC && (type & 7) >= 2 && (type & 7) <= 5) {
                uint16_t farmland = (uint16_t)(REGION_FARMLAND_COUNTS + 2 * region);
                set_data_word(farmland, (uint16_t)(data_word(farmland) + 1));
            }
            uint16_t tiles = (uint16_t)(REGION_TILE_COUNTS + 2 * region);
            set_data_word(tiles, (uint16_t)(data_word(tiles) + 1));
        }
        show_voyage();
    }
}

LIFTED_FAR(path_build_coarse_grid) /* void (void) */
{
    frame_enter(0x22);
    PUSH(DI);
    PUSH(SI);
    build_coarse_grid_body();
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* ---- what the tiles are worth ---- */

/* What a colony on each land tile would be worth, 0 to 15, kept in the visibility layer (as
 * scratch): its 20 tiles and itself, weighted (the nearest most), each by its special resource's
 * worth (RESOURCE_TILE_VALUES), or for ocean by the land around it, or by the terrain type's
 * (TERRAIN_TYPES' byte 5), plus 1 with a river; halved away from the high seas, nothing on
 * mountains, halved on hills. */
static int16_t site_tile_value(int16_t x, int16_t y, int i)
{
    int16_t type = terrain_type_at(x, y);
    int16_t resource = (int16_t)CALLF(map_special_resource, U16(x), U16(y));
    int16_t value;
    if (resource != -1)
        value = data_byte((uint16_t)(RESOURCE_TILE_VALUES + resource));
    else if (type == TERRAIN_OCEAN) {
        value = 2;
        for (int d = 0; d < 8; d++)
            if (!water_tile((int16_t)(direction_dx(d) + x), (int16_t)(direction_dy(d) + y)))
                value += 2;
        value >>= 2;
    } else
        value = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_SITE_VALUE));
    if ((uint8_t)CALLF(map_terrain, U16(x), U16(y)) & TERRAIN_RIVER)
        value++;
    int16_t weight = 2;
    if (i < 4) {
        weight = 5;
        if (type == TERRAIN_OCEAN)
            value = (int16_t)((value + 1) >> 1);
    }
    if (i < 8)
        weight += 2;
    if (i < 12)
        weight++;
    if (i < 20)
        weight++;
    if (i == 20)
        weight = 4;
    return (int16_t)((int16_t)(weight * value) >> 1);
}

static void site_values_body(void)
{
    for (int16_t y = 0; map_height() > y; y++) {
        for (int16_t x = 0; map_width() > x; x++) {
            int16_t sum = 0;
            if (inner_tile(x, y) && !water_tile(x, y))
                for (int i = 0; i <= COLONY_TILES; i++) {
                    int16_t ny = (int16_t)(colony_tile_dy(i) + y), nx = (int16_t)(colony_tile_dx(i) + x);
                    if (inner_tile(nx, ny))
                        sum = (int16_t)(sum + site_tile_value(nx, ny, i));
                }
            int coast = CALLF(tile_next_to_water, U16(x), U16(y)) != 0;
            if (coast && region_at((int16_t)data_word(WATER_NEIGHBOUR_X), (int16_t)data_word(WATER_NEIGHBOUR_Y)) != 1)
                coast = 0;
            if (!coast)
                sum >>= 1;
            if (terrain_type_at(x, y) == TERRAIN_MOUNTAINS)
                sum = 0;
            if (terrain_type_at(x, y) == TERRAIN_HILLS)
                sum >>= 1;
            uint16_t value = CALLF(clamp, U16(sum / 10), 0, 15);
            FarPointer tile = layer_byte(map_visibility_pointer, x, y);
            set_far_byte(tile, 0, (uint8_t)value);
        }
        show_voyage();
    }
}

LIFTED_FAR(map_compute_site_values) /* void (void) */
{
    frame_enter(0x14);
    PUSH(DI);
    PUSH(SI);
    site_values_body();
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* ---- land masses ---- */

/* Land plotted in the scratch layer at the tile and those east and south of it (not on the top row
 * or left column). */
LIFTED_NEAR(map_generate_plot_land) /* void (int x, int y) */
{
    PUSH(BP);
    BP = SP;
    int16_t x = near_int(0), y = near_int(1);
    if (x != 0 && y != 0 && x < map_width() && y < map_height()) {
        surface_put(MAPGEN_SCRATCH_SURFACE, x, y, 1);
        if (map_width() - 1 > x)
            surface_put(MAPGEN_SCRATCH_SURFACE, (int16_t)(x + 1), y, 1);
        if (map_height() - 1 > y)
            surface_put(MAPGEN_SCRATCH_SURFACE, x, (int16_t)(y + 1), 1);
    }
    show_voyage();
    frame_leave();
    result_none();
}

/* The walks: random steps from (x, y) while inside the bounds (the arguments are moved in place, as
 * the original does). */
static void plot_land(int16_t x, int16_t y) { call_near_function(map_generate_plot_land, 2, U16(x), U16(y)); }
static void move_by_direction(int d)
{
    WW(SS, (uint16_t)(BP + 6), (uint16_t)(frame_int(0) + direction_dx(d)));
    WW(SS, (uint16_t)(BP + 8), (uint16_t)(frame_int(1) + direction_dy(d)));
}

/* 3 to 66 diagonal steps, plotting land. */
LIFTED_FAR(map_generate_walk_diagonal) /* void (int x, int y) */
{
    frame_enter(6);
    int16_t steps = (int16_t)(random_number(1, 0x40) + 2);
    while (steps-- != 0 && inside_land_bounds(frame_int(0), frame_int(1))) {
        plot_land(frame_int(0), frame_int(1));
        move_by_direction(random_number(1, 4) * 2 - 1);
    }
    show_voyage();
    frame_leave();
    result_none();
}

/* 3 to 50 diagonal steps, plotting land and, a chance in 4 each, at the four diagonal neighbours. */
LIFTED_FAR(map_generate_walk_wide) /* void (int x, int y) */
{
    frame_enter(6);
    int16_t steps = (int16_t)(random_number(1, 0x30) + 2);
    while (steps-- != 0 && inside_land_bounds(frame_int(0), frame_int(1))) {
        int16_t x = frame_int(0), y = frame_int(1);
        plot_land(x, y);
        if (random_number(1, 4) == 1)
            plot_land((int16_t)(x + 1), (int16_t)(y + 1));
        if (random_number(1, 4) == 1)
            plot_land((int16_t)(x - 1), (int16_t)(y + 1));
        if (random_number(1, 4) == 1)
            plot_land((int16_t)(x + 1), (int16_t)(y - 1));
        if (random_number(1, 4) == 1)
            plot_land((int16_t)(x - 1), (int16_t)(y - 1));
        move_by_direction(random_number(1, 4) * 2 - 1);
    }
    show_voyage();
    frame_leave();
    result_none();
}

/* 3 to 18 orthogonal steps, a tile of land each (an island). */
LIFTED_FAR(map_generate_walk_narrow) /* void (int x, int y) */
{
    frame_enter(6);
    int16_t steps = (int16_t)(random_number(1, 0x10) + 2);
    while (steps-- != 0 && inside_land_bounds(frame_int(0), frame_int(1))) {
        surface_put(MAPGEN_SCRATCH_SURFACE, frame_int(0), frame_int(1), 1);
        move_by_direction((random_number(1, 4) - 1) * 2);
    }
    show_voyage();
    frame_leave();
    result_none();
}

/* A land mass: walks from a random place (an island: away from the land made so far, one to three
 * narrow walks; otherwise a wide walk with Land Form 2, a diagonal one below), drawn in the scratch
 * layer, then added to the flags layer (which counts the walks over each tile) and the land count. */
static void add_landmass_body(void)
{
    int island = frame_arg(0) != 0;
    surface_clear(MAPGEN_SCRATCH_SURFACE, 0);
    int16_t x, y;
    do {
        x = (int16_t)(random_number(1, (int16_t)(map_width() - 0x10)) + 7);
        y = (int16_t)(random_number(1, (int16_t)(map_height() - 8)) + 3);
    } while (island && surface_pixel(FLAGS_LAYER_SURFACE, x, y) != 0);
    if (island) {
        int16_t walks = random_number(1, 10);
        CALLF(map_generate_walk_narrow, U16(x), U16(y));
        if (walks >= 7)
            CALLF(map_generate_walk_narrow, U16(x), U16(y));
        if (walks >= 8)
            CALLF(map_generate_walk_narrow, U16(x), U16(y));
    } else if (world_option(WORLD_LAND_FORM) >= 2)
        CALLF(map_generate_walk_wide, U16(x), U16(y));
    else
        CALLF(map_generate_walk_diagonal, U16(x), U16(y));
    FarPointer scratch = data_far_pointer(MAP_VISIBILITY_LAYER);
    FarPointer flags = data_far_pointer(MAP_FLAGS_LAYER);
    for (y = 0; map_height() > y; y++)
        for (x = 0; map_width() > x; x++) {
            uint8_t land = far_byte(scratch, 0);
            scratch.offset++;
            if (land) {
                set_far_byte(flags, 0, (uint8_t)(far_byte(flags, 0) + 1));
                set_data_word(MAPGEN_LAND_TILES, (uint16_t)(data_word(MAPGEN_LAND_TILES) + 1));
            }
            flags.offset++;
        }
    show_voyage();
}

LIFTED_FAR(map_generate_add_landmass) /* void (int island) */
{
    frame_enter(0x12);
    add_landmass_body();
    frame_leave();
    result_none();
}

/* A lake on an inner tile with no ocean diagonally next to it: whether made. */
LIFTED_FAR(map_generate_try_lake) /* int (int x, int y) */
{
    PUSH(BP);
    BP = SP;
    int16_t x = frame_int(0), y = frame_int(1);
    uint16_t made = 0;
    if (inner_tile(x, y) &&
        surface_pixel(TERRAIN_LAYER_SURFACE, (int16_t)(x - 1), (int16_t)(y - 1)) != TERRAIN_OCEAN &&
        surface_pixel(TERRAIN_LAYER_SURFACE, (int16_t)(x - 1), (int16_t)(y + 1)) != TERRAIN_OCEAN &&
        surface_pixel(TERRAIN_LAYER_SURFACE, (int16_t)(x + 1), (int16_t)(y - 1)) != TERRAIN_OCEAN &&
        surface_pixel(TERRAIN_LAYER_SURFACE, (int16_t)(x + 1), (int16_t)(y + 1)) != TERRAIN_OCEAN) {
        surface_put(TERRAIN_LAYER_SURFACE, x, y, TERRAIN_OCEAN);
        made = 1;
    }
    frame_leave();
    result_word(made);
}

/* ---- rivers ---- */

/* Rivers, until (Climate + Land Mass + 2) * 8 are made or after 512 tries. A try starts on a random
 * land tile without hills (looked up in a copy of the terrain kept in the visibility layer) and
 * flows on, turning now and then (a chance in 3, towards one side, switching), until it reaches
 * water or a river (it joins), or leaves the inner map, or meets hills: a river of fewer than 3
 * tiles, or one that ends without reaching water or a river, is undone (the terrain copied back).
 * Where it reached water, it may become a major river from its mouth up (more likely with a wet
 * climate). The tiles around its source become forest, a chance in 2 each. */
static void rivers_body(void)
{
    int16_t made = 0, tries = 0;
    do {
        FarPointer terrain = data_far_pointer(MAP_TERRAIN_LAYER), copy = data_far_pointer(MAP_VISIBILITY_LAYER);
        CALLF(crt_far_memcpy, copy.offset, copy.segment, terrain.offset, terrain.segment, data_word(MAP_LAYER_BYTES));
        tries++;
        int16_t length = 0;
        int16_t x, y;
        uint16_t pixel;
        do {
            x = random_number(1, (int16_t)(map_width() - 2));
            y = random_number(1, (int16_t)(map_height() - 2));
            pixel = surface_pixel(MAPGEN_SCRATCH_SURFACE, x, y);
        } while ((pixel & TERRAIN_RAISED) || water_tile(x, y));
        int16_t source_x = x, source_y = y;
        int16_t heading = (int16_t)(random_number(0, 3) * 2);
        int16_t side = random_number(0, 1);
        int16_t mouth_x = 0, mouth_y = 0;
        int reached;
        for (;;) {
            pixel |= TERRAIN_RIVER;
            surface_put(TERRAIN_LAYER_SURFACE, x, y, pixel);
            length++;
            reached = 0;
            for (int d = 0; !reached && d < 4; d++) {
                int16_t ny = (int16_t)(orthogonal_dy(d) + y), nx = (int16_t)(orthogonal_dx(d) + x);
                if (water_tile(nx, ny) || (surface_pixel(MAPGEN_SCRATCH_SURFACE, nx, ny) & TERRAIN_RIVER)) {
                    reached = 1;
                    pixel = surface_pixel(TERRAIN_LAYER_SURFACE, nx, ny);
                    pixel |= TERRAIN_RIVER;
                    surface_put(TERRAIN_LAYER_SURFACE, nx, ny, pixel);
                    mouth_x = x;
                    mouth_y = y;
                }
            }
            int16_t chance = random_number(0, 0x63), turn;
            if (chance < 0x3c)
                turn = heading;
            else {
                if (chance > 0x5f)
                    side = side == 0;
                turn = (int16_t)((side ? heading + 2 : heading + 6) % 8);
                side = side == 0;
            }
            heading = turn;
            y = (int16_t)(y + direction_dy(turn));
            x = (int16_t)(x + direction_dx(turn));
            pixel = surface_pixel(MAPGEN_SCRATCH_SURFACE, x, y);
            if (!reached && inner_tile(x, y) && !(pixel & TERRAIN_RIVER) && !(pixel & TERRAIN_RAISED))
                continue;
            break;
        }
        if ((reached || (pixel & TERRAIN_RIVER)) && length >= 3) {
            made++;
            if (reached && random_number(1, (int16_t)((world_option(WORLD_CLIMATE) + 6) * 2)) > 6) {
                int16_t steps = random_number(1, (int16_t)(world_option(WORLD_CLIMATE) * 2 + 3));
                pixel = surface_pixel(TERRAIN_LAYER_SURFACE, mouth_x, mouth_y);
                int16_t up;
                do {
                    pixel |= TERRAIN_MAJOR_RIVER;
                    surface_put(TERRAIN_LAYER_SURFACE, mouth_x, mouth_y, pixel);
                    up = -1;
                    for (int d = 0; up < 0 && d < 4; d++) {
                        int16_t ny = (int16_t)(orthogonal_dy(d) + mouth_y), nx = (int16_t)(orthogonal_dx(d) + mouth_x);
                        pixel = surface_pixel(TERRAIN_LAYER_SURFACE, nx, ny);
                        if ((pixel & TERRAIN_RIVER) && !(pixel & TERRAIN_MAJOR_RIVER)) {
                            up = (int16_t)d;
                            mouth_x = nx;
                            mouth_y = ny;
                        }
                    }
                } while (--steps > 0 && up >= 0);
            }
            for (int i = 0; i < COLONY_TILES; i++) {
                int16_t ny = (int16_t)(colony_tile_dy(i) + source_y), nx = (int16_t)(colony_tile_dx(i) + source_x);
                pixel = surface_pixel(TERRAIN_LAYER_SURFACE, nx, ny);
                if ((pixel & TERRAIN_TYPE_MASK) < 0x10 && random_number(0, 1) != 0) {
                    pixel += 8;
                    surface_put(TERRAIN_LAYER_SURFACE, nx, ny, pixel);
                }
            }
        } else {
            FarPointer terrain_layer = data_far_pointer(MAP_TERRAIN_LAYER), saved = data_far_pointer(MAP_VISIBILITY_LAYER);
            CALLF(crt_far_memcpy, terrain_layer.offset, terrain_layer.segment, saved.offset, saved.segment,
                  data_word(MAP_LAYER_BYTES));
        }
        show_voyage();
    } while (tries < 0x200 && (world_option(WORLD_CLIMATE) + world_option(WORLD_LAND_MASS) + 2) * 8 > made);
}

LIFTED_FAR(map_generate_river) /* void (void) */
{
    frame_enter(0x26);
    rivers_body();
    frame_leave();
    result_none();
}

/* ---- the world ---- */

/* The terrain type of the latitude band: a random distance from the equator (by temperature)
 * picks tundra, desert, plains ... */
static uint16_t latitude_terrain(int16_t y)
{
    int16_t distance;
    int16_t half = (int16_t)(map_height() >> 1);
    if (half - random_number(1, 0x10) - y + 8 > 0)
        distance = (int16_t)(half - random_number(1, 0x10) - y + 8);
    else
        distance = (int16_t)-(half - random_number(1, 0x10) - y + 8);
    distance = (int16_t)(distance + (1 - world_option(WORLD_TEMPERATURE)) * 2);
    if (distance < 0)
        distance = 0;
    distance >>= 2;
    switch (distance) {
    case 0: return 5;
    case 1: return 4;
    case 2: return 1;
    case 3: return 3;
    case 4:
    case 5: return 2;
    default: return 0;
    }
}

static uint8_t terrain_pixel(int16_t x, int16_t y) { return surface_pixel(TERRAIN_LAYER_SURFACE, x, y); }
static void put_terrain(int16_t x, int16_t y, uint16_t value) { surface_put(TERRAIN_LAYER_SURFACE, x, y, value); }

/* The land masses: until (Land Mass + Land Form + 1) * 320 tiles of land are made, then islands
 * up to 15 regions (fewer with a higher Land Form), in the flags layer (1 land, more: walked over
 * again). Diagonal gaps filled (two tiles touching only by a corner). */
static void make_land(void)
{
    do
        CALLF(map_generate_add_landmass, 0);
    while ((world_option(WORLD_LAND_FORM) + world_option(WORLD_LAND_MASS) + 1) * 0x140 >
           (int16_t)data_word(MAPGEN_LAND_TILES));
    CALLF0(map_label_regions);
    int16_t regions = 0;
    for (int i = 0; i < 16; i++)
        if (data_word((uint16_t)(REGION_TILE_COUNTS + 2 * i)) != 0)
            regions++;
    int16_t islands = (int16_t)(15 - regions);
    if (islands > 0) {
        if (world_option(WORLD_LAND_FORM) > 0)
            islands = (int16_t)-(random_number(0, islands) - islands);
        for (int16_t i = 0; islands > i; i++)
            CALLF(map_generate_add_landmass, 1);
    }
    for (int16_t y = 1; map_height() - 1 > y; y++)
        for (int16_t x = 1; map_width() - 1 > x; x++) {
            uint16_t corners = 0;
            if (surface_pixel(FLAGS_LAYER_SURFACE, x, y))
                corners = 1;
            if (surface_pixel(FLAGS_LAYER_SURFACE, (int16_t)(x + 1), y))
                corners |= 2;
            if (surface_pixel(FLAGS_LAYER_SURFACE, x, (int16_t)(y + 1)))
                corners |= 4;
            if (surface_pixel(FLAGS_LAYER_SURFACE, (int16_t)(x + 1), (int16_t)(y + 1)))
                corners |= 8;
            if (corners != 6 && corners != 9)
                continue;
            surface_put(FLAGS_LAYER_SURFACE, (int16_t)(x + 1), y, 1);
            surface_put(FLAGS_LAYER_SURFACE, x, (int16_t)(y + 1), 1);
            surface_put(FLAGS_LAYER_SURFACE, (int16_t)(x + 1), (int16_t)(y + 1), 1);
            if (x != 0)
                x--;
            if (y != 0)
                y--;
        }
    show_voyage();
}

/* The terrain by latitude: ocean, or the band's type; land walked over twice becomes hills, three
 * times mountains. */
static void make_latitudes(void)
{
    for (int16_t y = 0; y < map_height(); y++) {
        for (int16_t x = 0; x < map_width(); x++) {
            uint16_t walks = surface_pixel(FLAGS_LAYER_SURFACE, x, y);
            uint16_t value = latitude_terrain(y);
            if (walks == 0)
                value = TERRAIN_OCEAN;
            if (walks >= 2)
                value |= TERRAIN_RAISED;
            if (walks >= 3)
                value |= TERRAIN_HIGH;
            put_terrain(x, y, value);
        }
        show_voyage();
    }
}

/* The climate: the rows crossed from west to east and back, with a moisture that the ocean raises
 * (and the climate), mountains lower and that turns the land wetter (desert to plains, prairie,
 * grassland, savannah, marsh, swamp) as it is used up, or drier where it runs out (tundra marked
 * in the flags layer). Hills are flattened here (made again below). */
static void make_climate(void)
{
    for (int16_t y = 0; y < map_height(); y++) {
        int16_t half = (int16_t)(map_height() >> 1);
        int16_t distance = (int16_t)(half - y > 0 ? half - y : -(half - y));
        int16_t quarter = (int16_t)((map_height() >> 2) - distance);
        if (quarter <= 0)
            quarter = (int16_t)-((map_height() >> 2) - distance);
        int16_t moisture = random_number(0, (int16_t)(quarter + (world_option(WORLD_CLIMATE) << 2)));
        int16_t x;
        for (x = 0; x < map_width(); x++) {
            uint16_t pixel = terrain_pixel(x, y);
            uint16_t type = pixel & TERRAIN_TYPE_MASK;
            if (pixel == TERRAIN_OCEAN) {
                int16_t gain = (int16_t)((map_height() >> 2) - distance);
                if (gain <= 0)
                    gain = (int16_t)-((map_height() >> 2) - distance);
                if (gain + (world_option(WORLD_CLIMATE) << 2) > moisture)
                    moisture++;
            } else {
                if (pixel & TERRAIN_HIGH)
                    moisture = (int16_t)(moisture - 3);
                else if (pixel & TERRAIN_RAISED)
                    pixel &= 0x5f;
                else if (moisture < 0) {
                    switch (type) {
                    case 0: surface_put(FLAGS_LAYER_SURFACE, x, y, 2); break;
                    case 2: type = 0; break;
                    case 3: {
                        int16_t range = (int16_t)(moisture > 0 ? moisture : -moisture);
                        if (random_number(0, range))
                            type = 1;
                        else {
                            type = 2;
                            moisture--;
                        }
                        break;
                    }
                    case 4: type = 3; break;
                    }
                } else if (moisture > 0) {
                    switch (type) {
                    case 0: type = 2; break;
                    case 2: type = 3; break;
                    case 3: type = 4; break;
                    case 4:
                        moisture = (int16_t)(moisture - 2);
                        if (random_number(0, 3) == 0)
                            type = 6;
                        break;
                    case 5:
                        moisture = (int16_t)(moisture - 2);
                        if (random_number(0, 3) == 0)
                            type = 7;
                        break;
                    }
                }
                if (moisture > 0)
                    moisture = (int16_t)(moisture - random_number(1, (int16_t)(7 - world_option(WORLD_CLIMATE) * 2)));
                else if (moisture < 0)
                    moisture++;
            }
            put_terrain(x, y, (pixel & 0xe0) | type);
        }
        moisture = 0;
        for (x = (int16_t)(map_width() - 1); x >= 0; x--) {
            uint16_t pixel = terrain_pixel(x, y);
            uint16_t type = pixel & TERRAIN_TYPE_MASK;
            if (type == TERRAIN_OCEAN) {
                if ((distance >> 1) + world_option(WORLD_CLIMATE) > moisture)
                    moisture++;
            } else {
                if (pixel & TERRAIN_HIGH)
                    moisture = (int16_t)(moisture - 3);
                else if (pixel & TERRAIN_RAISED)
                    pixel &= 0x5f;
                else if (moisture > 0) {
                    switch (type) {
                    case 0: type = 2; break;
                    case 1:
                    case 2: type = 3; break;
                    case 3: type = 4; break;
                    case 4:
                        moisture = (int16_t)(moisture - 2);
                        if (random_number(0, 1) == 0)
                            type = 6;
                        break;
                    case 5:
                        moisture = (int16_t)(moisture - 2);
                        type = 7;
                        break;
                    }
                }
                if (moisture > 0)
                    moisture = (int16_t)(moisture - random_number(1, (int16_t)(7 - world_option(WORLD_CLIMATE) * 2)));
                else if (moisture < 0)
                    moisture++;
            }
            put_terrain(x, y, (pixel & 0xe0) | type);
        }
        show_voyage();
    }
}

/* Hills, mountains and lakes: (the fifth world option + 1) * 800 tiles looked at, by random jumps
 * and steps in turn. Mountains may become a lake; hills mountains (marked in the flags layer);
 * flat land changes type a little and may rise (by the type: the wetter, the likelier). The
 * chances of the last flat tile are kept for the hills and mountains (as in the original, from
 * the frame at first). */
static void make_hills(void)
{
    enum { HILL_CHANCE = 0x20, MOUNTAIN_CHANCE = 0x26 };
    int16_t x = 0, y = 0;
    for (int16_t i = 0; (world_option(WORLD_HILLS) + 1) * 0x320 > i; i++) {
        if (i & 1) {
            int16_t d = random_number(0, 8);
            x = (int16_t)(x + direction_dx(d));
            y = (int16_t)(y + direction_dy(d));
        } else {
            x = random_number(1, (int16_t)(map_width() - 2));
            y = random_number(1, (int16_t)(map_height() - 2));
        }
        uint16_t pixel = terrain_pixel(x, y);
        uint16_t type = pixel & TERRAIN_TYPE_MASK;
        if (pixel & TERRAIN_HIGH) {
            if (CALLF(map_generate_try_lake, U16(x), U16(y)))
                pixel &= 0x5f;
        } else if (pixel & TERRAIN_RAISED) {
            pixel |= TERRAIN_HIGH;
            surface_put(FLAGS_LAYER_SURFACE, x, y, 1);
        } else {
            int mark = 0;
            set_local_word(HILL_CHANCE, 0);
            set_local_word(MOUNTAIN_CHANCE, 0);
            switch (type) {
            case 0:
                set_local_word(HILL_CHANCE, 1);
                set_local_word(MOUNTAIN_CHANCE, 0);
                if (random_number(0, 1) == 0)
                    type = 2;
                break;
            case 1:
                set_local_word(HILL_CHANCE, 1);
                set_local_word(MOUNTAIN_CHANCE, 1);
                if (random_number(0, 1) == 0)
                    type = 3;
                break;
            case 2:
            case 3:
                if (type == 3 && random_number(0, 2) == 0)
                    type = 2;
                set_local_word(MOUNTAIN_CHANCE, 2);
                set_local_word(HILL_CHANCE, 2);
                mark = random_number(0, 1) == 0 ? 2 : 0;
                break;
            case 4:
            case 5:
                set_local_word(HILL_CHANCE, 3);
                set_local_word(MOUNTAIN_CHANCE, type == 4 ? 1 : 2);
                if (random_number(0, 1) == 0)
                    type = type == 4 ? 6 : 7;
                mark = random_number(0, 1) == 0 ? 1 : 0;
                break;
            case 6:
                set_local_word(HILL_CHANCE, 5);
                set_local_word(MOUNTAIN_CHANCE, 3);
                if (random_number(0, 1) == 0)
                    type = 4;
                mark = random_number(0, 1) == 0 ? 2 : 0;
                break;
            case 7:
                set_local_word(HILL_CHANCE, 5);
                set_local_word(MOUNTAIN_CHANCE, 3);
                if (random_number(0, 1) != 0)
                    type = 5;
                mark = random_number(0, 1) != 0 ? 2 : 0;
                break;
            }
            if (mark)
                surface_put(FLAGS_LAYER_SURFACE, x, y, U16(mark));
        }
        if (local_int(HILL_CHANCE) != 0 && random_number(0, local_int(HILL_CHANCE)) == 0) {
            pixel |= TERRAIN_RAISED;
            if (local_int(MOUNTAIN_CHANCE) != 0 && random_number(0, local_int(MOUNTAIN_CHANCE)) == 0)
                pixel |= TERRAIN_HIGH;
        }
        put_terrain(x, y, (pixel & 0xe0) | type);
    }
    show_voyage();
}

/* Forests: a land tile marked 1 in the flags layer (by the hills) is forested (8 in 9) or doubly
 * so (to be undone below); others by the water a chance in 2, or else 4 in 5 doubly. */
static void make_forests(void)
{
    for (int16_t y = 0; y < map_height(); y++) {
        show_voyage();
        for (int16_t x = 0; x < map_width(); x++) {
            uint16_t pixel = terrain_pixel(x, y);
            if (pixel == TERRAIN_OCEAN)
                continue;
            if (surface_pixel(FLAGS_LAYER_SURFACE, x, y) == 1) {
                if (random_number(0, 8) != 0)
                    pixel += 0x10;
                else
                    pixel += 8;
            } else if (CALLF(tile_next_to_water, U16(x), U16(y))) {
                if (random_number(0, 1) == 0)
                    pixel += 8;
                else if (random_number(0, 4) != 0)
                    pixel += 0x10;
            }
            put_terrain(x, y, pixel);
        }
    }
}

/* The sea lanes: the water from the east edge west to the first land (or the middle) becomes sea
 * lane; ocean again 3 tiles off the easternmost land of each row (within 3 rows); and west of the
 * lanes on each row. */
static void make_sea_lanes(void)
{
    for (int16_t y = 1; map_height() - 1 > y; y++) {
        for (int16_t x = (int16_t)(map_width() - 1); (map_width() >> 1) <= x; x--) {
            if (!water_tile(x, y))
                break;
            put_terrain(x, y, (terrain_pixel(x, y) & 0xe0) + TERRAIN_SEA_LANE);
        }
        show_voyage();
    }
    for (int16_t y = 1; map_height() - 1 > y; y++) {
        int16_t land = -1;
        for (int16_t x = (int16_t)(map_width() - 1); land < 0 && x >= 1; x--)
            if (!water_tile(x, y))
                land = x;
        if (land >= 0) {
            int16_t x = (int16_t)(land + 3);
            if (x > map_width() - 2)
                x = (int16_t)(map_width() - 2);
            for (int16_t row = (int16_t)(y - 3); y + 3 >= row; row++) {
                if (!inner_tile(x, row))
                    continue;
                while (!water_tile(x, row) && map_width() - 2 > x)
                    x++;
                if (water_tile(x, row))
                    put_terrain(x, row, (terrain_pixel(x, row) & 0xe0) | TERRAIN_OCEAN);
            }
        }
        show_voyage();
    }
    for (int16_t y = 1; map_height() - 1 > y; y++) {
        int lane = 1;
        for (int16_t x = (int16_t)(map_width() - 1); x >= 1; x--) {
            if (lane) {
                if ((terrain_pixel(x, y) & TERRAIN_TYPE_MASK) != TERRAIN_SEA_LANE)
                    lane = 0;
            } else if (water_tile(x, y))
                put_terrain(x, y, (terrain_pixel(x, y) & 0xe0) | TERRAIN_OCEAN);
        }
        show_voyage();
    }
}

/* The arctic: the second and second-to-last rows' land becomes arctic, the next rows' arctic a
 * chance in 2 (or tundra), the rows after tundra a chance in 2. */
static void make_arctic(void)
{
    for (int16_t pole = 0; pole < 2; pole++) {
        for (int16_t x = 0; x < map_width(); x++) {
            int16_t y = (int16_t)(pole == 0 ? map_height() - 2 : 1);
            if (!water_tile(x, y))
                put_terrain(x, y, TERRAIN_ARCTIC);
            y = (int16_t)(pole != 0 ? 2 : map_height() - 3);
            if (!water_tile(x, y)) {
                uint16_t type = U16(terrain_type_at(x, y));
                uint16_t arctic = random_number(0, 1) >= 1 ? TERRAIN_ARCTIC : 0;
                put_terrain(x, y, arctic | (type & 0xe0));
            }
            y = (int16_t)(pole != 0 ? 3 : map_height() - 4);
            if (random_number(0, 1) != 0 && !water_tile(x, y)) {
                uint16_t type = U16(terrain_type_at(x, y));
                put_terrain(x, y, type & 0xe0);
            }
        }
    }
    show_voyage();
}

/* The edges (for every map, America's too): sea lane on the two columns at each side, arctic on
 * the top and bottom rows; hills and mountains lose their forest, doubly forested tiles keep one. */
static void make_edges(void)
{
    surface_outline(TERRAIN_LAYER_SURFACE, 0, 0, (int16_t)(map_width() - 1), (int16_t)(map_height() - 1), TERRAIN_SEA_LANE);
    surface_outline(TERRAIN_LAYER_SURFACE, 1, 0, (int16_t)(map_width() - 2), (int16_t)(map_height() - 1), TERRAIN_SEA_LANE);
    surface_fill_rectangle(TERRAIN_LAYER_SURFACE, 0, 0, map_width(), 1, TERRAIN_ARCTIC);
    surface_fill_rectangle(TERRAIN_LAYER_SURFACE, 0, (int16_t)(map_height() - 1), map_width(), 1, TERRAIN_ARCTIC);
    for (int16_t x = 0; x < map_width(); x++) {
        for (int16_t y = 0; y < map_height(); y++) {
            uint16_t pixel = terrain_pixel(x, y), type = pixel & TERRAIN_TYPE_MASK;
            if (type >= TERRAIN_ARCTIC)
                continue;
            if (pixel & TERRAIN_RAISED)
                put_terrain(x, y, (pixel & 0xe0) | (type & 7));
            else if (type >= 0x10)
                put_terrain(x, y, (uint16_t)(terrain_pixel(x, y) - 8));
        }
        show_voyage();
    }
}

/* Where the Europeans arrive: a row each (a fifth of the height apart), the westernmost sea lane
 * of it; the human player's nation in the second or third row in a New World. */
static void place_europeans(int america)
{
    enum { ROWS = 0xc };
    CALLF(crt_memset, local_address(ROWS), U16(-1), 4);
    for (int16_t i = 0; i < 4; i++) {
        int16_t nation = (int16_t)((i + (int16_t)data_word(PLAYER_NATION)) % 4);
        int16_t row;
        do
            row = i == 0 && !america ? random_number(1, 2) : random_number(0, 3);
        while (local_signed_byte((uint16_t)(ROWS - row)) >= 0);
        set_local_byte((uint16_t)(ROWS - row), nation);
        show_voyage();
    }
    for (int16_t row = 0; row < 4; row++) {
        int16_t nation = local_signed_byte((uint16_t)(ROWS - row));
        int16_t y = (int16_t)(map_height() / 5 * (row + 1));
        int16_t x = (int16_t)(map_width() - 2);
        while (x > 2 && terrain_type_at(x, y) == TERRAIN_SEA_LANE)
            x--;
        x++;
        uint16_t record = nation_record(nation);
        set_data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_X), (uint8_t)x);
        set_data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_Y), (uint8_t)y);
    }
}

static void generate_body(void)
{
    int america = frame_arg(0) != 0;
    set_data_word(RUMOUR_SEED, U16(random_number(1, 0x7fff)));
    set_data_word(RUMOUR_SEED + 2, 0);
    int16_t north_open = 0;
    if (!america) {
        set_data_word(MAPGEN_LAND_TILES, 0);
        surface_clear(TERRAIN_LAYER_SURFACE, TERRAIN_OCEAN);
        surface_clear(FLAGS_LAYER_SURFACE, 0);
        set_data_byte(MAPGEN_LEFT, 3);
        set_data_byte(MAPGEN_RIGHT, (uint8_t)(data_byte(MAP_WIDTH) - 6));
        set_data_byte(MAPGEN_TOP, 0);
        set_data_byte(MAPGEN_BOTTOM, data_byte(MAP_HEIGHT));
        north_open = random_number(0, 1);
        if (north_open)
            set_data_byte(MAPGEN_TOP, 5);
        else
            set_data_byte(MAPGEN_BOTTOM, (uint8_t)(data_byte(MAP_HEIGHT) - 6));
        make_land();
        make_latitudes();
        make_climate();
        make_hills();
        make_forests();
        CALLF0(map_generate_river);
        /* open water at the north or the south */
        if (north_open)
            surface_fill_rectangle(TERRAIN_LAYER_SURFACE, 0, 0, map_width(), 4, TERRAIN_OCEAN);
        else
            surface_fill_rectangle(TERRAIN_LAYER_SURFACE, 0, (int16_t)(map_height() - 4), map_width(), 4, TERRAIN_OCEAN);
        surface_outline(TERRAIN_LAYER_SURFACE, 2, 0, (int16_t)(map_width() - 3), (int16_t)(map_height() - 1), TERRAIN_OCEAN);
        for (int i = 0; i < 0x28; i++) {
            surface_put(TERRAIN_LAYER_SURFACE, (int16_t)(random_number(1, map_width()) - 1), 1, TERRAIN_ARCTIC);
            surface_put(TERRAIN_LAYER_SURFACE, (int16_t)(random_number(1, map_width()) - 1), (int16_t)(map_height() - 2),
                        TERRAIN_ARCTIC);
        }
        make_sea_lanes();
        make_arctic();
    }
    make_edges();
    CALLF0(map_label_regions);
    surface_clear(FLAGS_LAYER_SURFACE, 0);
    surface_clear(MAPGEN_SCRATCH_SURFACE, 0);
    /* the water from the west edge to the first land (the Pacific), up to the middle (America:
     * all but the last 16 columns) */
    for (int16_t y = 1; map_height() - 1 > y; y++) {
        for (int16_t x = 1; (america ? map_width() - 0x10 : map_width() >> 1) > x; x++) {
            if (!water_tile(x, y))
                break;
            CALLF(map_set_flags, U16(x), U16(y), TILE_PACIFIC, 1);
        }
        show_voyage();
    }
    /* the special resources of water tiles away from land are used up */
    for (int16_t y = 0; y < map_height(); y++) {
        for (int16_t x = 0; x < map_width(); x++) {
            if (!water_tile(x, y) || CALLF(map_special_resource, U16(x), U16(y)) == 0xffff)
                continue;
            int land = 0;
            for (int i = 0; !land && i < COLONY_TILES; i++) {
                int16_t ny = (int16_t)(colony_tile_dy(i) + y), nx = (int16_t)(colony_tile_dx(i) + x);
                if (inner_tile(nx, ny) && !water_tile(nx, ny))
                    land = 1;
            }
            if (!land)
                CALLF(map_set_flags, U16(x), U16(y), TILE_RESOURCE_USED_UP, 1);
        }
        show_voyage();
    }
    if (america && data_word(CUSTOM_MAP_CHOSEN) == 0) {
        FarPointer tile = layer_byte(map_terrain_pointer, 0x15, 1);
        set_far_byte(tile, 0, (uint8_t)(far_byte(tile, 0) | 0xa0));
        tile = layer_byte(map_terrain_pointer, 0x2b, 0x44);
        set_far_byte(tile, 0, (uint8_t)(far_byte(tile, 0) | 0xa0));
    }
    place_europeans(america);
}

LIFTED_FAR(map_generate) /* void (int america) */
{
    frame_enter(0x3c);
    PUSH(DI);
    PUSH(SI);
    generate_body();
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* ---- the natives ---- */

static uint16_t coarse_cell(int16_t x, int16_t y) { return (uint16_t)(AI_COARSE_MAP + x / 5 * 0x12 + y / 5); }
/* Land where a village may be: inner, without a settlement or units, and tundra, plains,
 * grassland, prairie, savannah or marsh (forested or not). */
static int village_land(int16_t x, int16_t y)
{
    if (!inner_tile(x, y) || (flags_at(x, y) & 3))
        return 0;
    int16_t type = terrain_type_at(x, y);
    if (type >= TERRAIN_ARCTIC)
        return 0;
    type &= 7;
    return (type >= 2 && type <= 6) || type == 0;
}
static int16_t find_nearest_village(int16_t x, int16_t y)
{
    return (int16_t)CALLF(village_find_nearest, U16(x), U16(y), 0xffff, 0xffff);
}
static int16_t create_village(int16_t nation, int16_t x, int16_t y)
{
    return (int16_t)CALLF(village_create, U16(nation), U16(x), U16(y));
}

/* The tribes' records from NAMES.TXT (@TRIBES: the level), their alarm (a random 0 to 14, more on
 * the harder levels towards a human player) and the rest cleared. */
static void tribes_reset(void)
{
    for (int16_t tribe = 0; tribe < 8; tribe++) {
        CALLF(tribe_select, U16(tribe));
        CALLF0(text_file_read_line);
        CALLF0(text_file_read_number);
        CALLF0(text_file_read_number);
        CALLF0(text_file_read_number);
        uint16_t level = CALLF0(text_file_read_number);
        set_data_byte(selected_tribe_field(TRIBE_LEVEL), (uint8_t)level);
        set_data_byte(selected_tribe_field(1), 1);
        set_data_byte(selected_tribe_field(0), 1);
        for (int i = 4; i <= 8; i++)
            set_data_byte(selected_tribe_field((uint16_t)i), 0);
        set_data_word(selected_tribe_field(TRIBE_HORSES), 0);
        set_data_word(selected_tribe_field(TRIBE_SILVER), 0);
        for (int16_t nation = 0; nation < 4; nation++) {
            int16_t extra = 0;
            if (data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
                extra = (int16_t)(data_byte(DIFFICULTY) * 2);
            set_data_word(selected_tribe_field((uint16_t)(TRIBE_ALARM + nation * 2)), U16(random_number(0, 0xe) + extra));
            set_data_byte(selected_tribe_field((uint16_t)(TRIBE_TENSION + nation)), 0);
        }
        for (int i = 0; i < 12; i++)
            set_data_byte(selected_tribe_field((uint16_t)(TRIBE_RELATIONS + i)), 0);
        for (int i = 0; i < 16; i++)
            set_data_word(selected_tribe_field((uint16_t)(TRIBE_GOODS_TRADED + 2 * i)), 0);
    }
}

/* A tribe's capital at a random place: land without hills, far enough from the other villages
 * (less so the longer it takes) and, for the first two tribes, west enough; in a 5 x 5 cell
 * without a village (AI_COARSE_MAP, used here for the villages). */
static int place_capital(int16_t tribe, int16_t *x_out, int16_t *y_out)
{
    int16_t tries = 0;
    for (;;) {
        tries++;
        int16_t x = random_number(8, (int16_t)(map_width() - 8));
        int16_t y = random_number(0xc, (int16_t)(map_height() - 0xc));
        int good = 0;
        if (!water_tile(x, y) && !((uint8_t)CALLF(map_terrain, U16(x), U16(y)) & TERRAIN_RAISED)) {
            find_nearest_village(x, y);
            int16_t distance = (int16_t)data_word(NEAREST_DISTANCE);
            if (distance != 0 && 0x5a - (tries >> 2) <= distance && !(distance < 8 && (8 - distance) * 1000 > tries) &&
                !(tribe < 2 && x * 8 > tries) && (data_byte(coarse_cell(x, y)) == 0 || tries >= 10000))
                good = 1;
        }
        if (good) {
            *x_out = x;
            *y_out = y;
            return 1;
        }
        if (tries >= 0x2ee0)
            return 0;
    }
}

/* America's villages from TRIBE.TXT (or the chosen map's file): per tribe its section, lines of
 * x, y moved by up to 2 to land near no other village; the first one is the capital. */
static void villages_from_file(int16_t tribe)
{
    enum { VILLAGES_MADE = 0xbe };
    int capital = 1;
    for (;;) {
        CALLF0(text_file_read_line);
        int16_t x = (int16_t)CALLF0(text_file_read_number);
        int16_t y = (int16_t)CALLF0(text_file_read_number);
        if (x <= 0)
            return;
        int16_t tries = 0, vx, vy;
        int good;
        do {
            tries++;
            int16_t dx = random_number(-1, 1);
            dx = (int16_t)(dx + random_number(-1, 1));
            vx = (int16_t)(dx + x);
            int16_t dy = random_number(-1, 1);
            dy = (int16_t)(dy + random_number(-1, 1));
            vy = (int16_t)(dy + y);
            good = 0;
            if (village_land(vx, vy)) {
                find_nearest_village(vx, vy);
                int16_t spacing = tries < 0x21 ? 3 : tries < 0x42 ? 2 : 1;
                if ((int16_t)data_word(NEAREST_DISTANCE) > spacing)
                    good = 1;
            }
        } while (!good && tries < 0x64);
        if (good) {
            int16_t village = create_village((int16_t)(tribe + 4), vx, vy);
            if (capital) {
                uint16_t flags = (uint16_t)(VILLAGES + village * VILLAGE_SIZE + VILLAGE_FLAGS);
                set_data_byte(flags, (uint8_t)(data_byte(flags) | VILLAGE_FLAGS_CAPITAL));
                capital = 0;
            }
            set_local_word(VILLAGES_MADE, local_word(VILLAGES_MADE) + 1);
        }
    }
}

/* More villages in a New World: near a random tribe's capital, a random walk of 5 x 5 cells to one
 * without a village, a random site in it (land with no settlement or units around). */
static void more_villages(int16_t *made)
{
    int16_t tries = 0;
    int16_t limit = 0x10e;
    while (limit > *made) {
        if (limit * 8 <= tries || (int16_t)data_word(VILLAGE_COUNT) >= MAXIMUM_VILLAGE_COUNT)
            return;
        int16_t tribe;
        do
            tribe = random_number(0, 7);
        while (data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + tribe)) == 0);
        uint16_t record = (uint16_t)(TRIBES + tribe * TRIBE_SIZE);
        int16_t cx = data_byte(record) / 5, cy = data_byte((uint16_t)(record + 1)) / 5;
        int found = 0;
        tries++;
        do {
            int d = random_number(0, 7);
            cx = (int16_t)(cx + direction_dx(d));
            cy = (int16_t)(cy + direction_dy(d));
            if (cx < 0 || cx >= 0xf || cy < 0 || cy >= 0x12)
                break;
            if (data_byte((uint16_t)(AI_COARSE_MAP + cx * 0x12 + cy)) == 0)
                found = 1;
        } while (!found);
        if (!found)
            continue;
        int16_t sites = 0;
        cx = (int16_t)(cx * 5);
        cy = (int16_t)(cy * 5);
        for (int16_t y = (int16_t)(cy + 1); cy + 4 > y; y++)
            for (int16_t x = (int16_t)(cx + 1); cx + 4 > x; x++) {
                if (!village_land(x, y))
                    continue;
                int crowded = 0;
                for (int d = 0; !crowded && d < 9; d++)
                    if (flags_at((int16_t)(direction_dx(d) + x), (int16_t)(direction_dy(d) + y)) & 3)
                        crowded = 1;
                if (!crowded) {
                    set_data_byte((uint16_t)(VILLAGE_SITES_X + sites), (uint8_t)x);
                    set_data_byte((uint16_t)(VILLAGE_SITES_Y + sites), (uint8_t)y);
                    sites++;
                }
            }
        if (sites != 0) {
            int16_t site = random_number(0, (int16_t)(sites - 1));
            int16_t x = data_byte((uint16_t)(VILLAGE_SITES_X + site)), y = data_byte((uint16_t)(VILLAGE_SITES_Y + site));
            find_nearest_village(x, y);
            /* (the tribe selected last: the eighth) */
            create_village((int16_t)data_word(SELECTED_TRIBE_NATION), x, y);
        }
        set_data_byte(coarse_cell(cx, cy), 1);
        (*made)++;
        show_voyage();
    }
}

static void villages_body(void)
{
    enum { PATH = 0xa8, SECTION = 0x56 };
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    CALLF(text_file_open_section, TRIBES_NAMES_FILE_NAME, TRIBES_SECTION_NAME);
    CALLF(crt_memset, AI_COARSE_MAP, 0, AI_COARSE_MAP_SIZE);
    int16_t made = 0;
    for (int i = 0; i < 8; i++)
        set_data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + i), 0);
    tribes_reset();
    show_voyage();
    int from_file = 0;
    if (data_word(AMERICA_MAP)) {
        from_file = 1;
        CALLF(crt_strcpy, local_address(PATH), TRIBE_FILE_NAME);
        if (data_word(CUSTOM_MAP_CHOSEN)) {
            CALLF(crt_strcpy, local_address(PATH), CHOSEN_MAP_NAME);
            CALLF(crt_strcat, local_address(PATH), TRIBE_FILE_SUFFIX);
        }
        BX = local_address(PATH);
        if (!CALLF0(game_file_exists))
            from_file = 0;
    }
    for (int16_t tribe = 0; tribe < 8; tribe++) {
        show_voyage();
        if (from_file) {
            CALLF(string_table_entry_far, data_word((uint16_t)(TRIBE_NAMES + tribe * TRIBE_NAMES_SIZE + TRIBE_NAME_ADJECTIVE)));
            FarPointer name = far_pointer_result();
            CALLF(crt_far_strcpy, local_address(SECTION), SS, name.offset, name.segment);
            CALLF(crt_far_strupr, local_address(SECTION), SS);
            /* (read when the section is not found, as the original does) */
            if (!CALLF(text_file_open_section, local_address(PATH), local_address(SECTION)))
                villages_from_file(tribe);
            continue;
        }
        int16_t x, y;
        if (!place_capital(tribe, &x, &y))
            continue;
        uint16_t record = (uint16_t)(TRIBES + tribe * TRIBE_SIZE);
        set_data_byte(record, (uint8_t)x);
        set_data_byte((uint16_t)(record + 1), (uint8_t)y);
        int16_t village = create_village((int16_t)(tribe + 4), x, y);
        CALLF(village_select, U16(village));
        uint16_t flags = (uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_FLAGS);
        set_data_byte(flags, (uint8_t)(data_byte(flags) | VILLAGE_FLAGS_CAPITAL));
        uint16_t count = (uint16_t)(TRIBE_VILLAGE_COUNTS + tribe);
        set_data_byte(count, (uint8_t)(data_byte(count) + 1));
        set_data_byte(coarse_cell(x, y), 1);
        made++;
    }
    if (!from_file)
        more_villages(&made);
    /* a brave next to each village, in its region */
    for (int16_t village = 0; (int16_t)data_word(VILLAGE_COUNT) > village; village++) {
        uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
        int16_t tries = 0;
        uint8_t region = region_at(data_byte(record), data_byte((uint16_t)(record + 1)));
        int16_t x, y, good;
        do {
            x = (int16_t)(data_byte(record) + random_number(-2, 2));
            y = (int16_t)(random_number(-2, 2) + data_byte((uint16_t)(record + 1)));
            good = (int16_t)CALLF(map_is_inner_tile, U16(x), U16(y));
            if (good) {
                if (region_at(x, y) != region)
                    good = 0;
                if (water_tile(x, y))
                    good = 0;
                if (flags_at(x, y) & 3)
                    good = 0;
            }
            tries++;
        } while (!good && tries < 0x64);
        if (good) {
            int16_t unit = (int16_t)CALLF(unit_create, BRAVE, data_byte((uint16_t)(record + VILLAGE_NATION)), U16(x), U16(y));
            if (unit >= 0)
                set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_HOME_VILLAGE), (uint8_t)village);
        }
        show_voyage();
    }
    /* the silver: the mountains around each village (added to the tribe selected last) */
    for (int16_t village = 0; (int16_t)data_word(VILLAGE_COUNT) > village; village++) {
        CALLF(village_select, U16(village));
        for (int16_t y = (int16_t)(data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + 1)) - 2);
             data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + 1)) + 2 >= y; y++)
            for (int16_t x = (int16_t)(data_byte(data_word(SELECTED_VILLAGE_RECORD)) - 2);
                 data_byte(data_word(SELECTED_VILLAGE_RECORD)) + 2 >= x; x++)
                if (inner_tile(x, y) && terrain_type_at(x, y) == TERRAIN_MOUNTAINS)
                    set_data_word(selected_tribe_field(TRIBE_SILVER),
                                  (uint16_t)(data_word(selected_tribe_field(TRIBE_SILVER)) + data_byte(selected_tribe_field(TRIBE_LEVEL))));
    }
}

/* The native villages: the tribes' capitals and villages (America's from a file), a brave each. */
LIFTED_FAR(map_generate_villages) /* void (void) */
{
    frame_enter(0xda);
    PUSH(SI);
    villages_body();
    SI = POP();
    frame_leave();
    result_none();
}
