/* The statistics the computer players and the advisers use (overlay 08): a European nation's
 * units, ships, colonies and strength, per nation and per land region; a tribe's; the
 * specialties of a nation's colonists. */
#include "unit_actions.h"

/* Adds AX to the byte at BX, up to 255; the sum in AX (near, registers). */
static void byte_add_capped_body(void)
{
    uint8_t old = data_byte(BX);
    CX = old;
    int16_t sum = (int16_t)(AX + old);
    if (sum > 0xff)
        sum = 0xff;
    set_data_byte(BX, (uint8_t)sum);
    AX = U16(sum);
}

LIFTED_NEAR(byte_add_capped) /* int (int amount in AX, char *byte in BX) */
{
    byte_add_capped_body();
}

/* (the same code reached through segment 0's copy of overlay 08) */
LIFTED_NEAR(byte_add_capped_alias) /* int (int amount in AX, char *byte in BX) */
{
    byte_add_capped_body();
}

static uint16_t region_field(uint16_t array, int16_t nation, int16_t region)
{
    return (uint16_t)(array + nation * 16 + region);
}

/* The nation's units: counted by type, at sea to and from Europe, on the docks, their holds and
 * warships, their strength (in the field: outside settlements, but a human player's or a
 * computer player's attacking or guarding units in its settlements count none), their people;
 * per land region too, with REGION_FLAGS (other Europeans' units, its armed units fortified
 * outside colonies). */
static void gather_units(int16_t nation)
{
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        int16_t owner = S16(unit_nation_of(unit));
        int16_t region = (int16_t)CALLF(unit_land_region, U16(unit));
        if (owner != nation) {
            if (region >= 0 && owner < 4)
                set_data_byte((uint16_t)(REGION_FLAGS + region), data_byte((uint16_t)(REGION_FLAGS + region)) | 2);
            continue;
        }
        uint8_t type = unit_type_of(unit);
        if (type < UNIT_TYPE_COUNT - 4)
            add_capped((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 19 + type), 1);
        int8_t place = (int8_t)(unit_byte(unit, UNIT_X) - (uint8_t)nation);
        if (is_ship(type)) {
            if (place == EUROPE_INBOUND_POSITION_2)
                increment_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + nation));
            if (place == EUROPE_INBOUND_POSITION)
                increment_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + nation));
            add_capped((uint16_t)(NATION_SHIP_HOLDS + nation), unit_type_byte(type, UNIT_TYPE_CARGO));
            add_capped((uint16_t)(NATION_SHIP_COUNT + nation), 1);
            if (unit_type_byte(type, UNIT_TYPE_ATTACK))
                increment_byte((uint16_t)(NATION_WARSHIPS + nation));
        } else {
            if (place == EUROPE_POSITION)
                increment_byte((uint16_t)(EUROPE_UNIT_COUNTS + nation));
            if (unit_type_byte(type, UNIT_TYPE_COMBAT) > 1 &&
                (unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFY || unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFIED) &&
                (int16_t)CALLF(map_colony_nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) < 0 && region >= 0)
                set_data_byte((uint16_t)(REGION_FLAGS + region), data_byte((uint16_t)(REGION_FLAGS + region)) | 8);
        }
        if ((int8_t)unit_byte(unit, UNIT_HOME_COLONY) < 0)
            set_unit_byte(unit, UNIT_HOME_COLONY, (uint8_t)CALLF(colony_at, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)));
        increment_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation));
        if (region >= 0)
            increment_byte(region_field(REGION_UNIT_COUNTS, nation, region));
        if (type == COLONIST)
            increment_byte((uint16_t)(NATION_COLONIST_UNITS + nation));
        if ((int16_t)CALLF(unit_job, U16(unit)) >= 0) {
            add_capped((uint16_t)(NATION_PEOPLE + nation), 1);
            if (region >= 0)
                add_capped(region_field(REGION_PEOPLE, nation, region), 1);
        }
        if (is_ship(type))
            continue;
        int16_t strength = (int16_t)CALLF(unit_combat_strength, U16(unit), 0);
        add_capped((uint16_t)(NATION_STRENGTH + nation), strength);
        if (region >= 0)
            add_capped(region_field(NATION_REGION_STRENGTH, nation, region), strength);
        strength = (int16_t)CALLF(unit_combat_strength, U16(unit), 1);
        uint16_t attack = (uint16_t)(NATION_ATTACK + 2 * nation);
        set_data_word(attack, (uint16_t)(data_word(attack) + strength));
        if (region >= 0)
            add_capped(region_field(REGION_ATTACK, nation, region), strength);
        if ((int16_t)CALLF(map_settlement_nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) >= 0 &&
            (actions_human(nation) || unit_byte(unit, UNIT_AI_PLAN) == 'A' || unit_byte(unit, UNIT_AI_PLAN) == 'G'))
            continue;
        add_capped((uint16_t)(NATION_FIELD_STRENGTH + nation), strength);
        if (region >= 0)
            add_capped(region_field(REGION_FIELD_STRENGTH, nation, region), strength);
    }
}

