/* The colony screen (overlay 02): the information panel (production, the units present, what is
 * being built) with its tabs and buttons, and the goods row. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"
#include "helpers.h"

/* The tabs: an icon each (from first_icon), the selected one pressed in. */
LIFTED_FAR(colony_screen_draw_tab_icons) /* void (int selected, int count, int first_icon) */
{
    int16_t selected = (int16_t)arg_far(0), count = (int16_t)arg_far(1), first_icon = (int16_t)arg_far(2);
    uint16_t saved = SP;
    uint16_t metrics = stack_reserve(6);
    call_far_function(colony_screen_tab_metrics, 5, (uint16_t)count, (uint16_t)first_icon, metrics,
                      (uint16_t)(metrics + 2), (uint16_t)(metrics + 4));
    int16_t width = (int16_t)data_word(metrics), height = (int16_t)data_word((uint16_t)(metrics + 2));
    for (int16_t tab = 0; tab < count; tab++) {
        int16_t x = 0x12f, y = (int16_t)(tab * (height + 2) + 0x84);
        if (tab != selected) {
            outline_rectangle((int16_t)(x + 1), (int16_t)(y + 1), (int16_t)(width + x), (int16_t)(y + height), 0x3f);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(first_icon + tab), x, y);
        } else {
            outline_rectangle(x, y, (int16_t)(width + 0x12e), (int16_t)(y + height - 1), 0x3f);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(first_icon + tab), 0x130, (int16_t)(y + 1));
        }
    }
    SP = saved;
    return_nothing();
}

static void draw_line(RecompFn line, int16_t from, int16_t to, int16_t at, uint8_t colour)
{
    AX = (uint16_t)from;
    DX = (uint16_t)to;
    BX = (uint16_t)at;
    call_far_function_popping(line, 5, colour, SURFACE_ARGS(SCREEN_SURFACE));
}

/* A button with its label (a string table index), raised, or pressed (style bit 0). */
LIFTED_FAR(colony_screen_draw_button) /* void (int label, int x, int y, int style) */
{
    int16_t x = (int16_t)arg_far(1), y = (int16_t)arg_far(2);
    int pressed = arg_far(3) & 1;
    uint16_t label = arg_far(0);
    uint8_t text_colour = pressed ? 0 : 0xf, dark = pressed ? 0x30 : 0x39, light = pressed ? 0x39 : 0x30;
    int16_t fill = pressed ? 0xf : -1;
    uint16_t saved = SP;
    uint16_t size = stack_reserve(4);
    call_far_function(colony_screen_button_size, 3, label, size, (uint16_t)(size + 2));
    int16_t width = (int16_t)data_word(size), height = (int16_t)data_word((uint16_t)(size + 2));
    draw_line(surface_draw_horizontal_line, x, (int16_t)(x + width - 1), (int16_t)(y + height - 1), light);
    draw_line(surface_draw_vertical_line, (int16_t)(x + width - 1), y, (int16_t)(y + height - 1), light);
    draw_line(surface_draw_horizontal_line, x, (int16_t)(x + width - 1), y, dark);
    draw_line(surface_draw_vertical_line, x, y, (int16_t)(y + height - 1), dark);
    if (fill >= 0) {
        AX = (uint16_t)(x + 1);
        DX = (uint16_t)(y + 1);
        BX = (uint16_t)(width - 2);
        call_far_function_popping(fill_rectangle, 6, (uint8_t)fill, (uint16_t)(height - 2), SURFACE_ARGS(SCREEN_SURFACE));
    }
    call_far_function(string_table_entry_far, 1, label);
    call_far_function(tiny_text_draw_colored, 5, AX, DX, (uint16_t)(x + 3), (uint16_t)(y + 2), text_colour);
    SP = saved;
    return_nothing();
}

/* BUY (when something is being built) and CHANGE, the one under a held button pressed. */
LIFTED_FAR(colony_screen_draw_production_buttons) /* void (void) */
{
    int16_t pressed = -1;
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_INFORMATION)
        pressed = (int16_t)data_word(COLONY_SCREEN_PRESSED_BUTTON);
    restore_background(0xd8, 0x8a, 0x1e, 9);
    restore_background(0x10e, 0x8a, 0x1e, 9);
    if ((int8_t)selected_colony_byte(COLONY_PRODUCING) >= 0)
        call_far_function(colony_screen_draw_button, 4, data_word(LABEL_BUY), 0xd8, 0x8a, pressed == 0);
    call_far_function(colony_screen_draw_button, 4, data_word(LABEL_CHANGE), 0x10e, 0x8a, pressed == 1);
    return_nothing();
}

