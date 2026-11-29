/* The advisers' reports (overlay 05): the picture behind them, the OK button, the titles, the
 * Indian and religious advisers (F7 and F1 in the original's order of the keys: see
 * colony_screen_keys.c).
 *
 * A report is drawn on the screen surface over REPORTn.PIK (its palette set at once, the palette
 * cycling held), shown whole, and stays until a key or a click: the reports themselves wait for the
 * player (LIFTED_FAR_UNCHECKED), the parts they draw with are checked. */
#include "reports.h"

/* REPORTn.PIK on the screen surface, its palette set (or the screen filled when it is missing). */
LIFTED_FAR(report_load_background) /* void (int n) */
{
    enum { NAME = 0x50, SAVED_CYCLING = 0x52, PALETTE = 0x352 };
    frame_enter(0x352);
    CF(crt_strcpy, lea(NAME), REPORT_PICTURE_NAME);
    append_number(lea(NAME), frame_arg(0));
    if (CF(picture_load, lea(NAME), SURFACE_ARGS(SCREEN_SURFACE), 0, lea(PALETTE), SS)) {
        AX = (uint16_t)((AX & 0xff00) | 0x22);
        call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    } else {
        slw(SAVED_CYCLING, data_word(PALETTE_CYCLING));
        set_data_word(PALETTE_CYCLING, 0);
        AX = 0x98;
        DX = 0x64;
        call_far_function_popping(palette_write_range, 2, lea(PALETTE), SS);
        AX = lw(SAVED_CYCLING);
        set_data_word(PALETTE_CYCLING, AX);
    }
    frame_leave();
}

/* The OK button: x (-1: 0x91, -2: 0x11e), y (negative: 0xb8); both changed in place. */
LIFTED_FAR(report_draw_ok_button) /* void (int x, int y) */
{
    frame_enter(0);
    if ((int16_t)frame_arg(1) < 0)
        set_frame_arg(1, 0xb8);
    if (frame_arg(0) == 0xffff)
        set_frame_arg(0, 0x91);
    if (frame_arg(0) == 0xfffe)
        set_frame_arg(0, 0x11e);
    int16_t x = (int16_t)frame_arg(0), y = (int16_t)frame_arg(1);
    AX = (uint16_t)x;
    BX = (uint16_t)(x + 0x1d);
    DX = (uint16_t)y;
    call_far_function_popping(draw_rectangle_outline, 6, 0x77, (uint16_t)(y + 0xd), SURFACE_ARGS(SCREEN_SURFACE));
    set_frame_arg(1, (uint16_t)(y - ((tiny_font_height() >> 1) - 7)));
    draw_table_string_centred(data_word(LABEL_OK), (uint16_t)x, 0x1e, frame_arg(1), 0x92);
    frame_leave();
}

/* The title of the colony reports: COLONY ADVISER REPORT, and the report's own below it. */
static void colony_report_title(uint16_t label)
{
    frame_enter(2);
    CF(report_load_background, 6);
    draw_table_string_centred(data_word(LABEL_COLONY_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    draw_table_string_centred(data_word(label), 0, 0x140, (uint16_t)(tiny_font_height() + 6), 0x91);
    frame_leave();
}

LIFTED_FAR(report_colony_liberty_title) /* void (void) */
{
    colony_report_title(LABEL_SONS_OF_LIBERTY);
}

LIFTED_FAR(report_colony_garrisons_title) /* void (void) */
{
    colony_report_title(LABEL_MILITARY_GARRISONS);
}

/* ---- the Indian adviser ---- */

/* The text at x, y in the colour, over a black shadow drawn in three steps (right, below, both;
 * or below first). Returns the x after the text. */
static uint16_t draw_shadowed(uint16_t text, uint16_t x, uint16_t y, uint16_t colour, int below_first)
{
    if (below_first) {
        draw_tiny(text, x, (uint16_t)(y + 1), 0);
        draw_tiny(text, (uint16_t)(x + 1), y, 0);
    } else {
        draw_tiny(text, (uint16_t)(x + 1), y, 0);
        draw_tiny(text, x, (uint16_t)(y + 1), 0);
    }
    draw_tiny(text, (uint16_t)(x + 1), (uint16_t)(y + 1), 0);
    return draw_tiny(text, x, y, colour);
}

static uint16_t tribe_byte(uint16_t field) { return data_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + field)); }

