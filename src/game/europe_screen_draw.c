/* The Europe screen (overlay 04): drawing, the status line, what is under the mouse, dragging.
 *
 * A 320x200 picture (EUROPE.PIK in the background surface) with panels over it (x, y, width,
 * height on the screen):
 *   the market: the 16 goods along the bottom   0, 179, 320, 21 (19 pixels per goods, Exit at 305)
 *   the ships expected (inbound)   1, 118, 70, 51     bound for the New World (outbound) 72, 118, 70, 51
 *   the ships in port, with the cargo holds of the selected one   143, 118, 81, 60
 *   the units on the docks   224, 120, 96, 59        the buttons (recruit, purchase, train) 281, 89
 * The panel with the keyboard focus blinks; the title is the status line at the top. */
#include "europe_screen.h"

/* ---- the nation, its units in Europe ---- */

LIFTED_FAR(european_nation_select) /* int (int nation): its record */
{
    uint16_t nation = arg_far(0);
    set_data_word(SELECTED_EUROPEAN_NATION, nation);
    AX = (uint16_t)(nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATIONS);
    set_data_word(SELECTED_EUROPEAN_NATION_RECORD, AX);
}

/* A 5-bit linear feedback shift register's next state (the state is not stored). */
LIFTED_FAR(lfsr_step) /* int (int *state, int taps) */
{
    uint16_t state = data_word(arg_far(0));
    AX = (uint16_t)((state >> 1) ^ (state & 1 ? arg_far(1) : 0));
}

static int is_ship_type(int type) { return type >= CARAVEL && type <= MAN_O_WAR; }

/* The n-th unit (from 0) on the docks (not a ship), or -1. */
LIFTED_FAR(europe_nth_dock_unit) /* int (int n) */
{
    int16_t found = -1, count = -1;
    for (int16_t unit = europe_first_unit(); unit >= 0; unit = europe_next_unit(unit))
        if (!is_ship_type(unit_byte(unit, UNIT_TYPE)) && ++count == (int16_t)arg_far(0))
            found = unit;
    AX = (uint16_t)found;
}

/* A new unit on the docks with the specialty (a pioneer with 100 tools, a missionary, a scout, a
 * soldier, now and then a dragoon instead: 1 in difficulty + 5 for a human player, 1 in 6 for the
 * others), sentried. Returns the unit or -1. */
LIFTED_FAR(europe_create_unit) /* int (int specialty) */
{
    int16_t specialty = (int16_t)arg_far(0), type = COLONIST;
    if (specialty == HARDY_PIONEER)
        type = PIONEER;
    if (specialty == JESUIT_MISSIONARY)
        type = MISSIONARY;
    if (specialty == SEASONED_SCOUT)
        type = SCOUT;
    if (specialty == VETERAN_SOLDIER) {
        type = SOLDIER;
        int16_t level = 1;
        if (europe_nation() < EUROPEAN_NATION_COUNT &&
            data_byte((uint16_t)(PLAYERS + europe_nation() * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
            level = data_byte(DIFFICULTY);
        if (call_far_function(random_between, 2, 0, (uint16_t)(level + 4)) == 0)
            type = DRAGOON;
    }
    int16_t position = europe_position();
    int16_t unit = (int16_t)call_far_function(unit_create, 4, (uint16_t)type, (uint16_t)europe_nation(),
                                              (uint16_t)position, (uint16_t)position);
    if (unit >= 0) {
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_SENTRY);
        set_unit_byte(unit, UNIT_SPECIALTY, (uint8_t)specialty);
        if (type == PIONEER)
            set_unit_byte(unit, UNIT_TOOLS, 100);
    }
    AX = (uint16_t)unit;
}

/* EUROPE_DOCK_UNIT_COUNT: the units on the docks; the selection goes back to the first when past
 * them. AX: the count, or (none) what unit_next_on_tile returned last. */
LIFTED_FAR(europe_count_dock_units) /* void (void) */
{
    set_data_word(EUROPE_DOCK_UNIT_COUNT, 0);
    int16_t unit = europe_first_unit();
    for (; unit >= 0; unit = europe_next_unit(unit))
        if (!is_ship_type(unit_byte(unit, UNIT_TYPE)))
            set_data_word(EUROPE_DOCK_UNIT_COUNT, (uint16_t)(data_word(EUROPE_DOCK_UNIT_COUNT) + 1));
    AX = (uint16_t)unit;
    int16_t count = (int16_t)data_word(EUROPE_DOCK_UNIT_COUNT);
    if (count) {
        AX = (uint16_t)count;
        if ((int16_t)data_word(EUROPE_DOCK_SCROLL) >= count)
            set_data_word(EUROPE_DOCK_SCROLL, 0);
    }
}

/* The ships in port (and those under repair), the selection on the first, the units on the docks. */
LIFTED_FAR(europe_count_units) /* void (void) */
{
    set_data_word(EUROPE_SHIP_COUNT, call_near_function(europe_count_ships, 1, EUROPE_DAMAGED_SHIP_COUNT));
    set_data_word(EUROPE_SCREEN_SHIP_CURSOR, 0);
    set_data_word(EUROPE_SCREEN_SELECTED_SHIP, 0);
    call_far_function(europe_count_dock_units, 0);
}

/* ---- the picture ---- */

/* What is under a part of the screen: the picture. Returns surface_copy_rectangle's result. */
LIFTED_FAR(europe_screen_restore_background) /* int (int x, int y, int width, int height) */
{
    AX = arg_far(0);
    DX = arg_far(1);
    BX = arg_far(2);
    call_far_function_popping(surface_copy_rectangle, 9, arg_far(3), SURFACE_ARGS(SCREEN_SURFACE),
                              SURFACE_ARGS(BACKGROUND_SURFACE));
}

LIFTED_FAR(europe_load_picture) /* void (void): EUROPE.PIK into the background */
{
    if (call_far_function(picture_load_into_surface, 6, EUROPE_PICTURE_NAME, SURFACE_ARGS(BACKGROUND_SURFACE), 0)) {
        AX = 0xffad;
        DX = 2;
        BX = 0x2b;
        call_far_function_popping(error_report, 4, 0, 0, 0, 0);
    }
    return_nothing();
}

/* ---- the market ---- */

static int16_t tiny_text_width_of(uint16_t text)
{
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = 0;
    return (int16_t)call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment);
}

/* "Silver (Bidding 19, Asking 20)" (or "(Boycotted)") above the goods, in white on black. */
LIFTED_FAR(europe_screen_describe_goods) /* void (int cargo) */
{
    int16_t cargo = (int16_t)arg_far(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    set_data_byte(text, 0);
    call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_open_parenthesis, 1, text);
    if (call_far_function(european_market_boycotted, 1, (uint16_t)cargo)) {
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_BOYCOTTED));
    } else {
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_BIDDING));
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_number, 3, text, SS, call_far_function(european_market_sell_price, 1, (uint16_t)cargo));
        call_far_function(text_append_comma, 1, text);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_ASKING));
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_number, 3, text, SS, call_far_function(european_market_buy_price, 1, (uint16_t)cargo));
    }
    call_far_function(text_append_close_parenthesis, 1, text);
    int16_t centre = (int16_t)(cargo * 0x13 + 0xa);
    int16_t width = (int16_t)(tiny_text_width_of(text) + 1);
    int16_t left = (int16_t)call_far_function(clamp, 3, (uint16_t)(centre - (width >> 1)), 0, (uint16_t)(0x131 - width));
    AX = (uint16_t)left;
    DX = 0xc1;
    BX = (uint16_t)width;
    call_far_function_popping(fill_rectangle, 6, 0, 7, SURFACE_ARGS(SCREEN_SURFACE));
    AX = 0xffff;
    DX = BX = 0xf;
    call_far_function_popping(font_set_colors, 1, 0xf);
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = (uint16_t)(left + 1);
    DX = 0xc2;
    BX = SCREEN_SURFACE;
    call_far_function_popping(font_draw_text, 5, 0, text, SS, font.offset, font.segment);
    SP = saved;
}

