/* The combat analysis (overlay 17): a box listing, for the attacker and the defender side by side,
 * each unit's base strength and the modifiers that apply (COMBAT_ATTACK_FLAGS / _2 for the
 * attack, COMBAT_DEFENCE_FLAGS / _2 for the defence), with the unit, the colony, the village or
 * the terrain drawn beside them; with the debug flag 0x20 the final strengths too. Laid out in
 * two passes (the lines counted, then drawn), then the screen waits for a key or a click: not
 * checked. */
#include "combat.h"

/* LABELS.TXT words (string table indices) and other data. */
enum {
    ANALYSIS_TITLE = 0x2e50,            /* "Combat Analysis" */
    ANALYSIS_VETERAN = 0x97de,          /* (the veteran status's name) */
    ANALYSIS_ARTILLERY_IN_THE_OPEN = 0x2e52,
    ANALYSIS_AMBUSH = 0x2e54,
    ANALYSIS_ATTACK_BONUS = 0x2e3c,     /* a missionary-like job's bonus (less certain) */
    ANALYSIS_MOVEMENT = 0x2e36,         /* "Movement": the moves used, a penalty */
    ANALYSIS_FORTIFIED = 0x2e8a,
    ANALYSIS_REBELS = 0x2ec2,           /* the Tories' / rebels' percentage bonuses */
    ANALYSIS_TORIES = 0x2ec4,
    ANALYSIS_TERRAIN_ATTACK = 0x2e56,
    ANALYSIS_TERRAIN_DEFENCE = 0x2e58,
    ANALYSIS_COLONY = 0x2e5a,           /* with no stockade (else its building's name) */
    ANALYSIS_ARTILLERY_IN_COLONY = 0x2e62,
    ANALYSIS_DOUBLE = 0x2ebc,
    ANALYSIS_LABEL_5C = 0x2e5c,
    ANALYSIS_LABEL_5E = 0x2e5e,
    ANALYSIS_LABEL_6E = 0x2e6e,
    ANALYSIS_CAPITAL = 0x964c,          /* the tribe's capital's name */
    ANALYSIS_TRIBE_SETTLEMENT_NAMES = 0x9634,   /* per tribe level 6 bytes: its settlements' name */
    ANALYSIS_STOCKADE_NAMES = 0x8f82,   /* per stockade level 12 bytes (the building's name) */
    ANALYSIS_BASE_STRENGTHS = 0x8d06,   /* words: the attacker's and defender's base strength */
    ANALYSIS_FORTIFIED_SPRITE = 0x532e, /* bytes: ICONS.SS sprites: fortified, */
    ANALYSIS_UNFORTIFIED_SPRITE = 0x52cc,
    ANALYSIS_VETERAN_SPRITE = 0x26,
    ANALYSIS_DEBUG = 0x20,              /* HEADER_FLAGS_HIGH: the strengths shown too */
    COLONY_FORTIFIED_FLAG_BYTE = 0x1c, COLONY_FORTIFIED_FLAG = 0x40,
    UNIT_JOB = 0x17,                    /* byte: the job of a unit drawn as a colonist */
};

static uint16_t frame_arg_word(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static uint16_t local(uint16_t offset) { return (uint16_t)(BP - offset); }
static void text_clear(uint16_t text) { WB(SS, text, 0); }
static void append_label(uint16_t text, uint16_t index) { call_far_function(text_append_table_string, 2, text, index); }
static void append_number(uint16_t text, uint16_t value) { call_far_function(text_append_number, 3, text, SS, value); }

typedef struct {
    int drawing, side;
    int16_t y, x, column;
} Analysis;

enum { LABEL = 0x6c, VALUE = 0xc8, COUNTS = 0x16 };

/* A line: the label at x, the value right-aligned; or counted (first pass). */
static void emit_line(Analysis *a)
{
    if (a->drawing) {
        call_far_function(tiny_text_draw_colored, 5, local(LABEL), SS, (uint16_t)a->x, (uint16_t)(a->y + 6),
                          data_byte(TEXT_COLOR_DEFAULT));
        call_far_function(tiny_text_draw_right_aligned, 5, local(VALUE), SS, (uint16_t)(a->column + 0x50),
                          (uint16_t)(a->y + 6), data_byte(TEXT_COLOR_HIGHLIGHT));
        a->y = (int16_t)(a->y + 0x14);
        a->x = a->column;
    } else {
        uint16_t count = (uint16_t)(BP - COUNTS + 2 * a->side);
        WW(SS, count, (uint16_t)(RW(SS, count) + 1));
    }
}
/* A line "label  +n%" (sign: '+', '-' or 0 for none; percent). */
static void percent_line(Analysis *a, uint16_t label, int sign, int16_t value, int percent)
{
    text_clear(local(LABEL));
    append_label(local(LABEL), label);
    text_clear(local(VALUE));
    if (sign)
        call_far_function(sign == '+' ? text_append_plus : text_append_minus, 1, local(VALUE));
    append_number(local(VALUE), (uint16_t)value);
    if (percent)
        call_far_function(text_append_percent, 1, local(VALUE));
    emit_line(a);
}
static void unit_name_label(int16_t unit, uint16_t flags_high)
{
    text_clear(local(LABEL));
    if (flags_high & 2)
        append_label(local(LABEL), call_far_function(job_name, 1, (uint16_t)(int8_t)data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_JOB))));
    else
        append_label(local(LABEL), data_word((uint16_t)(UNIT_TYPES + data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE)) * UNIT_TYPE_SIZE)));
}