/* A line per tribe met (or extinct): its mood (a face), its name, its level; the settlements and
 * those with the nation's missions, its muskets and horses. */
LIFTED_FAR_UNCHECKED(report_indian_advisor) /* void (int nation) */
{
    enum {
        NATION = 0x02, TEXT = 0x52, MOOD = 0x54, MISSIONS = 0x56, I = 0x58, LEFT = 0x5a, TOP = 0x5c,
        SETTLEMENTS = 0x5e, MOOD_SHOWN = 0x60, ALARM_STEP = 0x62, TRIBE = 0x64, NO_PEACE = 0x66,
        X = 0x68, MUSKET_COUNT = 0x6a, Y = 0x6c, COLOUR = 0x6e,
    };
    frame_enter(0x6e);
    PUSH(DI);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    CF(report_load_background, 1);
    draw_table_string_centred(data_word(LABEL_INDIAN_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    slw(LEFT, 10);
    slw(TOP, 0x19);
    for (slw(TRIBE, 0); li(TRIBE) < 8; lw_add(TRIBE, 1)) {
        CF(tribe_select, lw(TRIBE));
        slw(NATION, data_word(SELECTED_TRIBE_NATION));
        if (!(CF(nation_relation, nation, lw(NATION)) & RELATION_MET) && !(tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT))
            continue;
        slw(X, lw(LEFT));
        slw(Y, lw(TOP));
        slw(MOOD, CF(percent_quarter, CF(tribe_alarm, lw(TRIBE), nation)));
        AX = CF(tribe_alarm, lw(TRIBE), nation);
        slw(ALARM_STEP, (int16_t)(AX - li(MOOD) * 0x19) / 5);
        if (li(MOOD) > 0)
            slw(ALARM_STEP, 4 - li(ALARM_STEP));
        slw(ALARM_STEP, CF(clamp, lw(ALARM_STEP), 0, 4));
        slw(MOOD_SHOWN, lw(MOOD));
        slw(NO_PEACE, 0);
        if (!(CF(nation_relation, nation, lw(NATION)) & RELATION_PEACE)) {
            slw(NO_PEACE, 1);
            slw(MOOD_SHOWN, 4);
        }
        if (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT)
            slw(MOOD, 3);
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(lw(MOOD) + 0x72), li(X), li(Y));
        lw_add(X, 0x14);
        lw_add(Y, 3);
        slb(COLOUR, data_byte((uint16_t)(NATION_COLORS + lw(NATION))));
        if (lw(NATION) == 10)
            slb(COLOUR, 0xc);
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), CF(nation_people_name, lw(NATION)));
        append_colon(lea(TEXT));
        int extinct = (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT) != 0;
        if (extinct)
            append_table_string(lea(TEXT), data_word(LABEL_EXTINCT));
        slw(X, draw_shadowed(lea(TEXT), lw(X), lw(Y), lb(COLOUR), extinct));
        if (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT) {
            lw_add(TOP, 0x15);  /* (the next tribe shown lower) */
            continue;
        }
        uint16_t level_names = (uint16_t)(TRIBE_LEVEL_NAMES + tribe_byte(TRIBE_LEVEL) * TRIBE_LEVEL_NAMES_SIZE);
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), data_word(level_names));
        slw(X, 0x136 - tiny_width(lea(TEXT)));
        draw_shadowed(lea(TEXT), lw(X), lw(Y), lb(COLOUR), 0);
        /* the next line: the settlements, the missions, the muskets, the horses */
        slw(X, lw(LEFT) + 0x1e);
        lw_add(Y, tiny_font_height() + 2);
        slw(SETTLEMENTS, 0);
        slw(MISSIONS, 0);
        for (slw(I, 0); li(I) < (int16_t)data_word(VILLAGE_COUNT); lw_add(I, 1)) {
            AX = lw(I);
            if (data_byte((uint16_t)(VILLAGES + li(I) * VILLAGE_SIZE + VILLAGE_NATION)) != lb(NATION))
                continue;
            CF(village_select, lw(I));
            lw_add(SETTLEMENTS, 1);
            if ((data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_MISSION)) & 0xf) == (uint8_t)nation)
                lw_add(MISSIONS, 1);
        }
        slw(MUSKET_COUNT, (int8_t)tribe_byte(TRIBE_MUSKETS));
        for (slw(I, 0); li(I) < (int16_t)data_word(UNIT_COUNT); lw_add(I, 1)) {
            uint16_t unit = (uint16_t)(UNITS + li(I) * UNIT_SIZE);
            uint8_t type = data_byte((uint16_t)(unit + UNIT_TYPE));
            if ((data_byte((uint16_t)(unit + UNIT_NATION)) & 0xf) == lb(NATION) &&
                (type == ARMED_BRAVE || type == MOUNTED_WARRIOR))
                lw_add(MUSKET_COUNT, 1);
        }
        slw(MUSKET_COUNT, (int16_t)(li(MUSKET_COUNT) * 0x32));
        text_clear(lea(TEXT));
        append_number(lea(TEXT), lw(SETTLEMENTS));
        append_space(lea(TEXT));
        append_table_string(lea(TEXT), data_word((uint16_t)(level_names + (lw(SETTLEMENTS) == 1 ? 2 : 4))));
        draw_tiny(lea(TEXT), lw(X), lw(Y), 0);
        lw_add(X, 0x38);
        if (lw(MISSIONS)) {
            text_clear(lea(TEXT));
            append_number(lea(TEXT), lw(MISSIONS));
            append_space(lea(TEXT));
            append_table_string(lea(TEXT), data_word(lw(MISSIONS) == 1 ? LABEL_MISSION : LABEL_MISSIONS));
            draw_tiny(lea(TEXT), lw(X), lw(Y), 0);
        }
        lw_add(X, 0x38);
        if (lw(MUSKET_COUNT)) {
            text_clear(lea(TEXT));
            append_number(lea(TEXT), lw(MUSKET_COUNT));
            append_space(lea(TEXT));
            append_table_string(lea(TEXT), data_word((uint16_t)(CARGO_NAMES + 2 * MUSKETS)));
            draw_tiny(lea(TEXT), lw(X), lw(Y), 0);
        }
        lw_add(X, 0x38);
        if (tribe_byte(TRIBE_HORSE_HERDS)) {
            text_clear(lea(TEXT));
            append_number(lea(TEXT), (uint16_t)(int8_t)tribe_byte(TRIBE_HORSE_HERDS));
            append_space(lea(TEXT));
            append_table_string(lea(TEXT), data_word(LABEL_HORSE_HERDS));
            draw_tiny(lea(TEXT), lw(X), lw(Y), 0);
        }
        lw_add(TOP, 0x15);
    }
    report_finish();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* ---- the religious adviser ---- */

