/* The tribes and their villages (overlay 11): a tribe's alarm towards a European nation, war
 * declared on it, the missions burned, the village on a tile or nearest to one, the colony that
 * threatens a village most and the price of the village's land. */
#include "natives.h"

static inline int16_t village_alarm(int16_t village, int16_t nation)
{
    return (int16_t)data_word((uint16_t)(village_record(village) + VILLAGE_ALARM + 2 * nation));
}
static inline void set_village_alarm(int16_t village, int16_t nation, int16_t alarm)
{
    set_data_word((uint16_t)(village_record(village) + VILLAGE_ALARM + 2 * nation), (uint16_t)alarm);
}
/* The tribe's alarm towards the nation as stored (tribe_alarm gives it as the game sees it). */
static inline uint16_t tribe_alarm_word(int16_t tribe, int16_t nation)
{
    return (uint16_t)(tribe_record(tribe) + TRIBE_ALARM + 2 * nation);
}

/* Relation flags of a tribe towards a European nation (nations_remove_relation_flags; less
 * certain): */
enum {
    TRIBE_RELATION_FRIENDLY = 0x02,     /* kept while the alarm is below 75 */
    TRIBE_RELATION_PLEASED = 0x04,      /* lost on any rise of the alarm */
};

/* Whether a mission of the nation is in one of the tribe's villages. */
static int tribe_has_mission_of(int16_t tribe, int16_t nation)
{
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++)
        if ((uint8_t)(village_byte(village, VILLAGE_NATION) - (uint8_t)tribe) == 4 &&
            (village_byte(village, VILLAGE_MISSION) & 0x0f) == nation)
            return 1;
    return 0;
}

/* The tribe burns the nation's missions in its villages; a human player hears of it
 * (INDIANBURN). */
static void tribe_burn_missions_body(void)
{
    int16_t tribe = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1);
    int burned = 0;
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++)
        if ((uint8_t)(village_byte(village, VILLAGE_NATION) - (uint8_t)tribe) == 4 &&
            (village_byte(village, VILLAGE_MISSION) & 0x0f) == nation) {
            burned = 1;
            set_village_byte(village, VILLAGE_MISSION, 0xff);
        }
    if (burned) {
        set_message_string(0, CALLF(nation_people_name, U16(tribe + 4)));
        set_message_string(1, CALLF(nation_adjective, U16(nation)));
        if (human_nation(nation))
            show_with_advisor(INDIAN_BURN_SECTION, 1);
    }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(tribe_burn_missions, !human_nation((int16_t)arg_far(1)) ||
                                                 !tribe_has_mission_of((int16_t)arg_far(0), (int16_t)arg_far(1)))
/* (int tribe, int nation) */
{
    frame_open(4, 0);
    tribe_burn_missions_body();
    frame_close();
}

/* The tribe goes to war with the nation: a human player is told (the GAME.TXT section given, if
 * any), the peace is broken and the nation's missions burned. */
