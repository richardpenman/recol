/* The colony screen (overlay 02): goods loaded on a ship (or a wagon train) at the selected
 * colony, unloaded, and moved between two of them, with the amount asked for when the Shift key
 * is held. These ask the player (HOWMUCH1-3, WAREHOUSEFULL): not checked against the originals. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"

static uint16_t unit_type_name(int16_t unit)
{
    uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}

static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }

static void set_message_number(uint16_t slot, int16_t number)
{
    call_far_function(message_set_number, 3, slot, (uint16_t)number, (uint16_t)(number < 0 ? 0xffff : 0));
}

/* "How much?" (the section; the default `amount`): the number typed, at most `amount`, or -1 when
 * the player cancelled. */
static int16_t ask_amount(uint16_t section, int16_t amount)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = (uint16_t)amount;
    uint16_t cancelled = call_far_function(message_show_number_input, 0);
    if (cancelled)
        return -1;
    return (int16_t)call_far_function(clamp, 3, data_word(MESSAGE_INPUT_NUMBER), cancelled, (uint16_t)amount);
}

/* "<amount> <goods> <label 2> <where>" on the status line. */
static void show_moved(int16_t cargo)
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_number, 1, data_word(HOLD_AMOUNT));
    call_far_function(status_append_table_string, 1, cargo_name(cargo));
    call_far_function(status_append_message_label_2, 1, 2);
}

/* Loads the colony's goods on the unit (`load`: otherwise only checks there are some), a hundred
 * at most or what fits (`ask`: as many as the player says). Returns 0 when done, 1 when not (the
 * reason on the status line). */
LIFTED_FAR_UNCHECKED(colony_load_cargo) /* int (int unit, int cargo, int load, int ask) */
{
    int16_t unit = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1);
    uint16_t load = arg_far(2), ask = arg_far(3);
    uint16_t saved = SP;
    uint16_t room_pointer = stack_reserve(2);
    int16_t result = 1;
    int problem = 0;
    if ((int16_t)data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo)) < 1) {
        call_far_function(status_hide, 1, 1);
        call_far_function(status_append_message_label_2, 1, 6);
        call_far_function(status_append_table_string, 1, cargo_name(cargo));
        call_far_function(status_append_message_label_2, 1, 7);
        problem = 1;
    } else if (data_word(COLONY_SCREEN_OPEN) && data_word(SELECTED_COLONY_CARRIER_COUNT) == 0) {
        call_far_function(status_hide, 1, 1);
        call_far_function(status_append_message_label_2, 1, 5);
        call_far_function(status_append_table_string, 1, cargo_name(cargo));
        call_far_function(status_remove_last_character, 0);
        call_far_function(status_append, 2, EXCLAMATION_MARK, DS);
        problem = 1;
    }
    if (problem) {
        uint16_t duration = data_word(MOUSE_PREVIOUS_BUTTONS) ? 0 : 0x78;
        call_far_function(colony_screen_status_show, 3, 3, duration, 0);
        set_data_word(COLONY_SCREEN_MOUSE_AREA, 0x14);
    } else if (load) {
        if (!call_far_function(unit_cargo_room, 3, (uint16_t)unit, (uint16_t)cargo, room_pointer)) {
            call_far_function(status_hide, 1, 1);
            call_far_function(status_append_message_label_2, 1, 4);
            call_far_function(status_append_table_string, 1, cargo_name(cargo));
            call_far_function(status_remove_last_character, 0);
            call_far_function(status_append, 2, EXCLAMATION_MARK_2, DS);
            call_far_function(colony_screen_status_show, 3, 3, 0x78, 0);
        } else {
            int16_t amount = (int16_t)data_word(room_pointer);
            if (amount > 100)
                amount = 100;
            int16_t stock = (int16_t)data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo));
            if (stock <= amount)
                amount = stock;
            if (ask) {
                call_far_function(message_set_table_string, 2, 0, cargo_name(cargo));
                call_far_function(message_set_table_string, 2, 1, unit_type_name(unit));
                set_message_number(0, amount);
                int16_t typed = ask_amount(LOAD_AMOUNT_SECTION, amount);
                if (typed >= 0 && typed <= amount)
                    amount = typed;
                if (typed < 0 || amount <= 0)
                    goto done;
            }
            call_far_function(selected_colony_load_unit, 3, (uint16_t)unit, (uint16_t)cargo, (uint16_t)amount);
            show_moved(cargo);
            call_far_function(status_append_table_string, 1, unit_type_name(unit));
            call_far_function(colony_screen_status_show, 3, 1, 0x78, 0);
            if (data_word(COLONY_SCREEN_OPEN))
                call_far_function(colony_screen_redraw, 0);
            result = 0;
        }
    } else {
        result = 0;
    }
done:
    SP = saved;
    AX = (uint16_t)result;
}

/* Unloads the unit's goods into the colony (`ask`: as many as the player says, the rest staying
 * aboard), beyond the warehouses only if the player agrees (WAREHOUSEFULL, with the colony screen
 * open). Returns 0 when done, 1 when not. */
