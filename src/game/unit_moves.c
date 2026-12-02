/* Unit moves (overlay 07): whether a unit may step onto a tile, room on the ships of a stack, the
 * units made for a moment (a colony's fort firing, the trade route editor's pictures). */
#include "natives.h"    /* (the frame and result helpers) */

/* ---- units made for a moment ---- */

/* The colony gun's unit type (COLONY_GUN) set up for a shot: no name, the icon, the strength
 * (combat and attack), no moves nor holds, no guns, cost 1. */
LIFTED_FAR(colony_gun_type_set) /* void (int icon, int strength) */
{
    uint16_t type = (uint16_t)(UNIT_TYPES + COLONY_GUN * UNIT_TYPE_SIZE);
    set_data_word((uint16_t)(type + UNIT_TYPE_NAME), 0);
    set_data_byte((uint16_t)(type + UNIT_TYPE_ICON), (uint8_t)arg_far(0));
    set_data_byte((uint16_t)(type + UNIT_TYPE_COMBAT), (uint8_t)arg_far(1));
    set_data_byte((uint16_t)(type + UNIT_TYPE_ATTACK), (uint8_t)arg_far(1));
    set_data_byte((uint16_t)(type + UNIT_TYPE_CARGO), 0);
    set_data_byte((uint16_t)(type + UNIT_TYPE_MOVES), 0);
    set_data_byte((uint16_t)(type + UNIT_TYPE_GUNS), 0);
    set_data_byte((uint16_t)(type + UNIT_TYPE_COST), 1);
    AX = 0;
    result_none();
}

/* A new unit at the end of the table for the nation (unit_set_nation), not counted by the
 * nation's records: its index. */
static int16_t append_unit(uint16_t nation)
{
    int16_t unit = (int16_t)data_word(UNIT_COUNT);
    set_data_word(UNIT_COUNT, U16(unit + 1));
    set_local_word(2, U16(unit));
    CALLF(unit_set_nation, U16(unit), nation);
    return unit;
}

static void put_on_tile(int16_t unit, uint16_t x, uint16_t y)
{
    AX = U16(unit);
    DX = x;
    BX = y;
    CALLF0(unit_put_on_tile);
}

/* A colony's guns as a unit of the nation at x, y (its type COLONY_GUN set up with the icon and
 * the strength), for the moment of a shot: its index. */
static void colony_gun_unit_create_body(void)
{
    uint16_t icon = frame_arg(0), x = frame_arg(1), y = frame_arg(2), nation = frame_arg(3), strength = frame_arg(4);
    CALLF(colony_gun_type_set, icon, strength);
    int16_t unit = append_unit(nation);
    set_unit_byte(unit, UNIT_TYPE, COLONY_GUN);
    set_unit_byte(unit, UNIT_HOME_VILLAGE, 0xff);
    set_unit_byte(unit, UNIT_UNKNOWN_07, 0x2d);
    set_unit_byte(unit, UNIT_CARGO_COUNT, 0);
    put_on_tile(unit, x, y);
    result_word_keeping_void(U16(unit));
}

LIFTED_FAR(colony_gun_unit_create) /* int (int icon, int x, int y, int nation, int strength) */
{
    frame_enter_saving(2, 0);
    colony_gun_unit_create_body();
    frame_leave();
}

/* A unit off the map (x = y = 255) to be drawn in a menu: a caravel if `ship`, else a colonist,
 * of the nation, put on the tile x, y: its index. */
static void display_unit_create_body(void)
{
    uint16_t ship = frame_arg(0), x = frame_arg(1), y = frame_arg(2), nation = frame_arg(3);
    int16_t unit = append_unit(nation);
    set_unit_byte(unit, UNIT_X, 0xff);
    set_unit_byte(unit, UNIT_Y, 0xff);
    set_unit_byte(unit, UNIT_TYPE, ship ? CARAVEL : COLONIST);
    set_unit_byte(unit, UNIT_HOME_VILLAGE, 0xff);
    set_unit_byte(unit, UNIT_CARGO_COUNT, 0);
    put_on_tile(unit, x, y);
    result_word_keeping_void(U16(unit));
}