/* The name of what is being built, centred at the top of the panel. */
static void draw_production_name(uint16_t text, uint16_t tools_pointer, int16_t *cost)
{
    set_far_byte(far_pointer(SS, text), 0, 0);
    *cost = (int16_t)call_far_function(production_cost, 2, (uint16_t)(int8_t)selected_colony_byte(COLONY_PRODUCING),
                                       tools_pointer);
    call_far_function(production_name, 1, (uint16_t)(int8_t)selected_colony_byte(COLONY_PRODUCING));
    if (AX | DX)
        call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
    call_far_function(tiny_text_draw_centered, 6, text, SS, 0xd3, 0x5b, 0x84, 0x39);
}

/* What is being built: its name, the buttons, the hammers (rows of icons out of the cost) and
 * the tools it needs (in grey when there are enough). */
LIFTED_FAR(colony_screen_draw_production) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t tools_pointer = stack_reserve(2);
    uint16_t text = stack_reserve(0x56);
    int16_t cost;
    draw_production_name(text, tools_pointer, &cost);
    call_far_function(colony_screen_draw_production_buttons, 0);
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    int16_t hammer_width = (int16_t)RW(sheet.segment, (uint16_t)(sheet.offset + 0x2d2));    /* sprite 0x37 */
    int16_t per_row = (int16_t)(0x5a / (hammer_width + 1));
    int16_t row_height = (int16_t)((int16_t)RW(sheet.segment, (uint16_t)(sheet.offset + 0x2d4)) >> 1);
    int16_t rows = (int16_t)((cost - 1) / per_row + 1);
    if (rows > 4) {
        rows = 4;
        per_row = (int16_t)((cost - 1) / 4 + 1);
    }
    int16_t hammers = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_HAMMERS));
    int16_t y = 0x92;
    for (int16_t row = 0; row < rows; row++) {
        int16_t shown = hammers > per_row ? per_row : hammers;
        AX = 0x37;
        DX = (uint16_t)per_row;
        BX = (uint16_t)shown;
        call_far_function_popping(icon_row_draw, 6, 1, 0, 0, 0x59, (uint16_t)y, 0xd4);
        hammers = (int16_t)(hammers - shown);
        y = (int16_t)(y + row_height);
    }
    int16_t tools = (int16_t)data_word(tools_pointer);
    if (tools) {
        set_far_byte(far_pointer(SS, text), 0, 0);
        call_far_function(text_append_open_parenthesis, 1, text);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_NEEDS));
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_number, 3, text, SS, (uint16_t)tools);
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(CARGO_NAMES + 2 * TOOLS)));
        call_far_function(text_append_close_parenthesis, 1, text);
        int16_t stock = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + 2 * TOOLS));
        call_far_function(tiny_text_draw_centered, 6, text, SS, 0xd3, 0x5b, 0xaa, stock >= tools ? 7 : 0xf);
    }
    SP = saved;
    return_nothing();
}

static void icon_rows_add_entry(uint16_t icon, uint16_t amount, uint16_t crossed)
{
    AX = icon;
    DX = amount;
    BX = crossed;
    call_far_function(icon_rows_add, 0);
}

static void icon_rows_draw_at(int16_t y, uint16_t rows)
{
    AX = 0xd5;
    DX = (uint16_t)y;
    BX = 0x59;
    call_far_function_popping(icon_rows_draw, 1, rows);
}

/* The production: the raw goods (those used up beyond what is made crossed), the made goods
 * (what their materials lacked crossed), lumber and hammers. */
