/* The colony adviser's report (overlay 05): each of the nation's colonies drawn with its
 * garrison (the armed land units on its tile), then with its liberty (the Sons of Liberty, the
 * printing press or newspaper, the bells made, the elder statesmen), 9 colonies to a page. The
 * pages wait for the player (LIFTED_FAR_UNCHECKED); the titles are checked (reports.c). */
#include "reports.h"
#include "helpers.h"

/* The selected colony drawn at x + 2, y (colony_draw), its name to the right. */
static uint16_t draw_colony_and_name(uint16_t x, uint16_t y)
{
    c_colony_draw(data_word(SELECTED_COLONY), (uint16_t)(x + 2), y, 0, 1, 0x64, surface_record(DS, SCREEN_SURFACE));
    uint16_t text_y = (uint16_t)(y + 7);
    c_tiny_text_draw_colored(far_pointer(DS, (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME)), (uint16_t)(x + 0x17), text_y, 0x92);
    return text_y;
}

/* The armed land units in each colony, spread over the line (sorted, strongest first). */
NATIVE_FAR_UNCHECKED void report_colony_garrisons_native(uint16_t nation)
{
    enum {
        TOTAL = 0x02, PAGED = 0x54, FIRST = 0x56, SPACING = 0x58, X = 0x5a, Y = 0x5e, C = 0x60,
        UNIT_X = 0x62, UNIT = 0x64, ROWS = 0x68,
    };
    frame_enter(0x68);
    c_european_nation_select(nation);
    set_local_word(X, 2);
    set_local_word(Y, 0x14);
    c_report_colony_garrisons_title();
    set_local_word(PAGED, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(C, 0); local_int(C) < (int16_t)data_word(COLONY_COUNT); local_word_add(C, 1)) {
        c_colony_select(local_word(C));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        draw_colony_and_name(local_word(X), local_word(Y));
        set_local_word(UNIT_X, 0x6e);
        set_local_word(FIRST, c_unit_stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
        set_local_word(TOTAL, c_unit_stack_total(local_word(FIRST), STACK_ARMED_LAND_UNITS));
        c_unit_stack_sort(local_word(FIRST), 1);
        set_local_word(FIRST, c_unit_first_on_tile(local_int(FIRST)));
        if (local_int(TOTAL) <= 0)
            local_word_add(TOTAL, 1);
        set_local_word(SPACING, c_clamp((uint16_t)(0xd2 / local_int(TOTAL)), 1, 0x12));
        for (set_local_word(UNIT, local_word(FIRST)); local_int(UNIT) >= 0; set_local_word(UNIT, c_unit_next_on_tile(local_int(UNIT)))) {
            uint8_t type = data_byte(unit_field(local_int(UNIT), UNIT_TYPE));
            if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ATTACK)) < 1)
                continue;
            if (type >= CARAVEL && type <= MAN_O_WAR)
                continue;
            if (local_int(UNIT_X) > 0x12c)
                continue;
            c_unit_draw(local_word(UNIT), 0, local_word(UNIT_X), 0x64, 0xffff, local_word(Y));
            local_word_add(UNIT_X, local_word(SPACING));
        }
        local_word_add(Y, 0x11);
        local_word_add(ROWS, 1);
        if (local_int(ROWS) < 9)
            continue;
        report_finish();
        c_report_colony_garrisons_title();
        set_local_word(X, 2);
        set_local_word(Y, 0x14);
        set_local_word(ROWS, 0);
        set_local_word(PAGED, 1);
    }
    if (local_word(ROWS) || !local_word(PAGED))
        report_finish();
    c_report_colony_liberty(nation);
    frame_leave();
}

/* Each colony's Sons of Liberty (percent), its printing press or newspaper, the bells it makes
 * and its elder statesmen. */
NATIVE_FAR_UNCHECKED void report_colony_liberty_native(uint16_t nation)
{
    enum {
        TEXT = 0x50, PAGED = 0x52, I = 0x54, X = 0x56, Y = 0x58, ICON = 0x5a, C = 0x5c, JOB = 0x5e,
        COLUMN = 0x60, TEXT_Y = 0x64, ROWS = 0x66,
    };
    frame_enter(0x66);
    PUSH(SI);
    c_european_nation_select(nation);
    set_local_word(X, 2);
    set_local_word(Y, 0x14);
    c_report_colony_liberty_title();
    set_local_word(PAGED, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(C, 0); local_int(C) < (int16_t)data_word(COLONY_COUNT); local_word_add(C, 1)) {
        c_colony_select(local_word(C));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        c_selected_colony_compute_native_claims();
        c_selected_colony_update();
        c_selected_colony_compute_production();
        uint16_t text_y = draw_colony_and_name(local_word(X), local_word(Y));
        set_local_word(TEXT_Y, text_y);
        /* the Sons of Liberty */
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x7c, 0x6e, (int16_t)(local_word(Y) + 2));
        set_local_word(COLUMN, icon_width(0x7c) + 0x70);
        text_clear(local_address(TEXT));
        append_number(local_address(TEXT), c_selected_colony_liberty_percent());
        c_text_append_percent(local_address(TEXT));
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) + 3), text_y, 0x92);
        /* the press */
        set_local_word(COLUMN, 0x96);
        text_clear(local_address(TEXT));
        if (c_current_colony_has_building(NEWSPAPER))
            append_table_string(local_address(TEXT), data_word((uint16_t)(BUILDINGS + NEWSPAPER * BUILDING_SIZE + BUILDING_NAME)));
        else if (c_current_colony_has_building(PRINTING_PRESS))
            append_table_string(local_address(TEXT), data_word(LABEL_PRESS));
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) + 3), (uint16_t)(local_word(Y) + 7), 0x92);
        text_y = (uint16_t)(local_word(Y) + 7);
        /* the bells */
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x3f, 0xd2, (int16_t)(local_word(Y) + 2));
        set_local_word(COLUMN, icon_width(0x3f) + 0xd4);
        text_clear(local_address(TEXT));
        append_number(local_address(TEXT), data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_BELLS)));
        draw_tiny(local_address(TEXT), (uint16_t)(local_word(COLUMN) + 3), text_y, 0x92);
        /* the statesmen */
        set_local_word(COLUMN, 0xfa);
        for (set_local_word(I, 0); local_int(I) < (int8_t)selected_colony_byte(COLONY_POPULATION); local_word_add(I, 1)) {
            set_local_word(JOB, c_selected_colony_colonist_job(local_word(I)));
            if (local_word(JOB) != ELDER_STATESMAN)
                continue;
            set_local_word(ICON, c_selected_colony_colonist_icon(local_word(I)));
            c_icon_draw_with_shadow(local_word(ICON), local_word(COLUMN), (uint16_t)(local_word(Y) + 1), 7);
            local_word_add(COLUMN, 0xc);
        }
        local_word_add(Y, 0x11);
        local_word_add(ROWS, 1);
        if (local_int(ROWS) < 9)
            continue;
        report_finish();
        c_report_colony_liberty_title();
        set_local_word(X, 2);
        set_local_word(Y, 0x14);
        set_local_word(ROWS, 0);
        set_local_word(PAGED, 1);
    }
    if (local_word(ROWS) || !local_word(PAGED))
        report_finish();
    SI = POP();
    frame_leave();
}