LIFTED_FAR(display_unit_create) /* int (int ship, int x, int y, int nation) */
{
    frame_enter_saving(2, 0);
    display_unit_create_body();
    frame_leave();
}

/* The last unit removed if it is a colony's guns. */
LIFTED_FAR(colony_gun_unit_delete) /* void (void) */
{
    int16_t last = (int16_t)(data_word(UNIT_COUNT) - 1);
    if (unit_type_of(last) == COLONY_GUN)
        CALLF(unit_delete, U16(last));
    result_none();
}

/* ---- room on ships ---- */

/* The room left on the ships of the unit's stack (unit_first_on_tile's order; with `last`, the
 * unit moved to the bottom of the stack first) once its land units have boarded them (each on the
 * first ship with room enough): 0 if one of them finds none or there is no ship; otherwise the
 * room of the first ship (the last one with `last`) that has `size` holds free, or 0. */
static void unit_stack_find_ship_room_body(void)
{
    int16_t unit = (int16_t)frame_arg(0);
    uint8_t size = (uint8_t)frame_arg(1);
    uint16_t last = frame_arg(2);
    uint8_t room[512];
    int16_t ships = 0;
    uint16_t found = 0;
    if (last)
        CALLF(unit_move_to_bottom_of_stack, U16(unit));
    for (int16_t other = first_unit_on_tile(unit); other >= 0; other = next_unit_on_tile(other))
        if (unit_is_ship(other) && ships < 512)
            room[ships++] = (uint8_t)(unit_type_byte_of_unit(other, UNIT_TYPE_CARGO) - unit_byte(other, UNIT_CARGO_COUNT));
    for (int16_t other = first_unit_on_tile(unit); other >= 0; other = next_unit_on_tile(other)) {
        if (unit_is_ship(other))
            continue;
        uint8_t needs = unit_type_byte_of_unit(other, UNIT_TYPE_TRANSPORT_SIZE);
        if (needs >= 99)
            continue;
        int boarded = 0;
        for (int16_t i = 0; !boarded && i < ships; i++)
            if (room[i] >= needs) {
                room[i] = (uint8_t)(room[i] - needs);
                boarded = 1;
            }
        if (!boarded) {
            result_word_keeping_void(0);
            return;
        }
    }
    if (ships) {
        if (last) {
            if (room[ships - 1] >= size)
                found = room[ships - 1];
        } else {
            for (int16_t i = 0; found == 0 && i < ships; i++)
                if (room[i] >= size)
                    found = room[i];
        }
    }
    result_word_keeping_void(found);
}

LIFTED_FAR(unit_stack_find_ship_room) /* int (int unit, int size, int last) */
{
    frame_enter_saving(0x4e, 1);
    unit_stack_find_ship_room_body();
    frame_leave();
}

/* ---- whether a unit may move ---- */

/* Refusals (MOVE_REFUSAL) unit_check_move gives, its callers ask or tell the player about. */
enum {
    REFUSAL_DISEMBARK = 2,          /* a land unit aboard could land there (MOVE_DISEMBARKER) */
    REFUSAL_DISEMBARK_ROUGH = 3,    /* the same on a tile with the terrain bit 0x40 */
    REFUSAL_OFF_THE_MAP = 4,        /* a ship sailing off the map's edge */
    REFUSAL_HIGH_SEAS = 5,          /* a ship sailing east on the high seas (to Europe?) */
    REFUSAL_FOREIGN_SHIPS = 7,      /* other nation's ships there (a warship may attack) */
    REFUSAL_INLAND_WATER = 8,       /* a ship onto a lake (not the ocean's region) */
    REFUSAL_FOREIGN_LAND = 9,       /* landing on another nation's land */
    MOVE_DISEMBARKER = 0x9e50,              /* word: the unit aboard that could land (REFUSAL_DISEMBARK) */
};

