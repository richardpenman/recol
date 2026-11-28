/* Colonies (segment 05eb): records of COLONY_SIZE bytes at COLONIES. Much of the game works on
 * the selected colony (colony_select). */
#include "game.h"
#include "lift.h"

static uint16_t colony_record(int16_t colony) { return (uint16_t)(COLONIES + colony * COLONY_SIZE); }

LIFTED_FAR(colony_select) /* void (int colony) */
{
    int16_t colony = (int16_t)arg_far(0);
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
    return_nothing();
}

LIFTED_FAR(colony_land_region) /* int (int colony) */
{
    uint16_t record = colony_record((int16_t)arg_far(0));
    AX = (uint16_t)land_region(data_byte((uint16_t)(record + COLONY_X)), data_byte((uint16_t)(record + COLONY_Y)));
}

/* The building's bit (not 0 or 1), 0 for "no building" (< 0). */
static uint16_t has_building(int16_t colony, int16_t building)
{
    if (building < 0)
        return 0;
    return data_byte((uint16_t)(colony_record(colony) + COLONY_BUILDINGS + (building >> 3))) & (1 << (building & 7));
}

LIFTED_FAR(colony_has_building) /* int (int colony, int building) */
{
    AX = has_building((int16_t)arg_far(0), (int16_t)arg_far(1));
}

LIFTED_FAR(current_colony_has_building) /* int (int building) */
{
    AX = has_building((int16_t)data_word(SELECTED_COLONY), (int16_t)arg_far(0));
}

/* The colony on the tile, or -1 (with a message if the map says there is one). */
LIFTED_FAR(colony_at) /* int (int x, int y) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t found = -1;
    if (is_inner_tile(x, y) && (int16_t)call_far_function(map_colony_nation, 2, (uint16_t)x, (uint16_t)y) >= 0) {
        for (int16_t colony = 0; found < 0 && colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            uint16_t record = colony_record(colony);
            if (data_byte((uint16_t)(record + COLONY_X)) == (uint8_t)x &&
                data_byte((uint16_t)(record + COLONY_Y)) == (uint8_t)y)
                found = colony;
        }
        if (found < 0) {
            BX = 0x350;     /* "COLONYFLAG" in GAME.TXT */
            call_far_function(message_show_game_text, 0);
        }
    }
    AX = (uint16_t)found;
}

/* The specialty, with "none" counted as a free colonist (the argument is changed in place). */
static int16_t specialty_or_free_colonist_argument(void)
{
    if ((int16_t)arg_far(0) == NO_SPECIALTY)
        set_arg_far(0, FREE_COLONIST);
    return (int16_t)arg_far(0);
}

LIFTED_FAR(specialty_or_free_colonist) /* int (int specialty) */
{
    AX = (uint16_t)specialty_or_free_colonist_argument();
}

static uint16_t job_field(uint16_t field)
{
    /* the original calls specialty_or_free_colonist, which changes its own copy of the argument */
    int16_t specialty = (int16_t)arg_far(0);
    if (specialty == NO_SPECIALTY)
        specialty = FREE_COLONIST;
    return data_word((uint16_t)(JOBS + specialty * JOB_SIZE + field));
}

LIFTED_FAR(job_name) /* int (int specialty): a string table index */
{
    AX = job_field(JOB_NAME);
}

LIFTED_FAR(expert_name) /* int (int specialty): a string table index */
{
    AX = job_field(JOB_EXPERT_NAME);
}

static uint16_t selected_colony(void) { return data_word(SELECTED_COLONY_RECORD); }

static int32_t data_long(uint16_t offset)
{
    return (int32_t)(data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16);
}

/* The selected colony's sons of liberty, in percent: 20 more with Simon Bolivar (for a human
 * player), at most 100. */
LIFTED_FAR(selected_colony_liberty_percent) /* int (void) */
{
    uint16_t record = selected_colony();
    int32_t numerator = data_long((uint16_t)(record + COLONY_LIBERTY_NUMERATOR));
    int32_t denominator = data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR));
    int16_t percent = denominator > 0 ? (int16_t)((int32_t)((uint32_t)numerator * 100u) / denominator) : 0;
    int nation = data_byte((uint16_t)(record + COLONY_NATION));
    if (call_far_function(nation_has_founding_father, 2, nation, SIMON_BOLIVAR) && nation < EUROPEAN_NATION_COUNT &&
        data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
        percent = (int16_t)(percent + 20);
    AX = (uint16_t)(percent > 100 ? 100 : percent);
}