/* The home port, the country, the season and year, the tax rate and the treasury at the top. */
LIFTED_NEAR(europe_screen_show_title) /* void (int kind) */
{
    uint16_t kind = arg_near(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    uint16_t number = stack_reserve(0x14);
    int16_t nation = europe_nation();
    call_far_function(string_table_entry_far, 1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
    call_far_function(crt_far_strcpy, 4, text, SS, AX, DX);
    call_far_function(text_append_comma, 1, text);
    call_far_function(string_table_entry_far, 1, data_word((uint16_t)(COUNTRY_NAMES + 2 * nation)));
    call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
    call_far_function(text_append_full_stop, 1, text);
    call_far_function(string_table_entry_far, 1, data_word((uint16_t)(SEASON_NAMES + 2 * data_word(SEASON))));
    call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
    call_far_function(text_append_comma, 1, text);
    call_far_function(crt_itoa, 3, data_word(YEAR), number, 10);
    call_far_function(crt_strcat, 2, text, number);
    call_far_function(text_append_full_stop, 1, text);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_TITLE_TAX));
    call_far_function(text_append_number, 3, text, SS,
                      (uint16_t)(int16_t)(int8_t)europe_nation_byte(EUROPEAN_NATION_TAX_RATE));
    call_far_function(text_append_percent, 1, text);
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_TREASURY));
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_nation_gold, 2, (uint16_t)nation, text);
    call_far_function(status_draw, 3, kind, text, SS);
    SP = saved;
}

/* The 16 goods with their prices ("selling/buying"), boycotted ones crossed out, the selected
 * one outlined (green; yellow while pressed or blinking with the focus), and "Exit". */
