/* Colonies (segment 05eb): records of COLONY_SIZE bytes at COLONIES. Much of the game works on
 * the selected colony (colony_select). */
#include "game.h"
#include "lift.h"
#include "helpers.h"

/* (An invalid colony argument is set to 0 in the call's frame, as the original does.) */
NATIVE_FAR void colony_select_native(int16_t colony)
{
    int invalid = 0;
    set_data_word(SELECTED_COLONY, (uint16_t)colony);
    if (colony < 0 || colony >= (int16_t)data_word(COLONY_COUNT)) {
        colony = 0;
        set_arg_far(0, 0);      /* the original changes its argument */
        invalid = 1;
    }
    uint16_t record = colony_record(colony);
    set_data_word(SELECTED_COLONY_RECORD, record);
    uint8_t nation = data_byte((uint16_t)(record + COLONY_NATION));
    int players = nation == data_byte(VIEWING_NATION) && nation < EUROPEAN_NATION_COUNT &&
                  data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0 && !invalid;
    set_data_byte(SELECTED_COLONY_IS_PLAYERS, (uint8_t)players);
    set_data_word(0x348, 0);
    set_data_byte(0x34c, 0);
}

NATIVE_FAR uint16_t colony_land_region_native(int16_t colony)
{
    uint16_t record = colony_record(colony);
    return (uint16_t)land_region(data_byte((uint16_t)(record + COLONY_X)), data_byte((uint16_t)(record + COLONY_Y)));
}

/* The building's bit (not 0 or 1), 0 for "no building" (< 0). */
static uint16_t has_building(int16_t colony, int16_t building)
{
    if (building < 0)
        return 0;
    return data_byte((uint16_t)(colony_record(colony) + COLONY_BUILDINGS + (building >> 3))) & (1 << (building & 7));
}

NATIVE_FAR uint16_t colony_has_building_native(int16_t colony, int16_t building)
{
    return has_building(colony, building);
}

NATIVE_FAR uint16_t current_colony_has_building_native(int16_t building)
{
    return has_building((int16_t)data_word(SELECTED_COLONY), building);
}

/* The colony on the tile, or -1 (with a message if the map says there is one). */
NATIVE_FAR int16_t colony_at_native(int16_t x, int16_t y)
{
    int16_t found = -1;
    if (is_inner_tile(x, y) && (int16_t)c_map_colony_nation(x, y) >= 0) {
        for (int16_t colony = 0; found < 0 && colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            uint16_t record = colony_record(colony);
            if (data_byte((uint16_t)(record + COLONY_X)) == (uint8_t)x &&
                data_byte((uint16_t)(record + COLONY_Y)) == (uint8_t)y)
                found = colony;
        }
        if (found < 0) {
            c_message_show_game_text(0x350);     /* "COLONYFLAG" in GAME.TXT */
        }
    }
    return found;
}

/* The specialty, with "none" counted as a free colonist (the argument is changed in place, in the
 * call's frame, as the original does). */
NATIVE_FAR int16_t specialty_or_free_colonist_native(int16_t specialty)
{
    if (specialty == NO_SPECIALTY) {
        specialty = FREE_COLONIST;
        set_arg_far(0, FREE_COLONIST);
    }
    return specialty;
}

static uint16_t job_field(int16_t specialty, uint16_t field)
{
    /* the original calls specialty_or_free_colonist, which changes its own copy of the argument */
    if (specialty == NO_SPECIALTY)
        specialty = FREE_COLONIST;
    return data_word((uint16_t)(JOBS + specialty * JOB_SIZE + field));
}

/* A string table index. */
NATIVE_FAR uint16_t job_name_native(int16_t specialty)
{
    return job_field(specialty, JOB_NAME);
}

/* A string table index. */
NATIVE_FAR uint16_t expert_name_native(int16_t specialty)
{
    return job_field(specialty, JOB_EXPERT_NAME);
}

/* The selected colony's sons of liberty, in percent: 20 more with Simon Bolivar (for a human
 * player), at most 100. */
NATIVE_FAR int16_t selected_colony_liberty_percent_native(void)
{
    uint16_t record = selected_colony();
    int32_t numerator = data_long((uint16_t)(record + COLONY_LIBERTY_NUMERATOR));
    int32_t denominator = data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR));
    int16_t percent = denominator > 0 ? (int16_t)((int32_t)((uint32_t)numerator * 100u) / denominator) : 0;
    int nation = data_byte((uint16_t)(record + COLONY_NATION));
    if (c_nation_has_founding_father(nation, SIMON_BOLIVAR) && nation < EUROPEAN_NATION_COUNT &&
        data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
        percent = (int16_t)(percent + 20);
    return percent > 100 ? 100 : percent;
}

/* Whether the selected colony's custom house sells the cargo: its bit, not 0 or 1. */
NATIVE_FAR uint16_t selected_colony_exports_native(int16_t cargo)
{
    return data_byte((uint16_t)(selected_colony() + COLONY_CUSTOM_HOUSE_EXPORTS + (cargo >> 3))) & (1 << (cargo & 7));
}

NATIVE_FAR void selected_colony_set_export_native(int16_t cargo, uint16_t export)
{
    uint16_t flags = (uint16_t)(selected_colony() + COLONY_CUSTOM_HOUSE_EXPORTS + (cargo >> 3));
    uint8_t bit = (uint8_t)(1 << (cargo & 7));
    set_data_byte(flags, export ? data_byte(flags) | bit : data_byte(flags) & (uint8_t)~bit);
}

static int16_t next_level(int16_t building)
{
    return (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NEXT_LEVEL));
}

/* How many of the building's levels from this one up the colony has. The originals walk the
 * levels in their argument, which they leave at -1. */
static int16_t building_level(int16_t colony, int16_t building)
{
    int16_t count = 0;
    for (; building >= 0; building = next_level(building))
        if (has_building(colony, building))
            count++;
    return count;
}

/* (The building argument left at -1 in the call's frame, as the original does.) */
NATIVE_FAR int16_t selected_colony_building_level_native(int16_t building)
{
    int16_t level = building_level((int16_t)data_word(SELECTED_COLONY), building);
    set_arg_far(0, 0xffff);
    return level;
}

/* (The building argument left at -1 in the call's frame, as the original does.) */
NATIVE_FAR int16_t colony_building_level_native(int16_t colony, int16_t building)
{
    int16_t level = building_level(colony, building);
    set_arg_far(1, 0xffff);
    return level;
}

/* The building's highest level (left in the argument too, in the call's frame). */
NATIVE_FAR int16_t building_top_level_native(int16_t building)
{
    while (next_level(building) >= 0)
        building = next_level(building);
    set_arg_far(0, (uint16_t)building);
    return building;
}

/* The highest level the selected colony has, going up from the building without a gap; -1 if it
 * does not have this one. */
/* (The levels walked in the argument, in the call's frame, as the original does.) */
NATIVE_FAR int16_t selected_colony_highest_level_native(int16_t first)
{
    int16_t highest = -1, colony = (int16_t)data_word(SELECTED_COLONY);
    for (int16_t building = first; building >= 0; building = next_level(building)) {
        if (!has_building(colony, building))
            break;
        highest = building;
        set_arg_far(0, (uint16_t)next_level(building));
    }
    return highest;
}

/* 2, plus the selected colony's upper town hall levels: 2 to 4. */
NATIVE_FAR uint16_t selected_colony_town_hall_level_native(void)
{
    int16_t level = building_level((int16_t)data_word(SELECTED_COLONY), TOWN_HALL_2);
    return (uint16_t)((level > 2 ? 2 : level) + 2);
}

static int8_t unit_job_of(int16_t unit)
{
    int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
    return (int8_t)data_byte((uint16_t)(UNIT_TYPE_JOBS + type));
}

NATIVE_FAR uint16_t unit_can_join_colony_native(int16_t unit)
{
    return unit_job_of(unit) >= 0;
}

/* The job of a unit standing in a colony, or -1. */
NATIVE_FAR int16_t unit_job_native(int16_t unit)
{
    return unit_job_of(unit);
}

NATIVE_FAR int16_t job_unit_type_native(int16_t job)
{
    return (int8_t)data_byte((uint16_t)(JOB_UNIT_TYPES + job));
}

/* The n-th unit (from 0) standing on the selected colony's tile that could join it, or -1. */
static int16_t tile_colonist(int16_t n)
{
    int16_t count = -1;
    for (int16_t unit = (int16_t)data_word(SELECTED_COLONY_TILE_UNITS); unit >= 0; unit = next_unit_on_tile(unit))
        if (unit_job_of(unit) >= 0 && ++count == n)
            return unit;
    return -1;
}

NATIVE_FAR int16_t selected_colony_tile_colonist_native(int16_t n)
{
    return tile_colonist(n);
}

/* The colonist number of a unit standing on the selected colony's tile: they come after the
 * colonists working in it. -1 if it is not there. */
NATIVE_FAR int16_t selected_colony_tile_colonist_number_native(int16_t wanted)
{
    int16_t count = -1, number = -1;
    for (int16_t unit = (int16_t)data_word(SELECTED_COLONY_TILE_UNITS); unit >= 0 && number < 0;
         unit = next_unit_on_tile(unit))
        if (unit_job_of(unit) >= 0) {
            count++;
            if (unit == wanted)
                number = (int16_t)((int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)) + count);
        }
    return number;
}

/* The job of the selected colony's colonist: those working in it, then those on its tile. (Those
 * working in it: 0 to 255.) */
NATIVE_FAR int16_t selected_colony_colonist_job_native(int16_t colonist)
{
    int16_t population = (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION));
    if (colonist < population)
        return data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist));
    return unit_job_of(tile_colonist((int16_t)(colonist - population)));
}

NATIVE_FAR int16_t selected_colony_colonist_specialty_native(int16_t colonist)
{
    int16_t population = (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION));
    if (colonist < population)
        return data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist));
    return (int8_t)data_byte(
        (uint16_t)(UNITS + tile_colonist((int16_t)(colonist - population)) * UNIT_SIZE + UNIT_SPECIALTY));
}

/* What a production number means: a building, a unit type, or nothing (*index, when not NULL,
 * gets the building or unit type). */
