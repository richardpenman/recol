/* The map revealed to a nation (segment 03f1): the tiles a unit or a colony sees, the units and
 * colonies on them noted as seen, the land claimed for the nation where no one holds it. */
#include "frame.h"

static void mark_visible(int16_t x, int16_t y, uint16_t nation)
{
    FarPointer visibility = layer_byte(map_visibility_pointer, x, y);
    set_far_byte(visibility, 0, (uint8_t)(far_byte(visibility, 0) | (uint8_t)(1 << ((nation + 4) & 0x1f))));
}

/* A tile seen by the nation (AX, DX the tile, BX the nation): its visibility bit, the land claimed
 * for the nation when no one holds it (and it has no rumour), the units on it seen (when `far`, not
 * those of a European nation) and the colony on it seen. Near. */
LIFTED_NEAR_POPPING(map_reveal_tile, 2) /* void (int x in AX, int y in DX, int nation in BX, int far) */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX;
    uint16_t nation = BX, far = arg_near(0);
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 2);
    PUSH(BX);
    mark_visible(x, y, nation);
    if ((int8_t)CALLF(map_occupant_nation, U16(x), U16(y)) < 0 && !CALLF(map_has_rumour, U16(x), U16(y)))
        CALLF(map_set_occupant_nation, U16(x), U16(y), nation);
    AX = U16(x);
    DX = U16(y);
    int16_t stack = (int16_t)CALLF0(unit_stack_at);
    if (!far || (data_byte((uint16_t)(UNITS + stack * UNIT_SIZE + UNIT_NATION)) & 0xf) < 4)
        CALLF(unit_stack_set_seen_by, U16(stack), nation);
    int16_t colony = (int16_t)CALLF(colony_at, U16(x), U16(y));
    if (colony >= 0)
        CALLF(colony_update_seen_by_nation, U16(colony), nation);
    SP = BP;
    BP = POP();
    result_none();
}

/* The tiles within 5 of the colony seen by the nation; the colonies among them seen with their
 * population and stockade unknown until they are looked at. (The colony argument ends as the
 * last colony_at's answer, as in the original.) */
LIFTED_FAR(colony_reveal_area) /* void (int colony, int nation) */
{
    uint16_t record = (uint16_t)(COLONIES + arg_far(0) * COLONY_SIZE);
    int16_t cx = data_byte((uint16_t)(record + COLONY_X)), cy = data_byte((uint16_t)(record + COLONY_Y));
    uint16_t nation = arg_far(1);
    for (int16_t x = (int16_t)(cx - 5); x <= cx + 5; x++)
        for (int16_t y = (int16_t)(cy - 5); y <= cy + 5; y++) {
            if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
                continue;
            mark_visible(x, y, nation);
            int16_t colony = (int16_t)CALLF(colony_at, U16(x), U16(y));
            set_arg_far(0, U16(colony));
            if (colony >= 0) {
                uint16_t seen = (uint16_t)(COLONIES + colony * COLONY_SIZE + nation);
                if (data_byte((uint16_t)(seen + COLONY_POPULATION_SEEN)) == 0) {
                    set_data_byte((uint16_t)(seen + COLONY_POPULATION_SEEN), 1);
                    set_data_byte((uint16_t)(seen + COLONY_STOCKADE_SEEN), 0);
                }
            }
        }
    result_none();
}

/* The tiles within `radius` of (AX, DX) seen by the nation (BX): next to it all; farther, only the
 * water from a ship (`water`), or the land of the same land mass. The first time a human player's
 * unit is next to the Pacific, its "first" is shown. Near. */
LIFTED_NEAR_POPPING(map_reveal_around, 4) /* void (int x in AX, int y in DX, int nation in BX, int water,
                                             int radius) */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX, nation = (int16_t)BX;
    uint16_t water = arg_near(0);
    int16_t radius = (int16_t)arg_near(1);
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0xc);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    if (CALLF(map_is_inner_tile, U16(x), U16(y)) && nation < 4) {
        int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
        for (int16_t dy = (int16_t)-radius; dy <= radius; dy++)
            for (int16_t dx = (int16_t)-radius; dx <= radius; dx++) {
                int16_t tx = (int16_t)(x + dx), ty = (int16_t)(y + dy);
                if (!CALLF(map_is_inner_tile, U16(tx), U16(ty)))
                    continue;
                int far = (dy > 0 ? dy : -dy) > 1 || (dx > 0 ? dx : -dx) > 1;
                if (far) {
                    uint16_t is_water = CALLF(map_is_water, U16(tx), U16(ty));
                    if (is_water != water)
                        continue;
                    if (!is_water && (int16_t)CALLF(map_land_region, U16(tx), U16(ty)) != region)
                        continue;
                } else if (!data_word(PACIFIC_SEEN) && nation < 4 &&
                           data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0 &&
                           CALLF(map_is_water, U16(tx), U16(ty)) &&
                           (CALLF(map_flags, U16(tx), U16(ty)) & TILE_PACIFIC)) {
                    set_data_word(PACIFIC_SEEN, 1);
                    CALLF(first_event_show, FIRST_EVENT_PACIFIC);
                }
                AX = U16(tx);
                DX = U16(ty);
                BX = U16(nation);
                call_near_function_popping(map_reveal_tile, 1, (uint16_t)far);
            }
    }
    SP = BP;
    BP = POP();
    result_none();
}

/* The tiles a unit (AX) sees within the radius (DX). */
LIFTED_FAR(unit_reveal_map_around) /* void (int unit in AX, int radius in DX) */
{
    uint16_t record = (uint16_t)(UNITS + AX * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    uint16_t radius = DX;
    AX = data_byte((uint16_t)(record + UNIT_X));
    BX = data_byte((uint16_t)(record + UNIT_NATION)) & 0xf;
    DX = data_byte((uint16_t)(record + UNIT_Y));
    call_near_function_popping(map_reveal_around, 2, type >= CARAVEL && type <= MAN_O_WAR, radius);
    result_none();
}
