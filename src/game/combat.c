/* Combat (overlay 16): a unit attacks a tile. The defender is chosen from the stack (or the
 * colony's colonists take up arms, or a village's braves); the strengths with their modifiers
 * decide the odds (a computer player only asks for them); the loser's fate (combat_losses.c), the
 * winner's promotion (combat_rewards.c), colonies captured or burned, villages destroyed for their
 * treasure and converts, the natives' raids. */
#include "combat.h"

/* ---- the defender ---- */

/* The stack's best defender against the attacker: the highest defence, then the lowest attack.
 * In a colony only fighting units defend (artillery doubly against natives); in the open,
 * artillery that is not fortified defends badly; on a map tile only ships defend at sea and only
 * land units on land. */
LIFTED_FAR(unit_stack_choose_defender) /* int (int unit, int attacker) */
{
    int16_t stack = (int16_t)arg_far(0), attacker = (int16_t)arg_far(1);
    uint16_t entry = frame_open(0x18);
    int16_t best = -1, filter = 0, colony = 0, water = 0;
    uint16_t best_value = 0;
    /* (the colony flag is left unset for a stack of -1: no units are then looked at) */
    if (stack >= 0) {
        int16_t x = unit_byte(stack, UNIT_X), y = unit_byte(stack, UNIT_Y);
        colony = (int16_t)CALLF(map_colony_nation, U16(x), U16(y)) >= 0;
        if (CALLF(map_is_inner_tile, U16(x), U16(y))) {
            water = (int16_t)CALLF(map_is_water, U16(x), U16(y));
            filter = 1;
        }
    }
    AX = U16(stack);
    for (int16_t unit = (int16_t)CALLF0(unit_first_on_tile); unit >= 0; unit = next_unit_on_tile(unit)) {
        uint16_t attack = CALLF(unit_combat_strength, U16(unit), 0);
        uint8_t defence = (uint8_t)CALLF(unit_defence_strength, U16(unit), U16(attacker));
        uint16_t value = (uint16_t)((defence << 8) - attack + 0xff);
        if (unit_type_of(unit) == ARTILLERY) {
            if (colony) {
                if (unit_nation_of(attacker) >= EUROPEAN_NATION_COUNT)
                    value = (uint16_t)(value << 1);
            } else if (unit_byte(unit, UNIT_ORDERS) != ORDERS_FORTIFY && unit_byte(unit, UNIT_ORDERS) != ORDERS_FORTIFIED)
                value = (uint16_t)(value >> 3);
        }
        if (colony && unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) == 0)
            continue;
        if (filter && water != unit_is_ship(unit))
            continue;
        if (value >= best_value) {
            best_value = value;
            best = unit;
        }
    }
    SP = entry;
    result_word(U16(best));
}