LIFTED_NEAR(europe_screen_draw_market) /* void (int show) */
{
    uint16_t show = arg_near(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x14);
    uint16_t number = stack_reserve(0x14);
    europe_restore_background(0, 0xb3, 0x140, 0x15);
    int16_t x = 1, y = 0xb5;
    for (int16_t cargo = 0; cargo < 16; cargo++, x += 0x13) {
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(cargo + 0x17),
                       (int16_t)(x - (icon_width((int16_t)(cargo + 0x17)) >> 1) + 9), y);
        set_data_byte(text, 0);
        call_far_function(crt_itoa, 3, call_far_function(european_market_sell_price, 1, (uint16_t)cargo), number, 10);
        call_far_function(crt_strcat, 2, text, number);
        call_far_function(crt_strcat, 2, text, EUROPE_PRICE_SEPARATOR);
        call_far_function(crt_itoa, 3, call_far_function(european_market_buy_price, 1, (uint16_t)cargo), number, 10);
        call_far_function(crt_strcat, 2, text, number);
        int16_t width = (int16_t)(tiny_text_width_of(text) + 1);
        call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)(x - (width >> 1) + 9), 0xc2, 0x2f);
        if (call_far_function(european_market_boycotted, 1, (uint16_t)cargo))
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x38, (int16_t)(x + 5), (int16_t)(y + 3));
        if (data_byte(EUROPE_SCREEN_SELECTED_GOODS) == cargo) {
            uint8_t colour = 0xa;
            if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_MARKET)
                colour = 0xe;
            if (data_word(EUROPE_SCREEN_FOCUS) == EUROPE_FOCUS_MARKET && data_word(EUROPE_SCREEN_BLINK) &&
                !data_byte(EUROPE_MARKET_HOVERED))
                colour = 0xe;
            outline_rectangle((int16_t)(x - 1), (int16_t)(y - 2), (int16_t)(x + 0x12), (int16_t)(y + 0x12), colour);
        }
    }
    call_far_function(string_table_entry_far, 1, data_word(LABEL_COLONY_EXIT));
    call_far_function(tiny_text_draw_colored, 5, AX, DX, 0x132, 0xb3, 0xf);
    if (show)
        show_rectangle(0, 0xb3, 0x140, 0x15);
    SP = saved;
    return_nothing();
}

/* ---- the ships ---- */

/* Where the n-th ship of a row goes: the first 4 full size (16 pixels and the gap, at y 146), the
 * next 8 at half size (y 137), then `count` at a quarter (y 132), the rest at an eighth (not
 * shown). *level gets the size (16 >> level), *x, *y, *width, *height the place. AX: 1 for the
 * last size, otherwise 0. */
LIFTED_FAR(europe_ship_slot_position) /* int (int n, int left, int count, int gap, int *level, int *x,
                                          int *y, int *width, int *height) */
{
    int16_t n = (int16_t)arg_far(0), position = 0, level = 0;
    if (n < 4) {
        position = n;
    } else {
        level = 1;
        n -= 4;
        if (n < 8) {
            position = n;
        } else {
            level = 2;
            n -= 8;
            if (n < (int16_t)arg_far(2))
                position = n;
            else
                level = 3;
        }
    }
    uint16_t level_pointer = arg_far(4), x = arg_far(5), y = arg_far(6), width = arg_far(7), height = arg_far(8);
    set_data_word(level_pointer, (uint16_t)level);
    int16_t size = (int16_t)(16 >> level), step = size;
    if (level == 0)
        step = (int16_t)(size + arg_far(3));
    if (level == 2)
        step++;
    set_data_word(height, (uint16_t)size);
    set_data_word(width, (uint16_t)size);
    set_data_word(x, (uint16_t)(position * step + arg_far(1)));
    AX = 0;
    switch (level) {
    case 0:
        set_data_word(y, 0x92);
        break;
    case 1:
        set_data_word(x, (uint16_t)(data_word(x) + 2));
        set_data_word(width, (uint16_t)(data_word(width) - 2));
        set_data_word(y, 0x89);
        break;
    case 2:
        set_data_word(x, (uint16_t)(data_word(x) + 1));
        set_data_word(width, (uint16_t)(data_word(width) - 1));
        set_data_word(y, 0x84);
        break;
    default:
        AX = 1;
        break;
    }
}

/* The ship at its place in a row (ship_slot_position), with the goods in its first hold when shown
 * full size in port, outlined in `colour` (-1: not); *n is incremented. */
LIFTED_FAR(europe_screen_draw_ship) /* void (int unit, int left, int count, int gap, int *n, int colour) */
{
    int16_t unit = (int16_t)arg_far(0), gap = (int16_t)arg_far(3), colour = (int16_t)arg_far(5);
    uint16_t counter = arg_far(4), left = arg_far(1), count = arg_far(2);
    uint16_t saved = SP;
    uint16_t locals = stack_reserve(10);   /* level, x, y, width, height */
    uint16_t level_p = locals, x_p = (uint16_t)(locals + 2), y_p = (uint16_t)(locals + 4),
             width_p = (uint16_t)(locals + 6), height_p = (uint16_t)(locals + 8);
    call_far_function(europe_ship_slot_position, 9, data_word(counter), left, count, (uint16_t)gap,
                      level_p, x_p, y_p, width_p, height_p);
    int16_t level = (int16_t)RW(SS, level_p), x = (int16_t)RW(SS, x_p), y = (int16_t)RW(SS, y_p);
    int16_t width = (int16_t)RW(SS, width_p), height = (int16_t)RW(SS, height_p);
    if (level < 2) {
        AX = (uint16_t)unit;
        DX = 0;
        BX = (uint16_t)(x - (level == 1 ? 4 : 0));
        call_far_function_popping(unit_draw, 3, (uint16_t)(100 >> level), 0x10, (uint16_t)y);
        if (is_ship_type(unit_byte(unit, UNIT_TYPE)) && level == 0 && gap < 2 && unit_byte(unit, UNIT_CARGO_COUNT)) {
            int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)unit, 0);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(cargo + 0x17), x, y);
        }
    } else if (level < 3) {
        FarPointer sheet = data_far_pointer(ICON_SPRITES);
        AX = unit_type_byte(unit_byte(unit, UNIT_TYPE), UNIT_TYPE_ICON);
        DX = (uint16_t)((width >> 1) + x - 1);
        BX = SCREEN_SURFACE;
        call_far_function_popping(sprite_draw_scaled, 4, (uint16_t)(100 >> level), (uint16_t)(height + y - 1),
                                  sheet.offset, sheet.segment);
    }
    if (colour >= 0 && level < 3)
        outline_rectangle((int16_t)(x - 1), (int16_t)(y - 1), (int16_t)(x + width), (int16_t)(height + y), (uint8_t)colour);
    set_data_word(counter, (uint16_t)(data_word(counter) + 1));
    SP = saved;
    return_nothing();
}