static void tribe_declare_war_body(void)
{
    uint16_t section = frame_arg(0);
    int16_t tribe = (int16_t)frame_arg(1), nation = (int16_t)frame_arg(2);
    if (human_nation(nation) && section) {
        set_message_string(0, CALLF(nation_people_name, U16(tribe + 4)));
        AX = section;
        BX = GAME_TEXT_FILE;
        DX = 0;
        CALLF0(message_show);
    }
    CALLF(nations_remove_relation_flags, U16(tribe + 4), U16(nation), RELATION_PEACE);
    CALLF(tribe_burn_missions, U16(tribe), U16(nation));
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(tribe_declare_war, !human_nation((int16_t)arg_far(2))) /* (section, int tribe, int nation) */
{
    frame_open(0, 0);
    tribe_declare_war_body();
    frame_close();
}

/* Raises (or lowers) the tribe's alarm towards the nation by delta: France's and Pocahontas'
 * rises are halved (the argument changed in place). A rise lets the tribe's goodwill fade; an
 * alarm at 100 with peace may end in the nation's missions burned (1 chance in 11, more for a
 * human player at the harder levels). A fall calms the tribe's villages too: all the way if the
 * alarm's quarter dropped by two halves, otherwise down to 32 (or 96). */
static void tribe_change_alarm_body(void)
{
    int16_t tribe = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1);
    int16_t old = (int16_t)CALLF(clamp, CALLF(tribe_alarm, U16(tribe), U16(nation)), 0, 100);
    int16_t old_quarter = (int16_t)CALLF(percent_quarter, U16(old));
    if (nation == 1 && (int16_t)frame_arg(2) > 0)
        WW(SS, (uint16_t)(BP + 0xa), (uint16_t)((int16_t)frame_arg(2) >> 1));
    if (CALLF(nation_has_founding_father, U16(nation), POCAHONTAS) && (int16_t)frame_arg(2) > 0)
        WW(SS, (uint16_t)(BP + 0xa), (uint16_t)((int16_t)frame_arg(2) >> 1));
    int16_t delta = (int16_t)frame_arg(2);
    uint16_t stored = tribe_alarm_word(tribe, nation);
    int16_t alarm = (int16_t)CALLF(clamp, U16(data_word(stored) + delta), 0, 100);
    set_data_word(stored, (uint16_t)alarm);
    int16_t quarter = (int16_t)CALLF(percent_quarter, U16(alarm));
    old_quarter >>= 1;
    quarter >>= 1;
    if (delta < 0) {
        CALLF(nations_remove_relation_flags, U16(tribe + 4), U16(nation), TRIBE_RELATION_PLEASED);
        if (alarm < 75)
            CALLF(nations_remove_relation_flags, U16(tribe + 4), U16(nation), TRIBE_RELATION_FRIENDLY);
    }
    if (alarm >= 100 && (CALLF(nation_relation, U16(tribe + 4), U16(nation)) & RELATION_PEACE)) {
        int16_t odds = human_nation(nation) ? data_byte(DIFFICULTY) : 1;
        if ((int16_t)random_number(0, 10) <= odds + 1)
            CALLF(tribe_burn_missions, U16(tribe), U16(nation));
        return_void();
        return;
    }
    if (old / -5 == (alarm > 99 ? 99 : alarm) / -5) {
        return_void();
        return;
    }
    set_message_string(0, CALLF(nation_adjective, U16(nation)));
    set_message_string(1, CALLF(nation_adjective, U16(tribe + 4)));
    if (delta < 0) {
        for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
            if (village_byte(village, VILLAGE_NATION) != (uint8_t)(tribe + 4))
                continue;
            if (old_quarter - quarter > 1)
                set_village_alarm(village, nation, 0);
            else {
                int16_t most = quarter == 0 ? 0x20 : 0x60;
                int16_t village_value = village_alarm(village, nation);
                set_village_alarm(village, nation, village_value > most ? most : village_value);
            }
        }
    }
    return_void();
}

/* (checked unless the alarm may reach 100 for a human player whose missions could burn) */
static int alarm_change_quiet(int16_t tribe, int16_t nation, int16_t delta)
{
    return !human_nation(nation) || (int16_t)(data_word(tribe_alarm_word(tribe, nation)) + delta) < 100 ||
           !tribe_has_mission_of(tribe, nation);
}

LIFTED_FAR_CHECKED_WHEN(tribe_change_alarm, alarm_change_quiet((int16_t)arg_far(0), (int16_t)arg_far(1),
                                                               (int16_t)arg_far(2)))
/* (int tribe, int nation, int delta) */
{
    frame_open(0x64, 1);
    tribe_change_alarm_body();
    frame_close();
}

/* The village at x, y, or -1. */
static void village_at_body(void)
{
    int16_t x = (int16_t)frame_arg(0), y = (int16_t)frame_arg(1);
    int16_t found = -1;
    if ((int16_t)CALLF(map_village_nation, U16(x), U16(y)) >= 0)
        for (int16_t village = 0; found < 0 && village < (int16_t)data_word(VILLAGE_COUNT); village++)
            if (village_byte(village, VILLAGE_X) == (uint8_t)x && village_byte(village, VILLAGE_Y) == (uint8_t)y)
                found = village;
    return_word((uint16_t)found);
}

LIFTED_FAR(village_at) /* int (int x, int y) */
{
    frame_open(4, 0);
    village_at_body();
    frame_close();
}

/* The village nearest to x, y (the last of those as near), of the nation and in the land region
 * if they are not -1: it is selected (village_select), its distance kept in NEAREST_DISTANCE;
 * -1 if none. */
