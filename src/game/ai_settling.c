/* The computer players' settling (overlay 13): how much a nation wants new colonies, where its
 * colonists should found them, and the enemies next to a tile. */
#include "ai_strategy.h"
#include "helpers.h"

static int8_t leader_trait(int16_t nation, uint16_t trait)
{
    return (int8_t)data_byte((uint16_t)(LEADER_TRAITS + nation * LEADER_TRAITS_SIZE + trait));
}

/* How much the nation wants more colonies: its people per colony against its ships' holds (an
 * expansionist leader settles more of them), less when its colonies are small; 8 before its
 * first colony, 0 once there are 48 colonies. */
static int16_t expansion_score(int16_t nation)
{
    uint16_t people = data_byte((uint16_t)(NATION_PEOPLE + nation));
    uint16_t colonies = data_byte((uint16_t)(NATION_COLONY_COUNTS + nation));
    if ((int16_t)data_word(COLONY_COUNT) >= 0x30)
        return 0;
    if (colonies < 1 || data_byte((uint16_t)(AI_EXPANDING + nation)) == 0)
        return 8;
    int16_t score = (int16_t)((int16_t)(people - colonies) / (int16_t)(4 - leader_trait(nation, LEADER_EXPANSION)));
    int16_t holds = data_byte((uint16_t)(NATION_SHIP_HOLDS + nation)) >> 1;
    if (score > holds)
        score = (int16_t)(score - ((int16_t)(score - holds + 1) >> 1));
    else if (holds > score)
        score = (int16_t)(score + ((int16_t)(holds - score + 1) >> 1));
    int16_t wanted = (int16_t)(7 - leader_trait(nation, LEADER_EXPANSION) * 3);
    int16_t size = (int16_t)data_word((uint16_t)(NATION_AVERAGE_COLONY_SIZE + nation * 2));
    if (wanted > size)
        score = (int16_t)(score + (int16_t)(-1 - (wanted - size)) * (int16_t)colonies);
    if (score < 0)
        score = 0;
    if (ai_strategy_on(nation)) {
        /* (a strategy's settle_rate scales the wish, its hook has the last word) */
        score = (int16_t)ai_knob_scale(nation, AI_KNOB_SETTLE_RATE, score);
        score = (int16_t)ai_strategy_decide(nation, AI_DECIDE_EXPANSION, score, 0, 0);
        if (score < 0)
            score = 0;
    }
    return score;
}

NATIVE_FAR int16_t ai_nation_expansion_score_native(int16_t nation)
{
    return expansion_score(nation);
}

/* A land region's worth for a colony: +1 for room (a colony or village per 12 tiles), -1 when
 * crowded; +2 with no colonies there, +4 without one of the nation's. */
static int16_t region_colony_score(int16_t nation, int16_t region)
{
    int16_t score = 0;
    if (region < 0)
        return 0;
    int16_t room = (int16_t)((int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)) / 12);
    int16_t settlements = data_byte((uint16_t)(REGION_VILLAGE_COUNTS + region));
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        settlements = (int16_t)(settlements + data_byte((uint16_t)(REGION_COLONY_COUNTS + other * 16 + region)));
    int16_t difference = (int16_t)(room - settlements);
    score = (int16_t)(score + (difference > 0 ? 1 : difference < 0 ? -1 : 0));
    if (data_byte((uint16_t)(REGION_VILLAGE_COUNTS + region)) == settlements)
        score = (int16_t)(score + 2);
    if (data_byte((uint16_t)(REGION_COLONY_COUNTS + nation * 16 + region)) < 1)
        score = (int16_t)(score + 4);
    return score;
}

NATIVE_FAR int16_t ai_region_colony_score_native(int16_t nation, int16_t region)
{
    return region_colony_score(nation, region);
}

/* Against the unit founding a colony where it stands (0 or less): far from the nation's
 * colonies is better, pioneers are kept for their work, soldiers, dragoons and experts for theirs,
 * converts are not to found colonies; long since the last colony counts for it. */
