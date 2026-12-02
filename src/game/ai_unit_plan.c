/* A computer player's unit thinks (overlay 13, ai_unit_plan): where to found a colony, to go, to
 * explore, what to attack, what to carry, whom to visit. It decides by setting the unit's plan
 * (UNIT_AI_PLAN, a letter), orders and destination, or a direction to move in.
 *
 * The original is one function of some 15 KB with many exits into shared tails; this follows its
 * flow closely (the labels are its addresses). Its locals live in an array indexed by their offset
 * below BP, initialised from what the stack held there, as the original reads some of them before
 * setting them. */
#include <string.h>

#include "helpers.h"
#include "game/fixes.h"


static int16_t frame_locals[0x78];
static uint8_t loads[16];           /* a ship's goods, by cargo (the original's local at bp - 0xc6) */
#define V(offset) frame_locals[(offset) / 2]

static int16_t arg_unit;            /* the argument, which the original also uses as a variable */
static uint16_t arg_address;        /* where it is on the stack */
static uint16_t frame_bp;

static void set_unit(int16_t unit)
{
    arg_unit = unit;
    WW(SS, arg_address, (uint16_t)unit);
}

static void set_goto(int16_t unit, uint8_t plan, uint8_t x, uint8_t y)
{
    set_unit_byte(unit, UNIT_AI_PLAN, plan);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_AI_GO_TO);
    set_unit_byte(unit, UNIT_GOTO_X, x);
    set_unit_byte(unit, UNIT_GOTO_Y, y);
}

/* The population a colony of the selected colony's town hall level should have (the original
 * calls a small unnamed function of segment 05eb for it). */
static int16_t colony_size_wanted(void)
{
    switch (CALLF0(selected_colony_town_hall_level)) {
    case 1: return 4;
    case 2: return 8;
    case 3: return 0xc;
    default: return 0x20;
    }
}

#define X V(0x86)
#define Y V(0x92)
#define NATION V(0xe4)
#define DIRECTION V(0x74)
#define UNIT arg_unit

static int16_t plan(void)
{
    uint8_t type;
    int16_t r;
    V(0xb6) = 1;
    V(0x8c) = V(0x10) = V(0xac) = 0;
    NATION = (int16_t)(unit_byte(UNIT, UNIT_NATION) & 0x0f);
    {
        uint8_t orders = unit_byte(UNIT, UNIT_ORDERS);
        if (orders != ORDERS_NONE && orders != ORDERS_FORTIFY && orders != ORDERS_FORTIFIED && orders < 10)
            goto L_5a78;
    }
    X = unit_byte(UNIT, UNIT_X);
    Y = unit_byte(UNIT, UNIT_Y);
    DIRECTION = 8;
    V(0x62) = unit_type_of(UNIT);
    if (!CALLF(map_is_inner_tile, U16(X), U16(Y))) {
        set_unit_byte(UNIT, UNIT_AI_PLAN, '@');
        goto L_5a78;
    }
    V(0x4) = unit_byte(UNIT, UNIT_AI_PLAN) == 't' || unit_byte(UNIT, UNIT_AI_PLAN) == 'i';
    V(0x18) = (int16_t)CALLF(map_open_tile_near_foreigners, U16(X), U16(Y), U16(NATION));
    V(0xe2) = (int16_t)CALLF(colony_find_nearest, U16(X), U16(Y), 0xffff, 0xffff);
    V(0x72) = (int16_t)data_word(NEAREST_DISTANCE);
    V(0x70) = (int16_t)CALLF(map_land_region, data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
    V(0x60) = (int16_t)CALLF(colony_find_nearest, U16(X), U16(Y), U16(NATION), 0xffff);
    V(0x2c) = (int16_t)data_word(NEAREST_DISTANCE);
    if (V(0x60) >= 0)
        V(0x2a) = (int16_t)CALLF(map_land_region, data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
    else
        V(0x2a) = -2;
    V(0xaa) = (int16_t)CALLF(village_find_nearest, U16(X), U16(Y), 0xffff, 0xffff);
    V(0x9e) = (int16_t)data_word(NEAREST_DISTANCE);
    V(0x9c) = (int16_t)CALLF(map_land_region, data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1)));
    V(0x52) = (int16_t)CALLF(percent_quarter, CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(NATION)));
    V(0x3c) = (int16_t)data_word((uint16_t)(selected_village() + NATION * 2 + 0xa));
    V(0x50) = (int16_t)CALLF(colony_find_nearest, U16(X), U16(Y), U16(NATION), 0xfffe);
    V(0x3a) = (int16_t)data_word(NEAREST_DISTANCE);
    V(0x32) = is_ship_type(unit_type_of(UNIT));
    V(0xa8) = (int16_t)CALLF(map_terrain_type, U16(X), U16(Y));
    V(0x8e) = V(0xa8) == TERRAIN_OCEAN || V(0xa8) == TERRAIN_SEA_LANE;
    V(0x82) = (int16_t)(CALLF(map_terrain, U16(X), U16(Y)) & 0x40);
    V(0x58) = (int16_t)(CALLF(map_flags, U16(X), U16(Y)) & 0x0a);
    V(0x36) = (int16_t)CALLF(map_land_region, U16(X), U16(Y));
    if (V(0x36) >= 0)
        V(0x28) = data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x36)));
    else
        V(0x28) = 5;
    V(0x84) = (int16_t)CALLF(map_special_resource, U16(X), U16(Y));
    V(0x12) = (int16_t)CALLF(ai_unit_colony_founding_score, U16(NATION), U16(UNIT));
    /* V(0x68): the unit should found a colony */
    V(0x68) = unit_type_of(UNIT) == PIONEER || unit_type_of(UNIT) == COLONIST;
    if (unit_byte(UNIT, UNIT_SPECIALTY) == INDIAN_CONVERT)
        V(0x68) = 0;
    if (unit_type_of(UNIT) == SOLDIER || unit_type_of(UNIT) == DRAGOON) {
        if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_NONE)
            V(0x68) = 1;
        if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_AI_GO_TO &&
            (int16_t)CALLF(map_distance_between, U16(X), U16(Y), unit_byte(UNIT, UNIT_GOTO_X), unit_byte(UNIT, UNIT_GOTO_Y)) > 12)
            V(0x68) = 1;
        if ((int16_t)CALLF(ai_region_colony_score, U16(NATION), U16(V(0x36))) > 2)
            V(0x68) = 1;
        if ((int16_t)CALLF(ai_find_adjacent_enemy, U16(X), U16(Y), U16(NATION), 0) >= 0)
            V(0x68) = 0;
        if (unit_byte(UNIT, UNIT_SPECIALTY) == VETERAN_SOLDIER)
            V(0x68) = 0;
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x36))) == 0 &&
            data_byte((uint16_t)(REGION_ATTACK + NATION * 16 + V(0x36))) < 8)
            V(0x68) = 1;
        if (unit_type_of(UNIT) == DRAGOON && (data_byte((uint16_t)(REGION_FLAGS + V(0x36))) & 4))
            V(0x68) = 0;
    }
    if (unit_type_of(UNIT) == SCOUT) {
        if (unit_byte(UNIT, UNIT_AI_PLAN) == '2')
            V(0x68) = 1;
        if (V(0x28) == 0)
            V(0x68) = 0;
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x36))) == 0 && (int16_t)data_word(TURN) % 15 == 0)
            V(0x68) = 1;
        if (V(0x2c) > 12 && V(0x72) > 2)
            V(0x68) = 1;
        if ((int16_t)CALLF(ai_find_adjacent_enemy, U16(X), U16(Y), U16(NATION), 0) >= 0 || (int16_t)data_word(YEAR) > 1650)
            V(0x68) = 0;
    }
    if (!V(0x32) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 && (int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) < 0 && V(0x2c) <= 8 &&
        V(0x2a) == V(0x36))
        set_unit_byte(UNIT, UNIT_HOME_VILLAGE, (uint8_t)V(0x60));
    V(0x68) = V(0x68) && V(0x12) ? 1 : 0;
    if (unit_type_of(UNIT) == COLONIST && V(0x2c) == 0) {
        CALLF(colony_select, U16(V(0x60)));
        if (data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 0x10)
            V(0x68) = 0;
    }
    if (V(0x68) && V(0x36) >= 0) {
        int16_t most = unit_type_of(UNIT) < 1 ? 2 : 3;
        uint16_t sent = (uint16_t)(AI_REGION_SETTLERS + V(0x36));
        set_data_byte(sent, (uint8_t)(data_byte(sent) + 1));
        if (most < data_byte(sent))
            V(0x68) = 0;
    }
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        V(0x68) = 0;
    /* V(0xca), V(0xda): a warship may go raiding */
    V(0xca) = 1;
    if (unit_type_of(UNIT) == MAN_O_WAR)
        V(0xca) = 0;
    if (unit_type_of(UNIT) == FRIGATE) {
        V(0xb4) = (int16_t)(data_byte((uint16_t)(NATION_SHIP_HOLDS + NATION)) -
                            data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + NATION * 0x13 + unit_type_of(UNIT))) * 3 -
                            data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + NATION * 0x13 + PRIVATEER)));
        if (V(0xb4) >= 4)
            V(0xca) = 0;
        if (CALLF(map_find_adjacent_foreign_nation, U16(X), U16(Y), U16(NATION)))
            V(0xca) = 0;
    }
    if (unit_type_of(UNIT) == PRIVATEER)
        V(0xca) = data_byte(AI_COLONIES_NEAR_PRIVATEERS) > 1 || (int16_t)data_word(AI_POPULATION_NEAR_PRIVATEERS) > 6;
    V(0xda) = V(0xca);
    if (unit_type_of(UNIT) == MAN_O_WAR &&
        ((UNIT & 1) || data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + NATION * 0x13 + MAN_O_WAR)) == 1))
        V(0xda) = 1;
    if (V(0xac))
        goto_debug(0x1742, 0, 0, 0);     /* "AI1" */
    /* a soldier of a colony that wants defenders goes home */
    if (!V(0x32) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 && unit_type_of(UNIT) != DRAGOON && unit_type_of(UNIT) != CAVALRY &&
        V(0x2c) == 0) {
        CALLF(colony_select, U16(V(0x60)));
        if ((int8_t)data_byte((uint16_t)(selected_colony() + COLONY_AI_DEFENDERS_WANTED)) > 0 || unit_byte(UNIT, UNIT_AI_PLAN) == 'A') {
            V(0x56) = 0;
            V(0xa4) = UNIT;
            AX = (uint16_t)UNIT;
            for (set_unit((int16_t)CALLF0(unit_first_on_tile)); UNIT >= 0; set_unit(next_unit_on_tile(UNIT))) {
                type = unit_type_of(UNIT);
                if (unit_type_byte(type, UNIT_TYPE_ATTACK) > 1 && !is_ship_type(type) && unit_type_of(UNIT) != DRAGOON &&
                    unit_type_of(UNIT) != CAVALRY)
                    V(0x56)++;
            }
            set_unit(V(0xa4));
            if (unit_byte(UNIT, UNIT_AI_PLAN) == 'A')
                goto L_5899;
            if (V(0x56) <= 1)
                goto L_5888;
            V(0x8c) = 1;
            goto L_4d2e;
        }
    }
    if (V(0xac))
        goto_debug(0x1746, 0, 0, 0);     /* "AI2" */
    if (V(0x28) == 0 && V(0x4) == 0 && V(0x32) == 0 &&
        (unit_type_of(UNIT) == PIONEER || unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1) && V(0x2a) == V(0x36)) {
        if (V(0x2c) != 0) {
            CALLF(colony_select, U16(V(0x60)));
            set_goto(UNIT, 'V', data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
            goto L_5a78;
        }
        set_unit_byte(UNIT, UNIT_AI_PLAN, 'V');
        goto L_5899;
    }
    if (V(0xac))
        goto_debug(0x174a, 0, 0, 0);     /* "AI3" */
    /* a scout next to a village visits it */
    if (unit_type_of(UNIT) == SCOUT && V(0x9e) == 1 && !(data_byte((uint16_t)(selected_village() + 3)) & 8) && V(0x52) < 25 &&
        V(0x3c) == 0) {
        AX = (uint16_t)(data_byte(selected_village()) - X);
        DX = (uint16_t)(data_byte((uint16_t)(selected_village() + 1)) - Y);
        DIRECTION = (int16_t)CALLF0(direction_from_delta);
        set_unit_byte(UNIT, UNIT_AI_PLAN, 'L');
        goto L_589e;
    }
    if (V(0xac))
        goto_debug(0x174e, 0, 0, 0);     /* "AI4" */
    /* a colonist without a specialty next to a village goes to learn */
    if (CALLF(unit_can_join_colony, U16(UNIT))) {
        type = unit_type_of(UNIT);
        if (unit_type_byte(type, UNIT_TYPE_ATTACK) <= 1 && type != SCOUT && type != MISSIONARY &&
            (unit_byte(UNIT, UNIT_SPECIALTY) == NO_SPECIALTY || unit_byte(UNIT, UNIT_SPECIALTY) == INDENTURED_SERVANT) &&
            V(0x9e) == 1 && !(data_byte((uint16_t)(selected_village() + 3)) & 2) && V(0x52) < 25 && V(0x3c) < 0x40) {
            AX = (uint16_t)(data_byte(selected_village()) - X);
            DX = (uint16_t)(data_byte((uint16_t)(selected_village() + 1)) - Y);
            DIRECTION = (int16_t)CALLF0(direction_from_delta);
            set_unit_byte(UNIT, UNIT_AI_PLAN, 'L');
            goto L_589e;
        }
    }
    V(0x40) = (int16_t)CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 6);
    if (V(0x68))
        CALLF(ai_local_goals_clear_near, U16(NATION), 6, U16(X), U16(Y), 0);