LIFTED_FAR_UNCHECKED(colony_unload_cargo) /* int (int unit, int cargo, int ask) */
{
    int16_t unit = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1);
    int16_t kept = 0;
    int16_t hold = (int16_t)call_far_function(unit_find_cargo, 2, (uint16_t)unit, (uint16_t)cargo);
    if (hold < 0) {
        if (data_word(COLONY_SCREEN_OPEN)) {
            call_far_function(status_hide, 1, 1);
            call_far_function(status_append_message_label_2, 1, 9);
            call_far_function(status_append_table_string, 1, cargo_name(cargo));
            call_far_function(status_append_message_label_2, 1, 10);
            call_far_function(colony_screen_status_show, 3, 3, 0x78, 0);
        }
        AX = 1;
        return;
    }
    if (arg_far(2)) {
        call_far_function(message_set_table_string, 2, 0, cargo_name(cargo));
        call_far_function(message_set_table_string, 2, 1, unit_type_name(unit));
        call_far_function(message_set_string, 3, 2, (uint16_t)(colony_record() + COLONY_NAME), DS);
        set_message_number(0, (int16_t)data_word(HOLD_AMOUNT));
        int16_t typed = ask_amount(UNLOAD_AMOUNT_SECTION, (int16_t)data_word(HOLD_AMOUNT));
        if (typed < 0) {
            AX = 1;
            return;
        }
        kept = (int16_t)(data_word(HOLD_AMOUNT) - typed);
        if (typed <= (int16_t)data_word(HOLD_AMOUNT))
            set_data_word(HOLD_AMOUNT, (uint16_t)typed);
        if (typed <= 0) {
            AX = 1;
            return;
        }
    }
    int16_t capacity = (int16_t)call_far_function(selected_colony_storage_capacity, 0);
    uint16_t record = colony_record();
    int16_t stock = (int16_t)data_word((uint16_t)(record + COLONY_GOODS + 2 * cargo));
    if ((int16_t)(stock + data_word(HOLD_AMOUNT)) > capacity && cargo != FOOD && data_word(COLONY_SCREEN_OPEN)) {
        call_far_function(message_set_string, 3, 0, (uint16_t)(record + COLONY_NAME), DS);
        call_far_function(message_set_table_string, 2, 1, cargo_name(cargo));
        set_message_number(0, (int16_t)data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo)));
        set_message_number(1, capacity);
        set_message_number(2, (int16_t)data_word(HOLD_AMOUNT));
        if (call_far_function(message_show_with_advisor, 2, WAREHOUSE_FULL_SECTION, 5) != 2) {
            AX = 1;
            return;
        }
    }
    uint16_t amount = data_word(HOLD_AMOUNT);
    call_far_function(unit_unload_hold, 2, (uint16_t)unit, (uint16_t)hold);
    uint16_t goods = (uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo);
    set_data_word(goods, (uint16_t)(data_word(goods) + amount));
    call_far_function(unit_load_cargo, 3, (uint16_t)unit, (uint16_t)cargo, (uint16_t)kept);
    set_data_word(HOLD_AMOUNT, amount);
    show_moved(cargo);
    call_far_function(status_append, 2, (uint16_t)(colony_record() + COLONY_NAME), DS);
    call_far_function(colony_screen_status_show, 3, 1, 0x78, 0);
    if (data_word(COLONY_SCREEN_OPEN))
        call_far_function(colony_screen_redraw, 0);
    AX = 0;
}

/* Goods moved from a hold of one ship to another (`ask`: as many as the player says). Returns 0
 * when done, 1 when not. */
LIFTED_FAR_UNCHECKED(colony_screen_transfer_goods_amount) /* int (int from, int to, int hold, int ask) */
{
    int16_t from = (int16_t)arg_far(0), to = (int16_t)arg_far(1), hold = (int16_t)arg_far(2);
    uint16_t ask = arg_far(3);
    uint16_t saved = SP;
    uint16_t room_pointer = stack_reserve(2);
    int16_t result = 1;
    int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)from, (uint16_t)hold);
    if (!call_far_function(unit_cargo_room, 3, (uint16_t)to, (uint16_t)cargo, room_pointer)) {
        call_far_function(colony_screen_status_cargo, 3, 4, 0x78, 0);
        goto done;
    }
    int16_t amount = (int16_t)data_word(room_pointer);
    if (amount > 100)
        amount = 100;
    if ((int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)from, (uint16_t)hold) <= amount)
        amount = (int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)from, (uint16_t)hold);
    if (ask) {
        cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)from, (uint16_t)hold);
        call_far_function(message_set_table_string, 2, 0, cargo_name(cargo));
        call_far_function(message_set_table_string, 2, 1, unit_type_name(from));
        call_far_function(message_set_table_string, 2, 2, unit_type_name(to));
        set_message_number(0, amount);
        int16_t typed = ask_amount(TRANSFER_AMOUNT_SECTION, amount);
        if (typed < 0)
            goto done;
        if (amount > typed)
            amount = typed;
        if (amount <= 0)
            goto done;
    }
    cargo = (int16_t)call_far_function(unit_unload_hold, 2, (uint16_t)from, (uint16_t)hold);
    if (cargo < 0) {
        call_far_function(colony_screen_status_cargo, 3, 0xb, 0x78, 0);
        goto done;
    }
    uint16_t moved = data_word(HOLD_AMOUNT);
    if (amount < (int16_t)moved) {
        call_far_function(unit_load_cargo, 3, (uint16_t)from, (uint16_t)cargo, (uint16_t)(moved - amount));
        set_data_word(HOLD_AMOUNT, (uint16_t)amount);
        moved = (uint16_t)amount;
    }
    call_far_function(unit_load_cargo, 3, (uint16_t)to, (uint16_t)cargo, moved);
    uint16_t orders = (uint16_t)(UNITS + to * UNIT_SIZE + UNIT_ORDERS);
    if (data_byte(orders) != ORDERS_TRADE_ROUTE)
        set_data_byte(orders, ORDERS_NONE);
    show_moved(cargo);
    call_far_function(status_append_table_string, 1, unit_type_name(to));
    call_far_function(colony_screen_status_show, 3, 1, 0x78, 0);
    call_far_function(colony_screen_redraw, 0);
    result = 0;
done:
    SP = saved;
    AX = (uint16_t)result;
}
