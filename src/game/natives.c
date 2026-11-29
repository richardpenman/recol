/* The natives (overlay 12): their villages (founded, destroyed with their braves, a tribe wiped
 * out), the turns of the villages and tribes, and where the braves walk. */
#include "natives.h"

/* ---- villages ---- */

/* The most people a village holds: 3 + twice its tribe's level, a capital 1 + the level more. */
static int16_t max_population(int16_t village)
{
    uint16_t level = data_byte((uint16_t)(tribe_record((int16_t)(village_byte(village, VILLAGE_NATION) - 4)) +
                                          TRIBE_LEVEL));
    int16_t most = (int16_t)(level * 2 + 3);
    if (village_byte(village, VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
        most = (int16_t)(most + level + 1);
    return most;
}

LIFTED_FAR(village_max_population) /* int (int village) */
{
    return_word((uint16_t)((uint16_t)max_population((int16_t)arg_far(0))));
}

/* A new village of the nation (a tribe) at x, y, full of people: its index, or -1 when there are
 * already 84. */
static void village_create_body(void)
{
    int16_t nation = (int16_t)frame_arg(0), x = (int16_t)frame_arg(1), y = (int16_t)frame_arg(2);
    int16_t village = -1;
    if ((int16_t)data_word(VILLAGE_COUNT) < MAXIMUM_VILLAGE_COUNT) {
        village = (int16_t)data_word(VILLAGE_COUNT);
        set_data_word(VILLAGE_COUNT, (uint16_t)(village + 1));
        CALLF(village_select, U16(village));
        CALLF(tribe_select, U16(nation - 4));
        uint16_t record = data_word(SELECTED_VILLAGE_RECORD);
        set_data_byte((uint16_t)(record + VILLAGE_NATION), (uint8_t)nation);
        set_data_byte((uint16_t)(record + VILLAGE_X), (uint8_t)x);
        set_data_byte((uint16_t)(record + VILLAGE_Y), (uint8_t)y);
        /* (the capital flag looked at is the old record's: it is cleared below) */
        uint8_t population = (uint8_t)max_population(village);
        record = data_word(SELECTED_VILLAGE_RECORD);
        set_data_byte((uint16_t)(record + VILLAGE_POPULATION), population);
        set_data_byte((uint16_t)(record + VILLAGE_MISSION), 0xff);
        set_data_byte((uint16_t)(record + VILLAGE_GROWTH), 0);
        CALLF(map_flags_pointer, U16(x), U16(y));
        FarPointer flags = far_pointer_result();
        set_far_byte(flags, 0, (uint8_t)(far_byte(flags, 0) | TILE_HAS_SETTLEMENT));
        CALLF(map_set_occupant_nation, U16(x), U16(y), U16(nation));
        set_village_byte(village, VILLAGE_FLAGS, 0);
        set_village_byte(village, VILLAGE_HAGGLED_CARGO, 0xff);
        set_village_byte(village, VILLAGE_LAST_SOLD, 0xff);
        set_village_byte(village, VILLAGE_LAST_BOUGHT, 0xff);
    }
    return_word((uint16_t)((uint16_t)village));
}

LIFTED_FAR(village_create) /* int (int nation, int x, int y) */
{
    frame_open(0x6, 0);
    village_create_body();
    frame_close();
}

static int tribe_survives_village(int16_t village)
{
    return data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + village_byte(village, VILLAGE_NATION) - 4)) > 1;
}

/* Removes a village: the settlement off the map, its braves with it (the others' villages
 * renumbered); the tribe's last village wipes it out (EXTINCT), otherwise its strength and gold
 * lose the village's share. */
static void village_delete_body(void)
{
    int16_t village = (int16_t)frame_arg(0);
    CALLF(village_select, U16(village));
    CALLF(map_set_flags, village_byte(village, VILLAGE_X), village_byte(village, VILLAGE_Y), TILE_HAS_SETTLEMENT, 0);
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        if (unit_nation_of(unit) < EUROPEAN_NATION_COUNT)
            continue;
        int8_t home = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
        if (home == (int8_t)village)
            CALLF(unit_delete, U16(unit));
        else if (home > (int8_t)village)
            set_unit_byte(unit, UNIT_HOME_VILLAGE, (uint8_t)(home - 1));
    }
    for (int16_t i = village; i < (int16_t)(data_word(VILLAGE_COUNT) - 1); i++)
        for (uint16_t b = 0; b < VILLAGE_SIZE; b++)
            set_village_byte(i, b, village_byte((int16_t)(i + 1), b));
    set_data_word(VILLAGE_COUNT, (uint16_t)(data_word(VILLAGE_COUNT) - 1));
    uint16_t count = (uint16_t)(TRIBE_VILLAGE_COUNTS + data_word(SELECTED_TRIBE));
    set_data_byte(count, (uint8_t)(data_byte(count) - 1));
    if (data_byte(count) == 0) {
        uint16_t tribe = data_word(SELECTED_TRIBE_RECORD);
        set_data_byte((uint16_t)(tribe + TRIBE_FLAGS), (uint8_t)(data_byte((uint16_t)(tribe + TRIBE_FLAGS)) | TRIBE_FLAGS_EXTINCT));
        CALLF(message_set_table_string, 0, CALLF(nation_adjective, data_word(SELECTED_TRIBE_NATION)));
        CALLF(message_show_with_advisor, EXTINCT_SECTION, 3);
    } else {
        uint16_t tribe = data_word(SELECTED_TRIBE_RECORD);
        int16_t divisor = (int16_t)(-1 - data_byte(count));
        uint16_t field = (uint16_t)(tribe + TRIBE_HORSE_HERDS);
        set_data_byte(field, (uint8_t)(data_byte(field) + (int16_t)(int8_t)data_byte(field) / divisor));
        field = (uint16_t)(tribe + TRIBE_HORSES);
        set_data_word(field, (uint16_t)(data_word(field) + (int16_t)data_word(field) / divisor));
    }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(village_delete, tribe_survives_village((int16_t)arg_far(0))) /* (int village) */
{
    frame_open(0x2, 2);
    village_delete_body();
    frame_close();
}

/* Removes all the tribe's villages (and so the tribe). */
static void tribe_delete_villages_body(void)
{
    uint8_t nation = (uint8_t)(frame_arg(0) + 4);
    for (int16_t village = (int16_t)(data_word(VILLAGE_COUNT) - 1); village >= 0; village--)
        if (village_byte(village, VILLAGE_NATION) == nation)
            CALLF(village_delete, U16(village));
    return_void();
}