/* Where the hold goes: 12 pixels apart from x 147, at y 165, 10 x 12. */
LIFTED_FAR(europe_cargo_slot_position) /* void (int hold, int *x, int *y, int *width, int *height) */
{
    AX = (uint16_t)(arg_far(0) * 12 + 0x93);
    set_data_word(arg_far(1), AX);
    set_data_word(arg_far(2), 0xa5);
    set_data_word(arg_far(3), 0xa);
    set_data_word(arg_far(4), 0xc);
    return_nothing();
}

/* The ships in port: "No Ships In Port" and empty holds, or "Loading: Caravel", the ships (the
 * selected one outlined) and the selected one's holds with their goods (a full hold's icon, or a
 * partial one's). */
LIFTED_NEAR(europe_screen_draw_docks) /* void (int show) */
{
    uint16_t show = arg_near(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52);
    uint16_t locals = stack_reserve(10);   /* x, y, width, height, counter */
    uint16_t x_p = locals, y_p = (uint16_t)(locals + 2), width_p = (uint16_t)(locals + 4),
             height_p = (uint16_t)(locals + 6), counter = (uint16_t)(locals + 8);
    europe_restore_background(0x8f, 0x76, 0x51, 0x3c);
    if (data_word(EUROPE_SHIP_COUNT) == 0) {
        call_far_function(string_table_entry_far, 1, data_word(LABEL_PORT_EMPTY));
        call_far_function(tiny_text_draw_centered, 6, AX, DX, 0x8f, 0x51, 0x78, 0x45);
        for (int16_t hold = 0; hold < 6; hold++) {
            call_far_function(europe_cargo_slot_position, 5, (uint16_t)hold, x_p, y_p, width_p, height_p);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7b, (int16_t)RW(SS, x_p), (int16_t)RW(SS, y_p));
        }
    } else {
        int16_t ship = (int16_t)call_far_function(europe_nth_ship, 1, data_word(EUROPE_SCREEN_SELECTED_SHIP));
        set_data_byte(text, 0);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_PORT_SHIP));
        call_far_function(text_append_colon, 1, text);
        int type = unit_byte(ship, UNIT_TYPE);
        if (type != MERCHANTMAN) {
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_table_string, 2, text,
                              data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        }
        call_far_function(tiny_text_draw_centered, 6, text, SS, 0x8f, 0x51, 0x78, 0x45);
        type = unit_byte(ship, UNIT_TYPE);
        if (type == MERCHANTMAN) {     /* (a longer name: on a second line) */
            set_data_byte(text, 0);
            call_far_function(text_append_table_string, 2, text,
                              data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
            FarPointer font = data_far_pointer(TINY_FONT);
            call_far_function(tiny_text_draw_centered, 6, text, SS, 0x8f, 0x51,
                              (uint16_t)(far_byte(font, 0) + 0x79), 0x45);
        }
        int16_t left = 0x92;
        WW(SS, counter, 0);
        for (int16_t n = 0; n < (int16_t)data_word(EUROPE_SHIP_COUNT); n++) {
            int16_t unit = (int16_t)call_far_function(europe_nth_ship, 1, (uint16_t)n);
            int16_t colour = -1;
            if (n == (int16_t)data_word(EUROPE_SCREEN_SELECTED_SHIP) || n == (int16_t)data_word(EUROPE_SCREEN_SHIP_CURSOR)) {
                if (n == (int16_t)data_word(EUROPE_SCREEN_SELECTED_SHIP))
                    colour = 0xa;
                if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_PORT &&
                    !data_word(EUROPE_PORT_PRESS))
                    colour = 0xf;
                if (data_word(EUROPE_SCREEN_FOCUS) == EUROPE_FOCUS_DOCKS && data_word(EUROPE_SCREEN_BLINK) &&
                    n == (int16_t)data_word(EUROPE_SCREEN_SHIP_CURSOR))
                    colour = 0xf;
            }
            call_far_function(europe_screen_draw_ship, 6, (uint16_t)unit, (uint16_t)left, 5, 2, counter, (uint16_t)colour);
        }
        ship = (int16_t)call_far_function(europe_nth_ship, 1, data_word(EUROPE_SCREEN_SELECTED_SHIP));
        for (int16_t hold = 0; hold < 6; hold++) {
            call_far_function(europe_cargo_slot_position, 5, (uint16_t)hold, x_p, y_p, width_p, height_p);
            int16_t x = (int16_t)RW(SS, x_p), y = (int16_t)RW(SS, y_p);
            if (unit_type_byte(unit_byte(ship, UNIT_TYPE), UNIT_TYPE_CARGO) <= hold) {
                draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7b, x, y);    /* (no hold) */
                continue;
            }
            int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)ship, (uint16_t)hold);
            int16_t amount = (int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)ship, (uint16_t)hold);
            if (cargo < 0)
                continue;
            int16_t icon = (int16_t)((amount < 100 ? 0x27 : 0x17) + cargo);
            int16_t width = (int16_t)RW(SS, width_p);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, icon, (int16_t)(((width - 1) >> 1) - (icon_width(icon) >> 1) + x + 1), y);
        }
    }
    if (show)
        show_rectangle(0x8f, 0x76, 0x51, 0x3c);
    SP = saved;
    return_nothing();
}

