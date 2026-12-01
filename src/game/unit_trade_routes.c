/* Units following trade routes, and the goods loaded and unloaded by hand (overlay 08); the routes themselves and their editor are in trade_routes.c (overlay 18). */
#include "unit_actions.h"

static uint8_t unit_x(int16_t unit) { return unit_byte(unit, UNIT_X); }
static uint8_t unit_y(int16_t unit) { return unit_byte(unit, UNIT_Y); }

/* Whether the unit is at the trade route's stop: the colony's tile, or (TRADE_STOP_EUROPE) in
 * Europe (x is EUROPE_POSITION from its nation's index). */
LIFTED_FAR(unit_is_at_route_stop) /* int (int unit, int stop) */
{
    int16_t unit = (int16_t)arg_far(0), stop = (int16_t)arg_far(1);
    actions_frame_open(2, 1);
    int at = 0;
    if (stop == TRADE_STOP_EUROPE) {
        at = (uint8_t)(unit_nation_of(unit) - unit_x(unit)) == (uint8_t)-EUROPE_POSITION;
    } else {
        uint16_t colony = (uint16_t)(COLONIES + stop * COLONY_SIZE);
        at = unit_x(unit) == data_byte((uint16_t)(colony + COLONY_X)) && unit_y(unit) == data_byte((uint16_t)(colony + COLONY_Y));
    }
    actions_frame_close();
    actions_return_word(U16(at));
}

static FarPointer route(void) { return data_far_pointer(SELECTED_TRADE_ROUTE); }
static uint8_t route_stop_count(void) { return far_byte(route(), TRADE_ROUTE_STOP_COUNT); }

/* A unit on a trade route (orders 2; other orders end here). Away from its stop: it heads there
 * (once it is somewhere it may turn: a settlement, Europe, or `turn` given), a ship in Europe
 * sails, others go on. At its stop: it unloads the goods the stop takes (sold in Europe, unless
 * boycotted), then loads the stop's goods (bought in Europe; from a colony the most valuable
 * first, while there is room and the colony gives some), and the next stop is its goal; a
 * route whose stops are all one colony is a loop (ROUTELOOP) and the unit waits. */