LIFTED_FAR(colony_screen_draw_production_summary) /* void (void) */
{
    set_data_word(ICON_ROW_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS));
    int16_t y = 0x86;
    call_far_function(icon_rows_clear, 0);
    for (int16_t cargo = 0; cargo <= 7; cargo++) {
        uint16_t made = data_word((uint16_t)(PRODUCTION + 2 * cargo));
        if (made && cargo != LUMBER && cargo != FOOD) {
            uint16_t used_up = data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + 2 * cargo));
            icon_rows_add_entry((uint16_t)(cargo + 0x17), (uint16_t)(made + used_up), used_up);
        }
    }
    icon_rows_draw_at(y, 2);
    y = (int16_t)(y + 0xe);
    call_far_function(icon_rows_clear, 0);
    for (int16_t cargo = 8; cargo <= 15; cargo++) {
        int16_t lacking = 0;
        int8_t from = (int8_t)data_byte((uint16_t)(CARGO_MADE_FROM + cargo));
        if (from >= 0)
            lacking = (int16_t)data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * from));
        int16_t made = (int16_t)data_word((uint16_t)(PRODUCTION + 2 * cargo));
        if (made || lacking)
            icon_rows_add_entry((uint16_t)(cargo + 0x17), (uint16_t)(made < lacking ? lacking : made), (uint16_t)lacking);
    }
    icon_rows_draw_at(y, 2);
    y = (int16_t)(y + 0xe);
    call_far_function(icon_rows_clear, 0);
    uint16_t lumber = data_word((uint16_t)(PRODUCTION + 2 * LUMBER));
    uint16_t lumber_used = data_word((uint16_t)(DEMAND + 2 * LUMBER));
    if (lumber_used < lumber) {
        if (lumber_used)
            icon_rows_add_entry(0x1c, lumber_used, 0);
        icon_rows_add_entry(0x1c, (uint16_t)(lumber - lumber_used), 0);
    } else {
        if (lumber)
            icon_rows_add_entry(0x1c, lumber, 0);
        if (data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + 2 * LUMBER)))
            icon_rows_add_entry(0x801c, data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + 2 * LUMBER)), 0);
    }
    uint16_t lost = data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * LUMBER));    /* hammers without lumber */
    uint16_t hammers = data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_HAMMERS));
    if (hammers != lost)
        icon_rows_add_entry(0x37, (uint16_t)(hammers - lost), 0);
    if (lost)
        icon_rows_add_entry(0x8037, lost, 0);
    icon_rows_draw_at(y, 4);
    set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
    return_nothing();
}

/* The units on the colony's tile other than ships: the first row full size, two more rows small;
 * the one selected framed. A foreign colony shows what it builds instead of the title. */
LIFTED_FAR(colony_screen_draw_units_present) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t tools_pointer = stack_reserve(2);
    uint16_t text = stack_reserve(0x5a);
    if (data_word(COLONY_SCREEN_VIEW_ONLY)) {
        int16_t cost;
        draw_production_name(text, tools_pointer, &cost);
    } else {
        call_far_function(string_table_entry_far, 1, data_word(LABEL_UNITS_PRESENT));
        call_far_function(tiny_text_draw_centered, 6, AX, DX, 0xd3, 0x5b, 0x84, 0x39);
    }
    int16_t y = 0x9e, x = 0xd5, step = 0x12, per_row = 5, width = 0x10, height = 0x10, column = 0, row = 0,
            index = 0, raise = 0;
    AX = selected_colony_byte(COLONY_X);
    DX = selected_colony_byte(COLONY_Y);
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) == 0) {
            if (row == 0) {
                AX = (uint16_t)unit;
                DX = 0;
                BX = (uint16_t)x;
                call_far_function_popping(unit_draw, 3, 100, 16, (uint16_t)y);
            } else {
                FarPointer sheet = data_far_pointer(ICON_SPRITES);
                AX = (uint16_t)unit;
                AX = call_far_function(unit_icon, 0);
                DX = (uint16_t)((width >> 1) + x);
                BX = SCREEN_SURFACE;
                call_far_function_popping(sprite_draw_scaled, 4, 0x23, (uint16_t)(height + y - 1), sheet.offset,
                                          sheet.segment);
            }
            if (index == (int16_t)data_word(COLONY_SCREEN_SELECTED_UNIT)) {
                uint8_t colour = 0xa;
                if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_INFORMATION)
                    colour = 0xf;
                if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION && data_word(COLONY_SCREEN_BLINK))
                    colour = 0xf;
                if (!data_word(COLONY_SCREEN_VIEW_ONLY))
                    outline_rectangle((int16_t)(x - 1), (int16_t)(y - raise - 1), (int16_t)(width + x),
                                      (int16_t)(height + y), colour);
            }
            x = (int16_t)(x + step);
            if (++column >= per_row) {
                column = 0;
                if (++row >= 3)
                    break;
                y = row == 1 ? 0x98 : 0x90;
                x = 0xd5;
                per_row = 0x11;
                width = 3;
                step = height = 5;
                raise = 1;
            }
            index++;
        }
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    SP = saved;
    return_nothing();
}

