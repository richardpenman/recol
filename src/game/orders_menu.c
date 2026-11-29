/* The ORDERS menu and the selection of the unit given orders (overlay 01): which orders the menu
 * offers for the selected unit or in the view mode, and the next unit wanting orders. */
#include "orders.h"

static void option_hidden(uint16_t option)
{
    FarPointer form = data_far_pointer(CURRENT_FORM);
    CALLF(form_option_set_hidden, form.offset, form.segment, option, 1);
}
static void option_disabled(uint16_t option)
{
    FarPointer form = data_far_pointer(CURRENT_FORM);
    CALLF(form_option_set_disabled, form.offset, form.segment, option, 1);
}
static void all_options_shown(void)
{
    FarPointer form = data_far_pointer(CURRENT_FORM);
    CALLF(form_enable_all_options, form.offset, form.segment);
    form = data_far_pointer(CURRENT_FORM);
    CALLF(form_show_all_options, form.offset, form.segment);
}

/* The view mode: the cursor moves freely over the map (the selected unit drawn still). The ORDERS
 * menu then has only Activate and Disband. */
LIFTED_FAR(view_mode_enter) /* void (void) */
{
    set_data_word(VIEW_MODE, 1);
    int16_t unit = selected_unit();
    if (unit >= 0)
        CALLF(map_view_draw_area, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 1, 1, 1);
    all_options_shown();
    static const uint16_t disabled[] = {ORDER_WAIT, ORDER_NO_ORDERS, ORDER_FORTIFY, ORDER_SENTRY, ORDER_BUILD_COLONY};
    for (unsigned i = 0; i < sizeof disabled / sizeof *disabled; i++)
        option_disabled(disabled[i]);
    static const uint16_t hidden[] = {
        ORDER_DUMP_CARGO, ORDER_FORTIFY_SHIP, ORDER_BUILD_COLONY, ORDER_JOIN_COLONY, ORDER_CLEAR_FOREST,
        ORDER_PLOW, ORDER_ROAD, ORDER_LOAD, ORDER_UNLOAD, ORDER_PILLAGE, ORDER_RETURN_TO_EUROPE,
        ORDER_GO_TO_PORT, ORDER_GO_TO_PLACE, ORDER_TRADE_ROUTE, ORDER_SEPARATOR_1, ORDER_SEPARATOR_2,
    };
    for (unsigned i = 0; i < sizeof hidden / sizeof *hidden; i++)
        option_hidden(hidden[i]);
    orders_return_void();
}

/* The ORDERS menu for the selected unit (out of the view mode): Build Colony for a colonist (Join
 * Colony in a colony; not for an Indian convert), the pioneer's work (Clear Forest or Plow Fields
 * as the land is; neither on hills or mountains), a ship's or a land unit's orders, the cargo's for
 * a carrier (Load and Unload in a colony, Dump Cargo with goods aboard). */
LIFTED_FAR(orders_menu_update) /* void (void) */
{
    orders_frame_open(0xc, 0);
    int16_t unit = selected_unit();
    if (data_word(VIEW_MODE) != 0)
        goto done;
    all_options_shown();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    uint8_t terrain = (uint8_t)CALLF(map_terrain_type, U16(x), U16(y));
    /* the flags unit_order_abilities sets, in the original's frame */
    uint16_t colonist = orders_local(0xa), pioneer = orders_local(2);
    WW(SS, colonist, 0);
    WW(SS, pioneer, 0);
    if (S16(CALLF(unit_job, U16(unit))) >= 0)
        CALLF(unit_order_abilities, U16(unit), colonist, pioneer);
    option_hidden(ORDER_PILLAGE);
    if (RW(SS, colonist) == 0) {
        option_hidden(ORDER_BUILD_COLONY);
        option_hidden(ORDER_JOIN_COLONY);
    } else if (colony_on(x, y) >= 0) {
        option_hidden(ORDER_BUILD_COLONY);
    } else {
        option_hidden(ORDER_JOIN_COLONY);
        if (unit_byte(unit, UNIT_SPECIALTY) == INDIAN_CONVERT)
            option_disabled(ORDER_BUILD_COLONY);
    }
    if (RW(SS, pioneer) == 0) {
        option_disabled(ORDER_CLEAR_FOREST);
        option_disabled(ORDER_PLOW);
        option_disabled(ORDER_ROAD);
    }
    if (terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC)
        option_hidden(ORDER_PLOW);
    else
        option_hidden(ORDER_CLEAR_FOREST);
    if (terrain == TERRAIN_MOUNTAINS || terrain == TERRAIN_HILLS) {
        option_hidden(ORDER_PLOW);
        option_hidden(ORDER_CLEAR_FOREST);
    }
    uint8_t type = unit_type_of(selected_unit());
    if (is_ship_type(type)) {
        if (terrain != TERRAIN_SEA_LANE)
            option_disabled(ORDER_RETURN_TO_EUROPE);
        option_hidden(ORDER_GO_TO_PLACE);
        option_hidden(ORDER_FORTIFY);
    } else {
        option_hidden(ORDER_RETURN_TO_EUROPE);
        option_hidden(ORDER_GO_TO_PORT);
        option_hidden(ORDER_FORTIFY_SHIP);
    }
    if (unit_type_byte(unit_type_of(selected_unit()), UNIT_TYPE_CARGO) != 0) {
        if (S16(CALLF(map_colony_nation, U16(x), U16(y))) < 0) {
            option_disabled(ORDER_LOAD);
            option_disabled(ORDER_UNLOAD);
        }
        if (unit_byte(selected_unit(), UNIT_CARGO_COUNT) == 0)
            option_disabled(ORDER_DUMP_CARGO);
    } else {
        option_hidden(ORDER_LOAD);
        option_hidden(ORDER_UNLOAD);
        option_hidden(ORDER_TRADE_ROUTE);
        option_hidden(ORDER_DUMP_CARGO);
    }
done:
    orders_frame_close();
    orders_return_void();
}