static void follow_trade_route_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    uint16_t keys = actions_local(0x40), order = actions_local(0x14);
    if (unit_byte(unit, UNIT_ORDERS) != ORDERS_TRADE_ROUTE) {
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        return;
    }
    CALLF(trade_route_select, CALLF(unit_trade_route, U16(unit)));
    int16_t stop = (int16_t)CALLF(unit_trade_route_stop, U16(unit));
    CALLF(trade_route_select_stop, U16(stop));
    int16_t goal = (int16_t)far_word(data_far_pointer(SELECTED_TRADE_ROUTE_STOP), 0);
    if (!CALLF(unit_is_at_route_stop, U16(unit), U16(goal))) {
        uint16_t turn = actions_arg(1);
        if (CALLF(map_is_inner_tile, unit_x(unit), unit_y(unit)))
            turn |= (int16_t)CALLF(map_settlement_nation, unit_x(unit), unit_y(unit)) >= 0;
        else
            turn |= CALLF(unit_is_at_route_stop, U16(unit), TRADE_STOP_EUROPE);
        if (turn) {
            if (goal == TRADE_STOP_EUROPE) {
                CALLF(unit_head_for_sea_lane, U16(unit));
            } else {
                CALLF(colony_select, U16(goal));
                set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(colony_record() + COLONY_X)));
                set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(colony_record() + COLONY_Y)));
            }
        }
        if (CALLF(unit_is_at_route_stop, U16(unit), TRADE_STOP_EUROPE))
            CALLF(unit_sail_from_europe, U16(unit));
        else
            CALLF(unit_follow_goto, U16(unit));
        return;
    }
    int16_t nation = S16(unit_nation_of(unit));
    if (goal == TRADE_STOP_EUROPE) {
        CALLF(european_nation_select, U16(nation));
        CALLF(unit_use_up_moves, U16(unit));
    } else {
        CALLF(colony_select, U16(goal));
    }
    int16_t count = (int16_t)CALLF(trade_route_stop_cargo_count, 0);
    for (int16_t i = 0; i < count; i++) {
        uint16_t cargo = CALLF(trade_route_stop_cargo, U16(i));
        if (CALLF(european_market_boycotted, cargo))
            continue;
        while ((int16_t)CALLF(unit_find_cargo, U16(unit), cargo) >= 0) {
            if (goal == TRADE_STOP_EUROPE)
                CALLF(europe_sell_goods, U16(unit), cargo, 0);
            else
                CALLF(colony_unload_cargo, U16(unit), cargo, 0);
        }
    }
    if (goal == TRADE_STOP_EUROPE) {
        count = (int16_t)CALLF(trade_route_stop_cargo_count, 1);
        for (int16_t i = 0; i < count; i++)
            CALLF(europe_buy_goods, U16(unit), CALLF(trade_route_stop_cargo, U16(i + CARGO_LOADING_FIRST)), 1, 0);
    } else {
        int more = 1;
        while (unit_byte(unit, UNIT_CARGO_COUNT) != unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) && more) {
            CALLF(crt_memset, keys, 0, 0x20);
            for (int16_t i = 0; i < 16; i++)
                WB(SS, (uint16_t)(order + i), (uint8_t)i);
            count = (int16_t)CALLF(trade_route_stop_cargo_count, 1);
            for (int16_t i = 0; i < count; i++) {
                uint16_t cargo = CALLF(trade_route_stop_cargo, U16(i + CARGO_LOADING_FIRST));
                WW(SS, (uint16_t)(keys + 2 * cargo),
                   (uint16_t)(cargo_value(nation, cargo) * (int16_t)data_word(colony_goods_field(cargo))));
            }
            AX = 16;
            call_far_function_popping(sort_keys_with_bytes, 4, keys, SS, order, SS);
            more = 0;
            /* the most valuable (sorted last) */
            if (RW(SS, (uint16_t)(keys + 30)))
                more = CALLF(colony_load_cargo, U16(unit), RB(SS, (uint16_t)(order + 15)), 1, 0) == 0;
        }
    }
    stop = (int16_t)((stop + 1) % (int16_t)route_stop_count());
    CALLF(unit_set_trade_route_stop, U16(unit), U16(stop));
    int differ = 0;
    for (int16_t i = 1; i < route_stop_count(); i++)
        if (far_word(route(), (uint16_t)(TRADE_ROUTE_STOPS + i * TRADE_STOP_SIZE)) != far_word(route(), TRADE_ROUTE_STOPS))
            differ = 1;
    if (!differ) {
        FarPointer name = route();
        CALLF(message_set_string, 0, name.offset, name.segment);
        CALLF(message_show_with_advisor, ROUTE_LOOP_SECTION, 0);
        CALLF(unit_use_up_moves, U16(unit));
    }
}

static int follow_trade_route_checked(int16_t unit)
{
    int16_t nation = S16(unit_nation_of(unit));
    return !actions_human(nation) && nation != (int16_t)data_byte(VIEWING_NATION) && !data_word(REVEAL_MAP) &&
           any_human_player_playing() && !foreign_near(unit_x(unit), unit_y(unit), nation, 2);
}

/* Checked as unit_follow_goto (the trade routes are the human players'; their units' moves are
 * animated, a market's prices and boycotts shown). */
LIFTED_FAR_CHECKED_WHEN(unit_follow_trade_route, follow_trade_route_checked(S16(arg_far(0)))) /* void (int unit, int turn) */
{
    actions_frame_open(0x42, 1);
    follow_trade_route_body();
    actions_frame_close();
    actions_return_void();
}

/* ---- loading and unloading by hand ---- */

/* What a hold's goods are worth to unload first: the nation's value (16 for each), muskets and
 * tools nothing (they go first), horses little. */
