/* Units (segment 0427): records of UNIT_SIZE bytes at UNITS in the data segment. The units on
 * the same tile form a list (UNIT_PREVIOUS_ON_TILE, UNIT_NEXT_ON_TILE). These functions take
 * their arguments in registers (AX, DX). */
#include "game.h"
#include "lift.h"

static uint16_t unit_field(int16_t unit, uint16_t field)
{
    return data_word((uint16_t)(UNITS + unit * UNIT_SIZE + field));
}

static int16_t first_on_tile(int16_t unit)
{
    if (unit >= 0)
        for (int16_t previous; (previous = (int16_t)unit_field(unit, UNIT_PREVIOUS_ON_TILE)) >= 0;)
            unit = previous;
    return unit;
}

LIFTED_FAR(unit_first_on_tile) /* int (int unit in AX) */
{
    AX = (uint16_t)first_on_tile((int16_t)AX);
}

LIFTED_FAR(unit_last_on_tile) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    if (unit >= 0)
        for (int16_t next; (next = (int16_t)unit_field(unit, UNIT_NEXT_ON_TILE)) >= 0;)
            unit = next;
    AX = (uint16_t)unit;
}

LIFTED_FAR(unit_next_on_tile) /* int (int unit in AX): the next unit, or -1 */
{
    int16_t unit = (int16_t)AX;
    AX = unit >= 0 ? unit_field(unit, UNIT_NEXT_ON_TILE) : (uint16_t)unit;
}

LIFTED_FAR(unit_stack_at) /* int (int x in AX, int y in DX): the first unit on the tile, or -1 */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX;
    int inner = is_inner_tile(x, y);
    if (inner && unit_nation_at(x, y) < 0) {
        AX = 0xffff;
        return;
    }
    int16_t found = -1;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT) && found < 0; unit++)
        if (data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_X)) == (uint8_t)x &&
            data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_Y)) == (uint8_t)y)
            found = unit;
    found = first_on_tile(found);
    if (found < 0 && inner) {
        /* the map says there are units, but none is there: "UNITFLAG" in GAME.TXT */
        call_far_function(message_set_number, 3, 0, (uint16_t)x, x < 0 ? 0xffff : 0);
        call_far_function(message_set_number, 3, 1, (uint16_t)y, y < 0 ? 0xffff : 0);
        uint16_t name = call_far_function(res_05b3_01e0, 1, (uint16_t)unit_nation_at(x, y));
        call_far_function(message_set_table_string, 2, 0, name);
        AX = 0x1ea;     /* "UNITFLAG" */
        DX = 0;
        BX = 0x87c;     /* "GAME" */
        call_far_function(message_show, 0);
    }
    AX = (uint16_t)found;
}

/* The unit's movement points: its type's, and 3 more for ships with Ferdinand Magellan. */
LIFTED_FAR(unit_movement_points) /* char (int unit) */
{
    uint16_t record = (uint16_t)(UNITS + (int16_t)arg_far(0) * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    uint8_t moves = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_MOVES));
    uint16_t nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (call_far_function(nation_has_founding_father, 2, nation, FERDINAND_MAGELLAN) && type >= UNIT_TYPE_CARAVEL &&
        type <= UNIT_TYPE_MAN_O_WAR)
        moves = (uint8_t)(moves + 3);
    return_byte(moves);
}

LIFTED_FAR(unit_restore_moves) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    uint8_t moves = (uint8_t)call_far_function(unit_movement_points, 1, (uint16_t)unit);
    set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_MOVES_LEFT), moves);
    return_byte(moves);
}
