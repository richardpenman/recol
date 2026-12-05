/* The computer players' turns (overlay 13): each unit's, each colony's, and what is bought in
 * Europe. */
#include "ai_strategy.h"
#include "ai_trial.h"
#include "helpers.h"

/* Sends the unit (AX) to x (BL), y (the stack) for the plan DL (UNIT_AI_PLAN). Returns what the
 * original leaves in AX: the unit's high byte and y's low byte. */
NATIVE_NEAR_POPPING(AX, DX, BX) uint16_t unit_set_ai_goto_native(int16_t unit, uint8_t plan, uint8_t x, int16_t y)
{
    set_unit_byte(unit, UNIT_AI_PLAN, plan);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_AI_GO_TO);
    set_unit_byte(unit, UNIT_GOTO_X, x);
    set_unit_byte(unit, UNIT_GOTO_Y, (uint8_t)y);
    return (uint16_t)(((uint16_t)unit & 0xff00) | (uint8_t)y);
}

static int turn_shown(int16_t nation);

/* A unit's turn: units going somewhere for the computer stop to think again when a foreign
 * nation is next to them; the plan (ai_unit_plan) may leave the unit's orders to be carried out.
 * Checked when its nation's turn is not shown (its moves are animated otherwise, on the clock)
 * and a human player plays (in the automated game, the news of what it does is shown and times
 * out on the clock: what it calls is checked on its own). */
int ai_unit_turn_checked(void)
{
    return !turn_shown(S16(unit_nation_of(S16(arg_far(0))))) && any_human_player();
}

/* (The original returns nothing of its own: the AX its last call leaves, not compared.) */
NATIVE_FAR_CHECKED_WHEN(ai_unit_turn_checked) void ai_unit_turn_native(int16_t unit)
{
    int plan = 1;
    if (unit_byte(unit, UNIT_MOVES_USED) != 0 && unit_byte(unit, UNIT_ORDERS) == ORDERS_AI_GO_TO) {
        if (!(unit_type_byte(unit_type_of(unit), UNIT_TYPE_AI_ROLES) & 1) ||
            !c_map_find_adjacent_foreign_nation(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), unit_nation_of(unit)))
            plan = 0;
        else if (unit_byte(unit, UNIT_AI_PLAN) == AI_PLAN_SAIL_TO_EUROPE) {
            uint16_t ships = (uint16_t)(NATION_SHIPS_TO_EUROPE + unit_nation_of(unit));
            set_data_byte(ships, (uint8_t)(data_byte(ships) - 1));
        }
    }
    if (plan && c_ai_unit_plan(unit))
        return;
    switch (unit_byte(unit, UNIT_ORDERS)) {
    case ORDERS_BUILD_COLONY:
        c_unit_found_colony(unit);
        break;
    case ORDERS_PLOW:
        c_unit_work_plow(unit);
        break;
    case ORDERS_ROAD:
        c_unit_work_road(unit);
        break;
    case ORDERS_AI_GO_TO:
    case ORDERS_AI_GO_TO + 1:
        c_unit_follow_goto(unit);
        break;
    default:
        c_unit_use_up_moves(unit);
        break;
    }
}

NATIVE_FAR int16_t ai_purchase_allowed_native(int16_t purchase)
{
    return 1;
}

/* Buys the purchase (AI_PURCHASES) for the selected European nation if it has the gold: the unit
 * waits in Europe (a ship) or on the docks (sentry), bound for the nation's landing place. */
/* (Its callers push a second word, the purchase's priority, which it does not read.) */
NATIVE_FAR int16_t ai_buy_unit_native(int16_t purchase, uint16_t unused)
{
    uint16_t record = (uint16_t)(AI_PURCHASES + purchase * AI_PURCHASE_SIZE);
    if (!c_ai_purchase_allowed(purchase))
        return 0;
    int32_t price = (int16_t)data_word((uint16_t)(record + AI_PURCHASE_PRICE));
    uint16_t nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (price > data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)))
        return 0;
    int16_t playing = (int16_t)data_word(PLAYING_NATION);
    int16_t unit = (int16_t)c_unit_create(data_byte((uint16_t)(record + AI_PURCHASE_TYPE)), playing, playing - 20, playing - 20);
    if (unit < 0)
        return 0;
    nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(nation + EUROPEAN_NATION_LANDING_X)));
    set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(nation + EUROPEAN_NATION_LANDING_Y)));
    set_unit_byte(unit, UNIT_ORDERS, is_ship_type(unit_type_of(unit)) ? ORDERS_NONE : ORDERS_SENTRY);
    nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    set_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD),
                     data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)) - price);
    return 1;
}

