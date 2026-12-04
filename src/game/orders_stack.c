/* More of the player's orders (overlay 01): disbanding, goods overboard, trade routes, and the
 * active unit of a stack. */
#include "orders.h"

/* ---- disband ---- */

/* Whether D does nothing: outside the cheat mode, the cursor's tile is another nation's. */
static int disband_refused(void)
{
    int16_t nation = (int8_t)c_map_occupant_nation(data_word(CURSOR_X), data_word(CURSOR_Y));
    return !cheat_mode() && nation != S16(data_word(VIEWING_NATION));
}

/* D: disband the unit under the cursor (the selected one, out of the view mode), once the player is
 * sure (SUREDISBAND; a ship carrying units: DISBANDSHIP, the units left on the tile). The units after
 * it are renumbered: the selection follows; with none left, the view mode. In the cheat mode an
 * empty tile's colony (SUREDISBAND) or village goes too. Checked only when it does nothing (the
 * other cases wait for the player). */
int selected_unit_disband_checked(void)
{
    return disband_refused();
}

NATIVE_FAR_CHECKED_WHEN(selected_unit_disband_checked) void selected_unit_disband_native(void)
{
    frame_enter_saving(6, 0);
    int16_t cursor_x = S16(data_word(CURSOR_X)), cursor_y = S16(data_word(CURSOR_Y));
    if (disband_refused())
        goto done;
    int16_t unit = stack_at(cursor_x, cursor_y);
    if (data_word(VIEW_MODE) == 0)
        unit = selected_unit();
    if (unit >= 0) {
        if (unit_is_ship(unit)) {
            c_ship_lift_with_passengers(unit);
            int16_t aboard = S16(c_unit_stack_total(unit, 2));
            c_unit_stack_move_to(unit, cursor_x, cursor_y);
            if (aboard > 1) {
                show_with_advisor(DISBAND_SHIP_SECTION, 0);
                goto done;
            }
        }
        c_message_set_table_string(0, unit_type_name(unit_type_of(unit)));
        if (show_game_text(SURE_DISBAND_SECTION) != 1)
            goto done;
        c_unit_delete(unit);
        redraw_map_view();
        if (unit > selected_unit())
            goto done;
        if (unit < selected_unit())
            set_data_word(HEADER_UNIT_INDEX, U16(selected_unit() - 1));
        if (S16(data_word(UNIT_COUNT)) <= selected_unit())
            c_unit_select(0);
        if (S16(data_word(UNIT_COUNT)) < 1) {
            c_view_mode_enter();
            goto done;
        }
        if (data_word(VIEW_MODE) == 0) {
            int16_t selected = selected_unit();
            c_map_view_centre_on(unit_byte(selected, UNIT_X), unit_byte(selected, UNIT_Y), 1);
        }
        goto done;
    }
    if (!cheat_mode())
        goto done;
    int16_t colony = colony_on(cursor_x, cursor_y);
    if (colony >= 0) {
        c_message_set_string(0, far_pointer(DS, U16(COLONIES + colony * COLONY_SIZE + COLONY_NAME)));
        if (show_game_text(SURE_DISBAND_COLONY_SECTION) == 1) {
            c_colony_delete(colony);
            redraw_map_view();
        }
        goto done;
    }
    int16_t village = S16(c_village_at(cursor_x, cursor_y));
    if (village >= 0) {
        c_village_delete(village);
        redraw_map_view();
    }
done:
    frame_leave();
}

/* ---- goods overboard ---- */

static int has_no_cargo(void) { return unit_byte(selected_unit(), UNIT_CARGO_COUNT) == 0; }

/* Throw goods overboard (OVERBOARD): a menu of the holds ("Nothing" first, as 99); the hold chosen
 * is emptied. Checked when the unit carries nothing (the menu waits for the player). */
int selected_unit_dump_cargo_checked(void)
{
    return has_no_cargo();
}