/* The selection of the next unit wanting orders (`skip`: even when the selected one still wants
 * them: W), the unit selected before drawn again (and its surroundings revealed). A unit found is
 * selected: out of the view mode, the cursor on it (the view redrawn around it unless the unit was
 * fortified, fortifying, plowing or building a road: then the result is 1 and nothing is redrawn).
 * None: "End of Turn", the view mode (the turn over at once when the player gave orders this turn,
 * unless the End of Turn option is on). Then the ORDERS menu, and the tutorial's hint (checked without the tutorial: its hints wait). */
LIFTED_FAR_CHECKED_WHEN(unit_select_next, !tutorial_on()) /* int (int skip) */
{
    orders_frame_open(4, 0);
    uint16_t woken = 0;
    int redraw = data_word(VIEW_MODE) == 0 ? 0 : 1;
    int16_t unit = selected_unit();
    if (unit >= 0) {
        set_data_word(SELECTED_UNIT_BLINKS, 0);
        AX = U16(unit);
        CALLF0(unit_reveal_surroundings);
        unit = selected_unit();
        CALLF(map_view_draw_area, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 1, 1, 1);
        set_data_word(SELECTED_UNIT_BLINKS, 1);
    }
    AX = data_word(HEADER_UNIT_INDEX);
    if (!CALLF0(unit_wants_orders) || orders_arg(0) != 0) {
        AX = data_word(HEADER_UNIT_INDEX);
        CALLF(unit_select, CALLF0(unit_find_next_wanting_orders));
        uint8_t orders = unit_byte(selected_unit(), UNIT_ORDERS);
        if (orders == ORDERS_FORTIFY || orders == ORDERS_FORTIFIED || orders == ORDERS_PLOW || orders == ORDERS_ROAD) {
            redraw = 0;
            woken = 1;
        } else {
            redraw = 1;
        }
    }
    if (selected_unit() >= 0) {
        set_data_word(VIEW_MODE, 0);
        set_data_word(END_OF_TURN, 0);
        unit = selected_unit();
        if (!woken && CALLF(map_is_inner_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y))) {
            unit = selected_unit();
            CALLF(map_cursor_set, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
            if (redraw)
                CALLF(map_view_redraw_area, data_word(CURSOR_X), data_word(CURSOR_Y), data_word(CURSOR_X),
                      data_word(CURSOR_Y), 0);
        }
        CALLF0(orders_menu_update);
    } else {
        set_data_word(END_OF_TURN, 1);
        CALLF0(view_mode_enter);
        if (data_word(PLAYER_GAVE_ORDERS) != 0 && !(data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_END_OF_TURN))
            set_data_word(HUMAN_TURN_ACTIVE, 0);
    }
    if (selected_unit() >= 0 && (data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL))
        call_near_function(tutorial_advise_selected_unit, 0);
    orders_frame_close();
    orders_return_word(woken);
}