/* The ships at the places off the map at `first` + nation and `second` + nation, in a row. */
static void draw_ship_rows(int16_t first, int16_t second, int16_t left, uint16_t counter)
{
    WW(SS, counter, 0);
    int16_t positions[2] = {first, second};
    for (int i = 0; i < 2; i++) {
        AX = DX = (uint16_t)(europe_nation() + positions[i]);
        for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0; unit = europe_next_unit(unit))
            call_far_function(europe_screen_draw_ship, 6, (uint16_t)unit, (uint16_t)left, 0xd, 1, counter, 0xffff);
    }
}

/* "Bound For New England": the ships sailing to the New World. */
LIFTED_FAR(europe_screen_draw_outbound_ships) /* void (int show) */
{
    uint16_t show = arg_far(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52);
    uint16_t counter = stack_reserve(2);
    europe_restore_background(0x48, 0x76, 0x46, 0x33);
    set_data_byte(text, 0);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_BOUND_FOR));
    call_far_function(tiny_text_draw_centered, 6, text, SS, 0x48, 0x46, 0x78, 0x45);
    set_data_byte(text, 0);
    call_far_function(crt_strcat, 2, text, (uint16_t)(PLAYERS + europe_nation() * PLAYER_SIZE + PLAYER_COUNTRY_NAME));
    FarPointer font = data_far_pointer(TINY_FONT);
    call_far_function(tiny_text_draw_centered, 6, text, SS, 0x48, 0x46, (uint16_t)(far_byte(font, 0) + 0x79), 0x45);
    draw_ship_rows(EUROPE_OUTBOUND_POSITION, EUROPE_OUTBOUND_POSITION_2, 0x49, counter);
    if (show)
        show_rectangle(0x48, 0x76, 0x46, 0x33);
    SP = saved;
    return_nothing();
}

/* "Expected Soon": the ships sailing to Europe. */
LIFTED_FAR(europe_screen_draw_inbound_ships) /* void (int show) */
{
    uint16_t show = arg_far(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52);
    uint16_t counter = stack_reserve(2);
    europe_restore_background(1, 0x76, 0x46, 0x33);
    call_far_function(string_table_entry_far, 1, data_word(LABEL_EXPECTED_SOON));
    call_far_function(crt_far_strcpy, 4, text, SS, AX, DX);
    call_far_function(tiny_text_draw_centered, 6, text, SS, 1, 0x46, 0x78, 0x45);
    draw_ship_rows(EUROPE_INBOUND_POSITION, EUROPE_INBOUND_POSITION_2, 2, counter);
    if (show)
        show_rectangle(1, 0x76, 0x46, 0x33);
    SP = saved;
    return_nothing();
}

LIFTED_FAR(europe_screen_draw_ships_at_sea) /* void (int show) */
{
    call_far_function(europe_screen_draw_outbound_ships, 1, arg_far(0));
    call_far_function(europe_screen_draw_inbound_ships, 1, arg_far(0));
    return_nothing();
}

/* ---- the units on the docks ---- */

/* Where the n-th unit on the docks goes: 3 in the first row (y 138), 5 in the second (y 161), 17
 * pixels apart; the rest not shown. *level gets the row (2: not shown). AX: 1 when not shown. */
LIFTED_FAR(europe_dock_unit_slot_position) /* int (int n, int left, int *level, int *x, int *y, int *width,
                                               int *height) */
{
    int16_t n = (int16_t)arg_far(0), position = 0, level = 0;
    if (n < 3) {
        position = n;
    } else {
        level = 1;
        n -= 3;
        if (n < 5)
            position = n;
        else
            level = 2;
    }
    set_data_word(arg_far(2), (uint16_t)level);
    set_data_word(arg_far(6), 0x10);
    set_data_word(arg_far(5), 0x10);
    set_data_word(arg_far(3), (uint16_t)(position * 0x11 + arg_far(1)));
    AX = 0;
    if (level == 0)
        set_data_word(arg_far(4), 0x8a);
    else if (level == 1)
        set_data_word(arg_far(4), 0xa1);
    else
        AX = 1;
}