static void side_lines(Analysis *a, int16_t unit)
{
    uint16_t flags = data_word((uint16_t)(COMBAT_ATTACK_FLAGS + 2 * a->side));
    uint16_t flags_2 = data_word((uint16_t)(COMBAT_ATTACK_FLAGS_2 + 2 * a->side));
    uint8_t low = (uint8_t)flags, high = (uint8_t)(flags >> 8);
    int16_t x0 = (int16_t)frame_arg_word(4), y0 = (int16_t)frame_arg_word(5);
    uint16_t unit_record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    a->x = a->column;
    if (a->drawing) {
        AX = (uint16_t)unit;
        DX = 0;
        BX = (uint16_t)a->x;
        call_far_function_popping(unit_draw, 3, 0x64, 0, (uint16_t)a->y);
    }
    a->x = (int16_t)(a->x + 0x11);
    /* the base strength */
    uint16_t base;
    unit_name_label(unit, high);
    base = (high & 2) ? 1 : data_word((uint16_t)(ANALYSIS_BASE_STRENGTHS + 2 * a->side));
    text_clear(local(VALUE));
    append_number(local(VALUE), base);
    emit_line(a);
    if (high & 4) {
        if (a->drawing) {
            AX = ANALYSIS_VETERAN_SPRITE;
            DX = (uint16_t)a->x;
            BX = SCREEN_SURFACE;
            call_far_function_popping(sprite_draw, 3, (uint16_t)(a->y + 2), data_word(ICON_SPRITES), data_word(ICON_SPRITES + 2));
        }
        a->x = (int16_t)(a->x + 8);
        text_clear(local(LABEL));
        append_label(local(LABEL), data_word(ANALYSIS_VETERAN));
        text_clear(local(VALUE));
        call_far_function(text_append_plus, 1, local(VALUE));
        append_number(local(VALUE), 1);
        emit_line(a);
    }
    uint8_t type = data_byte((uint16_t)(unit_record + UNIT_TYPE));
    if ((low & 2) && (type == SOLDIER || type == DRAGOON) && data_byte((uint16_t)(unit_record + UNIT_JOB)) == 0x15)
        percent_line(a, data_word(ANALYSIS_ATTACK_BONUS), '+', 0x32, 1);
    if (low & 4) {
        text_clear(local(LABEL));
        append_label(local(LABEL), data_word(ANALYSIS_MOVEMENT));
        call_far_function(text_append_colon, 1, local(LABEL));
        call_far_function(text_append_space, 1, local(LABEL));
        uint8_t moves = data_byte((uint16_t)(unit_record + 0xc));
        append_number(local(LABEL), moves);
        text_clear(local(VALUE));
        call_far_function(text_append_minus, 1, local(VALUE));
        append_number(local(VALUE), (uint16_t)((int16_t)(uint16_t)(0x64 * moves) >> 3));
        call_far_function(text_append_percent, 1, local(VALUE));
        emit_line(a);
    }
    if (high & 1)
        percent_line(a, data_word(ANALYSIS_ARTILLERY_IN_THE_OPEN), '-', 0x21, 1);
    if (flags_2 & 8)
        percent_line(a, data_word(ANALYSIS_ARTILLERY_IN_THE_OPEN), '-', 0x42, 1);
    if (low & 1)
        percent_line(a, data_word(ANALYSIS_AMBUSH), '+', 0x32, 1);
    if (high & 0x80) {
        int fortified = 1;
        int16_t colony = (int16_t)call_far_function(colony_at, 2, (uint16_t)x0, (uint16_t)y0);
        WW(SS, (uint16_t)(BP + 0x16), (uint16_t)colony);
        if (colony >= 0 && !(data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_FORTIFIED_FLAG_BYTE)) & COLONY_FORTIFIED_FLAG))
            fortified = 0;
        if (a->drawing) {
            AX = data_byte(fortified ? ANALYSIS_FORTIFIED_SPRITE : ANALYSIS_UNFORTIFIED_SPRITE);
            DX = (uint16_t)a->x;
            BX = SCREEN_SURFACE;
            call_far_function_popping(sprite_draw, 3, (uint16_t)a->y, data_word(ICON_SPRITES), data_word(ICON_SPRITES + 2));
        }
        a->x = (int16_t)(a->x + 0x10);
        percent_line(a, data_word(ANALYSIS_FORTIFIED), '+', 0x32, 1);
    }
    if (flags_2 & 2) {
        int16_t colony = (int16_t)call_far_function(colony_at, 2, (uint16_t)x0, (uint16_t)y0);
        WW(SS, (uint16_t)(BP + 0x16), (uint16_t)colony);
        call_far_function(colony_select, 1, (uint16_t)colony);
        text_clear(local(LABEL));
        append_label(local(LABEL), data_word(ANALYSIS_REBELS));
        text_clear(local(VALUE));
        call_far_function(text_append_plus, 1, local(VALUE));
        append_number(local(VALUE), (uint16_t)(0x64 - call_far_function(selected_colony_liberty_percent, 0)));
        call_far_function(text_append_percent, 1, local(VALUE));
        emit_line(a);
    }
    if (flags_2 & 4) {
        text_clear(local(LABEL));
        append_label(local(LABEL), data_word(ANALYSIS_TORIES));
        text_clear(local(VALUE));
        call_far_function(text_append_plus, 1, local(VALUE));
        append_number(local(VALUE), call_far_function(selected_colony_liberty_percent, 0));
        call_far_function(text_append_percent, 1, local(VALUE));
        emit_line(a);
    }
    if (low & 0x80) {
        if (a->side == 0)
            set_data_byte(COMBAT_DEFENCE_FLAGS, (uint8_t)(data_byte(COMBAT_DEFENCE_FLAGS) & 0x7f));
        int16_t terrain = (int16_t)call_far_function(map_terrain_type, 2, (uint16_t)x0, (uint16_t)y0);
        uint16_t bonus = data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + TERRAIN_TYPE_DEFENCE));
        if (bonus) {
            if (a->drawing) {
                AX = (uint16_t)((int16_t)(x0 - (int16_t)data_word(VIEW_LEFT) + (int16_t)data_word(VIEW_MARGIN_X)) *
                                (int16_t)data_word(VIEW_TILE_PIXELS_COPY));
                DX = (uint16_t)((int16_t)(y0 - (int16_t)data_word(VIEW_TOP) + (int16_t)data_word(VIEW_MARGIN_Y)) *
                                (int16_t)data_word(VIEW_TILE_PIXELS));
                BX = (uint16_t)a->x;
                call_far_function_popping(surface_blit, 11, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY),
                                          (uint16_t)a->y, data_word(SCREEN_SURFACE), data_word(SCREEN_SURFACE + 2),
                                          data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6),
                                          data_word(BACKGROUND_SURFACE), data_word(BACKGROUND_SURFACE + 2),
                                          data_word(BACKGROUND_SURFACE + 4), data_word(BACKGROUND_SURFACE + 6));
            }
            a->x = (int16_t)(a->x + 0x11);
            percent_line(a, data_word(a->side == 0 ? ANALYSIS_TERRAIN_ATTACK : ANALYSIS_TERRAIN_DEFENCE), '+',
                         (int16_t)(bonus * 0x19), 1);
        }
    }
    if (low & 0x40) {
        if (a->drawing) {
            AX = RW(SS, (uint16_t)(BP + 0x16));
            DX = (uint16_t)a->x;
            BX = (uint16_t)a->y;
            call_far_function_popping(colony_draw, 7, 0, 0, 0x64, data_word(SCREEN_SURFACE), data_word(SCREEN_SURFACE + 2),
                                      data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6));
        }
        a->x = (int16_t)(a->x + 0x14);
        uint16_t label;
        if (call_far_function(current_colony_has_building, 1, 0))
            label = data_word((uint16_t)(ANALYSIS_STOCKADE_NAMES + call_far_function(selected_colony_highest_level, 1, 0) * 12));
        else
            label = data_word(ANALYSIS_COLONY);
        percent_line(a, label, '+', (int16_t)((call_far_function(selected_colony_fortification_level, 0) + 1) * 0x32), 1);
    }
    if (low & 8) {
        if (a->drawing) {
            AX = RW(SS, (uint16_t)(BP + 0x18));
            DX = (uint16_t)a->x;
            BX = (uint16_t)a->y;
            call_far_function_popping(village_draw, 5, 0x64, data_word(SCREEN_SURFACE), data_word(SCREEN_SURFACE + 2),
                                      data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6));
        }
        a->x = (int16_t)(a->x + 0x14);
        int16_t times = (low & 0x10) ? 2 : 1;
        uint16_t label;
        if (low & 0x20) {
            times = (int16_t)(times << 1);
            label = data_word(ANALYSIS_CAPITAL);
        } else
            label = data_word((uint16_t)(ANALYSIS_TRIBE_SETTLEMENT_NAMES +
                                         data_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LEVEL)) * 6));
        percent_line(a, label, '+', (int16_t)(times * 0x32), 1);
    }
    if (high & 8)
        percent_line(a, data_word(ANALYSIS_ARTILLERY_IN_COLONY), '-', 0x4b, 1);
    if (flags_2 & 1)
        percent_line(a, data_word(ANALYSIS_DOUBLE), '+', 0x64, 1);
    if (high & 0x20)
        percent_line(a, data_word(ANALYSIS_LABEL_5C), '+', 0x32, 1);
    if (high & 0x10)
        percent_line(a, data_word(ANALYSIS_LABEL_5E), '+', 0x32, 1);
    if (high & 0x40)
        percent_line(a, data_word(ANALYSIS_LABEL_6E), '+', 0x32, 1);
    if (data_byte(HEADER_FLAGS_HIGH) & ANALYSIS_DEBUG) {
        unit_name_label(unit, high);
        text_clear(local(VALUE));
        call_far_function(text_append_plus, 1, local(VALUE));
        append_number(local(VALUE), a->side == 0 ? frame_arg_word(10) : frame_arg_word(11));
        emit_line(a);
        text_clear(local(VALUE));
        call_far_function(text_append_plus, 1, local(VALUE));
        append_number(local(VALUE), a->side == 0 ? frame_arg_word(12)
                                                  : (uint16_t)(frame_arg_word(11) + frame_arg_word(10)));
        text_clear(local(LABEL));
        emit_line(a);
    }
}

