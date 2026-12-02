/* Path finding (overlay 19): which way a unit going somewhere steps (unit_goto_direction).
 *
 * Near the target (within 7 tiles) a local search: the costs of the tiles within 8 of the target,
 * spread from it (a breadth-first queue of 225 steps at most, through tiles of the unit's class:
 * land, or for ships the high seas' region), then the cheapest neighbour of the unit's tile.
 * Farther away, a coarse search over the grids of 4 x 4 tile cells (path_build_coarse_grid) picks
 * the neighbouring cell towards the target, and the local search finds the way to a tile of it.
 * Failing those, the step that brings the unit nearest, as the crow flies (a computer player's
 * unit that would step back tries random steps).
 *
 * The searches keep their queue and costs between calls (a search for the same target goes on
 * from the costs found). With the debug flags (DEBUG_FLAGS 0x10, 0x20, 0x40: the cheat menu's) they
 * show their costs on the map and wait for a key, or report each step (debug_warning): those
 * calls are not checked (LIFTED_FAR_CHECKED_WHEN); the others are. */
#include "frame.h"
#include "game/fixes.h"


static int16_t target_x(void) { return (int16_t)data_word(PATH_TARGET_X); }
static int16_t target_y(void) { return (int16_t)data_word(PATH_TARGET_Y); }
static int16_t path_nation(void) { return (int16_t)data_word(PATH_NATION); }
static int is_ship_unit_type(uint16_t type) { return (int16_t)type >= CARAVEL && (int16_t)type <= MAN_O_WAR; }
static int computer_player(int16_t nation)
{
    return data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) != 0;
}
static uint16_t terrain_move_cost(int16_t type) { return data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_MOVE_COST)); }

/* The tile's place in PATH_COSTS, by the corner (target - 8). */
static uint16_t cost_cell(int16_t x, int16_t y, int16_t left, int16_t top)
{
    return (uint16_t)(PATH_COSTS + (uint16_t)((x - left) << 4) - top + y);
}
static void queue_push(int16_t x, int16_t y)
{
    uint16_t tail = data_word(PATH_QUEUE_TAIL);
    set_data_byte((uint16_t)(PATH_QUEUE_X + tail), (uint8_t)x);
    set_data_byte((uint16_t)(PATH_QUEUE_Y + tail), (uint8_t)y);
    set_data_word(PATH_QUEUE_TAIL, (uint8_t)(tail + 1));
}

/* The cost of a road (both tiles, or any step with PATH_FLAT_COST) or a river along the axis. */
static uint16_t debug_flags(void) { return data_word(DEBUG_FLAGS); }
static int debug_shown_for(uint16_t flag, int16_t nation)
{
    return (debug_flags() & flag) && (data_word(REVEAL_MAP) != 0 || data_word(VIEWING_NATION) == U16(nation));
}

/* ---- the coarse cells ---- */

/* In the 2 x 2 tiles from (x, y), column by column, the first of the class (water or land), for
 * water in region 1 (the high seas): to *x_out, *y_out (near pointers). Whether found. */
LIFTED_NEAR_POPPING(path_coarse_cell_find_tile, 4) /* int (int x in AX, int y in DX, int *x_out in BX;
                                                     int water, int *y_out) */
{
    int16_t x0 = (int16_t)AX, y0 = (int16_t)DX;
    uint16_t x_out = BX;
    frame_enter(6);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    int16_t water = near_int(0);
    uint16_t y_out = RW(SS, (uint16_t)(BP + 6));
    int found = 0;
    for (int16_t x = x0; !found && x0 + 1 >= x; x++)
        for (int16_t y = y0; !found && y0 + 1 >= y; y++) {
            int16_t is = (int16_t)CALLF(map_is_water, U16(x), U16(y));
            if (is != water || (is != 0 && region_at(x, y) != 1))
                continue;
            set_data_word(x_out, U16(x));
            set_data_word(y_out, U16(y));
            found = 1;
        }
    frame_leave();
    result_word(U16(found));
}

/* The direction (DIRECTION_DX's) of a step by the signs of dx, dy; 8 for none. */
LIFTED_FAR(direction_from_delta) /* int (int dx in AX, int dy in DX) */
{
    int16_t dx = (int16_t)AX, dy = (int16_t)DX;
    frame_enter(4);
    PUSH(DX);
    PUSH(AX);
    int16_t sx = (int16_t)(dx > 0 ? 1 : dx < 0 ? -1 : 0), sy = (int16_t)(dy > 0 ? 1 : dy < 0 ? -1 : 0);
    int16_t direction = 8;
    for (int d = 0; d < 8; d++)
        if (direction_dx(d) == sx && direction_dy(d) == sy)
            direction = (int16_t)d;
    frame_leave();
    result_word(U16(direction));
}

/* ---- the local search ---- */

/* Whether a step to (x, y) may be taken: within 8 of the target, inner, of the unit's class (a
 * ship's water in region 1), unless a colony is there and it is the start or the target; not to a
 * Lost City Rumour for the natives. */