NATIVE_FAR_CHECKED_WHEN(selected_unit_dump_cargo_checked) void selected_unit_dump_cargo_native(void)
{
    frame_enter_saving(0x5e, 0);
    int16_t unit = selected_unit();
    if (unit_byte(unit, UNIT_CARGO_COUNT) != 0) {
        set_data_word(MESSAGE_ADVISOR, 0);
        FarPointer message = load_game_message(OVERBOARD_SECTION);
        if (!far_pointer_is_null(message)) {
            FarPointer string_entry = c_string_table_entry_far(data_word(LABEL_NOTHING));
            c_message_add_element(message, string_entry, 99);
            uint16_t line = local_address(0x50);
            for (int16_t hold = 0; hold < unit_byte(unit, UNIT_CARGO_COUNT); hold++) {
                uint16_t cargo = c_unit_cargo_type(unit, hold);
                WB(SS, line, 0);
                uint16_t amount = c_unit_cargo_amount(unit, hold);
                c_text_append_number(far_pointer(SS, line), amount);
                c_text_append_space(line);
                c_text_append_table_string(line, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
                c_message_add_element(message, far_pointer(SS, line), hold + 1);
            }
            int16_t chosen = S16(c_message_run(message));
            if (chosen > 0 && chosen != 99)
                c_unit_unload_hold(unit, chosen - 1);
        }
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    frame_leave();
}

/* ---- trade routes ---- */

/* T: a trade route for a wagon train or ship (land routes for the one, sea routes for the other),
 * chosen from a list (TRADESELECT), then the stop to head for; the unit follows it. None defined:
 * TRADENONE. Not checked: it waits for the player. */
NATIVE_FAR_UNCHECKED void selected_unit_trade_route_native(void)
{
    frame_enter_saving(8, 0);
    if (data_word(TRADE_ROUTE_COUNT) == 0) {
        show_with_advisor(ORDERS_TRADE_NONE_SECTION, 0);
    } else {
        int16_t unit = selected_unit();
        uint16_t kind = unit_is_ship(unit) ? 2 : 1;
        int16_t route = S16(c_trade_route_choose(kind, c_unit_trade_route(unit), ORDERS_TRADE_SELECT_SECTION));
        if (route >= 0) {
            if (S16(c_unit_trade_route(unit)) != route) {
                c_unit_set_trade_route(unit, route);
                c_unit_set_trade_route_stop(unit, 0);
            }
            uint16_t stop = c_unit_trade_route_stop(unit);
            c_trade_route_select(route);
            int16_t next = S16(c_trade_route_choose_stop(stop));
            if (next >= 0) {
                c_unit_set_trade_route_stop(unit, next);
                set_unit_orders(unit, ORDERS_TRADE_ROUTE);
                c_unit_follow_trade_route(unit, 1);
            }
        }
    }
    frame_leave();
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

static int can_move(int16_t unit)
{
    return c_unit_can_move(unit) != 0;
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
    unit = first_unit_on_tile(unit);
    if (next_unit_on_tile(unit) >= 0)
        return 1;
    return !can_move(unit) && unit_byte(unit, UNIT_ORDERS) == 0;
}

/* The click or Enter on a tile of the player's units: alone, the unit (when it can move or had
 * orders) is activated, its orders cleared; several: a menu lists them (up to 10: nationality, type,
 * a colonist's specialty or "expert"), the one chosen is. The selection moves to it (the unit
 * selected before drawn without blinking), and on to the next wanting orders if need be. Returns 1
 * when no unit was activated. Checked when the menu is not shown (nor the tutorial's hints). */
int unit_stack_choose_active_checked(void)
{
    return !tutorial_on() && !stack_menu_shown(S16(arg_far(0)), S16(arg_far(1)));
}

NATIVE_FAR_CHECKED_WHEN(unit_stack_choose_active_checked) int16_t unit_stack_choose_active_native(int16_t x, int16_t y)
{
    frame_enter_saving(0x64, 1);
    uint16_t result = 1;
    FarPointer message = far_pointer(0, 0);
    int16_t chosen;
    int16_t first = stack_at(x, y);
    if (!is_own_stack(first))
        goto done;
    c_unit_stack_sort(first, 0);
    first = first_unit_on_tile(first);
    if (S16(data_word((uint16_t)(unit_record(first) + UNIT_NEXT_ON_TILE))) < 0 &&
        (can_move(first) || unit_byte(first, UNIT_ORDERS) != 0)) {
        set_unit_orders(first, ORDERS_NONE);
        chosen = first;
    } else {
        c_message_create(0x800, data_far_pointer(LARGE_FONT));
        message = far_pointer_result();
        set_local_word(0x5c, message.offset);
        set_local_word(0x5a, message.segment);
        if (far_pointer_is_null(message))
            goto done;
        set_far_word(message, MESSAGE_FIELD_46, 0);
        set_far_word(message, MESSAGE_FIELD_4A, 2);
        set_far_word(message, MESSAGE_FLAGS_FIELD, (uint16_t)(far_word(message, MESSAGE_FLAGS_FIELD) | 0x82));
        uint16_t text = local_address(0x50);
        int16_t unit = first, count = 0;
        uint16_t line = 1;
        do {
            c_crt_far_strcpy(far_pointer(SS, text), c_string_table_entry_far(data_word((uint16_t)(NATIONALITY_NAMES + unit_nation_of(unit) * 2))));
            c_text_append_space(text);
            c_crt_far_strcat(far_pointer(SS, text), c_string_table_entry_far(unit_type_name(unit_type_of(unit))));
            if (S16(c_unit_job(unit)) >= 0) {
                c_crt_strcat(text, OPEN_PARENTHESIS);
                uint8_t job = (uint8_t)c_unit_job(unit);
                uint8_t specialty = unit_byte(unit, UNIT_SPECIALTY);
                uint16_t name;
                if (specialty == job)
                    name = data_word(LABEL_EXPERT);
                else if (specialty == NO_SPECIALTY)
                    name = data_word(LABEL_NO_SPECIALTY);
                else
                    name = data_word((uint16_t)(JOBS + (int8_t)specialty * JOB_SIZE + JOB_NAME));
                set_local_word(0x54, name);
                c_crt_far_strcat(far_pointer(SS, text), c_string_table_entry_far(name));
                c_crt_strcat(text, CLOSE_PARENTHESIS);
            }
            c_message_add_icon(message, data_far_pointer(ICON_SPRITES), unit, far_pointer(SS, text), line);
            line++;
            unit = next_unit_on_tile(unit);
            count++;
        } while (unit >= 0 && count < STACK_MENU_LINES);
        c_message_set_picture(message, data_far_pointer(ICON_SPRITES), STACK_MENU_PICTURE);
        int16_t answer = S16(c_message_run(message));
        if (answer < 1)
            goto done;
        chosen = first;
        for (; answer > 1; answer--)
            chosen = next_unit_on_tile(chosen);
    }
    if (selected_unit() >= 0) {
        int16_t selected = selected_unit();
        set_data_word(SELECTED_UNIT_BLINKS, 0);
        c_map_view_draw_area(unit_byte(selected, UNIT_X), unit_byte(selected, UNIT_Y), 1, 1, 1);
        set_data_word(SELECTED_UNIT_BLINKS, 1);
    }
    c_unit_select(chosen);
    if (selected_unit() >= 0)
        set_unit_orders(selected_unit(), ORDERS_NONE);
    c_unit_select_next(0);
    result = 0;
done:
    if (!far_pointer_is_null(message))
        c_memory_free(message);
    frame_leave();
    return (int16_t)result;
}
