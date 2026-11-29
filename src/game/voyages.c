/* The voyages to and from Europe (overlay 08). Units off the map stand at x = y = a position
 * plus their nation's index: a ship leaving a sea lane sails EUROPE_INBOUND_POSITION_2, then
 * EUROPE_INBOUND_POSITION, and is in Europe (EUROPE_POSITION); back, EUROPE_OUTBOUND_POSITION_2,
 * EUROPE_OUTBOUND_POSITION, then EUROPE_ARRIVING_POSITION, from where it is landed on a sea lane.
 * Each leg takes UNIT_VOYAGE_TURNS. */
#include "unit_actions.h"

static uint8_t unit_x(int16_t unit) { return unit_byte(unit, UNIT_X); }
static uint8_t unit_y(int16_t unit) { return unit_byte(unit, UNIT_Y); }
static int16_t first_on_tile(int16_t unit)
{
    AX = U16(unit);
    return (int16_t)CALLF0(unit_first_on_tile);
}

/* The turns of a leg of the unit's voyage: 1, sometimes (one in ten) 2 for a nation of three
 * ships or more without Ferdinand Magellan. (x, the goal: a west edge's goal draws the random
 * numbers again.) */
LIFTED_FAR(voyage_leg_turns) /* int (int unit, int x, int y) */
{
    int16_t unit = (int16_t)arg_far(0), x = (int16_t)arg_far(1);
    actions_frame_open(8, 0);
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    int16_t roll = (int16_t)CALLF(random_between, 1, 100);
    int16_t nation = S16(unit_nation_of(unit));
    int16_t turns = 1;
    if (roll >= 90 && data_byte((uint16_t)(NATION_SHIP_COUNT + nation)) >= 3 &&
        !CALLF(nation_has_founding_father, U16(nation), FATHER_FERDINAND_MAGELLAN))
        turns = 2;
    if (x <= 2) {
        CALLF(random_between, 0, 1);
        CALLF(nation_has_founding_father, U16(nation), FATHER_FERDINAND_MAGELLAN);
    }
    actions_frame_close();
    actions_return_word(U16(turns));
}

/* The ship HEADER_UNIT_INDEX sails from its sea lane to Europe with what it carries: its nation
 * lands the units it buys there next; the passengers sentried, all bound back to this tile. */
LIFTED_FAR(unit_sail_to_europe) /* void (void) */
{
    actions_frame_open(8, 0);
    int16_t ship = (int16_t)data_word(HEADER_UNIT_INDEX);
    int16_t x = unit_x(ship), y = unit_y(ship);
    uint16_t record = nation_record(S16(unit_nation_of(ship)));
    set_data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_X), (uint8_t)x);
    set_data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_Y), (uint8_t)y);
    CALLF(unit_lift_from_map, data_word(HEADER_UNIT_INDEX));
    int16_t turns = (int16_t)CALLF(voyage_leg_turns, data_word(HEADER_UNIT_INDEX), U16(x), U16(y));
    for (int16_t unit = first_on_tile((int16_t)data_word(HEADER_UNIT_INDEX)); unit >= 0; unit = ai_next_on_tile(unit)) {
        if (unit != (int16_t)data_word(HEADER_UNIT_INDEX))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_SENTRY);
        else if (unit_byte(unit, UNIT_ORDERS) != ORDERS_TRADE_ROUTE)
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        set_unit_byte(unit, UNIT_GOTO_X, (uint8_t)x);
        set_unit_byte(unit, UNIT_GOTO_Y, (uint8_t)y);
        set_unit_byte(unit, UNIT_VOYAGE_TURNS, (uint8_t)turns);
    }
    CALLF(unit_stack_clear_seen_by, data_word(HEADER_UNIT_INDEX));
    int16_t position = (int16_t)(playing_nation() + EUROPE_INBOUND_POSITION_2);
    CALLF(unit_stack_move_to, data_word(HEADER_UNIT_INDEX), U16(position), U16(position));
    CALLF(unit_stack_mark_seen_by_neighbours, data_word(HEADER_UNIT_INDEX));
    CALLF(map_view_draw_area, U16(x), U16(y), 1, 1, 1);
    actions_frame_close();
    actions_return_void();
}