/* The selected colony's flags of foreign warships within 5 tiles' sailing (privateers 2, others
 * 1), looked for on the tiles of foreign stacks 5 tiles around. */
static void look_for_warships(int16_t nation)
{
    uint16_t colony = colony_record();
    for (int16_t dy = -5; dy <= 5; dy++)
        for (int16_t dx = -5; dx <= 5; dx++) {
            int16_t y = (int16_t)(data_byte((uint16_t)(colony_record() + COLONY_Y)) + dy);
            int16_t x = (int16_t)(data_byte(colony_record()) + dx);
            if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
                continue;
            int16_t unit = ai_stack_at(x, y);
            if (unit < 0 || (uint8_t)unit_nation_of(unit) == (uint8_t)nation)
                continue;
            for (; unit >= 0; unit = ai_next_on_tile(unit)) {
                uint8_t type = unit_type_of(unit);
                if (!is_ship(type) || !unit_type_byte(type, UNIT_TYPE_ATTACK))
                    continue;
                colony = colony_record();
                AX = U16(x);
                DX = U16(y);
                BX = data_byte(colony);
                int16_t distance = (int16_t)call_far_function_popping(path_local_distance, 3, 8, 1,
                                                                      data_byte((uint16_t)(colony + COLONY_Y)));
                if (distance < 0 || distance > 5)
                    continue;
                colony = colony_record();
                set_data_byte((uint16_t)(colony + COLONY_AI_FLAGS),
                              data_byte((uint16_t)(colony + COLONY_AI_FLAGS)) | (type == PRIVATEER ? 2 : 1));
            }
        }
}

/* The nation's colonies (their count, people and average size, per region; the foreign warships
 * near them), the other nations' colonies and the villages (REGION_FLAGS), and the regions with
 * farmland and none of its colonies. */