static int local_tile_open(int16_t x, int16_t y, int ship, int16_t start_x, int16_t start_y, int16_t *type)
{
    if (abs16((int16_t)(x - target_x())) >= 8 || abs16((int16_t)(y - target_y())) >= 8 || !inner_tile(x, y))
        return 0;
    *type = terrain_type_at(x, y);
    int water = *type == TERRAIN_OCEAN || *type == TERRAIN_SEA_LANE;
    if (water != ship || (ship && region_at(x, y) != 1)) {
        if ((int16_t)CALLF(map_colony_nation, U16(x), U16(y)) < 0)
            return 0;
        if (!(start_x == x && start_y == y) &&
            !((int16_t)data_word(PATH_COSTS_TARGET_X) == x && (int16_t)data_word(PATH_COSTS_TARGET_Y) == y))
            return 0;
    }
    if ((int16_t)data_word(PATH_UNIT_TYPE) >= BRAVE && CALLF(map_has_rumour, U16(x), U16(y)))
        return 0;
    return 1;
}

/* The nation moving may not enter another's land; where a nation it is at peace with stands (as a
 * human player's unit) it costs 8 more; the tile's owner (-1: none, or no nation moving). Whether
 * it may enter. */
static int local_tile_allowed(int16_t x, int16_t y, int16_t *cost, int16_t *owner)
{
    if (path_nation() < 0)
        return 1;
    *owner = (int16_t)CALLF(map_owner_nation, U16(x), U16(y));
    if (*owner >= 0 && *owner != path_nation())
        return 0;
    if ((int16_t)CALLF(map_nation_at_peace_on_tile, U16(x), U16(y), U16(path_nation())) >= 0) {
        if (path_nation() >= 4 || computer_player(path_nation()))
            return 0;
        *cost = (int16_t)(*cost + 8);
    }
    return 1;
}

static void local_spread(int16_t start_x, int16_t start_y, int16_t left, int16_t top, int ship, int slow)
{
    set_data_word(PATH_COSTS_TARGET_X, U16(target_x()));
    set_data_word(PATH_COSTS_TARGET_Y, U16(target_y()));
    CALLF(crt_memset, PATH_COSTS, 0, 0x100);
    set_data_word(PATH_QUEUE_HEAD, 0);
    set_data_byte(PATH_QUEUE_X, (uint8_t)target_x());
    set_data_byte(PATH_QUEUE_Y, (uint8_t)target_y());
    set_data_word(PATH_QUEUE_TAIL, 1);
    set_data_byte(cost_cell(target_x(), target_y(), left, top), 1);
    set_data_word(PATH_DISTANCE, local_word(0x86));
    do {
        uint16_t head = data_word(PATH_QUEUE_HEAD);
        int16_t cx = data_byte((uint16_t)(PATH_QUEUE_X + head)), cy = data_byte((uint16_t)(PATH_QUEUE_Y + head));
        set_data_word(PATH_QUEUE_HEAD, (uint16_t)(head + 1));
        int16_t cost = data_byte(cost_cell(cx, cy, left, top));
        if (cost > (int16_t)data_word(PATH_DISTANCE))
            continue;
        if (start_x == cx && start_y == cy) {
            set_data_word(PATH_DISTANCE, U16(cost));
            continue;
        }
        uint16_t road = flags_at(cx, cy) & 0xa;
        uint16_t river = (uint8_t)CALLF(map_terrain, U16(cx), U16(cy)) & TERRAIN_RIVER;
        for (int d = 0; d < 8; d++) {
            int16_t ny = (int16_t)(direction_dy(d) + cy), nx = (int16_t)(direction_dx(d) + cx);
            int16_t type, owner = 0;
            if (!local_tile_open(nx, ny, ship, start_x, start_y, &type))
                continue;
            int16_t next = cost;
            if (!local_tile_allowed(nx, ny, &next, &owner))
                continue;
            if (path_nation() >= 0 && owner == path_nation() && (owner >= 4 || computer_player(owner)) &&
                (int16_t)CALLF(map_settlement_nation, U16(nx), U16(ny)) < 0) {
                AX = U16(nx);
                DX = U16(ny);
                CALLF0(unit_stack_at);
            }
            if ((road && (flags_at(nx, ny) & 0xa)) || data_word(PATH_FLAT_COST) ||
                (river && ((uint8_t)CALLF(map_terrain, U16(nx), U16(ny)) & TERRAIN_RIVER) && (nx == cx || ny == cy)))
                next++;
            else if (slow)
                next = (int16_t)(next + 3);
            else
                next = (int16_t)(next + terrain_move_cost(type) * 3);
            int16_t old = data_byte(cost_cell(nx, ny, left, top));
            if (old != 0 && old <= next)
                continue;
            set_data_byte(cost_cell(nx, ny, left, top), (uint8_t)next);
            queue_push(nx, ny);
        }
    } while (data_word(PATH_QUEUE_TAIL) != data_word(PATH_QUEUE_HEAD) && (int16_t)data_word(PATH_QUEUE_HEAD) < 0xe1);
}