/* Whether the selected colony's custom house sells the cargo: its bit, not 0 or 1. */
LIFTED_FAR(selected_colony_exports) /* int (int cargo) */
{
    int16_t cargo = (int16_t)arg_far(0);
    AX = data_byte((uint16_t)(selected_colony() + COLONY_CUSTOM_HOUSE_EXPORTS + (cargo >> 3))) & (1 << (cargo & 7));
}

LIFTED_FAR(selected_colony_set_export) /* void (int cargo, int export) */
{
    int16_t cargo = (int16_t)arg_far(0);
    uint16_t flags = (uint16_t)(selected_colony() + COLONY_CUSTOM_HOUSE_EXPORTS + (cargo >> 3));
    uint8_t bit = (uint8_t)(1 << (cargo & 7));
    set_data_byte(flags, arg_far(1) ? data_byte(flags) | bit : data_byte(flags) & (uint8_t)~bit);
    return_nothing();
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

LIFTED_FAR(selected_colony_building_level) /* int (int building) */
{
    AX = (uint16_t)building_level((int16_t)data_word(SELECTED_COLONY), (int16_t)arg_far(0));
    set_arg_far(0, 0xffff);
}

LIFTED_FAR(colony_building_level) /* int (int colony, int building) */
{
    AX = (uint16_t)building_level((int16_t)arg_far(0), (int16_t)arg_far(1));
    set_arg_far(1, 0xffff);
}

/* The building's highest level (left in the argument too). */
LIFTED_FAR(building_top_level) /* int (int building) */
{
    int16_t building = (int16_t)arg_far(0);
    while (next_level(building) >= 0)
        building = next_level(building);
    set_arg_far(0, (uint16_t)building);
    AX = (uint16_t)building;
}

/* The highest level the selected colony has, going up from the building without a gap; -1 if it
 * does not have this one. */
LIFTED_FAR(selected_colony_highest_level) /* int (int building) */
{
    int16_t highest = -1, colony = (int16_t)data_word(SELECTED_COLONY);
    for (int16_t building = (int16_t)arg_far(0); building >= 0; building = next_level(building)) {
        if (!has_building(colony, building))
            break;
        highest = building;
        set_arg_far(0, (uint16_t)next_level(building));
    }
    AX = (uint16_t)highest;
}

/* 2, plus the selected colony's upper town hall levels: 2 to 4. */
LIFTED_FAR(selected_colony_town_hall_level) /* int (void) */
{
    int16_t level = building_level((int16_t)data_word(SELECTED_COLONY), TOWN_HALL_2);
    AX = (uint16_t)((level > 2 ? 2 : level) + 2);
}

static int8_t unit_job_of(int16_t unit)
{
    int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
    return (int8_t)data_byte((uint16_t)(UNIT_TYPE_JOBS + type));
}

LIFTED_FAR(unit_can_join_colony) /* int (int unit) */
{
    AX = unit_job_of((int16_t)arg_far(0)) >= 0;
}

LIFTED_FAR(unit_job) /* int (int unit): the job of a unit standing in a colony, or -1 */
{
    AX = (uint16_t)(int16_t)unit_job_of((int16_t)arg_far(0));
}

LIFTED_FAR(job_unit_type) /* int (int job) */
{
    AX = (uint16_t)(int16_t)(int8_t)data_byte((uint16_t)(JOB_UNIT_TYPES + (int16_t)arg_far(0)));
}

static int16_t next_unit_on_tile(int16_t unit)
{
    AX = (uint16_t)unit;
    return (int16_t)call_far_function(unit_next_on_tile, 0);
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

LIFTED_FAR(selected_colony_tile_colonist) /* int (int n) */
{
    AX = (uint16_t)tile_colonist((int16_t)arg_far(0));
}

/* The colonist number of a unit standing on the selected colony's tile: they come after the
 * colonists working in it. -1 if it is not there. */
LIFTED_FAR(selected_colony_tile_colonist_number) /* int (int unit) */
{
    int16_t wanted = (int16_t)arg_far(0), count = -1, number = -1;
    for (int16_t unit = (int16_t)data_word(SELECTED_COLONY_TILE_UNITS); unit >= 0 && number < 0;
         unit = next_unit_on_tile(unit))
        if (unit_job_of(unit) >= 0) {
            count++;
            if (unit == wanted)
                number = (int16_t)((int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)) + count);
        }
    AX = (uint16_t)number;
}

/* The job of the selected colony's colonist: those working in it, then those on its tile. */
LIFTED_FAR(selected_colony_colonist_job) /* int (int colonist) */
{
    int16_t colonist = (int16_t)arg_far(0);
    int16_t population = (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION));
    if (colonist < population)
        AX = data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist));
    else
        AX = (uint16_t)(int16_t)unit_job_of(tile_colonist((int16_t)(colonist - population)));
}