static void gather_colonies(int16_t nation)
{
    set_data_byte(AI_COLONIES_NEAR_SHIPS, 0);
    set_data_byte(AI_COLONIES_NEAR_PRIVATEERS, 0);
    set_data_word(AI_POPULATION_NEAR_PRIVATEERS, 0);
    set_data_word(AI_POPULATION_NEAR_SHIPS, 0);
    for (int16_t c = 0; c < (int16_t)data_word(COLONY_COUNT); c++) {
        CALLF(colony_select, U16(c));
        uint16_t colony = colony_record();
        int16_t owner = data_byte((uint16_t)(colony + COLONY_NATION));
        int16_t region = (int16_t)CALLF(map_land_region, data_byte(colony), data_byte((uint16_t)(colony + COLONY_Y)));
        if (owner != nation) {
            if (region >= 0)
                set_data_byte((uint16_t)(REGION_FLAGS + region), data_byte((uint16_t)(REGION_FLAGS + region)) | 4);
            continue;
        }
        increment_byte((uint16_t)(NATION_COLONY_COUNTS + nation));
        int16_t people = (int8_t)data_byte((uint16_t)(colony_record() + COLONY_POPULATION));
        uint16_t average = (uint16_t)(NATION_AVERAGE_COLONY_SIZE + 2 * nation);
        set_data_word(average, (uint16_t)(data_word(average) + people));
        add_capped((uint16_t)(NATION_PEOPLE + nation), people);
        add_capped((uint16_t)(NATION_POPULATION + nation), (int8_t)data_byte((uint16_t)(colony_record() + COLONY_POPULATION)));
        if (region >= 0) {
            increment_byte(region_field(REGION_COLONY_COUNTS, nation, region));
            add_capped(region_field(REGION_PEOPLE, nation, region), (int8_t)data_byte((uint16_t)(colony_record() + COLONY_POPULATION)));
        }
        colony = colony_record();
        set_data_byte((uint16_t)(colony + COLONY_AI_FLAGS), data_byte((uint16_t)(colony + COLONY_AI_FLAGS)) & 0xfc);
        look_for_warships(nation);
        colony = colony_record();
        people = (int8_t)data_byte((uint16_t)(colony + COLONY_POPULATION));
        if (data_byte((uint16_t)(colony + COLONY_AI_FLAGS)) & 2) {
            increment_byte(AI_COLONIES_NEAR_PRIVATEERS);
            set_data_word(AI_POPULATION_NEAR_PRIVATEERS, (uint16_t)(data_word(AI_POPULATION_NEAR_PRIVATEERS) + people));
        }
        if (data_byte((uint16_t)(colony + COLONY_AI_FLAGS)) & 1) {
            increment_byte(AI_COLONIES_NEAR_SHIPS);
            set_data_word(AI_POPULATION_NEAR_SHIPS, (uint16_t)(data_word(AI_POPULATION_NEAR_SHIPS) + people));
        }
    }
    for (int16_t v = 0; v < (int16_t)data_word(VILLAGE_COUNT); v++) {
        CALLF(village_select, U16(v));
        uint16_t village = data_word(SELECTED_VILLAGE_RECORD);
        int16_t region = (int16_t)CALLF(map_land_region, data_byte(village), data_byte((uint16_t)(village + VILLAGE_Y)));
        if (region >= 0)
            set_data_byte((uint16_t)(REGION_FLAGS + region), data_byte((uint16_t)(REGION_FLAGS + region)) | 1);
    }
    for (int16_t region = 0; region < 16; region++)
        if ((int16_t)data_word((uint16_t)(REGION_FARMLAND_COUNTS + 2 * region)) >= 8 &&
            !data_byte(region_field(REGION_COLONY_COUNTS, nation, region)))
            set_data_word(AI_FREE_REGION_COUNT, (uint16_t)(data_word(AI_FREE_REGION_COUNT) + 1));
    uint8_t colonies = data_byte((uint16_t)(NATION_COLONY_COUNTS + nation));
    if (colonies) {
        uint16_t average = (uint16_t)(NATION_AVERAGE_COLONY_SIZE + 2 * nation);
        set_data_word(average, (uint16_t)((int16_t)data_word(average) / (int16_t)colonies));
    }
}

static void gather_statistics_body(void)
{
    int16_t nation = (int16_t)actions_arg(0);
    set_data_word((uint16_t)(NATION_ATTACK + 2 * nation), 0);
    static const uint16_t counts[] = {EUROPEAN_UNIT_COUNTERS, NATION_COLONY_COUNTS, NATION_COLONIST_UNITS, NATION_POPULATION,
                                      NATION_PEOPLE, NATION_STRENGTH, NATION_SHIP_HOLDS, NATION_SHIP_COUNT, NATION_WARSHIPS,
                                      NATION_FIELD_STRENGTH};
    for (unsigned i = 0; i < sizeof counts / sizeof *counts; i++)
        set_data_byte((uint16_t)(counts[i] + nation), 0);
    for (int16_t type = 0; type < 19; type++)
        set_data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 19 + type), 0);
    set_data_byte((uint16_t)(NATION_SHIPS_TO_EUROPE + nation), 0);
    set_data_byte((uint16_t)(EUROPE_UNIT_COUNTS + nation), 0);
    set_data_word((uint16_t)(NATION_AVERAGE_COLONY_SIZE + 2 * nation), 0);
    for (int16_t region = 0; region < 16; region++) {
        set_data_byte((uint16_t)(REGION_FLAGS + region), 0);
        static const uint16_t arrays[] = {REGION_UNIT_COUNTS, REGION_COLONY_COUNTS, REGION_PEOPLE, NATION_REGION_STRENGTH,
                                          REGION_ATTACK, REGION_FIELD_STRENGTH};
        for (unsigned i = 0; i < sizeof arrays / sizeof *arrays; i++)
            set_data_byte(region_field(arrays[i], nation, region), 0);
    }
    gather_units(nation);
    gather_colonies(nation);
}

