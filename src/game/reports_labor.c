/* The labor adviser's report (overlay 05): the nation's colonists by specialty, and where those of
 * one specialty are. Both wait for the player (LIFTED_FAR_UNCHECKED). */
#include "reports.h"

static uint16_t job_expert_name(int16_t specialty)
{
    return data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_EXPERT_NAME));
}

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
static uint16_t array_word(uint16_t array, uint16_t i) { return RW(SS, (uint16_t)(lea(array) + 2 * i)); }
static void set_array_word(uint16_t array, uint16_t i, uint16_t value) { WW(SS, (uint16_t)(lea(array) + 2 * i), value); }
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
    slw(OFF_MAP, 0);
    slw(ON_MAP, 0);
    slw(IN_COLONIES, 0);
    CF(crt_memset, lea(PER_COLONY), 0, 0x60);
    slw(WANTED, specialty == FREE_COLONIST ? NO_SPECIALTY : specialty);
    for (slw(C, 0); li(C) < (int16_t)data_word(COLONY_COUNT); lw_add(C, 1)) {
        CF(colony_select, lw(C));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        for (slw(I, 0); li(I) < (int8_t)selected_colony_byte(COLONY_POPULATION); lw_add(I, 1)) {
            slw(SPECIALTY, CF(selected_colony_colonist_specialty, lw(I)));
            if (lw(SPECIALTY) == lw(WANTED)) {
                lw_add(IN_COLONIES, 1);
                array_increment(PER_COLONY, lw(C));
            }
        }
    }
    for (slw(UNIT, 0); li(UNIT) < (int16_t)data_word(UNIT_COUNT); lw_add(UNIT, 1)) {
        int16_t unit = li(UNIT);
        if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation || !CF(unit_can_join_colony, U(unit)))
            continue;
        slw(SPECIALTY, (int8_t)data_byte(unit_field(unit, UNIT_SPECIALTY)));
        if (lw(SPECIALTY) != lw(WANTED))
            continue;
        if (!CF(map_is_inner_tile, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y)))) {
            lw_add(OFF_MAP, 1);
            continue;
        }
        slw(COLONY, CF(colony_at, data_byte(unit_field(unit, UNIT_X)), data_byte(unit_field(unit, UNIT_Y))));
        if (li(COLONY) >= 0) {
            lw_add(IN_COLONIES, 1);
            array_increment(PER_COLONY, lw(COLONY));
        } else {
            lw_add(ON_MAP, 1);
        }
    }
    CF(report_load_background, 4);
    draw_table_string_centred(data_word(LABEL_LABOR_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    slw(TOP, tiny_font_height() + 6);
    text_clear(lea(TEXT));
    CF(text_append_open_parenthesis, lea(TEXT));
    append_table_string(lea(TEXT), job_expert_name((int16_t)specialty));
    CF(text_append_close_parenthesis, lea(TEXT));
    CF(tiny_text_draw_centered, lea(TEXT), SS, 0, 0x140, lw(TOP), 0x91);
    draw_specialty_icon(specialty, 2, 0x18);
    text_clear(lea(TEXT));
    append_table_string(lea(TEXT), job_expert_name((int16_t)specialty));
    append_colon(lea(TEXT));
    append_number(lea(TEXT), frame_arg(2));
    draw_tiny(lea(TEXT), 0xe, 0x1e, 0x92);
    /* the three places */
    slw(LEFT, 0xa0);
    slw(TOP, 0x19);
    slw(Y, 0x19);
    for (slw(C, 0); li(C) < 3; lw_add(C, 1)) {
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), data_word((uint16_t)(LABEL_OFF_MAPBOARD + 2 * lw(C))));
        append_colon(lea(TEXT));
        draw_tiny(lea(TEXT), lw(LEFT), lw(Y), 0x92);
        slw(X, lw(LEFT) + 0x5f);
        text_clear(lea(TEXT));
        append_number(lea(TEXT), lw(place_counts[lw(C)]));
        draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
        lw_add(Y, tiny_font_height() + 1);
    }
    /* the colonies */
    slw(LEFT, 2);
    slw(X, 2);
    lw_add(TOP, 0x28);
    slw(Y, lw(TOP));
    slw(COLUMN, 0);
    slw(ROWS, 0);
    for (slw(C, 0); li(C) < (int16_t)data_word(COLONY_COUNT); lw_add(C, 1)) {
        CF(colony_select, lw(C));
        if (!array_word(PER_COLONY, lw(C)))
            continue;
        CF(crt_strcpy, lea(TEXT), (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME));
        append_colon(lea(TEXT));
        append_number(lea(TEXT), array_word(PER_COLONY, lw(C)));
        draw_tiny(lea(TEXT), lw(X), lw(Y), 0x61);
        lw_add(X, 0x69);
        lw_add(COLUMN, 1);
        if (li(COLUMN) >= 3) {
            slw(COLUMN, 0);
            lw_add(Y, 9);
            slw(X, lw(LEFT));
            lw_add(ROWS, 1);
            if (lw(ROWS) == 10)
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
        slw(LEFT, 2);
        slw(TOP, 0x19);
        CF(crt_memset, lea(COUNTS), 0, 0x3a);
        for (slw(J, 0); li(J) < 0x1d; lw_add(J, 1)) {
            set_array_word(LEFTS, lw(J), 0x140);
            set_array_word(TOPS, lw(J), 0xc8);
        }
        for (slw(J, 0); li(J) < (int16_t)data_word(COLONY_COUNT); lw_add(J, 1)) {
            CF(colony_select, lw(J));
            if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
                continue;
            for (slw(I, 0); li(I) < (int8_t)selected_colony_byte(COLONY_POPULATION); lw_add(I, 1)) {
                slw(SPECIALTY, CF(selected_colony_colonist_specialty, lw(I)));
                array_increment(COUNTS, lw(SPECIALTY));
            }
        }
        for (slw(SHOWN, 0); li(SHOWN) < (int16_t)data_word(UNIT_COUNT); lw_add(SHOWN, 1)) {
            int16_t unit = li(SHOWN);
            if ((data_byte(unit_field(unit, UNIT_NATION)) & 0xf) != (uint8_t)nation || !CF(unit_can_join_colony, U(unit)))
                continue;
            array_increment(COUNTS, (uint16_t)(int8_t)data_byte(unit_field(unit, UNIT_SPECIALTY)));
        }
        set_array_word(COUNTS, FREE_COLONIST,
                       (uint16_t)(array_word(COUNTS, FREE_COLONIST) + array_word(COUNTS, NO_SPECIALTY)));
        slw(Y, lw(TOP));
        slw(X, lw(LEFT));
        slw(WIDTH, 0x69);
        slw(HEIGHT, 0x12);
        slw(ROW, 0);
        slw(COLUMN, 0);
        for (slw(J, 0); li(J) < 0x1d; lw_add(J, 1)) {
            slw(SHOWN, lw(J));
            if (lw(J) == FREE_COLONIST || lw(J) == VETERAN_DRAGOON || lw(J) == EXPERT_TEACHER)
                continue;
            if (lw(J) == NO_SPECIALTY)
                slw(SHOWN, FREE_COLONIST);
            uint16_t s = lw(SHOWN);
            set_array_word(TOPS, s, lw(Y));
            set_array_word(LEFTS, s, lw(X));
            DI = lw(X);
            draw_specialty_icon(s, lw(X), (uint16_t)(lw(Y) - 1));
            text_clear(lea(TEXT));
            append_table_string(lea(TEXT), job_expert_name((int16_t)s));
            FarPointer font = data_far_pointer(TINY_FONT);
            AX = 0;
            slw(TEXT_WIDTH, call_far_function_popping(font_text_width, 4, lea(TEXT), SS, font.offset, font.segment) - 1);
            slw(TEXT_Y, lw(Y) + 1);
            draw_tiny(lea(TEXT), (uint16_t)(DI + 0xc), lw(TEXT_Y), 0x92);
            slw(NUMBER_Y, tiny_font_height() + lw(TEXT_Y) + 1);
            text_clear(lea(TEXT));
            append_number(lea(TEXT), array_word(COUNTS, s));
            slw(NUMBER_X, DI + 0x27);
            draw_tiny(lea(TEXT), lw(NUMBER_X), lw(NUMBER_Y), 0x61);
            lw_add(Y, lw(HEIGHT));
            int16_t limit = li(COLUMN) == 0 ? 8 : 9;
            lw_add(ROW, 1);
            if (limit > li(ROW) || li(COLUMN) >= 2)
                continue;
            slw(ROW, 0);
            lw_add(COLUMN, 1);
            slw(Y, lw(TOP));
            DI = (uint16_t)(DI + lw(WIDTH));
            slw(X, DI);
        }
        report_finish();
        slw(KEY, AX);
        if (lw(KEY))
            break;
        slw(SHOWN, 0xffff);
        if ((int16_t)data_word(MOUSE_X) < 0x11e || (int16_t)data_word(MOUSE_Y) < 0xb8)
            for (slw(J, 0); li(J) < 0x1d; lw_add(J, 1))
                if (CF(mouse_in_rectangle, array_word(LEFTS, lw(J)), array_word(TOPS, lw(J)), lw(WIDTH), lw(HEIGHT)))
                    slw(SHOWN, lw(J));
        if (li(SHOWN) < 0)
            break;
        CF(report_labor_specialty_detail, nation, lw(SHOWN), array_word(COUNTS, lw(SHOWN)));
    }
    SI = POP();
    DI = POP();
    frame_leave();
}