/* The unit at its place on the docks, outlined in `colour` (-1: not); *n is incremented. */
LIFTED_FAR(europe_screen_draw_dock_unit) /* void (int unit, int left, int *n, int colour) */
{
    int16_t unit = (int16_t)arg_far(0), colour = (int16_t)arg_far(3);
    uint16_t counter = arg_far(2), left = arg_far(1);
    uint16_t saved = SP;
    uint16_t locals = stack_reserve(10);   /* level, x, y, width, height */
    uint16_t level_p = locals, x_p = (uint16_t)(locals + 2), y_p = (uint16_t)(locals + 4),
             width_p = (uint16_t)(locals + 6), height_p = (uint16_t)(locals + 8);
    call_far_function(europe_dock_unit_slot_position, 7, data_word(counter), left, level_p, x_p, y_p, width_p,
                      height_p);
    int16_t level = (int16_t)RW(SS, level_p), x = (int16_t)RW(SS, x_p), y = (int16_t)RW(SS, y_p);
    int16_t width = (int16_t)RW(SS, width_p), height = (int16_t)RW(SS, height_p);
    if (level < 2) {
        AX = (uint16_t)unit;
        DX = 0;
        BX = (uint16_t)x;
        call_far_function_popping(unit_draw, 3, 100, 0x10, (uint16_t)y);
        if (is_ship_type(unit_byte(unit, UNIT_TYPE)) && level == 0 && unit_byte(unit, UNIT_CARGO_COUNT)) {
            int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)unit, 0);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(cargo + 0x17), x, y);
        }
    }
    if (colour >= 0 && level < 2)
        outline_rectangle((int16_t)(x - 1), (int16_t)(y - 1), (int16_t)(x + width), (int16_t)(height + y), (uint8_t)colour);
    set_data_word(counter, (uint16_t)(data_word(counter) + 1));
    SP = saved;
    return_nothing();
}

/* The units on the docks, the selected one outlined (green; white while pressed or blinking with
 * the focus). */
LIFTED_FAR(europe_screen_draw_dock_units) /* void (int show) */
{
    uint16_t show = arg_far(0);
    uint16_t saved = SP;
    uint16_t counter = stack_reserve(2);
    europe_restore_background(0xe0, 0x78, 0x60, 0x3b);
    WW(SS, counter, 0);
    for (int16_t unit = europe_first_unit(); unit >= 0; unit = europe_next_unit(unit)) {
        if (is_ship_type(unit_byte(unit, UNIT_TYPE)))
            continue;
        int16_t colour = -1;
        if (data_word(EUROPE_DOCK_SCROLL) == RW(SS, counter)) {
            colour = 0xa;
            if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DOCK_UNITS)
                colour = 0xf;
            if (data_word(EUROPE_SCREEN_FOCUS) == EUROPE_FOCUS_DOCK_UNITS && data_word(EUROPE_SCREEN_BLINK))
                colour = 0xf;
        }
        call_far_function(europe_screen_draw_dock_unit, 4, (uint16_t)unit, 0xe9, counter, (uint16_t)colour);
    }
    if (show)
        show_rectangle(0xe0, 0x78, 0x60, 0x3b);
    SP = saved;
    return_nothing();
}

/* ---- the buttons ---- */

/* A button's text width, and its width (37) and height (the tiny font's + 3). AX: the height. */
LIFTED_NEAR(europe_screen_button_size) /* int (int label, int *text_width, int *width, int *height) */
{
    call_far_function(string_table_entry_far, 1, arg_near(0));
    set_data_word(arg_near(1), call_far_function(tiny_text_width, 2, AX, DX));
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = (uint16_t)(far_byte(font, 0) - 1);
    set_data_word(arg_near(2), 0x25);
    AX = (uint16_t)(AX + 4);
    set_data_word(arg_near(3), AX);
}

/* A button: raised (flags 1: pressed, the colours swapped, filled white), or only its text
 * (flags 2); the first letter in another colour. AX: its height. */
LIFTED_NEAR(europe_screen_draw_button) /* int (int label, int x, int y, int flags) */
{
    uint16_t label = arg_near(0), flags = arg_near(3);
    int16_t x = (int16_t)arg_near(1), y = (int16_t)arg_near(2);
    uint8_t rest_colour, first_colour, light, dark;
    int16_t fill;
    if (flags & 1) {
        rest_colour = 0;
        fill = 0xf;
        light = 0x30;
        dark = 0x39;
        first_colour = 7;
    } else {
        rest_colour = 0xf;
        fill = -1;
        light = 0x39;
        dark = 0x30;
        first_colour = 0xe;
    }
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    uint16_t rest = stack_reserve(0x50);
    uint16_t locals = stack_reserve(6);   /* text width, width, height */
    call_near_function(europe_screen_button_size, 4, label, locals, (uint16_t)(locals + 2), (uint16_t)(locals + 4));
    int16_t text_width = (int16_t)RW(SS, locals), width = (int16_t)RW(SS, locals + 2),
            height = (int16_t)RW(SS, (uint16_t)(locals + 4));
    int16_t text_x = (int16_t)(((width - text_width) >> 1) + x), text_y = (int16_t)(y + 2);
    if (!(flags & 2)) {
        AX = (uint16_t)x;
        DX = (uint16_t)(width + x - 1);
        BX = (uint16_t)(height + y - 1);
        call_far_function_popping(surface_draw_horizontal_line, 5, dark, SURFACE_ARGS(SCREEN_SURFACE));
        AX = (uint16_t)(width + x - 1);
        DX = (uint16_t)y;
        BX = (uint16_t)(height + y - 1);
        call_far_function_popping(surface_draw_vertical_line, 5, dark, SURFACE_ARGS(SCREEN_SURFACE));
        AX = (uint16_t)x;
        DX = (uint16_t)(width + x - 1);
        BX = (uint16_t)y;
        call_far_function_popping(surface_draw_horizontal_line, 5, light, SURFACE_ARGS(SCREEN_SURFACE));
        AX = (uint16_t)x;
        DX = (uint16_t)y;
        BX = (uint16_t)(height + y - 1);
        call_far_function_popping(surface_draw_vertical_line, 5, light, SURFACE_ARGS(SCREEN_SURFACE));
        if (fill >= 0) {
            AX = (uint16_t)(x + 1);
            DX = (uint16_t)(y + 1);
            BX = (uint16_t)(width - 2);
            call_far_function_popping(fill_rectangle, 6, (uint8_t)fill, (uint16_t)(height - 2), SURFACE_ARGS(SCREEN_SURFACE));
        }
    }
    call_far_function(string_table_entry_far, 1, label);
    call_far_function(crt_far_strcpy, 4, text, SS, AX, DX);
    if (call_far_function(crt_strlen, 1, text))
        call_far_function(crt_strcpy, 2, rest, (uint16_t)(text + 1));
    else
        set_data_byte(rest, 0);
    set_data_byte((uint16_t)(text + 1), 0);
    uint16_t next = call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)text_x, (uint16_t)text_y, first_colour);
    call_far_function(tiny_text_draw_colored, 5, rest, SS, next, (uint16_t)text_y, rest_colour);
    AX = (uint16_t)height;
    SP = saved;
}