static int production_kind(int16_t item, int16_t *index)
{
    if (item < 0) {
        *index = 0;
        return PRODUCING_NOTHING;
    }
    if (item < PRODUCTION_FIRST_UNIT) {
        *index = item;
        return PRODUCING_BUILDING;
    }
    *index = (int16_t)(item - PRODUCTION_FIRST_UNIT);
    if (*index >= PRODUCTION_UNIT_COUNT)
        return PRODUCING_NOTHING;
    *index = (int16_t)(*index + ARTILLERY);
    return PRODUCING_UNIT;
}

/* enum ProductionKind. */
NATIVE_FAR uint16_t production_decode_native(int16_t item, uint16_t index_pointer)
{
    int16_t index;
    uint16_t kind = (uint16_t)production_kind(item, &index);
    if (index_pointer)
        set_data_word(index_pointer, (uint16_t)index);
    return kind;
}

NATIVE_FAR FarPointer production_name_native(int16_t item)
{
    int16_t index;
    uint16_t name;
    switch (production_kind(item, &index)) {
    case PRODUCING_BUILDING:
        name = data_word((uint16_t)(BUILDINGS + index * BUILDING_SIZE + BUILDING_NAME));
        break;
    case PRODUCING_UNIT:
        name = data_word((uint16_t)(UNIT_TYPES + index * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
        break;
    default:
        name = data_word(LABEL_NOTHING);
        break;
    }
    return c_string_table_entry_far(name);
}

/* The hammers a production number costs (*tools, when not NULL, gets the tools): a building's
 * from its record; a unit's from its type (32 hammers per point, at least 40, never 40 to 51). */
NATIVE_FAR int16_t production_cost_native(int16_t item, uint16_t tools_pointer)
{
    int16_t index, hammers = 0, tools = 0;
    switch (production_kind(item, &index)) {
    case PRODUCING_BUILDING:
        hammers = (int16_t)data_word((uint16_t)(BUILDINGS + index * BUILDING_SIZE + BUILDING_COST));
        tools = (int16_t)((int8_t)data_byte((uint16_t)(BUILDINGS + index * BUILDING_SIZE + BUILDING_TOOLS)) * 10);
        break;
    case PRODUCING_UNIT:
        hammers = (int16_t)(data_byte((uint16_t)(UNIT_TYPES + index * UNIT_TYPE_SIZE + UNIT_TYPE_COST)) * 32);
        if (hammers < 40)
            hammers = 40;
        else if (hammers < 52)
            hammers = 52;
        tools = (int16_t)((int8_t)data_byte((uint16_t)(UNIT_TYPES + index * UNIT_TYPE_SIZE + UNIT_TYPE_TOOLS)) * 10);
        break;
    }
    if (tools_pointer)
        set_data_word(tools_pointer, (uint16_t)tools);
    return hammers;
}

/* The number of the tile around a colony at an offset given plus 2 (0 to 4), or -1. */
static int16_t tile_number(int16_t dx_plus_2, int16_t dy_plus_2)
{
    int8_t dx = (int8_t)(dx_plus_2 - 2), dy = (int8_t)(dy_plus_2 - 2);
    for (int16_t tile = 0; tile < COLONY_TILES; tile++)
        if ((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile)) == dx &&
            (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile)) == dy)
            return tile;
    return -1;
}

NATIVE_FAR int16_t colony_tile_number_native(int16_t dx, int16_t dy)
{
    set_arg_far(0, (uint16_t)(dx - 2));         /* (the original changes its arguments, in the call's frame) */
    set_arg_far(1, (uint16_t)(dy - 2));
    return tile_number(dx, dy);
}

/* The colonist working the tile around the selected colony, or -1 (0xff). */
NATIVE_FAR uint8_t selected_colony_tile_worker_native(int16_t dx_plus_2, int16_t dy_plus_2)
{
    int16_t tile = tile_number(dx_plus_2, dy_plus_2);
    return tile < 0 ? 0xff : data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile));
}

static int16_t population(void) { return (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)); }
static uint8_t colonist_job(int16_t colonist) { return data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist)); }
static uint8_t colonist_specialty(int16_t colonist)
{
    return data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist));
}

NATIVE_FAR int16_t selected_colony_count_job_native(uint16_t job)
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_job(colonist) == job));
    return count;
}

NATIVE_FAR int16_t selected_colony_count_specialty_native(uint16_t specialty)
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_specialty(colonist) == specialty));
    return count;
}

/* The experts working at their own job (a specialty below 19 that is the colonist's job). */
NATIVE_FAR int16_t selected_colony_count_experts_at_their_job_native(void)
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_specialty(colonist) < FREE_COLONIST &&
                                   colonist_specialty(colonist) == colonist_job(colonist)));
    return count;
}

/* The n-th colonist (from 0) doing the job, or -1. */
NATIVE_FAR int16_t selected_colony_nth_colonist_with_job_native(uint16_t job, int16_t n)
{
    int16_t found = -1, count = -1;
    for (int16_t colonist = 0; found < 0 && colonist < population(); colonist++)
        if (colonist_job(colonist) == (uint8_t)job && ++count == n)
            found = colonist;
    return found;
}

/* The job done in the building, or -1. */
NATIVE_FAR int16_t building_job_native(int16_t building)
{
    return (int8_t)data_byte((uint16_t)(BUILDING_JOBS + building));
}

/* The building's first level (left in the argument too, in the call's frame); -1 stays -1. */
NATIVE_FAR int16_t building_base_level_native(int16_t building)
{
    if (building >= 0)
        for (int8_t previous; (previous = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE +
                                                                       BUILDING_PREVIOUS_LEVEL))) >= 0;)
            building = previous;
    set_arg_far(0, (uint16_t)building);
    return building;
}

/* The building the job is done in, or -1. */
NATIVE_FAR int16_t job_building_native(int16_t job)
{
    return job < FREE_COLONIST ? (int8_t)data_byte((uint16_t)(JOB_BUILDINGS + job)) : -1;
}

/* The goods the selected colony can keep: 100, and 100 more per storage level. */
NATIVE_FAR uint16_t selected_colony_storage_capacity_native(void)
{
    uint8_t level = data_byte((uint16_t)(selected_colony() + COLONY_STORAGE_LEVEL));
    return level ? (uint16_t)((level + 1) * 100) : 100;
}

/* Whether the selected colony's stock and production of the goods exceed their demand. */
NATIVE_FAR uint16_t selected_colony_meets_demand_native(int16_t cargo)
{
    int16_t stock = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2));
    return (int16_t)(stock + (int16_t)data_word((uint16_t)(PRODUCTION + cargo * 2))) >
           (int16_t)data_word((uint16_t)(DEMAND + cargo * 2));
}

/* 0 to 15. */
NATIVE_FAR uint16_t selected_colony_colonist_experience_native(int16_t colonist)
{
    if (colonist >= population())
        return 0;
    uint8_t pair = data_byte((uint16_t)(selected_colony() + COLONY_EXPERIENCE + (colonist >> 1)));
    return (colonist & 1 ? pair >> 4 : pair) & 0x0f;
}

/* (The value is kept at most 15, in the argument, in the call's frame, as the original does.) */
NATIVE_FAR void selected_colony_set_colonist_experience_native(int16_t colonist, int16_t value)
{
    if (colonist >= population())
        return;
    if (value > 15)
        value = 15;
    uint8_t kept = 0xf0;
    if (colonist & 1) {
        kept = 0x0f;
        value = (int16_t)(value << 4);
    }
    set_arg_far(1, (uint16_t)value);
    uint16_t pair = (uint16_t)(selected_colony() + COLONY_EXPERIENCE + (colonist >> 1));
    set_data_byte(pair, (uint8_t)((data_byte(pair) & kept) | (uint8_t)value));
}

/* 0 below 4, 1 from 4, 2 from 8, 3 at 15. */
NATIVE_FAR uint16_t selected_colony_colonist_experience_level_native(int16_t colonist)
{
    int16_t experience = 0;
    if (colonist < population()) {
        uint8_t pair = data_byte((uint16_t)(selected_colony() + COLONY_EXPERIENCE + (colonist >> 1)));
        experience = (colonist & 1 ? pair >> 4 : pair) & 0x0f;
    }
    return experience >= 15 ? 3 : experience >= 8 ? 2 : experience >= 4 ? 1 : 0;
}

static int8_t tile_worker(int16_t dx_plus_2, int16_t dy_plus_2)
{
    int16_t tile = tile_number(dx_plus_2, dy_plus_2);
    return tile < 0 ? -1 : (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile));
}

/* The tile (offset plus 2) the colonist works: the last one found, in *dx_plus_2 and *dy_plus_2.
 * Returns whether there is one. */
NATIVE_FAR uint16_t selected_colony_colonist_tile_native(uint16_t colonist, uint16_t dx_pointer, uint16_t dy_pointer)
{
    int found = 0;
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++)
            if ((uint8_t)tile_worker(dx, dy) == (uint8_t)colonist) {
                set_data_word(dx_pointer, (uint16_t)dx);
                set_data_word(dy_pointer, (uint16_t)dy);
                found = 1;
            }
    return (uint16_t)found;
}

/* Takes the colonist off the tile it works. */
NATIVE_FAR void selected_colony_free_colonist_tile_native(uint16_t colonist)
{
    SP = (uint16_t)(SP - 4);        /* the tile's offset, on the stack as in the original */
    uint16_t dx = SP, dy = (uint16_t)(SP + 2);
    if (c_selected_colony_colonist_tile(colonist, dx, dy))
        c_selected_colony_set_tile_worker(data_word(dx), data_word(dy), 0xffff);
    SP = (uint16_t)(SP + 4);
}

/* The job of the colonist working the tile (its specialty in *specialty), or -1. */
NATIVE_FAR int16_t selected_colony_tile_worker_job_native(int16_t dx_plus_2, int16_t dy_plus_2, uint16_t specialty_pointer)
{
    int8_t worker = tile_worker(dx_plus_2, dy_plus_2);
    if (worker < 0)
        return -1;
    int16_t job = c_selected_colony_colonist_job(worker);
    set_data_word(specialty_pointer, (uint16_t)c_selected_colony_colonist_specialty(worker));
    return job;
}

/* The map position of a tile around the selected colony; the original adds it to its arguments
 * (in the call's frame: the entry's SP). */
static void tile_position(int16_t dx_plus_2, int16_t dy_plus_2, int16_t *x, int16_t *y)
{
    uint16_t record = selected_colony();
    *x = (int16_t)(dx_plus_2 + data_byte((uint16_t)(record + COLONY_X)) - 2);
    *y = (int16_t)(dy_plus_2 + data_byte((uint16_t)(record + COLONY_Y)) - 2);
    set_arg_far(0, (uint16_t)*x);
    set_arg_far(1, (uint16_t)*y);
}