/* The debug display: the costs on the map, the search's figures, a key (Z, X zoom, Escape ends
 * the display). */
static void debug_wait_key(uint16_t text)
{
    AX = 0xffff;
    DX = 0xc;
    BX = 0xc;
    call_far_function_popping(font_set_colors, 1, 0xc);
    AX = 5;
    DX = 0xbe;
    BX = PATH_DEBUG_SURFACE;
    call_far_function_popping(font_draw_text, 5, 0, text, SS, data_word(TINY_FONT), data_word(TINY_FONT + 2));
}
static int debug_key(int16_t *zoom_again)
{
    uint16_t key = CALLF(crt_toupper, CALLF0(key_read));
    *zoom_again = 0;
    if (key == 'Z') {
        int16_t zoom = (int16_t)(data_word(VIEW_ZOOM) - 1);
        set_data_word(VIEW_ZOOM, U16(zoom < 0 ? 0 : zoom));
        *zoom_again = 1;
    } else if (key == 'X') {
        int16_t zoom = (int16_t)(data_word(VIEW_ZOOM) + 1);
        set_data_word(VIEW_ZOOM, U16(zoom > 3 ? 3 : zoom));
        *zoom_again = 1;
    } else if (key == 0x1b)
        return 1;
    return 0;
}

static void local_search_body(void)
{
    enum { TEXT = 0x84, LIMIT = 0x86, START_Y = 0x88, START_X = 0x8a };
    int16_t start_x = local_int(START_X), start_y = local_int(START_Y);
    int debug = data_word(PATH_DEBUG_LOCAL) != 0 || debug_shown_for(0x10, path_nation());
    int16_t left = (int16_t)(target_x() - 8), top = (int16_t)(target_y() - 8);
    uint16_t type = data_word(PATH_UNIT_TYPE);
    int ship = is_ship_unit_type(type);
    int slow = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_MOVES)) <= 3;
    set_data_word(PATH_DISTANCE, 0);
    if (!(target_x() == (int16_t)data_word(PATH_COSTS_TARGET_X) && target_y() == (int16_t)data_word(PATH_COSTS_TARGET_Y) &&
          data_byte(cost_cell(start_x, start_y, left, top)) != 0))
        local_spread(start_x, start_y, left, top, ship, slow);
    int16_t best = -1;
    if (local_int(LIMIT) > (int16_t)data_word(PATH_DISTANCE)) {
        int16_t best_cost = 0x63, best_distance = 0x63;
        uint16_t road = flags_at(start_x, start_y) & 0xa;
        uint16_t river = (uint8_t)CALLF(map_terrain, U16(start_x), U16(start_y)) & TERRAIN_RIVER;
        int16_t here = data_byte(cost_cell(start_x, start_y, left, top));
        for (int d = 0; d < 8; d++) {
            int16_t ny = (int16_t)(direction_dy(d) + start_y), nx = (int16_t)(direction_dx(d) + start_x);
            int16_t tile_type, owner = 0;
            if (!local_tile_open(nx, ny, ship, start_x, start_y, &tile_type))
                continue;
            int16_t cost = data_byte(cost_cell(nx, ny, left, top));
            if (!local_tile_allowed(nx, ny, &cost, &owner))
                continue;
            if (cost == 0 || here <= cost)
                continue;
            int16_t step;
            if ((road && (flags_at(nx, ny) & 0xa)) ||
                (river && ((uint8_t)CALLF(map_terrain, U16(nx), U16(ny)) & TERRAIN_RIVER) && (start_x == nx || start_y == ny)))
                step = 1;
            else if (slow)
                step = 3;
            else
                step = (int16_t)(terrain_move_cost(terrain_type_at(nx, ny)) * 3);
            cost = (int16_t)(cost + step);
            if (cost > best_cost)
                continue;
            AX = U16(nx);
            DX = U16(ny);
            CALLF0(unit_stack_at);
            int16_t distance = (int16_t)CALLF(map_distance_between, U16(target_x()), U16(target_y()), U16(nx), U16(ny));
            if (cost < best_cost || distance < best_distance) {
                if (cost < best_cost)
                    best_cost = cost;
                best = (int16_t)d;
                best_distance = distance;
            }
        }
    }
    if (best < 0) {
        set_data_word(PATH_TARGET_X, data_word(PATH_COSTS_TARGET_X));
        set_data_word(PATH_TARGET_Y, data_word(PATH_COSTS_TARGET_Y));
    }
    if (debug) {
        int16_t again;
        do {
            set_data_word(VIEW_CENTRE_X, U16(start_x));
            set_data_word(VIEW_CENTRE_Y, U16(start_y));
            CALLF(map_view_redraw, 1);
            for (int16_t i = 0; i < 16; i++)
                for (int16_t j = 0; j < 16; j++) {
                    uint8_t cost = data_byte((uint16_t)(PATH_COSTS + i * 16 + j));
                    if (cost)
                        CALLF(map_tile_draw_number, U16(left + i), U16(top + j), cost, 0xf);
                }
            CALLF(crt_sprintf, local_address(TEXT), PATH_DEBUG_LOCAL_FORMAT, U16(target_x()), U16(target_y()), U16(start_x),
                  U16(start_y), local_word(LIMIT), U16(best));
            debug_wait_key(local_address(TEXT));
            if (debug_key(&again)) {
                set_data_word(PATH_DEBUG_LOCAL, 0);
                set_data_word(PATH_DEBUG_COARSE, 0);
            }
        } while (again);
        CALLF(map_view_redraw, 1);
    }
    result_word(U16(best));
}