/* Recruit, Purchase and Train, the one under the pressed mouse pressed. */
LIFTED_NEAR(europe_screen_draw_buttons) /* void (int show) */
{
    uint16_t show = arg_near(0);
    europe_restore_background(0x119, 0x59, 0x25, 0x20);
    int16_t y = 0x59;
    for (int16_t button = 0; button < 3; button++) {
        uint16_t pressed = 0;
        if ((int16_t)data_word(EUROPE_BUTTON_HIGHLIGHT) == button && data_word(MOUSE_PREVIOUS_BUTTONS) &&
            data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_BUTTONS)
            pressed = 1;
        int16_t height = (int16_t)call_near_function(europe_screen_draw_button, 4,
                                                     data_word((uint16_t)(EUROPE_BUTTON_LABELS + 2 * button)), 0x119,
                                                     (uint16_t)y, pressed);
        y = (int16_t)(y + height + 2);
    }
    if (show)
        show_rectangle(0x119, 0x59, 0x25, 0x20);
    return_nothing();
}

/* ---- the whole screen ---- */

LIFTED_FAR(europe_screen_draw) /* void (void) */
{
    europe_restore_background(0, 8, 0x140, 0xc0);
    call_far_function(europe_count_units, 0);
    call_near_function(europe_screen_draw_market, 1, 0);
    call_near_function(europe_screen_show_title, 1, 0);
    call_near_function(europe_screen_draw_docks, 1, 0);
    call_far_function(europe_screen_draw_ships_at_sea, 1, 0);
    call_far_function(europe_screen_draw_dock_units, 1, 0);
    call_near_function(europe_screen_draw_buttons, 1, 0);
    show_rectangle(0, 0, 0x140, 0xc8);
    return_nothing();
}

LIFTED_FAR(europe_screen_reload) /* void (void) */
{
    call_far_function(europe_load_picture, 0);
    call_far_function(europe_screen_draw, 0);
    return_nothing();
}

/* The panel with the focus drawn again, in the other phase of its blinking. */
LIFTED_FAR(europe_screen_blink) /* void (void) */
{
    set_data_word(EUROPE_SCREEN_BLINK, data_word(EUROPE_SCREEN_BLINK) == 0);
    switch (data_word(EUROPE_SCREEN_FOCUS)) {
    case EUROPE_FOCUS_MARKET:
        if (!data_byte(EUROPE_MARKET_HOVERED))
            call_near_function(europe_screen_draw_market, 1, 1);
        break;
    case EUROPE_FOCUS_DOCKS:
        call_near_function(europe_screen_draw_docks, 1, 1);
        break;
    case EUROPE_FOCUS_DOCK_UNITS:
        call_far_function(europe_screen_draw_dock_units, 1, 1);
        break;
    }
    return_nothing();
}

LIFTED_FAR(europe_screen_redraw) /* void (void) */
{
    set_data_word(EUROPE_SCREEN_BLINK, 1);
    call_near_function(europe_screen_draw_docks, 1, 1);
    call_near_function(europe_screen_draw_market, 1, 1);
    call_near_function(europe_screen_show_title, 1, 1);
    call_far_function(europe_screen_draw_dock_units, 1, 1);
    call_far_function(clock_ticks, 0);
    uint32_t time = ((uint32_t)DX << 16 | AX) + 20;
    set_data_word(EUROPE_SCREEN_BLINK_TIME, (uint16_t)time);
    set_data_word((uint16_t)(EUROPE_SCREEN_BLINK_TIME + 2), (uint16_t)(time >> 16));
    return_nothing();
}

/* ---- the status line ---- */

LIFTED_FAR(europe_screen_status_show) /* void (int kind, long duration) */
{
    call_far_function(status_show, 3, arg_far(0), arg_far(1), arg_far(2));
    call_far_function(status_draw, 3, 1, 0, 0);
}

LIFTED_FAR(status_append_message_label) /* void (int label): COLONY_MESSAGE_LABELS */
{
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(COLONY_MESSAGE_LABELS + 2 * arg_far(0))));
}

LIFTED_FAR(europe_screen_status_cargo) /* void (int label, long duration) */
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_message_label, 1, arg_far(0));
    call_far_function(europe_screen_status_show, 3, 3, arg_far(1), arg_far(2));
}