L_2947:
    if (V(0xac))
        goto_debug(0x1752, 0, 0, 0);     /* "AI5" */
    /* looking for a place to found a colony around */
    if (V(0x68)) {
        if (unit_byte(UNIT, UNIT_AI_SEARCH_WAIT) != 0) {
            set_unit_byte(UNIT, UNIT_AI_SEARCH_WAIT, (uint8_t)(unit_byte(UNIT, UNIT_AI_SEARCH_WAIT) - 1));
            goto L_2e70;
        }
        set_unit_byte(UNIT, UNIT_AI_SEARCH_DIRECTION, 0xff);
        if (V(0x12) && unit_byte(UNIT, UNIT_AI_SEARCH_SCORE) < 0x7f)
            set_unit_byte(UNIT, UNIT_AI_SEARCH_SCORE, (uint8_t)(unit_byte(UNIT, UNIT_AI_SEARCH_SCORE) + 1));
        V(0x10) = (int16_t)((data_byte((uint16_t)(AI_REGION_THREATS + V(0x36))) << 3) + unit_byte(UNIT, UNIT_AI_SEARCH_SCORE));
    }
    if (!V(0x68))
        goto L_2e70;
    DIRECTION = 8;
    V(0xe0) = -999;
    V(0xa) = 0;
    V(0xdc) = 3;
    {
        int16_t farmland = (int16_t)data_word((uint16_t)(REGION_FARMLAND_COUNTS + V(0x36) * 2));
        if (farmland <= 8)
            V(0xdc) = 0;
        else if (farmland <= 0x18)
            V(0xdc) = 1;
        else if (farmland <= 0x30)
            V(0xdc) = 2;
    }
    V(0xc8) = 3;
    if (V(0x10) >= 0x20)
        V(0xc8) = 2;
    if (V(0x10) >= 0x40)
        V(0xc8) = 1;
    V(0x1a) = (int16_t)(Y - V(0xc8));
L_2df5:
    if ((int16_t)(Y + V(0xc8)) < V(0x1a))
        goto L_2e10;
    V(0x16) = (int16_t)(X - V(0xc8));
    goto L_2a5c;
L_2a59:
    V(0x16)++;
L_2a5c:
    if ((int16_t)(X + V(0xc8)) < V(0x16)) {
        V(0x1a)++;
        goto L_2df5;
    }
    if (!CALLF(map_is_inner_tile, U16(V(0x16)), U16(V(0x1a))))
        goto L_2a59;
    V(0x5a) = (int16_t)CALLF(map_owner_nation, U16(V(0x16)), U16(V(0x1a)));
    if (V(0x5a) >= 0 && V(0x5a) != NATION)
        goto L_2a59;
    if ((int16_t)CALLF(map_land_region, U16(V(0x16)), U16(V(0x1a))) != V(0x36))
        goto L_2a59;
    V(0x4a) = (int16_t)(CALLF(map_visibility, U16(V(0x16)), U16(V(0x1a))) & 0x0f);
    V(0x26) = (int16_t)(V(0x4a) << 2);
    if (V(0x16) == 0 && V(0x1a) == 0)
        V(0x26) = (int16_t)(V(0x26) + 0x10);
    if (CALLF(map_terrain_type, U16(V(0x16)), U16(V(0x1a))) == TERRAIN_MOUNTAINS)
        goto L_2a59;
    V(0x1e) = (int16_t)CALLF(tile_next_to_water, U16(V(0x16)), U16(V(0x1a)));
    if (V(0x1e) && (uint8_t)CALLF(map_region, data_word(WATER_NEIGHBOUR_X), data_word(WATER_NEIGHBOUR_Y)) != 1)
        V(0x1e) = 0;
    if (!V(0x1e)) {
        V(0x4a) = 0;
        if (V(0x4e) == 8)
            V(0x26) = 0;
        goto L_2a59;
    }
    /* a coastal tile: the colonies near it */
    CALLF(colony_find_nearest, U16(V(0x16)), U16(V(0x1a)), 0xffff, U16(V(0x36)));
    if ((int16_t)data_word(SELECTED_COLONY) >= 0) {
        int16_t distance = (int16_t)data_word(NEAREST_DISTANCE);
        if (distance <= 1)
            goto L_2a59;
        if (data_byte((uint16_t)(selected_colony() + COLONY_NATION)) != (uint8_t)NATION) {
            if (distance == 2)
                V(0x26) = (int16_t)(V(0x26) - 0x14);
            V(0xa0) = 7;
            if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x36))) < 1)
                V(0xa0) = 5;
            V(0x30) = distance;
            if (distance < V(0xa0))
                V(0x26) = (int16_t)(V(0x26) + (int16_t)((distance - V(0xa0)) * (V(0xa0) - distance)));
        } else {
            if (distance == 2)
                goto L_2a59;
            V(0xa0) = 9;
            V(0x30) = distance;
            if (distance < 9)
                V(0x26) = (int16_t)(V(0x26) + (int16_t)((9 - distance) * (distance - 9)));
        }
    }
    CALLF(colony_select, U16(V(0xe2)));
    /* no colony being founded by another unit around */
    V(0x8) = 1;
    V(0xa4) = UNIT;
    for (V(0x6e) = 0; V(0x8) && V(0x6e) < 9; V(0x6e)++) {
        V(0x1c) = (int16_t)(V(0x1a) + direction_dy(V(0x6e)));
        V(0xc) = (int16_t)(V(0x16) + direction_dx(V(0x6e)));
        for (set_unit(stack_at(V(0xc), V(0x1c))); UNIT >= 0; set_unit(next_unit_on_tile(UNIT)))
            if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_BUILD_COLONY && V(0xa4) != UNIT)
                V(0x8) = 0;
    }
    set_unit(V(0xa4));
    if (!V(0x8))
        goto L_2a59;
    /* natives near it */
    CALLF(village_find_nearest, U16(V(0x16)), U16(V(0x1a)), 0xffff, 0xffff);
    if ((int16_t)data_word(SELECTED_VILLAGE) >= 0) {
        V(0x5e) = (int16_t)CALLF(map_land_region, data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1)));
        V(0x30) = (int16_t)data_word(NEAREST_DISTANCE);
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e))) == 0)
            V(0x30) = (int16_t)(data_word(NEAREST_DISTANCE) + 1);
        if (V(0x30) < 6) {
            r = (int16_t)CALLF(percent_quarter, CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(NATION)));
            V(0x6a) = (int16_t)((data_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LEVEL)) + r + 3) << 1);
            if (V(0x5e) != V(0x36))
                V(0x6a) = (int16_t)(V(0x6a) >> 1);
            V(0xd2) = (int16_t)(V(0x6a) >> 1);
            if (V(0x30) <= 4)
                V(0xd2) = (int16_t)(V(0xd2) + V(0x6a));
            if (V(0x30) <= 3)
                V(0xd2) = (int16_t)(V(0xd2) + (V(0x6a) << 1));
            if (V(0x30) <= 2)
                V(0xd2) = (int16_t)(V(0xd2) + (V(0x6a) << 2));
            if (V(0x30) <= 1)
                V(0xd2) = (int16_t)(V(0xd2) + (V(0x6a) << 3));
            if (data_byte((uint16_t)(selected_village() + 3)) & 4)
                V(0xd2) = (int16_t)(V(0xd2) << 1);
            if (NATION == 1)
                V(0xd2) = (int16_t)(V(0xd2) >> 1);
            if (CALLF(nation_has_founding_father, U16(NATION), POCAHONTAS))
                V(0xd2) = (int16_t)(V(0xd2) >> 1);
            if (NATION == 2)
                V(0xd2) = (int16_t)(V(0xd2) >> 2);
            if (V(0x10) > 0x28)
                V(0xd2) = (int16_t)(V(0xd2) >> 1);
            V(0xd2) = (int16_t)(V(0xd2) - data_byte((uint16_t)(REGION_ATTACK + NATION * 16 + V(0x5e))));
            if (V(0xd2) < 0)
                V(0xd2) = 0;
            V(0x26) = (int16_t)(V(0x26) - V(0xd2));
        }
    }
    CALLF(village_select, U16(V(0xaa)));
    if (V(0x68) && V(0x4a) >= 4) {
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x36))) == 0)
            V(0x26) = (int16_t)(V(0x26) + (V(0x26) >> 1));
        if (unit_type_of(UNIT) == COLONIST)
            V(0x26) = (int16_t)(V(0x26) << 1);
        V(0x26) = (int16_t)(V(0x26) + (V(0x10) >> (V(0xdc) & 0xff)));
        if (V(0x40))
            V(0x26) = (int16_t)(V(0x26) + 0x10);
    }
    if (V(0x26) < V(0xe0))
        goto L_2a59;
    V(0xe0) = V(0x26);
    V(0xa) = V(0x4a);
    V(0x4c) = V(0x16);
    V(0x5c) = V(0x1a);
    goto L_2a59;
L_2e10:
    if (V(0xa) > 0) {
        if (V(0x68)) {
            if (V(0x4c) == X && V(0x5c) == Y) {
                set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_BUILD_COLONY);
                goto L_5a78;
            }
            set_goto(UNIT, '2', (uint8_t)V(0x4c), (uint8_t)V(0x5c));
            goto L_5a78;
        }
        CALLF(ai_local_goal_add, U16(NATION), U16(X + direction_dx(DIRECTION)), U16(Y + direction_dy(DIRECTION)), 6, 2);
    }
