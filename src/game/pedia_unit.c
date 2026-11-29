/* The Colonizopedia (overlay 22): a unit type's page.
 *
 * A unit of the type is made for the pictures (display_unit_create, the player's nation, off the
 * map) and deleted afterwards. The free colonist is drawn as each specialist (the servants, the
 * criminals, the converts, then the experts, 17 to a row); the units that a colonist becomes
 * (soldier, pioneer ...) as a free colonist and as the expert; the artillery also damaged. Below:
 * the name, the combat strength (the veteran's or the damaged artillery's in brackets), the moves
 * and the cargo holds. Waits for a key or a click: not checked. */
#include "pedia.h"

static uint16_t unit_rec(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }
static uint8_t unit_field(int16_t unit, uint16_t field) { return data_byte((uint16_t)(unit_rec(unit) + field)); }
static void set_unit_field(int16_t unit, uint16_t field, uint8_t value) { set_data_byte((uint16_t)(unit_rec(unit) + field), value); }
static uint8_t type_field(int16_t unit, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + unit_field(unit, UNIT_TYPE) * UNIT_TYPE_SIZE + field));
}
static uint16_t type_name(int16_t unit)
{
    return data_word((uint16_t)(UNIT_TYPES + unit_field(unit, UNIT_TYPE) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}
/* The types a colonist becomes with tools, muskets, horses ... */
static int is_colonist_role(int16_t unit)
{
    uint8_t type = unit_field(unit, UNIT_TYPE);
    return type == SOLDIER || type == DRAGOON || type == PIONEER || type == SCOUT || type == MISSIONARY;
}

/* The unit at (x, y) at full size (unit_draw: AX the unit, DX flags, BX x). */
static void draw_unit(int16_t unit, int16_t x, int16_t y)
{
    AX = (uint16_t)unit;
    DX = 0;
    BX = (uint16_t)x;
    call_far_function_popping(unit_draw, 3, 100, 0, (uint16_t)y);
}

/* " (and Veteran Soldier)" ... */
static void append_and(uint16_t text, uint16_t name_index)
{
    text_call(text_append_space, text);
    text_call(text_append_open_parenthesis, text);
    text_table_string(text, data_word(LABEL_AND));
    text_call(text_append_space, text);
    text_table_string(text, name_index);
}

LIFTED_FAR_UNCHECKED(pedia_show_unit) /* void (int type) */
{
    pedia_frame_enter(0x62);
    PUSH(SI);
    uint16_t text = (uint16_t)(BP - 0x52);
    int16_t unit = (int16_t)call_far_function(display_unit_create, 4, 0, 0xfffa, 0xfffa, data_word(PLAYER_NATION));
    if (unit < 0) {
        pedia_frame_leave();
        return;
    }
    set_unit_field(unit, UNIT_ORDERS, 0);
    set_unit_field(unit, UNIT_TYPE, (uint8_t)RW(SS, (uint16_t)(BP + 6)));
    set_unit_field(unit, UNIT_SPECIALTY, FREE_COLONIST);
    int16_t y = pedia_draw_title();
    pedia_heading_open(text, type_name(unit));
    y = (int16_t)(y + pedia_heading_close(text, 1, y) + 0xe);
    const int16_t left = 8;
    int16_t x = left, job = 0;
    if (unit_field(unit, UNIT_TYPE) == COLONIST) {
        set_unit_field(unit, UNIT_SPECIALTY, NO_SPECIALTY);
        draw_unit(unit, 8, y);
        x = 0x1a;
        int16_t in_row = 1;
        for (int16_t specialty = INDENTURED_SERVANT; specialty <= INDIAN_CONVERT; specialty++) {
            set_unit_field(unit, UNIT_SPECIALTY, (uint8_t)specialty);
            draw_unit(unit, x, y);
            x = (int16_t)(x + 0x12);
            in_row++;
        }
        for (int16_t specialty = 0; specialty <= SEASONED_SCOUT; specialty++) {
            if (specialty == FREE_COLONIST || specialty == EXPERT_TEACHER)
                continue;
            set_unit_field(unit, UNIT_SPECIALTY, (uint8_t)specialty);
            draw_unit(unit, x, y);
            x = (int16_t)(x + 0x12);
            if (++in_row >= 0x11) {
                in_row = 0;
                x = left;
                y = (int16_t)(y + 0x14);
            }
        }
    } else if (is_colonist_role(unit)) {
        job = (int16_t)call_far_function(unit_job, 1, (uint16_t)unit);
        set_unit_field(unit, UNIT_SPECIALTY, FREE_COLONIST);
        draw_unit(unit, x, y);
        x = (int16_t)(x + 0x12);
        set_unit_field(unit, UNIT_SPECIALTY, (uint8_t)job);
        if (job == VETERAN_DRAGOON)
            set_unit_field(unit, UNIT_SPECIALTY, VETERAN_SOLDIER);
        draw_unit(unit, x, y);
        x = (int16_t)(x + 0x12);
    } else {
        draw_unit(unit, x, y);
        x = (int16_t)(x + 0x12);
        if (unit_field(unit, UNIT_TYPE) == ARTILLERY) {
            set_unit_field(unit, UNIT_STATUS, (uint8_t)(unit_field(unit, UNIT_STATUS) | UNIT_STATUS_DAMAGED));
            draw_unit(unit, x, y);
            x = (int16_t)(x + 0x12);
            set_unit_field(unit, UNIT_STATUS, (uint8_t)(unit_field(unit, UNIT_STATUS) & 0x7f));
        }
    }

    /* "Soldier (and Veteran Soldier)", "Artillery (and Damaged Artillery" */
    text_clear(text);
    text_table_string(text, type_name(unit));
    if (is_colonist_role(unit)) {
        append_and(text, data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_EXPERT_NAME)));
        text_call(text_append_close_parenthesis, text);
    }
    if (unit_field(unit, UNIT_TYPE) == ARTILLERY) {
        append_and(text, data_word(LABEL_DAMAGED));
        text_call(text_append_space, text);
        text_table_string(text, type_name(unit));
    }
    tiny_text_colored(text, x, (int16_t)(y + 6), text_colour());
    y = (int16_t)(y + 0x18);
    x = left;

    /* "Combat: 2   (Attack: +3 Damaged: -2)   Moves: 1   (Cargo Holds: 2)" */
    text_clear(text);
    text_table_string(text, data_word(LABEL_COMBAT));
    text_call(text_append_colon, text);
    text_number(text, type_field(unit, UNIT_TYPE_COMBAT));
    if (unit_field(unit, UNIT_TYPE) == ARTILLERY) {
        text_spaces(text, 3);
        text_call(text_append_open_parenthesis, text);
        text_table_string(text, data_word(LABEL_ATTACK));
        text_call(text_append_colon, text);
        text_call(text_append_plus, text);
        text_number(text, (uint16_t)(type_field(unit, UNIT_TYPE_ATTACK) - type_field(unit, UNIT_TYPE_COMBAT)));
        text_call(text_append_space, text);
        text_table_string(text, data_word(LABEL_DAMAGED));
        text_call(text_append_colon, text);
        text_call(text_append_minus, text);
        text_number(text, 2);
        text_call(text_append_close_parenthesis, text);
    } else if (unit_field(unit, UNIT_TYPE) == SOLDIER || unit_field(unit, UNIT_TYPE) == DRAGOON) {
        text_spaces(text, 3);
        text_call(text_append_open_parenthesis, text);
        text_table_string(text, data_word(LABEL_VETERAN));
        text_call(text_append_colon, text);
        text_number(text, (uint16_t)((int16_t)(type_field(unit, UNIT_TYPE_ATTACK) * 3) >> 1));
        text_call(text_append_close_parenthesis, text);
    }
    text_spaces(text, 3);
    text_table_string(text, data_word(LABEL_MOVES));
    text_call(text_append_colon, text);
    text_number(text, (uint16_t)(type_field(unit, UNIT_TYPE_MOVES) / 3));
    if (type_field(unit, UNIT_TYPE_CARGO)) {
        text_spaces(text, 3);
        text_call(text_append_open_parenthesis, text);
        text_table_string(text, data_word(LABEL_CARGO_HOLDS));
        text_call(text_append_colon, text);
        text_number(text, type_field(unit, UNIT_TYPE_CARGO));
        text_call(text_append_close_parenthesis, text);
    }
    tiny_text_colored(text, x, y, text_colour());

    pedia_show_page(text, PEDIA_SECTION_UNIT, RW(SS, (uint16_t)(BP + 6)), (int16_t)(y + 0xc), type_name(unit));
    call_far_function(unit_delete, 1, (uint16_t)(data_word(UNIT_COUNT) - 1));
    pedia_frame_leave();
}