LIFTED_FAR_UNCHECKED(tribe_delete_villages) /* (int tribe) */
{
    frame_open(0x4, 0);
    tribe_delete_villages_body();
    frame_close();
}

/* ---- native units ---- */

static int16_t alarm_at(int16_t tribe, int16_t nation) { return (int16_t)CALLF(tribe_alarm, U16(tribe), U16(nation)); }
static int16_t quarter_of(int16_t percent) { return (int16_t)CALLF(percent_quarter, U16(percent)); }
static int16_t distance(int16_t dx, int16_t dy) { return (int16_t)CALLF(map_distance, U16(dx), U16(dy)); }
static uint8_t region_at(int16_t x, int16_t y) { return (uint8_t)CALLF(map_region, U16(x), U16(y)); }
static uint16_t unit_word(int16_t unit, uint16_t field) { return data_word((uint16_t)(ai_unit(unit) + field)); }
static uint8_t colony_byte(int16_t colony, uint16_t field)
{
    return data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + field));
}
/* The village's own alarm at the nation (a word per European nation). */
static int16_t village_alarm(int16_t village, int16_t nation)
{
    return (int16_t)data_word((uint16_t)(village_record(village) + VILLAGE_ALARM + nation * 2));
}
static int16_t home_alarm(int16_t unit, int16_t nation)
{
    return village_alarm((int8_t)unit_byte(unit, UNIT_HOME_VILLAGE), nation);
}

/* What a brave sets out to do in the direction it chose (native_unit_choose_direction). */
enum {
    AIM_FOREIGN_LAND = 0x01,    /* the tile is another nation's */
    AIM_OCCUPIED = 0x02,        /* other units or a settlement are there */
    AIM_ALARMED = 0x04,         /* the tribe is alarmed (75%) at the tile's European nation */
    AIM_ATTACK = 0x08,
    AIM_LOOT = 0x10,            /* a loaded wagon train there */
    AIM_ANGRY = 0x40,           /* the village (128) or tribe is angry at the tile's nation */
    AIM_VISIT = 0x80,           /* towards a nation's wagon train or settlement in peace */
};

/* Whether a step of the brave might surprise a human player's colony (INDIANSURPRISE) or the debug
 * display waits for a key: the brave's neighbours are no human player's land. */
static int brave_step_quiet(int16_t unit)
{
    if (data_word(DEBUG_FLAGS) & 2)
        return 0;
    for (int d = 0; d < DIRECTION_COUNT; d++) {
        int16_t nation = occupant_nation((int16_t)(unit_byte(unit, UNIT_X) + direction_dx(d)),
                                         (int16_t)(unit_byte(unit, UNIT_Y) + direction_dy(d)));
        /* (as the original, a tile of no nation looks at the byte before the players' records) */
        if (nation < EUROPEAN_NATION_COUNT && is_human_player(nation))
            return 0;
    }
    return 1;
}

/* Where a brave goes (a direction, 8: stays and fortifies; -1 when its village is gone, and the
 * brave with it). Each of the 9 tiles around gets a score: the land (roads, rivers, the
 * direction it went last), the distance from its village (less for an armed or mounted brave or
 * an alarmed tribe), Europeans' wagon trains and settlements to visit, or (when alarmed or angry)
 * to attack, judged by the loot and the odds, the colonies the tribe likes or fears, and a little
 * chance; the best wins. Staying at its village arms and mounts the brave with the tribe's
 * muskets and horses. An attack on a human player's colony's surroundings is announced
 * (INDIANSURPRISE); a brave long away from a colony it may visit heads there. */