L_2e70:
    if (V(0xac))
        goto_debug(0x1756, 0, 0, 0);     /* "AI6" */
    /* a colonist joins a colony of the region that wants people */
    if (unit_type_of(UNIT) == COLONIST && !V(0x68)) {
        V(0x22) = -1;
        V(0xe0) = 9999;
        for (V(0x8a) = 0; V(0x8a) < (int16_t)data_word(COLONY_COUNT); V(0x8a)++) {
            CALLF(colony_select, U16(V(0x8a)));
            uint16_t record = selected_colony();
            if (data_byte((uint16_t)(record + COLONY_NATION)) != (uint8_t)NATION)
                continue;
            if ((int16_t)CALLF(map_land_region, data_byte(record), data_byte((uint16_t)(record + 1))) != V(0x36))
                continue;
            if (!(data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 0x10) &&
                unit_byte(UNIT, UNIT_SPECIALTY) != INDIAN_CONVERT)
                continue;
            V(0xa2) = (int16_t)colony_size_wanted();
            if (V(0xa2) > 0x10)
                V(0xa2) = 0x10;
            record = selected_colony();
            V(0x26) = (int16_t)((int16_t)CALLF(map_distance_between, U16(X), U16(Y), data_byte(record),
                                               data_byte((uint16_t)(record + 1))) >> 1);
            record = selected_colony();
            V(0x56) = (int16_t)(V(0xa2) - (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION)));
            if (V(0x56) > 0)
                V(0x26) = (int16_t)(V(0x56) * V(0x26));
            if ((int8_t)data_byte((uint16_t)(record + COLONY_POPULATION)) >= (int8_t)(uint8_t)V(0xa2))
                V(0x26) = (int16_t)(V(0x26) << 1);
            r = (int16_t)CALLF(unit_stack_total, U16(stack_at(data_byte(record), data_byte((uint16_t)(record + 1)))), 2);
            r = (int16_t)(r + (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)));
            if (r >= (int16_t)(V(0xa2) + 2))
                continue;
            if (V(0x26) < V(0xe0)) {
                V(0xe0) = V(0x26);
                V(0x22) = V(0x8a);
            }
        }
        if (V(0x22) >= 0) {
            CALLF(colony_select, U16(V(0x22)));
            uint16_t record = selected_colony();
            if (unit_byte(UNIT, UNIT_X) == data_byte(record) && unit_byte(UNIT, UNIT_Y) == data_byte((uint16_t)(record + 1))) {
                CALLF(unit_use_up_moves, U16(UNIT));
                CALLF(colony_unit_join_unchecked, U16(V(0x22)), U16(UNIT));
                return 1;
            }
            set_goto(UNIT, '3', data_byte(record), data_byte((uint16_t)(record + 1)));
            goto L_5a78;
        }
        if (V(0x2c) == 0) {
            /* in a colony with nothing to do: becomes a pioneer */
            set_unit_byte(UNIT, UNIT_AI_PLAN, '=');
            set_unit_byte(UNIT, UNIT_TYPE, PIONEER);
            set_unit_byte(UNIT, UNIT_TOOLS, 0x14);
            CALLF(unit_use_up_moves, U16(UNIT));
            goto L_5a78;
        }
        if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
            V(0x68) = 1;
            goto L_2947;
        }
    }
    if (V(0xac))
        goto_debug(0x175a, 0, 0, 0);     /* "AI7" */
    /* a carrier in one of the nation's colonies: unloads, takes passengers and goods */
    type = unit_type_of(UNIT);
    if (unit_type_byte(type, UNIT_TYPE_CARGO) == 0 || V(0x2c) != 0)
        goto L_3558;
    if (!is_ship_type(type) && unit_byte(UNIT, UNIT_HOME_VILLAGE) != (uint8_t)V(0x60))
        goto L_3558;
    V(0xa4) = UNIT;
    AX = (uint16_t)UNIT;
    for (set_unit((int16_t)CALLF0(unit_first_on_tile)); UNIT >= 0; set_unit(next_unit_on_tile(UNIT)))
        if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_SENTRY)
            set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_NONE);
    set_unit(V(0xa4));
    CALLF(colony_select, U16(V(0x60)));
    CALLF(european_nation_select, U16(NATION));
    while (unit_byte(UNIT, UNIT_CARGO_COUNT) != 0) {
        V(0xb4) = (int16_t)CALLF(unit_unload_hold, U16(UNIT), 0);
        uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + V(0xb4) * 2);
        set_data_word(goods, (uint16_t)(data_word(goods) + data_word(HOLD_AMOUNT)));
    }
    if (V(0x32))
        set_unit_byte(UNIT, UNIT_HOME_VILLAGE, 0xff);
    if (V(0x32))
        set_data_byte((uint16_t)(selected_colony() + COLONY_AI_GOODS_BONUS), 0);
    type = unit_type_of(UNIT);
    V(0xd0) = (int16_t)(unit_type_byte(type, UNIT_TYPE_CARGO) - unit_byte(UNIT, UNIT_CARGO_COUNT));
    if (type == WAGON_TRAIN && V(0xd0) > 1)
        V(0xd0) = 1;
    if (V(0x32) && (data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 2) && unit_type_of(UNIT) < GALLEON) {
        set_unit_byte(UNIT, UNIT_WORK_TURNS, (uint8_t)(unit_byte(UNIT, UNIT_WORK_TURNS) + 1));
        if ((int16_t)(10 - unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_CARGO)) > unit_byte(UNIT, UNIT_WORK_TURNS)) {
            set_unit_byte(UNIT, UNIT_AI_PLAN, 'C');
            goto L_5899;
        }
    }
    if (!V(0x32) || !V(0xda) || (unit_byte(UNIT, UNIT_STATUS) & 0x20))
        goto L_354e;
    /* passengers: soldiers for raids, pioneers */
    V(0xa4) = UNIT;
    AX = (uint16_t)UNIT;
    for (set_unit((int16_t)CALLF0(unit_first_on_tile)); UNIT >= 0; set_unit(next_unit_on_tile(UNIT))) {
        if ((int16_t)data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2)) >= 0x19)
            break;
        if (is_ship_type(unit_type_of(UNIT)))
            continue;
        if (unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_TRANSPORT_SIZE) > (uint8_t)V(0xd0))
            continue;
        V(0xde) = 0;
        if (!is_ship_type(unit_type_of(UNIT)) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 && unit_byte(UNIT, UNIT_AI_PLAN) != 'G' &&
            unit_byte(UNIT, UNIT_AI_PLAN) != 'A' && V(0x28) == 0)
            V(0xde) = 1;
        if (unit_type_of(UNIT) == PIONEER) {
            if (V(0x12) == 0 && V(0x28) != 0)
                continue;
            V(0xde) = 1;
        }
        if (V(0xde)) {
            set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_SENTRY);
            V(0xd0) = (int16_t)(V(0xd0) - unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_TRANSPORT_SIZE));
        }
    }
    set_unit(V(0xa4));
    set_data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2), 0);
    goto L_354e;
    /* goods: what the colony has most of, weighed by what the nation's market pays */
L_330c:
    if (!V(0xca))
        goto L_3558;
    V(0x22) = -1;
    V(0xe0) = -1;
    V(0xa2) = (int16_t)CALLF0(selected_colony_storage_capacity);
    for (V(0xb4) = 0; V(0xb4) < 0x10; V(0xb4)++) {
        uint16_t record = selected_colony();
        V(0x34) = (int16_t)data_word((uint16_t)(record + COLONY_GOODS + V(0xb4) * 2));
        if (V(0x34) >= V(0xa2) && V(0xb4) != 0)
            V(0x34) = (int16_t)(V(0x34) << 1);
        else if (V(0xb4) == HORSES) {
            V(0x34) = (int16_t)(V(0x34) + 0x19 - V(0xa2));
            r = (int16_t)(V(0x34) - 2);
            V(0x34) = r < 0 ? 0 : r;
        }
        if (V(0xb4) == LUMBER)
            continue;
        if (V(0xb4) == TOOLS || V(0xb4) == MUSKETS) {
            if (!V(0x32))
                continue;
            if (!(data_word((uint16_t)(record + COLONY_KEPT_GOODS)) & (uint16_t)(1 << (V(0xb4) & 0xff))))
                continue;
            V(0x34) = (int16_t)(V(0x34) - 100);
        }
        if (V(0x32) && V(0xb4) == TRADE_GOODS)
            continue;
        if (V(0x32) && V(0xb4) == FOOD)
            continue;
        if (V(0x34) == 0)
            continue;
        if (V(0x32))
            V(0x26) = (int16_t)(data_byte((uint16_t)(AI_CARGO_VALUES + NATION * 16 + V(0xb4))) * V(0x34));
        else {
            V(0x26) = data_byte((uint16_t)(AI_CARGO_VALUES + NATION * 16 + V(0xb4)));
            while (V(0x26) >= 2 && CALLF(random_between, 0, 3) == 0)
                V(0x26)--;
            V(0xa4) = V(0xb4) == TRADE_GOODS ? 8 : 4;
            if (V(0xa4) > V(0x26)) {
                int16_t value = V(0x26);
                V(0x56) = value;
                V(0x26) = (int16_t)(V(0xa4) - value);
                V(0x26) = (int16_t)(V(0x34) * V(0x26));
                V(0x26) = (int16_t)(V(0x26) + (int16_t)((1 - value) * 5));
            } else
                V(0x26) = -1;
            if (V(0x34) < 0x32)
                V(0x26) = -1;
        }
        if (V(0x26) > V(0xe0)) {
            V(0xe0) = V(0x26);
            V(0x22) = V(0xb4);
        }
    }
    if (V(0x22) >= 0) {
        uint16_t record = selected_colony();
        uint16_t goods = (uint16_t)(record + COLONY_GOODS + V(0x22) * 2);
        /* (what follows is worked out, then replaced by the amount stored up to 100) */
        r = (int16_t)data_word(goods);
        V(0x34) = r > 100 ? 100 : r;
        if (V(0x22) == FOOD && V(0x34) > 10 && r < 0x6e)
            V(0x34) = (int16_t)(V(0x34) - 10);
        if (V(0x22) == HORSES)
            V(0x34) = (int16_t)(data_word((uint16_t)(record + COLONY_GOODS + HORSES * 2)) - V(0xa2) + 0x19);
        if (V(0x22) == TOOLS || V(0x22) == MUSKETS) {
            r = (int16_t)(data_word(goods) - 100);
            V(0x34) = r > V(0x34) ? V(0x34) : r;
        }
        r = (int16_t)data_word(goods);
        V(0x34) = r > 100 ? 100 : r;
        set_data_word(goods, (uint16_t)(data_word(goods) - V(0x34)));
        CALLF(unit_load_cargo, U16(UNIT), U16(V(0x22)), U16(V(0x34)));
        V(0xd0)--;
        if (V(0x32))
            set_unit_byte(UNIT, UNIT_HOME_VILLAGE, (uint8_t)V(0x60));
        if (!V(0x32))
            set_unit_byte(UNIT, UNIT_AI_CARRIES, 1);
    } else
        V(0xd0) = 0;
L_354e:
    if (V(0xd0) != 0)
        goto L_330c;
L_3558:
    if (V(0xac))
        goto_debug(0x175e, 0, 0, 0);     /* "AI8" */
    if (!V(0x32))
        goto L_4393;
    /* a ship: what it carries, and where to */
    V(0xb4) = unit_byte(UNIT, UNIT_CARGO_COUNT);
    memset(loads, 0, sizeof loads);
    V(0x42) = -1;
    for (V(0x8a) = 0; V(0xb4) > V(0x8a); V(0x8a)++) {
        V(0x78) = (int16_t)CALLF(unit_cargo_type, U16(UNIT), U16(V(0x8a)));
        if (V(0x78) >= 0xd || V(0x78) == HORSES) {
            if (V(0x78) > V(0x42))
                V(0x42) = V(0x78);
            loads[V(0x78) & 0x0f] = (uint8_t)(loads[V(0x78) & 0x0f] + CALLF(unit_cargo_amount, U16(UNIT), U16(V(0x8a))));
        }
    }
    if (V(0xac))
        goto_debug(0x1762, 0, 0, 0);     /* "a" */
    CALLF(ship_lift_with_passengers, U16(UNIT));
    V(0xa6) = (int16_t)(CALLF(unit_stack_total, U16(UNIT), STACK_UNITS) - 1);
    V(0x48) = (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_PIONEERS);
    V(0x46) = (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_SOLDIERS);
    V(0x44) = (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_SOLDIERS_AND_VETERANS);
    V(0x14) = (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_SCOUTS);
    V(0x80) = (int16_t)(V(0xa6) - V(0x14) - V(0x46) - V(0x48));
    V(0xb2) = V(0x48);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        V(0x46) = (int16_t)(V(0x46) + CALLF(unit_stack_total, U16(UNIT), STACK_ARTILLERY));
    CALLF(unit_stack_move_to, U16(UNIT), U16(X), U16(Y));
    if (V(0xac))
        goto_debug(0x1764, 0, 0, 0);     /* "b" */
    V(0x64) = (int16_t)CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 7);
    V(0xea) = (int16_t)CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 1);
    V(0x66) = (int16_t)CALLF(unit_stack_find_settler, U16(UNIT));
    if (V(0x66) >= 0) {
        r = (int16_t)CALLF(ai_unit_colony_founding_modifier, U16(NATION), U16(V(0x66)), 0xffff);
        r = (int16_t)(r + CALLF(ai_nation_expansion_score, U16(NATION)));
        V(0x56) = r;
        if (r > 0) {
            V(0x7e) = V(0x80);
            V(0x48) = (int16_t)(V(0x48) + V(0x80));
            V(0x80) = 0;
        } else if (V(0xea) == 0) {
            V(0x80) = (int16_t)(V(0x80) + V(0x48));
            V(0x48) = 0;
        }
    }
    if (V(0xac))
        goto_debug(0x1766, V(0x48), V(0x46), V(0xa6));  /* "c" */
    if (V(0xa6) == 0)
        goto L_3f50;
    V(0x9a) = 0;
    if (V(0x48) == 0 && V(0x46) == 0 && V(0x14) == 0)
        goto L_3ad4;
    if (V(0xac))
        goto_debug(0x1768, 0, 0, 0);     /* "d" */
    V(0x4e) = 0;
    goto L_3a30;
    /* the land next to the ship: what its passengers could do there (V(0x9a): 0x10 soldiers,
     * 0x20 scouts, 0x40 settlers; -1 where it was going). The last land tile counts. */