static int local_search_quiet(void)
{
    return !(data_word(PATH_DEBUG_LOCAL) != 0 || debug_shown_for(0x10, path_nation()));
}

/* The direction of the first step from (x, y) towards PATH_TARGET_X/Y, or -1 (the target set back to
 * the one the costs are for): PATH_DISTANCE the cost from there (the search stops at `limit`). */
LIFTED_FAR_CHECKED_WHEN(path_local_search, local_search_quiet()) /* int (int x in AX, int y in DX, int limit in BX) */
{
    frame_enter(0x84);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(SI);
    local_search_body();
    SI = POP();
    frame_leave();
}

/* The cost of the way between two tiles less than 8 apart (0 for the same tile), for a land unit
 * or a ship (water), as no nation, the search stopping at `limit`; -1 if none. */
LIFTED_FAR_POPPING(path_local_distance, 6) /* int (int x in AX, int y in DX, int to_x in BX; int limit,
                                             int water, int to_y) */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX, to_x = (int16_t)BX;
    frame_enter(0xc);
    PUSH(AX);
    int16_t limit = frame_int(0), water = frame_int(1), to_y = frame_int(2);
    int16_t result = -1;
    if (abs16((int16_t)(x - to_x)) == 0 && abs16((int16_t)(y - to_y)) == 0)
        result = 0;
    else if (abs16((int16_t)(x - to_x)) < 8 && abs16((int16_t)(y - to_y)) < 8) {
        set_data_word(PATH_UNIT_TYPE, water == 0 ? SOLDIER : CARAVEL);
        set_data_word(PATH_TARGET_X, U16(to_x));
        set_data_word(PATH_TARGET_Y, U16(to_y));
        uint16_t nation = data_word(PATH_NATION);
        set_data_word(PATH_NATION, 0xffff);
        AX = U16(x);
        DX = U16(y);
        BX = U16(limit);
        result = (int16_t)CALLF0(path_local_search);
        set_data_word(PATH_NATION, nation);
        if (result >= 0)
            result = (int16_t)data_word(PATH_DISTANCE);
    }
    frame_leave();
    result_word(U16(result));
}

/* ---- the coarse search ---- */

static uint8_t coarse_grid_bits(int ship, int16_t cx, int16_t cy)
{
    return data_byte((uint16_t)((ship ? PATH_SEA_GRID : PATH_LAND_GRID) + cx * 0x12 + cy));
}

/* The cell of (x, y) if a tile of it reaches (x, y) (8), or the neighbouring cell nearest whose
 * tile does (its direction): to PATH_TARGET_X/Y (in cells). Whether found. */
LIFTED_NEAR(path_coarse_cell_near_tile) /* int (int x in AX, int y in DX, int water in BX) */
{
    enum { TILE_X = 2, TILE_Y = 6 };
    int16_t x = (int16_t)AX, y = (int16_t)DX, water = (int16_t)BX;
    frame_enter(0x14);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(SI);
    int16_t direction = -1;
    int16_t cx = (int16_t)(x >> 2), cy = (int16_t)(y >> 2);
    if (coarse_grid_bits(water != 0, cx, cy))
        direction = 8;
    if (direction == 8) {
        AX = U16(cx * 4 + 1);
        DX = U16(cy * 4 + 1);
        BX = local_address(TILE_X);
        if (!call_near_function_popping(path_coarse_cell_find_tile, 2, U16(water), local_address(TILE_Y)))
            direction = -1;
        else {
            AX = local_word(TILE_X);
            DX = local_word(TILE_Y);
            BX = U16(x);
            if ((int16_t)call_far_function_popping(path_local_distance, 3, 0x12, U16(water), U16(y)) < 0)
                direction = -1;
        }
    }
    if (direction < 0) {
        int16_t best = 0x63;
        for (int d = 0; d < 8; d++) {
            int16_t ny = (int16_t)(direction_dy(d) + cy), nx = (int16_t)(direction_dx(d) + cx);
            if (nx < 0 || nx >= 0xf || ny < 0 || ny >= 0x12 || !coarse_grid_bits(water != 0, nx, ny))
                continue;
            set_local_word(TILE_Y, ny * 4 + 1);
            set_local_word(TILE_X, nx * 4 + 1);
            int16_t distance = (int16_t)CALLF(map_distance, U16(x - local_int(TILE_X)), U16(y - local_int(TILE_Y)));
            if (distance >= best)
                continue;
            AX = local_word(TILE_X);
            DX = local_word(TILE_Y);
            BX = local_address(TILE_X);
            if (!call_near_function_popping(path_coarse_cell_find_tile, 2, U16(water), local_address(TILE_Y)))
                continue;
            AX = local_word(TILE_X);
            DX = local_word(TILE_Y);
            BX = U16(x);
            if ((int16_t)call_far_function_popping(path_local_distance, 3, 0x12, U16(water), U16(y)) < 0)
                continue;
            best = distance;
            direction = (int16_t)d;
        }
    }
    if (direction >= 0) {
        set_data_word(PATH_TARGET_X, U16(direction_dx(direction) + cx));
        set_data_word(PATH_TARGET_Y, U16(direction_dy(direction) + cy));
    }
    SI = POP();
    frame_leave();
    result_word(direction >= 0 ? 1 : 0);
}