/* Whether the unit (AX) may step onto x (DX), y (BX) as an ordinary move: 1, or 0 with the reason
 * in MOVE_REFUSAL (0 when none needs telling). The unit is lifted off its tile meanwhile (and put
 * back). A land unit boards a ship of its nation with room; a ship enters a coastal colony (an
 * own one, a foreign one or a village's tile: not a free land tile: there its passengers would
 * land), the ocean (another nation's ships let only a privateer, a frigate or a man-of-war by),
 * not the high seas eastwards unless going somewhere. */
static void unit_check_move_body(void)
{
    enum { UNIT = 0x22, X = 0x20, Y = 0x1e };
    int16_t unit = (int16_t)local_word(UNIT), x = (int16_t)local_word(X), y = (int16_t)local_word(Y);
    int16_t result = 0;
    set_data_word(MOVE_REFUSAL, 0);
    if (y < 1 || (int16_t)data_word(MAP_HEIGHT) - 1 <= y) {
        result_word_keeping_void(0);
        return;
    }
    if ((int16_t)data_word(MAP_WIDTH) - 1 <= x || x < 1) {
        if (unit_is_ship(unit))
            set_data_word(MOVE_REFUSAL, REFUSAL_OFF_THE_MAP);
        result_word_keeping_void(0);
        return;
    }
    int16_t ux = unit_byte(unit, UNIT_X), uy = unit_byte(unit, UNIT_Y);
    int16_t settlement = (int16_t)CALLF(map_settlement_nation, U16(x), U16(y));
    int16_t owner = (int16_t)CALLF(map_owner_nation, U16(x), U16(y));
    int16_t nation = unit_nation_of(unit);
    CALLF(unit_lift_from_map, U16(unit));
    uint16_t terrain = CALLF(map_terrain, U16(x), U16(y)) & 0xff;
    uint16_t to = terrain & 0x1f;
    uint16_t from = CALLF(map_terrain, U16(ux), U16(uy)) & 0x1f;
    int ship = unit_is_ship(unit);
    if (is_water_type(to) && !ship) {
        int16_t stack = stack_at(x, y);
        if (stack < 0 || unit_nation_of(stack) != nation ||
            !CALLF(unit_stack_find_ship_room, U16(stack), unit_type_byte_of_unit(unit, UNIT_TYPE_TRANSPORT_SIZE), 0))
            goto done;
    }
    if (!is_water_type(to)) {
        if (!ship) {
            /* a land unit: landing from a ship on another nation's land */
            if (is_water_type(from) && owner >= 0 && owner != nation) {
                set_data_word(MOVE_REFUSAL, REFUSAL_FOREIGN_LAND);
                goto done;
            }
        } else if (settlement < 0) {
            /* a ship onto free land: one of its passengers may land */
            if (owner >= 0 && owner != nation)
                goto done;
            if (!is_water_type(from) && (int16_t)CALLF(map_colony_nation, U16(ux), U16(uy)) < 0)
                goto done;
            int16_t lander = -1;
            for (int16_t other = first_unit_on_tile(unit); lander < 0 && other >= 0;) {
                set_local_word(UNIT, U16(other));
                if (unit_type_byte_of_unit(other, UNIT_TYPE_TRANSPORT_SIZE) < 99 &&
                    unit_byte(other, UNIT_MOVES_USED) < (uint8_t)CALLF(unit_movement_points, U16(other)))
                    lander = other;
                other = next_unit_on_tile(other);
                set_local_word(UNIT, U16(other));
            }
            set_local_word(UNIT, U16(unit));
            if (lander >= 0) {
                set_data_word(MOVE_DISEMBARKER, U16(lander));
                set_data_word(MOVE_REFUSAL, terrain & 0x40 ? REFUSAL_DISEMBARK_ROUGH : REFUSAL_DISEMBARK);
            }
            goto done;
        }
    }
    if (ship) {
        if (is_water_type(to)) {
            if ((uint8_t)CALLF(map_region, U16(x), U16(y)) != 1) {
                set_data_word(MOVE_REFUSAL, REFUSAL_INLAND_WATER);
                goto done;
            }
            int16_t others = (int16_t)CALLF(map_unit_nation, U16(x), U16(y));
            uint8_t type = unit_type_of(unit);
            if (others >= 0 && others != nation && !(type >= PRIVATEER && type <= MAN_O_WAR)) {
                set_data_word(MOVE_REFUSAL, REFUSAL_FOREIGN_SHIPS);
                goto done;
            }
        }
        if (to == TERRAIN_SEA_LANE && from == TERRAIN_SEA_LANE && ux < x && unit_byte(unit, UNIT_ORDERS) != ORDERS_GO_TO &&
            unit_byte(unit, UNIT_ORDERS) != ORDERS_TRADE_ROUTE) {
            set_data_word(MOVE_REFUSAL, REFUSAL_HIGH_SEAS);
            goto done;
        }
    }
    result = 1;
done:
    CALLF(unit_stack_move_to, U16(unit), U16(ux), U16(uy));
    result_word_keeping_void(U16(result));
}

