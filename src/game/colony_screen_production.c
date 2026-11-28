/* The colony screen (overlay 02): what the colony builds, chosen from a menu (pages of 16 when
 * there are many), and bought. These wait for the player: not checked against the originals. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"

static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }

/* A line of the production menu: "NAME |   (hammers left Hammers) (tools Tools)", or "already
 * built" for a building the colony has; item -1 is "Nothing". The line's number is item + 2. */
LIFTED_FAR(production_menu_add_line) /* void (Message far *menu, int item) */
{
    int16_t item = (int16_t)arg_far(2);
    uint16_t menu_offset = arg_far(0), menu_segment = arg_far(1);
    uint16_t line = (uint16_t)(item + 2);
    uint16_t saved = SP;
    uint16_t tools_pointer = stack_reserve(2);
    uint16_t text = stack_reserve(0x54);
    if (item == -1) {
        call_far_function(string_table_entry_far, 1, data_word(LABEL_PRODUCE_NOTHING));
        call_far_function(message_add_element, 5, menu_offset, menu_segment, AX, DX, line);
    } else {
        int16_t kind = (int16_t)call_far_function(production_decode, 2, (uint16_t)item, 0);
        int16_t cost = (int16_t)call_far_function(production_cost, 2, (uint16_t)item, tools_pointer);
        call_far_function(production_name, 1, (uint16_t)item);
        call_far_function(crt_far_strcpy, 4, text, SS, AX, DX);
        call_far_function(crt_strupr, 1, text);
        call_far_function(text_append_space, 1, text);
        call_far_function(crt_strcat, 2, text, PRODUCTION_MENU_SEPARATOR);
        call_far_function(text_append_open_parenthesis, 1, text);
        int16_t left = (int16_t)(cost - data_word((uint16_t)(colony_record() + COLONY_HAMMERS)));
        if (left < 0)
            left = 0;
        if (kind == PRODUCING_BUILDING && call_far_function(current_colony_has_building, 1, (uint16_t)item)) {
            call_far_function(text_append_table_string, 2, text, data_word(LABEL_ALREADY_BUILT));
            set_data_word(tools_pointer, 0);
        } else {
            call_far_function(text_append_number, 3, text, SS, (uint16_t)left);
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(CARGO_NAMES + 2 * PRODUCTION_HAMMERS)));
        }
        call_far_function(text_append_close_parenthesis, 1, text);
        uint16_t tools = data_word(tools_pointer);
        if (tools) {
            call_far_function(text_append_open_parenthesis, 1, text);
            call_far_function(text_append_number, 3, text, SS, tools);
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_table_string, 2, text, cargo_name(TOOLS));
            call_far_function(text_append_close_parenthesis, 1, text);
        }
        call_far_function(message_add_element, 5, menu_offset, menu_segment, text, SS, line);
    }
    SP = saved;
    return_nothing();
}

static void select_line(FarPointer menu, uint16_t line)
{
    call_far_function(message_select_element, 3, menu.offset, menu.segment, line);
    call_far_function(message_element_set_highlighted, 4, menu.offset, menu.segment, line, 1);
}

/* The production menu: what the colony can build (the one being built selected), in pages of 16
 * with "previous" (0x62) and "more" (0x63) lines when there are more than 22; F1 shows the line's
 * item in the Colonizopedia. */
LIFTED_FAR_UNCHECKED(selected_colony_choose_production) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t index_pointer = stack_reserve(2);
    int16_t pages = 1, again = 1, page = 0;
    FarPointer menu = far_pointer(0, 0);
    int16_t count = (int16_t)call_far_function(selected_colony_count_buildable, 0);
    int16_t per_page = count;
    FarPointer font = data_far_pointer(TINY_FONT);
    if (count > 0xe && count > 0x16) {
        pages = 2;
        per_page = 0x10;
    }
    for (;;) {
        int selected = 0;
        call_far_function(message_create, 3, 0x800, font.offset, font.segment);
        menu = far_pointer(DX, AX);
        if (!(menu.segment | menu.offset))
            break;
        set_far_byte(menu, 0xa, (uint8_t)(far_byte(menu, 0xa) | 1));
        call_far_function(string_table_entry_far, 1, data_word(LABEL_PRODUCTION_TITLE));
        call_far_function(message_add_line, 4, menu.offset, menu.segment, AX, DX);
        if (page > 0) {
            call_far_function(string_table_entry_far, 1, data_word(LABEL_MORE));
            call_far_function(message_add_element, 5, menu.offset, menu.segment, AX, DX, 0x62);
        }
        int16_t first = (int16_t)(per_page * page);
        for (int16_t i = 0; i < per_page; i++) {
            int16_t item = (int16_t)call_far_function(selected_colony_nth_buildable, 1, (uint16_t)(i + first));
            set_data_word(index_pointer, (uint16_t)item);
            if (item < -1)
                continue;
            call_far_function(production_menu_add_line, 3, menu.offset, menu.segment, (uint16_t)item);
            if ((int8_t)colony_byte(COLONY_PRODUCING) == item) {
                select_line(menu, (uint16_t)(item + 2));
                selected = 1;
            }
        }
        if (pages - 1 > page) {
            call_far_function(string_table_entry_far, 1, data_word(LABEL_MORE));
            call_far_function(message_add_element, 5, menu.offset, menu.segment, AX, DX, 0x63);
            if (!selected) {
                select_line(menu, 0x65);
                selected = 1;
            }
        }
        if (!selected && page != 0)
            select_line(menu, 0x64);
        set_data_word(MESSAGE_HELP_AVAILABLE, 1);
        int16_t choice = (int16_t)call_far_function(message_run, 2, menu.offset, menu.segment);
        if (menu.segment | menu.offset)
            call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
        menu = far_pointer(0, 0);
        if (choice == 0x62) {
            page--;
        } else if (choice == 0x63) {
            page++;
        } else {
            again = 0;
            if (choice > 0) {
                if (data_word(MESSAGE_HELP_REQUESTED)) {
                    int16_t kind = (int16_t)call_far_function(production_decode, 2, (uint16_t)(choice - 2), index_pointer);
                    if (kind == PRODUCING_BUILDING)
                        call_far_function(pedia_show_building, 1, data_word(index_pointer));
                    else if (kind == PRODUCING_UNIT)
                        call_far_function(pedia_show_unit, 1, data_word(index_pointer));
                    call_far_function(colony_screen_reload, 0);
                    continue;   /* (the menu again, whatever `again` says) */
                }
                uint16_t record = colony_record();
                set_data_byte((uint16_t)(record + COLONY_PRODUCING), (uint8_t)(choice - 2));
                set_data_byte((uint16_t)(record + COLONY_FLAGS),
                              data_byte((uint16_t)(record + COLONY_FLAGS)) & (uint8_t)~COLONY_FLAG_CHOOSE_PRODUCTION);
            }
        }
        if (!again)
            break;
    }
    if (menu.segment | menu.offset)
        call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
    call_far_function(colony_screen_redraw, 0);
    SP = saved;
    return_nothing();
}