NATIVE_FAR uint16_t selected_colony_tile_worked_native(int16_t dx_plus_2, int16_t dy_plus_2)
{
    if (tile_number(dx_plus_2, dy_plus_2) < 0)
        return 0;
    int16_t x, y;
    tile_position(dx_plus_2, dy_plus_2, &x, &y);
    return c_map_flags(x, y) & 0x10;
}

NATIVE_FAR void selected_colony_set_tile_worked_native(int16_t dx_plus_2, int16_t dy_plus_2, uint16_t worked)
{
    if (tile_number(dx_plus_2, dy_plus_2) < 0)
        return;
    int16_t x, y;
    tile_position(dx_plus_2, dy_plus_2, &x, &y);
    c_map_set_flags(x, y, 0x10, worked);
}

/* The n-th unit (from 0) with cargo holds on the selected colony's tile, or -1. */
NATIVE_FAR int16_t selected_colony_nth_carrier_native(int16_t n)
{
    int16_t found = -1, count = -1;
    uint16_t record = selected_colony();
    for (int16_t unit = (int16_t)c_unit_stack_at(data_byte((uint16_t)(record + COLONY_X)), data_byte((uint16_t)(record + COLONY_Y))); unit >= 0;) {
        int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) &&
            ++count == n)
            found = unit;
        unit = (int16_t)c_unit_next_on_tile(unit);
    }
    return found;
}

/* A special resource's bonus to the job working its tile (enum Resource, the order of @JOB):
 * -1 for the prime crops' planters (probably doubled). */
NATIVE_FAR int16_t resource_production_bonus_native(int16_t resource, int16_t job)
{
    static const struct { uint8_t resource, job; int8_t bonus; } bonuses[] = {
        {GAME, 0, 2},           {OASIS, 0, 2},           {WHEAT, 0, 2},        /* farmer */
        {GAME, 4, 2},           {BEAVER, 4, 3},                                /* fur trapper */
        {PRIME_COTTON, 3, -1},  {PRIME_TOBACCO, 2, -1},  {PRIME_SUGAR, 1, -1}, /* planters */
        {PRIME_TIMBER, 5, 2},                                                  /* lumberjack */
        {MINERALS, 6, 3},       {ORE_DEPOSIT, 6, 2},                           /* ore miner */
        {MINERALS, 7, 1},       {SILVER_DEPOSIT, 7, 2},                        /* silver miner */
        {FISHERY, 8, 3},                                                       /* fisherman */
    };
    int16_t bonus = 0;
    for (unsigned i = 0; i < sizeof bonuses / sizeof *bonuses; i++)
        if (bonuses[i].resource == resource && bonuses[i].job == job)
            bonus = bonuses[i].bonus;
    return bonus;
}

/* ---- the tiles and units around the selected colony ---- */

/* Whether a water tile is next to the tile (an inner one); the one of the smallest region number
 * (0 counted as 16; the first of them) is left at WATER_NEIGHBOUR_X/Y. */
NATIVE_FAR uint16_t tile_next_to_water_native(uint16_t tile_x, uint16_t tile_y)
{
    int16_t best = -1, found = 0;
    for (int direction = 0; direction < DIRECTION_COUNT; direction++) {
        int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + tile_x);
        int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + tile_y);
        if (!c_map_is_inner_tile(x, y) ||
            !c_map_is_water(x, y))
            continue;
        found = 1;
        int16_t region = (uint8_t)c_map_region(x, y);
        if (region == 0)
            region = 16;
        if (best < 0 || region < best) {
            best = region;
            set_data_word(WATER_NEIGHBOUR_X, (uint16_t)x);
            set_data_word(WATER_NEIGHBOUR_Y, (uint16_t)y);
        }
    }
    return (uint16_t)found;
}

/* The colony nearest to the tile (the last of the nearest), of the nation (-1: any) and in the
 * land region (-1: any; -2: the tile's, coastal colonies only; the argument is changed to the
 * region, in the call's frame), or -1. It becomes the selected colony; the distance is left at
 * NEAREST_DISTANCE. */
NATIVE_FAR int16_t colony_find_nearest_native(uint16_t x, uint16_t y, int16_t nation, uint16_t region)
{
    int16_t nearest = -1, distance = 9999;
    int coastal = 0;
    if ((int16_t)region == -2) {
        coastal = 1;
        region = c_map_land_region(x, y);
        set_arg_far(3, region);
    }
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        if (nation >= 0 && colony_byte(colony, COLONY_NATION) != (uint8_t)nation)
            continue;
        if ((int16_t)region >= 0 &&
            U16(c_map_land_region(colony_byte(colony, COLONY_X), colony_byte(colony, COLONY_Y))) != region)
            continue;
        if (coastal && !(colony_byte(colony, COLONY_FLAGS) & COLONY_FLAG_COASTAL))
            continue;
        int16_t d = (int16_t)c_map_distance((uint16_t)(x - colony_byte(colony, COLONY_X)), (uint16_t)(y - colony_byte(colony, COLONY_Y)));
        if (d <= distance) {
            nearest = colony;
            distance = d;
        }
    }
    set_data_word(NEAREST_DISTANCE, (uint16_t)distance);
    c_colony_select(nearest);
    return nearest;
}

/* Whether the tile is the selected colony's or one of the tiles around it it covers (as many of
 * COLONY_TILE_DX/DY as TOWN_HALL_TILE_COUNTS gives for its town hall). */
NATIVE_FAR uint16_t selected_colony_covers_tile_native(uint16_t tile_x, uint16_t tile_y)
{
    int covered = 0;
    if (c_map_is_inner_tile(tile_x, tile_y)) {
        uint16_t level = c_selected_colony_town_hall_level();
        int16_t count = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
        uint8_t x = selected_colony_byte(COLONY_X), y = selected_colony_byte(COLONY_Y);
        if (x == (uint8_t)tile_x && y == (uint8_t)tile_y)
            covered = 1;
        for (int16_t tile = 0; !covered && tile < count; tile++)
            if ((uint8_t)(data_byte((uint16_t)(COLONY_TILE_DX + tile)) + x) == (uint8_t)tile_x &&
                (uint8_t)(data_byte((uint16_t)(COLONY_TILE_DY + tile)) + y) == (uint8_t)tile_y)
                covered = 1;
    }
    return (uint16_t)covered;
}

/* Counts the units on the selected colony's tile: SELECTED_COLONY_TILE_COLONISTS (at most 50),
 * _UNIT_COUNT and _NON_CARRIERS; SELECTED_COLONY_TILE_UNITS the first. */
NATIVE_FAR void selected_colony_count_tile_units_native(void)
{
    int16_t colonists = 0, units = 0, non_carriers = 0;
    int16_t first = stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
    set_data_word(SELECTED_COLONY_TILE_UNITS, (uint16_t)first);
    for (int16_t unit = first; unit >= 0; unit = next_unit_on_tile(unit)) {
        if (c_unit_can_join_colony(unit))
            colonists++;
        if (!unit_type_byte_of_unit(unit, UNIT_TYPE_CARGO))
            non_carriers++;
        units++;
    }
    if (colonists > 50)
        colonists = 50;
    set_data_word(SELECTED_COLONY_TILE_COLONISTS, (uint16_t)colonists);
    set_data_word(SELECTED_COLONY_TILE_UNIT_COUNT, (uint16_t)units);
    set_data_word(SELECTED_COLONY_TILE_NON_CARRIERS, (uint16_t)non_carriers);
    if (non_carriers && (int16_t)data_word(COLONY_SCREEN_SELECTED_UNIT) >= non_carriers)
        set_data_word(COLONY_SCREEN_SELECTED_UNIT, 0);
}

/* The units with cargo holds on the selected colony's tile. */
NATIVE_FAR int16_t selected_colony_count_carriers_native(void)
{
    int16_t count = 0;
    for (int16_t unit = stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)); unit >= 0;
         unit = next_unit_on_tile(unit))
        if (unit_type_byte_of_unit(unit, UNIT_TYPE_CARGO))
            count++;
    return count;
}

/* What can be done with a tile around the selected colony (offset plus 2): the bits of enum
 * TileReach. Units of other European nations on it that are fortified (or fortifying; land units
 * with an attack, or a human player's pioneers) are marked seen by the colony's nation. */
NATIVE_FAR uint16_t selected_colony_tile_in_reach_native(uint16_t dx_plus_2, uint16_t dy_plus_2)
{
    uint16_t record = selected_colony();
    int16_t dx = (int16_t)(dx_plus_2 - 2), dy = (int16_t)(dy_plus_2 - 2);
    int16_t x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + dx);
    int16_t y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + dy);
    int16_t distance_x = abs16(dx), distance_y = abs16(dy);
    uint16_t reach = 0;
    if (!c_map_is_inner_tile(x, y) ||
        !call_far_function(map_offset_within_radius, 3, (uint16_t)distance_x, (uint16_t)distance_y,
                           c_selected_colony_town_hall_level()))
        return REACH_OUT_OF_REACH;
    uint8_t nation = data_byte((uint16_t)(record + COLONY_NATION));
    if (nation < EUROPEAN_NATION_COUNT &&
        !((0x10 << nation) & (uint8_t)c_map_visibility(x, y)))
        return REACH_OUT_OF_REACH;
    int16_t occupant = (int16_t)c_map_unit_nation(x, y);
    if (occupant >= 0 && occupant != nation && !c_map_is_water(x, y) &&
        occupant < EUROPEAN_NATION_COUNT) {
        for (int16_t unit = stack_at(x, y); unit >= 0; unit = next_unit_on_tile(unit)) {
            uint16_t unit_record = (uint16_t)(UNITS + unit * UNIT_SIZE);
            int counts = unit_type_byte_of_unit(unit, UNIT_TYPE_ATTACK) > 1;
            if (!counts && unit_type_of(unit) == PIONEER) {
                uint8_t owner = data_byte((uint16_t)(unit_record + UNIT_NATION)) & 0x0f;
                counts = owner < EUROPEAN_NATION_COUNT &&
                         data_byte((uint16_t)(PLAYERS + owner * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
            }
            uint8_t orders = data_byte((uint16_t)(unit_record + UNIT_ORDERS));
            if (counts && (orders == ORDERS_FORTIFY || orders == ORDERS_FORTIFIED)) {
                reach |= REACH_FORTIFIED_FOREIGNERS;
                c_unit_set_seen_by(unit, data_byte((uint16_t)(selected_colony() + COLONY_NATION)));
            }
        }
    }
    if (c_map_has_rumour(x, y))
        reach |= REACH_RUMOUR;
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        uint16_t village_record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
        if (data_byte((uint16_t)(village_record + VILLAGE_X)) == (uint8_t)x &&
            data_byte((uint16_t)(village_record + VILLAGE_Y)) == (uint8_t)y)
            reach |= REACH_VILLAGE;
    }
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        if (colony == (int16_t)data_word(SELECTED_COLONY))
            continue;
        uint8_t colony_x = colony_byte(colony, COLONY_X), colony_y = colony_byte(colony, COLONY_Y);
        if (colony_x == (uint8_t)x && colony_y == (uint8_t)y)
            reach |= REACH_COLONY;
        if (abs16((int16_t)(colony_x - x)) > 2 || abs16((int16_t)(colony_y - y)) > 2)
            continue;
        record = selected_colony();
        int16_t tile = c_colony_tile_number((int16_t)(data_byte((uint16_t)(record + COLONY_X)) - colony_x + dx_plus_2),
                                            (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) - colony_y + dy_plus_2));
        if (tile >= 0 && (int8_t)colony_byte(colony, (uint16_t)(COLONY_TILE_WORKERS + tile)) >= 0)
            reach |= REACH_WORKED_BY_OTHER_COLONY;
    }
    if (distance_x == 0 && distance_y == 0)
        reach |= REACH_COLONY_TILE;
    return reach;
}