static void native_unit_choose_direction_body(void)
{
    int16_t unit = (int16_t)frame_arg(0);
    /* (the original reads a flag it sets only for some tiles: at first what its frame held) */
    int16_t angry = (int16_t)RW(SS, frame_local(0x14));
    int16_t best_flags = 0, attacking = 0, shown = 0;
    int16_t turn = (int16_t)data_word(TURN);
    int16_t clock = (int16_t)(turn + turn / -25);
    int16_t x0 = unit_byte(unit, UNIT_X), y0 = unit_byte(unit, UNIT_Y);
    int16_t nation = unit_nation_of(unit);
    int16_t tribe = (int16_t)(nation - 4);
    CALLF(tribe_select, U16(tribe));
    int16_t road_here = (int16_t)(CALLF(map_flags, U16(x0), U16(y0)) & 0x0a);
    int16_t river_here = (int16_t)(CALLF(map_terrain, U16(x0), U16(y0)) & 0x40);
    int16_t foreigners_near = (int16_t)CALLF(map_open_tile_near_foreigners, U16(x0), U16(y0), U16(nation));
    int16_t foreign_nation = (int16_t)data_word(ADJACENT_FOREIGN_NATION);
    int16_t best_direction = 8;
    uint8_t region = region_at(x0, y0);
    if (data_word(DEBUG_FLAGS) & 2) {
        if (data_word(REVEAL_MAP) != 0 || (int16_t)data_word(PLAYER_NATION) >= 4 ||
            ((uint16_t)(0x10 << data_byte(PLAYER_NATION)) & (uint8_t)CALLF(map_visibility, U16(x0), U16(y0)))) {
            CALLF(unit_set_seen_by, U16(unit), data_word(PLAYER_NATION));
            shown = 1;
        }
    }
    if (shown)
        CALLF(map_view_redraw_tile, U16(x0), U16(y0));
    int16_t colony = (int16_t)CALLF(colony_find_nearest, U16(x0), U16(y0), U16(-1), region);
    int16_t home = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
    if (home < 0 || home >= (int16_t)data_word(VILLAGE_COUNT)) {
        CALLF(unit_delete, U16(unit));
        return_word((uint16_t)(0xffff));
        return;
    }
    CALLF(village_select, U16(home));
    int16_t vx = village_byte(home, VILLAGE_X), vy = village_byte(home, VILLAGE_Y);
    distance((int16_t)(x0 - vx), (int16_t)(y0 - vy));
    if (region_at(vx, vy) != region)
        home = -1;
    /* a colony near the village, its people's worth of a visit */
    int16_t colony_distance = -1;
    if (colony >= 0) {
        uint16_t village = selected_village();
        colony_distance = (int16_t)CALLF(map_distance_between, colony_byte(colony, COLONY_X), colony_byte(colony, COLONY_Y),
                                         data_byte((uint16_t)(village + VILLAGE_X)), data_byte((uint16_t)(village + VILLAGE_Y)));
        int8_t reach = (int8_t)((int8_t)colony_byte(colony, COLONY_POPULATION) >> 1);
        if (reach < 2)
            reach = 2;
        if (reach < colony_distance)
            colony_distance = -1;
    }
    /* the European soldiers next to the village (more than one: a threat) */
    int16_t threat_nation = -1, threats = 0;
    for (int16_t d = 0; d < 8; d++) {
        uint16_t village = selected_village();
        int16_t y = (int16_t)(direction_dy(d) + data_byte((uint16_t)(village + VILLAGE_Y)));
        int16_t x = (int16_t)(direction_dx(d) + data_byte((uint16_t)(village + VILLAGE_X)));
        int16_t occupant = (int8_t)CALLF(map_occupant_nation, U16(x), U16(y));
        if (occupant < 0 || occupant >= 4)
            continue;
        if (CALLF(map_is_water, U16(x), U16(y)))
            continue;
        int16_t other = ai_stack_at(x, y);
        if (other < 0)
            continue;
        int16_t armed = 0;
        for (; other >= 0; other = ai_next_on_tile(other)) {
            uint8_t type = unit_type_of(other);
            if (!is_ship_type(type) && unit_type_byte(type, UNIT_TYPE_ATTACK) > 1)
                armed++;
        }
        if (armed > 0) {
            int16_t settlement = (int16_t)CALLF(colony_at, U16(x), U16(y));
            if (settlement >= 0)
                armed = (int16_t)(armed - ((int8_t)colony_byte(settlement, COLONY_POPULATION) >> 2));
        }
        if (armed <= 0)
            continue;
        threats = (int16_t)(threats + armed);
        threat_nation = occupant;
    }
    if (threats < 2) {
        threats = 0;
        threat_nation = -1;
    }
    int16_t hostility = 0;
    for (int16_t other = 0; other < 4; other++) {
        if (alarm_at(tribe, other) >= 75)
            hostility++;
        if (home_alarm(unit, other) >= 0x80)
            hostility++;
    }
    int16_t best_score = -1;
    int16_t alarm = 0, occupant = 0, village_anger = 0, alarmed = 0;
    for (int16_t d = 0; d < 9; d++) {
        int16_t y = (int16_t)(direction_dy(d) + y0);
        int16_t x = (int16_t)(direction_dx(d) + x0);
        int16_t score = 200, flags = 0;
        int16_t terrain = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
        if (terrain == 0x19 || terrain == 0x1a)
            continue;
        if (CALLF(map_has_rumour, U16(x), U16(y)))
            continue;
        if (terrain == 0x18)
            continue;
        occupant = (int8_t)CALLF(map_occupant_nation, U16(x), U16(y));
        int16_t units_nation = (int16_t)CALLF(map_unit_nation, U16(x), U16(y));
        int16_t settlement_nation = (int16_t)CALLF(map_settlement_nation, U16(x), U16(y));
        int16_t road = (int16_t)(CALLF(map_flags, U16(x), U16(y)) & 0x0a);
        int16_t river = (int16_t)(CALLF(map_terrain, U16(x), U16(y)) & 0x40);
        int16_t resource = (int16_t)CALLF(map_special_resource, U16(x), U16(y)) != -1;
        if (occupant < 0 || occupant == nation) {
            alarmed = 0;
            angry = 0;
            village_anger = 0;
        } else {
            flags |= AIM_FOREIGN_LAND;
            village_anger = home_alarm(unit, occupant);
            if (occupant >= 4)
                alarmed = 0;
            else {
                angry = village_anger >= 0x80;
                alarmed = alarm_at((int16_t)data_word(SELECTED_TRIBE), occupant) >= 75;
                if (alarmed)
                    angry = 1;
                if (occupant == threat_nation)
                    angry = 1;
            }
            if (alarmed)
                flags |= AIM_ALARMED;
            if (angry)
                flags |= AIM_ANGRY;
        }
        int16_t occupied = 0;
        int16_t other_nation = units_nation >= 0 ? units_nation : settlement_nation;
        if (other_nation == nation)
            other_nation = -1;
        if (other_nation >= 0) {
            flags |= AIM_OCCUPIED;
            occupied = 1;
        }
        /* a free tile next to a European settlement or wagon train: a visit */
        int16_t visited = -1, visit_score = -1;
        if (!occupied) {
            for (int16_t e = 0; e < 8; e++) {
                int16_t y2 = (int16_t)(direction_dy(e) + y);
                int16_t x2 = (int16_t)(direction_dx(e) + x);
                if (x2 == x0 && y2 == y0)
                    continue;
                int16_t worth = 100;
                int16_t other = (int16_t)CALLF(map_settlement_nation, U16(x2), U16(y2));
                if (other < 0) {
                    int16_t wagon = ai_stack_at(x2, y2);
                    if (wagon < 0)
                        continue;
                    if ((uint8_t)unit_nation_of(wagon) == (uint8_t)nation)
                        continue;
                    if (unit_type_of(wagon) != WAGON_TRAIN)
                        continue;
                    other = (int16_t)unit_nation_of(wagon);
                    worth = (int16_t)(worth >> 1);
                }
                if (other < 0 || other >= 4)
                    continue;
                worth = (int16_t)(worth + (alarm_at((int16_t)data_word(SELECTED_TRIBE), other) >> 1));
                if (worth >= visit_score) {
                    visit_score = worth;
                    visited = other;
                }
            }
        }
        uint16_t village = selected_village();
        int16_t from_village = (int16_t)CALLF(map_distance_between, U16(x), U16(y), data_byte((uint16_t)(village + VILLAGE_X)),
                                              data_byte((uint16_t)(village + VILLAGE_Y)));
        if (visited >= 0) {
            village_anger = home_alarm(unit, visited);
            angry = village_anger >= 0x80;
            alarmed = alarm_at((int16_t)data_word(SELECTED_TRIBE), visited) >= 75;
            int16_t away = (int16_t)(clock - (int16_t)unit_word(unit, UNIT_NATIVE_VISIT_TURN));
            if (!angry && !alarmed && away < from_village * 2 + 5)
                continue;
            visit_score = (int16_t)(visit_score + away * 2);
            score = (int16_t)(score + visit_score);
            if (!alarmed)
                flags |= AIM_VISIT;
        }
        if (!occupied && visited < 0 && colony_distance >= 0) {
            int16_t people = (int16_t)(data_byte((uint16_t)(NATION_PEOPLE + colony_byte(colony, COLONY_NATION))) >> 3);
            if (people + colony_distance * 2 + 5 <= (int16_t)(clock - (int16_t)unit_word(unit, UNIT_NATIVE_VISIT_TURN))) {
                int16_t far = distance((int16_t)(x - colony_byte(colony, COLONY_X)), (int16_t)(y - colony_byte(colony, COLONY_Y)));
                if (far < 12)
                    score = (int16_t)(score + (12 - far) * 10);
            }
        }
        if (occupied) {
            /* an attack: the loot against the odds */
            if (occupant >= 4)
                continue;
            alarm = alarm_at(tribe, occupant);
            if (alarm > 100)
                alarm = 100;
            if (units_nation < 0 && settlement_nation < 0) {
                score = (int16_t)(score - (50 - alarm));
                goto rest;
            }
            int16_t worth_it = 0, loot = 0, treasure = 0;
            int16_t alone = CALLF(unit_stack_total, U16(unit), STACK_UNITS) == 1;
            if (units_nation >= 0) {
                int16_t other = ai_stack_at(x, y);
                score = (int16_t)(score + data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + 3)) * 4);
                for (; other >= 0; other = ai_next_on_tile(other)) {
                    switch (unit_type_of(other)) {
                    case TREASURE:
                        if (alone) {
                            score = (int16_t)(score + 50);
                            worth_it = 1;
                        }
                        treasure = 1;
                        break;
                    case SOLDIER:
                    case DRAGOON:
                        if (from_village <= 1)
                            score = (int16_t)(score + (threats + 5) * 4);
                        break;
                    case ARTILLERY:
                        score = (int16_t)(score + 35);
                        loot = 1;
                        worth_it = alone;
                        break;
                    case COLONIST:
                        score = (int16_t)(score + 5);
                        worth_it = alone;
                        break;
                    case PIONEER:
                        score = (int16_t)(score + 10);
                        worth_it = alone;
                        break;
                    case SCOUT:
                        score = (int16_t)(score + 10);
                        break;
                    case WAGON_TRAIN:
                        score = (int16_t)(score + 2);
                        if (unit_byte(other, UNIT_CARGO_COUNT) != 0) {
                            loot = 1;
                            flags |= AIM_LOOT;
                            score = (int16_t)(score + 8);
                        }
                        if (!loot && random_number(50, 100) >= alarm)
                            break;
                        if ((int16_t)unit_word(other, UNIT_PREVIOUS_ON_TILE) < 0 &&
                            (int16_t)unit_word(other, UNIT_NEXT_ON_TILE) < 0) {
                            score = (int16_t)(score + 10);
                            loot = 1;
                            worth_it = 1;
                        }
                        break;
                    default:
                        break;
                    }
                }
            }
            if (settlement_nation >= 0) {
                if (alarm >= 75)
                    score = (int16_t)(score + 20);
                if (alarm >= 50)
                    score = (int16_t)(score + 10);
            }
            if (alarm <= 25 && !angry) {
                if (!worth_it || !treasure)
                    continue;
                if (random_number(0, 7) != 0)
                    continue;
            } else if (settlement_nation < 0 && village_anger >= 0x20)
                angry = 1;
            score = (int16_t)(score - (50 - alarm));
            quarter_of(alarm);
            if (!worth_it && !angry)
                continue;
            flags |= AIM_ATTACK;
            attacking = 1;
        }
    rest:;
        /* at its own village: arming and mounting */
        int16_t equip = 0;
        if (nation == settlement_nation) {
            if ((int8_t)selected_tribe_byte(TRIBE_MUSKETS) > 0 &&
                (unit_type_of(unit) == BRAVE || unit_type_of(unit) == MOUNTED_BRAVE)) {
                score = (int16_t)(score + 20);
                equip = 1;
            }
            if ((int16_t)data_word((uint16_t)(selected_tribe() + TRIBE_HORSES)) >= 25 &&
                (uint8_t)CALLF(unit_movement_points, U16(unit)) <= 3) {
                score = (int16_t)(score + 20);
                equip = 1;
            }
        }
        if (d != 8) {
            if (units_nation >= 0 && units_nation == nation) {
                int16_t other = ai_stack_at(x, y);
                if (ai_next_on_tile(other) >= 0 && settlement_nation < 0)
                    continue;
                score = (int16_t)(score - 40);
            }
        } else {
            score = (int16_t)(score - (CALLF(unit_stack_total, U16(unit), STACK_UNITS) - 1) * 40);
            if (attacking || random_number(0, (int16_t)((selected_tribe_byte(TRIBE_LEVEL) + 1) * 4)) == 0)
                score = (int16_t)(score - 25);
        }
        if (d != 8) {
            int16_t last = (int8_t)unit_byte(unit, UNIT_AI_DIRECTION);
            if (last == d)
                score = (int16_t)(score + 4);
            else if (CALLF(directions_adjacent, U16(d), U16(last)))
                score = (int16_t)(score + 3);
            else if ((int8_t)(last ^ 4) == d)
                score = (int16_t)(score - 6);
            if ((road && road_here) || (!(d & 1) && river && river_here))
                score = (int16_t)(score + 4);
        } else if (!hostility) {
            if (foreigners_near) {
                if (foreign_nation < 4) {
                    alarm = alarm_at(tribe, foreign_nation);
                    if (quarter_of(alarm) > 0)
                        score = (int16_t)(score + ((alarm - 50) >> 1) + 8);
                }
            } else if (!equip)
                continue;
        } else if (foreigners_near) {
            if (foreign_nation < 4 && alarm_at(tribe, foreign_nation) >= 95)
                score = (int16_t)(score + 16);
            else if (foreign_nation < 4) {
                alarm = alarm_at(tribe, foreign_nation);
                if (quarter_of(alarm) > 0)
                    score = (int16_t)(score + ((alarm - 50) >> 1) + 5);
            }
        }
        /* far from home */
        if (home >= 0) {
            int16_t far = distance((int16_t)(x - village_byte(home, VILLAGE_X)), (int16_t)(y - village_byte(home, VILLAGE_Y)));
            if (far > 2) {
                int16_t penalty = (int16_t)(far * 3);
                if (hostility)
                    penalty = (int16_t)(penalty >> 1);
                if (CALLF(unit_is_armed, U16(unit)))
                    penalty = (int16_t)(penalty >> 1);
                if (CALLF(unit_is_mounted, U16(unit)))
                    penalty = (int16_t)(penalty >> 2);
                score = (int16_t)(score - penalty);
            }
        }
        if (CALLF(map_find_adjacent_foreign_nation, U16(x), U16(y), U16(nation))) {
            int16_t other = (int16_t)data_word(ADJACENT_FOREIGN_NATION);
            if (other >= 4)
                score = (int16_t)(score - 25);
            else {
                if (!(CALLF(nation_relation, U16(nation), U16(other)) & RELATION_MET))
                    score = (int16_t)(score + 50);
                alarm = alarm_at(tribe, other);
                if (quarter_of(alarm) > 0)
                    score = (int16_t)(score + ((alarm_at(tribe, other) - 50) >> 2));
            }
        }
        int16_t far = 0;
        if (!hostility) {
            if (occupant < 0)
                score = (int16_t)(score + 5);
            if (colony < 0 || region_at(x, y) != region)
                goto chance;
            far = distance((int16_t)(x - colony_byte(colony, COLONY_X)), (int16_t)(y - colony_byte(colony, COLONY_Y)));
            alarm = alarm_at(tribe, colony_byte(colony, COLONY_NATION));
            if (far >= 12)
                goto chance;
            goto liking;
        }
        if (!angry && !alarmed) {
            if (settlement_nation >= 0)
                continue;
        } else {
            score = (int16_t)(score + 5);
            if (resource)
                score = (int16_t)(score + 10);
            int16_t target = (int16_t)CALLF(colony_at, U16(x), U16(y));
            if (target >= 0) {
                CALLF(colony_select, U16(target));
                score = (int16_t)(score + 500);
            } else if (units_nation >= 0) {
                int16_t defender = (int16_t)CALLF(unit_stack_choose_defender, U16(ai_stack_at(x, y)), U16(nation));
                int16_t attack = (int16_t)((int16_t)(CALLF(unit_combat_strength, U16(unit), 1) * 3) >> 1);
                int16_t defence = (int16_t)CALLF(unit_defence_strength, U16(defender), U16(unit));
                if (unit_type_of(defender) == ARTILLERY)
                    defence = (int16_t)(defence >> 3);
                AX = (uint16_t)defender;
                for (int16_t other = (int16_t)CALLF0(unit_first_on_tile); other >= 0; other = ai_next_on_tile(other)) {
                    switch (unit_type_of(other)) {
                    case COLONIST: score = (int16_t)(score + 4); break;
                    case SOLDIER: score = (int16_t)(score - 2); break;
                    case PIONEER: case MISSIONARY: case SCOUT: score = (int16_t)(score + 8); break;
                    case DRAGOON: score = (int16_t)(score - 1); break;
                    case TREASURE: case ARTILLERY: case WAGON_TRAIN: score = (int16_t)(score + 16); break;
                    default: break;
                    }
                }
                if (defence <= attack)
                    score = (int16_t)(score + attack - defence + 30);
                else
                    score = (int16_t)(score + (attack - defence) * 2);
            }
        }
        if (colony >= 0) {
            far = distance((int16_t)(x - colony_byte(colony, COLONY_X)), (int16_t)(y - colony_byte(colony, COLONY_Y)));
            if (region_at(x, y) == region) {
                int16_t relation = (int16_t)CALLF(nation_relation, U16(nation), colony_byte(colony, COLONY_NATION));
                if (alarm_at(tribe, colony_byte(colony, COLONY_NATION)) < 75) {
                    alarm = alarm_at(tribe, colony_byte(colony, COLONY_NATION));
                    if (far >= 12)
                        goto chance;
                    goto liking;
                }
                if (relation & RELATION_MET)
                    score = (int16_t)(score - far * 2);
            }
        }
        goto chance;
    liking:
        /* near a colony of a nation the tribe likes */
        {
            int16_t liking = (int16_t)(quarter_of(alarm) + 1);
            if (liking >= 1)
                liking = (int16_t)(quarter_of(alarm) + 1);
            else
                liking = 1;
            score = (int16_t)(score + ((int16_t)(liking * (12 - far)) >> 2));
        }
    chance:
        score = (int16_t)(score + random_number(1, 5));
        if (score < 0)
            score = 0;
        if (shown)
            CALLF(map_tile_draw_number, U16(x), U16(y), U16(score), 15);
        if (score > best_score) {
            best_score = score;
            best_direction = d;
            best_flags = flags;
        }
    }
    if (shown)
        CALLF0(key_read);
    set_unit_byte(unit, UNIT_AI_DIRECTION, (uint8_t)best_direction);
    if (best_direction == 8) {
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        set_unit_byte(unit, UNIT_ORDERS, orders == ORDERS_FORTIFY || orders == ORDERS_FORTIFIED ? ORDERS_FORTIFIED : ORDERS_FORTIFY);
        if ((int16_t)CALLF(map_settlement_nation, U16(x0), U16(y0)) == nation) {
            if ((int8_t)selected_tribe_byte(TRIBE_MUSKETS) > 0 &&
                (unit_type_of(unit) == BRAVE || unit_type_of(unit) == MOUNTED_BRAVE)) {
                set_unit_byte(unit, UNIT_TYPE, (uint8_t)(unit_type_of(unit) + 1));
                if (random_number(0, data_byte(DIFFICULTY)) == 0)
                    set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)(selected_tribe_byte(TRIBE_MUSKETS) - 1));
            }
            uint16_t horses = (uint16_t)(selected_tribe() + TRIBE_HORSES);
            if ((int16_t)data_word(horses) >= 25 && (uint8_t)CALLF(unit_movement_points, U16(unit)) <= 3) {
                set_unit_byte(unit, UNIT_TYPE, (uint8_t)(unit_type_of(unit) + 2));
                set_data_word(horses, (uint16_t)(data_word(horses) - 25));
            }
        }
    } else
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    int16_t x = 0, y = 0;
    if (best_flags & (AIM_OCCUPIED | AIM_ATTACK)) {
        y = (int16_t)(direction_dy(best_direction) + y0);
        x = (int16_t)(direction_dx(best_direction) + x0);
        occupant = (int8_t)CALLF(map_occupant_nation, U16(x), U16(y));
        uint16_t field = (uint16_t)(selected_tribe() + TRIBE_MOOD + occupant * 2);
        if (data_word(field) == 2)
            goto give_up;
        set_data_word(field, 1);
    }
    if ((best_flags & (AIM_OCCUPIED | AIM_ATTACK)) &&
        (int16_t)((uint8_t)CALLF(unit_movement_points, U16(unit)) - unit_byte(unit, UNIT_MOVES_USED)) < 3)
        goto give_up;
    if ((best_flags & AIM_ATTACK) && occupant < 4 && is_human_player(occupant)) {
        colony = (int16_t)CALLF(colony_find_nearest, U16(x), U16(y), U16(occupant), U16(-1));
        if (colony >= 0) {
            CALLF(map_view_redraw_area, U16(x), U16(y), U16(x), U16(y), 0);
            CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(nation)));
            CALLF(message_set_string, 1, U16(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME), DS);
            CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(nation)));
            CALLF(message_show_with_advisor, INDIAN_SURPRISE_SECTION, 1);
        }
    }
    if ((best_flags & (AIM_OCCUPIED | AIM_ATTACK)) || (best_flags & AIM_ALARMED)) {
        set_unit_byte(unit, UNIT_STATUS, (uint8_t)(unit_byte(unit, UNIT_STATUS) & ~UNIT_STATUS_NATIVE_VISITING));
        best_flags &= ~AIM_VISIT;
    }
    if (unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_NATIVE_VISITING) {
        set_unit_byte(unit, UNIT_STATUS, (uint8_t)(unit_byte(unit, UNIT_STATUS) & ~UNIT_STATUS_NATIVE_VISITING));
        CALLF(unit_check_contacts, U16(unit), unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
        goto give_up;
    }
    if (best_flags & AIM_VISIT) {
        set_data_word((uint16_t)(ai_unit(unit) + UNIT_NATIVE_VISIT_TURN), data_word(TURN));
        set_unit_byte(unit, UNIT_STATUS, (uint8_t)(unit_byte(unit, UNIT_STATUS) | UNIT_STATUS_NATIVE_VISITING));
    }
    if (!(best_flags & (AIM_OCCUPIED | AIM_ATTACK | AIM_VISIT)) && colony_distance >= 0) {
        int16_t people = (int16_t)(data_byte((uint16_t)(NATION_PEOPLE + colony_byte(colony, COLONY_NATION))) >> 3);
        if (people + colony_distance * 4 + 10 <= (int16_t)(clock - (int16_t)unit_word(unit, UNIT_NATIVE_VISIT_TURN))) {
            set_unit_byte(unit, UNIT_GOTO_X, colony_byte(colony, COLONY_X));
            set_unit_byte(unit, UNIT_GOTO_Y, colony_byte(colony, COLONY_Y));
            AX = (uint16_t)unit;
            int16_t direction = (int16_t)CALLF0(unit_goto_direction);
            if (direction >= 0) {
                int16_t x2 = (int16_t)(direction_dx(direction) + x0);
                int16_t y2 = (int16_t)(direction_dy(direction) + y0);
                int16_t settlement = (int16_t)CALLF(map_settlement_nation, U16(x2), U16(y2));
                if (settlement < 0 || settlement == nation) {
                    int16_t others = (int16_t)CALLF(map_unit_nation, U16(x2), U16(y2));
                    if (others < 0 || others == nation) {
                        best_direction = direction;
                        goto done;
                    }
                }
            }
        }
    }
    if (!(best_flags & (AIM_OCCUPIED | AIM_ATTACK | AIM_LOOT)) && (best_flags & AIM_FOREIGN_LAND) &&
        unit_byte(unit, UNIT_MOVES_USED) != 0)
        goto give_up;
    goto done;
give_up:
    best_direction = 8;
    CALLF(unit_use_up_moves, U16(unit));
done:
    if (best_direction == 8)
        CALLF(unit_use_up_moves, U16(unit));
    return_word((uint16_t)((uint16_t)best_direction));
}

