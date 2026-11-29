/* The computer players' turns (overlay 13): each unit's, each colony's, and what is bought in
 * Europe. */
#include "ai.h"

/* Sends the unit (AX) to x (BL), y (the stack) for the plan DL (UNIT_AI_PLAN). */
LIFTED_NEAR_POPPING(unit_set_ai_goto, 2) /* void (int unit in AX, char plan in DL, char x in BL, int y) */
{
    int16_t unit = (int16_t)AX;
    set_unit_byte(unit, UNIT_AI_PLAN, DL);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_AI_GO_TO);
    set_unit_byte(unit, UNIT_GOTO_X, BL);
    set_unit_byte(unit, UNIT_GOTO_Y, (uint8_t)arg_near(0));
    AX = (uint16_t)(AX & 0xff00) | (uint8_t)arg_near(0);
}

static int turn_shown(int16_t nation);

static int any_human_player(void)
{
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (is_human_player(nation))
            return 1;
    return 0;
}

/* A unit's turn: units going somewhere for the computer stop to think again when a foreign
 * nation is next to them; the plan (ai_unit_plan) may leave the unit's orders to be carried out.
 * Checked when its nation's turn is not shown (its moves are animated otherwise, on the clock)
 * and a human player plays (in the automated game, the news of what it does is shown and times
 * out on the clock: what it calls is checked on its own). */
LIFTED_FAR_CHECKED_WHEN(ai_unit_turn, !turn_shown(S16(unit_nation_of(S16(arg_far(0))))) && any_human_player()) /* int (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    int plan = 1;
    if (unit_byte(unit, UNIT_MOVES_USED) != 0 && unit_byte(unit, UNIT_ORDERS) == ORDERS_AI_GO_TO) {
        if (!(unit_type_byte(unit_type_of(unit), UNIT_TYPE_AI_ROLES) & 1) ||
            !CALLF(map_find_adjacent_foreign_nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y),
                  U16(unit_nation_of(unit))))
            plan = 0;
        else if (unit_byte(unit, UNIT_AI_PLAN) == AI_PLAN_SAIL_TO_EUROPE) {
            uint16_t ships = (uint16_t)(NATION_SHIPS_TO_EUROPE + unit_nation_of(unit));
            set_data_byte(ships, (uint8_t)(data_byte(ships) - 1));
        }
    }
    if (plan && CALLF(ai_unit_plan, U16(unit)))
        return;
    switch (unit_byte(unit, UNIT_ORDERS)) {
    case ORDERS_BUILD_COLONY:
        CALLF(unit_found_colony, U16(unit));
        break;
    case ORDERS_PLOW:
        CALLF(unit_work_plow, U16(unit));
        break;
    case ORDERS_ROAD:
        CALLF(unit_work_road, U16(unit));
        break;
    case ORDERS_AI_GO_TO:
    case ORDERS_AI_GO_TO + 1:
        CALLF(unit_follow_goto, U16(unit));
        break;
    default:
        CALLF(unit_use_up_moves, U16(unit));
        break;
    }
}

LIFTED_FAR(ai_purchase_allowed) /* int (int purchase): always 1 */
{
    AX = 1;
}

/* Buys the purchase (AI_PURCHASES) for the selected European nation if it has the gold: the unit
 * waits in Europe (a ship) or on the docks (sentry), bound for the nation's landing place. */
LIFTED_FAR(ai_buy_unit) /* int (int purchase) */
{
    int16_t purchase = (int16_t)arg_far(0);
    uint16_t record = (uint16_t)(AI_PURCHASES + purchase * AI_PURCHASE_SIZE);
    AX = 0;
    if (!CALLF(ai_purchase_allowed, U16(purchase))) {
        AX = 0;
        return;
    }
    int32_t price = (int16_t)data_word((uint16_t)(record + AI_PURCHASE_PRICE));
    uint16_t nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (price > ai_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD))) {
        AX = 0;
        return;
    }
    int16_t playing = (int16_t)data_word(PLAYING_NATION);
    int16_t unit = (int16_t)CALLF(unit_create, data_byte((uint16_t)(record + AI_PURCHASE_TYPE)), U16(playing),
                                 U16(playing - 20), U16(playing - 20));
    if (unit < 0) {
        AX = 0;
        return;
    }
    nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(nation + EUROPEAN_NATION_LANDING_X)));
    set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(nation + EUROPEAN_NATION_LANDING_Y)));
    set_unit_byte(unit, UNIT_ORDERS, is_ship_type(unit_type_of(unit)) ? ORDERS_NONE : ORDERS_SENTRY);
    nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    ai_set_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD),
                     ai_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)) - price);
    AX = 1;
}

LIFTED_FAR(ai_colony_turn) /* int (int colony) */
{
    /* ai_colony_plan's frame where the original's call puts it (after its saved BP): the plan reads
     * locals it has not set, whatever the stack held there */
    uint16_t colony = arg_far(0), saved = SP;
    PUSH(BP);
    CALLF(ai_colony_plan, colony);
    SP = saved;
}