/* (gathered for a European nation at the start of its turn, and by the reports) */
LIFTED_FAR(nation_gather_statistics) /* void (int nation) */
{
    actions_frame_open(0x18, 1);
    gather_statistics_body();
    actions_frame_close();
    actions_return_void();
}

/* (the copy its callers reach, through segment 0) */
LIFTED_FAR(nation_gather_statistics_alias) /* void (int nation) */
{
    actions_frame_open(0x18, 1);
    gather_statistics_body();
    actions_frame_close();
    actions_return_void();
}

/* SPECIALTY_COUNTS: the nation's people by specialty, its units with a job and its colonies'
 * colonists. */
LIFTED_FAR(nation_count_specialties) /* void (int nation) */
{
    uint8_t nation = (uint8_t)arg_far(0);
    actions_frame_open(0xa, 0);
    for (int16_t i = 0; i < 0x1d; i++)
        set_data_byte((uint16_t)(SPECIALTY_COUNTS + i), 0);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
        if ((uint8_t)unit_nation_of(unit) == nation && (int16_t)CALLF(unit_job, U16(unit)) >= 0)
            increment_byte((uint16_t)(SPECIALTY_COUNTS + (int8_t)unit_byte(unit, UNIT_SPECIALTY)));
    for (int16_t c = 0; c < (int16_t)data_word(COLONY_COUNT); c++) {
        CALLF(colony_select, U16(c));
        if (data_byte((uint16_t)(colony_record() + COLONY_NATION)) != nation)
            continue;
        for (int16_t i = 0; i < (int8_t)data_byte((uint16_t)(colony_record() + COLONY_POPULATION)); i++)
            increment_byte((uint16_t)(SPECIALTY_COUNTS + (int16_t)CALLF(selected_colony_colonist_specialty, U16(i))));
    }
    actions_frame_close();
    actions_return_void();
}

/* The tribe's villages and people, its villages per land region (REGION_VILLAGE_COUNTS), its
 * strength (NATION_STRENGTH and NATION_REGION_STRENGTH, as its nation's). */
LIFTED_FAR(tribe_gather_statistics) /* void (int tribe) */
{
    int16_t tribe = (int16_t)arg_far(0);
    actions_frame_open(8, 1);
    int16_t nation = (int16_t)(tribe + 4);
    set_data_byte((uint16_t)(NATION_STRENGTH + nation), 0);
    set_data_byte((uint16_t)(TRIBE_POPULATIONS + tribe), 0);
    set_data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + tribe), 0);
    for (int16_t region = 0; region < 16; region++) {
        set_data_byte(region_field(NATION_REGION_STRENGTH, nation, region), 0);
        set_data_byte((uint16_t)(REGION_VILLAGE_COUNTS + region), 0);
    }
    for (int16_t v = 0; v < (int16_t)data_word(VILLAGE_COUNT); v++) {
        CALLF(village_select, U16(v));
        uint16_t village = data_word(SELECTED_VILLAGE_RECORD);
        if (data_byte((uint16_t)(village + VILLAGE_NATION)) != (uint8_t)nation)
            continue;
        increment_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + tribe));
        uint16_t people = (uint16_t)(TRIBE_POPULATIONS + tribe);
        set_data_byte(people, (uint8_t)(data_byte(people) + data_byte((uint16_t)(village + VILLAGE_POPULATION))));
        int16_t region = (int16_t)CALLF(map_land_region, data_byte(village), data_byte((uint16_t)(village + VILLAGE_Y)));
        increment_byte((uint16_t)(REGION_VILLAGE_COUNTS + region));
    }
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if ((uint8_t)unit_nation_of(unit) != (uint8_t)nation)
            continue;
        int16_t strength = (int16_t)CALLF(unit_combat_strength, U16(unit), 1);
        add_capped((uint16_t)(NATION_STRENGTH + nation), strength);
        int16_t region = (int16_t)CALLF(unit_land_region, U16(unit));
        if (region >= 0)
            add_capped(region_field(NATION_REGION_STRENGTH, nation, region), strength);
    }
    actions_frame_close();
    actions_return_void();
}