static void analysis_body(void)
{
    if ((int16_t)frame_arg_word(8) >= 0)
        call_far_function(colony_select, 1, frame_arg_word(8));
    if ((int16_t)frame_arg_word(9) >= 0)
        call_far_function(village_select, 1, frame_arg_word(9));
    int16_t left = 0, top = 0, first_y = 0;
    WW(SS, (uint16_t)(BP - COUNTS), 0);
    WW(SS, (uint16_t)(BP - COUNTS + 2), 0);
    for (int pass = 0; pass < 2; pass++) {
        Analysis a = {pass, 0, top, 0, left};
        if (pass == 0) {
            WW(SS, (uint16_t)(BP - COUNTS), (uint16_t)(RW(SS, (uint16_t)(BP - COUNTS)) + 1));
            WW(SS, (uint16_t)(BP - COUNTS + 2), (uint16_t)(RW(SS, (uint16_t)(BP - COUNTS + 2)) + 1));
            first_y = (int16_t)(SI + 0x14);
        } else {
            int16_t lines = (int16_t)RW(SS, (uint16_t)(BP - COUNTS + 2));
            if (lines < (int16_t)RW(SS, (uint16_t)(BP - COUNTS)))
                lines = (int16_t)RW(SS, (uint16_t)(BP - COUNTS));
            int16_t height = (int16_t)(lines * 0x14 + 6);
            int16_t box_top = (int16_t)(0x64 - (height >> 1));
            call_far_function(message_draw_frame, 6, 0, 0, 0x35, (uint16_t)box_top, 0xd6, (uint16_t)height);
            top = (int16_t)(box_top + 3);
            call_far_function(string_table_entry_far, 1, data_word(ANALYSIS_TITLE));
            FarPointer title = far_pointer_result();
            call_far_function(tiny_text_draw_centered, 6, title.offset, title.segment, 0x38, 0xd0, (uint16_t)(top + 6),
                              data_byte(TEXT_COLOR_DEFAULT));
            left = 0x38;
            first_y = (int16_t)(top + 0x14);
        }
        for (int side = 0; side < 2; side++) {
            a.side = side;
            a.y = first_y;
            a.column = (int16_t)(left + (side ? 0x68 : 2));
            side_lines(&a, (int16_t)(side ? frame_arg_word(1) : frame_arg_word(0)));
        }
    }
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
    call_far_function(wait_for_key_or_click, 0);
    call_far_function(screen_redraw_all, 0);
}

LIFTED_FAR_UNCHECKED(combat_show_analysis) /* void (int attacker, int defender, ..., int x, int y, int attack,
                                             int defence, int colony, int village, 3 debug values) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0xcc);
    PUSH(SI);
    analysis_body();
    SI = POP();
    SP = BP;
    BP = POP();
}
