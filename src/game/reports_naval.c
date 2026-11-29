/* The naval adviser's report (overlay 05): the nation's ships (and the units at sea aboard them),
 * each with its cargo, its location and its destination, 7 to a page over a grid
 * (report_naval_title, checked). The pages wait for the player (LIFTED_FAR_UNCHECKED). */
#include "reports.h"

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
    slw(TOP, 0x19);
    for (int column = 0; column < 4; column++) {
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), data_word(columns[column][0]));
        if (column == 0) {
            slw(HEADER_Y, 0x1b);
            slw(LEFT, 2);
        }
        CF(tiny_text_draw_centered, lea(TEXT), SS, columns[column][1], columns[column][2], 0x1b, 0x92);
    }
    for (slw(I, 1); li(I) <= 3; lw_add(I, 1)) {
        AX = (uint16_t)(lw(I) * 0x50 + lw(LEFT));
        DX = 0x19;
        BX = 0xb4;
        call_far_function_popping(surface_draw_vertical_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    for (slw(I, 0); li(I) < 8; lw_add(I, 1)) {
        AX = 2;
        DX = 0x13a;
        BX = (uint16_t)((lw(I) + 2) * 0x14);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    frame_leave();
}

static int is_ship(uint8_t type) { return type >= CARAVEL && type <= MAN_O_WAR; }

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
    slw(X, 2);
    slw(Y, 0x2a);
    slw(PAGED, 0);
    slw(ROWS, 0);
    for (slw(UNIT, 0); li(UNIT) < (int16_t)data_word(UNIT_COUNT); lw_add(UNIT, 1)) {
        int16_t unit = li(UNIT);
        if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation)
            continue;
        if (!is_ship(data_byte(unit_field(unit, UNIT_TYPE))) &&
            !CF(map_is_water, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y))))
            continue;
        int ship = is_ship(data_byte(unit_field(unit, UNIT_TYPE)));
        AX = (uint16_t)unit;
        DX = 0;
        BX = ship ? lw(X) : (uint16_t)(lw(X) + 0x56);
        call_far_function_popping(unit_draw, 3, 0x64, 0, lw(Y));
        /* the cargo */
        slw(TEXT_Y, lw(Y) + 3);
        slw(COLUMN, lw(X) + 0x56);
        slw(TILE_X, lw(X) + 0x56);
        for (slw(HOLD, 0); li(HOLD) < data_byte(unit_field(li(UNIT), UNIT_CARGO_COUNT)); lw_add(HOLD, 1)) {
            slw(CARGO, CF(unit_cargo_type, lw(UNIT), lw(HOLD)));
            slw(AMOUNT, CF(unit_cargo_amount, lw(UNIT), lw(HOLD)));
            slw(ICONS, li(AMOUNT) < 0x64 ? 0x27 : 0x17);
            draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(lw(ICONS) + lw(CARGO)), li(TILE_X), li(TEXT_Y));
            lw_add(TILE_X, 0xc);
        }
        /* the type */
        slw(TEXT_Y, lw(Y) + 6);
        slw(COLUMN, lw(X) + 0x18);
        unit = li(UNIT);
        uint8_t type = data_byte(unit_field(unit, UNIT_TYPE));
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        type = data_byte(unit_field(unit, UNIT_TYPE));
        draw_tiny(lea(TEXT), is_ship(type) ? lw(COLUMN) : (uint16_t)(lw(COLUMN) + 0x56), lw(TEXT_Y), 0x61);
        /* where it is */
        slw(TILE_X, data_byte(unit_field(unit, UNIT_X)));
        slw(TILE_Y, data_byte(unit_field(unit, UNIT_Y)));
        text_clear(lea(TEXT));
        CF(text_append_tile_location, lea(TEXT), lw(TILE_X), lw(TILE_Y), data_byte(unit_field(unit, UNIT_NATION)) & 0xf, 0);
        CF(tiny_text_draw_centered, lea(TEXT), SS, (uint16_t)(lw(X) + 0xa0), 0x50, lw(TEXT_Y), 0x61);
        /* where it is going */
        slw(COLUMN, lw(X) + 0xf0);
        uint8_t orders = data_byte(unit_field(unit, UNIT_ORDERS));
        int shown = 1;
        if (orders == ORDERS_GO_TO || orders == ORDERS_AI_GO_TO || orders == ORDERS_TRADE_ROUTE) {
            slw(TILE_X, data_byte(unit_field(unit, UNIT_GOTO_X)));
            slw(TILE_Y, data_byte(unit_field(unit, UNIT_GOTO_Y)));
            text_clear(lea(TEXT));
            CF(text_append_tile_location, lea(TEXT), lw(TILE_X), lw(TILE_Y), nation, 1);
        } else if (!CF(map_is_inner_tile, lw(TILE_X), lw(TILE_Y))) {
            text_clear(lea(TEXT));
            uint8_t place = (uint8_t)(nation - lb(TILE_X));
            if (place == 0x18 || place == 0x1c)
                CF(crt_strcpy, lea(TEXT), (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME));
            else if (place == 0xc || place == 0x10)
                append_table_string(lea(TEXT), data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        } else {
            shown = 0;
        }
        if (shown)
            CF(tiny_text_draw_centered, lea(TEXT), SS, lw(COLUMN), 0x4c, lw(TEXT_Y), 0x61);
        lw_add(Y, 0x14);
        lw_add(ROWS, 1);
        if (li(ROWS) < 7)
            continue;
        report_finish();
        CF(report_naval_title, nation);
        slw(X, 2);
        slw(Y, 0x2a);
        slw(ROWS, 0);
        slw(PAGED, 1);
    }
    if (lw(ROWS) || !lw(PAGED))
        report_finish();
    SI = POP();
    frame_leave();
}