static void coarse_search_body(void)
{
    enum { TEXT = 0x54, TILE_Y = 0x5e, TILE_X = 0x5a, BEST_DIRECTION = 0x62, SHOWN_X = 0x6e, SHOWN_Y = 0x72,
           TO_X = 0x7c, START_Y = 0x7e, START_X = 0x80 };
    int found = 0;
    int debug = data_word(PATH_DEBUG_COARSE) != 0 || debug_shown_for(0x20, path_nation());
    int16_t to_x = local_int(TO_X), to_y = frame_int(0);
    set_data_word(PATH_TARGET_X, U16(to_x));
    set_data_word(PATH_TARGET_Y, U16(to_y));
    int ship = is_ship_unit_type(data_word(PATH_UNIT_TYPE));
    AX = local_word(START_X);
    DX = local_word(START_Y);
    BX = U16(ship);
    int moved = 0;
    if (!call_near_function(path_coarse_cell_near_tile, 0)) {
        set_data_word(PATH_TARGET_X, U16(to_x));
        set_data_word(PATH_TARGET_Y, U16(to_y));
    } else {
        /* the start cell; the target's (its cell, or the start's when none) */
        set_data_word(PATH_START_CELL_X, data_word(PATH_TARGET_X));
        set_local_word(START_X, data_word(PATH_TARGET_X));
        set_data_word(PATH_START_CELL_Y, data_word(PATH_TARGET_Y));
        set_local_word(START_Y, data_word(PATH_TARGET_Y));
        AX = U16(to_x);
        DX = U16(to_y);
        BX = U16(ship);
        call_near_function(path_coarse_cell_near_tile, 0);
        CALLF(crt_memset, PATH_CELL_STEPS, 0, 0x10e);
        set_data_word(PATH_QUEUE_HEAD, 0);
        set_data_byte(PATH_QUEUE_X, data_byte(PATH_TARGET_X));
        set_data_byte(PATH_QUEUE_Y, data_byte(PATH_TARGET_Y));
        set_data_word(PATH_QUEUE_TAIL, 1);
        set_data_byte((uint16_t)(PATH_CELL_STEPS + (int16_t)data_word(PATH_TARGET_X) * 0x12 + (int16_t)data_word(PATH_TARGET_Y)), 1);
        int16_t steps = 0;
        do {
            uint16_t head = data_word(PATH_QUEUE_HEAD);
            int16_t cx = data_byte((uint16_t)(PATH_QUEUE_X + head)), cy = data_byte((uint16_t)(PATH_QUEUE_Y + head));
            set_data_word(PATH_QUEUE_HEAD, (uint8_t)(head + 1));
            if (local_int(START_X) == cx && local_int(START_Y) == cy) {
                found = 1;
                break;
            }
            steps = data_byte((uint16_t)(PATH_CELL_STEPS + cx * 0x12 + cy));
            uint8_t bits = coarse_grid_bits(ship, cx, cy);
            for (int d = 0; d < 8; d++) {
                if (!(bits & 1 << d))
                    continue;
                int16_t ny = (int16_t)(direction_dy(d) + cy), nx = (int16_t)(direction_dx(d) + cx);
                uint16_t cell = (uint16_t)(PATH_CELL_STEPS + nx * 0x12 + ny);
                if (data_byte(cell) != 0)
                    continue;
                set_data_byte(cell, (uint8_t)(steps + 1));
                queue_push(nx, ny);
            }
        } while (data_word(PATH_QUEUE_TAIL) != data_word(PATH_QUEUE_HEAD));
        if (found) {
            /* the neighbouring cell fewest steps from the target (then the nearest to it) */
            int16_t best = 0x63;
            set_local_word(BEST_DIRECTION, -1);
            uint8_t bits = coarse_grid_bits(ship, local_int(START_X), local_int(START_Y));
            for (int d = 0; d < 8; d++) {
                if (!(bits & 1 << d))
                    continue;
                int16_t ny = (int16_t)(direction_dy(d) + local_int(START_Y)), nx = (int16_t)(direction_dx(d) + local_int(START_X));
                int16_t value = data_byte((uint16_t)(PATH_CELL_STEPS + nx * 0x12 + ny));
                if (value == 0)
                    continue;
                if (value < best) {
                    best = value;
                    set_local_word(BEST_DIRECTION, d);
                    steps = (int16_t)CALLF(map_distance_between, U16(to_x), U16(to_y), U16(nx * 4 + 1), U16(ny * 4 + 1));
                } else if (value == best) {
                    int16_t distance = (int16_t)CALLF(map_distance_between, U16(to_x), U16(to_y), U16(nx * 4 + 1),
                                                      U16(ny * 4 + 1));
                    if (distance < steps) {
                        set_local_word(BEST_DIRECTION, d);
                        steps = distance;
                    }
                }
            }
            if (local_int(BEST_DIRECTION) >= 0) {
                int d = local_int(BEST_DIRECTION);
                set_local_word(TILE_Y, (direction_dy(d) + local_int(START_Y)) * 4 + 1);
                set_local_word(TILE_X, (direction_dx(d) + local_int(START_X)) * 4 + 1);
                set_local_word(SHOWN_X, local_word(TILE_X));
                set_local_word(SHOWN_Y, local_word(TILE_Y));
                moved = 1;
                AX = local_word(TILE_X);
                DX = local_word(TILE_Y);
                BX = local_address(TILE_X);
                call_near_function_popping(path_coarse_cell_find_tile, 2, U16(ship), local_address(TILE_Y));
            }
        }
        if (moved) {
            set_data_word(PATH_TARGET_X, local_word(TILE_X));
            set_data_word(PATH_TARGET_Y, local_word(TILE_Y));
        } else {
            set_data_word(PATH_TARGET_X, U16(to_x));
            set_data_word(PATH_TARGET_Y, U16(to_y));
        }
        if (debug) {
            int16_t again;
            do {
                set_data_word(VIEW_CENTRE_X, local_word(START_X));
                set_data_word(VIEW_CENTRE_Y, local_word(START_Y));
                CALLF(map_view_redraw, 1);
                for (int16_t j = 0; j < 0x12; j++)
                    for (int16_t i = 0; i < 0xf; i++) {
                        uint8_t value = data_byte((uint16_t)(PATH_CELL_STEPS + i * 0x12 + j));
                        if (value)
                            CALLF(map_tile_draw_number, U16(i * 4 + 1), U16(j * 4 + 1), value, 0xf);
                    }
                int d = local_int(BEST_DIRECTION);
                CALLF(crt_sprintf, local_address(TEXT), PATH_DEBUG_COARSE_FORMAT, U16(d), U16(direction_dx(d)), U16(direction_dy(d)),
                      local_word(TILE_X), local_word(TILE_Y), local_word(SHOWN_X), local_word(SHOWN_Y), U16(local_int(START_X) << 2), U16(local_int(START_Y) << 2));
                debug_wait_key(local_address(TEXT));
                if (debug_key(&again)) {
                    debug = 0;
                    set_data_word(PATH_DEBUG_LOCAL, 0);
                    set_data_word(PATH_DEBUG_COARSE, 0);
                }
            } while (again);
            CALLF(map_view_redraw, 1);
        }
    }
    if (debug)
        set_data_word(PATH_DEBUG_LOCAL, 1);
    result_word(U16(found));
}