/* Buying what is being built: 13 gold a hammer missing, the tools missing at their price in
 * Europe plus 4, twice that before any hammer is made (BUYME1, or BUYME0 without the gold). */
LIFTED_FAR_UNCHECKED(selected_colony_buy_production) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t index_pointer = stack_reserve(2), tools_pointer = stack_reserve(2);
    int16_t producing = (int8_t)colony_byte(COLONY_PRODUCING);
    int16_t kind = (int16_t)call_far_function(production_decode, 2, (uint16_t)producing, index_pointer);
    producing = (int8_t)colony_byte(COLONY_PRODUCING);
    int16_t cost = (int16_t)call_far_function(production_cost, 2, (uint16_t)producing, tools_pointer);
    uint16_t record = colony_record();
    int16_t tools_missing = (int16_t)(data_word(tools_pointer) - data_word((uint16_t)(record + COLONY_GOODS + 2 * TOOLS)));
    if (tools_missing < 0)
        tools_missing = 0;
    if (kind != PRODUCING_NOTHING) {
        int16_t hammers_missing = (int16_t)(cost - data_word((uint16_t)(record + COLONY_HAMMERS)));
        if (hammers_missing < 0)
            hammers_missing = 0;
        if (hammers_missing > 0 || tools_missing != 0) {
            int16_t price = (int16_t)(hammers_missing * 13);
            if (tools_missing) {
                uint8_t nation = data_byte((uint16_t)(record + COLONY_NATION));
                int8_t tools_price = (int8_t)data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE +
                                                                  EUROPEAN_NATION_PRICES + TOOLS));
                price = (int16_t)((tools_price + 4) * tools_missing + price);
            }
            record = colony_record();
            if (data_word((uint16_t)(record + COLONY_HAMMERS)) == 0)
                price = (int16_t)(price << 1);
            call_far_function(production_name, 1, (uint16_t)(int8_t)data_byte((uint16_t)(record + COLONY_PRODUCING)));
            call_far_function(crt_far_strcpy, 4, MESSAGE_STRINGS, DS, AX, DX);
            int32_t long_price = price;
            set_data_word(MESSAGE_NUMBERS, (uint16_t)long_price);
            set_data_word(MESSAGE_NUMBERS + 2, (uint16_t)((uint32_t)long_price >> 16));
            uint8_t nation = colony_byte(COLONY_NATION);
            call_far_function(nation_gold, 1, nation);
            set_data_word(MESSAGE_NUMBERS + 4, AX);
            set_data_word(MESSAGE_NUMBERS + 6, DX);
            call_far_function(nation_gold, 1, colony_byte(COLONY_NATION));
            int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
            int16_t answer;
            if (gold >= long_price) {
                answer = (int16_t)call_far_function(message_show_with_advisor, 2, BUY_SECTION, 5);
            } else {
                call_far_function(message_show_with_advisor, 2, BUY_UNAFFORDABLE_SECTION, 5);
                answer = 0;
            }
            if (answer == 2) {
                record = colony_record();
                int16_t added = (int16_t)(cost - data_word((uint16_t)(record + COLONY_HAMMERS)));
                if (added > 0)
                    set_data_word((uint16_t)(record + COLONY_HAMMERS_BOUGHT),
                                  (uint16_t)(data_word((uint16_t)(record + COLONY_HAMMERS_BOUGHT)) + added));
                record = colony_record();
                set_data_word((uint16_t)(record + COLONY_HAMMERS), (uint16_t)cost);
                call_far_function(nation_spend_gold, 3, data_byte((uint16_t)(record + COLONY_NATION)),
                                  (uint16_t)long_price, (uint16_t)((uint32_t)long_price >> 16));
                if (data_word(tools_pointer)) {
                    uint16_t tools = (uint16_t)(colony_record() + COLONY_GOODS + 2 * TOOLS);
                    set_data_word(tools, (uint16_t)(data_word(tools) + tools_missing));
                }
                call_far_function(colony_screen_redraw, 0);
            }
        }
    }
    SP = saved;
    return_nothing();
}
