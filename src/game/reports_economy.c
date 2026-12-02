/* The economic adviser's report (overlay 05): the nation's trade in Europe by goods (the tons sold
 * less bought, the gold they brought, the prices), then the goods in each colony, a page of 17
 * colonies at a time over a grid (report_economic_colony_goods_title). The pages wait for the
 * player (LIFTED_FAR_UNCHECKED); the grid's title is checked. */
#include "reports.h"
#include "helpers.h"

static void vertical_line(uint16_t x, uint16_t top, uint16_t bottom, uint16_t colour)
{
    AX = x;
    DX = top;
    BX = bottom;
    call_far_function_popping(surface_draw_vertical_line, 5, colour, SURFACE_ARGS(SCREEN_SURFACE));
}

static void horizontal_line(uint16_t left, uint16_t right, uint16_t y, uint16_t colour)
{
    AX = left;
    DX = right;
    BX = y;
    call_far_function_popping(surface_draw_horizontal_line, 5, colour, SURFACE_ARGS(SCREEN_SURFACE));
}

/* The tiny font's width of a text, less 1. */
static uint16_t text_width_less_1(uint16_t text)
{
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = 0;
    return (uint16_t)(call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment) - 1);
}

/* The title, the 16 goods' icons over the columns, the grid's lines. */
LIFTED_FAR(report_economic_colony_goods_title) /* void (int nation) */
{
    enum { X = 0x02, Y = 0x04, I = 0x06 };
    frame_enter(6);
    CF(european_nation_select, frame_arg(0));
    CF(report_load_background, 5);
    draw_table_string_centred(data_word(LABEL_ECONOMIC_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    draw_table_string_centred(data_word(LABEL_CARGO_IN_PORT), 0, 0x140, (uint16_t)(tiny_font_height() + 6), 0x91);
    set_local_word(X, 0x5a);
    set_local_word(Y, 0x19);
    vertical_line(0x57, 0x19, 0xb2, 0x77);
    for (set_local_word(I, 0); local_int(I) < 0x10; local_word_add(I, 1)) {
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(local_word(I) + 0x17), local_int(X), (int16_t)(local_word(Y) + 2));
        local_word_add(X, 0xe);
        vertical_line((uint16_t)(local_word(X) - 3), 0x19, 0xb2, 0x77);
    }
    for (set_local_word(I, 0); local_int(I) < 0x12; local_word_add(I, 1))
        horizontal_line(2, 0x137, (uint16_t)(local_word(I) * 8 + 0x2a), 0x77);
    frame_leave();
}

/* The goods stored in each of the nation's colonies (amounts of 1000 and more in K, in yellow;
 * 100 and more in white, the others in grey, none in black). */
LIFTED_FAR_UNCHECKED(report_economic_colony_goods) /* void (int nation) */
{
    enum {
        TEXT = 0x50, PAGED = 0x52, AMOUNT = 0x54, X = 0x56, Y = 0x58, TEXT_X = 0x5a, C = 0x5c,
        CARGO = 0x60, CARGO_X = 0x62, ROWS = 0x64, COLOUR = 0x66,
    };
    frame_enter(0x66);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    CF(report_economic_colony_goods_title, nation);
    set_local_word(X, 2);
    set_local_word(Y, 0x2a);
    set_local_word(PAGED, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(C, 0); local_int(C) < (int16_t)data_word(COLONY_COUNT); local_word_add(C, 1)) {
        CF(colony_select, local_word(C));
        uint16_t record = data_word(SELECTED_COLONY_RECORD);
        if (data_byte((uint16_t)(record + COLONY_NATION)) != (uint8_t)nation)
            continue;
        CF(tiny_text_draw_colored, (uint16_t)(record + COLONY_NAME), DS, local_word(X), (uint16_t)(local_word(Y) + 2), 0x92);
        set_local_word(CARGO_X, 0x55);
        for (set_local_word(CARGO, 0); local_int(CARGO) < 0x10; local_word_add(CARGO, 1)) {
            set_local_word(AMOUNT, data_word((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + 2 * local_word(CARGO))));
            CF(crt_itoa, local_word(AMOUNT), local_address(TEXT), 10);
            int16_t amount = local_int(AMOUNT);
            set_local_word(COLOUR, 0);
            if (amount)
                set_local_word(COLOUR, 0x61);
            if (amount >= 100)
                set_local_word(COLOUR, 0x92);
            set_local_word(TEXT_X, local_word(CARGO_X));
            if (amount < 1000)
                set_local_word(TEXT_X, local_word(CARGO_X) + 4);
            if (amount < 100)
                local_word_add(TEXT_X, 4);
            if (amount < 10)
                local_word_add(TEXT_X, 4);
            if (amount >= 1000) {
                CF(crt_itoa, (uint16_t)(amount / 1000), local_address(TEXT), 10);
                append_space(local_address(TEXT));
                append_table_string(local_address(TEXT), data_word(LABEL_THOUSANDS));
                set_local_word(COLOUR, 0xe);
                local_word_add(TEXT_X, 4);
            }
            draw_tiny(local_address(TEXT), local_word(TEXT_X), (uint16_t)(local_word(Y) + 2), local_word(COLOUR));
            local_word_add(CARGO_X, 0xe);
        }
        local_word_add(Y, 8);
        local_word_add(ROWS, 1);
        if (local_int(ROWS) < 0x11)
            continue;
        report_finish();
        CF(report_economic_colony_goods_title, nation);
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

/* A long amount (made positive) in K from 10000 on, then `suffix_end` (a DS string or 0). */
static void long_amount_text(uint16_t text, uint16_t value, uint16_t suffix, uint16_t suffix_end)
{
    text_clear(suffix);
    int32_t amount = (int32_t)(RW(SS, value) | (uint32_t)RW(SS, (uint16_t)(value + 2)) << 16);
    if (amount >= 10000) {
        call_far_function_popping(crt_long_divide_assign, 3, value, 0x3e8, 0);
        append_table_string(suffix, data_word(LABEL_THOUSANDS));
    }
    text_clear(text);
    CF(text_append_long_number, text, SS, RW(SS, value), RW(SS, (uint16_t)(value + 2)));
    CF(crt_strcat, text, suffix);
    if (suffix_end)
        CF(crt_strcat, text, suffix_end);
}

/* A long of the nation's record (per cargo) into the local, made positive: the colour (2, 4 if
 * negative). */
static uint16_t load_signed_long(uint16_t local, uint16_t field, uint16_t nation, uint16_t cargo)
{
    uint16_t address = (uint16_t)(EUROPEAN_NATIONS + ((uint16_t)(nation * 0x4f) + cargo) * 4 + field);
    uint16_t low = data_word(address), high = data_word((uint16_t)(address + 2));
    WW(SS, local, low);
    WW(SS, (uint16_t)(local + 2), high);
    if (!((int16_t)high < 0))
        return 2;
    uint32_t negated = (uint32_t)-(int32_t)(low | (uint32_t)high << 16);
    WW(SS, local, (uint16_t)negated);
    WW(SS, (uint16_t)(local + 2), (uint16_t)(negated >> 16));
    return 4;
}

/* The nation's trade by goods: the tons sold less bought and the gold they brought (red when
 * negative), the bid and ask prices; then the goods in the colonies. */
LIFTED_FAR_UNCHECKED(report_economic_advisor) /* void (int nation) */
{
    enum {
        VALUE = 0x04, TEXT = 0x54, X = 0x58, Y = 0x5a, SUFFIX = 0x82, CARGO = 0x84, COLUMN = 0x86,
        HEADER_Y = 0x88, COLOUR = 0x8a, WIDTH = 0x8c,
    };
    frame_enter(0x8c);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    CF(european_nation_select, nation);
    CF(report_load_background, 5);
    draw_table_string_centred(data_word(LABEL_ECONOMIC_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    draw_table_string_centred(data_word(LABEL_EUROPEAN_TRADE), 0, 0x140, (uint16_t)(tiny_font_height() + 6), 0x91);
    vertical_line(0x43, 0x19, 0xa1, 0x77);
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_GOODS_UNITS));
    set_local_word(Y, 0x19);
    set_local_word(HEADER_Y, 0x19);
    draw_tiny(local_address(TEXT), 0x4c, 0x19, 0x92);
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_GOLD));
    set_local_word(WIDTH, text_width_less_1(local_address(TEXT)));
    draw_tiny(local_address(TEXT), (uint16_t)(0x90 - local_word(WIDTH)), 0x19, 0x92);
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_BID_PRICE));
    set_local_word(X, 0xaa);
    draw_tiny(local_address(TEXT), 0xaa, 0x19, 0x92);
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_ASK_PRICE));
    set_local_word(COLUMN, 0xdc);
    draw_tiny(local_address(TEXT), 0xdc, 0x19, 0x92);
    for (set_local_word(CARGO, 0); local_int(CARGO) < 0x11; local_word_add(CARGO, 1))
        horizontal_line(2, 0x138, (uint16_t)(local_word(CARGO) * 8 + 0x21), 0x77);
    set_local_word(X, 2);
    set_local_word(Y, 0x21);
    for (set_local_word(CARGO, 0); local_int(CARGO) < 0x10; local_word_add(CARGO, 1)) {
        uint16_t cargo = local_word(CARGO);
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
        draw_tiny(local_address(TEXT), local_word(X), (uint16_t)(local_word(Y) + 2), 0x92);
        set_local_word(COLUMN, 0x46);
        /* the tons */
        set_local_word(COLOUR, load_signed_long(local_address(VALUE), EUROPEAN_NATION_TRADE_VOLUME, nation, cargo));
        long_amount_text(local_address(TEXT), local_address(VALUE), local_address(SUFFIX), 0);
        local_word_add(COLOUR, 8);
        set_local_word(WIDTH, text_width_less_1(local_address(TEXT)));
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) - local_word(WIDTH) + 0x15), (uint16_t)(local_word(Y) + 2), local_word(COLOUR));
        /* the gold */
        set_local_word(COLOUR, load_signed_long(local_address(VALUE), EUROPEAN_NATION_TRADE_GOLD, nation, cargo));
        long_amount_text(local_address(TEXT), local_address(VALUE), local_address(SUFFIX), REPORT_DOLLAR);
        local_word_add(COLOUR, 8);
        uint16_t text_y = (uint16_t)(local_word(Y) + 2);
        SI = text_y;
        set_local_word(WIDTH, text_width_less_1(local_address(TEXT)));
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) - local_word(WIDTH) + 0x4a), text_y, local_word(COLOUR));
        /* the prices */
        text_clear(local_address(TEXT));
        int16_t price = (int16_t)CF(european_market_sell_price, cargo);
        CF(text_append_gold, local_address(TEXT), SS, (uint16_t)price, price < 0 ? 0xffff : 0);
        set_local_word(COLOUR, 0x61);
        set_local_word(WIDTH, text_width_less_1(local_address(TEXT)));
        local_word_add(COLUMN, 0x64);
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) - local_word(WIDTH) + 0x1d), text_y, 0x61);
        text_clear(local_address(TEXT));
        price = (int16_t)CF(european_market_buy_price, cargo);
        CF(text_append_gold, local_address(TEXT), SS, (uint16_t)price, price < 0 ? 0xffff : 0);
        set_local_word(WIDTH, text_width_less_1(local_address(TEXT)));
        local_word_add(COLUMN, 0x32);
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) - local_word(WIDTH) + 0x1e), text_y, 0x61);
        local_word_add(Y, 8);
    }
    report_finish();
    CF(report_economic_colony_goods, nation);
    SI = POP();
    frame_leave();
}