/* Fills SELECTED_COLONY_TILE_REACH, once per colony_select. */
NATIVE_FAR void selected_colony_cache_tiles_in_reach_native(void)
{
    if (data_byte(SELECTED_COLONY_REACH_CACHED))
        return;
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++)
            set_data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + dx * 5 + dy),
                          (uint8_t)c_selected_colony_tile_in_reach((uint16_t)dx, (uint16_t)dy));
    set_data_byte(SELECTED_COLONY_REACH_CACHED, 1);
}

/* Takes the colonists off the tiles that cannot be worked (SELECTED_COLONY_TILE_REACH). */
NATIVE_FAR void selected_colony_release_blocked_tiles_native(void)
{
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + dx * 5 + dy)))
                c_selected_colony_set_tile_worker(dx, dy, 0xffff);
        }
}

/* Puts the colonists with an outdoor job (below 9) and no tile on their best tile; those for whom
 * there is none get job 13 (selected_colony_set_colonist_job). */
NATIVE_FAR void selected_colony_place_field_workers_native(void)
{
    uint8_t placed[128] = {0};
    for (int8_t tile = 0; tile < COLONY_TILES; tile++) {
        int8_t worker = (int8_t)selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + tile));
        if (worker >= 0)
            placed[worker] = 1;
    }
    for (int16_t colonist = 0; colonist < population(); colonist++) {
        if (placed[colonist] || (int16_t)c_selected_colony_colonist_job(colonist) >= 9)
            continue;
        if (c_selected_colony_place_colonist_on_best_tile(colonist, 0xffff))
            c_selected_colony_set_colonist_job(colonist, 13);
        else
            placed[colonist] = 1;
    }
}

/* After a change around the selected colony: the reach of its tiles, the colonists placed, its
 * carriers counted. */
/* (AX: 0, as the original leaves it.) */
NATIVE_FAR uint16_t selected_colony_check_tiles_native(void)
{
    c_selected_colony_cache_tiles_in_reach();
    c_selected_colony_release_blocked_tiles();
    c_selected_colony_place_field_workers();
    set_data_word(SELECTED_COLONY_CARRIER_COUNT, (uint16_t)c_selected_colony_count_carriers());
    set_data_word(COLONY_SCREEN_SELECTED_SHIP, 0);
    set_data_word(COLONY_SCREEN_SHIP_CURSOR, 0);
    return 0;
}

NATIVE_FAR void selected_colony_recompute_native(void)
{
    c_selected_colony_count_tile_units();
    c_selected_colony_compute_production();
}

NATIVE_FAR void selected_colony_update_native(void)
{
    c_selected_colony_check_tiles();
    c_selected_colony_recompute();
}

/* ---- the selected colony's colonists ---- */

/* Adds or removes a building. */
/* (AX: the bit, or the byte's mask without it, as the original leaves it.) */
NATIVE_FAR uint16_t selected_colony_set_building_native(int16_t building, uint16_t built)
{
    uint16_t mask = (uint16_t)(1 << (building & 7));
    uint16_t address = (uint16_t)(selected_colony() + COLONY_BUILDINGS + (building >> 3));
    if (built) {
        set_data_byte(address, (uint8_t)(data_byte(address) | mask));
        return mask;
    }
    set_data_byte(address, (uint8_t)(data_byte(address) & ~mask));
    return (uint8_t)~mask;
}

/* Sets a colonist's specialty (a veteran dragoon is a veteran soldier: the argument is changed):
 * those working in the colony in its record, those on its tile in the unit. (The argument changed
 * in the call's frame. AX: the specialty in AL, as the original leaves it.) */
NATIVE_FAR uint16_t selected_colony_set_colonist_specialty_native(int16_t colonist, uint16_t specialty_argument)
{
    if (specialty_argument == VETERAN_DRAGOON) {
        specialty_argument = VETERAN_SOLDIER;
        set_arg_far(1, VETERAN_SOLDIER);
    }
    int16_t people = population();
    uint8_t specialty = (uint8_t)specialty_argument;
    if (people > colonist) {
        set_data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist), specialty);
        return (uint16_t)((people < 0 ? 0xff00 : 0) | specialty);
    }
    int16_t unit = c_selected_colony_tile_colonist((int16_t)(colonist - people));
    set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY), specialty);
    return (uint16_t)((unit & 0xff00) | specialty);
}

/* Takes a colonist out of the colony's list: the later ones move down a place, with their jobs,
 * specialties, experience and tiles; its tile is freed. */
NATIVE_FAR void selected_colony_remove_colonist_native(int16_t colonist)
{
    for (int16_t moved = colonist; population() - 1 > moved; moved++) {
        uint16_t record = (uint16_t)(selected_colony() + moved);
        set_data_byte((uint16_t)(record + COLONY_JOBS), data_byte((uint16_t)(record + COLONY_JOBS + 1)));
        set_data_byte((uint16_t)(record + COLONY_SPECIALTIES), data_byte((uint16_t)(record + COLONY_SPECIALTIES + 1)));
        uint16_t experience = c_selected_colony_colonist_experience((uint16_t)(moved + 1));
        c_selected_colony_set_colonist_experience(moved, experience);
    }
    for (int16_t tile = 0; tile < COLONY_TILES; tile++) {
        uint16_t worker = (uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile);
        if (data_byte(worker) == (uint8_t)colonist)
            set_data_byte(worker, 0xff);
        else if ((int8_t)data_byte(worker) > (int8_t)colonist)
            set_data_byte(worker, (uint8_t)(data_byte(worker) - 1));
    }
    uint16_t record = selected_colony();
    set_data_byte((uint16_t)(record + COLONY_POPULATION), (uint8_t)(data_byte((uint16_t)(record + COLONY_POPULATION)) - 1));
    int32_t denominator = data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR)) - 100;
    set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR), (uint16_t)denominator);
    set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR + 2), (uint16_t)((uint32_t)denominator >> 16));
}

/* How a colonist's job change is counted: 0 a colonist of the colony to a job in it, 2 to one
 * outside (19 and up), 1 a unit outside to one outside, 3 to one in it. */
NATIVE_FAR uint16_t selected_colony_job_change_kind_native(int16_t colonist, int16_t job)
{
    int inside = population() > colonist, outdoor = job >= 19;
    return inside ? (outdoor ? 2 : 0) : (outdoor ? 1 : 3);
}

/* The colonists working in the building: those doing its job, or for a building without a job
 * level (base level 0) minus the units on the colony's tile that could join it. */
NATIVE_FAR int16_t selected_colony_building_workers_native(int16_t building)
{
    int16_t count = 0;
    if (!c_building_base_level(building)) {
        for (int16_t unit = (int16_t)data_word(SELECTED_COLONY_TILE_UNITS); unit >= 0; unit = next_unit_on_tile(unit))
            if (c_unit_can_join_colony(unit))
                count++;
        return (int16_t)-count;
    }
    int16_t job = c_building_job(building);
    if (job >= 0)
        count = c_selected_colony_count_job((uint16_t)job);
    return count;
}

/* The icon of a colonist: its specialty's in the colony (a free colonist's for none), outside
 * by its job: the expert's or the plain unit's, a continental unit's own. The colonist argument
 * of a soldier or dragoon outside becomes its unit (in the call's frame). */
NATIVE_FAR uint16_t selected_colony_colonist_icon_native(int16_t colonist)
{
    int16_t job = c_selected_colony_colonist_job(colonist);
    int16_t specialty = c_selected_colony_colonist_specialty(colonist);
    if (job <= 19)
        return c_specialty_icon((uint16_t)(specialty == NO_SPECIALTY ? FREE_COLONIST : specialty));
    int expert = specialty == job || (specialty == VETERAN_SOLDIER && job == VETERAN_DRAGOON);
    uint16_t icon = (uint16_t)(job + (expert ? 0x52 : 0x36));
    if (job == VETERAN_SOLDIER || job == VETERAN_DRAGOON) {
        int16_t unit = c_selected_colony_tile_colonist((int16_t)(colonist - population()));
        set_arg_far(0, (uint16_t)unit);
        if (unit_type_of(unit) == CONTINENTAL_ARMY || unit_type_of(unit) == CONTINENTAL_CAVALRY)
            icon = unit_type_byte_of_unit(unit, UNIT_TYPE_ICON);
    }
    return icon;
}

/* The goods a specialty outside the colony takes with it (pioneers tools, soldiers muskets,
 * scouts horses, dragoons both), in the array; returns their number. */
