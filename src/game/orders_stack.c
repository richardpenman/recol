/* More of the player's orders (overlay 01): disbanding, goods overboard, trade routes, and the
 * active unit of a stack. */
#include "orders.h"

/* ---- disband ---- */

/* Whether D does nothing: outside the cheat mode, the cursor's tile is another nation's. */
static int disband_refused(void)
{
    int16_t nation = (int8_t)CALLF(map_occupant_nation, data_word(CURSOR_X), data_word(CURSOR_Y));
    return !cheat_mode() && nation != S16(data_word(VIEWING_NATION));
}

/* D: disband the unit under the cursor (the selected one, out of the view mode), once the player is
 * sure (SUREDISBAND; a ship carrying units: DISBANDSHIP, the units left on the tile). The units after
 * it are renumbered: the selection follows; with none left, the view mode. In the cheat mode an
 * empty tile's colony (SUREDISBAND) or village goes too. Checked only when it does nothing (the
 * other cases wait for the player). */
LIFTED_FAR_CHECKED_WHEN(selected_unit_disband, disband_refused()) /* void (void) */
{
    orders_frame_open(6, 0);
    int16_t cursor_x = S16(data_word(CURSOR_X)), cursor_y = S16(data_word(CURSOR_Y));
    if (disband_refused())
        goto done;
    int16_t unit = stack_at(cursor_x, cursor_y);
    if (data_word(VIEW_MODE) == 0)
        unit = selected_unit();
    if (unit >= 0) {
        if (unit_is_ship_type(unit)) {
            CALLF(ship_lift_with_passengers, U16(unit));
            int16_t aboard = S16(CALLF(unit_stack_total, U16(unit), 2));
            CALLF(unit_stack_move_to, U16(unit), U16(cursor_x), U16(cursor_y));
            if (aboard > 1) {
                show_with_advisor(DISBAND_SHIP_SECTION, 0);
                goto done;
            }
        }
        CALLF(message_set_table_string, 0, unit_type_name_index(unit_type_of(unit)));
        if (show_game_text(SURE_DISBAND_SECTION) != 1)
            goto done;
        CALLF(unit_delete, U16(unit));
        redraw_map_view();
        if (unit > selected_unit())
            goto done;
        if (unit < selected_unit())
            set_data_word(HEADER_UNIT_INDEX, U16(selected_unit() - 1));
        if (S16(data_word(UNIT_COUNT)) <= selected_unit())
            CALLF(unit_select, 0);
        if (S16(data_word(UNIT_COUNT)) < 1) {
            CALLF0(view_mode_enter);
            goto done;
        }
        if (data_word(VIEW_MODE) == 0) {
            int16_t selected = selected_unit();
            CALLF(map_view_centre_on, unit_byte(selected, UNIT_X), unit_byte(selected, UNIT_Y), 1);
        }
        goto done;
    }
    if (!cheat_mode())
        goto done;
    int16_t colony = colony_on(cursor_x, cursor_y);
    if (colony >= 0) {
        CALLF(message_set_string, 0, U16(COLONIES + colony * COLONY_SIZE + COLONY_NAME), DS);
        if (show_game_text(SURE_DISBAND_COLONY_SECTION) == 1) {
            CALLF(colony_delete, U16(colony));
            redraw_map_view();
        }
        goto done;
    }
    int16_t village = S16(CALLF(village_at, U16(cursor_x), U16(cursor_y)));
    if (village >= 0) {
        CALLF(village_delete, U16(village));
        redraw_map_view();
    }
done:
    orders_frame_close();
    orders_return_void();
}

/* ---- goods overboard ---- */

static int has_no_cargo(void) { return unit_byte(selected_unit(), UNIT_CARGO_COUNT) == 0; }

/* Throw goods overboard (OVERBOARD): a menu of the holds ("Nothing" first, as 99); the hold chosen
 * is emptied. Checked when the unit carries nothing (the menu waits for the player). */