LIFTED_FAR(selected_colony_colonist_specialty) /* int (int colonist) */
{
    int16_t colonist = (int16_t)arg_far(0);
    int16_t population = (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION));
    if (colonist < population)
        AX = data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist));
    else
        AX = (uint16_t)(int16_t)(int8_t)data_byte(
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

LIFTED_FAR(production_decode) /* int (int item, int *index): enum ProductionKind */
{
    int16_t index;
    AX = (uint16_t)production_kind((int16_t)arg_far(0), &index);
    if (arg_far(1))
        set_data_word(arg_far(1), (uint16_t)index);
}

LIFTED_FAR(production_name) /* char far *(int item) */
{
    int16_t index;
    uint16_t name;
    switch (production_kind((int16_t)arg_far(0), &index)) {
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
    uint16_t offset = call_far_function(string_table_entry_far, 1, name);
    return_long((uint32_t)DX << 16 | offset);
}

/* The hammers a production number costs (*tools, when not NULL, gets the tools): a building's
 * from its record; a unit's from its type (32 hammers per point, at least 40, never 40 to 51). */
LIFTED_FAR(production_cost) /* int (int item, int *tools) */
{
    int16_t index, hammers = 0, tools = 0;
    switch (production_kind((int16_t)arg_far(0), &index)) {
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
    if (arg_far(1))
        set_data_word(arg_far(1), (uint16_t)tools);
    AX = (uint16_t)hammers;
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

LIFTED_FAR(colony_tile_number) /* int (int dx_plus_2, int dy_plus_2) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1);
    set_arg_far(0, (uint16_t)(dx - 2));         /* (the original changes its arguments) */
    set_arg_far(1, (uint16_t)(dy - 2));
    AX = (uint16_t)tile_number(dx, dy);
}

/* The colonist working the tile around the selected colony, or -1. */
LIFTED_FAR(selected_colony_tile_worker) /* char (int dx_plus_2, int dy_plus_2) */
{
    int16_t tile = tile_number((int16_t)arg_far(0), (int16_t)arg_far(1));
    return_byte(tile < 0 ? 0xff : data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile)));
}

static int16_t population(void) { return (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)); }
static uint8_t colonist_job(int16_t colonist) { return data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist)); }
static uint8_t colonist_specialty(int16_t colonist)
{
    return data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist));
}

LIFTED_FAR(selected_colony_count_job) /* int (int job) */
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_job(colonist) == arg_far(0)));
    AX = (uint16_t)count;
}

LIFTED_FAR(selected_colony_count_specialty) /* int (int specialty) */
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_specialty(colonist) == arg_far(0)));
    AX = (uint16_t)count;
}

/* The experts working at their own job (a specialty below 19 that is the colonist's job). */
LIFTED_FAR(selected_colony_count_experts_at_their_job) /* int (void) */
{
    int16_t count = 0;
    for (int16_t colonist = 0; colonist < population(); colonist++)
        count = (int16_t)(count + (colonist_specialty(colonist) < FREE_COLONIST &&
                                   colonist_specialty(colonist) == colonist_job(colonist)));
    AX = (uint16_t)count;
}