LIFTED_FAR_CHECKED_WHEN(native_unit_choose_direction, brave_step_quiet((int16_t)arg_far(0))) /* int (int unit) */
{
    frame_open(0xa2, 1);
    native_unit_choose_direction_body();
    frame_close();
}

/* A brave's move: a step in the direction it chooses (which may be an attack), or none. */
static void native_unit_move_body(void)
{
    int16_t unit = (int16_t)frame_arg(0);
    int16_t direction = (int16_t)CALLF(native_unit_choose_direction, U16(unit));
    if (direction != 8)
        CALLF(unit_try_move_in_direction, U16(unit), U16(direction));
    else
        CALLF(unit_use_up_moves, U16(unit));
    return_void();
}

LIFTED_FAR_UNCHECKED(native_unit_move) /* (int unit) */
{
    frame_open(0x2, 0);
    native_unit_move_body();
    frame_close();
}

/* ---- the natives' turns ---- */

/* Whether no human player's alarm in the tribe is near the top (where a rise burns the player's
 * missions, with a message): a village's turn raises it by a few points at most. */
static int tribe_calm_towards_humans(int16_t tribe)
{
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (is_human_player(nation) &&
            (int16_t)data_word((uint16_t)(tribe_record(tribe) + TRIBE_ALARM + nation * 2)) >= 80)
            return 0;
    return 1;
}