static int16_t unload_weight(int16_t nation, uint16_t cargo)
{
    if (cargo == MUSKETS || cargo == TOOLS)
        return 0;
    if (cargo == HORSES)
        return 1;
    return (int16_t)(cargo_value(nation, cargo) << 4);
}

/* Unloads one hold of the unit (the least valuable): in a colony (WAREHOUSEFULL asks first when
 * the warehouse would overflow) or sold in Europe (`in_europe`; a boycotted cargo only if the
 * boycott is lifted). Returns 1 when nothing was unloaded. The status line tells. */
static void unload_all_cargo_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    uint16_t in_europe = actions_arg(1);
    uint16_t keys = actions_local(0x22), order = actions_local(6);
    int16_t nation = S16(unit_nation_of(unit));
    int16_t holds = unit_byte(unit, UNIT_CARGO_COUNT);
    if (holds < 1) {
        CALLF(status_show_label, STATUS_LABEL_NO_CARGO, STATUS_LABEL_KIND);
        actions_return_word(1);
        return;
    }
    for (int16_t hold = 0; hold < holds; hold++) {
        WB(SS, (uint16_t)(order + hold), (uint8_t)hold);
        uint16_t cargo = CALLF(unit_cargo_type, U16(unit), U16(hold));
        int16_t amount = (int16_t)CALLF(unit_cargo_amount, U16(unit), U16(hold));
        WW(SS, (uint16_t)(keys + 2 * hold), (uint16_t)(unload_weight(nation, cargo) * amount));
    }
    AX = U16(holds);
    call_far_function_popping(sort_keys_with_bytes, 4, keys, SS, order, SS);
    int16_t hold = RB(SS, order);
    uint16_t cargo = CALLF(unit_cargo_type, U16(unit), U16(hold));
    int16_t amount = (int16_t)CALLF(unit_cargo_amount, U16(unit), U16(hold));
    if (!in_europe) {
        int16_t capacity = (int16_t)CALLF0(selected_colony_storage_capacity);
        int16_t stored = (int16_t)data_word(colony_goods_field(cargo));
        if ((int16_t)(stored + amount) > capacity && cargo != 0) {
            CALLF(message_set_string, 0, U16(colony_record() + COLONY_NAME), DS);
            CALLF(message_set_table_string, 1, cargo_name(cargo));
            stored = (int16_t)data_word(colony_goods_field(cargo));
            CALLF(message_set_number, 0, U16(stored), U16(stored >> 15));
            CALLF(message_set_number, 1, U16(capacity), U16(capacity >> 15));
            CALLF(message_set_number, 2, U16(amount), U16(amount >> 15));
            if (CALLF(message_show_with_advisor, WAREHOUSE_FULL_SECTION_2, 5) != 2) {
                actions_return_word(1);
                return;
            }
        }
        cargo = CALLF(unit_unload_hold, U16(unit), U16(hold));
        uint16_t goods = colony_goods_field(cargo);
        set_data_word(goods, (uint16_t)(data_word(goods) + data_word(HOLD_AMOUNT)));
        CALLF(status_hide, 1);
        CALLF(status_append_label, STATUS_LABEL_UNLOADING);
        CALLF(status_append_number, data_word(HOLD_AMOUNT));
        CALLF(status_append_table_string, cargo_name(cargo));
        CALLF(status_append_label, STATUS_LABEL_IN);
        CALLF(status_append, U16(colony_record() + COLONY_NAME), DS);
        CALLF(status_show_and_draw, 1, 0x78, 0);
    } else {
        if (CALLF(european_market_boycotted, cargo) && !CALLF(europe_offer_lift_boycott, cargo)) {
            actions_return_word(1);
            return;
        }
        CALLF(europe_sell_goods, U16(unit), cargo, 0);
    }
    actions_return_word(0);
}

/* Whether a hold's goods (not food) could overflow the colony's warehouse (it holds 100 at
 * least): WAREHOUSEFULL could be asked. */