NATIVE_FAR int16_t job_equipment_cargoes_native(uint16_t cargoes, int16_t specialty)
{
    int16_t count = 0;
    switch (specialty) {
    case HARDY_PIONEER:
        set_data_word(cargoes, TOOLS);
        count = 1;
        break;
    case VETERAN_SOLDIER:
        set_data_word(cargoes, MUSKETS);
        count = 1;
        break;
    case SEASONED_SCOUT:
        set_data_word(cargoes, HORSES);
        count = 1;
        break;
    case VETERAN_DRAGOON:
        set_data_word(cargoes, MUSKETS);
        set_data_word((uint16_t)(cargoes + 2), HORSES);
        count = 2;
        break;
    }
    return count;
}

/* Seeds the random numbers for the selected colony: from its position and WORLD_RANDOM_SEED. */
NATIVE_FAR void selected_colony_seed_random_native(void)
{
    c_random_reseed(data_word(RANDOM_RESEED_VALUE));
    uint16_t record = selected_colony();
    int32_t seed = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) << 8);
    seed += data_byte((uint16_t)(record + COLONY_X));
    seed += data_long(WORLD_RANDOM_SEED);
    call_far_function(random_seed, 2, (uint16_t)seed, (uint16_t)((uint32_t)seed >> 16));
}

/* The food a colony needs for a new colonist: 200; *row gets 20 and *icons (ICONS.SS's ... + 1)
 * * 20 - 1, at most 118 (the colony screen's food row, judging by the numbers). */
NATIVE_FAR uint16_t colony_food_for_new_colonist_native(uint16_t icons, uint16_t row)
{
    if (row)
        set_data_word(row, 20);
    if (icons) {
        FarPointer sprites = data_far_pointer(ICON_SPRITES);
        int16_t count = (int16_t)(far_byte(sprites, 0x152) | far_byte(sprites, 0x153) << 8);
        int32_t product = (int32_t)(int16_t)(count + 1) * 20;
        int16_t value = (int16_t)((int16_t)product - 1);
        DX = (uint16_t)((uint32_t)product >> 16);       /* (as the original leaves it) */
        if (value > 0x76)
            value = 0x76;
        set_data_word(icons, (uint16_t)value);
    }
    return 200;
}

/* ---- the selected colony's goods ---- */

/* What the colony makes of the goods less what it uses, less the raw goods missing for it (their
 * DEMAND_BEYOND_STOCK, in *missing_raw when not NULL). */
NATIVE_FAR int16_t colony_net_production_native(int16_t cargo, uint16_t missing_raw)
{
    int16_t net = (int16_t)(production_of(cargo) - (int16_t)data_word((uint16_t)(DEMAND + cargo * 2)));
    int8_t raw = (int8_t)data_byte((uint16_t)(CARGO_MADE_FROM + cargo));
    if (raw >= 0) {
        uint16_t missing = data_word((uint16_t)(DEMAND_BEYOND_STOCK + raw * 2));
        net = (int16_t)(net - missing);
        if (missing_raw)
            set_data_word(missing_raw, missing);
    }
    return net;
}

/* Records what the colony uses of the goods, with what is beyond its production and its stock. */
NATIVE_FAR void colony_set_demand_native(int16_t cargo, int16_t produced, int16_t used, int16_t stored)
{
    set_data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + cargo * 2), 0);
    set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2), 0);
    set_data_word((uint16_t)(DEMAND + cargo * 2), (uint16_t)used);
    if (used > produced)
        set_data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + cargo * 2), (uint16_t)(used - produced));
    if ((int16_t)(stored + produced) < used)
        set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2), (uint16_t)(used - stored - produced));
}

/* colony_set_demand for the selected colony (tools: less the ore missing for them). */
NATIVE_FAR void selected_colony_set_demand_native(int16_t cargo, int16_t used)
{
    int16_t produced = production_of(cargo);
    if (cargo == TOOLS && data_word((uint16_t)(DEMAND_BEYOND_STOCK + ORE * 2)))
        produced = (int16_t)(produced - (int16_t)data_word((uint16_t)(DEMAND_BEYOND_STOCK + ORE * 2)));
    c_colony_set_demand(cargo, produced, used, (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2)));
}

/* The raw goods a manufacturing job uses: what it makes, two thirds of it in a factory (level 3);
 * what is missing is then counted at full rate (a half more, or the full amount). */
NATIVE_FAR void selected_colony_set_manufacturing_demand_native(int16_t cargo, int16_t job)
{
    int16_t made = production_of(job), used = made;
    int16_t building = c_job_building(job);
    if (c_selected_colony_building_level(building) > 2)
        used = (int16_t)((int16_t)(used * 2) / 3);
    c_selected_colony_set_demand(cargo, used);
    uint16_t missing = (uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2);
    if (data_word(missing) && made != used) {
        if ((int16_t)data_word(missing) == used)
            set_data_word(missing, (uint16_t)made);
        else
            set_data_word(missing, (uint16_t)((int16_t)((int16_t)data_word(missing) * 3) / 2));
    }
}

/* Loads goods of the selected colony onto the unit (at most 100 and `amount`; the amount is left
 * at HOLD_AMOUNT); the unit loses its orders unless it is on a trade route. Returns nothing (the
 * original returns an uninitialised local: its stack word, below the call's frame, kept here). */
NATIVE_FAR uint16_t selected_colony_load_unit_native(int16_t unit, int16_t cargo, int16_t most)
{
    uint16_t garbage = RW(SS, (uint16_t)(SP - 4));
    uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2);
    int16_t amount = (int16_t)data_word(goods);
    if (amount > 100)
        amount = 100;
    if (amount > most)
        amount = most;
    set_data_word(HOLD_AMOUNT, (uint16_t)amount);
    set_data_word(goods, (uint16_t)(data_word(goods) - amount));
    call_far_function(unit_load_cargo, 3, (uint16_t)unit, (uint16_t)cargo, data_word(HOLD_AMOUNT));
    uint16_t orders = (uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS);
    if (data_byte(orders) != ORDERS_TRADE_ROUTE)
        set_data_byte(orders, ORDERS_NONE);
    return garbage;
}

/* Unloads a hold of the unit into the selected colony's goods. (Its result is an uninitialised
 * local, as selected_colony_load_unit's.) */
NATIVE_FAR uint16_t selected_colony_unload_unit_hold_native(int16_t unit, int16_t hold)
{
    uint16_t garbage = RW(SS, (uint16_t)(SP - 4));
    int16_t cargo = (int16_t)c_unit_unload_hold(unit, hold);
    if (cargo >= 0) {
        uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2);
        set_data_word(goods, (uint16_t)(data_word(goods) + data_word(HOLD_AMOUNT)));
    }
    return garbage;
}

/* ---- what the selected colony can build ---- */

/* The production numbers (-1 for nothing, to 48) selected_colony_can_build accepts. */
NATIVE_FAR int16_t selected_colony_count_buildable_native(void)
{
    int16_t count = 0;
    for (int16_t item = -1; item < 49; item++)
        if (c_selected_colony_can_build(item))
            count++;
    return count;
}

/* The n-th of them (from 0), or -2. */
NATIVE_FAR int16_t selected_colony_nth_buildable_native(int16_t n)
{
    int16_t found = -2, count = -1;
    for (int16_t item = -1; found < -1 && item < 49; item++)
        if (c_selected_colony_can_build(item) && ++count == n)
            found = item;
    return found;
}

/* ---- colonists at work ---- */

static uint8_t selected_nation(void) { return selected_colony_byte(COLONY_NATION); }

static uint16_t has_selected_building(uint16_t building)
{
    return c_current_colony_has_building((int16_t)building);
}

static uint16_t goods_address(int16_t cargo) { return (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2); }

static void stack_scratch_free(uint16_t bytes) { SP = (uint16_t)(SP + bytes); }

/* Puts a colonist (-1: none) on a tile around the selected colony (offset plus 2). On a tile
 * taken (outside a trial placement), the colony's nation occupies it if no one does; land a
 * tribe claims is bought from the nearest village by a computer player that can afford it (the
 * tribe's land sales go up), else the tribe's alarm rises (more with a higher difficulty for a
 * human player's turn, near the village, on a special resource); the claim is gone. */
NATIVE_FAR void selected_colony_set_tile_worker_native(int16_t dx, int16_t dy, uint16_t colonist_argument)
{
    int16_t tile = c_colony_tile_number(dx, dy);
    uint16_t region = c_map_land_region(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
    if (tile < 0)
        return;
    uint8_t colonist = (uint8_t)colonist_argument;
    set_data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile), colonist);
    if ((int8_t)colonist < 0 || data_byte(COLONY_TRIAL_PLACEMENT))
        return;
    int16_t y = (int16_t)(selected_colony_byte(COLONY_Y) + dy - 2), x = (int16_t)(selected_colony_byte(COLONY_X) + dx - 2);
    if ((int16_t)c_map_unit_nation(x, y) < 0 &&
        (int16_t)c_map_settlement_nation(x, y) < 0)
        c_map_set_occupant_nation(x, y, selected_nation());
    uint16_t claim_address = (uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + dx * 5 + dy);
    int16_t claim = (int8_t)data_byte(claim_address);
    if (claim >= 0) {
        c_village_find_nearest(x, y, 0xffff, region);
        int16_t price = 0;
        if (!is_human_european(selected_nation())) {
            price = (int16_t)c_village_land_price(data_word(SELECTED_VILLAGE), selected_nation(), x, y);
            int32_t gold = c_nation_gold(selected_nation());
            if (gold - price >= (int32_t)(int16_t)(price >> 1)) {
                uint16_t sales = (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES);
                set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
                c_nation_spend_gold(selected_nation(), price);
            } else {
                price = 0;
            }
        }
        if (price == 0) {
            uint16_t playing = data_word(PLAYING_NATION);
            int16_t step = (int16_t)(((int16_t)playing < EUROPEAN_NATION_COUNT &&
                                      data_byte((uint16_t)(PLAYERS + playing * PLAYER_SIZE + PLAYER_CONTROL)) == 0
                                          ? data_byte(DIFFICULTY)
                                          : 0) +
                                     5);
            int16_t alarm = step;
            if ((int16_t)data_word(NEAREST_DISTANCE) <= 2)
                alarm = (int16_t)(step << 1);
            if ((int16_t)data_word(NEAREST_DISTANCE) <= 1)
                alarm = (int16_t)(alarm + step);
            if ((int16_t)c_map_special_resource(x, y) != -1)
                alarm = (int16_t)(alarm << 1);
            c_tribe_change_alarm((uint16_t)(claim - EUROPEAN_NATION_COUNT), selected_nation(), alarm, 0);
        }
        set_data_byte(claim_address, 0xff);
    }
    c_selected_colony_set_tile_worked(dx, dy, 1);
}