static int village_calm_towards_humans(int16_t village)
{
    return tribe_calm_towards_humans((int16_t)(village_byte(village, VILLAGE_NATION) - 4));
}

static int8_t tension(int16_t nation) { return (int8_t)selected_tribe_byte((uint16_t)(TRIBE_TENSION + nation)); }
static void add_tension(int16_t nation, int16_t amount)
{
    set_selected_tribe_byte((uint16_t)(TRIBE_TENSION + nation), (uint8_t)(tension(nation) + amount));
}
static uint16_t village_alarm_field(int16_t nation) { return (uint16_t)(selected_village() + VILLAGE_ALARM + nation * 2); }

/* A village's turn: it grows towards its most people, or (asked to) trains a brave, armed and
 * mounted when the tribe has the muskets and horses; the tribe's tension grows with the nations it
 * has met (the more alarmed, the faster), a mission calms it and the village (Jesuits, a capital
 * and de las Casas more, de Sepulveda less), the most threatening nation's presence alarms both;
 * each 8 points of tension move the tribe's alarm at the nation by one. */
static void village_process_turn_body(void)
{
    int16_t village = (int16_t)frame_arg(0);
    int16_t growing = 0;
    CALLF(village_select, U16(village));
    uint8_t most = (uint8_t)max_population(village);
    if (most > selected_village_byte(VILLAGE_POPULATION))
        growing = 2;
    if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_WANTS_BRAVE)
        growing = 1;
    if (growing) {
        set_selected_village_byte(VILLAGE_GROWTH,
                                  (uint8_t)(selected_village_byte(VILLAGE_GROWTH) + selected_village_byte(VILLAGE_POPULATION)));
        if ((int8_t)selected_village_byte(VILLAGE_GROWTH) >= 20) {
            set_selected_village_byte(VILLAGE_GROWTH, 0);
            if (growing == 2)
                set_selected_village_byte(VILLAGE_POPULATION, (uint8_t)(selected_village_byte(VILLAGE_POPULATION) + 1));
            else {
                int16_t type = BRAVE;
                if ((int8_t)selected_tribe_byte(TRIBE_MUSKETS) > 0) {
                    if (random_number(0, data_byte(DIFFICULTY)) == 0)
                        set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)(selected_tribe_byte(TRIBE_MUSKETS) - 1));
                    type++;
                }
                uint16_t horses = (uint16_t)(selected_tribe() + TRIBE_HORSES);
                if ((int16_t)data_word(horses) >= 50) {
                    set_data_word(horses, (uint16_t)(data_word(horses) - 50));
                    type = (int16_t)(type + 2);
                }
                int16_t unit = (int16_t)CALLF(unit_create, U16(type), selected_village_byte(VILLAGE_NATION),
                                              selected_village_byte(VILLAGE_X), selected_village_byte(VILLAGE_Y));
                if (unit >= 0) {
                    set_unit_byte(unit, UNIT_HOME_VILLAGE, (uint8_t)village);
                    set_selected_village_byte(VILLAGE_FLAGS, (uint8_t)(selected_village_byte(VILLAGE_FLAGS) & ~VILLAGE_FLAGS_WANTS_BRAVE));
                }
            }
        }
    }
    if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
        for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
            if (!(CALLF(nation_relation, U16(nation), data_word(SELECTED_TRIBE_NATION)) & RELATION_MET))
                continue;
            int16_t alarm = (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation));
            int16_t quarter = (int16_t)CALLF(percent_quarter, U16(alarm));
            quarter = (int16_t)(quarter * quarter);
            int16_t rises = 0;
            for (int16_t i = 0; quarter + 1 > i; i++)
                if (random_number(0, (int16_t)(12 - quarter)) == 0)
                    rises++;
            add_tension(nation, rises);
        }
    }
    uint16_t threat = frame_local(4);
    int16_t threatening = (int16_t)CALLF(village_most_threatening_nation, data_word(SELECTED_VILLAGE), threat);
    int16_t mission = (int8_t)selected_village_byte(VILLAGE_MISSION);
    if (mission >= 0)
        mission &= 0x0f;
    if (mission >= 0 || threatening >= 0) {
        int capital = (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL) != 0;
        if (mission >= 0) {
            int16_t calm = (int16_t)((selected_village_byte(VILLAGE_MISSION) & VILLAGE_MISSION_JESUIT ? 4 : 1) << capital);
            if (CALLF(nation_has_founding_father, U16(mission), BARTOLOME_DE_LAS_CASAS))
                calm = (int16_t)(calm << 1);
            if (CALLF(nation_has_founding_father, U16(mission), JUAN_DE_SEPULVEDA))
                calm = (int16_t)(calm >> 1);
            add_tension(mission, calm);
            uint16_t field = village_alarm_field(mission);
            int16_t alarm = (int16_t)(data_word(field) - calm * 3);
            set_data_word(field, (uint16_t)(alarm < 0 ? 0 : alarm));
        }
        if (threatening >= 0) {
            int16_t alarm = (int16_t)(RW(SS, threat) << capital);
            add_tension(threatening, (int16_t)-alarm);
            if (threatening == mission)
                alarm = (int16_t)(alarm >> 1);
            alarm = (int16_t)(alarm + (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(threatening)) / 5);
            uint16_t field = village_alarm_field(threatening);
            set_data_word(field, (uint16_t)(data_word(field) + alarm));
        }
        if (mission >= 0)
            while (tension(mission) >= 8) {
                add_tension(mission, -8);
                CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(mission), U16(-1), 3);
            }
        if (threatening >= 0)
            while (tension(threatening) <= -8) {
                add_tension(threatening, 8);
                CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(threatening), 1, 5);
            }
    }
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        while (tension(nation) >= 8) {
            add_tension(nation, -8);
            CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(-1), 0);
        }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(village_process_turn, village_calm_towards_humans((int16_t)arg_far(0))) /* (int village) */
{
    frame_open(0x18, 1);
    village_process_turn_body();
    frame_close();
}