/* The unit (going to Europe) is sent to the nearest sea lane free of other nations' units, in
 * squares of growing size around it (their top and bottom rows from the left, then the right
 * column, the left column): one more of its nation's ships to Europe, its orders "go to" (a human
 * player's, unless on a trade route) or the computer players', its plan sailing to Europe. */
static void head_for_sea_lane_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    int16_t x0 = unit_x(unit), y0 = unit_y(unit);
    int16_t nation = S16(unit_nation_of(unit));
    int16_t found = 0, goal_x = 0, goal_y = 0, x, y;
    /* (the map_unit_nation calls as the original's: once, compared with -1 then the nation) */
#define LOOK(at_x, at_y)                                                                     \
    do {                                                                                     \
        if ((int16_t)CALLF(map_terrain_type, U16(at_x), U16(at_y)) == TERRAIN_SEA_LANE) {    \
            int16_t other = (int16_t)CALLF(map_unit_nation, U16(at_x), U16(at_y));           \
            if (other < 0 || other == nation) {                                              \
                found = 1;                                                                   \
                goal_x = (at_x);                                                             \
                goal_y = (at_y);                                                             \
            }                                                                                \
        }                                                                                    \
    } while (0)
    for (int16_t r = 1; !found && r < (int16_t)data_word(MAP_WIDTH); r++) {
        for (x = (int16_t)(x0 - r); !found && x < x0 + r; x++)
            for (y = (int16_t)(y0 - r); !found && y <= y0 + r; y = (int16_t)(y + 2 * r))
                LOOK(x, y);
        x = (int16_t)(x0 + r);
        for (y = (int16_t)(y0 - r); !found && y <= y0 + r; y++)
            LOOK(x, y);
        x = (int16_t)(x0 - r);
        for (y = (int16_t)(y0 - r); !found && y <= y0 + r; y++)
            LOOK(x, y);
    }
#undef LOOK
    if (!found)
        return;
    increment_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + nation));
    if (unit_byte(unit, UNIT_ORDERS) != ORDERS_TRADE_ROUTE)
        set_unit_byte(unit, UNIT_ORDERS, actions_human(nation) ? ORDERS_GO_TO : ORDERS_AI_GO_TO);
    set_unit_byte(unit, UNIT_GOTO_X, (uint8_t)goal_x);
    set_unit_byte(unit, UNIT_GOTO_Y, (uint8_t)goal_y);
    set_unit_byte(unit, UNIT_AI_PLAN, AI_PLAN_SAIL_TO_EUROPE);
}

LIFTED_FAR(unit_head_for_sea_lane) /* void (int unit) */
{
    actions_frame_open(0x14, 1);
    head_for_sea_lane_body();
    actions_frame_close();
    actions_return_void();
}

/* The ship (in Europe) sails for the New World with its passengers, bound for its goal: they
 * leave the docks. */
LIFTED_FAR(unit_sail_from_europe) /* void (int ship) */
{
    int16_t ship = (int16_t)arg_far(0);
    actions_frame_open(4, 0);
    CALLF(ship_lift_with_passengers, U16(ship));
    int16_t turns = (int16_t)CALLF(voyage_leg_turns, U16(ship), unit_byte(ship, UNIT_GOTO_X), unit_byte(ship, UNIT_GOTO_Y));
    for (int16_t unit = first_on_tile(ship); unit >= 0; unit = ai_next_on_tile(unit)) {
        if (!is_ship(unit_type_of(unit))) {
            uint16_t docks = (uint16_t)(EUROPE_UNIT_COUNTS + unit_nation_of(unit));
            set_data_byte(docks, (uint8_t)(data_byte(docks) - 1));
        }
        set_unit_byte(unit, UNIT_VOYAGE_TURNS, (uint8_t)turns);
    }
    int16_t position = (int16_t)(unit_nation_of(ship) + EUROPE_OUTBOUND_POSITION_2);
    CALLF(unit_stack_move_to, U16(ship), U16(position), U16(position));
    actions_frame_close();
    actions_return_void();
}