static void adjust_byte(uint16_t offset, int delta) { set_data_byte(offset, (uint8_t)(data_byte(offset) + delta)); }

/* Whether the turn of the nation is shown: the view follows its units, and each waits a moment. */
static int turn_shown(int16_t nation)
{
    return data_word(WAIT_TIMES_OUT) && (nation == (int16_t)data_word(VIEWING_NATION) || data_word(REVEAL_MAP));
}

/* A computer player's turn: its colonies' (counting the goods they want against those its ships
 * carry), its relations' countdowns, its purchases in Europe and its plans; then its units move,
 * first the wagon trains, treasures and artillery, one unit at a time until none can. A key or
 * a click in the demonstration saves the game (J: not). Not checked: it waits for the clock. */
LIFTED_FAR_UNCHECKED(ai_nation_turn) /* void (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    /* the original compares the unit count with a local it sets only when the turn is shown:
     * otherwise what the stack held there (its frame's word at bp - 6) */
    int16_t unit_count = (int16_t)RW(SS, (uint16_t)(SP - 8));
    set_data_word(AI_STUCK_UNIT, 0xffff);
    set_data_word(AI_UNKNOWN_1740, 0);
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    set_data_word(PLAYING_NATION, (uint16_t)nation);
    CALLF(european_nation_select, U16(nation));
    CALLF(turn_indicator_fill, data_byte((uint16_t)(NATION_COLORS + nation)));
    uint16_t indicator = (uint16_t)(data_byte((uint16_t)(NATION_COLORS + nation)) - 8);
    CALLF(crt_memset, AI_CARGO_NEEDS, 0, CARGO_COUNT);
    set_data_byte((uint16_t)(AI_EXPANDING + nation), 0);
    set_data_byte(AI_FORTIFIED_REGIONS, 0);
    for (int16_t region = 0; region < 16; region++)
        if (data_byte((uint16_t)(REGION_FLAGS + region)) & 8)
            adjust_byte(AI_FORTIFIED_REGIONS, 1);
    CALLF(turn_indicator_mark, 0, indicator);
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        if (data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_NATION)) != (uint8_t)nation)
            continue;
        CALLF(ai_colony_turn, U16(colony));
        uint16_t record = data_word(SELECTED_COLONY_RECORD);
        int8_t wanted = (int8_t)data_byte((uint16_t)(record + COLONY_AI_WANTED_CARGO));
        if (wanted >= 0)
            adjust_byte((uint16_t)(AI_CARGO_NEEDS + wanted), 1);
        if (data_byte((uint16_t)(record + COLONY_AI_WANTED_CARGO)) == MUSKETS)
            adjust_byte(AI_CARGO_NEEDS + MUSKETS, 1);
        if (data_word((uint16_t)(record + COLONY_GOODS + MUSKETS * 2)) == 0)
            adjust_byte(AI_CARGO_NEEDS + MUSKETS, 1);
        if (data_word((uint16_t)(record + COLONY_GOODS + HORSES * 2)) == 0)
            adjust_byte(AI_CARGO_NEEDS + HORSES, 1);
        if (data_word((uint16_t)(record + COLONY_GOODS + TOOLS * 2)) == 0)
            adjust_byte(AI_CARGO_NEEDS + TOOLS, 1);
        if (data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 0x10)
            adjust_byte((uint16_t)(AI_EXPANDING + nation), 1);
        set_data_byte((uint16_t)(record + COLONY_FLAGS),
                      data_byte((uint16_t)(record + COLONY_FLAGS)) & (uint8_t)~COLONY_FLAG_WAGON_TRAIN);
    }
    CALLF(turn_indicator_mark, 1, indicator);
    CALLF(crt_memcpy, AI_CARGO_NEEDS_BEFORE_SHIPS, AI_CARGO_NEEDS, CARGO_COUNT);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if (unit_nation_of(unit) != (uint8_t)nation)
            continue;
        if (unit_type_of(unit) == WAGON_TRAIN && (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE) >= 0) {
            CALLF(colony_select, U16((int8_t)unit_byte(unit, UNIT_HOME_VILLAGE)));
            uint16_t record = data_word(SELECTED_COLONY_RECORD);
            if (data_byte((uint16_t)(record + COLONY_NATION)) == (uint8_t)nation)
                set_data_byte((uint16_t)(record + COLONY_FLAGS),
                              data_byte((uint16_t)(record + COLONY_FLAGS)) | COLONY_FLAG_WAGON_TRAIN);
        }
        if (is_ship_type(unit_type_of(unit)))
            for (int16_t hold = 0; unit_byte(unit, UNIT_CARGO_COUNT) > hold; hold++)
                adjust_byte((uint16_t)(AI_CARGO_NEEDS + CALLF(unit_cargo_type, U16(unit), U16(hold))), -1);
        if (unit_type_of(unit) == PIONEER)
            adjust_byte(AI_CARGO_NEEDS + TOOLS, -1);
    }
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++) {
        uint16_t record = (uint16_t)(nation_record(nation) + other);
        if ((CALLF(nation_relation, U16(nation), U16(other)) & 8) &&
            data_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS)) == 0 && CALLF(random_between, 0, 3) == 0)
            set_data_byte((uint16_t)(record + EUROPEAN_NATION_AI_STANCES),
                          (uint8_t)((data_byte((uint16_t)(record + EUROPEAN_NATION_AI_STANCES)) & 0xb7) | 1));
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS)) != 0)
            adjust_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS), -1);
    }
    CALLF(turn_indicator_mark, 2, indicator);
    CALLF0(music_update);
    CALLF(ai_nation_buy_in_europe, U16(nation));
    CALLF(turn_indicator_mark, 3, indicator);
    CALLF0(music_update);
    CALLF(ai_goals_reset_from_local, U16(nation));
    CALLF(ai_nation_plan, U16(nation));
    CALLF(turn_indicator_mark, 4, indicator);
    CALLF0(music_update);
    uint16_t moved;
    do {
        CALLF0(mouse_reset_events);
        CALLF0(music_update);
        AX = 0;
        CALLF0(mouse_poll);
        if (data_byte(QUIT_REQUESTED) && (data_word(MOUSE_RELEASED) || CALLF0(key_available))) {
            uint16_t key = CALLF0(key_read);
            key = CALLF(crt_toupper, key);
            if (key == 'J')
                set_data_byte(AI_DEMONSTRATION_KEEP_GOING, 1);
            else {
                CALLF(game_save_slot, 5);
                set_data_word(DEMONSTRATION_RUNNING, 0);
            }
        }
        moved = 0;
        for (int16_t pass = 0; pass < 2; pass++) {
            moved = 0;
            for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); !moved && unit >= 0; unit--) {
                uint8_t type = unit_type_of(unit);
                int carried = type == WAGON_TRAIN || type == TREASURE || type == ARTILLERY;
                int active = pass != 0 || carried;
                for (;;) {
                    AX = (uint16_t)unit;
                    if (!CALLF0(unit_has_moves_left) || !active)
                        break;
                    if (unit == (int16_t)data_word(AI_STUCK_UNIT)) {
                        set_data_word(AI_STUCK_COUNT, (uint16_t)(data_word(AI_STUCK_COUNT) + 1));
                        if ((int16_t)data_word(AI_STUCK_COUNT) > 20)
                            CALLF(unit_use_up_moves, U16(unit));
                    } else {
                        set_data_word(AI_STUCK_UNIT, (uint16_t)unit);
                        set_data_word(AI_STUCK_COUNT, 0);
                    }
                    if (turn_shown(nation)) {
                        set_data_word(VIEW_MODE, 0);
                        set_data_word(HEADER_UNIT_INDEX, (uint16_t)unit);
                        if (CALLF(map_is_inner_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y))) {
                            set_data_word(CURSOR_X, unit_byte(unit, UNIT_X));
                            set_data_word(CURSOR_Y, unit_byte(unit, UNIT_Y));
                        }
                        CALLF(status_panel_draw, 1, 0);
                        unit_count = (int16_t)data_word(UNIT_COUNT);
                    }
                    CALLF(ai_unit_turn, U16(unit));
                    if ((int16_t)data_word(UNIT_COUNT) == unit_count && carried) {
                        AX = (uint16_t)unit;
                        if (!CALLF0(unit_has_moves_left)) {
                            uint8_t now = unit_type_of(unit);
                            uint16_t priority = now == TREASURE ? 2 : now == ARTILLERY ? 3 : 1;
                            CALLF(ai_goal_add, U16(nation), unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 2, priority);
                        }
                    }
                    if (turn_shown(nation)) {
                        int wait = (int16_t)data_word(UNIT_COUNT) != unit_count;
                        if (!wait) {
                            AX = (uint16_t)unit;
                            wait = !CALLF0(unit_has_moves_left);
                        }
                        if (wait) {     /* half a second */
                            CALLF0(clock_ticks);
                            int32_t until = (int32_t)(AX | (uint32_t)DX << 16) + 30;
                            for (;;) {
                                IRQ_POLL();
                                CALLF0(clock_ticks);
                                if ((int32_t)(AX | (uint32_t)DX << 16) >= until)
                                    break;
                            }
                        }
                    }
                    moved = 1;
                    if (data_byte(QUIT_REQUESTED))
                        set_data_word(VIEW_MODE, 1);
                }
            }
        }
        AX = 0;
        DX = moved;
        CALLF0(wait_for_next_tick);
    } while (moved);
    CALLF(turn_indicator_mark, 5, indicator);
    return_nothing();
}