L_37a8:
    if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_AI_GO_TO &&
        (int16_t)CALLF(map_land_region, unit_byte(UNIT, UNIT_GOTO_X), unit_byte(UNIT, UNIT_GOTO_Y)) == V(0x5e))
        V(0x9a) = -1;
    if (V(0x14) && data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x5e))) != 0) {
        int scout = 0;
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e))) < 1 &&
            (int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + V(0x5e) * 2)) > 10)
            scout = 1;
        else if (data_byte((uint16_t)(REGION_UNIT_COUNTS + NATION * 16 + V(0x5e))) <
                 ((int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + V(0x5e) * 2)) >> 3))
            scout = 1;
        if (scout)
            V(0x9a) |= 0x20;
    }
    if (V(0x48)) {
        if ((int16_t)CALLF(ai_region_colony_score, U16(NATION), U16(V(0x5e))) > 0)
            V(0x9a) |= 0x40;
        if (data_byte((uint16_t)(REGION_UNIT_COUNTS + NATION * 16 + V(0x5e))) == 0)
            V(0x9a) |= 0x40;
        V(0x96) = 1;
        if (V(0x60) >= 0 && V(0x2a) == V(0x5e)) {
            if ((int16_t)(8 - data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e)))) > V(0x2c))
                V(0x9a) &= ~0x40;
            if (V(0x2c) >= 0xc)
                V(0x96) = 0;
        }
        if (V(0x96)) {
            V(0x56) = (int16_t)((int16_t)data_word(TURN) >> 4);
            if (data_word(AI_FREE_REGION_COUNT) != 0 &&
                (int16_t)((data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e))) << 2) +
                          data_byte((uint16_t)(REGION_UNIT_COUNTS + NATION * 16 + V(0x5e)))) > V(0x56) &&
                (int16_t)data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2)) < 0x14)
                V(0x9a) &= ~0x40;
        }
        if (V(0x7e) && data_byte((uint16_t)(AI_REGION_SETTLERS + V(0x5e))) > 1)
            V(0x9a) &= ~0x40;
        if (V(0x64))
            V(0x9a) |= 0x40;
        if (V(0xea))
            V(0x9a) |= 0x40;
        if (data_word(AI_REGIONS_TO_SETTLE) & (uint16_t)(1u << (V(0x5e) & 0x1f)))
            V(0x9a) |= 0x40;
    }
    if (V(0x46) && (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) &&
        data_byte((uint16_t)(REGION_COLONY_COUNTS + (int16_t)data_word(PLAYER_NATION) * 16 + V(0x5e))) != 0)
        V(0x9a) |= 0x10;
    if (V(0x46) && !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
        if (data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x5e))) == 4)
            V(0x9a) |= 0x10;
        if (V(0x44) == 0) {
            V(0x56) = (int16_t)((int16_t)data_word(TURN) >> 4);
            if (data_word(AI_FREE_REGION_COUNT) != 0 &&
                (int16_t)((data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e))) << 2) +
                          data_byte((uint16_t)(REGION_UNIT_COUNTS + NATION * 16 + V(0x5e)))) > V(0x56) &&
                (int16_t)data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2)) < 0x14)
                V(0x9a) &= ~0x10;
        }
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x5e))) == 0 &&
            (data_byte((uint16_t)(REGION_FLAGS + V(0x5e))) & 4) && V(0x72) < 7)
            V(0x9a) |= 0x10;
        if (data_byte((uint16_t)(REGION_FLAGS + V(0x5e))) & 8)
            V(0x9a) |= 0x10;
    }
    if (V(0x46)) {
        if (CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 7))
            V(0x9a) |= 0x10;
        if (CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 1))
            V(0x9a) |= 0x10;
        if (data_word(AI_REGIONS_TO_TAKE) & (uint16_t)(1u << (V(0x5e) & 0x1f)))
            V(0x9a) |= 0x10;
    }
L_3a2d:
    V(0x4e)++;
L_3a30:
    if (V(0x4e) < 8) {
        V(0x1a) = (int16_t)(direction_dy(V(0x4e)) + Y);
        V(0x16) = (int16_t)(direction_dx(V(0x4e)) + X);
        if (!CALLF(map_is_inner_tile, U16(V(0x16)), U16(V(0x1a))))
            goto L_3a2d;
        if (CALLF(map_is_water, U16(V(0x16)), U16(V(0x1a))))
            goto L_3a2d;
        V(0x5a) = (int16_t)CALLF(map_owner_nation, U16(V(0x16)), U16(V(0x1a)));
        if (V(0x5a) >= 0 && V(0x5a) != NATION)
            goto L_3a2d;
        V(0x9a) = 0;
        V(0x5e) = (int16_t)CALLF(map_land_region, U16(V(0x16)), U16(V(0x1a)));
        if (data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x5e))) == 0)
            goto L_3a2d;
        if (V(0x1a) < 2)
            goto L_3a2d;
        if ((int16_t)(data_word(MAP_HEIGHT) - 3) < V(0x1a))
            goto L_3a2d;
        goto L_37a8;
    }
L_3ad4:
    if (V(0xac))
        goto_debug(0x176a, V(0x9a), (int16_t)data_word(AI_UNKNOWN_1740), 0);    /* "e" */
    if (data_word(AI_UNKNOWN_1740) != 0)
        V(0x9a) = 0;
    if (V(0x9a) == 0)
        goto L_3c47;
    if (V(0xea) != 0 || V(0x64) != 0)
        V(0x4) = 0;
    V(0xa4) = UNIT;
    V(0x76) = 0;
    if (V(0xac))
        goto_debug(0x176c, 0, 0, 0);     /* "h" */
    V(0x24) = 0;
    DIRECTION = -1;
    /* the passengers land where they would do well, one at a time */
    for (;;) {
        V(0x24) = 0;
        DIRECTION = -1;
        AX = (uint16_t)V(0xa4);
        for (set_unit((int16_t)CALLF0(unit_first_on_tile)); DIRECTION != 8 && V(0x24) == 0 && UNIT >= 0;
             set_unit(next_unit_on_tile(UNIT))) {
            if (is_ship_type(unit_type_of(UNIT)))
                continue;
            V(0xec) = (int16_t)(unit_record(UNIT) + UNIT_TYPE);
            V(0xee) = (int16_t)(UNIT * UNIT_SIZE);
            DIRECTION = (int16_t)CALLF(ai_settler_best_direction, U16(NATION), U16(X), U16(Y), U16(V(0x9a) & 0x40),
                                       unit_type_of(UNIT) == ARTILLERY ? 1 : 0);
            if ((unit_type_byte(data_byte(U16(V(0xec))), UNIT_TYPE_AI_ROLES) & (uint8_t)V(0x9a)) && DIRECTION != 8) {
                V(0x76) = 1;
                set_data_byte((uint16_t)(UNITS + V(0xee) + UNIT_MOVES_USED), 0);
                CALLF(unit_try_move_in_direction, U16(UNIT), U16(DIRECTION));
                CALLF(unit_use_up_moves, U16(UNIT));
                if (data_byte((uint16_t)(UNITS + V(0xee) + UNIT_X)) != (uint8_t)X ||
                    data_byte((uint16_t)(UNITS + V(0xee) + UNIT_Y)) != (uint8_t)Y)
                    V(0x24) = 1;
            }
        }
        if (!V(0x24))
            break;
        if (V(0xac))
            goto_debug(0x176c, 0, 0, 0);     /* "h" */
    }
    set_unit(V(0xa4));
    if (V(0x76))
        CALLF(unit_use_up_moves, U16(UNIT));
L_3c47:
    if (V(0xac))
        goto_debug(0x176e, 0, 0, 0);     /* "i" */
    if (V(0x4) != 0)
        goto L_3f50;
    if (V(0x80) == 0) {
        if (V(0x48) == V(0xa6) && (int16_t)data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2)) < 0x19)
            goto L_3f50;
        if (V(0x9a) != 0)
            goto L_3f50;
    }
    /* the ship goes to the colony that best suits its passengers */
    V(0x4c) = unit_byte(UNIT, UNIT_X);
    V(0x5c) = unit_byte(UNIT, UNIT_Y);
    V(0xe0) = -9999;
    for (V(0x8a) = 0; V(0x8a) < (int16_t)data_word(COLONY_COUNT); V(0x8a)++) {
        CALLF(colony_select, U16(V(0x8a)));
        uint16_t record = selected_colony();
        if (data_byte((uint16_t)(record + COLONY_NATION)) != (uint8_t)NATION)
            continue;
        if (unit_byte(UNIT, UNIT_X) == data_byte(record) && unit_byte(UNIT, UNIT_Y) == data_byte((uint16_t)(record + 1)))
            continue;
        V(0x5e) = (int16_t)CALLF(map_land_region, data_byte(record), data_byte((uint16_t)(record + 1)));
        if (V(0xb2) != 0 && data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x5e))) == 0)
            continue;
        V(0xa2) = (int16_t)colony_size_wanted();
        if (V(0xa2) > 0xc)
            V(0xa2) = 0x10;
        V(0xb0) = 1;
        if (V(0x46) == 0) {
            r = (int16_t)CALLF(random_between, 0, 8);
            record = selected_colony();
            int8_t population = (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION));
            int16_t room = (int16_t)(0x11 - (population > 0x10 ? 0x10 : population));
            V(0x26) = (int16_t)(r + (int16_t)(((int16_t)(room * room) + 2) << 2));
            V(0x26) = (int16_t)(V(0x26) + ((V(0xa2) - (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION))) << 1));
            if (data_byte((uint16_t)(REGION_COLONY_COUNTS + (int16_t)data_word(PLAYER_NATION) * 16 + V(0x5e))) != 0)
                V(0x26) = (int16_t)(V(0x26) + 0x14);
            V(0x26) = (int16_t)(V(0x26) + ((data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 0x10) ? 0x19 : -0x19));
        } else {
            V(0x26) = 0;
            if (data_byte((uint16_t)(AI_REGION_VALUES + NATION * 16 + V(0x5e))) == 0)
                continue;
            record = selected_colony();
            r = (int16_t)CALLF(map_land_region, data_byte(record), data_byte((uint16_t)(record + 1)));
            V(0x56) = (int16_t)((data_byte((uint16_t)(REGION_FLAGS + r)) & 7) << 3);
            V(0x26) = (int16_t)(V(0x26) + V(0x56));
            if (data_byte(AI_FORTIFIED_REGIONS) != 0 && V(0x46) > 1)
                V(0x26) = (int16_t)(V(0x26) - (int16_t)((int16_t)(data_byte(AI_FORTIFIED_REGIONS) * V(0x46)) << 3));
            if (data_byte((uint16_t)(REGION_COLONY_COUNTS + (int16_t)data_word(PLAYER_NATION) * 16 + V(0x5e))) != 0)
                V(0x26) = (int16_t)(V(0x26) + 0x32);
            if (data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 0x40)
                V(0x26) = (int16_t)(V(0x26) + 0x3c);
            else if ((int16_t)data_word(AI_FREE_REGION_COUNT) > 1 &&
                     (int16_t)data_word((uint16_t)(AI_COLONIES_WITH_GOODS + NATION * 2)) < 0x14)
                V(0x26) = (int16_t)(V(0x26) - 0x2d);
            else if (data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 8)
                V(0x26) = (int16_t)(V(0x26) + 0x2d);
            else
                V(0x26) = (int16_t)(V(0x26) - 0xf);
        }
        record = selected_colony();
        V(0x26) = (int16_t)(V(0x26) + (int8_t)data_byte((uint16_t)(record + COLONY_AI_GOODS_BONUS)));
        if (data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 2) {
            if (unit_type_of(UNIT) != FRIGATE)
                V(0x26) = (int16_t)(V(0x26) - 0x32);
        } else if (data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 1) {
            if (unit_type_of(UNIT) < FRIGATE)
                V(0x26) = (int16_t)(V(0x26) + ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_COMBAT) - 10) << 1));
        }
        if (!(data_byte((uint16_t)(COLONIES + (int16_t)data_word(SELECTED_COLONY) * COLONY_SIZE + COLONY_FLAGS)) &
              COLONY_FLAG_COASTAL)) {
            record = selected_colony();
            CALLF(colony_find_nearest, data_byte(record), data_byte((uint16_t)(record + 1)), U16(NATION), 0xfffe);
        }
        if ((int16_t)data_word(SELECTED_COLONY) >= 0) {
            record = selected_colony();
            V(0x1a) = data_byte((uint16_t)(record + 1));
            V(0x16) = data_byte(record);
            r = (int16_t)CALLF(map_distance_between, U16(X), U16(Y), U16(V(0x16)), U16(V(0x1a)));
            r = (int16_t)(r * V(0xb0));
            V(0x26) = (int16_t)(V(0x26) - ((r >> 1) + 1));
            if (V(0x26) >= V(0xe0)) {
                V(0xe0) = V(0x26);
                V(0x4c) = V(0x16);
                V(0x5c) = V(0x1a);
            }
        }
    }
    if ((V(0x46) == 0 ? -999 : 0) < V(0xe0)) {
        set_goto(UNIT, '4', (uint8_t)V(0x4c), (uint8_t)V(0x5c));
        goto L_5a78;
    }