/* The crosses toward the next immigrant, as a row of crosses (and the numbers in cheat mode). */
LIFTED_FAR_UNCHECKED(report_religious_advisor) /* void (int nation) */
{
    enum { TEXT = 0x28, X = 0x2a, Y = 0x2c };
    frame_enter(0x2c);
    CF(european_nation_select, frame_arg(0));
    CF(report_load_background, 2);
    draw_table_string_centred(data_word(LABEL_RELIGIOUS_ADVISER_REPORT), 0, 0x140, 5, 0x90);
    slw(X, 10);
    slw(Y, 0x19);
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    AX = 0x39;
    DX = data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES_NEEDED));
    BX = data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES));
    call_far_function_popping(icon_row_draw, 6, 1, 0, 0, 0x12c, 0x19, 10);
    if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) {
        record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
        CF(crt_sprintf, lea(TEXT), REPORT_OF_FORMAT, data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES)),
           data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES_NEEDED)));
        draw_tiny(lea(TEXT), 10, 0x19, 0xf);
    }
    report_finish();
    frame_leave();
}

/* ---- the Continental Congress ---- */

/* A row of icons per kind of unit (icon_rows_add: the icon, the count), with the numbers. */
static void add_icon_row(uint16_t icon, uint16_t count)
{
    AX = icon;
    DX = count;
    BX = 0;
    CF0(icon_rows_add);
}
static void draw_icon_rows(uint16_t x, uint16_t y, int numbers)
{
    if (numbers)
        set_data_word(ICON_ROW_SHOW_NUMBERS, 1);
    AX = x;
    DX = y;
    BX = 0x12c;
    call_far_function_popping(icon_rows_draw, 1, 4);
    if (numbers)
        set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
}
static uint16_t unit_type_icon(int type) { return data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ICON)); }

/* The next session (or the intervention awaited) and the bells toward it, the rebels and tories,
 * the Royal Expeditionary Force and the intervention force, the founding fathers in the
 * Congress; then (outside the colony and Europe screens) the Congress itself. */
