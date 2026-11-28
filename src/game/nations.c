/* Nations (segment 05b3): the 4 European nations' records and the 8 native tribes'. Each holds
 * a byte per other nation for their relations (flags: peace, war, ...). */
#include "game.h"
#include "lift.h"

/* Where the relation of nation `from` with nation `to` is kept. */
static uint16_t relation_offset(int16_t from, int16_t to)
{
    if (from >= EUROPEAN_NATION_COUNT)
        return (uint16_t)(TRIBES + (from - EUROPEAN_NATION_COUNT) * TRIBE_SIZE + TRIBE_RELATIONS + to);
    return (uint16_t)(EUROPEAN_NATIONS + from * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + to);
}

LIFTED_FAR(nation_relation) /* int (int from, int to) */
{
    AX = data_byte(relation_offset((int16_t)arg_far(0), (int16_t)arg_far(1)));
}

LIFTED_FAR(nation_set_relation) /* int (int from, int to, int relation) */
{
    set_data_byte(relation_offset((int16_t)arg_far(0), (int16_t)arg_far(1)), (uint8_t)arg_far(2));
    AX = arg_far(2);
}

/* Whether the European nation has the founding father in its congress: the father's bit (not
 * 0 or 1), 0 for the natives, 1 for "no father" (-1). */
LIFTED_FAR(nation_has_founding_father) /* int (int nation, int father) */
{
    int16_t nation = (int16_t)arg_far(0), father = (int16_t)arg_far(1);
    if (father < 0)
        AX = 1;
    else if (nation >= EUROPEAN_NATION_COUNT)
        AX = 0;
    else
        AX = data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FATHERS +
                                  (father >> 3))) &
             (1 << (father & 7));
}