static void village_find_nearest_body(void)
{
    int16_t x = (int16_t)frame_arg(0), y = (int16_t)frame_arg(1);
    int16_t nation = (int16_t)frame_arg(2), region = (int16_t)frame_arg(3);
    int16_t nearest = -1, best = 9999;
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        if (nation >= 0 && village_byte(village, VILLAGE_NATION) != (uint8_t)nation)
            continue;
        uint8_t vx = village_byte(village, VILLAGE_X), vy = village_byte(village, VILLAGE_Y);
        if (region >= 0 && (int16_t)CALLF(map_land_region, vx, vy) != region)
            continue;
        int16_t distance = (int16_t)CALLF(map_distance, U16(x - vx), U16(y - vy));
        if (distance <= best) {
            nearest = village;
            best = distance;
        }
    }
    set_data_word(NEAREST_DISTANCE, (uint16_t)best);
    if (nearest >= 0)
        CALLF(village_select, U16(nearest));
    return_word((uint16_t)nearest);
}

LIFTED_FAR(village_find_nearest) /* int (int x, int y, int nation, int region) */
{
    frame_open(0xa, 0);
    village_find_nearest_body();
    frame_close();
}

/* The European nation whose colony (within 6 tiles) threatens the village most, or -1; the
 * threat is written to *threat (a near pointer, if not 0). A colony's threat grows with its
 * colonists, its buildings (counted more at the harder levels for a human player) and the
 * tribe's level, falls with the distance and is halved across water; the nation's armed units
 * around the village (20 tiles: halved in a settlement and on the outer ring) add to it, France
 * and Pocahontas halve it. A mission of another nation makes the threat bigger (a Jesuit one
 * doubles it), one of the nation itself smaller. */
static void village_most_threatening_nation_body(void)
{
    int16_t village = (int16_t)frame_arg(0);
    uint16_t threat_pointer = frame_arg(1);
    int16_t result = -1, best_colony = -1;
    int16_t vx = village_byte(village, VILLAGE_X), vy = village_byte(village, VILLAGE_Y);
    int16_t region = (int16_t)CALLF(map_land_region, U16(vx), U16(vy));
    int16_t best = 0;
    int16_t nation_threat[EUROPEAN_NATION_COUNT] = {0};
    int16_t level = data_byte((uint16_t)(tribe_record((int16_t)(village_byte(village, VILLAGE_NATION) - 4)) + TRIBE_LEVEL));
    int16_t mission = (int8_t)village_byte(village, VILLAGE_MISSION);

    /* the armed units around the village */
    for (int d = 0; d < 20; d++) {
        int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + d)) + vx);
        int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + d)) + vy);
        if (!CALLF(map_is_inner_tile, U16(x), U16(y)) || CALLF(map_is_water, U16(x), U16(y)))
            continue;
        AX = U16(x);
        DX = U16(y);
        int16_t unit = (int16_t)CALLF0(unit_stack_at);
        if (unit < 0)
            continue;
        int16_t nation = unit_nation_of(unit);
        if (nation >= EUROPEAN_NATION_COUNT)
            continue;
        int16_t sum = 0;
        for (; unit >= 0; unit = ai_next_on_tile(unit)) {
            uint8_t type = unit_type_of(unit);
            if (!is_ship_type(type) && unit_type_byte(type, UNIT_TYPE_ATTACK) > 1)
                sum = (int16_t)(sum + unit_type_byte(type, UNIT_TYPE_ATTACK));
        }
        if ((int16_t)CALLF(map_settlement_nation, U16(x), U16(y)) >= 0)
            sum >>= 1;
        int8_t dx = (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + d)), dy = (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + d));
        if ((dx < 0 ? -dx : dx) > 1 || (dy < 0 ? -dy : dy) > 1)
            sum >>= 1;
        nation_threat[nation] = (int16_t)(nation_threat[nation] + sum);
    }

    /* the colonies within 6 tiles */
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        int16_t distance = (int16_t)CALLF(map_distance_between, U16(vx), U16(vy), data_byte((uint16_t)(record + COLONY_X)),
                                          data_byte((uint16_t)(record + COLONY_Y)));
        if (distance > 6)
            continue;
        int16_t nation = data_byte((uint16_t)(record + COLONY_NATION));
        int16_t colony_region = (int16_t)CALLF(map_land_region, data_byte((uint16_t)(record + COLONY_X)),
                                               data_byte((uint16_t)(record + COLONY_Y)));
        int16_t bonus = 0, weight = 1, divisor = 1;
        if (human_nation(nation)) {
            bonus = data_byte(DIFFICULTY);
            switch (bonus) {
            case 0: weight = 1; divisor = 2; break;
            case 1: weight = 3; divisor = 4; break;
            case 2: weight = 1; divisor = 1; break;
            case 3: weight = 3; divisor = 2; break;
            case 4: weight = 2; divisor = 1; break;
            }
        }
        int16_t buildings = 0;
        for (int i = 0; i < 6; i++) {
            int16_t bits = (int8_t)data_byte((uint16_t)(record + COLONY_BUILDINGS + i));
            for (int b = 0; b < 8; b++)
                if (bits & (1 << b))
                    buildings = (int16_t)(buildings + weight);
        }
        int16_t population = (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION));
        int16_t first = population > 6 ? 6 : population;
        int16_t more = (int16_t)(population - first);
        buildings = (int16_t)(buildings / divisor);
        bonus = (int16_t)(bonus + ((int16_t)(buildings - 8) >> 2));
        int16_t half = (int16_t)(population >> 1);
        int16_t value = (int16_t)(more * 2 + (half > level ? level : half) + first + bonus);
        value = (int16_t)(value * 2 - distance - 1);
        int16_t threat = (int16_t)(value / (int16_t)(distance + 4));
        if (colony_region != region)
            threat >>= 1;
        threat = (int16_t)(threat + nation_threat[nation]);
        if (nation == 1)
            threat >>= 1;
        if (CALLF(nation_has_founding_father, U16(nation), POCAHONTAS))
            threat >>= 1;
        if (best < threat) {
            best = threat;
            best_colony = colony;
        }
    }

    if (best > 0) {
        result = data_byte((uint16_t)(COLONIES + best_colony * COLONY_SIZE + COLONY_NATION));
        if (mission >= 0) {
            int jesuit = (mission & VILLAGE_MISSION_JESUIT) != 0;
            if (result != (mission & 0x0f))
                best = jesuit ? (int16_t)(best * 2) : (int16_t)(best + (best >> 1));
            else
                best = jesuit ? (int16_t)(best >> 1) : (int16_t)(best - (best >> 2));
        }
    }
    if (threat_pointer)
        set_data_word(threat_pointer, (uint16_t)best);
    return_word((uint16_t)result);
}