/* Which tiles around the selected colony a tribe claims (SELECTED_COLONY_NATIVE_CLAIMS and _FOUND):
 * those near enough to the nearest village of the region (its tribe's settlement class), land not
 * worked, of a tribe the colony's nation has met, unless it has Peter Minuit. The tribe occupies
 * a claimed tile in reach where no one is. */
NATIVE_FAR void selected_colony_compute_native_claims_native(void)
{
    uint16_t region = c_map_land_region(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
    c_selected_colony_cache_tiles_in_reach();
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            int16_t claim = -1;
            int16_t x = (int16_t)(selected_colony_byte(COLONY_X) + dx - 2), y = (int16_t)(selected_colony_byte(COLONY_Y) + dy - 2);
            if (c_map_is_inner_tile(x, y) &&
                (int16_t)c_village_find_nearest(x, y, 0xffff, region) >= 0 &&
                (int16_t)data_word(NEAREST_DISTANCE) <=
                    (int16_t)c_tribe_settlement_class(data_word(SELECTED_TRIBE)))
                claim = data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_NATION));
            if ((int8_t)c_selected_colony_tile_worker(dx, dy) >= 0)
                claim = -1;
            if (c_map_is_water(x, y))
                claim = -1;
            if (c_selected_colony_tile_worked(dx, dy))
                claim = -1;
            if (claim >= 0 && !(c_nation_relation(selected_nation(), claim) & RELATION_MET))
                claim = -1;
            if (c_nation_has_founding_father(selected_nation(), PETER_MINUIT))
                claim = -1;
            uint16_t index = (uint16_t)(dx * 5 + dy);
            set_data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + index), (uint8_t)claim);
            set_data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS_FOUND + index), (uint8_t)claim);
            if (claim < 0 || data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + index)) ||
                (int16_t)c_map_unit_nation(x, y) >= 0 ||
                (int16_t)c_map_settlement_nation(x, y) >= 0)
                continue;
            c_map_set_occupant_nation(x, y, claim);
        }
}

/* The colony's production bonus: minus the tories' penalty for a human player (a tenth of the
 * tories, more with the difficulty), plus 1 for each of the colony's flags 2 and 4 (judging by
 * their use). */
static int16_t production_bonus(void)
{
    int16_t liberty = (int16_t)c_selected_colony_liberty_percent();
    int16_t tories = (int16_t)((int16_t)((int16_t)(100 - liberty) * population() + 50) / 100);
    int human = is_human_european(selected_nation());
    int16_t divisor = human ? (int16_t)(10 - data_byte(DIFFICULTY)) : 10;
    if (!human)
        tories = 0;
    int16_t bonus = (int16_t)-(tories / divisor);
    if (selected_colony_byte(COLONY_FLAGS) & 4)
        bonus++;
    if (selected_colony_byte(COLONY_FLAGS) & 2)
        bonus++;
    return bonus;
}

/* What the colonist working a tile around the selected colony (offset plus 2) makes; its job in
 * *job (-1: none; with `fish_as_food`, fishing (8 and up) counts as farming, 0). From the terrain
 * type's yield for the job (TERRAIN_TYPES), fish by the water around (less in open sea), furs by
 * roads and rivers; the colony's bonus; experts (food: 2 more and the bonus again, else double);
 * the special resource (silver only from a deposit or a fresh tile: one if a road, river or
 * expert works it); lumber doubled; roads, rivers and plowing add (double for experts and
 * lumber); fishing needs docks; Henry Hudson doubles furs; converts make one more outdoors. */
NATIVE_FAR int16_t selected_colony_tile_production_native(int16_t dx, int16_t dy, uint16_t job_pointer, uint16_t fish_as_food)
{
    uint16_t specialty_address = stack_reserve(2);
    int16_t job = c_selected_colony_tile_worker_job(dx, dy, specialty_address);
    stack_scratch_free(2);
    set_data_word(job_pointer, (uint16_t)job);
    if (job < 0)
        return 0;
    int16_t y = (int16_t)(selected_colony_byte(COLONY_Y) + dy - 2), x = (int16_t)(selected_colony_byte(COLONY_X) + dx - 2);
    uint8_t terrain = (uint8_t)c_map_terrain(x, y);
    int16_t type = (int16_t)c_terrain_type_of(terrain);
    int16_t resource = (int16_t)c_map_special_resource(x, y);
    int16_t amount = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + job));
    if (amount) {
        if (job >= EXPERT_FISHERMAN) {
            int16_t water = (int16_t)c_map_count_neighbours_with_terrain_between(x, y, TERRAIN_OCEAN, TERRAIN_SEA_LANE);
            amount = (int16_t)(amount + (water >= 8 ? -2 : water >= 6 ? -1 : 1));
        }
        if (job == EXPERT_FUR_TRAPPER) {
            if (c_map_flags(x, y) & (TILE_ROAD | TILE_HAS_SETTLEMENT))
                amount++;
            if (terrain & TERRAIN_RIVER) {
                amount++;
                if (terrain & TERRAIN_MAJOR_RIVER)
                    amount++;
            }
        }
    }
    if (amount < 0)
        amount = 0;
    int16_t worker = (int8_t)c_selected_colony_tile_worker(dx, dy);
    int16_t specialty = c_selected_colony_colonist_specialty(worker);
    int expert = specialty == job, convert = specialty == INDIAN_CONVERT;
    int food = job == EXPERT_FARMER || job == EXPERT_FISHERMAN;
    int16_t bonus = production_bonus();
    if (amount && bonus > 0)
        amount = (int16_t)(amount + bonus);
    if (expert && amount) {
        if (food) {
            amount = (int16_t)(amount + 2);
            if (bonus > 0)
                amount = (int16_t)(amount + bonus);
        } else {
            amount = (int16_t)(amount << 1);
        }
    }
    int16_t extra = c_resource_production_bonus(resource, (int16_t)data_word(job_pointer));
    if (resource == FISHERY && amount <= 0)
        extra = 0;
    if (extra < 0) {
        amount = (int16_t)(amount << 1);
    } else {
        if (expert)
            extra = (int16_t)(extra << 1);
        amount = (int16_t)(amount + extra);
    }
    int16_t worked_job = (int16_t)data_word(job_pointer);
    if (resource == MINERALS) {
        if (worked_job == EXPERT_ORE_MINER)
            set_data_byte(RESOURCE_MINING, (uint8_t)(data_byte(RESOURCE_MINING) + 1));
        if (worked_job == EXPERT_SILVER_MINER)
            set_data_byte(RESOURCE_MINING, (uint8_t)(data_byte(RESOURCE_MINING) + 2));
    }
    if (resource == SILVER_DEPOSIT && worked_job == EXPERT_SILVER_MINER)
        set_data_byte(RESOURCE_MINING, (uint8_t)(data_byte(RESOURCE_MINING) + 1));
    int no_extras = 0;
    if (worked_job == EXPERT_SILVER_MINER && resource == -1) {
        if (!(c_map_flags(x, y) & TILE_RESOURCE_USED_UP))
            no_extras = 1;
        if (!(c_map_flags(x, y) & TILE_RESOURCE_USED_UP) && amount)
            amount = (c_map_flags(x, y) & (TILE_ROAD | TILE_HAS_SETTLEMENT)) ||
                             expert
                         ? 1
                         : 0;
    }
    if (job == EXPERT_LUMBERJACK)
        amount = (int16_t)(amount << 1);
    if (amount > 0 && !no_extras) {
        int16_t step = (expert && !food) || job == EXPERT_LUMBERJACK ? 2 : 1;
        int16_t added = job == EXPERT_FARMER ? step : 0;
        if ((c_map_flags(x, y) & (TILE_ROAD | TILE_HAS_SETTLEMENT)) &&
            job > MASTER_COTTON_PLANTER)
            added = (int16_t)(added + step);
        if ((c_map_flags(x, y) & TILE_PLOWED) && job <= MASTER_COTTON_PLANTER)
            added = (int16_t)(added + step);
        if (terrain & TERRAIN_RIVER) {
            added = (int16_t)(added + step);
            if ((terrain & TERRAIN_MAJOR_RIVER) && added == step)
                added = (int16_t)(added + step);
        }
        amount = (int16_t)(amount + added);
    }
    if (job >= EXPERT_FISHERMAN && !has_selected_building(DOCKS))
        amount = 0;
    if (job == EXPERT_FUR_TRAPPER && c_nation_has_founding_father(selected_nation(), HENRY_HUDSON))
        amount = (int16_t)(amount << 1);
    if (convert && amount > 0 && (job <= EXPERT_FUR_TRAPPER || job >= EXPERT_FISHERMAN))
        amount++;
    if (amount < 0)
        amount = 0;
    if (fish_as_food && job >= EXPERT_FISHERMAN)
        set_data_word(job_pointer, 0);
    if (amount && bonus < 0) {
        amount = (int16_t)(amount + bonus);
        if (amount < 0)
            amount = 0;
    }
    return amount;
}

static void add_production(int16_t cargo, int16_t amount)
{
    uint16_t address = (uint16_t)(PRODUCTION + cargo * 2);
    set_data_word(address, (uint16_t)(data_word(address) + amount));
}

/* Works out what the selected colony makes (PRODUCTION) and uses (DEMAND...): its own tile (food
 * by the terrain, more at the easier levels, plowed, on oasis, game or wheat, by the colony's
 * flags; and the best other goods of the terrain), the tiles worked, the colonists' jobs; crosses
 * (1, the church and cathedral), liberty bells (1; Thomas Jefferson half more, Thomas Paine the
 * tax rate in percent more, Simon Bolivar for a computer player; the printing press and
 * newspaper); horses breeding on the food left (from 2 horses, faster with stables, as far as
 * there is room); the food eaten (2 per colonist and the horses'), the lumber, ore, tobacco,
 * cotton, furs, sugar and tools used. */
