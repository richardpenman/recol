/* The labor adviser's report (overlay 05): the nation's colonists by specialty, and where those of
 * one specialty are. Both wait for the player (LIFTED_FAR_UNCHECKED). */
#include "reports.h"
#include "helpers.h"

/* The specialty's icon (specialty_icon) with a shadow at x, y. */
static void draw_specialty_icon(uint16_t specialty, uint16_t x, uint16_t y)
{
    AX = specialty;
    CF0(specialty_icon);
    DX = x;
    BX = y;
    call_far_function_popping(icon_draw_with_shadow, 1, 3);
}

/* A word of an array local, and adding 1 to it. */
static uint16_t array_word(uint16_t array, uint16_t i) { return RW(SS, (uint16_t)(local_address(array) + 2 * i)); }
static void set_array_word(uint16_t array, uint16_t i, uint16_t value) { WW(SS, (uint16_t)(local_address(array) + 2 * i), value); }
static void array_increment(uint16_t array, uint16_t i) { set_array_word(array, i, (uint16_t)(array_word(array, i) + 1)); }

/* Where the nation's colonists of a specialty are: in Europe (off the map), on the map outside
 * the colonies, in the colonies (each, 3 to a line, 10 lines at most). */
LIFTED_FAR_UNCHECKED(report_labor_specialty_detail) /* void (int nation, int specialty, int count) */
{
    enum {
        OFF_MAP = 0x02, TEXT = 0x52, COLUMN = 0x54, I = 0x56, SPECIALTY = 0x58, WANTED = 0x5a,
        LEFT = 0x5c, ON_MAP = 0x5e, TOP = 0x60, ROWS = 0x62, C = 0x64, IN_COLONIES = 0x66, X = 0x68,
        Y = 0x6a, UNIT = 0x6c, PER_COLONY = 0xcc, COLONY = 0xce,
    };
    static const uint16_t place_counts[3] = {OFF_MAP, ON_MAP, IN_COLONIES};
    frame_enter(0xce);
    PUSH(SI);
    uint16_t nation = frame_arg(0), specialty = frame_arg(1);
    set_local_word(OFF_MAP, 0);
    set_local_word(ON_MAP, 0);
    set_local_word(IN_COLONIES, 0);
    CF(crt_memset, local_address(PER_COLONY), 0, 0x60);
    set_local_word(WANTED, specialty == FREE_COLONIST ? NO_SPECIALTY : specialty);
    for (set_local_word(C, 0); local_int(C) < (int16_t)data_word(COLONY_COUNT); local_word_add(C, 1)) {
        CF(colony_select, local_word(C));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        for (set_local_word(I, 0); local_int(I) < (int8_t)selected_colony_byte(COLONY_POPULATION); local_word_add(I, 1)) {
            set_local_word(SPECIALTY, CF(selected_colony_colonist_specialty, local_word(I)));
            if (local_word(SPECIALTY) == local_word(WANTED)) {
                local_word_add(IN_COLONIES, 1);
                array_increment(PER_COLONY, local_word(C));
            }
        }
    }
    for (set_local_word(UNIT, 0); local_int(UNIT) < (int16_t)data_word(UNIT_COUNT); local_word_add(UNIT, 1)) {
        int16_t unit = local_int(UNIT);
        if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation || !CF(unit_can_join_colony, U(unit)))
            continue;
        set_local_word(SPECIALTY, (int8_t)data_byte(unit_field(unit, UNIT_SPECIALTY)));
        if (local_word(SPECIALTY) != local_word(WANTED))
            continue;
        if (!CF(map_is_inner_tile, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y)))) {
            local_word_add(OFF_MAP, 1);
            continue;
        }
        set_local_word(COLONY, CF(colony_at, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y))));
        if (local_int(COLONY) >= 0) {
            local_word_add(IN_COLONIES, 1);
            array_increment(PER_COLONY, local_word(COLONY));
        } else {
            local_word_add(ON_MAP, 1);
        }
    }
    CF(report_load_background, 4);
    draw_table_string_centred(data_word(LABEL_LABOR_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    set_local_word(TOP, tiny_font_height() + 6);
    text_clear(local_address(TEXT));
    CF(text_append_open_parenthesis, local_address(TEXT));
    append_table_string(local_address(TEXT), job_expert_name((int16_t)specialty));
    CF(text_append_close_parenthesis, local_address(TEXT));
    CF(tiny_text_draw_centered, local_address(TEXT), SS, 0, 0x140, local_word(TOP), 0x91);
    draw_specialty_icon(specialty, 2, 0x18);
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), job_expert_name((int16_t)specialty));
    append_colon(local_address(TEXT));
    append_number(local_address(TEXT), frame_arg(2));
    draw_tiny(local_address(TEXT), 0xe, 0x1e, 0x92);
    /* the three places */
    set_local_word(LEFT, 0xa0);
    set_local_word(TOP, 0x19);
    set_local_word(Y, 0x19);
    for (set_local_word(C, 0); local_int(C) < 3; local_word_add(C, 1)) {
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word((uint16_t)(LABEL_OFF_MAPBOARD + 2 * local_word(C))));
        append_colon(local_address(TEXT));
        draw_tiny(local_address(TEXT), local_word(LEFT), local_word(Y), 0x92);
        set_local_word(X, local_word(LEFT) + 0x5f);
        text_clear(local_address(TEXT));
        append_number(local_address(TEXT), local_word(place_counts[local_word(C)]));
        draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
        local_word_add(Y, tiny_font_height() + 1);
    }
    /* the colonies */
    set_local_word(LEFT, 2);
    set_local_word(X, 2);
    local_word_add(TOP, 0x28);
    set_local_word(Y, local_word(TOP));
    set_local_word(COLUMN, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(C, 0); local_int(C) < (int16_t)data_word(COLONY_COUNT); local_word_add(C, 1)) {
        CF(colony_select, local_word(C));
        if (!array_word(PER_COLONY, local_word(C)))
            continue;
        CF(crt_strcpy, local_address(TEXT), (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME));
        append_colon(local_address(TEXT));
        append_number(local_address(TEXT), array_word(PER_COLONY, local_word(C)));
        draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x61);
        local_word_add(X, 0x69);
        local_word_add(COLUMN, 1);
        if (local_int(COLUMN) >= 3) {
            set_local_word(COLUMN, 0);
            local_word_add(Y, 9);
            set_local_word(X, local_word(LEFT));
            local_word_add(ROWS, 1);
            if (local_word(ROWS) == 10)
                break;
        }
    }
    report_finish();
    SI = POP();
    frame_leave();
}