/* A tribe's turn: after independence, a tribe alarmed at the rebels (or set to) may side with
 * the King once (its alarm at the rebels full, at the tories none, the rebels' missions burnt, its
 * muskets and horses cut to its villages); its villages' turns; the goods it traded fade (by its level
 * + 1 each turn); its horses breed; then its braves move, one unit at a time until none can (20
 * tries each at most). Not checked: braves attack, with animations and messages. */
static void tribe_process_turn_body(void)
{
    int16_t tribe = (int16_t)frame_arg(0);
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    set_data_word(PLAYING_NATION, (uint16_t)(tribe + 4));
    CALLF(tribe_select, U16(tribe));
    CALLF(turn_indicator_fill, data_byte((uint16_t)(NATION_COLORS + 4 + tribe)));
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && !(selected_tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_SIDED_WITH_KING)) {
        int16_t alarm = (int16_t)CALLF(tribe_alarm, U16(tribe), data_word(PLAYER_NATION));
        int sides = 0;
        if (alarm >= 25 && alarm >= random_number(1, 400))
            sides = 1;
        if (selected_tribe_byte(TRIBE_FLAGS) & TRIBE_FLAGS_SIDES_WITH_KING)
            sides = 1;
        if (sides && random_number(0, (int16_t)((5 - data_byte(DIFFICULTY)) * 2)) == 0) {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, data_word(SELECTED_TRIBE_NATION)));
            CALLF(message_set_table_string, 1, CALLF(nation_people_name, data_word(SELECTED_TRIBE_NATION)));
            BX = TORY_TRIBE_SECTION;
            CALLF0(message_show_game_text);
            CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), data_word(PLAYER_NATION), 100, 0);
            CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), data_word(TORY_NATION), U16(-100), 0);
            CALLF(tribe_burn_missions, data_word(SELECTED_TRIBE), data_word(PLAYER_NATION));
            int8_t villages = (int8_t)data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + data_word(SELECTED_TRIBE)));
            int8_t muskets = (int8_t)selected_tribe_byte(TRIBE_MUSKETS);
            set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)((villages <= muskets ? villages : muskets) << 2));
            int8_t herds = (int8_t)selected_tribe_byte(TRIBE_HORSE_HERDS);
            herds = villages <= herds ? villages : herds;
            set_selected_tribe_byte(TRIBE_HORSE_HERDS, (uint8_t)herds);
            set_data_word((uint16_t)(selected_tribe() + TRIBE_HORSES), (uint16_t)(herds * 25));
            set_selected_tribe_byte(TRIBE_FLAGS, (uint8_t)(selected_tribe_byte(TRIBE_FLAGS) | TRIBE_FLAGS_SIDED_WITH_KING));
        }
    }
    if ((int8_t)selected_tribe_byte(TRIBE_MUSKETS) < 0)
        set_selected_tribe_byte(TRIBE_MUSKETS, 0);
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++)
        if (village_byte(village, VILLAGE_NATION) == data_byte(PLAYING_NATION)) {
            CALLF(village_process_turn, U16(village));
            CALLF0(music_update);
        }
    for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        uint16_t field = (uint16_t)(selected_tribe() + TRIBE_GOODS_TRADED + cargo * 2);
        int16_t claim = (int16_t)data_word(field);
        int16_t fade = (int16_t)(selected_tribe_byte(TRIBE_LEVEL) + 1);
        if (claim > 0) {
            claim = (int16_t)(claim - fade);
            set_data_word(field, (uint16_t)(claim < 0 ? 0 : claim));
        } else if (claim < 0) {
            claim = (int16_t)(claim + fade);
            set_data_word(field, (uint16_t)(claim > 0 ? 0 : claim));
        }
    }
    CALLF(tribe_gather_statistics, U16(tribe));
    CALLF0(music_update);
    if (selected_tribe_byte(TRIBE_HORSE_HERDS) != 0) {
        uint16_t field = (uint16_t)(selected_tribe() + TRIBE_HORSES);
        int16_t horses = (int16_t)(data_word(field) + (int8_t)selected_tribe_byte(TRIBE_HORSE_HERDS));
        int16_t most = (int16_t)((data_byte((uint16_t)(TRIBE_POPULATIONS + tribe)) + 25) * 2);
        set_data_word(field, (uint16_t)(horses > most ? most : horses));
    }
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
        if (unit_nation_of(unit) == data_byte(PLAYING_NATION))
            set_unit_byte(unit, UNIT_NATIVE_TRIES, 0);
    int moved;
    do {
        CALLF0(music_update);
        moved = 0;
        for (int16_t unit = 0; !moved && unit < (int16_t)data_word(UNIT_COUNT); unit++)
            for (;;) {
                AX = (uint16_t)unit;
                if (!CALLF0(unit_has_moves_left))
                    break;
                set_unit_byte(unit, UNIT_NATIVE_TRIES, (uint8_t)(unit_byte(unit, UNIT_NATIVE_TRIES) + 1));
                if (unit_byte(unit, UNIT_NATIVE_TRIES) > 20) {
                    CALLF(unit_use_up_moves, U16(unit));
                    set_unit_byte(unit, UNIT_NATIVE_TRIES, 0);
                } else {
                    CALLF(native_unit_move, U16(unit));
                    moved = 1;
                }
            }
    } while (moved);
    CALLF(tribe_select, U16(tribe));
    return_void();
}