static int coarse_search_quiet(void)
{
    return !(data_word(PATH_DEBUG_COARSE) != 0 || debug_shown_for(0x20, path_nation()));
}

/* Over the coarse grid from the cell of (x, y) to that of the target (to_x, to_y): PATH_TARGET_X/Y
 * set to a tile of the next cell on the way (or to the target). Whether the start is reached. */
LIFTED_FAR_CHECKED_WHEN_POPPING(path_coarse_search, 2, coarse_search_quiet()) /* int (int x in AX, int y in DX,
                                                                                 int to_x in BX; int to_y) */
{
    frame_enter(0x7a);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(SI);
    coarse_search_body();
    SI = POP();
    frame_leave();
}

/* ---- a unit's step ---- */

static void use_up_moves(int16_t unit) { CALLF(unit_use_up_moves, U16(unit)); }

/* Whether a computer player's unit going somewhere (AI_GO_TO, not plan '9') would step back the
 * way it came. */
static int steps_back(int16_t unit, int16_t direction)
{
    int8_t last = (int8_t)data_byte(unit_field(unit, UNIT_AI_DIRECTION));
    return last >= 0 && (int16_t)(int8_t)(last ^ 4) == direction;
}

/* The step nearest to the target (the King's units and others with no path): by the distance
 * after the step (counted the longer axis twice) and the step's cost; a human player's units only
 * steps that bring them nearer. 8 for none. */