LIFTED_FAR(unit_check_move) /* int (int unit in AX, int x in DX, int y in BX) */
{
    frame_enter_saving(0x1c, 0);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(SI);
    unit_check_move_body();
    frame_leave();
}

/* ---- the player's moves ---- */

/* The unit steps in the direction (DIRECTION_DX, DIRECTION_DY): unit_try_move_to the tile. */
static void unit_try_move_in_direction_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), direction = (int16_t)frame_arg(1);
    int16_t y = (int16_t)(direction_dy(direction) + unit_byte(unit, UNIT_Y));
    int16_t x = (int16_t)(direction_dx(direction) + unit_byte(unit, UNIT_X));
    result_word_keeping_void(CALLF(unit_try_move_to, U16(unit), U16(x), U16(y)));
}

LIFTED_FAR_UNCHECKED(unit_try_move_in_direction) /* int (int unit, int direction) */
{
    frame_enter_saving(0, 1);
    unit_try_move_in_direction_body();
    frame_leave();
}

/* GAME.TXT sections of the refusals. */
enum {
    MOVE_NO_DOCKS_SECTION = 0x13e2,         /* "NODOCKS" */
    MOVE_LANDFALL_SECTION = 0x13ea,         /* "LANDFALL": a unit aboard may land */
    MOVE_LANDFALL_2_SECTION = 0x13f3,       /* "LANDFALL2" */
    MOVE_EUROPE_NOT_LEAVE_SECTION = 0x13fd, /* "EUROPENOTLEAVE": no sailing to Europe after the declaration */
    MOVE_SAIL_HOME_SECTION = 0x140c,        /* "SAILHOME" */
    MOVE_SHIP_COMBAT_SECTION = 0x1415,      /* "SHIPCOMBAT" */
    MOVE_SHIP_LAKE_SECTION = 0x1420,        /* "SHIPLAKE" */
    MOVE_LAND_FIRST_SECTION = 0x1429,       /* "LANDFIRST" */
    PLAYER_FLAG_LANDFALL = 0x80,            /* PLAYER_FLAGS: the nation has made landfall (named its country) */
};

/* The player's selected unit (HEADER_UNIT_INDEX) steps by dx, dy, or the player is told why not,
 * asked whether a unit aboard should land (it then goes, the others aboard waiting for orders) or
 * whether the ship should sail to Europe. The first move next to land asks the country's name.
 * Returns 1 when the unit did not move. */