/* The playing nation's units at the position `from` count a turn of their leg down; those done
 * go on to `to` (at the bottom of its stack). */
LIFTED_FAR(voyage_advance) /* void (int from, int to) */
{
    int16_t from = (int16_t)arg_far(0), to = (int16_t)arg_far(1);
    actions_frame_open(4, 0);
    int16_t position = (int16_t)(from + playing_nation());
    int16_t unit = ai_stack_at(position, position);
    while (unit >= 0) {
        int16_t next = ai_next_on_tile(unit);
        if (unit_byte(unit, UNIT_VOYAGE_TURNS))
            set_unit_byte(unit, UNIT_VOYAGE_TURNS, (uint8_t)(unit_byte(unit, UNIT_VOYAGE_TURNS) - 1));
        if (!unit_byte(unit, UNIT_VOYAGE_TURNS)) {
            int16_t goal = (int16_t)(to + playing_nation());
            CALLF(unit_move_to, U16(unit), U16(goal), U16(goal));
            CALLF(unit_move_to_bottom_of_stack, U16(unit));
        }
        unit = next;
    }
    actions_frame_close();
    actions_return_void();
}

/* Whether a ship of the unit's nation may come out of Europe at x, y: a sea lane inside the map
 * with no other nation's units. */
LIFTED_FAR(map_is_free_sea_lane) /* int (int unit, int x, int y) */
{
    int16_t unit = (int16_t)arg_far(0), x = (int16_t)arg_far(1), y = (int16_t)arg_far(2);
    actions_frame_open(4, 0);
    int free = 0;
    if (CALLF(map_is_inner_tile, U16(x), U16(y)) && (int16_t)CALLF(map_terrain_type, U16(x), U16(y)) == TERRAIN_SEA_LANE) {
        int16_t other = (int16_t)CALLF(map_unit_nation, U16(x), U16(y));
        free = other < 0 || other == S16(unit_nation_of(unit));
    }
    actions_frame_close();
    actions_return_word(U16(free));
}

/* The ship back from Europe comes out on the free sea lane nearest its goal, in squares of
 * growing size (the top and bottom rows, then the left and right columns: the last found in a
 * row or column pair wins). None at all: whatever is at the goal is removed and it comes out
 * there. Its nation's view is drawn and told (a status line). */
static void arrive_from_europe_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    int16_t goal_x = unit_byte(unit, UNIT_GOTO_X), goal_y = unit_byte(unit, UNIT_GOTO_Y);
    int16_t found = 0, x = goal_x, y = goal_y, r = 0;
    int16_t most = (int16_t)data_word(MAP_HEIGHT) < (int16_t)data_word(MAP_WIDTH) ? (int16_t)data_word(MAP_WIDTH)
                                                                                  : (int16_t)data_word(MAP_HEIGHT);
    do {
        for (int16_t at_x = (int16_t)(goal_x - r); !found && at_x <= r + goal_x; at_x++)
            for (int16_t side = -1; side <= 1; side = (int16_t)(side + 2)) {
                int16_t at_y = (int16_t)((side < 0 ? -r : side == 0 ? 0 : r) + goal_y);
                if (CALLF(map_is_free_sea_lane, U16(unit), U16(at_x), U16(at_y))) {
                    found = 1;
                    x = at_x;
                    y = at_y;
                }
            }
        for (int16_t at_y = (int16_t)(goal_y - r); !found && at_y <= r + goal_y; at_y++)
            for (int16_t side = -1; side <= 1; side = (int16_t)(side + 2)) {
                int16_t at_x = (int16_t)((side < 0 ? -r : side == 0 ? 0 : r) + goal_x);
                if (CALLF(map_is_free_sea_lane, U16(unit), U16(at_x), U16(at_y))) {
                    found = 1;
                    x = at_x;
                    y = at_y;
                }
            }
        r++;
    } while (!found && r < most);
    if (!found)
        CALLF(unit_stack_delete, U16(ai_stack_at(x, y)));
    CALLF(unit_stack_clear_seen_by, U16(unit));
    CALLF(unit_stack_move_to, U16(unit), U16(x), U16(y));
    CALLF(unit_stack_mark_seen_by_neighbours, U16(unit));
    AX = U16(unit);
    CALLF0(unit_reveal_surroundings);
    if ((uint8_t)unit_nation_of(unit) == data_byte(VIEWING_NATION)) {
        if (!CALLF(map_view_redraw_area, U16(x), U16(y), U16(x), U16(y), 0))
            CALLF(map_view_draw_area, U16(x - 3), U16(y - 3), 7, 7, 1);
        CALLF(status_show_unit_inbound, U16(unit));
    }
}