LIFTED_FAR_UNCHECKED(report_continental_congress) /* void (int nation) */
{
    enum {
        TEXT = 0x50, COLUMN = 0x52, NEEDED = 0x54, X = 0x56, REF_TOTAL = 0x58, Y = 0x5a,
        INTERVENTION_TOTAL = 0x5c, ROWS = 0x5e, I = 0x62, REBELS = 0x64, HAVE = 0x66, FATHER_X = 0x68,
        FATHER_Y = 0x6a, TORIES = 0x6c, PEOPLE = 0x6e,
    };
    frame_enter(0x6e);
    PUSH(SI);
    uint16_t nation = frame_arg(0);
    CF(european_nation_select, nation);
    CF(report_load_background, 3);
    draw_table_string_centred(data_word(LABEL_CONTINENTAL_CONGRESS_ACTIVITIES), 0, 0x140, 5, 0x90);
    slw(X, 4);
    slw(Y, 0x19);
    text_clear(lea(TEXT));
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
        append_table_string(lea(TEXT), data_word(LABEL_NEXT_CONGRESS_SESSION));
        append_colon(lea(TEXT));
        int16_t father = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_ELECTED));
        if (father >= 0) {
            CF(text_append_open_parenthesis, lea(TEXT));
            append_table_string(lea(TEXT), data_word((uint16_t)(FATHERS + father * FATHER_SIZE)));
            CF(text_append_close_parenthesis, lea(TEXT));
        }
    } else if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)) {
        append_table_string(lea(TEXT), CF(nation_adjective, data_word(INTERVENTION_NATION)));
        append_space(lea(TEXT));
        append_table_string(lea(TEXT), data_word(LABEL_INTERVENTION));
        append_colon(lea(TEXT));
    }
    slw(NEEDED, CF(nation_liberty_bells_needed, nation));
    record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    int16_t bells = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER));
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)
        slw(NEEDED, bells >= li(NEEDED) ? bells : li(NEEDED));
    slw(HAVE, bells <= li(NEEDED) ? bells : li(NEEDED));
    if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) {
        append_space(lea(TEXT));
        CF(text_append_open_parenthesis, lea(TEXT));
        append_number(lea(TEXT), (uint16_t)(lw(NEEDED) - lw(HAVE)));
        append_space(lea(TEXT));
        append_table_string(lea(TEXT), data_word(LABEL_WORD_IN));
        append_space(lea(TEXT));
        append_number(lea(TEXT), lw(NEEDED));
        CF(text_append_close_parenthesis, lea(TEXT));
    }
    draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
    lw_add(Y, tiny_font_height() + 2);
    AX = 0x3f;
    DX = lw(NEEDED);
    BX = lw(HAVE);
    call_far_function_popping(icon_row_draw, 6, 1, 0, 0, 0x12c, lw(Y), lw(X));
    slw(Y, lw(Y) + icon_height(0x3f) + 2);
    /* the rebels and the tories among the nation's people */
    uint8_t people = data_byte((uint16_t)(NATION_PEOPLE + nation));
    slw(PEOPLE, people ? people : 1);
    int32_t product = (int32_t)(int16_t)lw(PEOPLE) * (int16_t)data_word(REBEL_PERCENT);
    slw(REBELS, call_far_function_popping(crt_long_divide, 4, (uint16_t)product, (uint16_t)(product >> 16), 0x64, 0));
    slw(TORIES, lw(PEOPLE) - lw(REBELS));
    text_clear(lea(TEXT));
    append_table_string(lea(TEXT), data_word(LABEL_REBEL));
    append_space(lea(TEXT));
    append_table_string(lea(TEXT), data_word(LABEL_SENTIMENT));
    append_colon(lea(TEXT));
    append_number(lea(TEXT), data_word(REBEL_PERCENT));
    CF(text_append_percent, lea(TEXT));
    append_space(lea(TEXT));
    append_space(lea(TEXT));
    append_space(lea(TEXT));
    append_table_string(lea(TEXT), data_word(LABEL_TORY));
    append_space(lea(TEXT));
    append_table_string(lea(TEXT), data_word(LABEL_SENTIMENT));
    append_colon(lea(TEXT));
    append_number(lea(TEXT), (uint16_t)(0x64 - data_word(REBEL_PERCENT)));
    CF(text_append_percent, lea(TEXT));
    lw_add(Y, 0xc);
    draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
    slw(Y, tiny_font_height() + lw(Y) + 2);
    CF0(icon_rows_clear);
    add_icon_row(0x7c, lw(REBELS));
    add_icon_row(0x7d, lw(TORIES));
    draw_icon_rows(lw(X), lw(Y), 0);
    lw_add(Y, icon_height(0x7c) + 0xe);
    /* the forces */
    slw(INTERVENTION_TOTAL, 0);
    slw(REF_TOTAL, 0);
    for (slw(I, 0); li(I) < 4; lw_add(I, 1)) {
        lw_add(REF_TOTAL, data_word((uint16_t)(REF_UNIT_COUNTS + 2 * lw(I))));
        lw_add(INTERVENTION_TOTAL, data_word((uint16_t)(INTERVENTION_UNIT_COUNTS + 2 * lw(I))));
    }
    if (lw(REF_TOTAL)) {
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), CF(nation_original_adjective, nation));
        append_space(lea(TEXT));
        append_table_string(lea(TEXT), data_word(LABEL_EXPEDITIONARY_FORCE));
        append_colon(lea(TEXT));
        draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
        lw_add(Y, tiny_font_height() + 2);
        CF0(icon_rows_clear);
        add_icon_row(unit_type_icon(REGULAR), data_word(REF_UNIT_COUNTS));
        add_icon_row(unit_type_icon(CAVALRY), data_word(REF_UNIT_COUNTS + 2));
        add_icon_row(unit_type_icon(ARTILLERY), data_word(REF_UNIT_COUNTS + 6));
        add_icon_row(unit_type_icon(MAN_O_WAR), data_word(REF_UNIT_COUNTS + 4));
        draw_icon_rows(lw(X), lw(Y), 1);
        lw_add(Y, icon_height(0x7c) + 0xe);
    }
    if (lw(INTERVENTION_TOTAL)) {
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), CF(nation_adjective, data_word(INTERVENTION_NATION)));
        append_space(lea(TEXT));
        append_table_string(lea(TEXT), data_word(LABEL_INTERVENTION_FORCE));
        append_colon(lea(TEXT));
        draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
        lw_add(Y, tiny_font_height() + 2);
        CF0(icon_rows_clear);
        add_icon_row(unit_type_icon(CONTINENTAL_ARMY), data_word(INTERVENTION_UNIT_COUNTS));
        add_icon_row(unit_type_icon(CONTINENTAL_CAVALRY), data_word(INTERVENTION_UNIT_COUNTS + 2));
        add_icon_row(unit_type_icon(ARTILLERY), data_word(INTERVENTION_UNIT_COUNTS + 6));
        add_icon_row(unit_type_icon(MAN_O_WAR), data_word(INTERVENTION_UNIT_COUNTS + 4));
        draw_icon_rows(lw(X), lw(Y), 1);
        lw_add(Y, icon_height(0x7c) + 0xe);
    }
    /* the founding fathers, 4 to a line */
    text_clear(lea(TEXT));
    append_table_string(lea(TEXT), data_word(LABEL_FOUNDING_FATHERS));
    append_colon(lea(TEXT));
    draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92);
    slw(FATHER_X, lw(X));
    lw_add(Y, tiny_font_height() + 2);
    slw(FATHER_Y, lw(Y));
    slw(COLUMN, 0);
    slw(ROWS, 0);
    for (slw(I, 0); li(I) < FOUNDING_FATHER_COUNT; lw_add(I, 1)) {
        if (!CF(nation_has_founding_father, nation, lw(I)))
            continue;
        text_clear(lea(TEXT));
        append_table_string(lea(TEXT), data_word((uint16_t)(FATHERS + li(I) * FATHER_SIZE)));
        draw_tiny(lea(TEXT), lw(FATHER_X), lw(FATHER_Y), 0x61);
        lw_add(FATHER_X, 0x4e);
        lw_add(COLUMN, 1);
        if (li(COLUMN) >= 4) {
            slw(COLUMN, 0);
            lw_add(ROWS, 1);
            lw_add(FATHER_Y, tiny_font_height() + 2);
            slw(FATHER_X, lw(X));
        }
    }
    report_finish();
    if (!data_word(COLONY_SCREEN_RUNNING) && !data_word(EUROPE_SCREEN_RUNNING))
        CF(continental_congress_show, nation, 0xffff);
    SI = POP();
    frame_leave();
}