static int16_t nearest_step(int16_t unit, int16_t x, int16_t y, int16_t nation, int ship, int human, int16_t goto_x,
                            int16_t goto_y)
{
    int16_t dx = (int16_t)(data_word(PATH_TARGET_X) - x), dy = (int16_t)(data_word(PATH_TARGET_Y) - y);
    (void)dx;
    int16_t adx = abs16((int16_t)((int16_t)data_word(PATH_TARGET_X) - x));
    int16_t ady = abs16((int16_t)((int16_t)data_word(PATH_TARGET_Y) - y));
    int16_t now = (int16_t)((ady >= adx ? ady : adx) + ady + adx);
    int16_t best = 0x270f, direction = 8;
    uint16_t road = flags_at(x, y) & 0xa;
    uint16_t river = (uint8_t)CALLF(map_terrain, U16(x), U16(y)) & TERRAIN_RIVER;
    CALLF(map_open_tile_near_foreigners, U16(x), U16(y), U16(nation));
    for (int d = 0; d < 8; d++) {
        int16_t nx = (int16_t)(direction_dx(d) + x), ny = (int16_t)(direction_dy(d) + y);
        int16_t left_x = abs16((int16_t)((int16_t)data_word(PATH_TARGET_X) - x - direction_dx(d)));
        int16_t left_y = abs16((int16_t)(dy - direction_dy(d)));
        int16_t after = (int16_t)((left_y >= left_x ? left_y : left_x) + left_y + left_x);
        if (human && after > now)
            continue;
        if (!inner_tile(nx, ny))
            continue;
        int16_t type = terrain_type_at(nx, ny);
        int16_t owner = (int16_t)CALLF(map_owner_nation, U16(nx), U16(ny));
        int water = type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE;
        int open = !(owner >= 0 && owner != nation) && ship == water && (!ship || region_at(nx, ny) == 1);
        if (!open && ((int16_t)CALLF(map_colony_nation, U16(nx), U16(ny)) != nation || goto_x != nx || goto_y != ny))
            continue;
        int16_t cost;
        /* (the original's brackets make every east-west step cost 1, river or not: FIX_PATH puts
         * them as the local search has them) */
        int along = fix_enabled(FIX_PATH) ? (x == nx || y == ny) : x == nx;
        if ((road && (flags_at(nx, ny) & 0xa)) ||
            (river && ((uint8_t)CALLF(map_terrain, U16(nx), U16(ny)) & TERRAIN_RIVER) && along) ||
            (!fix_enabled(FIX_PATH) && y == ny))
            cost = 1;
        else if ((uint8_t)CALLF(unit_movement_points, U16(unit)) > 1)
            cost = (int16_t)(terrain_move_cost(type) * 3);
        else
            cost = 3;
        cost = (int16_t)(cost + after * 4 + left_y + left_x);
        if (cost >= best)
            continue;
        direction = (int16_t)d;
        best = cost;
    }
    return direction;
}