/* The nation's colonists by specialty (in the colonies and those that could join one; free
 * colonists with those without a specialty), in three columns; a click on one shows where they
 * are (report_labor_specialty_detail), then the report again. */
LIFTED_FAR_UNCHECKED(report_labor_advisor) /* void (int nation) */
{
    enum {
        LEFTS = 0x3a, TEXT = 0x8a, COUNTS = 0xc4, TOPS = 0xfe, KEY = 0x100, ROW = 0x102, I = 0x104,
        LEFT = 0x106, TOP = 0x108, COLUMN = 0x10a, NUMBER_X = 0x10c, J = 0x10e, NUMBER_Y = 0x110,
        WIDTH = 0x112, SPECIALTY = 0x114, HEIGHT = 0x116, X = 0x118, SHOWN = 0x11a, Y = 0x11c,
        TEXT_WIDTH = 0x11e, TEXT_Y = 0x120,
    };
    frame_enter(0x120);
    PUSH(DI);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    for (;;) {
        CF(european_nation_select, nation);
        CF(report_load_background, 4);
        draw_table_string_centred(data_word(LABEL_LABOR_ADVISER_REPORT), 0, 0x140, 5, 0x90);
        draw_table_string_centred(data_word(LABEL_CLICK_TO_ZOOM), 0, 0x140, (uint16_t)(tiny_font_height() + 6), 0x91);
        set_local_word(LEFT, 2);
        set_local_word(TOP, 0x19);
        CF(crt_memset, local_address(COUNTS), 0, 0x3a);
        for (set_local_word(J, 0); local_int(J) < 0x1d; local_word_add(J, 1)) {
            set_array_word(LEFTS, local_word(J), 0x140);
            set_array_word(TOPS, local_word(J), 0xc8);
        }
        for (set_local_word(J, 0); local_int(J) < (int16_t)data_word(COLONY_COUNT); local_word_add(J, 1)) {
            CF(colony_select, local_word(J));
            if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
                continue;
            for (set_local_word(I, 0); local_int(I) < (int8_t)selected_colony_byte(COLONY_POPULATION); local_word_add(I, 1)) {
                set_local_word(SPECIALTY, CF(selected_colony_colonist_specialty, local_word(I)));
                array_increment(COUNTS, local_word(SPECIALTY));
            }
        }
        for (set_local_word(SHOWN, 0); local_int(SHOWN) < (int16_t)data_word(UNIT_COUNT); local_word_add(SHOWN, 1)) {
            int16_t unit = local_int(SHOWN);
            if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation || !CF(unit_can_join_colony, U(unit)))
                continue;
            array_increment(COUNTS, (uint16_t)(int8_t)data_byte(unit_field(unit, UNIT_SPECIALTY)));
        }
        set_array_word(COUNTS, FREE_COLONIST,
                       (uint16_t)(array_word(COUNTS, FREE_COLONIST) + array_word(COUNTS, NO_SPECIALTY)));
        set_local_word(Y, local_word(TOP));
        set_local_word(X, local_word(LEFT));
        set_local_word(WIDTH, 0x69);
        set_local_word(HEIGHT, 0x12);
        set_local_word(ROW, 0);
        set_local_word(COLUMN, 0);
        for (set_local_word(J, 0); local_int(J) < 0x1d; local_word_add(J, 1)) {
            set_local_word(SHOWN, local_word(J));
            if (local_word(J) == FREE_COLONIST || local_word(J) == VETERAN_DRAGOON || local_word(J) == EXPERT_TEACHER)
                continue;
            if (local_word(J) == NO_SPECIALTY)
                set_local_word(SHOWN, FREE_COLONIST);
            uint16_t s = local_word(SHOWN);
            set_array_word(TOPS, s, local_word(Y));
            set_array_word(LEFTS, s, local_word(X));
            DI = local_word(X);
            draw_specialty_icon(s, local_word(X), (uint16_t)(local_word(Y) - 1));
            text_clear(local_address(TEXT));
            append_table_string(local_address(TEXT), job_expert_name((int16_t)s));
            FarPointer font = data_far_pointer(TINY_FONT);
            AX = 0;
            set_local_word(TEXT_WIDTH, call_far_function_popping(font_text_width, 4, local_address(TEXT), SS, font.offset, font.segment) - 1);
            set_local_word(TEXT_Y, local_word(Y) + 1);
            draw_tiny(local_address(TEXT), (uint16_t)(DI + 0xc), local_word(TEXT_Y), 0x92);
            set_local_word(NUMBER_Y, tiny_font_height() + local_word(TEXT_Y) + 1);
            text_clear(local_address(TEXT));
            append_number(local_address(TEXT), array_word(COUNTS, s));
            set_local_word(NUMBER_X, DI + 0x27);
            draw_tiny(local_address(TEXT), local_word(NUMBER_X), local_word(NUMBER_Y), 0x61);
            local_word_add(Y, local_word(HEIGHT));
            int16_t limit = local_int(COLUMN) == 0 ? 8 : 9;
            local_word_add(ROW, 1);
            if (limit > local_int(ROW) || local_int(COLUMN) >= 2)
                continue;
            set_local_word(ROW, 0);
            local_word_add(COLUMN, 1);
            set_local_word(Y, local_word(TOP));
            DI = (uint16_t)(DI + local_word(WIDTH));
            set_local_word(X, DI);
        }
        report_finish();
        set_local_word(KEY, AX);
        if (local_word(KEY))
            break;
        set_local_word(SHOWN, 0xffff);
        if ((int16_t)data_word(MOUSE_X) < 0x11e || (int16_t)data_word(MOUSE_Y) < 0xb8)
            for (set_local_word(J, 0); local_int(J) < 0x1d; local_word_add(J, 1))
                if (CF(mouse_in_rectangle, array_word(LEFTS, local_word(J)), array_word(TOPS, local_word(J)), local_word(WIDTH), local_word(HEIGHT)))
                    set_local_word(SHOWN, local_word(J));
        if (local_int(SHOWN) < 0)
            break;
        CF(report_labor_specialty_detail, nation, local_word(SHOWN), array_word(COUNTS, local_word(SHOWN)));
    }
    SI = POP();
    DI = POP();
    frame_leave();
}