static int warehouse_could_overflow(int16_t unit)
{
    for (int16_t hold = 0; hold < unit_byte(unit, UNIT_CARGO_COUNT) && hold < 6; hold++) {
        uint8_t types = unit_byte(unit, (uint16_t)(UNIT_CARGO_TYPES + hold / 2));
        uint16_t cargo = hold & 1 ? types >> 4 : types & 0x0f;
        int16_t amount = unit_byte(unit, (uint16_t)(UNIT_CARGO_AMOUNTS + hold));
        if (cargo != 0 && (int16_t)data_word(colony_goods_field(cargo)) + amount > 100)
            return 1;
    }
    return 0;
}

/* Checked in a colony when the status line shows at once and no warehouse question can come
 * (in Europe: the market's boycott may be put to the player). */
LIFTED_FAR_CHECKED_WHEN(unit_unload_all_cargo, !status_line_waits() && !arg_far(1) &&
                                                   !warehouse_could_overflow(S16(arg_far(0)))) /* int (int unit, int in_europe) */
{
    actions_frame_open(0x22, 1);
    unload_all_cargo_body();
    actions_frame_close();
}

/* Loads the colony's most valuable goods (up to 100, the nation's values; muskets and tools
 * least, horses only above 101) into a free hold of the unit: 1 when nothing was loaded. The
 * status line tells. */
static void load_colony_goods_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    uint16_t keys = actions_local(0x3c), order = actions_local(0x10);
    int16_t nation = S16(unit_nation_of(unit));
    int16_t room = (int16_t)(unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) - unit_byte(unit, UNIT_CARGO_COUNT));
    if (room < 1) {
        CALLF(status_show_label, STATUS_LABEL_NO_HOLDS, STATUS_LABEL_KIND);
        actions_return_word(1);
        return;
    }
    for (uint16_t cargo = 0; cargo < 16; cargo++) {
        WB(SS, (uint16_t)(order + cargo), (uint8_t)cargo);
        int16_t weight = (int16_t)(cargo_value(nation, cargo) << 4);
        if (cargo == MUSKETS || cargo == TOOLS)
            weight = 1;
        if (cargo == HORSES && (int16_t)data_word(colony_goods_field(HORSES)) < 0x66)
            weight = 0;
        int16_t stored = (int16_t)data_word(colony_goods_field(cargo));
        if (stored > 100)
            stored = 100;
        WW(SS, (uint16_t)(keys + 2 * cargo), (uint16_t)(stored * weight));
    }
    AX = 16;
    call_far_function_popping(sort_keys_with_bytes, 4, keys, SS, order, SS);
    int16_t chosen = -1;
    for (int16_t i = 15; chosen < 0 && i >= 0; i--) {
        uint16_t cargo = RB(SS, (uint16_t)(order + i));
        if ((int16_t)data_word(colony_goods_field(cargo)) > 0)
            chosen = (int16_t)cargo;
    }
    if (chosen < 0) {
        CALLF(status_show_label, STATUS_LABEL_NO_CARGO_READY, STATUS_LABEL_KIND);
        actions_return_word(1);
        return;
    }
    uint16_t goods = colony_goods_field(U16(chosen));
    int16_t amount = (int16_t)data_word(goods);
    if (amount > 100)
        amount = 100;
    set_data_word(goods, (uint16_t)(data_word(goods) - amount));
    CALLF(unit_load_cargo, U16(unit), U16(chosen), U16(amount));
    CALLF(status_hide, 1);
    CALLF(status_append_label, STATUS_LABEL_LOADING);
    CALLF(status_append_number, U16(amount));
    CALLF(status_append_table_string, cargo_name(U16(chosen)));
    CALLF(status_append_label, STATUS_LABEL_ONTO);
    CALLF(status_append_table_string, unit_type_word_name(unit_type_of(unit)));
    CALLF(status_show_and_draw, 1, 0x78, 0);
    actions_return_word(0);
}

/* Checked when the status line shows at once. */
LIFTED_FAR_CHECKED_WHEN(unit_load_colony_goods, !status_line_waits()) /* int (int unit) */
{
    actions_frame_open(0x3e, 1);
    load_colony_goods_body();
    actions_frame_close();
}