LIFTED_FAR_UNCHECKED(tribe_process_turn) /* (int tribe) */
{
    frame_open(0xc, 1);
    tribe_process_turn_body();
    frame_close();
}

/* The natives' turn: the tribes' counters at 2e cleared, the turns of the tribes that live, then
 * the free land around the colonies that tribes claim passes to the colonies' nations. Not
 * checked (the tribes' turns). */
static void natives_process_turn_body(void)
{
    for (int16_t tribe = 0; tribe < 8; tribe++)
        for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
            set_data_word((uint16_t)(tribe_record(tribe) + TRIBE_MOOD + nation * 2), 0);
    for (int16_t tribe = 0; tribe < 8; tribe++)
        if (!(data_byte((uint16_t)(tribe_record(tribe) + TRIBE_FLAGS)) & TRIBE_FLAGS_EXTINCT))
            CALLF(tribe_process_turn, U16(tribe));
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        CALLF(colony_select, U16(colony));
        uint16_t record = data_word(SELECTED_COLONY_RECORD);
        int16_t nation = data_byte((uint16_t)(record + COLONY_NATION));
        int16_t cx = data_byte((uint16_t)(record + COLONY_X)), cy = data_byte((uint16_t)(record + COLONY_Y));
        uint16_t level = CALLF0(selected_colony_town_hall_level);
        int16_t tiles = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
        for (int16_t tile = 0; tile < tiles; tile++) {
            int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile)) + cx);
            int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile)) + cy);
            if ((int8_t)data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_TILE_WORKERS + tile)) < 0)
                continue;
            int16_t occupant = (int8_t)CALLF(map_occupant_nation, U16(x), U16(y));
            if (occupant < 4 || occupant == nation)
                continue;
            if ((int16_t)CALLF(map_owner_nation, U16(x), U16(y)) >= 0)
                continue;
            CALLF(map_set_occupant_nation, U16(x), U16(y), U16(nation));
        }
    }
    return_void();
}

LIFTED_FAR_UNCHECKED(natives_process_turn) /* (void) */
{
    frame_open(0x12, 1);
    natives_process_turn_body();
    frame_close();
}