LIFTED_FAR_CHECKED_WHEN(selected_unit_dump_cargo, has_no_cargo()) /* void (void) */
{
    orders_frame_open(0x5e, 0);
    int16_t unit = selected_unit();
    if (unit_byte(unit, UNIT_CARGO_COUNT) != 0) {
        set_data_word(MESSAGE_ADVISOR, 0);
        FarPointer message = load_game_message(OVERBOARD_SECTION);
        if (!far_pointer_is_null(message)) {
            CALLF(string_table_entry_far, data_word(LABEL_NOTHING));
            CALLF(message_add_element, message.offset, message.segment, AX, DX, 99);
            uint16_t line = orders_local(0x50);
            for (int16_t hold = 0; hold < unit_byte(unit, UNIT_CARGO_COUNT); hold++) {
                uint16_t cargo = CALLF(unit_cargo_type, U16(unit), U16(hold));
                WB(SS, line, 0);
                uint16_t amount = CALLF(unit_cargo_amount, U16(unit), U16(hold));
                CALLF(text_append_number, line, SS, amount);
                CALLF(text_append_space, line);
                CALLF(text_append_table_string, line, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
                CALLF(message_add_element, message.offset, message.segment, line, SS, U16(hold + 1));
            }
            int16_t chosen = S16(call_far_function_popping(message_run, 2, message.offset, message.segment));
            if (chosen > 0 && chosen != 99)
                CALLF(unit_unload_hold, U16(unit), U16(chosen - 1));
        }
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    orders_frame_close();
    orders_return_void();
}

/* ---- trade routes ---- */

/* T: a trade route for a wagon train or ship (land routes for the one, sea routes for the other),
 * chosen from a list (TRADESELECT), then the stop to head for; the unit follows it. None defined:
 * TRADENONE. Not checked: it waits for the player. */
LIFTED_FAR_UNCHECKED(selected_unit_trade_route) /* void (void) */
{
    orders_frame_open(8, 0);
    if (data_word(TRADE_ROUTE_COUNT) == 0) {
        show_with_advisor(ORDERS_TRADE_NONE_SECTION, 0);
    } else {
        int16_t unit = selected_unit();
        uint16_t kind = unit_is_ship_type(unit) ? 2 : 1;
        int16_t route = S16(CALLF(trade_route_choose, kind, CALLF(unit_trade_route, U16(unit)), ORDERS_TRADE_SELECT_SECTION));
        if (route >= 0) {
            if (S16(CALLF(unit_trade_route, U16(unit))) != route) {
                CALLF(unit_set_trade_route, U16(unit), U16(route));
                CALLF(unit_set_trade_route_stop, U16(unit), 0);
            }
            uint16_t stop = CALLF(unit_trade_route_stop, U16(unit));
            CALLF(trade_route_select, U16(route));
            int16_t next = S16(CALLF(trade_route_choose_stop, stop));
            if (next >= 0) {
                CALLF(unit_set_trade_route_stop, U16(unit), U16(next));
                set_unit_orders(unit, ORDERS_TRADE_ROUTE);
                CALLF(unit_follow_trade_route, U16(unit), 1);
            }
        }
    }
    orders_frame_close();
    orders_return_void();
}

/* ---- the active unit of a stack ---- */

/* The message record's fields set for the stack's menu (less certain). */
enum {
    MESSAGE_FIELD_46 = 0x46,
    MESSAGE_FIELD_4A = 0x4a,
    MESSAGE_FLAGS_FIELD = 0x0a,
    STACK_MENU_LINES = 10,      /* the units listed at most */
    STACK_MENU_PICTURE = 0x13,  /* ICONS.SS' sprite shown with the menu */
};

static int16_t first_on_tile(int16_t unit)
{
    AX = U16(unit);
    return S16(CALLF0(unit_first_on_tile));
}
static int can_move(int16_t unit)
{
    AX = U16(unit);
    return CALLF0(unit_can_move) != 0;
}
static int is_own_stack(int16_t unit)
{
    return unit >= 0 && (unit_byte(unit, UNIT_NATION) & 0x0f) == data_byte(PLAYING_NATION);
}

/* Whether choosing the tile's active unit waits for the player: the playing nation's stack, of more
 * than one unit or of one that cannot move and has no orders (the menu of its units). */
static int stack_menu_shown(int16_t x, int16_t y)
{
    int16_t unit = stack_at(x, y);
    if (!is_own_stack(unit))
        return 0;
    unit = first_on_tile(unit);
    if (next_on_tile(unit) >= 0)
        return 1;
    return !can_move(unit) && unit_byte(unit, UNIT_ORDERS) == 0;
}

/* The click or Enter on a tile of the player's units: alone, the unit (when it can move or had
 * orders) is activated, its orders cleared; several: a menu lists them (up to 10: nationality, type,
 * a colonist's specialty or "expert"), the one chosen is. The selection moves to it (the unit
 * selected before drawn without blinking), and on to the next wanting orders if need be. Returns 1
 * when no unit was activated. Checked when the menu is not shown (nor the tutorial's hints). */
LIFTED_FAR_CHECKED_WHEN(unit_stack_choose_active, !tutorial_on() && !stack_menu_shown(S16(arg_far(0)), S16(arg_far(1)))) /* int (int x, int y) */
{
    orders_frame_open(0x64, 1);
    int16_t x = S16(orders_arg(0)), y = S16(orders_arg(1));
    uint16_t result = 1;
    FarPointer message = far_pointer(0, 0);
    int16_t chosen;
    int16_t first = stack_at(x, y);
    if (!is_own_stack(first))
        goto done;
    CALLF(unit_stack_sort, U16(first), 0);
    first = first_on_tile(first);
    if (S16(data_word((uint16_t)(ai_unit(first) + UNIT_NEXT_ON_TILE))) < 0 &&
        (can_move(first) || unit_byte(first, UNIT_ORDERS) != 0)) {
        set_unit_orders(first, ORDERS_NONE);
        chosen = first;
    } else {
        CALLF(message_create, 0x800, data_word(LARGE_FONT), data_word(LARGE_FONT + 2));
        message = far_pointer_result();
        set_local_word(0x5c, message.offset);
        set_local_word(0x5a, message.segment);
        if (far_pointer_is_null(message))
            goto done;
        set_far_word(message, MESSAGE_FIELD_46, 0);
        set_far_word(message, MESSAGE_FIELD_4A, 2);
        set_far_word(message, MESSAGE_FLAGS_FIELD, (uint16_t)(far_word(message, MESSAGE_FLAGS_FIELD) | 0x82));
        uint16_t text = orders_local(0x50);
        int16_t unit = first, count = 0;
        uint16_t line = 1;
        do {
            CALLF(string_table_entry_far, data_word((uint16_t)(NATIONALITY_NAMES + unit_nation_of(unit) * 2)));
            CALLF(crt_far_strcpy, text, SS, AX, DX);
            CALLF(text_append_space, text);
            CALLF(string_table_entry_far, unit_type_name_index(unit_type_of(unit)));
            CALLF(crt_far_strcat, text, SS, AX, DX);
            if (S16(CALLF(unit_job, U16(unit))) >= 0) {
                CALLF(crt_strcat, text, OPEN_PARENTHESIS);
                uint8_t job = (uint8_t)CALLF(unit_job, U16(unit));
                uint8_t specialty = unit_byte(unit, UNIT_SPECIALTY);
                uint16_t name;
                if (specialty == job)
                    name = data_word(LABEL_EXPERT);
                else if (specialty == NO_SPECIALTY)
                    name = data_word(LABEL_NO_SPECIALTY);
                else
                    name = data_word((uint16_t)(JOBS + (int8_t)specialty * JOB_SIZE + JOB_NAME));
                set_local_word(0x54, name);
                CALLF(string_table_entry_far, name);
                CALLF(crt_far_strcat, text, SS, AX, DX);
                CALLF(crt_strcat, text, CLOSE_PARENTHESIS);
            }
            CALLF(message_add_icon, message.offset, message.segment, data_word(ICON_SPRITES),
                  data_word(ICON_SPRITES + 2), U16(unit), text, SS, line);
            line++;
            unit = next_on_tile(unit);
            count++;
        } while (unit >= 0 && count < STACK_MENU_LINES);
        CALLF(message_set_picture, message.offset, message.segment, data_word(ICON_SPRITES),
              data_word(ICON_SPRITES + 2), STACK_MENU_PICTURE);
        int16_t answer = S16(call_far_function_popping(message_run, 2, message.offset, message.segment));
        if (answer < 1)
            goto done;
        chosen = first;
        for (; answer > 1; answer--)
            chosen = next_on_tile(chosen);
    }
    if (selected_unit() >= 0) {
        int16_t selected = selected_unit();
        set_data_word(SELECTED_UNIT_BLINKS, 0);
        CALLF(map_view_draw_area, unit_byte(selected, UNIT_X), unit_byte(selected, UNIT_Y), 1, 1, 1);
        set_data_word(SELECTED_UNIT_BLINKS, 1);
    }
    CALLF(unit_select, U16(chosen));
    if (selected_unit() >= 0)
        set_unit_orders(selected_unit(), ORDERS_NONE);
    CALLF(unit_select_next, 0);
    result = 0;
done:
    if (!far_pointer_is_null(message))
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
    orders_frame_close();
    orders_return_word(result);
}