/* The n-th colonist (from 0) doing the job, or -1. */
LIFTED_FAR(selected_colony_nth_colonist_with_job) /* int (int job, int n) */
{
    int16_t found = -1, count = -1;
    for (int16_t colonist = 0; found < 0 && colonist < population(); colonist++)
        if (colonist_job(colonist) == (uint8_t)arg_far(0) && ++count == (int16_t)arg_far(1))
            found = colonist;
    AX = (uint16_t)found;
}

LIFTED_FAR(building_job) /* int (int building): the job done in it, or -1 */
{
    AX = (uint16_t)(int16_t)(int8_t)data_byte((uint16_t)(BUILDING_JOBS + (int16_t)arg_far(0)));
}

/* The building's first level (left in the argument too); -1 stays -1. */
LIFTED_FAR(building_base_level) /* int (int building) */
{
    int16_t building = (int16_t)arg_far(0);
    if (building >= 0)
        for (int8_t previous; (previous = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE +
                                                                       BUILDING_PREVIOUS_LEVEL))) >= 0;)
            building = previous;
    set_arg_far(0, (uint16_t)building);
    AX = (uint16_t)building;
}

LIFTED_FAR(job_building) /* int (int job): the building it is done in, or -1 */
{
    int16_t job = (int16_t)arg_far(0);
    AX = job < FREE_COLONIST ? (uint16_t)(int16_t)(int8_t)data_byte((uint16_t)(JOB_BUILDINGS + job)) : 0xffff;
}

/* The goods the selected colony can keep: 100, and 100 more per storage level. */
LIFTED_FAR(selected_colony_storage_capacity) /* int (void) */
{
    uint8_t level = data_byte((uint16_t)(selected_colony() + COLONY_STORAGE_LEVEL));
    AX = level ? (uint16_t)((level + 1) * 100) : 100;
}

/* Whether the selected colony's stock and production of the goods exceed their demand. */
LIFTED_FAR(selected_colony_meets_demand) /* int (int cargo) */
{
    int16_t cargo = (int16_t)arg_far(0);
    int16_t stock = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2));
    AX = (int16_t)(stock + (int16_t)data_word((uint16_t)(PRODUCTION + cargo * 2))) >
         (int16_t)data_word((uint16_t)(DEMAND + cargo * 2));
}

LIFTED_FAR(selected_colony_colonist_experience) /* int (int colonist): 0 to 15 */
{
    int16_t colonist = (int16_t)arg_far(0);
    if (colonist >= population()) {
        AX = 0;
        return;
    }
    uint8_t pair = data_byte((uint16_t)(selected_colony() + COLONY_EXPERIENCE + (colonist >> 1)));
    AX = (colonist & 1 ? pair >> 4 : pair) & 0x0f;
}

/* (The value is kept at most 15, in the argument, as the original does.) */
LIFTED_FAR(selected_colony_set_colonist_experience) /* void (int colonist, int experience) */
{
    int16_t colonist = (int16_t)arg_far(0);
    if (colonist >= population()) {
        AX = (uint16_t)population();
        return_nothing();
        return;
    }
    int16_t value = (int16_t)arg_far(1);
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
    return_nothing();
}

/* 0 below 4, 1 from 4, 2 from 8, 3 at 15. */
LIFTED_FAR(selected_colony_colonist_experience_level) /* int (int colonist) */
{
    int16_t colonist = (int16_t)arg_far(0), experience = 0;
    if (colonist < population()) {
        uint8_t pair = data_byte((uint16_t)(selected_colony() + COLONY_EXPERIENCE + (colonist >> 1)));
        experience = (colonist & 1 ? pair >> 4 : pair) & 0x0f;
    }
    AX = experience >= 15 ? 3 : experience >= 8 ? 2 : experience >= 4 ? 1 : 0;
}

static int8_t tile_worker(int16_t dx_plus_2, int16_t dy_plus_2)
{
    int16_t tile = tile_number(dx_plus_2, dy_plus_2);
    return tile < 0 ? -1 : (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile));
}

/* The tile (offset plus 2) the colonist works: the last one found, in *dx_plus_2 and *dy_plus_2.
 * Returns whether there is one. */