NATIVE_FAR void selected_colony_compute_production_native(void)
{
    set_data_byte(FISHERMEN_FOOD, 0);
    set_data_byte(RESOURCE_MINING, 0);
    int16_t x = selected_colony_byte(COLONY_X), y = selected_colony_byte(COLONY_Y);
    int16_t type = (int16_t)c_map_terrain_type(x, y);
    uint8_t food;
    if (type == TERRAIN_ARCTIC)
        food = 0;
    else if (type == 1 || type == 0x11 || type == 9)
        food = 1;
    else if (type == TERRAIN_MOUNTAINS || type == TERRAIN_HILLS || (type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC))
        food = 2;
    else
        food = 3;
    if (data_byte(DIFFICULTY) == 0)
        food = (uint8_t)(food + 2);
    if (data_byte(DIFFICULTY) == 1)
        food++;
    if (c_map_flags(x, y) & TILE_PLOWED)
        food++;
    int16_t resource = (int16_t)c_map_special_resource(x, y);
    uint8_t terrain = (uint8_t)c_map_terrain(x, y);
    uint8_t river = terrain & TERRAIN_RIVER ? (terrain & TERRAIN_MAJOR_RIVER ? 2 : 1) : 0;
    if (resource == OASIS || resource == GAME || resource == WHEAT)
        food = (uint8_t)(food + 2);
    if (selected_colony_byte(COLONY_FLAGS) & 4)
        food++;
    if (selected_colony_byte(COLONY_FLAGS) & 2)
        food++;
    set_data_byte(COLONY_TILE_FOOD, food);
    int8_t other = -1, other_amount = 0;
    for (int16_t job = 1; job < 8; job++) {
        if (job == EXPERT_LUMBERJACK)
            continue;
        int16_t amount = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + job));
        int16_t bonus = (int16_t)c_resource_production_bonus(resource, job);
        amount = bonus >= 0 ? (int16_t)(amount + bonus) : (int16_t)(amount << 1);
        if (other_amount < amount) {
            other = (int8_t)job;
            other_amount = (int8_t)amount;
        }
    }
    if (other >= 0) {
        if (data_byte(DIFFICULTY) == 0)
            other_amount++;
        other_amount = (int8_t)(other_amount + river);
        if (selected_colony_byte(COLONY_FLAGS) & 4)
            other_amount++;
        if (selected_colony_byte(COLONY_FLAGS) & 2)
            other_amount++;
    }
    set_data_byte(COLONY_TILE_OTHER_CARGO, (uint8_t)other);
    set_data_byte(COLONY_TILE_OTHER_AMOUNT, (uint8_t)other_amount);
    for (int16_t cargo = 0; cargo < 20; cargo++)
        set_data_word((uint16_t)(PRODUCTION + cargo * 2), 0);
    add_production(FOOD, food);
    if (other >= 0)
        add_production(other, other_amount);
    uint16_t out = stack_reserve(2);
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            int16_t amount =
                (int16_t)c_selected_colony_tile_production(dx, dy, out, 1);
            int16_t job = (int16_t)data_word(out);
            if (job < 0)
                continue;
            int16_t worker = (int8_t)c_selected_colony_tile_worker(dx, dy);
            if (selected_colony_byte((uint16_t)(COLONY_JOBS + worker)) == EXPERT_FISHERMAN)
                set_data_byte(FISHERMEN_FOOD, (uint8_t)(data_byte(FISHERMEN_FOOD) + amount));
            add_production(job, amount);
        }
    for (int16_t colonist = 0; population() > colonist; colonist++) {
        int16_t amount = (int16_t)c_selected_colony_colonist_production(colonist, out);
        int16_t cargo = (int16_t)data_word(out);
        if (cargo >= 0)
            add_production(cargo, amount);
    }
    stack_scratch_free(2);
    const int16_t crosses = CARGO_COUNT + 1, bells = CARGO_COUNT + 2;
    add_production(crosses, 1);
    if (has_selected_building(CHURCH))
        add_production(crosses, 1);
    if (has_selected_building(CATHEDRAL))
        add_production(crosses, 1);
    set_data_byte(EXTRA_BELLS, 0);
    add_production(bells, 1);
    uint16_t bells_address = (uint16_t)(PRODUCTION + bells * 2);
    if (c_nation_has_founding_father(selected_nation(), THOMAS_JEFFERSON))
        add_production(bells, (int16_t)(data_word(bells_address) >> 1));
    if (c_nation_has_founding_father(selected_nation(), THOMAS_PAINE)) {
        uint16_t tax = (uint16_t)(int16_t)(int8_t)data_byte(
            (uint16_t)(EUROPEAN_NATIONS + selected_nation() * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_TAX_RATE));
        add_production(bells, (int16_t)((uint16_t)(tax * data_word(bells_address)) / 100));
    }
    if (c_nation_has_founding_father(selected_nation(), SIMON_BOLIVAR) &&
        !is_human_european(selected_nation()))
        add_production(bells, (int16_t)((population() + 3) / 5));
    add_production(bells, data_byte(EXTRA_BELLS));
    if (has_selected_building(NEWSPAPER))
        set_data_word(bells_address, (uint16_t)(data_word(bells_address) << 1));
    else if (has_selected_building(PRINTING_PRESS))
        add_production(bells, (int16_t)(data_word(bells_address) >> 1));
    int16_t horses = (int16_t)data_word(goods_address(HORSES)), breeding = 0;
    if (horses >= 2) {
        int16_t per = has_selected_building(STABLE) ? 25 : 50;
        breeding = (int16_t)((int16_t)((int16_t)(data_word(goods_address(HORSES)) + per - 1) / per) << 1);
    }
    int16_t eaten = (int16_t)(population() * 2);
    int16_t left = (int16_t)((int16_t)data_word(PRODUCTION) - eaten);
    if (left < 0)
        left = 0;
    int16_t fed = (int16_t)((int16_t)(left + 1) >> 1);
    if (fed > breeding)
        fed = breeding;
    uint16_t room = (uint16_t)(c_selected_colony_storage_capacity() - data_word(goods_address(HORSES)));
    if (room & 0x8000)
        room = 0;
    if ((int16_t)room > fed)
        room = (uint16_t)fed;
    add_production(HORSES, breeding);
    set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + HORSES * 2), (uint16_t)(breeding - (int16_t)room));
    eaten = (int16_t)(eaten + (int16_t)room);
    c_selected_colony_set_demand(FOOD, eaten);
    c_selected_colony_set_demand(LUMBER, data_word((uint16_t)(PRODUCTION + CARGO_COUNT * 2)));
    c_selected_colony_set_manufacturing_demand(ORE, MASTER_BLACKSMITH);
    c_selected_colony_set_manufacturing_demand(TOBACCO, MASTER_TOBACCONIST);
    c_selected_colony_set_manufacturing_demand(COTTON, MASTER_WEAVER);
    c_selected_colony_set_manufacturing_demand(FURS, MASTER_FUR_TRADER);
    c_selected_colony_set_manufacturing_demand(SUGAR, MASTER_DISTILLER);
    c_selected_colony_set_demand(TOOLS, data_word((uint16_t)(PRODUCTION + MUSKETS * 2)));
}

/* What a colonist makes in its job (factory jobs 9 to 17; others 1, an expert 3) and of what
 * (*cargo, when not NULL: the job's goods, 16 hammers, 17 crosses, 18 bells; -1). From the skill
 * (servants 2, criminals and converts 1, others 3; experts more), less the tories' penalty for a
 * human player (a tenth, or less with the difficulty, of the tories), plus 1 for each of the
 * colony's flags 2 and 4 (judging by their use); doubled by the building's level 3 or a lumber
 * mill or cathedral, half more with William Penn for crosses. At least 0. */
NATIVE_FAR int16_t selected_colony_colonist_production_native(int16_t colonist, uint16_t cargo_pointer)
{
    int16_t job = c_selected_colony_colonist_job(colonist);
    int16_t specialty = c_selected_colony_colonist_specialty(colonist);
    int expert = specialty == job;
    int16_t bonus = production_bonus();
    int16_t amount = expert ? 3 : 1, cargo = -1;
    uint16_t building = c_job_building(job);
    c_selected_colony_highest_level(building);
    int16_t skill = specialty == INDENTURED_SERVANT ? 2
                    : specialty == PETTY_CRIMINAL || specialty == INDIAN_CONVERT ? 1
                                                                                  : 3;
    switch (job) {
    case MASTER_DISTILLER: case MASTER_TOBACCONIST: case MASTER_WEAVER: case MASTER_FUR_TRADER:
    case MASTER_BLACKSMITH: case MASTER_GUNSMITH: {
        cargo = job;
        amount = (int16_t)(skill + bonus);
        int16_t level = (int16_t)c_selected_colony_building_level(building);
        if (level > 1)
            amount = (int16_t)(amount + skill);
        if (level > 2)
            amount = (int16_t)(amount + (amount >> 1));
        if (expert)
            amount = (int16_t)(amount << 1);
        break;
    }
    case MASTER_CARPENTER:
        cargo = CARGO_COUNT;            /* hammers */
        amount = (int16_t)((expert ? 6 : skill) + bonus);
        if (has_selected_building(LUMBER_MILL))
            amount = (int16_t)(amount << 1);
        break;
    case FIREBRAND_PREACHER:
        amount = (int16_t)((expert ? 6 : skill) + bonus);
        cargo = CARGO_COUNT + 1;        /* crosses */
        if (has_selected_building(CATHEDRAL))
            amount = (int16_t)(amount << 1);
        if (c_nation_has_founding_father(selected_nation(), WILLIAM_PENN))
            amount = (int16_t)(amount + (amount >> 1));
        break;
    case ELDER_STATESMAN:
        amount = (int16_t)(skill + bonus);
        cargo = CARGO_COUNT + 2;        /* liberty bells */
        if (expert)
            amount = (int16_t)(amount << 1);
        break;
    }
    if (cargo_pointer)
        set_data_word(cargo_pointer, (uint16_t)cargo);
    return amount < 0 ? 0 : amount;
}

/* Whether the colonist selected on the colony screen (COLONY_SCREEN_SELECTED_COLONIST) can take
 * the job: -2 yes, 0 no (the building missing; a teacher's school too low for the colonist's
 * skill; a convert outside, a Jesuit missionary as a colonist of a human player (sic: the colony
 * index is taken for the nation), a missionary without a church unless a Jesuit), -1 the goods
 * the job takes are missing (20 tools, 50 muskets or horses). */