L_3f50:
    if (V(0xac))
        goto_debug(0x1770, 0, 0, 0);     /* "j" */
    /* after the declaration a lone man-of-war goes home when the king has no ships left */
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && unit_type_of(UNIT) == MAN_O_WAR && V(0x4) == 0 &&
        V(0xa6) == 0 && data_word(REF_UNIT_COUNTS + 4) == 0 &&
        data_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + NATION)) == 0 &&
        (uint16_t)(data_word(REF_UNIT_COUNTS) + data_word(REF_UNIT_COUNTS + 2) + data_word(REF_UNIT_COUNTS + 6)) != 0)
        goto L_3fa6;
    if (V(0xac))
        goto_debug(0x1772, 0, 0, 0);     /* "k" */
    /* an empty ship sails to Europe for the units waiting there */
    if (V(0xa6) == 0 && V(0x42) < 0 && V(0xda) != 0 && V(0x4) == 0 &&
        data_byte((uint16_t)(EUROPE_UNIT_COUNTS + NATION)) > data_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + NATION)))
        goto L_3fa6;
    goto L_3ff2;
L_3fa6:
    CALLF(unit_head_for_sea_lane, U16(UNIT));
    goto L_5a78;
L_3ff2:
    if (V(0xac))
        goto_debug(0x1774, 0, 0, 0);     /* "l" */
    if (V(0xb4) == 0 || V(0x4) != 0)
        goto L_437b;
    if (V(0x42) < 0)
        goto L_4351;
    /* a loaded ship: the colony that best takes its goods */
    V(0x22) = -1;
    V(0xe0) = -1;
    for (V(0x4e) = 0; V(0x4e) < (int16_t)data_word(COLONY_COUNT); V(0x4e)++) {
        CALLF(colony_select, U16(V(0x4e)));
        uint16_t record = selected_colony();
        if (data_byte((uint16_t)(record + COLONY_NATION)) != (uint8_t)NATION)
            continue;
        if (V(0x4e) == V(0x60) && V(0x2c) == 0)
            continue;
        if (!(data_byte((uint16_t)(COLONIES + V(0x4e) * COLONY_SIZE + COLONY_FLAGS)) & COLONY_FLAG_COASTAL))
            continue;
        if ((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) == V(0x4e))
            continue;
        if (V(0x42) == HORSES) {
            int16_t capacity = (int16_t)CALLF0(selected_colony_storage_capacity);
            if ((int16_t)((int8_t)loads[HORSES] + data_word((uint16_t)(selected_colony() + COLONY_GOODS + HORSES * 2))) >
                capacity)
                continue;
        }
        record = selected_colony();
        V(0x5e) = (int16_t)CALLF(map_land_region, data_byte(record), data_byte((uint16_t)(record + 1)));
        V(0x20) = (int16_t)CALLF0(selected_colony_storage_capacity);
        V(0x8) = 1;
        V(0x26) = 0;
        for (V(0xb4) = 0; V(0xb4) < 0x10; V(0xb4)++) {
            if (loads[V(0xb4)] == 0)
                continue;
            record = selected_colony();
            uint16_t goods = (uint16_t)(record + COLONY_GOODS + V(0xb4) * 2);
            if ((data_word((uint16_t)(record + COLONY_KEPT_GOODS)) & (uint16_t)(1 << (V(0xb4) & 0xff))) &&
                (int16_t)data_word(goods) >= 100) {
                V(0x8) = 0;
                break;
            }
            int16_t load = (int8_t)loads[V(0xb4)];
            if ((int16_t)(load + data_word(goods)) >= V(0x20)) {
                r = (int16_t)(V(0x20) - data_word(goods) - load);
                r = (int16_t)(r * data_byte((uint16_t)(AI_CARGO_VALUES + NATION * 16 + V(0xb4))));
                V(0x26) = (int16_t)(V(0x26) + (int16_t)(r << 2));
            }
            if (data_byte((uint16_t)(record + COLONY_AI_WANTED_CARGO)) == (uint8_t)V(0xb4))
                V(0x26) = (int16_t)(V(0x26) + (((int8_t)data_byte((uint16_t)(record + COLONY_AI_GOODS_BONUS)) + 8) << 2));
            V(0x26) = (int16_t)(V(0x26) + (int16_t)(V(0x20) - data_word(goods) - 1));
        }
        if (V(0x8) == 0)
            continue;
        if (V(0x42) == MUSKETS) {
            if (data_byte((uint16_t)(REGION_COLONY_COUNTS + (int16_t)data_word(PLAYER_NATION) * 16 + V(0x5e))) != 0)
                V(0x26) = (int16_t)(V(0x26) + 0x10);
            for (V(0x6e) = 0; V(0x6e) < COLONY_TILES; V(0x6e)++) {
                record = selected_colony();
                V(0x1c) = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + V(0x6e))) + data_byte((uint16_t)(record + 1)));
                V(0xc) = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + V(0x6e))) + data_byte(record));
                if (!CALLF(map_is_inner_tile, U16(V(0xc)), U16(V(0x1c))))
                    continue;
                V(0xe) = (int16_t)CALLF(map_owner_nation, U16(V(0xc)), U16(V(0x1c)));
                if (V(0xe) < 4)
                    V(0x26) = (int16_t)(V(0x26) + 0x18);
                else
                    V(0x26) = (int16_t)(V(0x26) + (int16_t)(CALLF(percent_quarter,
                                                                  CALLF(tribe_alarm, U16(V(0xe) - 4), U16(NATION))) << 4));
            }
        }
        record = selected_colony();
        if (data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 2) {
            if (unit_type_of(UNIT) < PRIVATEER)
                V(0x26) = (int16_t)(V(0x26) + ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_COMBAT) - 10) << 3));
        } else if (data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 1) {
            if (unit_type_of(UNIT) < PRIVATEER)
                V(0x26) = (int16_t)(V(0x26) + ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_COMBAT) - 10) << 1));
        }
        record = selected_colony();
        r = (int16_t)CALLF(map_distance_between, U16(X), U16(Y), data_byte(record), data_byte((uint16_t)(record + 1)));
        V(0x26) = (int16_t)(V(0x26) / (int16_t)((r >> 2) + 1));
        if (V(0x26) >= V(0xe0)) {
            V(0xe0) = V(0x26);
            V(0x22) = V(0x4e);
        }
    }
    if (V(0x22) >= 0) {
        CALLF(colony_select, U16(V(0x22)));
        set_goto(UNIT, 'P', data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
        goto L_5a78;
    }
    /* none: the goods are sold where the ship is */
    while (unit_byte(UNIT, UNIT_CARGO_COUNT) != 0) {
        V(0xb4) = (int16_t)CALLF(unit_unload_hold, U16(UNIT), 0);
        CALLF(european_market_record_sale, U16(V(0xb4)), data_word(HOLD_AMOUNT));
        int32_t value = (int16_t)(data_byte((uint16_t)(AI_CARGO_VALUES + NATION * 16 + V(0xb4))) *
                                  (int16_t)data_word(HOLD_AMOUNT));
        uint16_t nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
        set_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD), data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)) + value);
        uint16_t sales = (uint16_t)(nation + V(0xb4) * 4);
        set_data_long((uint16_t)(sales + 0x7c), data_long((uint16_t)(sales + 0x7c)) + value);
        set_data_long((uint16_t)(sales + 0xbc), data_long((uint16_t)(sales + 0xbc)) + (int16_t)data_word(HOLD_AMOUNT));
    }
    set_unit_byte(UNIT, UNIT_CARGO_COUNT, 0);
L_4351:
    if (unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_CARGO) == unit_byte(UNIT, UNIT_CARGO_COUNT) || unit_byte(UNIT, UNIT_CARGO_COUNT) > 1)
        goto L_3fa6;
L_437b:
    if (V(0xac))
        goto_debug(0x1776, 0, 0, 0);     /* "m" */
