/* Texts of the status panel (overlay 09): where a unit is, what it is good at. Both return (in AX)
 * what their last call or step left in AX (and DX), as the originals do. */
#include "helpers.h"

/* Appends to the text (a near pointer) where x, y is: off the map, the nation's home port (x is
 * then nation - 20) or the high seas; on the sea lane with `sailing`, the nation's home port (the
 * ship sails there); a colony's name (copied over the text, SELECTED_COLONY set to it, -1 if
 * none: then "(x, y)"). */
static void tile_location(uint16_t text, uint16_t x, uint16_t y, uint16_t nation, uint16_t sailing)
{
    if (!c_map_is_inner_tile(x, y)) {
        if ((int16_t)nation >= 0 && (uint8_t)(nation - x) == 20)
            c_text_append_table_string(text, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        else
            c_text_append_table_string(text, data_word(LABEL_HIGH_SEAS));
        return;
    }
    if (c_map_terrain_type(x, y) == TERRAIN_SEA_LANE && sailing) {
        c_text_append_table_string(text, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        return;
    }
    int16_t colony = (int16_t)CALLF(colony_at, x, y);
    set_data_word(SELECTED_COLONY, U16(colony));
    if (colony >= 0) {
        c_crt_strcpy(text, COLONIES + colony * COLONY_SIZE + COLONY_NAME);
        return;
    }
    c_text_append_open_parenthesis(text);
    c_text_append_number(far_pointer(DS, text), x);
    c_text_append_comma(text);
    c_text_append_number(far_pointer(DS, text), y);
    c_text_append_close_parenthesis(text);
}

NATIVE_FAR uint16_t text_append_tile_location_native(uint16_t text, uint16_t x, uint16_t y, uint16_t nation, uint16_t sailing)
{
    PUSH(BP);   /* (the original's frame) */
    BP = SP;
    tile_location(text, x, y, nation, sailing);
    SP = BP;
    BP = POP();
    return AX;
}

/* Appends to the text the unit's specialty (a free colonist if none) when it shows: a colonist's
 * always, another unit's when it is an expert's or `always`; a veteran soldier or dragoon is
 * "Veteran", a seasoned scout or a Jesuit missionary "Expert". */
NATIVE_FAR uint16_t text_append_unit_specialty_native(uint16_t text, int16_t unit, uint16_t always)
{
    PUSH(BP);   /* (the original's frame: enter 6, 0) */
    BP = SP;
    SP = (uint16_t)(SP - 6);
    int16_t specialty = (int8_t)unit_byte(unit, UNIT_SPECIALTY);
    uint8_t type = unit_type_of(unit);
    if (specialty == NO_SPECIALTY)
        specialty = FREE_COLONIST;
    uint16_t label = data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_NAME));
    AX = label;
    if (type != COLONIST && always == 0 && !c_specialty_is_expert(specialty))
        label = 0xffff;
    if ((type == SOLDIER || type == DRAGOON) && specialty == VETERAN_SOLDIER)
        AX = label = data_word(LABEL_VETERAN);
    if (type == SCOUT && specialty == SEASONED_SCOUT)
        AX = label = data_word(LABEL_EXPERT);
    if (type == MISSIONARY && specialty == JESUIT_MISSIONARY)
        AX = label = data_word(LABEL_EXPERT);
    if ((int16_t)label >= 0)
        c_text_append_table_string(text, label);
    SP = BP;
    BP = POP();
    return AX;
}