/* (The original returns nothing of its own: the AX ai_colony_plan leaves, not compared.) */
NATIVE_FAR void ai_colony_turn_native(int16_t colony)
{
    /* ai_colony_plan's frame where the original's call puts it (after its saved BP): the plan reads
     * locals it has not set, whatever the stack held there */
    uint16_t saved = SP;
    PUSH(BP);
    c_ai_colony_plan(colony);
    SP = saved;
}

static void adjust_byte(uint16_t offset, int delta) { set_data_byte(offset, (uint8_t)(data_byte(offset) + delta)); }

/* Whether the turn of the nation is shown: the view follows its units, and each waits a moment. */
static int turn_shown(int16_t nation)
{
    if (ai_trial_active())      /* (the trials show nothing: ai_trial.h) */
        return 0;
    return data_word(WAIT_TIMES_OUT) && (nation == (int16_t)data_word(VIEWING_NATION) || data_word(REVEAL_MAP));
}

/* A computer player's turn: its colonies' (counting the goods they want against those its ships
 * carry), its relations' countdowns, its purchases in Europe and its plans; then its units move,
 * first the wagon trains, treasures and artillery, one unit at a time until none can. A key or
 * a click in the demonstration saves the game (J: not). Not checked: it waits for the clock. */
NATIVE_FAR_UNCHECKED void ai_nation_turn_native(int16_t nation)
{
    /* the original compares the unit count with a local it sets only when the turn is shown:
     * otherwise what the stack held there (its frame's word at bp - 6) */
    int16_t unit_count = (int16_t)RW(SS, (uint16_t)(SP - 8));
    ai_strategy_turn_begin(nation);     /* (nothing unless a strategy plays it: ai_strategy.h) */
    set_data_word(AI_STUCK_UNIT, 0xffff);
    set_data_word(AI_UNKNOWN_1740, 0);
    c_random_reseed(data_word(GAME_RANDOM_SEED));
    set_data_word(PLAYING_NATION, (uint16_t)nation);
    c_european_nation_select(nation);
    c_turn_indicator_fill(data_byte((uint16_t)(NATION_COLORS + nation)));
    uint16_t indicator = (uint16_t)(data_byte((uint16_t)(NATION_COLORS + nation)) - 8);
    c_crt_memset(AI_CARGO_NEEDS, 0, CARGO_COUNT);
    set_data_byte((uint16_t)(AI_EXPANDING + nation), 0);
    set_data_byte(AI_FORTIFIED_REGIONS, 0);
    for (int16_t region = 0; region < 16; region++)
        if (data_byte((uint16_t)(REGION_FLAGS + region)) & 8)
            adjust_byte(AI_FORTIFIED_REGIONS, 1);
    c_turn_indicator_mark(0, indicator);
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        if (data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_NATION)) != (uint8_t)nation)
            continue;
        c_ai_colony_turn(colony);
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
    c_turn_indicator_mark(1, indicator);
    c_crt_memcpy(AI_CARGO_NEEDS_BEFORE_SHIPS, AI_CARGO_NEEDS, CARGO_COUNT);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if (unit_nation_of(unit) != (uint8_t)nation)
            continue;
        if (unit_type_of(unit) == WAGON_TRAIN && (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE) >= 0) {
            c_colony_select((int8_t)unit_byte(unit, UNIT_HOME_VILLAGE));
            uint16_t record = data_word(SELECTED_COLONY_RECORD);
            if (data_byte((uint16_t)(record + COLONY_NATION)) == (uint8_t)nation)
                set_data_byte((uint16_t)(record + COLONY_FLAGS),
                              data_byte((uint16_t)(record + COLONY_FLAGS)) | COLONY_FLAG_WAGON_TRAIN);
        }
        if (is_ship_type(unit_type_of(unit)))
            for (int16_t hold = 0; unit_byte(unit, UNIT_CARGO_COUNT) > hold; hold++)
                adjust_byte((uint16_t)(AI_CARGO_NEEDS + c_unit_cargo_type(unit, hold)), -1);
        if (unit_type_of(unit) == PIONEER)
            adjust_byte(AI_CARGO_NEEDS + TOOLS, -1);
    }
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++) {
        uint16_t record = (uint16_t)(nation_record(nation) + other);
        if ((c_nation_relation(nation, other) & 8) &&
            data_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS)) == 0 && c_random_between(0, 3) == 0)
            set_data_byte((uint16_t)(record + EUROPEAN_NATION_AI_STANCES),
                          (uint8_t)((data_byte((uint16_t)(record + EUROPEAN_NATION_AI_STANCES)) & 0xb7) | 1));
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS)) != 0)
            adjust_byte((uint16_t)(record + EUROPEAN_NATION_AI_COUNTDOWNS), -1);
    }
    c_turn_indicator_mark(2, indicator);
    c_music_update();
    c_ai_nation_buy_in_europe(nation);
    c_turn_indicator_mark(3, indicator);
    c_music_update();
    c_ai_goals_reset_from_local(nation);
    c_ai_nation_plan(nation);
    c_turn_indicator_mark(4, indicator);
    c_music_update();
    uint16_t moved;
    do {
        c_mouse_reset_events();
        c_music_update();
        AX = 0;
        c_mouse_poll();
        if (data_byte(QUIT_REQUESTED) && (data_word(MOUSE_RELEASED) || c_key_available())) {
            uint16_t key = c_key_read();
            key = (uint16_t)c_crt_toupper((int16_t)key);
            if (key == 'J')
                set_data_byte(AI_DEMONSTRATION_KEEP_GOING, 1);
            else {
                c_game_save_slot(5);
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
                    if (!c_unit_has_moves_left(unit) || !active)
                        break;
                    if (unit == (int16_t)data_word(AI_STUCK_UNIT)) {
                        set_data_word(AI_STUCK_COUNT, (uint16_t)(data_word(AI_STUCK_COUNT) + 1));
                        if ((int16_t)data_word(AI_STUCK_COUNT) > 20)
                            c_unit_use_up_moves(unit);
                    } else {
                        set_data_word(AI_STUCK_UNIT, (uint16_t)unit);
                        set_data_word(AI_STUCK_COUNT, 0);
                    }
                    if (turn_shown(nation)) {
                        set_data_word(VIEW_MODE, 0);
                        set_data_word(HEADER_UNIT_INDEX, (uint16_t)unit);
                        if (c_map_is_inner_tile(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y))) {
                            set_data_word(CURSOR_X, unit_byte(unit, UNIT_X));
                            set_data_word(CURSOR_Y, unit_byte(unit, UNIT_Y));
                        }
                        c_status_panel_draw(1, 0);
                        unit_count = (int16_t)data_word(UNIT_COUNT);
                    }
                    c_ai_unit_turn(unit);
                    if ((int16_t)data_word(UNIT_COUNT) == unit_count && carried) {
                        if (!c_unit_has_moves_left(unit)) {
                            uint8_t now = unit_type_of(unit);
                            uint16_t priority = now == TREASURE ? 2 : now == ARTILLERY ? 3 : 1;
                            c_ai_goal_add(nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 2, priority);
                        }
                    }
                    if (turn_shown(nation)) {
                        int wait = (int16_t)data_word(UNIT_COUNT) != unit_count;
                        if (!wait) {
                            wait = !c_unit_has_moves_left(unit);
                        }
                        if (wait) {     /* half a second */
                            int32_t until = (int32_t)c_clock_ticks() + 30;
                            for (;;) {
                                IRQ_POLL();
                                if ((int32_t)c_clock_ticks() >= until)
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
        c_wait_for_next_tick(moved && !ai_trial_active());  /* (the trials do not wait for the clock) */
    } while (moved);
    c_turn_indicator_mark(5, indicator);
    ai_strategy_turn_end(nation);
}