static void selected_unit_move_by_body(void)
{
    int16_t dx = (int16_t)frame_arg(0), dy = (int16_t)frame_arg(1);
    int16_t unit = (int16_t)data_word(HEADER_UNIT_INDEX);
    int16_t x = (int16_t)(unit_byte(unit, UNIT_X) + dx), y = (int16_t)(unit_byte(unit, UNIT_Y) + dy);
    AX = U16(unit);
    DX = U16(x);
    BX = U16(y);
    if (!CALLF0(unit_check_move)) {
        int16_t refusal = (int16_t)data_word(MOVE_REFUSAL), answer;
        switch (refusal) {
        case 1:
            AX = MOVE_NO_DOCKS_SECTION;
            BX = GAME_TEXT_FILE;
            DX = 0;
            CALLF0(message_show);
            result_word_keeping_void(1);
            return;
        case REFUSAL_DISEMBARK:
        case REFUSAL_DISEMBARK_ROUGH:
            answer = (int16_t)show_with_advisor(refusal == REFUSAL_DISEMBARK ? MOVE_LANDFALL_SECTION : MOVE_LANDFALL_2_SECTION, 3);
            if (answer != 2) {
                result_word_keeping_void(1);
                return;
            }
            CALLF(unit_select, data_word(MOVE_DISEMBARKER));
            for (int16_t other = first_unit_on_tile((int16_t)data_word(HEADER_UNIT_INDEX)); other >= 0; other = next_unit_on_tile(other))
                if (unit_type_byte_of_unit(other, UNIT_TYPE_TRANSPORT_SIZE) < 99)
                    set_unit_byte(other, UNIT_ORDERS, ORDERS_NONE);
            break;
        case REFUSAL_OFF_THE_MAP:
        case REFUSAL_HIGH_SEAS:
            if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
                BX = MOVE_EUROPE_NOT_LEAVE_SECTION;
                CALLF0(message_show_game_text);
                answer = 2;
            } else
                answer = (int16_t)show_with_advisor(MOVE_SAIL_HOME_SECTION, 0);
            if (answer == 1) {
                CALLF0(unit_sail_to_europe);
                CALLF(status_show_unit_sailing, data_word(HEADER_UNIT_INDEX));
                result_word_keeping_void(1);
                return;
            }
            if (refusal == REFUSAL_OFF_THE_MAP) {
                result_word_keeping_void(1);
                return;
            }
            break;
        case 6:
            CALLF(map_view_draw_area, U16(x - 2), U16(y - 2), 5, 5, 1);
            result_word_keeping_void(1);
            return;
        case REFUSAL_FOREIGN_SHIPS:
            show_with_advisor(MOVE_SHIP_COMBAT_SECTION, 0);
            result_word_keeping_void(1);
            return;
        case REFUSAL_INLAND_WATER:
            show_with_advisor(MOVE_SHIP_LAKE_SECTION, 0);
            result_word_keeping_void(1);
            return;
        case REFUSAL_FOREIGN_LAND:
            show_with_advisor(MOVE_LAND_FIRST_SECTION, 0);
            result_word_keeping_void(1);
            return;
        default:
            result_word_keeping_void(1);
            return;
        }
    }
    CALLF(unit_try_move_to, data_word(HEADER_UNIT_INDEX), U16(x), U16(y));
    CALLF(map_cursor_set, U16(x), U16(y));
    uint16_t flags = (uint16_t)(PLAYERS + data_word(PLAYING_NATION) * PLAYER_SIZE + PLAYER_FLAGS);
    if (!(data_byte(flags) & PLAYER_FLAG_LANDFALL)) {
        int found = 0;
        for (int16_t ny = (int16_t)(y - 1); !found && ny <= y + 1; ny++)
            for (int16_t nx = (int16_t)(x - 1); !found && nx <= x + 1; nx++)
                if (!CALLF(map_is_water, U16(nx), U16(ny))) {
                    flags = (uint16_t)(PLAYERS + data_word(PLAYING_NATION) * PLAYER_SIZE + PLAYER_FLAGS);
                    set_data_byte(flags, (uint8_t)(data_byte(flags) | PLAYER_FLAG_LANDFALL));
                    found = 1;
                    CALLF0(landfall_ask_country_name);
                }
    }
    result_word_keeping_void(0);
}

LIFTED_FAR_UNCHECKED(selected_unit_move_by) /* int (int dx, int dy) */
{
    frame_enter_saving(0x10, 0);
    selected_unit_move_by_body();
    frame_leave();
}