static int16_t goto_direction(int16_t unit, int debug)
{
    int16_t goto_x = data_byte(unit_field(unit, UNIT_GOTO_X)), goto_y = data_byte(unit_field(unit, UNIT_GOTO_Y));
    int16_t x = data_byte(unit_field(unit, UNIT_X)), y = data_byte(unit_field(unit, UNIT_Y));
    uint8_t type = data_byte(unit_field(unit, UNIT_TYPE));
    set_data_word(PATH_UNIT_TYPE, type);
    int ship = type >= CARAVEL && type <= MAN_O_WAR;
    if (!inner_tile(goto_x, goto_y) || (goto_x == x && goto_y == y))
        return -1;
    int16_t nation = data_byte(unit_field(unit, UNIT_NATION)) & 0xf;
    int human = !computer_player(nation);
    int16_t dx = (int16_t)(goto_x - x), dy = (int16_t)(goto_y - y);
    if (abs16(dx) <= 1 && abs16(dy) <= 1) {
        AX = U16(dx);
        DX = U16(dy);
        return (int16_t)CALLF0(direction_from_delta);
    }
    int16_t direction;
    int local_failed = 0;
    if (abs16(dx) < 7 && abs16(dy) < 7) {
        set_data_word(PATH_TARGET_X, U16(goto_x));
        set_data_word(PATH_TARGET_Y, U16(goto_y));
        AX = U16(x);
        DX = U16(y);
        BX = 0x3e7;
        direction = (int16_t)CALLF0(path_local_search);
        if (direction >= 0) {
            if (debug)
                goto_debug(PATH_DEBUG_TWO, direction, goto_x, goto_y);
            return direction;
        }
        local_failed = 1;
    }
    AX = U16(x);
    DX = U16(y);
    BX = U16(goto_x);
    int found = call_far_function_popping(path_coarse_search, 1, U16(goto_y)) != 0;
    direction = -1;
    int nearest = 1;
    if (found || !local_failed) {
        AX = U16(x);
        DX = U16(y);
        BX = 0x3e6;
        direction = (int16_t)CALLF0(path_local_search);
        if (direction < 0) {
            set_data_word(PATH_TARGET_Y, U16(data_word(PATH_START_CELL_Y) * 4 + 1));
            set_data_word(PATH_TARGET_X, U16(data_word(PATH_START_CELL_X) * 4 + 1));
            AX = data_word(PATH_TARGET_X);
            DX = data_word(PATH_TARGET_Y);
            BX = PATH_TARGET_X;
            call_near_function_popping(path_coarse_cell_find_tile, 2, U16(ship), PATH_TARGET_Y);
            AX = U16(x);
            DX = U16(y);
            BX = 0x3e6;
            direction = (int16_t)CALLF0(path_local_search);
        }
        if (direction >= 0) {
            if (data_byte(unit_field(unit, UNIT_MOVES_USED)) != 0 &&
                data_byte(unit_field(unit, UNIT_ORDERS)) == ORDERS_AI_GO_TO &&
                data_byte(unit_field(unit, UNIT_AI_PLAN)) != '9' && steps_back(unit, direction)) {
                set_data_word(PATH_TARGET_X, U16(goto_x));
                set_data_word(PATH_TARGET_Y, U16(goto_y));
                if (debug)
                    goto_debug(PATH_DEBUG_THREE, direction, goto_x, goto_y);
            } else {
                if (debug)
                    goto_debug(PATH_DEBUG_FOUR, (int16_t)data_word(PATH_TARGET_X), (int16_t)data_word(PATH_TARGET_Y), direction);
                nearest = 0;
            }
        }
    }
    if (!nearest || (data_byte(unit_field(unit, UNIT_NATION)) & 0xf) >= 4)
        return direction;
    /* no path: the nearest step */
    dy = (int16_t)(data_word(PATH_TARGET_Y) - y);
    dx = (int16_t)(data_word(PATH_TARGET_X) - x);
    if (dx == 0 && dy == 0) {
        set_data_byte(unit_field(unit, UNIT_ORDERS), 0);
        if (!human && type >= CARAVEL && type <= MAN_O_WAR) {
            CALLF(ship_lift_with_passengers, U16(unit));
            CALLF(unit_stack_move_to, U16(unit), data_byte(unit_field(unit, UNIT_GOTO_X)),
                  data_byte(unit_field(unit, UNIT_GOTO_Y)));
        }
        use_up_moves(unit);
        if (debug)
            goto_debug(PATH_DEBUG_FIVE, (int16_t)data_word(PATH_TARGET_X), (int16_t)data_word(PATH_TARGET_Y), direction);
        return direction;
    }
    direction = nearest_step(unit, x, y, nation, ship, human, goto_x, goto_y);
    if (steps_back(unit, direction)) {
        direction = -1;
        if (data_byte(unit_field(unit, UNIT_ORDERS)) == ORDERS_AI_GO_TO &&
            data_byte(unit_field(unit, UNIT_AI_PLAN)) != '9') {
            /* a random step instead, up to 8 tries */
            for (int tries = 0; direction < 0 && tries < 8; tries++) {
                direction = random_number(0, 7);
                int16_t nx = (int16_t)(direction_dx(direction) + x), ny = (int16_t)(direction_dy(direction) + y);
                int16_t owner = (int16_t)CALLF(map_owner_nation, U16(nx), U16(ny));
                if (owner >= 0 && owner != nation)
                    direction = -1;
                else {
                    int16_t water = (int16_t)CALLF(map_is_water, U16(nx), U16(ny));
                    if (water != ship || (water && region_at(nx, ny) != 1) || !inner_tile(nx, ny))
                        direction = -1;
                }
            }
        }
        if (direction < 0)
            use_up_moves(unit);
    }
    if (debug)
        goto_debug(PATH_DEBUG_SIX, direction, (int8_t)data_byte(unit_field(unit, UNIT_AI_DIRECTION)), 0);
    if (direction == 8) {
        use_up_moves(unit);
        direction = -1;
        if (debug)
            goto_debug(PATH_DEBUG_SEVEN, 0, 0, 0);
    }
    return direction;
}

static int goto_reported(int16_t unit)
{
    return (debug_flags() & DEBUG_REPORT_GOTO_STEPS) &&
           (data_word(REVEAL_MAP) != 0 ||
            (data_byte(unit_field(unit, UNIT_NATION)) & 0xf) == data_byte(VIEWING_NATION));
}

/* The direction a unit going somewhere (UNIT_GOTO_X/Y) steps in next, or -1 (kept in
 * UNIT_AI_DIRECTION; the debug displays turned off). */
LIFTED_FAR_CHECKED_WHEN(unit_goto_direction, !goto_reported((int16_t)AX)) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    frame_enter(0x46);
    PUSH(AX);
    PUSH(SI);
    int16_t direction = goto_direction(unit, goto_reported(unit));
    set_data_word(PATH_DEBUG_LOCAL, 0);
    set_data_word(PATH_DEBUG_COARSE, 0);
    set_data_byte(unit_field(unit, UNIT_AI_DIRECTION), (uint8_t)direction);
    SI = POP();
    frame_leave();
    result_word(U16(direction));
}