L_4393:
    if (V(0xac))
        goto_debug(0x1778, 0, 0, 0);     /* "AI9" */
    /* an empty ship carries goods for a candidate (AI_CANDIDATES) */
    if (is_ship_type(unit_type_of(UNIT)) && (V(0xca) || V(0xda)) && V(0xa6) == 0 && V(0x4) == 0) {
        V(0x22) = -1;
        V(0xe0) = -1;
        for (V(0x4e) = 0; V(0x4e) < 0x10; V(0x4e)++) {
            uint16_t candidate = (uint16_t)(AI_CANDIDATES + V(0x4e) * AI_CANDIDATE_SIZE);
            if ((int16_t)data_word(candidate) < 0 || (int8_t)data_byte((uint16_t)(candidate + 4)) <= 0)
                continue;
            CALLF(colony_select, data_word(candidate));
            V(0x26) = (int16_t)data_word((uint16_t)(candidate + AI_CANDIDATE_PRIORITY));
            if ((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) == (int16_t)data_word(SELECTED_COLONY))
                continue;
            if ((data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS)) & 2) && unit_type_of(UNIT) < PRIVATEER)
                continue;
            uint16_t record = selected_colony();
            r = (int16_t)CALLF(map_distance_between, unit_byte(UNIT, UNIT_X), unit_byte(UNIT, UNIT_Y), data_byte(record),
                               data_byte((uint16_t)(record + 1)));
            V(0x26) = (int16_t)(V(0x26) / (int16_t)((r >> 2) + 1));
            if (V(0x26) >= V(0xe0) && (V(0xca) != 0 || data_byte((uint16_t)(candidate + 5)) != 0)) {
                V(0xe0) = V(0x26);
                V(0x22) = V(0x4e);
            }
        }
        if (V(0x22) >= 0) {
            uint16_t candidate = (uint16_t)(AI_CANDIDATES + V(0x22) * AI_CANDIDATE_SIZE);
            int16_t wanted = (int8_t)data_byte((uint16_t)(candidate + 4));
            int16_t left = (int16_t)(wanted - unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_CARGO) + unit_byte(UNIT, UNIT_CARGO_COUNT));
            if (left < 0)
                left = 0;
            V(0x98) = left;
            set_data_word((uint16_t)(candidate + AI_CANDIDATE_PRIORITY),
                          (uint16_t)((int16_t)(left * (int16_t)data_word((uint16_t)(candidate + AI_CANDIDATE_PRIORITY))) / wanted));
            set_data_byte((uint16_t)(candidate + 4), (uint8_t)V(0x98));
            CALLF(colony_select, data_word(candidate));
            if (V(0x98) == 0)
                set_data_word(candidate, 0xffff);
            uint16_t record = selected_colony();
            if (V(0xac))
                goto_debug((uint16_t)(record + COLONY_NAME), data_byte(record), data_byte((uint16_t)(record + 1)), 0);
            set_goto(UNIT, '5', data_byte(record), data_byte((uint16_t)(record + 1)));
            goto L_5a78;
        }
    }
    if (V(0x4))
        goto L_5a78;
    if (is_ship_type(unit_type_of(UNIT)) && V(0xa6) == 0 && V(0x42) < 0 && V(0xda) && V(0x4) == 0) {
        if (unit_byte(UNIT, UNIT_STATUS) & 0x20)
            goto L_3fa6;
        if (!(((uint8_t)UNIT + (uint8_t)data_word(TURN)) & 0x1f))
            goto L_3fa6;
    }
    if (V(0xac))
        goto_debug(0x177c, 0, 0, 0);     /* "AI10" */
    /* a wagon train: carrying goods, to the nearest village of the region to trade */
    if (unit_type_of(UNIT) == WAGON_TRAIN) {
        if (unit_byte(UNIT, UNIT_AI_CARRIES) != 0) {
            V(0x22) = -1;
            V(0xe0) = 9999;
            for (V(0x4e) = 0; V(0x4e) < (int16_t)data_word(VILLAGE_COUNT); V(0x4e)++) {
                CALLF(village_select, U16(V(0x4e)));
                if ((int16_t)CALLF(map_land_region, data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1))) !=
                    V(0x36))
                    continue;
                V(0x30) = (int16_t)CALLF(map_distance_between, U16(X), U16(Y), data_byte(selected_village()),
                                         data_byte((uint16_t)(selected_village() + 1)));
                V(0xd6) = (int16_t)(data_byte((uint16_t)(selected_village() + 3)) & 4);
                if (V(0xd6)) {
                    r = (int16_t)(V(0x30) >> 1);
                    V(0x30) = r < 1 ? 1 : r;
                }
                if (V(0xe0) > V(0x30)) {
                    V(0x22) = V(0x4e);
                    V(0xe0) = V(0x30);
                }
            }
            if (V(0x22) < 0)
                goto L_47b9;
            CALLF(village_select, U16(V(0x22)));
            set_goto(UNIT, '4', data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1)));
            goto L_5a78;
        }
        /* empty: back to its colony */
        if (V(0x2c) == 0) {
            if ((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) < 0)
                set_unit_byte(UNIT, UNIT_HOME_VILLAGE, (uint8_t)V(0x60));
            if (unit_byte(UNIT, UNIT_HOME_VILLAGE) == (uint8_t)V(0x60)) {
                set_unit_byte(UNIT, UNIT_AI_PLAN, 'U');
                goto L_5899;
            }
        }
        if ((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) >= 0) {
            CALLF(colony_select, U16((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE)));
            goto L_4567;
        }
        if (V(0x2a) != V(0x36))
            goto L_47b9;
        goto L_4722;
    }
    if (V(0xac))
        goto_debug(0x1781, 0, 0, 0);     /* "AI11" */
    /* a treasure: cashed in a colony (the king takes nothing from a computer player), taken there */
    if (unit_type_of(UNIT) == TREASURE) {
        if (V(0x2c) == 0) {
            V(0xd4) = (int16_t)(100 * unit_byte(UNIT, UNIT_SPECIALTY));
            uint16_t nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
            set_data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD),
                             data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)) + (uint16_t)V(0xd4));
            if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
                CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(NATION)));
                CALLF(message_set_table_string, 1, data_word((uint16_t)(HOME_PORT_NAMES + NATION * 2)));
                CALLF(message_set_number, 0, U16(V(0xd4)), 0);
                CALLF(message_show_with_advisor, 0x1786, 2);    /* "LOOTFOREIGN" */
            }
            goto L_47b9;
        }
        if (V(0x2a) == V(0x36))
            goto L_4722;
        V(0xa4) = UNIT;
        set_unit((int16_t)CALLF(unit_find_nearest_of_nation, U16(NATION), U16(UNIT), U16(X), U16(Y)));
        if (UNIT >= 0 && (int16_t)CALLF(map_land_region, unit_byte(UNIT, UNIT_X), unit_byte(UNIT, UNIT_Y)) == V(0x36)) {
            V(0xc) = unit_byte(UNIT, UNIT_X);
            V(0x1c) = unit_byte(UNIT, UNIT_Y);
            set_unit(V(0xa4));
            set_goto(UNIT, '!', (uint8_t)V(0xc), (uint8_t)V(0x1c));
            goto L_5a78;
        }
        set_unit(V(0xa4));
        if ((int16_t)CALLF(ai_find_adjacent_enemy, U16(X), U16(Y), U16(NATION), 0) == (int16_t)data_word(PLAYER_NATION))
            goto L_47b9;
    }
    if (V(0xac))
        goto_debug(0x1792, 0, 0, 0);     /* "AI12" */
    /* a missionary: to the village it does best in */
    if (unit_type_of(UNIT) == MISSIONARY) {
        V(0x22) = -1;
        V(0xe0) = -999;
        for (V(0x4e) = 0; V(0x4e) < (int16_t)data_word(VILLAGE_COUNT); V(0x4e)++) {
            CALLF(village_select, U16(V(0x4e)));
            if ((int16_t)CALLF(map_land_region, data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1))) !=
                V(0x36))
                continue;
            if ((data_byte((uint16_t)(selected_village() + 5)) & 0x0f) == NATION) {
                /* its own mission: stays only to outdo the player's */
                uint16_t nation = data_word(SELECTED_EUROPEAN_NATION_RECORD);
                if (data_long((uint16_t)(nation + EUROPEAN_NATION_GOLD)) < 0x9c4)
                    continue;
                if ((int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), data_word(PLAYER_NATION)) >= 0x4b)
                    continue;
                if (!(CALLF(nation_relation, data_word(SELECTED_TRIBE), data_word(PLAYER_NATION)) & 0x20))
                    continue;
                if (data_byte((uint16_t)(NATION_RANKS + NATION)) >=
                    data_byte((uint16_t)(NATION_RANKS + (int16_t)data_word(PLAYER_NATION))))
                    continue;
            }
            V(0xd6) = (int16_t)(data_byte((uint16_t)(selected_village() + 3)) & 4);
            WW(SS, (uint16_t)(frame_bp - 0x88), (uint16_t)V(0x88));
            V(0x54) = (int16_t)CALLF(village_most_threatening_nation, U16(V(0x4e)), (uint16_t)(frame_bp - 0x88));
            V(0x88) = (int16_t)RW(SS, (uint16_t)(frame_bp - 0x88));
            if (V(0x54) >= 0)
                V(0xce) = (int16_t)(V(0xce) + (V(0x88) << 5));
            V(0xce) = (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(NATION));
            V(0xce) = (int16_t)(V(0xce) << 3);
            r = (int16_t)CALLF(map_distance_between, U16(X), U16(Y), data_byte(selected_village()),
                               data_byte((uint16_t)(selected_village() + 1)));
            V(0xce) = (int16_t)(V(0xce) / (int16_t)(r + 1));
            if (V(0xd6))
                V(0xce) = (int16_t)(V(0xce) + (V(0xce) >> 1));
            if (V(0xe0) < V(0xce)) {
                V(0xe0) = V(0xce);
                V(0x22) = V(0x4e);
            }
        }
        if (V(0x22) >= 0) {
            CALLF(village_select, U16(V(0x22)));
            set_goto(UNIT, 'J', data_byte(selected_village()), data_byte((uint16_t)(selected_village() + 1)));
            goto L_5a78;
        }
        set_unit_byte(UNIT, UNIT_TYPE, COLONIST);
    }
    if (V(0xac))
        goto_debug(0x1797, 0, 0, 0);     /* "AI13" */
    /* scouts and pioneers of a worthless region go home */
    if ((unit_type_of(UNIT) == SCOUT || unit_type_of(UNIT) == PIONEER) && V(0x28) == 0 && V(0x2a) == V(0x36)) {
        CALLF(colony_select, U16(V(0x60)));
        set_goto(UNIT, 'N', data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
        goto L_5a78;
    }
    if (V(0xac))
        goto_debug(0x179c, 0, 0, 0);     /* "AI14" */
    /* a settler that found nothing near looks farther */
    if (V(0x68)) {
        if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_AI_GO_TO)
            goto L_5a78;
        if ((int8_t)unit_byte(UNIT, UNIT_AI_SEARCH_DIRECTION) < 0)
            set_unit_byte(UNIT, UNIT_AI_SEARCH_DIRECTION, (uint8_t)(CALLF(random_between, 1, 0x14) - 1));
        V(0x4e) = unit_byte(UNIT, UNIT_AI_SEARCH_DIRECTION);
        if (unit_byte(UNIT, UNIT_AI_PLAN) == '8' && unit_byte(UNIT, UNIT_AI_SEARCH_WAIT) != 0) {
            V(0x16) = unit_byte(UNIT, UNIT_GOTO_X);
            V(0x1a) = unit_byte(UNIT, UNIT_GOTO_Y);
        } else {
            V(0x16) = (int16_t)(((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + V(0x4e))) << 2) + X);
            V(0x1a) = (int16_t)(((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + V(0x4e))) << 2) + Y);
        }
        if (CALLF(map_is_inner_tile, U16(V(0x16)), U16(V(0x1a))) &&
            !(data_byte((uint16_t)(AI_COARSE_MAP + (V(0x16) >> 2) * 0x12 + (V(0x1a) >> 2))) & 6) &&
            (int16_t)CALLF(map_land_region, U16(V(0x16)), U16(V(0x1a))) == V(0x36) &&
            (int16_t)CALLF(map_owner_nation, U16(V(0x16)), U16(V(0x1a))) < 0) {
            int16_t dy = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + V(0x4e))) << 2);
            int16_t dx = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + V(0x4e))) << 2);
            set_unit_byte(UNIT, UNIT_AI_SEARCH_WAIT, (uint8_t)(dx < dy ? dy : dx));
            if (unit_byte(UNIT, UNIT_AI_SEARCH_SCORE) > 8)
                set_unit_byte(UNIT, UNIT_AI_SEARCH_SCORE, (uint8_t)(unit_byte(UNIT, UNIT_AI_SEARCH_SCORE) - 8));
            set_goto(UNIT, '8', (uint8_t)V(0x16), (uint8_t)V(0x1a));
            goto L_5a78;
        }
    }
    if (V(0xac))
        goto_debug(0x17a1, 0, 0, 0);     /* "AI15" */
    /* a soldier of a colony that asked for one goes back */
    {
        uint16_t type_address = (uint16_t)(unit_record(UNIT) + UNIT_TYPE);
        if (!is_ship_type(unit_type_of(UNIT)) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 && (int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE) >= 0) {
            CALLF(colony_select, U16((int8_t)unit_byte(UNIT, UNIT_HOME_VILLAGE)));
            uint16_t record = selected_colony();
            if ((data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 4) &&
                !(data_byte((uint16_t)(record + COLONY_UNKNOWN_1E)) == 0 && data_byte(type_address) == DRAGOON) &&
                (int16_t)CALLF(map_land_region, data_byte(record), data_byte((uint16_t)(record + 1))) == V(0x36)) {
                record = selected_colony();
                set_data_byte((uint16_t)(record + COLONY_AI_FLAGS), data_byte((uint16_t)(record + COLONY_AI_FLAGS)) & 0xfb);
                if (data_byte((uint16_t)(record + COLONY_UNKNOWN_1E)) != 0)
                    set_data_byte((uint16_t)(record + COLONY_UNKNOWN_1E), (uint8_t)(data_byte((uint16_t)(record + COLONY_UNKNOWN_1E)) - 1));
                record = selected_colony();
                set_goto(UNIT, 'W', data_byte(record), data_byte((uint16_t)(record + 1)));
                goto L_5a78;
            }
        }
    }
    if (V(0xac))
        goto_debug(0x17a6, 0, 0, 0);     /* "AI16" */
    /* a pioneer with nothing better builds a road, unless natives or foreigners are close */
    if (unit_type_of(UNIT) == PIONEER && V(0x68) == 0) {
        V(0x8) = 1;
        if (V(0xaa) >= 0) {
            CALLF(village_select, U16(V(0xaa)));
            V(0x7a) = (int16_t)CALLF(tribe_settlement_class, data_word(SELECTED_TRIBE));
            if (V(0x7a) >= V(0x9e) && V(0x52) < 3)
                V(0x8) = 0;
        }
        if (V(0xe2) >= 0) {
            CALLF(colony_select, U16(V(0xe2)));
            if (data_byte((uint16_t)(selected_colony() + COLONY_NATION)) != (uint8_t)NATION && V(0x72) < 3)
                V(0x8) = 0;
        }
        if (V(0x8)) {
            set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_ROAD);
            set_unit_byte(UNIT, UNIT_AI_PLAN, 'R');
            goto L_5a78;
        }
    }
    {
        uint8_t orders = unit_byte(UNIT, UNIT_ORDERS);
        if (orders != ORDERS_NONE && orders != 10 && orders != ORDERS_FORTIFY && orders != ORDERS_FORTIFIED &&
            !(orders == ORDERS_AI_GO_TO && unit_byte(UNIT, UNIT_GOTO_X) == (uint8_t)X && unit_byte(UNIT, UNIT_GOTO_Y) == (uint8_t)Y) &&
            !CALLF(map_find_adjacent_foreign_nation, U16(X), U16(Y), U16(NATION)))
            goto L_5a78;
    }