/* Checked unless the ship's nation is viewed (the status line waits for the clock). */
LIFTED_FAR_CHECKED_WHEN(unit_arrive_from_europe, (uint8_t)unit_nation_of(S16(arg_far(0))) != data_byte(VIEWING_NATION)) /* void (int ship) */
{
    actions_frame_open(0x1a, 0);
    arrive_from_europe_body();
    actions_frame_close();
    actions_return_void();
}

/* The playing nation's ships back from Europe come out on the map, each with its passengers. */
static void land_arriving_ships(void)
{
    int16_t position = (int16_t)(playing_nation() + EUROPE_ARRIVING_POSITION);
    int16_t unit = ai_stack_at(position, position);
    while (unit >= 0) {
        if (is_ship(unit_type_of(unit))) {
            CALLF(ship_lift_with_passengers, U16(unit));
            CALLF(unit_arrive_from_europe, U16(unit));
            unit = ai_stack_at(position, position);
        } else {
            unit = ai_next_on_tile(unit);
        }
    }
}

LIFTED_FAR_CHECKED_WHEN(voyage_land_arriving_ships, data_byte(PLAYING_NATION) != data_byte(VIEWING_NATION)) /* void (void) */
{
    actions_frame_open(4, 0);
    land_arriving_ships();
    actions_frame_close();
    actions_return_void();
}

/* A treasure the king's galleon carried arrives in Europe: its gold (100 times UNIT_SPECIALTY)
 * less the king's tax (the tax rate, at most 50%, to the royal fund) is the nation's (LOOTCASH). */
static void cash_treasure(int16_t unit)
{
    uint16_t gold = (uint16_t)(100 * unit_byte(unit, UNIT_SPECIALTY));
    CALLF(message_set_number, 0, gold, 0);
    int16_t playing = playing_nation();
    int8_t rate = (int8_t)data_byte((uint16_t)(nation_record(playing) + EUROPEAN_NATION_TAX_RATE));
    if (rate > 50)
        rate = 50;
    int32_t tax_rate = rate;
    uint16_t product_low = call_far_function_popping(crt_long_multiply, 4, U16(tax_rate), U16((uint32_t)tax_rate >> 16), gold, 0);
    uint16_t product_high = DX;
    call_far_function_popping(crt_long_divide, 4, product_low, product_high, 100, 0);
    int32_t tax = (int32_t)((uint32_t)DX << 16 | AX);
    CALLF(message_set_number, 1, U16(tax_rate), U16((uint32_t)tax_rate >> 16));
    uint32_t net = (uint16_t)(gold - (uint16_t)tax);
    CALLF(message_set_number, 2, U16(net), 0);
    CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(unit_nation_of(unit))));
    CALLF(message_set_table_string, 1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * unit_nation_of(unit))));
    uint16_t record = nation_record(playing);
    ai_set_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD),
                     (int32_t)((uint32_t)ai_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD)) + net));
    ai_set_data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_INCOME),
                     (int32_t)((uint32_t)ai_data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_INCOME)) + net));
    ai_set_data_long((uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND), ai_data_long((uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND)) + tax);
    CALLF(music_play_track, TREASURE_MUSIC);
    CALLF(message_show_with_advisor, LOOT_CASH_SECTION, 2);
    CALLF(unit_delete, U16(unit));
}