NATIVE_FAR int16_t selected_colony_job_availability_native(int16_t job)
{
    int16_t result = -2;
    if (job < 19) {
        int16_t building = (int16_t)c_job_building(job);
        if (building >= 0 && !has_selected_building((uint16_t)building))
            result = 0;
        if (job == EXPERT_TEACHER) {
            int16_t specialty =
                (int16_t)c_selected_colony_colonist_specialty(data_word(COLONY_SCREEN_SELECTED_COLONIST));
            if (specialty == NO_SPECIALTY)
                specialty = INDENTURED_SERVANT;
            int16_t skill = (int16_t)data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_SKILL));
            if (skill == 4)
                result = 0;
            if (skill == 3 && !has_selected_building(UNIVERSITY))
                result = 0;
            if (skill == 2 && !has_selected_building(COLLEGE))
                result = 0;
        }
        return result;
    }
    uint16_t cargoes = stack_reserve(16);
    int16_t count = (int16_t)c_job_equipment_cargoes(cargoes, job);
    int16_t specialty =
        (int16_t)c_selected_colony_colonist_specialty(data_word(COLONY_SCREEN_SELECTED_COLONIST));
    int refused = job > 19 && specialty == INDIAN_CONVERT;
    int16_t colony = (int16_t)data_word(SELECTED_COLONY);
    if (!refused && job == 19 && specialty == JESUIT_MISSIONARY && colony < EUROPEAN_NATION_COUNT &&
        data_byte((uint16_t)(PLAYERS + colony * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
        refused = 1;
    if (!refused && job == 24 && !has_selected_building(CHURCH) && specialty != JESUIT_MISSIONARY)
        refused = 1;
    if (refused) {
        stack_scratch_free(16);
        return 0;
    }
    for (int16_t i = 0; i < count; i++) {
        int16_t cargo = (int16_t)data_word((uint16_t)(cargoes + i * 2));
        int16_t needed = cargo == TOOLS ? 20 : cargo == FOOD ? 0 : 50;
        if ((int16_t)data_word(goods_address(cargo)) < needed)
            result = -1;
    }
    stack_scratch_free(16);
    return result;
}

/* Whether the selected colony can build a production number (production_decode): buildings
 * need the population, the level below, not to be there; docks a water tile in reach, a drydock
 * a coastal colony, the custom house Peter Stuyvesant, factories (and the arsenal) Adam Smith; the
 * town halls' upper levels and the capitol cannot be built, a warehouse expansion only below 300
 * storage. Ships need a shipyard, artillery an armory (its bit is the result), wagon trains are
 * one per colony. What the colony builds already is accepted (unless the unit with that index
 * (sic) is a soldier and the building is there). */
NATIVE_FAR uint16_t selected_colony_can_build_native(int16_t item)
{
    uint16_t ok = 1;
    uint16_t index_address = stack_reserve(2);
    int16_t kind = (int16_t)c_production_decode(item, index_address);
    int16_t index = (int16_t)data_word(index_address);
    stack_scratch_free(2);
    if (kind == PRODUCING_NOTHING)
        return 1;
    if (kind == PRODUCING_BUILDING) {
        uint16_t record = (uint16_t)(BUILDINGS + index * BUILDING_SIZE);
        if ((int8_t)data_byte((uint16_t)(record + BUILDING_MINIMUM_POPULATION)) > (int8_t)selected_colony_byte(COLONY_POPULATION))
            ok = 0;
        int16_t previous = (int8_t)data_byte((uint16_t)(record + BUILDING_PREVIOUS_LEVEL));
        if (previous >= 0 && !has_selected_building((uint16_t)previous))
            ok = 0;
        if (has_selected_building((uint16_t)index))
            ok = 0;
        if (index == DOCKS) {
            uint16_t level = c_selected_colony_town_hall_level();
            int16_t count = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
            int found = 0;
            for (int16_t tile = 0; !found && tile < count; tile++) {
                int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile)) + selected_colony_byte(COLONY_Y));
                int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile)) + selected_colony_byte(COLONY_X));
                if (c_map_is_inner_tile(x, y) &&
                    c_map_is_water(x, y))
                    found = 1;
            }
            if (!found)
                ok = 0;
        }
        if (index == DRYDOCK && !(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL))
            ok = 0;
        if (index == CUSTOM_HOUSE && !c_nation_has_founding_father(selected_nation(), PETER_STUYVESANT))
            ok = 0;
        if (index == TOWN_HALL_2 || index == TOWN_HALL_3 || index == CAPITOL)
            ok = 0;
        if (index == WAREHOUSE_EXPANSION && (int16_t)c_selected_colony_storage_capacity() >= 300)
            ok = 0;
        if ((index == TEXTILE_MILL || index == CIGAR_FACTORY || index == RUM_FACTORY || index == FUR_FACTORY ||
             index == ARSENAL || index == IRON_WORKS) &&
            !c_nation_has_founding_father(selected_nation(), ADAM_SMITH))
            ok = 0;
    }
    if (kind == PRODUCING_UNIT) {
        ok = 1;
        if (index >= CARAVEL && index <= MAN_O_WAR) {
            if (!has_selected_building(SHIPYARD))
                ok = 0;
        } else if (index == ARTILLERY) {
            ok = has_selected_building(ARMORY);
        } else if (index != WAGON_TRAIN) {
            if (!has_selected_building(LUMBER_MILL))
                ok = 0;
        }
        if (index == WAGON_TRAIN) {
            uint8_t nation = selected_nation();
            if (data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * UNIT_TYPE_COUNT + WAGON_TRAIN)) >=
                data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)))
                ok = 0;
        }
    }
    if (selected_colony_byte(COLONY_PRODUCING) == (uint8_t)item &&
        (data_byte((uint16_t)(UNITS + item * UNIT_SIZE + UNIT_TYPE)) != SOLDIER || !has_selected_building((uint16_t)index)))
        ok = 1;
    return ok;
}

/* Gives a colonist of the selected colony a job. The goods of its old job outside come back to
 * the colony (tools, 50 muskets or horses); a colonist going outside becomes a unit on the tile
 * (a pioneer with the tools in twenties, at most 100) and leaves the colony; a unit coming in
 * joins it (at most 32 colonists; Sieur de La Salle gives a stockade from 3, outside the job
 * menu), a unit outside changes type. The goods its new job takes are spent. Returns the
 * colonist's new number (uninitialised when it could not change: the stack word, below the
 * call's frame, is returned). */
NATIVE_FAR uint16_t selected_colony_set_colonist_job_native(int16_t colonist, int16_t job)
{
    uint16_t result = RW(SS, (uint16_t)(SP - 0x2c));
    uint16_t cargoes = stack_reserve(16);
    int16_t old_job = (int16_t)c_selected_colony_colonist_job(colonist);
    int16_t count = (int16_t)c_job_equipment_cargoes(cargoes, old_job);
    for (int16_t i = 0; i < count; i++) {
        int16_t unit = (int16_t)c_selected_colony_tile_colonist((uint16_t)(colonist - population()));
        int16_t cargo = (int16_t)data_word((uint16_t)(cargoes + i * 2));
        uint16_t amount = cargo == TOOLS ? data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS))
                          : cargo == FOOD ? 0
                                          : 50;
        set_data_word(goods_address(cargo), (uint16_t)(data_word(goods_address(cargo)) + amount));
    }
    uint8_t needed[CARGO_COUNT] = {0};
    int16_t tools = (int16_t)((int16_t)data_word(goods_address(TOOLS)) / 20 * 20);
    needed[TOOLS] = (uint8_t)(tools > 100 ? 100 : tools);
    needed[MUSKETS] = needed[HORSES] = 50;
    if (job != old_job)
        c_selected_colony_set_colonist_experience(colonist, 0);
    int16_t unit, joined;
    switch (c_selected_colony_job_change_kind(colonist, job)) {
    case 0:     /* a colonist of the colony to a job in it */
        set_data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist), (uint8_t)job);
        result = (uint16_t)colonist;
        break;
    case 1:     /* a unit outside to a job outside */
        unit = (int16_t)c_selected_colony_tile_colonist((uint16_t)(colonist - population()));
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE), (uint8_t)c_job_unit_type(job));
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS), ORDERS_NONE);
        if (job == HARDY_PIONEER)
            set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS), needed[TOOLS]);
        c_unit_use_up_moves(unit);
        result = (uint16_t)colonist;
        c_selected_colony_count_tile_units();
        break;
    case 2:     /* a colonist of the colony goes outside */
        unit = (int16_t)c_unit_create(c_job_unit_type(job), selected_nation(), selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
        if (unit < 0)
            break;
        c_unit_use_up_moves(unit);
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY),
                      (uint8_t)c_selected_colony_colonist_specialty(colonist));
        if (job == HARDY_PIONEER)
            set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS), needed[TOOLS]);
        c_selected_colony_remove_colonist(colonist);
        result = (uint16_t)population();
        c_selected_colony_count_tile_units();
        break;
    default:    /* a unit outside joins the colony */
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) >= 32)
            break;
        unit = (int16_t)c_selected_colony_tile_colonist((uint16_t)(colonist - population()));
        {
            uint16_t record = selected_colony();
            int32_t denominator = data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR)) + 100;
            set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR), (uint16_t)denominator);
            set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR + 2), (uint16_t)((uint32_t)denominator >> 16));
            joined = population();
            set_data_byte((uint16_t)(record + COLONY_POPULATION), (uint8_t)(joined + 1));
        }
        c_selected_colony_set_colonist_job(joined, job);
        c_selected_colony_set_colonist_specialty(joined, (uint16_t)(int16_t)(int8_t)data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY)));
        c_unit_delete(unit);
        result = (uint16_t)joined;
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) >= 3 && !data_word(COLONY_SCREEN_JOB_MENU_OPEN) &&
            c_nation_has_founding_father(selected_nation(), SIEUR_DE_LA_SALLE))
            c_selected_colony_set_building(STOCKADE, 1);
        c_selected_colony_count_tile_units();
        break;
    }
    count = (int16_t)c_job_equipment_cargoes(cargoes, job);
    for (int16_t i = 0; i < count; i++) {
        int16_t cargo = (int16_t)data_word((uint16_t)(cargoes + i * 2));
        uint16_t left = (uint16_t)(data_word(goods_address(cargo)) - needed[cargo]);
        set_data_word(goods_address(cargo), left & 0x8000 ? 0 : left);
    }
    stack_scratch_free(16);
    if (selected_colony_byte(COLONY_POPULATION) == 0)
        set_data_word(COLONY_SCREEN_DELETE_COLONY, 1);
    return result;
}