L_4d2e:
    if (V(0xac))
        goto_debug(0x17ab, 0, 0, 0);     /* "AI17" */
    /* V(0xea): free to explore (no enemy around, or the unit cannot fight) */
    V(0xea) = 0;
    if ((int16_t)CALLF(ai_find_adjacent_enemy, U16(X), U16(Y), U16(NATION), 1) < 0 ||
        (!is_ship_type(unit_type_of(UNIT)) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) == 0))
        V(0xea) = 1;
    if (is_ship_type(unit_type_of(UNIT)) && (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE))
        V(0xea) = 0;
    /* a ship with passengers and nowhere to put them sometimes sets off to some far sea */
    if (is_ship_type(unit_type_of(UNIT)) && V(0xea) && (int16_t)(V(0x46) + V(0x48)) != 0 && V(0x9a) == 0 &&
        !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
        if (unit_byte(UNIT, UNIT_STATUS) & 0x10) {
            if (CALLF(random_between, 0, 0x30) == 0)
                set_unit_byte(UNIT, UNIT_STATUS, unit_byte(UNIT, UNIT_STATUS) & 0xef);
        } else if (CALLF(random_between, 0, 0x10) == 0) {
            V(0x16) = (int16_t)CALLF(random_between, 2, (uint16_t)(data_word(MAP_WIDTH) - 3));
            V(0x1a) = (int16_t)CALLF(random_between, 2, (uint16_t)(data_word(MAP_HEIGHT) - 3));
            if (CALLF(map_is_water, U16(V(0x16)), U16(V(0x1a))) &&
                (uint8_t)CALLF(map_region, U16(V(0x16)), U16(V(0x1a))) == 1 &&
                (int16_t)CALLF(map_distance_between, U16(X), U16(Y), U16(V(0x16)), U16(V(0x1a))) >= 8) {
                set_unit_byte(UNIT, UNIT_STATUS, unit_byte(UNIT, UNIT_STATUS) | 0x10);
                set_goto(UNIT, 'D', (uint8_t)V(0x16), (uint8_t)V(0x1a));
                goto L_5a78;
            }
        }
    }
    if (V(0xac))
        goto_debug(0x17b0, 0, 0, 0);     /* "AI18" */
    /* a step: the best of the 8 directions */
    V(0xe0) = -999;
    DIRECTION = 8;
    for (V(0x4e) = 0; V(0x4e) < 8; V(0x4e)++) {
        V(0x1a) = (int16_t)(direction_dy(V(0x4e)) + Y);
        V(0x16) = (int16_t)(direction_dx(V(0x4e)) + X);
        if (!CALLF(map_is_inner_tile, U16(V(0x16)), U16(V(0x1a))))
            continue;
        V(0x38) = (int16_t)CALLF(map_terrain_type, U16(V(0x16)), U16(V(0x1a)));
        if (V(0x38) == TERRAIN_OCEAN || V(0x38) == TERRAIN_SEA_LANE) {
            if (!V(0x32))
                continue;
            if ((uint8_t)CALLF(map_region, U16(V(0x16)), U16(V(0x1a))) != 1)
                continue;
        }
        V(0xe) = (int8_t)CALLF(map_occupant_nation, U16(V(0x16)), U16(V(0x1a)));
        V(0x5a) = stack_at(V(0x16), V(0x1a));
        if (V(0x8e) && !V(0x32) && V(0x5a) >= 0 && V(0xe) != NATION)
            continue;
        if (V(0x32) && V(0x38) != TERRAIN_OCEAN && V(0x38) != TERRAIN_SEA_LANE) {
            CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a)));
            continue;
        }
        /* the tile's worth */
        type = unit_type_of(UNIT);
        {
            uint16_t terrain = (uint16_t)(TERRAIN_TYPES + V(0x38) * 16);
            if (type == SCOUT) {
                V(0x26) = (int16_t)CALLF(random_between, 1, 8);
                if (V(0x82) && (CALLF(map_terrain, U16(V(0x16)), U16(V(0x1a))) & 0x40) && !(V(0x4e) & 1))
                    V(0x26) = (int16_t)(V(0x26) + 2);
                else if (V(0x58) && (CALLF(map_flags, U16(V(0x16)), U16(V(0x1a))) & 0x0a))
                    V(0x26)++;
                else
                    V(0x26) = (int16_t)(V(0x26) - data_byte((uint16_t)(terrain + 2)) * 3);
            } else if (V(0x68)) {
                r = (int16_t)CALLF(random_between, 1, 4);
                V(0x26) = (int16_t)((int16_t)(r + (CALLF(map_visibility, U16(V(0x16)), U16(V(0x1a))) & 0x0f)) >> 1);
            } else if (!(unit_byte(UNIT, UNIT_NATION) & 0xf0) && !V(0x8e)) {
                uint8_t roles = unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_AI_ROLES);
                if ((roles & 0x20) || (roles & 0x10)) {
                    V(0x26) = (int16_t)CALLF(random_between, 1, 3);
                    if ((V(0x82) && (CALLF(map_terrain, U16(V(0x16)), U16(V(0x1a))) & 0x40) && !(V(0x4e) & 1)) ||
                        (V(0x58) && (CALLF(map_flags, U16(V(0x16)), U16(V(0x1a))) & 0x0a)))
                        V(0x26)++;
                    else
                        V(0x26) = (int16_t)(V(0x26) - data_byte((uint16_t)(terrain + 2)) * 3);
                } else {
                    V(0x26) = (int16_t)CALLF(random_between, 1, 3);
                    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
                        V(0x26) = (int16_t)(V(0x26) - data_byte((uint16_t)(terrain + 3)) * 3);
                    else
                        V(0x26) = (int16_t)(V(0x26) + data_byte((uint16_t)(terrain + 3)));
                }
            } else {
                V(0x26) = (int16_t)CALLF(random_between, 1, 5);
                if (!(V(0x5a) >= 0 && V(0xe) == NATION))
                    V(0x26) = (int16_t)(V(0x26) + (data_byte((uint16_t)(terrain + 3)) << 2));
            }
        }
        if (V(0x38) == TERRAIN_SEA_LANE)
            V(0x26) = (int16_t)(V(0x26) - 0x10);
        if (!is_ship_type(unit_type_of(UNIT)) && unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 &&
            (int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a))) >= 0) {
            if (V(0xe) == NATION) {
                CALLF(colony_select, U16(V(0x60)));
                uint8_t flags = data_byte((uint16_t)(selected_colony() + COLONY_AI_FLAGS));
                if (flags & 0x40)
                    V(0x26) = (int16_t)(V(0x26) + 10);
                else if (flags & 4)
                    V(0x26) = (int16_t)(V(0x26) + 6);
                else if (flags & 0x10)
                    V(0x26) = (int16_t)(V(0x26) + 3);
            } else
                V(0x26) = (int16_t)(V(0x26) + 0x10);
        }
        /* someone there: an attack is weighed */
        V(0x7c) = 0;
        if (V(0x5a) < 0 && (int16_t)CALLF(map_owner_nation, U16(V(0x16)), U16(V(0x1a))) < 0)
            goto L_54f5;
        if (V(0xe) == NATION)
            goto L_54f5;
        if (V(0xe) >= 4) {
            if ((int16_t)CALLF(tribe_alarm, U16(V(0xe) - 4), U16(NATION)) < 0x4b &&
                !(CALLF(nation_relation, U16(NATION), U16(V(0xe))) & 2))
                continue;
            if (CALLF(nation_relation, U16(NATION), U16(V(0xe))) & 2)
                V(0x26) = (int16_t)(V(0x26) << 1);
            if (data_byte((uint16_t)(REGION_COLONY_COUNTS + NATION * 16 + V(0x36))) == 0)
                continue;
        } else {
            if ((CALLF(nation_relation, U16(NATION), U16(V(0xe))) & RELATION_PEACE) && unit_type_of(UNIT) != PRIVATEER &&
                (unit_type_of(V(0x5a)) != PRIVATEER ||
                 (fix_enabled(FIX_PRIVATEER) &&
                  (V(0x5a) < 0 || (int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a))) >= 0))))
                continue;
            if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && V(0xe) < 4 && !is_human_player(V(0xe)))
                continue;
        }
        if (unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) == 0)
            continue;
        V(0x7c) = 1;
        V(0xe8) = 1;
        V(0xe6) = (int16_t)CALLF(unit_attack, U16(UNIT), U16(V(0x16)), U16(V(0x1a)), 0, 0);
        r = (int16_t)CALLF(unit_stack_total, U16(V(0x5a)), STACK_UNITS);
        V(0xee) = r < 1 ? 1 : (int16_t)CALLF(unit_stack_total, U16(V(0x5a)), STACK_UNITS);
        r = (int16_t)(CALLF(unit_stack_total, U16(V(0x5a)), STACK_VALUE) + 1);
        V(0xe6) = (int16_t)((int16_t)(r / V(0xee)) * V(0xe6));
        {
            uint8_t cost = unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_COST);
            V(0xe6) = (int16_t)(V(0xe6) / (int16_t)(cost ? cost : 1));
        }
        V(0x2) = 0;
        if ((int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a))) >= 0) {
            V(0xe6) = (int16_t)(3 * V(0xe6));
            V(0x2) = 1;
        }
        if ((int16_t)CALLF(map_village_nation, U16(V(0x16)), U16(V(0x1a))) >= 0) {
            V(0xe6) = (int16_t)(V(0xe6) << 1);
            V(0x2) = 1;
        }
        if (unit_type_of(UNIT) == ARTILLERY && V(0x2) == 0)
            V(0xe6) = 0;
        if (NATION == (int16_t)data_word(TORY_NATION) && V(0x2) == 0 && V(0x2c) == 0)
            V(0xe6) = (int16_t)(V(0xe6) >> 1);
        if ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_AI_ROLES) & 0x10) && V(0x28) == 4)
            V(0xe6) = (int16_t)(3 * V(0xe6));
        if ((unit_type_of(UNIT) == SOLDIER || unit_type_of(UNIT) == DRAGOON) &&
            (int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a))) >= 0) {
            V(0xd8) = (int16_t)CALLF(unit_stack_total, U16(V(0x5a)), STACK_ATTACK_STRENGTH);
            if (V(0xd8) != 0) {
                /* a colony is attacked only with more strength around it than in it */
                V(0xa4) = UNIT;
                V(0x6) = 0;
                for (V(0x6e) = 0; V(0x6e) < 8; V(0x6e)++) {
                    V(0x3e) = (int16_t)(direction_dy(V(0x6e)) + V(0x1a));
                    V(0x2e) = (int16_t)(direction_dx(V(0x6e)) + V(0x16));
                    set_unit(stack_at(V(0x2e), V(0x3e)));
                    if (UNIT >= 0 && (unit_byte(UNIT, UNIT_NATION) & 0x0f) == (uint8_t)NATION)
                        V(0x6) = (int16_t)(V(0x6) + CALLF(unit_stack_total, U16(UNIT), STACK_ATTACK_STRENGTH));
                }
                set_unit(V(0xa4));
                if (V(0xd8) >= V(0x6))
                    continue;
            }
        }
        if (V(0xe6) >= 1000 || V(0xe6) < 0)
            V(0xe6) = 1000;
        if (V(0xe6) >= 0xc || is_ship_type(unit_type_of(UNIT)))
            V(0x26) = (int16_t)(V(0x26) + ((V(0xe6) < 1 ? 1 : V(0xe6)) << 2));
        else
            V(0x26) = (int16_t)(V(0x26) - 999);