/* "Buying <goods> for <amount * price> Gold (<treasury>)" or "Selling ...". */
LIFTED_FAR(europe_screen_status_trade) /* void (int cargo, int amount, int buying, int price) */
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_message_label, 1, arg_far(2) ? LABEL_TRADE_BUYING : LABEL_TRADE_SELLING);
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(CARGO_NAMES + 2 * arg_far(0))));
    call_far_function(status_append_message_label, 1, LABEL_TRADE_FOR);
    call_far_function(status_append_number, 1, (uint16_t)(arg_far(3) * arg_far(1)));
    call_far_function(status_append_table_string, 1, data_word(LABEL_TREASURY));
    call_far_function(status_append, 2, EUROPE_STATUS_TEXT_BEFORE_GOLD, DS);
    call_far_function(status_append_nation_gold, 1, (uint16_t)europe_nation());
    call_far_function(status_remove_last_character, 0);
    call_far_function(status_append, 2, EUROPE_STATUS_TEXT_AFTER_GOLD, DS);
    call_far_function(europe_screen_status_show, 3, 1, 0, 0);
}

/* "English Caravel" and where it goes (LABELS.TXT word `label`, with the colony's country name for
 * 10, the home port for 26). */
LIFTED_FAR(europe_screen_status_ship) /* void (int unit, int label) */
{
    uint16_t label = arg_far(1);
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_table_string, 1, call_far_function(nation_adjective, 1, (uint16_t)europe_nation()));
    int type = unit_byte((int16_t)arg_far(0), UNIT_TYPE);
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(LABEL_WORDS + 2 * label)));
    if (label == 10)
        call_far_function(status_append, 2, (uint16_t)(PLAYERS + europe_nation() * PLAYER_SIZE + PLAYER_COUNTRY_NAME), DS);
    else if (label == 26)
        call_far_function(status_append_table_string, 1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
    call_far_function(europe_screen_status_show, 3, 1, 0, 0);
}

/* ---- the mouse ---- */

static int mouse_in(int16_t x, int16_t y, int16_t width, int16_t height)
{
    return call_far_function(mouse_in_rectangle, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height) != 0;
}

/* What is under the mouse (enum EuropeArea). */
LIFTED_FAR(europe_screen_area_at_mouse) /* int (void) */
{
    if (mouse_in(0x131, 0xb3, 0xf, 0x15))
        AX = EUROPE_AREA_EXIT;
    else if (mouse_in(0x119, 0x59, 0x25, 0x20))
        AX = EUROPE_AREA_BUTTONS;
    else if (mouse_in(0, 0xb3, 0x131, 0x15))
        AX = EUROPE_AREA_MARKET;
    else if (mouse_in(0x8f, 0x76, 0x51, 0x3c))
        AX = EUROPE_AREA_PORT;
    else if (mouse_in(0x48, 0x76, 0x46, 0x33))
        AX = EUROPE_AREA_OUTBOUND;
    else if (mouse_in(1, 0x76, 0x46, 0x33))
        AX = EUROPE_AREA_INBOUND;
    else if (mouse_in(0xe0, 0x78, 0x60, 0x3b))
        AX = EUROPE_AREA_DOCK_UNITS;
    else
        AX = EUROPE_AREA_NONE;
}

/* The pointer becomes the goods (a full load's icon, or a partial one's). */
LIFTED_FAR(europe_screen_drag_goods) /* void (int cargo, int amount) */
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = (uint16_t)(((int16_t)arg_far(1) >= 100 ? 0x17 : 0x27) + arg_far(0));
    DX = 0;
    call_far_function_popping(mouse_pointer_set_image_centred, 2, sheet.offset, sheet.segment);
    set_data_word(EUROPE_SCREEN_DRAGGING, 1);
    set_data_word(EUROPE_SCREEN_MOUSE_AREA, EUROPE_AREA_DRAGGED_GOODS);
}

static void drag_ship(int16_t unit, uint16_t label, uint16_t area)
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = unit_type_byte(unit_byte(unit, UNIT_TYPE), UNIT_TYPE_ICON);
    DX = 1;
    call_far_function_popping(mouse_pointer_set_image_centred, 2, sheet.offset, sheet.segment);
    set_data_word(EUROPE_SCREEN_DRAGGING, 1);
    set_data_word(EUROPE_SCREEN_MOUSE_AREA, area);
    call_far_function(europe_screen_status_ship, 2, (uint16_t)unit, label);
}

/* The pointer becomes the ship in port; the status line says what it is. */
LIFTED_FAR(europe_screen_drag_ship) /* void (int unit, int label) */
{
    drag_ship((int16_t)arg_far(0), arg_far(1), EUROPE_AREA_DRAGGED_SHIP);
}

LIFTED_FAR(europe_screen_drag_ship_at_sea) /* void (int unit, int label) */
{
    drag_ship((int16_t)arg_far(0), arg_far(1), EUROPE_AREA_DRAGGED_SHIP_AT_SEA);
}

/* The arrow pointer back, after dragging. */
LIFTED_FAR(europe_screen_end_drag) /* void (void) */
{
    if (data_word(EUROPE_SCREEN_DRAGGING)) {
        FarPointer arrow = data_far_pointer(MOUSE_ARROW_SPRITES);
        AX = 1;
        call_far_function_popping(mouse_pointer_set_image, 2, arrow.offset, arrow.segment);
        set_data_word(EUROPE_SCREEN_DRAGGING, 0);
    }
    return_nothing();
}
