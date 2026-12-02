/* The advisers' reports (overlay 05): the picture behind them, the OK button, the titles, the
 * Indian and religious advisers (F7 and F1 in the original's order of the keys: see
 * colony_screen_keys.c).
 *
 * A report is drawn on the screen surface over REPORTn.PIK (its palette set at once, the palette
 * cycling held), shown whole, and stays until a key or a click: the reports themselves wait for the
 * player (LIFTED_FAR_UNCHECKED), the parts they draw with are checked. */
#include "reports.h"
#include "helpers.h"

/* REPORTn.PIK on the screen surface, its palette set (or the screen filled when it is missing). */
LIFTED_FAR(report_load_background) /* void (int n) */
{
    enum { NAME = 0x50, SAVED_CYCLING = 0x52, PALETTE = 0x352 };
    frame_enter(0x352);
    CF(crt_strcpy, local_address(NAME), REPORT_PICTURE_NAME);
    append_number(local_address(NAME), frame_arg(0));
    if (CF(picture_load, local_address(NAME), SURFACE_ARGS(SCREEN_SURFACE), 0, local_address(PALETTE), SS)) {
        AX = (uint16_t)((AX & 0xff00) | 0x22);
        call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    } else {
        set_local_word(SAVED_CYCLING, data_word(PALETTE_CYCLING));
        set_data_word(PALETTE_CYCLING, 0);
        AX = 0x98;
        DX = 0x64;
        call_far_function_popping(palette_write_range, 2, local_address(PALETTE), SS);
        AX = local_word(SAVED_CYCLING);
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
    set_local_word(LEFT, 10);
    set_local_word(TOP, 0x19);
    for (set_local_word(TRIBE, 0); local_int(TRIBE) < 8; local_word_add(TRIBE, 1)) {
        CF(tribe_select, local_word(TRIBE));
        set_local_word(NATION, data_word(SELECTED_TRIBE_NATION));
        if (!(CF(nation_relation, nation, local_word(NATION)) & RELATION_MET) && !(tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT))
            continue;
        set_local_word(X, local_word(LEFT));
        set_local_word(Y, local_word(TOP));
        set_local_word(MOOD, CF(percent_quarter, CF(tribe_alarm, local_word(TRIBE), nation)));
        AX = CF(tribe_alarm, local_word(TRIBE), nation);
        set_local_word(ALARM_STEP, (int16_t)(AX - local_int(MOOD) * 0x19) / 5);
        if (local_int(MOOD) > 0)
            set_local_word(ALARM_STEP, 4 - local_int(ALARM_STEP));
        set_local_word(ALARM_STEP, CF(clamp, local_word(ALARM_STEP), 0, 4));
        set_local_word(MOOD_SHOWN, local_word(MOOD));
        set_local_word(NO_PEACE, 0);
        if (!(CF(nation_relation, nation, local_word(NATION)) & RELATION_PEACE)) {
            set_local_word(NO_PEACE, 1);
            set_local_word(MOOD_SHOWN, 4);
        }
        if (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT)
            set_local_word(MOOD, 3);
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(local_word(MOOD) + 0x72), local_int(X), local_int(Y));
        local_word_add(X, 0x14);
        local_word_add(Y, 3);
        set_local_byte(COLOUR, data_byte((uint16_t)(NATION_COLORS + local_word(NATION))));
        if (local_word(NATION) == 10)
            set_local_byte(COLOUR, 0xc);
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), CF(nation_people_name, local_word(NATION)));
        append_colon(local_address(TEXT));
        int extinct = (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT) != 0;
        if (extinct)
            append_table_string(local_address(TEXT), data_word(LABEL_EXTINCT));
        set_local_word(X, draw_shadowed(local_address(TEXT), local_word(X), local_word(Y), local_byte(COLOUR), extinct));
        if (tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_EXTINCT) {
            local_word_add(TOP, 0x15);  /* (the next tribe shown lower) */
            continue;
        }
        uint16_t level_names = (uint16_t)(TRIBE_LEVEL_NAMES + tribe_byte(TRIBE_LEVEL) * TRIBE_LEVEL_NAMES_SIZE);
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(level_names));
        set_local_word(X, 0x136 - tiny_width(local_address(TEXT)));
        draw_shadowed(local_address(TEXT), local_word(X), local_word(Y), local_byte(COLOUR), 0);
        /* the next line: the settlements, the missions, the muskets, the horses */
        set_local_word(X, local_word(LEFT) + 0x1e);
        local_word_add(Y, tiny_font_height() + 2);
        set_local_word(SETTLEMENTS, 0);
        set_local_word(MISSIONS, 0);
        for (set_local_word(I, 0); local_int(I) < (int16_t)data_word(VILLAGE_COUNT); local_word_add(I, 1)) {
            AX = local_word(I);
            if (data_byte((uint16_t)(VILLAGES + local_int(I) * VILLAGE_SIZE + VILLAGE_NATION)) != local_byte(NATION))
                continue;
            CF(village_select, local_word(I));
            local_word_add(SETTLEMENTS, 1);
            if ((data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_MISSION)) & 0xf) == (uint8_t)nation)
                local_word_add(MISSIONS, 1);
        }
        set_local_word(MUSKET_COUNT, (int8_t)tribe_byte(TRIBE_MUSKETS));
        for (set_local_word(I, 0); local_int(I) < (int16_t)data_word(UNIT_COUNT); local_word_add(I, 1)) {
            uint16_t unit = (uint16_t)(UNITS + local_int(I) * UNIT_SIZE);
            uint8_t type = data_byte((uint16_t)(unit + UNIT_TYPE));
            if ((data_byte((uint16_t)(unit + UNIT_NATION)) & 0xf) == local_byte(NATION) &&
                (type == ARMED_BRAVE || type == MOUNTED_WARRIOR))
                local_word_add(MUSKET_COUNT, 1);
        }
        set_local_word(MUSKET_COUNT, (int16_t)(local_int(MUSKET_COUNT) * 0x32));
        text_clear(local_address(TEXT));
        append_number(local_address(TEXT), local_word(SETTLEMENTS));
        append_space(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word((uint16_t)(level_names + (local_word(SETTLEMENTS) == 1 ? 2 : 4))));
        draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0);
        local_word_add(X, 0x38);
        if (local_word(MISSIONS)) {
            text_clear(local_address(TEXT));
            append_number(local_address(TEXT), local_word(MISSIONS));
            append_space(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word(local_word(MISSIONS) == 1 ? LABEL_MISSION : LABEL_MISSIONS));
            draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0);
        }
        local_word_add(X, 0x38);
        if (local_word(MUSKET_COUNT)) {
            text_clear(local_address(TEXT));
            append_number(local_address(TEXT), local_word(MUSKET_COUNT));
            append_space(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word((uint16_t)(CARGO_NAMES + 2 * MUSKETS)));
            draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0);
        }
        local_word_add(X, 0x38);
        if (tribe_byte(TRIBE_HORSE_HERDS)) {
            text_clear(local_address(TEXT));
            append_number(local_address(TEXT), (uint16_t)(int8_t)tribe_byte(TRIBE_HORSE_HERDS));
            append_space(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word(LABEL_HORSE_HERDS));
            draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0);
        }
        local_word_add(TOP, 0x15);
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
    set_local_word(X, 10);
    set_local_word(Y, 0x19);
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    AX = 0x39;
    DX = data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES_NEEDED));
    BX = data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES));
    call_far_function_popping(icon_row_draw, 6, 1, 0, 0, 0x12c, 0x19, 10);
    if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) {
        record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
        CF(crt_sprintf, local_address(TEXT), REPORT_OF_FORMAT, data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES)),
           data_word((uint16_t)(record + EUROPEAN_NATION_CROSSES_NEEDED)));
        draw_tiny(local_address(TEXT), 10, 0x19, 0xf);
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
    set_local_word(X, 4);
    set_local_word(Y, 0x19);
    text_clear(local_address(TEXT));
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
        append_table_string(local_address(TEXT), data_word(LABEL_NEXT_CONGRESS_SESSION));
        append_colon(local_address(TEXT));
        int16_t father = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_ELECTED));
        if (father >= 0) {
            CF(text_append_open_parenthesis, local_address(TEXT));
            append_table_string(local_address(TEXT), data_word((uint16_t)(FATHERS + father * FATHER_SIZE)));
            CF(text_append_close_parenthesis, local_address(TEXT));
        }
    } else if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)) {
        append_table_string(local_address(TEXT), CF(nation_adjective, data_word(INTERVENTION_NATION)));
        append_space(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(LABEL_INTERVENTION));
        append_colon(local_address(TEXT));
    }
    set_local_word(NEEDED, CF(nation_liberty_bells_needed, nation));
    record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    int16_t bells = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER));
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)
        set_local_word(NEEDED, bells >= local_int(NEEDED) ? bells : local_int(NEEDED));
    set_local_word(HAVE, bells <= local_int(NEEDED) ? bells : local_int(NEEDED));
    if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) {
        append_space(local_address(TEXT));
        CF(text_append_open_parenthesis, local_address(TEXT));
        append_number(local_address(TEXT), (uint16_t)(local_word(NEEDED) - local_word(HAVE)));
        append_space(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(LABEL_WORD_IN));
        append_space(local_address(TEXT));
        append_number(local_address(TEXT), local_word(NEEDED));
        CF(text_append_close_parenthesis, local_address(TEXT));
    }
    draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
    local_word_add(Y, tiny_font_height() + 2);
    AX = 0x3f;
    DX = local_word(NEEDED);
    BX = local_word(HAVE);
    call_far_function_popping(icon_row_draw, 6, 1, 0, 0, 0x12c, local_word(Y), local_word(X));
    set_local_word(Y, local_word(Y) + icon_height(0x3f) + 2);
    /* the rebels and the tories among the nation's people */
    uint8_t people = data_byte((uint16_t)(NATION_PEOPLE + nation));
    set_local_word(PEOPLE, people ? people : 1);
    int32_t product = (int32_t)(int16_t)local_word(PEOPLE) * (int16_t)data_word(REBEL_PERCENT);
    set_local_word(REBELS, call_far_function_popping(crt_long_divide, 4, (uint16_t)product, (uint16_t)(product >> 16), 0x64, 0));
    set_local_word(TORIES, local_word(PEOPLE) - local_word(REBELS));
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_REBEL));
    append_space(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_SENTIMENT));
    append_colon(local_address(TEXT));
    append_number(local_address(TEXT), data_word(REBEL_PERCENT));
    CF(text_append_percent, local_address(TEXT));
    append_space(local_address(TEXT));
    append_space(local_address(TEXT));
    append_space(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_TORY));
    append_space(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_SENTIMENT));
    append_colon(local_address(TEXT));
    append_number(local_address(TEXT), (uint16_t)(0x64 - data_word(REBEL_PERCENT)));
    CF(text_append_percent, local_address(TEXT));
    local_word_add(Y, 0xc);
    draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
    set_local_word(Y, tiny_font_height() + local_word(Y) + 2);
    CF0(icon_rows_clear);
    add_icon_row(0x7c, local_word(REBELS));
    add_icon_row(0x7d, local_word(TORIES));
    draw_icon_rows(local_word(X), local_word(Y), 0);
    local_word_add(Y, icon_height(0x7c) + 0xe);
    /* the forces */
    set_local_word(INTERVENTION_TOTAL, 0);
    set_local_word(REF_TOTAL, 0);
    for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1)) {
        local_word_add(REF_TOTAL, data_word((uint16_t)(REF_UNIT_COUNTS + 2 * local_word(I))));
        local_word_add(INTERVENTION_TOTAL, data_word((uint16_t)(INTERVENTION_UNIT_COUNTS + 2 * local_word(I))));
    }
    if (local_word(REF_TOTAL)) {
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), CF(nation_original_adjective, nation));
        append_space(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(LABEL_EXPEDITIONARY_FORCE));
        append_colon(local_address(TEXT));
        draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
        local_word_add(Y, tiny_font_height() + 2);
        CF0(icon_rows_clear);
        add_icon_row(unit_type_icon(REGULAR), data_word(REF_UNIT_COUNTS));
        add_icon_row(unit_type_icon(CAVALRY), data_word(REF_UNIT_COUNTS + 2));
        add_icon_row(unit_type_icon(ARTILLERY), data_word(REF_UNIT_COUNTS + 6));
        add_icon_row(unit_type_icon(MAN_O_WAR), data_word(REF_UNIT_COUNTS + 4));
        draw_icon_rows(local_word(X), local_word(Y), 1);
        local_word_add(Y, icon_height(0x7c) + 0xe);
    }
    if (local_word(INTERVENTION_TOTAL)) {
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), CF(nation_adjective, data_word(INTERVENTION_NATION)));
        append_space(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word(LABEL_INTERVENTION_FORCE));
        append_colon(local_address(TEXT));
        draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
        local_word_add(Y, tiny_font_height() + 2);
        CF0(icon_rows_clear);
        add_icon_row(unit_type_icon(CONTINENTAL_ARMY), data_word(INTERVENTION_UNIT_COUNTS));
        add_icon_row(unit_type_icon(CONTINENTAL_CAVALRY), data_word(INTERVENTION_UNIT_COUNTS + 2));
        add_icon_row(unit_type_icon(ARTILLERY), data_word(INTERVENTION_UNIT_COUNTS + 6));
        add_icon_row(unit_type_icon(MAN_O_WAR), data_word(INTERVENTION_UNIT_COUNTS + 4));
        draw_icon_rows(local_word(X), local_word(Y), 1);
        local_word_add(Y, icon_height(0x7c) + 0xe);
    }
    /* the founding fathers, 4 to a line */
    text_clear(local_address(TEXT));
    append_table_string(local_address(TEXT), data_word(LABEL_FOUNDING_FATHERS));
    append_colon(local_address(TEXT));
    draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92);
    set_local_word(FATHER_X, local_word(X));
    local_word_add(Y, tiny_font_height() + 2);
    set_local_word(FATHER_Y, local_word(Y));
    set_local_word(COLUMN, 0);
    set_local_word(ROWS, 0);
    for (set_local_word(I, 0); local_int(I) < FOUNDING_FATHER_COUNT; local_word_add(I, 1)) {
        if (!CF(nation_has_founding_father, nation, local_word(I)))
            continue;
        text_clear(local_address(TEXT));
        append_table_string(local_address(TEXT), data_word((uint16_t)(FATHERS + local_int(I) * FATHER_SIZE)));
        draw_tiny(local_address(TEXT), local_word(FATHER_X), local_word(FATHER_Y), 0x61);
        local_word_add(FATHER_X, 0x4e);
        local_word_add(COLUMN, 1);
        if (local_int(COLUMN) >= 4) {
            set_local_word(COLUMN, 0);
            local_word_add(ROWS, 1);
            local_word_add(FATHER_Y, tiny_font_height() + 2);
            set_local_word(FATHER_X, local_word(X));
        }
    }
    report_finish();
    if (!data_word(COLONY_SCREEN_RUNNING) && !data_word(EUROPE_SCREEN_RUNNING))
        CF(continental_congress_show, nation, 0xffff);
    SI = POP();
    frame_leave();
}