/* The goods row: each cargo's icon and amount (the hundreds and the rest in two colours: red
 * beyond the storage, green when the custom house sells it), the selected one framed. */
LIFTED_FAR(colony_screen_draw_goods) /* void (int show) */
{
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x16), number = stack_reserve(0x14);
    FarPointer far_text = far_pointer(SS, text);
    restore_background(0, 0xb3, 0x140, 0x15);
    int16_t x = 1;
    for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(cargo + 0x17),
                       (int16_t)(x - (icon_width((int16_t)(cargo + 0x17)) >> 1) + 9), 0xb5);
        set_far_byte(far_text, 0, 0);
        call_far_function(crt_itoa, 3, data_word((uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo)), number, 10);
        call_far_function(crt_strcat, 2, text, number);
        int16_t y = 0xc2;
        FarPointer font = data_far_pointer(TINY_FONT);
        AX = 0;
        int16_t width = (int16_t)(call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment) + 1);
        int16_t text_x = (int16_t)(x - (width >> 1) + 9);
        int16_t amount = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo));
        int16_t hundreds = (int16_t)(amount / 100), rest = (int16_t)(amount % 100);
        uint16_t colour = 0x94, rest_colour = 0x3d;
        if (has_building(CUSTOM_HOUSE) && call_far_function(selected_colony_exports, 1, (uint16_t)cargo))
            rest_colour = 0xa;
        if (cargo != 0) {
            int16_t capacity = (int16_t)call_far_function(selected_colony_storage_capacity, 0);
            if ((int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo)) > capacity) {
                colour = 0xc;
                rest_colour = 4;
            }
        }
        if (hundreds > 0) {
            call_far_function(crt_itoa, 3, (uint16_t)hundreds, text, 10);
            text_x = (int16_t)call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)(text_x + 1), (uint16_t)y,
                                                colour);
            set_far_byte(far_text, 0, 0);
            AX = (uint16_t)rest;
            DX = 2;
            call_far_function_popping(text_append_zero_padded_number, 2, text, SS);
            text_x = (int16_t)call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)text_x, (uint16_t)y,
                                                rest_colour);
        } else {
            call_far_function(crt_itoa, 3, (uint16_t)rest, text, 10);
            text_x = (int16_t)call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)(text_x + 1), (uint16_t)y,
                                                rest_colour);
        }
        x = (int16_t)(x + 0x13);
    }
    for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        if (data_byte(COLONY_SCREEN_SELECTED_GOODS) != cargo)
            continue;
        call_far_function(colony_screen_outline_goods_cell, 2, (uint16_t)cargo, 0xa);
        if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_GOODS)
            call_far_function(colony_screen_outline_goods_cell, 2, (uint16_t)cargo, 0xe);
        if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_GOODS && data_word(COLONY_SCREEN_BLINK) &&
            !data_byte(COLONY_SCREEN_REDRAW_GOODS))
            call_far_function(colony_screen_outline_goods_cell, 2, (uint16_t)cargo, 0xe);
    }
    call_far_function(string_table_entry_far, 1, data_word(LABEL_COLONY_EXIT));
    call_far_function(tiny_text_draw_colored, 5, AX, DX, 0x132, 0xb3, 0xf);
    SP = saved;
    if (arg_far(0))
        show_rectangle(0, 0xb3, 0x140, 0x15);
    return_nothing();
}

/* The port: the ships at the colony (the first row full size, a second row small), the selected
 * one's holds below with their cargo (a full hold's icon, or a partly filled one's), or empty
 * holds and a title when no ship is there. */