static int16_t founding_modifier(int16_t nation, int16_t unit, int16_t region)
{
    int16_t modifier = 0;
    if (data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) != 0) {
        int16_t found = (int16_t)c_colony_find_nearest(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), nation, region);
        if (found >= 0)
            modifier = (int16_t)((int16_t)data_word(NEAREST_DISTANCE) / ai_knob(nation, AI_KNOB_COLONY_SPACING) - 1);
        else
            modifier = 2;
    }
    if (unit_type_of(unit) == PIONEER)
        modifier = (int16_t)(modifier + 2);
    if (unit_type_of(unit) == SOLDIER)
        modifier = (int16_t)(modifier - 2);
    if (unit_type_of(unit) == DRAGOON)
        modifier = (int16_t)(modifier - 3);
    if (unit_type_of(unit) == COLONIST) {
        modifier = (int16_t)(modifier - 2);
        if (c_specialty_is_expert((int8_t)unit_byte(unit, UNIT_SPECIALTY)))
            modifier = (int16_t)(modifier - 2);
        if (unit_byte(unit, UNIT_SPECIALTY) == INDIAN_CONVERT)
            modifier = (int16_t)(modifier - 20);
    }
    if (expansion_score(nation))
        modifier = (int16_t)(modifier + ((int16_t)(data_word(TURN) -
                                                   data_word((uint16_t)(nation_record(nation) +
                                                                        EUROPEAN_NATION_LAST_COLONY_TURN))) >> 4));
    if (modifier > 0)
        modifier = 0;
    if (ai_strategy_on(nation)) {
        modifier = (int16_t)ai_strategy_decide(nation, AI_DECIDE_FOUNDING, modifier, unit, region);
        if (modifier > 0)
            modifier = 0;
    }
    return modifier;
}

NATIVE_FAR int16_t ai_unit_colony_founding_modifier_native(int16_t nation, int16_t unit, int16_t region)
{
    return founding_modifier(nation, unit, region);
}

NATIVE_FAR int16_t ai_unit_colony_founding_score_native(int16_t nation, int16_t unit)
{
    int16_t region = (int16_t)c_map_land_region(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    int16_t score = (int16_t)(founding_modifier(nation, unit, region) + region_colony_score(nation, region) +
                              expansion_score(nation));
    return score < 0 ? 0 : score;
}

/* The unit of the stack that can found colonies (unit type role 0x40) of the highest type. */
NATIVE_FAR int16_t unit_stack_find_settler_native(int16_t unit)
{
    int16_t found = -1;
    for (; unit >= 0; unit = next_unit_on_tile(unit)) {
        uint8_t type = unit_type_of(unit);
        if ((unit_type_byte(type, UNIT_TYPE_AI_ROLES) & 0x40) && (found < 0 || unit_type_of(found) < type))
            found = unit;
    }
    set_arg_far(0, (uint16_t)unit);     /* (the original walks the stack with its argument, in the call's frame) */
    return found;
}

/* Where a colonist at x, y would best found a colony: the direction (8: where it is) of the
 * free land tile around (or its own) whose land is best and whose neighbours are free (with
 * `regions`, their region's worth and visibility count too). A tile of the nation's with a lone
 * unit is free when that unit is artillery and `artillery` is not set, or the other way round. */
NATIVE_FAR int16_t ai_settler_best_direction_native(int16_t nation, int16_t cx, int16_t cy, int16_t regions, int16_t artillery)
{
    int16_t best = -1, best_direction = 8;
    for (int16_t d = 0; d < 9; d++) {
        int16_t y = (int16_t)(direction_dy(d) + cy);
        int free = 0;
        int16_t x = (int16_t)(direction_dx(d) + cx);
        int16_t owner = (int16_t)c_map_owner_nation(x, y);
        if (owner >= 0) {
            if ((int16_t)c_map_settlement_nation(x, y) < 0 && nation == owner) {
                int16_t unit = stack_at(x, y);
                if (c_unit_stack_total(unit, STACK_UNITS) == 1) {
                    int is_artillery = unit_type_of(unit) == ARTILLERY;
                    if (is_artillery != artillery)
                        free = 1;
                }
            }
        } else
            free = 1;
        if (!c_map_is_inner_tile(x, y) || c_map_is_water(x, y))
            continue;
        if (d != 8 && !free)
            continue;
        uint16_t type = c_map_terrain_type(x, y);
        int16_t score = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + 3));
        for (int16_t e = 0; e < 8; e++) {
            int16_t y2 = (int16_t)(direction_dy(e) + y);
            int16_t x2 = (int16_t)(direction_dx(e) + x);
            if (!c_map_is_inner_tile(x2, y2) || c_map_is_water(x2, y2))
                continue;
            if ((int16_t)c_map_unit_nation(x2, y2) >= 0)
                continue;
            int16_t occupant = (int8_t)c_map_occupant_nation(x2, y2);
            if (occupant >= 0 && occupant < EUROPEAN_NATION_COUNT && is_human_player(occupant) &&
                (c_nation_relation(nation, occupant) & RELATION_PEACE))
                continue;
            if (!regions)
                continue;
            int16_t region = (int16_t)c_map_land_region(x, y);
            int16_t worth = (int16_t)(region_colony_score(nation, region) << 4);
            worth = (int16_t)(worth + (c_map_visibility(x2, y2) & 0x0f));
            score = (int16_t)(score + worth);
        }
        if (best < score) {
            best = score;
            best_direction = d;
        }
    }
    return best_direction;
}