/* The playing nation's voyages advance a turn: ships coming home first, then those in Europe
 * (the first one arriving shown, for the nation viewed: a human player's goes to the Europe
 * screen, with the first event of goods arriving), the voyages to Europe, the treasures in
 * Europe cashed; last the ships back are landed. */
static void advance_voyages_body(void)
{
    int16_t arrived = -1, cargo_arrived = 0;
    CALLF(voyage_advance, U16(EUROPE_OUTBOUND_POSITION), U16(EUROPE_ARRIVING_POSITION));
    CALLF(voyage_advance, U16(EUROPE_OUTBOUND_POSITION_2), U16(EUROPE_OUTBOUND_POSITION));
    int16_t position = (int16_t)(playing_nation() + EUROPE_INBOUND_POSITION);
    for (int16_t unit = ai_stack_at(position, position); unit >= 0; unit = ai_next_on_tile(unit)) {
        if (is_ship(unit_type_of(unit)) && arrived < 0 && data_word(PLAYING_NATION) == data_word(VIEWING_NATION)) {
            CALLF(status_show_unit_arriving, U16(unit));
            if (unit_byte(unit, UNIT_ORDERS) != ORDERS_TRADE_ROUTE) {
                arrived = unit;
                if (unit_byte(unit, UNIT_CARGO_COUNT))
                    cargo_arrived = 1;
            }
        }
    }
    CALLF(voyage_advance, U16(EUROPE_INBOUND_POSITION), U16(EUROPE_POSITION));
    CALLF(voyage_advance, U16(EUROPE_INBOUND_POSITION_2), U16(EUROPE_INBOUND_POSITION));
    position = (int16_t)(playing_nation() + EUROPE_POSITION);
    int16_t unit = ai_stack_at(position, position);
    while (unit >= 0) {
        int16_t next = ai_next_on_tile(unit);
        if (unit_type_of(unit) == TREASURE) {
            cash_treasure(unit);
            if (next > unit)
                next--;
            if (arrived > unit)
                arrived--;
        }
        unit = next;
    }
    if (arrived >= 0 && actions_human(playing_nation())) {
        if (cargo_arrived)
            CALLF(first_event_show, FIRST_EVENT_CARGO_IN_EUROPE);
        set_data_word(EUROPE_HUMAN_HAS_SHIP, 1);
        set_data_word(EUROPE_HUMAN_SHIP, U16(arrived));
    }
    CALLF0(voyage_land_arriving_ships);
}

/* Whether a treasure is in the playing nation's Europe (LOOTCASH is shown). */
static int treasure_in_europe(void)
{
    int16_t position = (int16_t)(playing_nation() + EUROPE_POSITION);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
        if ((int8_t)unit_x(unit) == (int8_t)position && (int8_t)unit_y(unit) == (int8_t)position && unit_type_of(unit) == TREASURE)
            return 1;
    return 0;
}

/* Checked when the playing nation is not viewed (the status lines of the ships arriving and
 * landing wait for the clock) and no treasure is cashed (LOOTCASH waits for the player). */
LIFTED_FAR_CHECKED_WHEN(nation_advance_voyages, data_byte(PLAYING_NATION) != data_byte(VIEWING_NATION) && !treasure_in_europe()) /* void (void) */
{
    actions_frame_open(0x18, 2);
    advance_voyages_body();
    actions_frame_close();
    actions_return_void();
}