LIFTED_FAR(village_most_threatening_nation) /* int (int village, int *threat) */
{
    frame_open(0x48, 1);
    village_most_threatening_nation_body();
    frame_close();
}

/* What the village's tribe asks for the land at x, y from the nation: more near the village and
 * from a human player (more at the harder levels), for a tribe of a higher level and the land
 * already sold; less for a nation of few people; twice for a special resource; then times 65
 * (50 for a computer player), times the alarm's quarter + 1 for a human player, half more near a
 * capital, all halved. Nothing with Peter Minuit. */
static void village_land_price_body(void)
{
    int16_t village = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1);
    int16_t x = (int16_t)frame_arg(2), y = (int16_t)frame_arg(3);
    CALLF(village_select, U16(village));
    int16_t distance = (int16_t)CALLF(map_distance_between, U16(x), U16(y), selected_village_byte(VILLAGE_X),
                                      selected_village_byte(VILLAGE_Y));
    int16_t price, factor;
    int16_t level = selected_tribe_byte(TRIBE_LEVEL), sales = selected_tribe_byte(TRIBE_LAND_SALES);
    if (human_nation(nation)) {
        price = (int16_t)((data_byte(DIFFICULTY) + 3) * 2 + level + sales - distance);
        factor = 65;
    } else {
        price = (int16_t)(level + sales - data_byte(DIFFICULTY) - distance + 12);
        factor = 50;
    }
    int16_t few = (int16_t)((10 - data_byte((uint16_t)(NATION_PEOPLE + nation))) >> 1);
    price = (int16_t)(price - (few < 0 ? 0 : few));
    if ((int16_t)CALLF(map_special_resource, U16(x), U16(y)) != -1)
        price = (int16_t)(price << 1);
    if (price < 1)
        price = 1;
    price = (int16_t)(factor * price);
    if (human_nation(nation)) {
        int16_t alarm = (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), data_word(PLAYING_NATION));
        price = (int16_t)(((int16_t)CALLF(percent_quarter, U16(alarm)) + 1) * price);
    }
    if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
        price = (int16_t)(price + (price >> 1));
    if (CALLF(nation_has_founding_father, U16(nation), PETER_MINUIT))
        price = 0;
    return_word((uint16_t)(price >> 1));
}

LIFTED_FAR(village_land_price) /* int (int village, int nation, int x, int y) */
{
    frame_open(6, 0);
    village_land_price_body();
    frame_close();
}