L_54f5:
        /* keeping on in the same direction */
        {
            int8_t last = (int8_t)unit_byte(UNIT, UNIT_AI_DIRECTION);
            if (last >= 0 && last < 8) {
                V(0xee) = (int16_t)(last - V(0x4e));
                V(0x6c) = V(0xee) > 0 ? V(0xee) : (int16_t)-(last - V(0x4e));
                if (V(0x6c) > 4)
                    V(0x6c) = (int16_t)(8 - V(0x6c));
                V(0x26) = (int16_t)(V(0x26) - (int16_t)((int16_t)(V(0x6c) * V(0x6c)) << 1));
            }
        }
        /* enemies around the tile */
        for (V(0x6e) = 0; V(0x6e) < 8; V(0x6e)++) {
            V(0x3e) = (int16_t)(direction_dy(V(0x6e)) + V(0x1a));
            V(0x2e) = (int16_t)(direction_dx(V(0x6e)) + V(0x16));
            V(0xe) = (int16_t)CALLF(map_unit_nation, U16(V(0x2e)), U16(V(0x3e)));
            if (V(0xe) >= 0 && V(0xe) != NATION &&
                (CALLF(nation_relation, U16(NATION), U16(V(0xe))) & 0x60) == RELATION_MET &&
                unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) == 0) {
                for (V(0x94) = stack_at(V(0x2e), V(0x3e)); V(0x94) >= 0; V(0x94) = next_unit_on_tile(V(0x94)))
                    if (unit_type_byte(unit_type_of(V(0x94)), UNIT_TYPE_ATTACK) != 0)
                        V(0x26) = (int16_t)(V(0x26) - 10);
            }
            if (is_ship_type(unit_type_of(UNIT))) {
                V(0x90) = (int16_t)CALLF(colony_at, U16(V(0x2e)), U16(V(0x3e)));
                if (V(0x90) >= 0) {
                    V(0xe) = data_byte((uint16_t)(COLONIES + V(0x90) * COLONY_SIZE + COLONY_NATION));
                    V(0xae) = 0;
                    if ((CALLF(nation_relation, U16(NATION), U16(V(0xe))) & 0x60) == RELATION_MET) {
                        if (CALLF(colony_has_building, U16(V(0x90)), FORT))
                            V(0xae) = 0x14;
                        if (CALLF(colony_has_building, U16(V(0x90)), FORTRESS))
                            V(0xae) = 0x28;
                        for (V(0x56) = stack_at(V(0x2e), V(0x3e)); V(0x56) >= 0; V(0x56) = next_unit_on_tile(V(0x56)))
                            if (unit_type_of(V(0x56)) == ARTILLERY)
                                V(0xae) = (int16_t)(V(0xae) + 0x1e);
                        V(0xae) = (int16_t)(unit_byte(UNIT, UNIT_CARGO_COUNT) * V(0xae));
                        V(0x26) = (int16_t)(V(0x26) - V(0xae));
                    }
                }
            }
        }
        if (V(0xea)) {
            /* exploring: unseen land four tiles on counts */
            V(0x1a) = (int16_t)((direction_dy(V(0x4e)) << 2) + Y);
            V(0x16) = (int16_t)((direction_dx(V(0x4e)) << 2) + X);
            if (data_byte((uint16_t)(AI_COARSE_MAP + (V(0x16) >> 2) * 0x12 + (V(0x1a) >> 2))) == 0 &&
                !CALLF(map_is_water, U16(V(0x16)), U16(V(0x1a))) && CALLF(map_is_inner_tile, U16(V(0x16)), U16(V(0x1a))))
                V(0x26) = (int16_t)(V(0x26) + 8);
            if (V(0x32) && V(0x4e) >= 5 && V(0x4e) <= 7 && ((int16_t)data_word(MAP_WIDTH) >> 1) < X)
                V(0x26) = (int16_t)(V(0x26) + 4);
            for (V(0x6e) = 0; V(0x6e) < 8; V(0x6e)++) {
                V(0x3e) = (int16_t)(direction_dy(V(0x6e)) + V(0x1a));
                V(0x2e) = (int16_t)(direction_dx(V(0x6e)) + V(0x16));
                if (!CALLF(map_is_inner_tile, U16(V(0x2e)), U16(V(0x3e))))
                    continue;
                if (NATION < 4 &&
                    !((uint16_t)(0x10 << (NATION & 0xff)) & (uint8_t)CALLF(map_visibility, U16(V(0x2e)), U16(V(0x3e)))) &&
                    (!CALLF(map_is_water, U16(V(0x2e)), U16(V(0x3e))) || V(0x32)))
                    V(0x26) = (int16_t)(V(0x26) + 2);
                if ((int16_t)CALLF(map_unit_nation, U16(V(0x2e)), U16(V(0x3e))) >= 0)
                    V(0x26) = (int16_t)(V(0x26) - 2);
                if (V(0x68))
                    V(0x26) = (int16_t)(V(0x26) + data_byte((uint16_t)(TERRAIN_TYPES +
                                                                      CALLF(map_terrain_type, U16(V(0x2e)), U16(V(0x3e))) * 16 + 5)));
            }
        }
        if (V(0x26) > V(0xe0)) {
            V(0xe0) = V(0x26);
            DIRECTION = V(0x4e);
            V(0xcc) = V(0x7c);
        }
    }
    if (V(0xac))
        goto_debug(0x17b5, 0, 0, 0);     /* "AI19" */
    if (V(0xcc) != 0) {
        /* an attack: only with moves enough */
        if ((int16_t)((uint8_t)CALLF(unit_movement_points, U16(UNIT)) - unit_byte(UNIT, UNIT_MOVES_USED)) < 3)
            DIRECTION = 8;
        goto L_586a;
    }
    if (V(0x8c) != 0) {
        CALLF(colony_select, U16(V(0x60)));
        goto L_5888;
    }
    if ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_AI_ROLES) & 1) && V(0x2c) != 0) {
        V(0x40) = (int16_t)CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 0);
        if (V(0x40) != 0 && V(0x40) <= 4 && (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_UNITS) < 2) {
            set_unit_byte(UNIT, UNIT_AI_PLAN, 'B');
            goto L_5899;
        }
    }
    if ((unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_AI_ROLES) & 4) && CALLF(ai_goal_priority, U16(NATION), U16(X), U16(Y), 2) &&
        (int16_t)CALLF(unit_stack_total, U16(UNIT), STACK_UNITS) < 2) {
        set_unit_byte(UNIT, UNIT_AI_PLAN, 'e');
        goto L_5899;
    }
    if (unit_type_byte(unit_type_of(UNIT), UNIT_TYPE_ATTACK) > 1 && !is_ship_type(unit_type_of(UNIT)) && V(0xe8) != 0) {
        AX = (uint16_t)UNIT;
        r = (int16_t)CALLF0(unit_last_on_tile);
        AX = (uint16_t)UNIT;
        if ((int16_t)CALLF0(unit_first_on_tile) == r) {
            /* a lone soldier next to a foreign colony */
            for (V(0x4e) = 0; V(0x4e) < 8; V(0x4e)++) {
                V(0x1a) = (int16_t)(direction_dy(V(0x4e)) + Y);
                V(0x16) = (int16_t)(direction_dx(V(0x4e)) + X);
                V(0xe) = (int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a)));
                if (V(0xe) >= 0 && V(0xe) != NATION) {
                    set_unit_byte(UNIT, UNIT_AI_PLAN, 'F');
                    goto L_5899;
                }
            }
        }
    }
L_586a:
    set_unit_byte(UNIT, UNIT_AI_PLAN, '9');
    goto L_589e;
L_4722:
    set_unit_byte(UNIT, UNIT_HOME_VILLAGE, (uint8_t)V(0x60));
    CALLF(colony_select, U16(V(0x60)));
L_4567:
    set_goto(UNIT, '5', data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1)));
    goto L_5a78;
L_47b9:
    CALLF(unit_delete, U16(UNIT));
    return V(0xb6);
L_5888:
    set_data_byte((uint16_t)(selected_colony() + COLONY_AI_DEFENDERS_WANTED), (uint8_t)(data_byte((uint16_t)(selected_colony() + COLONY_AI_DEFENDERS_WANTED)) - 1));
    set_unit_byte(UNIT, UNIT_AI_PLAN, 'G');
L_5899:
    DIRECTION = 8;
L_589e:
    set_unit_byte(UNIT, UNIT_AI_DIRECTION, (uint8_t)DIRECTION);
    if (DIRECTION == 8) {
        if (unit_byte(UNIT, UNIT_ORDERS) != ORDERS_FORTIFY && unit_byte(UNIT, UNIT_ORDERS) != ORDERS_FORTIFIED)
            set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_FORTIFY);
        if (unit_byte(UNIT, UNIT_STATUS) & 2)
            set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_FORTIFIED);
        goto L_5a78;
    }
    Y = (int16_t)(Y + direction_dy(DIRECTION));
    X = (int16_t)(X + direction_dx(DIRECTION));
    if (CALLF(map_is_inner_tile, U16(X), U16(Y))) {
        set_unit_byte(UNIT, UNIT_ORDERS, 12);
        set_unit_byte(UNIT, UNIT_GOTO_X, (uint8_t)X);
        set_unit_byte(UNIT, UNIT_GOTO_Y, (uint8_t)Y);
    }
L_5a78:
    if (unit_byte(UNIT, UNIT_ORDERS) == 10 || unit_byte(UNIT, UNIT_ORDERS) == ORDERS_NONE) {
        set_unit_byte(UNIT, UNIT_AI_PLAN, '0');
        set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_FORTIFY);
    }
    if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_FORTIFY) {
        /* not next to a colony of a nation at peace with it */
        X = unit_byte(UNIT, UNIT_X);
        Y = unit_byte(UNIT, UNIT_Y);
        for (V(0x4e) = 0; V(0x4e) < 8; V(0x4e)++) {
            V(0x1a) = (int16_t)(direction_dy(V(0x4e)) + Y);
            V(0x16) = (int16_t)(direction_dx(V(0x4e)) + X);
            V(0xe) = (int16_t)CALLF(map_colony_nation, U16(V(0x16)), U16(V(0x1a)));
            if (V(0xe) >= 0 && V(0xe) != NATION && (CALLF(nation_relation, U16(NATION), U16(V(0xe))) & RELATION_PEACE)) {
                set_unit_byte(UNIT, UNIT_ORDERS, ORDERS_NONE);
                break;
            }
        }
    }
    if (unit_byte(UNIT, UNIT_ORDERS) == ORDERS_AI_GO_TO && unit_byte(UNIT, UNIT_GOTO_X) == unit_byte(UNIT, UNIT_X) &&
        unit_byte(UNIT, UNIT_GOTO_Y) == unit_byte(UNIT, UNIT_Y)) {
        if (is_ship_type(unit_type_of(UNIT)) && unit_byte(UNIT, UNIT_AI_PLAN) == '1')
            set_unit_byte(UNIT, UNIT_AI_PLAN, 'B');
        CALLF(unit_use_up_moves, U16(UNIT));
    }
    V(0xb6) = 0;
    return V(0xb6);
}

/* (checked while a human player plays: in the automated game the news of what the unit does is
 * shown and times out on the clock) */
LIFTED_FAR_CHECKED_WHEN(ai_unit_plan, any_human_player()) /* int (int unit) */
{
    uint16_t entry_sp = SP;
    /* (kept for a call within a call: the original's locals are on its stack) */
    int16_t saved_locals[0x78], saved_unit = arg_unit;
    uint8_t saved_loads[16];
    uint16_t saved_address = arg_address, saved_bp = frame_bp;
    memcpy(saved_locals, frame_locals, sizeof frame_locals);
    memcpy(saved_loads, loads, sizeof loads);
    arg_address = (uint16_t)(SP + 4);
    arg_unit = (int16_t)RW(SS, arg_address);
    frame_bp = (uint16_t)(SP - 2);
    for (int i = 1; i < 0x78; i++)
        frame_locals[i] = (int16_t)RW(SS, (uint16_t)(frame_bp - 2 * i));
    SP = (uint16_t)(frame_bp - 0xee - 4);   /* the original's frame (and di, si) */
    int16_t result = plan();
    SP = entry_sp;
    memcpy(frame_locals, saved_locals, sizeof frame_locals);
    memcpy(loads, saved_loads, sizeof loads);
    arg_unit = saved_unit;
    arg_address = saved_address;
    frame_bp = saved_bp;
    AX = (uint16_t)result;
}