LIFTED_FAR(colony_screen_draw_port) /* void (int show) */
{
    uint16_t saved = SP;
    uint16_t slot = stack_reserve(8);   /* x, y, width, height */
    uint16_t text = stack_reserve(0x50);
    restore_background(0x79, 0x82, 0x54, 0x30);
    if (data_word(SELECTED_COLONY_CARRIER_COUNT) == 0) {
        call_far_function(string_table_entry_far, 1, data_word(LABEL_PORT_EMPTY));
        call_far_function(tiny_text_draw_centered, 6, AX, DX, 0x79, 0x54, 0x84, 0x39);
        for (int16_t hold = 0; hold < 6; hold++) {
            call_far_function(colony_screen_carrier_slot_position, 5, (uint16_t)hold, slot, (uint16_t)(slot + 2),
                              (uint16_t)(slot + 4), (uint16_t)(slot + 6));
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7b, (int16_t)data_word(slot),
                           (int16_t)data_word((uint16_t)(slot + 2)));
        }
    } else {
        set_far_byte(far_pointer(SS, text), 0, 0);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_PORT_SHIP));
        call_far_function(text_append_colon, 1, text);
        int16_t ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
        uint8_t type = data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE));
        call_far_function(string_table_entry_far, 1, data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
        call_far_function(tiny_text_draw_centered, 6, text, SS, 0x79, 0x54, 0x84, 0x39);
        int16_t y = 0x93, x = 0x82, per_row = 4, width = 0x10, height = 0x10, column = 0, row = 0;
        for (int16_t index = 0; index < (int16_t)data_word(SELECTED_COLONY_CARRIER_COUNT); index++) {
            ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, (uint16_t)index);
            int16_t ship_y = y;
            type = data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE));
            if (type >= CARAVEL && type <= MAN_O_WAR && row == 0)
                ship_y = (int16_t)(index == 0 ? y - 1 : y - 2);
            if (row != 0) {
                FarPointer sheet = data_far_pointer(ICON_SPRITES);
                AX = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ICON));
                DX = (uint16_t)((width >> 1) + x);
                BX = SCREEN_SURFACE;
                call_far_function_popping(sprite_draw_scaled, 4, 0x19, (uint16_t)(ship_y + height - 1), sheet.offset,
                                          sheet.segment);
            } else {
                AX = (uint16_t)ship;
                DX = 0;
                BX = (uint16_t)x;
                call_far_function_popping(unit_draw, 3, 100, 16, (uint16_t)ship_y);
            }
            int16_t selected = (int16_t)data_word(COLONY_SCREEN_SELECTED_SHIP), cursor = (int16_t)data_word(COLONY_SCREEN_SHIP_CURSOR);
            if (index == selected || index == cursor) {
                uint8_t colour = 0;
                if (index == selected)
                    colour = 0xa;
                if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_PORT &&
                    !data_byte(COLONY_SCREEN_PORT_CARGO_PRESSED))
                    colour = 0xf;
                if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_PORT && data_word(COLONY_SCREEN_BLINK) && index == cursor)
                    colour = 0xf;
                if (colour && !data_word(COLONY_SCREEN_VIEW_ONLY))
                    outline_rectangle((int16_t)(x - 1), (int16_t)(ship_y - 1), (int16_t)(x + width),
                                      (int16_t)(ship_y + height), colour);
            }
            x = (int16_t)(x + (row == 0 ? 0x12 : 5));
            if (++column >= per_row) {
                column = 0;
                if (++row > 1)
                    break;
                x = 0x7c;
                y = 0x8b;
                per_row = 0x10;
                width = 3;
                height = 4;
            }
        }
        ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
        for (int16_t hold = 0; hold < 6; hold++) {
            call_far_function(colony_screen_carrier_slot_position, 5, (uint16_t)hold, slot, (uint16_t)(slot + 2),
                              (uint16_t)(slot + 4), (uint16_t)(slot + 6));
            int16_t slot_x = (int16_t)data_word(slot), slot_y = (int16_t)data_word((uint16_t)(slot + 2));
            type = data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE));
            if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) <= hold) {
                draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7b, slot_x, slot_y);
                continue;
            }
            int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)ship, (uint16_t)hold);
            int16_t amount = (int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)ship, (uint16_t)hold);
            if (cargo < 0)
                continue;
            int16_t icon = (int16_t)((amount < 100 ? 0x27 : 0x17) + cargo);
            int16_t slot_width = (int16_t)data_word((uint16_t)(slot + 4));
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, icon,
                           (int16_t)(((slot_width - 1) >> 1) - (icon_width(icon) >> 1) + slot_x + 1), slot_y);
        }
    }
    SP = saved;
    if (arg_far(0))
        show_rectangle(0x79, 0x82, 0x54, 0x30);
    return_nothing();
}

