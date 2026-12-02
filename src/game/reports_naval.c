/* The naval adviser's report (overlay 05): the nation's ships (and the units at sea aboard them),
 * each with its cargo, its location and its destination, 7 to a page over a grid
 * (report_naval_title, checked). The pages wait for the player (LIFTED_FAR_UNCHECKED). */
#include "reports.h"
#include "helpers.h"

/* The title, the columns' names (ship, cargo, location, destination), the grid's lines. */
LIFTED_FAR(report_naval_title) /* void (int nation) */
{
    enum { TEXT = 0x50, LEFT = 0x52, TOP = 0x54, I = 0x56, HEADER_Y = 0x58 };
    static const uint16_t columns[4][3] = {
        {LABEL_SHIP, 2, 0x50}, {LABEL_CARGO, 0x52, 0x50}, {LABEL_LOCATION, 0xa2, 0x50}, {LABEL_DESTINATION, 0xf2, 0x4c},
    };
    frame_enter(0x58);
    CF(european_nation_select, frame_arg(0));
    CF(report_load_background, 7);
    draw_table_string_centred(data_word(LABEL_NAVAL_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    set_local_word(TOP, 0x19);
    for (int column = 0; column < 4; column++) {
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(columns[column][0]));
        if (column == 0) {
            set_local_word(HEADER_Y, 0x1b);
            set_local_word(LEFT, 2);
        }
        CF(tiny_text_draw_centered, local_address(TEXT), SS, columns[column][1], columns[column][2], 0x1b, 0x92);
    }
    for (set_local_word(I, 1); local_int(I) <= 3; local_word_add(I, 1)) {
        AX = (uint16_t)(local_word(I) * 0x50 + local_word(LEFT));
        DX = 0x19;
        BX = 0xb4;
        call_far_function_popping(surface_draw_vertical_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    for (set_local_word(I, 0); local_int(I) < 8; local_word_add(I, 1)) {
        AX = 2;
        DX = 0x13a;
        BX = (uint16_t)((local_word(I) + 2) * 0x14);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    frame_leave();
}

/* Each of the nation's ships, and its other units at sea: the unit, its cargo (full holds
 * brighter), its type's name, where it is and where it is going (its trade route's or go-to's
 * destination; for those off the map: Europe, or the sea lanes' name). */
LIFTED_FAR_UNCHECKED(report_naval_advisor) /* void (int nation) */
{
    enum {
        TEXT = 0x50, PAGED = 0x52, AMOUNT = 0x54, X = 0x56, Y = 0x58, TILE_X = 0x5a, HOLD = 0x5c,
        TILE_Y = 0x5e, ICONS = 0x60, CARGO = 0x62, ROWS = 0x64, COLUMN = 0x66, UNIT = 0x68, TEXT_Y = 0x6a,
    };
    frame_enter(0x6a);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    CF(report_naval_title, nation);
    set_local_word(X, 2);
    set_local_word(Y, 0x2a);
    set_local_word(PAGED, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(UNIT, 0); local_int(UNIT) < (int16_t)data_word(UNIT_COUNT); local_word_add(UNIT, 1)) {
        int16_t unit = local_int(UNIT);
        if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation)
            continue;
        if (!is_ship_type(data_byte(unit_field(unit, UNIT_TYPE))) &&
            !CF(map_is_water, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y))))
            continue;
        int ship = is_ship_type(data_byte(unit_field(unit, UNIT_TYPE)));
        AX = (uint16_t)unit;
        DX = 0;
        BX = ship ? local_word(X) : (uint16_t)(local_word(X) + 0x56);
        call_far_function_popping(unit_draw, 3, 0x64, 0, local_word(Y));
        /* the cargo */
        set_local_word(TEXT_Y, local_word(Y) + 3);
        set_local_word(COLUMN, local_word(X) + 0x56);
        set_local_word(TILE_X, local_word(X) + 0x56);
        for (set_local_word(HOLD, 0); local_int(HOLD) < data_byte(unit_field(local_int(UNIT), UNIT_CARGO_COUNT)); local_word_add(HOLD, 1)) {
            set_local_word(CARGO, CF(unit_cargo_type, local_word(UNIT), local_word(HOLD)));
            set_local_word(AMOUNT, CF(unit_cargo_amount, local_word(UNIT), local_word(HOLD)));
            set_local_word(ICONS, local_int(AMOUNT) < 0x64 ? 0x27 : 0x17);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(local_word(ICONS) + local_word(CARGO)), local_int(TILE_X), local_int(TEXT_Y));
            local_word_add(TILE_X, 0xc);
        }
        /* the type */
        set_local_word(TEXT_Y, local_word(Y) + 6);
        set_local_word(COLUMN, local_word(X) + 0x18);
        unit = local_int(UNIT);
        uint8_t type = data_byte(unit_field(unit, UNIT_TYPE));
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        type = data_byte(unit_field(unit, UNIT_TYPE));
        draw_tiny(local_address(TEXT), is_ship_type(type) ? local_word(COLUMN) : (uint16_t)(local_word(COLUMN) + 0x56), local_word(TEXT_Y), 0x61);
        /* where it is */
        set_local_word(TILE_X, data_byte(unit_field(unit, UNIT_X)));
        set_local_word(TILE_Y, data_byte(unit_field(unit, UNIT_Y)));
        text_clear(local_address(TEXT));
        CF(text_append_tile_location, local_address(TEXT), local_word(TILE_X), local_word(TILE_Y), data_byte(unit_field(unit, UNIT_NATION)) & 0xf, 0);
        CF(tiny_text_draw_centered, local_address(TEXT), SS, (uint16_t)(local_word(X) + 0xa0), 0x50, local_word(TEXT_Y), 0x61);
        /* where it is going */
        set_local_word(COLUMN, local_word(X) + 0xf0);
        uint8_t orders = data_byte(unit_field(unit, UNIT_ORDERS));
        int shown = 1;
        if (orders == ORDERS_GO_TO || orders == ORDERS_AI_GO_TO || orders == ORDERS_TRADE_ROUTE) {
            set_local_word(TILE_X, data_byte(unit_field(unit, UNIT_GOTO_X)));
            set_local_word(TILE_Y, data_byte(unit_field(unit, UNIT_GOTO_Y)));
            text_clear(local_address(TEXT));
            CF(text_append_tile_location, local_address(TEXT), local_word(TILE_X), local_word(TILE_Y), nation, 1);
        } else if (!CF(map_is_inner_tile, local_word(TILE_X), local_word(TILE_Y))) {
            text_clear(local_address(TEXT));
            uint8_t place = (uint8_t)(nation - local_byte(TILE_X));
            if (place == 0x18 || place == 0x1c)
                CF(crt_strcpy, local_address(TEXT), (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME));
            else if (place == 0xc || place == 0x10)
                append_table_string(local_address(TEXT), data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        } else {
            shown = 0;
        }
        if (shown)
            CF(tiny_text_draw_centered, local_address(TEXT), SS, local_word(COLUMN), 0x4c, local_word(TEXT_Y), 0x61);
        local_word_add(Y, 0x14);
        local_word_add(ROWS, 1);
        if (local_int(ROWS) < 7)
            continue;
        report_finish();
        CF(report_naval_title, nation);
        set_local_word(X, 2);
        set_local_word(Y, 0x2a);
        set_local_word(ROWS, 0);
        set_local_word(PAGED, 1);
    }
    if (local_word(ROWS) || !local_word(PAGED))
        report_finish();
    SI = POP();
    frame_leave();
}