LIFTED_FAR(selected_colony_colonist_tile) /* int (int colonist, int *dx_plus_2, int *dy_plus_2) */
{
    int found = 0;
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++)
            if ((uint8_t)tile_worker(dx, dy) == (uint8_t)arg_far(0)) {
                set_data_word(arg_far(1), (uint16_t)dx);
                set_data_word(arg_far(2), (uint16_t)dy);
                found = 1;
            }
    AX = (uint16_t)found;
}

/* Takes the colonist off the tile it works. */
LIFTED_FAR(selected_colony_free_colonist_tile) /* void (int colonist) */
{
    uint16_t colonist = arg_far(0);
    SP = (uint16_t)(SP - 4);        /* the tile's offset, on the stack as in the original */
    uint16_t dx = SP, dy = (uint16_t)(SP + 2);
    if (call_far_function(selected_colony_colonist_tile, 3, colonist, dx, dy))
        call_far_function(selected_colony_set_tile_worker, 3, data_word(dx), data_word(dy), 0xffff);
    SP = (uint16_t)(SP + 4);
    return_nothing();
}

/* The job of the colonist working the tile (its specialty in *specialty), or -1. */
LIFTED_FAR(selected_colony_tile_worker_job) /* int (int dx_plus_2, int dy_plus_2, int *specialty) */
{
    int8_t worker = tile_worker((int16_t)arg_far(0), (int16_t)arg_far(1));
    if (worker < 0) {
        AX = 0xffff;
        return;
    }
    AX = call_far_function(selected_colony_colonist_job, 1, (uint16_t)(int16_t)worker);
    uint16_t job = AX;
    set_data_word(arg_far(2), call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)(int16_t)worker));
    AX = job;
}

/* The map position of a tile around the selected colony; the original adds it to its arguments. */
static void tile_position(int16_t *x, int16_t *y)
{
    uint16_t record = selected_colony();
    *x = (int16_t)((int16_t)arg_far(0) + data_byte((uint16_t)(record + COLONY_X)) - 2);
    *y = (int16_t)((int16_t)arg_far(1) + data_byte((uint16_t)(record + COLONY_Y)) - 2);
    set_arg_far(0, (uint16_t)*x);
    set_arg_far(1, (uint16_t)*y);
}

LIFTED_FAR(selected_colony_tile_worked) /* int (int dx_plus_2, int dy_plus_2) */
{
    if (tile_number((int16_t)arg_far(0), (int16_t)arg_far(1)) < 0) {
        AX = 0;
        return;
    }
    int16_t x, y;
    tile_position(&x, &y);
    AX = call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & 0x10;
}

LIFTED_FAR(selected_colony_set_tile_worked) /* void (int dx_plus_2, int dy_plus_2, int worked) */
{
    if (tile_number((int16_t)arg_far(0), (int16_t)arg_far(1)) < 0) {
        AX = 0xffff;
        return_nothing();
        return;
    }
    int16_t x, y;
    tile_position(&x, &y);
    call_far_function(map_set_flags, 4, (uint16_t)x, (uint16_t)y, 0x10, arg_far(2));
    return_nothing();
}

/* The n-th unit (from 0) with cargo holds on the selected colony's tile, or -1. */
LIFTED_FAR(selected_colony_nth_carrier) /* int (int n) */
{
    int16_t found = -1, count = -1;
    uint16_t record = selected_colony();
    AX = data_byte((uint16_t)(record + COLONY_X));
    DX = data_byte((uint16_t)(record + COLONY_Y));
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) &&
            ++count == (int16_t)arg_far(0))
            found = unit;
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    AX = (uint16_t)found;
}

/* A special resource's bonus to the job working its tile (enum Resource, the order of @JOB):
 * -1 for the prime crops' planters (probably doubled). */
LIFTED_FAR(resource_production_bonus) /* int (int resource, int job) */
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
    int16_t resource = (int16_t)arg_far(0), job = (int16_t)arg_far(1), bonus = 0;
    for (unsigned i = 0; i < sizeof bonuses / sizeof *bonuses; i++)
        if (bonuses[i].resource == resource && bonuses[i].job == job)
            bonus = bonuses[i].bonus;
    AX = (uint16_t)bonus;
}