/* The other nation, if the nation is to treat it as an enemy: a European nation always; a tribe
 * when `natives` is set and its alarm is 75% or more, or the unit's village's 128 or more. */
static int16_t enemy_nation(int16_t nation, int16_t other, int16_t natives, int16_t unit)
{
    if (other < EUROPEAN_NATION_COUNT)
        return other;
    if (!natives)
        return -1;
    int hostile = 0;
    int16_t alarm = (int16_t)c_tribe_alarm(other - 4, nation);
    if (alarm >= ai_knob(nation, AI_KNOB_NATIVE_ALARM))
        hostile = 1;
    if (unit >= 0) {
        int16_t village = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
        if ((int16_t)data_word((uint16_t)(VILLAGES + 10 + (village * 9 + nation) * 2)) >= 0x80)
            hostile = 1;
    }
    if (ai_strategy_on(nation))
        hostile = ai_strategy_decide(nation, AI_DECIDE_ENEMY_TRIBE, hostile, other - 4, alarm);
    return hostile ? other : -1;
}

NATIVE_FAR int16_t ai_enemy_nation_native(int16_t nation, int16_t other, int16_t natives, int16_t unit)
{
    return enemy_nation(nation, other, natives, unit);
}

/* An enemy (ai_enemy_nation) next to x, y on the same element (at sea, only warships count),
 * or -1; AI_ADJACENT_EUROPEAN_SETTLEMENT gets the first European nation with a settlement
 * next to it. */
NATIVE_FAR int16_t ai_find_adjacent_enemy_native(int16_t x0, int16_t y0, int16_t nation, int16_t natives)
{
    uint16_t water = c_map_is_water(x0, y0);
    int16_t result = -1;
    set_data_word(AI_ADJACENT_EUROPEAN_SETTLEMENT, 0xffff);
    for (int16_t d = 0; result < 0 && d < 8; d++) {
        int16_t y = (int16_t)(direction_dy(d) + y0);
        int16_t x = (int16_t)(direction_dx(d) + x0);
        if (c_map_is_water(x, y) != water)
            continue;
        int16_t other = (int16_t)c_map_unit_nation(x, y);
        if (other >= 0 && other != nation) {
            int16_t unit = other < EUROPEAN_NATION_COUNT ? -1 : stack_at(x, y);
            result = enemy_nation(nation, other, natives, unit);
            if (result >= 0 && water) {
                int warship = 0;
                for (unit = stack_at(x, y); unit >= 0; unit = next_unit_on_tile(unit)) {
                    uint8_t type = unit_type_of(unit);
                    if (is_ship_type(type) && unit_type_byte(type, UNIT_TYPE_ATTACK) != 0)
                        warship = 1;
                }
                if (!warship)
                    result = -1;
            }
        }
        int16_t settlement = (int16_t)c_map_settlement_nation(x, y);
        if (settlement >= 0 && settlement != nation) {
            result = enemy_nation(nation, settlement, natives, -1);
            if (result < EUROPEAN_NATION_COUNT && (int16_t)data_word(AI_ADJACENT_EUROPEAN_SETTLEMENT) < 0)
                set_data_word(AI_ADJACENT_EUROPEAN_SETTLEMENT, (uint16_t)result);
        }
    }
    return result;
}