/* The colonists in the colony and those on its tile that could join, spaced to fit (the spacing,
 * POPULATION_ICON_SPACING, shrinks below 0 when they are many), the selected one framed; the food
 * (the fishermen's, the rest, what is lacking), crosses and bells; the sons of liberty and the
 * tories (red when the tories are too many for the difficulty level). */
LIFTED_FAR(colony_screen_draw_population) /* void (int show) */
{
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52);
    restore_background(0, 0x82, 0x78, 0x30);
    int16_t total = (int16_t)((int8_t)selected_colony_byte(COLONY_POPULATION) + data_word(SELECTED_COLONY_TILE_COLONISTS));
    int16_t x = 1, y = 0x8f, widths = 0;
    for (int16_t i = 0; i < total; i++) {
        call_far_function(selected_colony_colonist_job, 1, (uint16_t)i);
        int16_t icon = (int16_t)call_far_function(selected_colony_colonist_icon, 1, (uint16_t)i);
        widths = (int16_t)(widths + icon_width(icon));
    }
    set_data_byte(POPULATION_ICON_SPACING, 2);
    int16_t gap = data_word(SELECTED_COLONY_TILE_COLONISTS) ? 4 : 0;
    while ((int16_t)((int8_t)data_byte(POPULATION_ICON_SPACING) * (total - 1) + gap + widths) >= 0x60)
        set_data_byte(POPULATION_ICON_SPACING, (uint8_t)(data_byte(POPULATION_ICON_SPACING) - 1));
    x++;
    y--;
    int16_t owed = 0;   /* pixels taken by icons drawn closer than 1 apart, given back later */
    for (int16_t i = 0; i < total; i++) {
        call_far_function(selected_colony_colonist_job, 1, (uint16_t)i);
        int16_t icon = (int16_t)call_far_function(selected_colony_colonist_icon, 1, (uint16_t)i);
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, icon, x, y);
        if (!data_word(COLONY_SCREEN_VIEW_ONLY)) {
            if (data_word(COLONY_SCREEN_SELECTED_COLONIST) == (uint16_t)i) {
                uint8_t colour = data_word(COLONY_SCREEN_FOCUS) == FOCUS_POPULATION && !data_word(MOUSE_PREVIOUS_BUTTONS)
                                     ? 0xf : 0xa;
                int hidden = data_word(COLONY_SCREEN_FOCUS) == FOCUS_POPULATION && !data_word(COLONY_SCREEN_BLINK) &&
                             !data_word(MOUSE_ACTIVE);
                if (!hidden && !(data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_POPULATION))
                    outline_rectangle((int16_t)(x - 1), (int16_t)(y + 1), (int16_t)(icon_width(icon) + x),
                                      (int16_t)(icon_height(icon) + y), colour);
            }
            if (data_word(COLONY_SCREEN_PRESSED_COLONIST) == (uint16_t)i && data_word(MOUSE_PREVIOUS_BUTTONS) &&
                data_word(COLONY_SCREEN_FOCUS) == FOCUS_POPULATION && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_POPULATION)
                outline_rectangle((int16_t)(x - 1), (int16_t)(y + 1), (int16_t)(icon_width(icon) + x),
                                  (int16_t)(icon_height(icon) + y), 0xf);
        }
        int16_t advance = (int16_t)((int8_t)data_byte(POPULATION_ICON_SPACING) + icon_width(icon));
        if (advance < 1)
            owed = (int16_t)(owed + 1 - advance);
        if (advance < 1)
            advance = 1;
        while (advance > 1 && owed > 0) {
            advance--;
            owed--;
        }
        x = (int16_t)(x + advance);
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) - i - 1 == 0)
            x = (int16_t)(x + 4);   /* a gap before the units on the tile */
    }
    set_data_word(ICON_ROW_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS));
    call_far_function(icon_rows_clear, 0);
    int16_t food = (int16_t)data_word((uint16_t)(PRODUCTION + 2 * FOOD));
    int16_t eaten = (int16_t)data_word((uint16_t)(DEMAND + 2 * FOOD));
    int16_t fish = data_byte(FISHERMEN_FOOD);
    if (data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + 2 * FOOD)) == 0) {
        int16_t fish_eaten = fish > eaten ? eaten : fish;
        int16_t fish_left = (int16_t)(fish - fish_eaten);
        if (fish_left < 0)
            fish_left = 0;
        AX = 0x4017;
        DX = (uint16_t)eaten;
        BX = (uint16_t)(eaten - fish_eaten);
        call_far_function(icon_rows_add, 0);
        int16_t left = (int16_t)(food - eaten);
        AX = 0x4017;
        DX = (uint16_t)left;
        BX = (uint16_t)(left - fish_left);
        call_far_function(icon_rows_add, 0);
    } else {
        AX = 0x4017;
        DX = (uint16_t)food;
        BX = (uint16_t)(food - fish);
        call_far_function(icon_rows_add, 0);
        AX = 0x8017;
        DX = data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + 2 * FOOD));
        BX = 0;
        call_far_function(icon_rows_add, 0);
    }
    if (data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_CROSSES))) {
        AX = 0x39;
        DX = data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_CROSSES));
        BX = 0;
        call_far_function(icon_rows_add, 0);
    }
    if (data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_BELLS))) {
        AX = 0x3f;
        DX = data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_BELLS));
        BX = 0;
        call_far_function(icon_rows_add, 0);
    }
    AX = 2;
    DX = 0xa3;
    BX = 0x76;
    call_far_function_popping(icon_rows_draw, 1, 4);
    int16_t rebel_percent = (int16_t)call_far_function(selected_colony_liberty_percent, 0);
    int16_t tory_percent = (int16_t)(100 - rebel_percent);
    int16_t population = (int8_t)selected_colony_byte(COLONY_POPULATION);
    int16_t tories = (int16_t)((int16_t)(tory_percent * population + 50) / 100);
    int16_t rebels = (int16_t)(population - tories);
    y = 0x84;
    int16_t limit = (int16_t)(10 - data_byte(DIFFICULTY));
    uint8_t nation = selected_colony_byte(COLONY_NATION);
    if (nation >= EUROPEAN_NATION_COUNT || data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) != 0)
        limit = 50;
    uint16_t colour = 0xf;
    if (limit <= tories)
        colour = 4;
    if (2 * limit <= tories)
        colour = 0xc;
    if (rebel_percent) {
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7c, 2, y);
        int16_t text_x = (int16_t)(icon_width(0x7c) + 2);
        call_far_function(crt_itoa, 3, (uint16_t)rebel_percent, text, 10);
        call_far_function(text_append_percent, 1, text);
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_open_parenthesis, 1, text);
        call_far_function(text_append_number, 3, text, SS, (uint16_t)rebels);
        call_far_function(text_append_close_parenthesis, 1, text);
        call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)text_x, (uint16_t)(y + 1), colour);
    }
    if (tory_percent) {
        call_far_function(crt_itoa, 3, (uint16_t)tory_percent, text, 10);
        call_far_function(text_append_percent, 1, text);
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_open_parenthesis, 1, text);
        call_far_function(text_append_number, 3, text, SS, (uint16_t)tories);
        call_far_function(text_append_close_parenthesis, 1, text);
        int16_t icon_x = (int16_t)(0x75 - icon_width(0x7d));
        FarPointer font = data_far_pointer(TINY_FONT);
        AX = 0;
        int16_t width = (int16_t)call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment);
        call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)(icon_x - width), (uint16_t)(y + 1), colour);
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7d, icon_x, y);
    }
    set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
    SP = saved;
    if (arg_far(0))
        show_rectangle(0, 0x82, 0x78, 0x30);
    return_nothing();
}
