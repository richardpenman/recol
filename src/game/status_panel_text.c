/* Texts of the status panel (overlay 09): where a unit is, what it is good at. Both leave in AX
 * (and DX) what their last call or step left there, as the originals do. */
#include "helpers.h"

/* Appends to the text (a near pointer) where x, y is: off the map, the nation's home port (x is
 * then nation - 20) or the high seas; on the sea lane with `sailing`, the nation's home port (the
 * ship sails there); a colony's name (copied over the text, SELECTED_COLONY set to it, -1 if
 * none: then "(x, y)"). */
static void tile_location(uint16_t text, uint16_t x, uint16_t y, uint16_t nation, uint16_t sailing)
{
    if (!CALLF(map_is_inner_tile, x, y)) {
        if ((int16_t)nation >= 0 && (uint8_t)(nation - x) == 20)
            CALLF(text_append_table_string, text, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        else
            CALLF(text_append_table_string, text, data_word(LABEL_HIGH_SEAS));
        return;
    }
    if (CALLF(map_terrain_type, x, y) == TERRAIN_SEA_LANE && sailing) {
        CALLF(text_append_table_string, text, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        return;
    }
    int16_t colony = (int16_t)CALLF(colony_at, x, y);
    set_data_word(SELECTED_COLONY, U16(colony));
    if (colony >= 0) {
        CALLF(crt_strcpy, text, U16(COLONIES + colony * COLONY_SIZE + COLONY_NAME));
        return;
    }
    CALLF(text_append_open_parenthesis, text);
    CALLF(text_append_number, text, DS, x);
    CALLF(text_append_comma, text);
    CALLF(text_append_number, text, DS, y);
    CALLF(text_append_close_parenthesis, text);
}

LIFTED_FAR(text_append_tile_location) /* (char *text, int x, int y, int nation, int sailing) */
{
    uint16_t text = arg_far(0), x = arg_far(1), y = arg_far(2), nation = arg_far(3), sailing = arg_far(4);
    PUSH(BP);   /* (the original's frame) */
    BP = SP;
    tile_location(text, x, y, nation, sailing);
    SP = BP;
    BP = POP();
}

/* Appends to the text the unit's specialty (a free colonist if none) when it shows: a colonist's
 * always, another unit's when it is an expert's or `always`; a veteran soldier or dragoon is
 * "Veteran", a seasoned scout or a Jesuit missionary "Expert". */
LIFTED_FAR(text_append_unit_specialty) /* (char *text, int unit, int always) */
{
    int16_t unit = (int16_t)arg_far(1);
    uint16_t text = arg_far(0), always = arg_far(2);
    PUSH(BP);   /* (the original's frame: enter 6, 0) */
    BP = SP;
    SP = (uint16_t)(SP - 6);
    int16_t specialty = (int8_t)unit_byte(unit, UNIT_SPECIALTY);
    uint8_t type = unit_type_of(unit);
    if (specialty == NO_SPECIALTY)
        specialty = FREE_COLONIST;
    uint16_t label = data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_NAME));
    AX = label;
    if (type != COLONIST && always == 0 && !CALLF(specialty_is_expert, U16(specialty)))
        label = 0xffff;
    if ((type == SOLDIER || type == DRAGOON) && specialty == VETERAN_SOLDIER)
        AX = label = data_word(LABEL_VETERAN);
    if (type == SCOUT && specialty == SEASONED_SCOUT)
        AX = label = data_word(LABEL_EXPERT);
    if (type == MISSIONARY && specialty == JESUIT_MISSIONARY)
        AX = label = data_word(LABEL_EXPERT);
    if ((int16_t)label >= 0)
        CALLF(text_append_table_string, text, label);
    SP = BP;
    BP = POP();
}
