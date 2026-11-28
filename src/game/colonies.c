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

/* ---- the tiles and units around the selected colony ---- */

static uint8_t colony_byte(int16_t colony, uint16_t field) { return data_byte((uint16_t)(colony_record(colony) + field)); }
static uint8_t selected_byte(uint16_t field) { return data_byte((uint16_t)(selected_colony() + field)); }
static uint8_t unit_type_of(int16_t unit) { return data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE)); }
static uint8_t unit_type_byte(int16_t unit, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + unit_type_of(unit) * UNIT_TYPE_SIZE + field));
}

static int16_t stack_at(int16_t x, int16_t y)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    return (int16_t)call_far_function(unit_stack_at, 0);
}

static int16_t abs16(int16_t value) { return value > 0 ? value : (int16_t)-value; }

/* Whether a water tile is next to the tile (an inner one); the one of the smallest region number
 * (0 counted as 16; the first of them) is left at WATER_NEIGHBOUR_X/Y. */
LIFTED_FAR(tile_next_to_water) /* int (int x, int y) */
{
    int16_t best = -1, found = 0;
    for (int direction = 0; direction < DIRECTION_COUNT; direction++) {
        int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + arg_far(0));
        int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + arg_far(1));
        if (!call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y) ||
            !call_far_function(map_is_water, 2, (uint16_t)x, (uint16_t)y))
            continue;
        found = 1;
        int16_t region = (uint8_t)call_far_function(map_region, 2, (uint16_t)x, (uint16_t)y);
        if (region == 0)
            region = 16;
        if (best < 0 || region < best) {
            best = region;
            set_data_word(WATER_NEIGHBOUR_X, (uint16_t)x);
            set_data_word(WATER_NEIGHBOUR_Y, (uint16_t)y);
        }
    }
    AX = (uint16_t)found;
}

/* The colony nearest to the tile (the last of the nearest), of the nation (-1: any) and in the
 * land region (-1: any; -2: the tile's, coastal colonies only; the argument is changed to the
 * region), or -1. It becomes the selected colony; the distance is left at NEAREST_DISTANCE. */
LIFTED_FAR(colony_find_nearest) /* int (int x, int y, int nation, int region) */
{
    int16_t nearest = -1, distance = 9999;
    int coastal = 0;
    if ((int16_t)arg_far(3) == -2) {
        coastal = 1;
        set_arg_far(3, call_far_function(map_land_region, 2, arg_far(0), arg_far(1)));
    }
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        if ((int16_t)arg_far(2) >= 0 && colony_byte(colony, COLONY_NATION) != (uint8_t)arg_far(2))
            continue;
        if ((int16_t)arg_far(3) >= 0 &&
            call_far_function(map_land_region, 2, colony_byte(colony, COLONY_X), colony_byte(colony, COLONY_Y)) !=
                arg_far(3))
            continue;
        if (coastal && !(colony_byte(colony, COLONY_FLAGS) & COLONY_FLAG_COASTAL))
            continue;
        int16_t d = (int16_t)call_far_function(map_distance, 2, (uint16_t)(arg_far(0) - colony_byte(colony, COLONY_X)),
                                               (uint16_t)(arg_far(1) - colony_byte(colony, COLONY_Y)));
        if (d <= distance) {
            nearest = colony;
            distance = d;
        }
    }
    set_data_word(NEAREST_DISTANCE, (uint16_t)distance);
    call_far_function(colony_select, 1, (uint16_t)nearest);
    AX = (uint16_t)nearest;
}

/* Whether the tile is the selected colony's or one of the tiles around it it covers (as many of
 * COLONY_TILE_DX/DY as TOWN_HALL_TILE_COUNTS gives for its town hall). */
LIFTED_FAR(selected_colony_covers_tile) /* int (int x, int y) */
{
    int covered = 0;
    if (call_far_function(map_is_inner_tile, 2, arg_far(0), arg_far(1))) {
        uint16_t level = call_far_function(selected_colony_town_hall_level, 0);
        int16_t count = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
        uint8_t x = selected_byte(COLONY_X), y = selected_byte(COLONY_Y);
        if (x == (uint8_t)arg_far(0) && y == (uint8_t)arg_far(1))
            covered = 1;
        for (int16_t tile = 0; !covered && tile < count; tile++)
            if ((uint8_t)(data_byte((uint16_t)(COLONY_TILE_DX + tile)) + x) == (uint8_t)arg_far(0) &&
                (uint8_t)(data_byte((uint16_t)(COLONY_TILE_DY + tile)) + y) == (uint8_t)arg_far(1))
                covered = 1;
    }
    AX = (uint16_t)covered;
}

/* Counts the units on the selected colony's tile: SELECTED_COLONY_TILE_COLONISTS (at most 50),
 * _UNIT_COUNT and _NON_CARRIERS; SELECTED_COLONY_TILE_UNITS the first. */
LIFTED_FAR(selected_colony_count_tile_units) /* void (void) */
{
    int16_t colonists = 0, units = 0, non_carriers = 0;
    int16_t first = stack_at(selected_byte(COLONY_X), selected_byte(COLONY_Y));
    set_data_word(SELECTED_COLONY_TILE_UNITS, (uint16_t)first);
    for (int16_t unit = first; unit >= 0; unit = next_unit_on_tile(unit)) {
        if (call_far_function(unit_can_join_colony, 1, (uint16_t)unit))
            colonists++;
        if (!unit_type_byte(unit, UNIT_TYPE_CARGO))
            non_carriers++;
        units++;
    }
    if (colonists > 50)
        colonists = 50;
    set_data_word(SELECTED_COLONY_TILE_COLONISTS, (uint16_t)colonists);
    set_data_word(SELECTED_COLONY_TILE_UNIT_COUNT, (uint16_t)units);
    set_data_word(SELECTED_COLONY_TILE_NON_CARRIERS, (uint16_t)non_carriers);
    AX = (uint16_t)colonists;
    if (non_carriers) {
        AX = (uint16_t)non_carriers;
        if ((int16_t)data_word(COLONY_SCREEN_SELECTED_UNIT) >= non_carriers)
            set_data_word(COLONY_SCREEN_SELECTED_UNIT, 0);
    }
    return_nothing();
}

/* The units with cargo holds on the selected colony's tile. */
LIFTED_FAR(selected_colony_count_carriers) /* int (void) */
{
    int16_t count = 0;
    for (int16_t unit = stack_at(selected_byte(COLONY_X), selected_byte(COLONY_Y)); unit >= 0;
         unit = next_unit_on_tile(unit))
        if (unit_type_byte(unit, UNIT_TYPE_CARGO))
            count++;
    AX = (uint16_t)count;
}

/* What can be done with a tile around the selected colony (offset plus 2): the bits of enum
 * TileReach. Units of other European nations on it that are fortified (or fortifying; land units
 * with an attack, or a human player's pioneers) are marked seen by the colony's nation. */
LIFTED_FAR(selected_colony_tile_in_reach) /* int (int dx_plus_2, int dy_plus_2) */
{
    uint16_t record = selected_colony();
    int16_t dx = (int16_t)(arg_far(0) - 2), dy = (int16_t)(arg_far(1) - 2);
    int16_t x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + dx);
    int16_t y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + dy);
    int16_t distance_x = abs16(dx), distance_y = abs16(dy);
    uint16_t reach = 0;
    if (!call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y) ||
        !call_far_function(map_offset_within_radius, 3, (uint16_t)distance_x, (uint16_t)distance_y,
                           call_far_function(selected_colony_town_hall_level, 0))) {
        AX = REACH_OUT_OF_REACH;
        return;
    }
    uint8_t nation = data_byte((uint16_t)(record + COLONY_NATION));
    if (nation < EUROPEAN_NATION_COUNT &&
        !((0x10 << nation) & (uint8_t)call_far_function(map_visibility, 2, (uint16_t)x, (uint16_t)y))) {
        AX = REACH_OUT_OF_REACH;
        return;
    }
    int16_t occupant = (int16_t)call_far_function(map_unit_nation, 2, (uint16_t)x, (uint16_t)y);
    if (occupant >= 0 && occupant != nation && !call_far_function(map_is_water, 2, (uint16_t)x, (uint16_t)y) &&
        occupant < EUROPEAN_NATION_COUNT) {
        for (int16_t unit = stack_at(x, y); unit >= 0; unit = next_unit_on_tile(unit)) {
            uint16_t unit_record = (uint16_t)(UNITS + unit * UNIT_SIZE);
            int counts = unit_type_byte(unit, UNIT_TYPE_ATTACK) > 1;
            if (!counts && unit_type_of(unit) == PIONEER) {
                uint8_t owner = data_byte((uint16_t)(unit_record + UNIT_NATION)) & 0x0f;
                counts = owner < EUROPEAN_NATION_COUNT &&
                         data_byte((uint16_t)(PLAYERS + owner * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
            }
            uint8_t orders = data_byte((uint16_t)(unit_record + UNIT_ORDERS));
            if (counts && (orders == ORDERS_FORTIFY || orders == ORDERS_FORTIFIED)) {
                reach |= REACH_FORTIFIED_FOREIGNERS;
                call_far_function(unit_set_seen_by, 2, (uint16_t)unit, data_byte((uint16_t)(selected_colony() + COLONY_NATION)));
            }
        }
    }
    if (call_far_function(map_has_rumour, 2, (uint16_t)x, (uint16_t)y))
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
        int16_t tile = (int16_t)call_far_function(
            colony_tile_number, 2,
            (uint16_t)(data_byte((uint16_t)(record + COLONY_X)) - colony_x + arg_far(0)),
            (uint16_t)(data_byte((uint16_t)(record + COLONY_Y)) - colony_y + arg_far(1)));
        if (tile >= 0 && (int8_t)colony_byte(colony, (uint16_t)(COLONY_TILE_WORKERS + tile)) >= 0)
            reach |= REACH_WORKED_BY_OTHER_COLONY;
    }
    if (distance_x == 0 && distance_y == 0)
        reach |= REACH_COLONY_TILE;
    AX = reach;
}

/* Fills SELECTED_COLONY_TILE_REACH, once per colony_select. */
LIFTED_FAR(selected_colony_cache_tiles_in_reach) /* void (void) */
{
    return_nothing();
    if (data_byte(SELECTED_COLONY_REACH_CACHED))
        return;
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++)
            set_data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + dx * 5 + dy),
                          (uint8_t)call_far_function(selected_colony_tile_in_reach, 2, (uint16_t)dx, (uint16_t)dy));
    set_data_byte(SELECTED_COLONY_REACH_CACHED, 1);
}

/* Takes the colonists off the tiles that cannot be worked (SELECTED_COLONY_TILE_REACH). */
LIFTED_FAR(selected_colony_release_blocked_tiles) /* void (void) */
{
    return_nothing();
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            AX = (uint16_t)dx;
            if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + dx * 5 + dy)))
                call_far_function(selected_colony_set_tile_worker, 3, (uint16_t)dx, (uint16_t)dy, 0xffff);
        }
}

/* Puts the colonists with an outdoor job (below 9) and no tile on their best tile; those for whom
 * there is none get job 13 (selected_colony_set_colonist_job). */
LIFTED_FAR(selected_colony_place_field_workers) /* void (void) */
{
    uint8_t placed[128] = {0};
    return_nothing();
    for (int8_t tile = 0; tile < COLONY_TILES; tile++) {
        int8_t worker = (int8_t)selected_byte((uint16_t)(COLONY_TILE_WORKERS + tile));
        if (worker >= 0)
            placed[worker] = 1;
    }
    for (int16_t colonist = 0; colonist < population(); colonist++) {
        if (placed[colonist] || (int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)colonist) >= 9)
            continue;
        if (call_far_function(selected_colony_place_colonist_on_best_tile, 2, (uint16_t)colonist, 0xffff))
            call_far_function(selected_colony_set_colonist_job, 2, (uint16_t)colonist, 13);
        else
            placed[colonist] = 1;
    }
}

/* After a change around the selected colony: the reach of its tiles, the colonists placed, its
 * carriers counted. */
LIFTED_FAR(selected_colony_check_tiles) /* void (void) */
{
    call_far_function(selected_colony_cache_tiles_in_reach, 0);
    call_far_function(selected_colony_release_blocked_tiles, 0);
    call_far_function(selected_colony_place_field_workers, 0);
    set_data_word(SELECTED_COLONY_CARRIER_COUNT, call_far_function(selected_colony_count_carriers, 0));
    AX = 0;
    set_data_word(COLONY_SCREEN_SELECTED_SHIP, 0);
    set_data_word(COLONY_SCREEN_SHIP_CURSOR, 0);
}

LIFTED_FAR(selected_colony_recompute) /* void (void) */
{
    call_far_function(selected_colony_count_tile_units, 0);
    call_far_function(selected_colony_compute_production, 0);
}

LIFTED_FAR(selected_colony_update) /* void (void) */
{
    call_far_function(selected_colony_check_tiles, 0);
    call_far_function(selected_colony_recompute, 0);
}

/* ---- the selected colony's colonists ---- */

/* Adds or removes a building. */
LIFTED_FAR(selected_colony_set_building) /* void (int building, int built) */
{
    int16_t building = (int16_t)arg_far(0);
    uint16_t mask = (uint16_t)(1 << (building & 7));
    uint16_t address = (uint16_t)(selected_colony() + COLONY_BUILDINGS + (building >> 3));
    if (arg_far(1)) {
        set_data_byte(address, (uint8_t)(data_byte(address) | mask));
        AX = mask;
    } else {
        set_data_byte(address, (uint8_t)(data_byte(address) & ~mask));
        AX = (uint8_t)~mask;
    }
}

/* Sets a colonist's specialty (a veteran dragoon is a veteran soldier: the argument is changed):
 * those working in the colony in its record, those on its tile in the unit. */
LIFTED_FAR(selected_colony_set_colonist_specialty) /* void (int colonist, int specialty) */
{
    if (arg_far(1) == VETERAN_DRAGOON)
        set_arg_far(1, VETERAN_SOLDIER);
    int16_t colonist = (int16_t)arg_far(0), people = population();
    uint8_t specialty = (uint8_t)arg_far(1);
    if (people > colonist) {
        set_data_byte((uint16_t)(selected_colony() + COLONY_SPECIALTIES + colonist), specialty);
        AX = (uint16_t)((people < 0 ? 0xff00 : 0) | specialty);
    } else {
        int16_t unit = (int16_t)call_far_function(selected_colony_tile_colonist, 1, (uint16_t)(colonist - people));
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY), specialty);
        AX = (uint16_t)((unit & 0xff00) | specialty);
    }
}

/* Takes a colonist out of the colony's list: the later ones move down a place, with their jobs,
 * specialties, experience and tiles; its tile is freed. */
LIFTED_FAR(selected_colony_remove_colonist) /* void (int colonist) */
{
    int16_t colonist = (int16_t)arg_far(0);
    for (int16_t moved = colonist; population() - 1 > moved; moved++) {
        uint16_t record = (uint16_t)(selected_colony() + moved);
        set_data_byte((uint16_t)(record + COLONY_JOBS), data_byte((uint16_t)(record + COLONY_JOBS + 1)));
        set_data_byte((uint16_t)(record + COLONY_SPECIALTIES), data_byte((uint16_t)(record + COLONY_SPECIALTIES + 1)));
        uint16_t experience = call_far_function(selected_colony_colonist_experience, 1, (uint16_t)(moved + 1));
        call_far_function(selected_colony_set_colonist_experience, 2, (uint16_t)moved, experience);
    }
    uint16_t last = (uint16_t)(population() - 1);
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
    AX = (uint16_t)((last & 0xff00) | (uint8_t)colonist);
    return_nothing();
}

/* How a colonist's job change is counted: 0 a colonist of the colony to a job in it, 2 to one
 * outside (19 and up), 1 a unit outside to one outside, 3 to one in it. */
LIFTED_FAR(selected_colony_job_change_kind) /* int (int colonist, int job) */
{
    int inside = population() > (int16_t)arg_far(0), outdoor = (int16_t)arg_far(1) >= 19;
    AX = inside ? (outdoor ? 2 : 0) : (outdoor ? 1 : 3);
}

/* The colonists working in the building: those doing its job, or for a building without a job
 * level (base level 0) minus the units on the colony's tile that could join it. */
LIFTED_FAR(selected_colony_building_workers) /* int (int building) */
{
    int16_t count = 0;
    if (!call_far_function(building_base_level, 1, arg_far(0))) {
        for (int16_t unit = (int16_t)data_word(SELECTED_COLONY_TILE_UNITS); unit >= 0; unit = next_unit_on_tile(unit))
            if (call_far_function(unit_can_join_colony, 1, (uint16_t)unit))
                count++;
        AX = (uint16_t)-count;
        return;
    }
    int16_t job = (int16_t)call_far_function(building_job, 1, arg_far(0));
    if (job >= 0)
        count = (int16_t)call_far_function(selected_colony_count_job, 1, (uint16_t)job);
    AX = (uint16_t)count;
}

/* The icon of a colonist: its specialty's in the colony (a free colonist's for none), outside
 * by its job: the expert's or the plain unit's, a continental unit's own. The colonist argument
 * of a soldier or dragoon outside becomes its unit. */
LIFTED_FAR(selected_colony_colonist_icon) /* int (int colonist) */
{
    int16_t job = (int16_t)call_far_function(selected_colony_colonist_job, 1, arg_far(0));
    int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, arg_far(0));
    if (job <= 19) {
        AX = (uint16_t)(specialty == NO_SPECIALTY ? FREE_COLONIST : specialty);
        AX = call_far_function(specialty_icon, 0);
        return;
    }
    int expert = specialty == job || (specialty == VETERAN_SOLDIER && job == VETERAN_DRAGOON);
    uint16_t icon = (uint16_t)(job + (expert ? 0x52 : 0x36));
    if (job == VETERAN_SOLDIER || job == VETERAN_DRAGOON) {
        int16_t unit = (int16_t)call_far_function(selected_colony_tile_colonist, 1,
                                                  (uint16_t)((int16_t)arg_far(0) - population()));
        set_arg_far(0, (uint16_t)unit);
        if (unit_type_of(unit) == CONTINENTAL_ARMY || unit_type_of(unit) == CONTINENTAL_CAVALRY)
            icon = unit_type_byte(unit, UNIT_TYPE_ICON);
    }
    AX = icon;
}

/* The goods a specialty outside the colony takes with it (pioneers tools, soldiers muskets,
 * scouts horses, dragoons both), in the array; returns their number. */
LIFTED_FAR(job_equipment_cargoes) /* int (int *cargoes, int specialty) */
{
    uint16_t cargoes = arg_far(0);
    int16_t count = 0;
    switch ((int16_t)arg_far(1)) {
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
    AX = (uint16_t)count;
}

/* Seeds the random numbers for the selected colony: from its position and WORLD_RANDOM_SEED. */
LIFTED_FAR(selected_colony_seed_random) /* (void) */
{
    call_far_function(random_reseed, 1, data_word(RANDOM_RESEED_VALUE));
    uint16_t record = selected_colony();
    int32_t seed = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) << 8);
    seed += data_byte((uint16_t)(record + COLONY_X));
    seed += data_long(WORLD_RANDOM_SEED);
    call_far_function(random_seed, 2, (uint16_t)seed, (uint16_t)((uint32_t)seed >> 16));
}

/* The food a colony needs for a new colonist: 200; *row gets 20 and *icons (ICONS.SS's ... + 1)
 * * 20 - 1, at most 118 (the colony screen's food row, judging by the numbers). */
LIFTED_FAR(colony_food_for_new_colonist) /* int (int *icons, int *row) */
{
    if (arg_far(1))
        set_data_word(arg_far(1), 20);
    if (arg_far(0)) {
        FarPointer sprites = data_far_pointer(ICON_SPRITES);
        int16_t count = (int16_t)(far_byte(sprites, 0x152) | far_byte(sprites, 0x153) << 8);
        int32_t product = (int32_t)(int16_t)(count + 1) * 20;
        int16_t value = (int16_t)((int16_t)product - 1);
        DX = (uint16_t)((uint32_t)product >> 16);
        if (value > 0x76)
            value = 0x76;
        set_data_word(arg_far(0), (uint16_t)value);
    }
    AX = 200;
}

/* ---- the selected colony's goods ---- */

static int16_t production_of(int16_t cargo) { return (int16_t)data_word((uint16_t)(PRODUCTION + cargo * 2)); }

/* What the colony makes of the goods less what it uses, less the raw goods missing for it (their
 * DEMAND_BEYOND_STOCK, in *missing_raw when not NULL). */
LIFTED_FAR(colony_net_production) /* int (int cargo, int *missing_raw) */
{
    int16_t cargo = (int16_t)arg_far(0);
    int16_t net = (int16_t)(production_of(cargo) - (int16_t)data_word((uint16_t)(DEMAND + cargo * 2)));
    int8_t raw = (int8_t)data_byte((uint16_t)(CARGO_MADE_FROM + cargo));
    if (raw >= 0) {
        uint16_t missing = data_word((uint16_t)(DEMAND_BEYOND_STOCK + raw * 2));
        net = (int16_t)(net - missing);
        if (arg_far(1))
            set_data_word(arg_far(1), missing);
    }
    AX = (uint16_t)net;
}

/* Records what the colony uses of the goods, with what is beyond its production and its stock. */
LIFTED_FAR(colony_set_demand) /* void (int cargo, int produced, int used, int stored) */
{
    int16_t cargo = (int16_t)arg_far(0), produced = (int16_t)arg_far(1), used = (int16_t)arg_far(2);
    int16_t stored = (int16_t)arg_far(3);
    set_data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + cargo * 2), 0);
    set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2), 0);
    set_data_word((uint16_t)(DEMAND + cargo * 2), (uint16_t)used);
    if (used > produced)
        set_data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + cargo * 2), (uint16_t)(used - produced));
    AX = (uint16_t)(stored + produced);
    if ((int16_t)AX < used) {
        AX = (uint16_t)(used - stored - produced);
        set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2), AX);
    }
    return_nothing();
}

/* colony_set_demand for the selected colony (tools: less the ore missing for them). */
LIFTED_FAR(selected_colony_set_demand) /* void (int cargo, int used) */
{
    int16_t cargo = (int16_t)arg_far(0), produced = production_of(cargo);
    if (cargo == TOOLS && data_word((uint16_t)(DEMAND_BEYOND_STOCK + ORE * 2)))
        produced = (int16_t)(produced - (int16_t)data_word((uint16_t)(DEMAND_BEYOND_STOCK + ORE * 2)));
    call_far_function(colony_set_demand, 4, (uint16_t)cargo, (uint16_t)produced, arg_far(1),
                      data_word((uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2)));
    return_nothing();
}

/* The raw goods a manufacturing job uses: what it makes, two thirds of it in a factory (level 3);
 * what is missing is then counted at full rate (a half more, or the full amount). */
LIFTED_FAR(selected_colony_set_manufacturing_demand) /* void (int raw_cargo, int job) */
{
    int16_t cargo = (int16_t)arg_far(0), made = production_of((int16_t)arg_far(1)), used = made;
    uint16_t building = call_far_function(job_building, 1, arg_far(1));
    if ((int16_t)call_far_function(selected_colony_building_level, 1, building) > 2)
        used = (int16_t)((int16_t)(used * 2) / 3);
    call_far_function(selected_colony_set_demand, 2, (uint16_t)cargo, (uint16_t)used);
    uint16_t missing = (uint16_t)(DEMAND_BEYOND_STOCK + cargo * 2);
    if (data_word(missing) && made != used) {
        if ((int16_t)data_word(missing) == used)
            AX = (uint16_t)made;
        else
            AX = (uint16_t)((int16_t)((int16_t)data_word(missing) * 3) / 2);
        set_data_word(missing, AX);
    } else if (data_word(missing)) {
        AX = (uint16_t)used;
    }
    return_nothing();
}

/* Loads goods of the selected colony onto the unit (at most 100 and `amount`; the amount is left
 * at HOLD_AMOUNT); the unit loses its orders unless it is on a trade route. Returns nothing (the
 * original returns an uninitialised local: its stack word, kept here). */
LIFTED_FAR(selected_colony_load_unit) /* int (int unit, int cargo, int amount) */
{
    uint16_t garbage = RW(SS, (uint16_t)(SP - 4));
    int16_t unit = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1);
    uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2);
    int16_t amount = (int16_t)data_word(goods);
    if (amount > 100)
        amount = 100;
    if (amount > (int16_t)arg_far(2))
        amount = (int16_t)arg_far(2);
    set_data_word(HOLD_AMOUNT, (uint16_t)amount);
    set_data_word(goods, (uint16_t)(data_word(goods) - amount));
    call_far_function(unit_load_cargo, 3, (uint16_t)unit, (uint16_t)cargo, data_word(HOLD_AMOUNT));
    uint16_t orders = (uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS);
    if (data_byte(orders) != ORDERS_TRADE_ROUTE)
        set_data_byte(orders, ORDERS_NONE);
    AX = garbage;
}

/* Unloads a hold of the unit into the selected colony's goods. (Its result is an uninitialised
 * local, as selected_colony_load_unit's.) */
LIFTED_FAR(selected_colony_unload_unit_hold) /* int (int unit, int hold) */
{
    uint16_t garbage = RW(SS, (uint16_t)(SP - 4));
    int16_t cargo = (int16_t)call_far_function(unit_unload_hold, 2, arg_far(0), arg_far(1));
    if (cargo >= 0) {
        uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2);
        set_data_word(goods, (uint16_t)(data_word(goods) + data_word(HOLD_AMOUNT)));
    }
    AX = garbage;
}

/* ---- what the selected colony can build ---- */

/* The production numbers (-1 for nothing, to 48) selected_colony_can_build accepts. */
LIFTED_FAR(selected_colony_count_buildable) /* int (void) */
{
    int16_t count = 0;
    for (int16_t item = -1; item < 49; item++)
        if (call_far_function(selected_colony_can_build, 1, (uint16_t)item))
            count++;
    AX = (uint16_t)count;
}

/* The n-th of them (from 0), or -2. */
LIFTED_FAR(selected_colony_nth_buildable) /* int (int n) */
{
    int16_t found = -2, count = -1;
    for (int16_t item = -1; found < -1 && item < 49; item++)
        if (call_far_function(selected_colony_can_build, 1, (uint16_t)item) && ++count == (int16_t)arg_far(0))
            found = item;
    AX = (uint16_t)found;
}

/* The same as nation_has_founding_father (another copy of it). */
LIFTED_FAR(nation_has_founding_father_2) /* int (int nation, int father) */
{
    int16_t nation = (int16_t)arg_far(0), father = (int16_t)arg_far(1);
    if (father < 0)
        AX = 1;
    else if (nation >= EUROPEAN_NATION_COUNT)
        AX = 0;
    else
        AX = data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FATHERS +
                                  (father >> 3))) &
             (uint8_t)(1 << (father & 7));
}

/* ---- colonists at work ---- */

static int is_human_nation(uint16_t nation)
{
    return nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}

static uint8_t selected_nation(void) { return selected_byte(COLONY_NATION); }

static uint16_t has_selected_building(uint16_t building)
{
    return call_far_function(current_colony_has_building, 1, building);
}

static uint16_t goods_address(int16_t cargo) { return (uint16_t)(selected_colony() + COLONY_GOODS + cargo * 2); }

/* Room on the emulated stack below the replacement's, for the arrays the originals keep in their
 * frames and pass to other functions. */
static uint16_t stack_scratch(uint16_t bytes)
{
    SP = (uint16_t)(SP - bytes);
    return SP;
}
static void stack_scratch_free(uint16_t bytes) { SP = (uint16_t)(SP + bytes); }

/* Puts a colonist (-1: none) on a tile around the selected colony (offset plus 2). On a tile
 * taken (outside a trial placement), the colony's nation occupies it if no one does; land a
 * tribe claims is bought from the nearest village by a computer player that can afford it (the
 * tribe's land sales go up), else the tribe's alarm rises (more with a higher difficulty for a
 * human player's turn, near the village, on a special resource); the claim is gone. */
LIFTED_FAR(selected_colony_set_tile_worker) /* void (int dx_plus_2, int dy_plus_2, int colonist) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1);
    int16_t tile = (int16_t)call_far_function(colony_tile_number, 2, (uint16_t)dx, (uint16_t)dy);
    uint16_t region = call_far_function(map_land_region, 2, selected_byte(COLONY_X), selected_byte(COLONY_Y));
    return_nothing();
    if (tile < 0)
        return;
    uint8_t colonist = (uint8_t)arg_far(2);
    set_data_byte((uint16_t)(selected_colony() + COLONY_TILE_WORKERS + tile), colonist);
    AX = (uint16_t)((AX & 0xff00) | colonist);
    if ((int8_t)colonist < 0 || data_byte(COLONY_TRIAL_PLACEMENT))
        return;
    int16_t y = (int16_t)(selected_byte(COLONY_Y) + dy - 2), x = (int16_t)(selected_byte(COLONY_X) + dx - 2);
    if ((int16_t)call_far_function(map_unit_nation, 2, (uint16_t)x, (uint16_t)y) < 0 &&
        (int16_t)call_far_function(map_settlement_nation, 2, (uint16_t)x, (uint16_t)y) < 0)
        call_far_function(map_set_occupant_nation, 3, (uint16_t)x, (uint16_t)y, selected_nation());
    uint16_t claim_address = (uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + dx * 5 + dy);
    int16_t claim = (int8_t)data_byte(claim_address);
    if (claim >= 0) {
        call_far_function(village_find_nearest, 4, (uint16_t)x, (uint16_t)y, 0xffff, region);
        int16_t price = 0;
        if (!is_human_nation(selected_nation())) {
            price = (int16_t)call_far_function(village_land_price, 4, data_word(SELECTED_VILLAGE), selected_nation(),
                                               (uint16_t)x, (uint16_t)y);
            call_far_function(nation_gold, 1, selected_nation());
            int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
            if (gold - price >= (int32_t)(int16_t)(price >> 1)) {
                uint16_t sales = (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES);
                set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
                call_far_function(nation_spend_gold, 3, selected_nation(), (uint16_t)price, price < 0 ? 0xffff : 0);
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
            if ((int16_t)call_far_function(map_special_resource, 2, (uint16_t)x, (uint16_t)y) != -1)
                alarm = (int16_t)(alarm << 1);
            call_far_function(tribe_change_alarm, 4, (uint16_t)(claim - EUROPEAN_NATION_COUNT), selected_nation(),
                              (uint16_t)alarm, 0);
        }
        set_data_byte(claim_address, 0xff);
    }
    call_far_function(selected_colony_set_tile_worked, 3, (uint16_t)dx, (uint16_t)dy, 1);
}

/* Which tiles around the selected colony a tribe claims (SELECTED_COLONY_NATIVE_CLAIMS and _FOUND):
 * those near enough to the nearest village of the region (its tribe's settlement class), land not
 * worked, of a tribe the colony's nation has met, unless it has Peter Minuit. The tribe occupies
 * a claimed tile in reach where no one is. */
LIFTED_FAR(selected_colony_compute_native_claims) /* void (void) */
{
    uint16_t region = call_far_function(map_land_region, 2, selected_byte(COLONY_X), selected_byte(COLONY_Y));
    call_far_function(selected_colony_cache_tiles_in_reach, 0);
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            int16_t claim = -1;
            int16_t x = (int16_t)(selected_byte(COLONY_X) + dx - 2), y = (int16_t)(selected_byte(COLONY_Y) + dy - 2);
            if (call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y) &&
                (int16_t)call_far_function(village_find_nearest, 4, (uint16_t)x, (uint16_t)y, 0xffff, region) >= 0 &&
                (int16_t)data_word(NEAREST_DISTANCE) <=
                    (int16_t)call_far_function(tribe_settlement_class, 1, data_word(SELECTED_TRIBE)))
                claim = data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_NATION));
            if ((int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)dx, (uint16_t)dy) >= 0)
                claim = -1;
            if (call_far_function(map_is_water, 2, (uint16_t)x, (uint16_t)y))
                claim = -1;
            if (call_far_function(selected_colony_tile_worked, 2, (uint16_t)dx, (uint16_t)dy))
                claim = -1;
            if (claim >= 0 && !(call_far_function(nation_relation, 2, selected_nation(), (uint16_t)claim) & RELATION_MET))
                claim = -1;
            if (call_far_function(nation_has_founding_father, 2, selected_nation(), PETER_MINUIT))
                claim = -1;
            uint16_t index = (uint16_t)(dx * 5 + dy);
            set_data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + index), (uint8_t)claim);
            set_data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS_FOUND + index), (uint8_t)claim);
            if (claim < 0 || data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + index)) ||
                (int16_t)call_far_function(map_unit_nation, 2, (uint16_t)x, (uint16_t)y) >= 0 ||
                (int16_t)call_far_function(map_settlement_nation, 2, (uint16_t)x, (uint16_t)y) >= 0)
                continue;
            call_far_function(map_set_occupant_nation, 3, (uint16_t)x, (uint16_t)y, (uint16_t)claim);
        }
    return_nothing();
}

/* The colony's production bonus: minus the tories' penalty for a human player (a tenth of the
 * tories, more with the difficulty), plus 1 for each of the colony's flags 2 and 4 (judging by
 * their use). */
static int16_t production_bonus(void)
{
    int16_t liberty = (int16_t)call_far_function(selected_colony_liberty_percent, 0);
    int16_t tories = (int16_t)((int16_t)((int16_t)(100 - liberty) * population() + 50) / 100);
    int human = is_human_nation(selected_nation());
    int16_t divisor = human ? (int16_t)(10 - data_byte(DIFFICULTY)) : 10;
    if (!human)
        tories = 0;
    int16_t bonus = (int16_t)-(tories / divisor);
    if (selected_byte(COLONY_FLAGS) & 4)
        bonus++;
    if (selected_byte(COLONY_FLAGS) & 2)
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
LIFTED_FAR(selected_colony_tile_production) /* int (int dx_plus_2, int dy_plus_2, int *job, int fish_as_food) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1);
    uint16_t job_pointer = arg_far(2);
    uint16_t specialty_address = stack_scratch(2);
    int16_t job = (int16_t)call_far_function(selected_colony_tile_worker_job, 3, (uint16_t)dx, (uint16_t)dy,
                                             specialty_address);
    stack_scratch_free(2);
    set_data_word(job_pointer, (uint16_t)job);
    if (job < 0) {
        AX = 0;
        return;
    }
    int16_t y = (int16_t)(selected_byte(COLONY_Y) + dy - 2), x = (int16_t)(selected_byte(COLONY_X) + dx - 2);
    uint8_t terrain = (uint8_t)call_far_function(map_terrain, 2, (uint16_t)x, (uint16_t)y);
    int16_t type = (int16_t)call_far_function(terrain_type_of, 1, terrain);
    int16_t resource = (int16_t)call_far_function(map_special_resource, 2, (uint16_t)x, (uint16_t)y);
    int16_t amount = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + job));
    if (amount) {
        if (job >= EXPERT_FISHERMAN) {
            int16_t water = (int16_t)call_far_function(map_count_neighbours_with_terrain_between, 4, (uint16_t)x,
                                                       (uint16_t)y, TERRAIN_OCEAN, TERRAIN_SEA_LANE);
            amount = (int16_t)(amount + (water >= 8 ? -2 : water >= 6 ? -1 : 1));
        }
        if (job == EXPERT_FUR_TRAPPER) {
            if (call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & (TILE_ROAD | TILE_HAS_SETTLEMENT))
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
    int16_t worker = (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)dx, (uint16_t)dy);
    int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)worker);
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
    int16_t extra = (int16_t)call_far_function(resource_production_bonus, 2, (uint16_t)resource, data_word(job_pointer));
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
        if (!(call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & TILE_RESOURCE_USED_UP))
            no_extras = 1;
        if (!(call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & TILE_RESOURCE_USED_UP) && amount)
            amount = (call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & (TILE_ROAD | TILE_HAS_SETTLEMENT)) ||
                             expert
                         ? 1
                         : 0;
    }
    if (job == EXPERT_LUMBERJACK)
        amount = (int16_t)(amount << 1);
    if (amount > 0 && !no_extras) {
        int16_t step = (expert && !food) || job == EXPERT_LUMBERJACK ? 2 : 1;
        int16_t added = job == EXPERT_FARMER ? step : 0;
        if ((call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & (TILE_ROAD | TILE_HAS_SETTLEMENT)) &&
            job > MASTER_COTTON_PLANTER)
            added = (int16_t)(added + step);
        if ((call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & TILE_UNKNOWN_40) && job <= MASTER_COTTON_PLANTER)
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
    if (job == EXPERT_FUR_TRAPPER && call_far_function(nation_has_founding_father, 2, selected_nation(), HENRY_HUDSON))
        amount = (int16_t)(amount << 1);
    if (convert && amount > 0 && (job <= EXPERT_FUR_TRAPPER || job >= EXPERT_FISHERMAN))
        amount++;
    if (amount < 0)
        amount = 0;
    if (arg_far(3) && job >= EXPERT_FISHERMAN)
        set_data_word(job_pointer, 0);
    if (amount && bonus < 0) {
        amount = (int16_t)(amount + bonus);
        if (amount < 0)
            amount = 0;
    }
    AX = (uint16_t)amount;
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
LIFTED_FAR(selected_colony_compute_production) /* void (void) */
{
    set_data_byte(FISHERMEN_FOOD, 0);
    set_data_byte(RESOURCE_MINING, 0);
    int16_t x = selected_byte(COLONY_X), y = selected_byte(COLONY_Y);
    int16_t type = (int16_t)call_far_function(map_terrain_type, 2, (uint16_t)x, (uint16_t)y);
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
    if (call_far_function(map_flags, 2, (uint16_t)x, (uint16_t)y) & TILE_UNKNOWN_40)
        food++;
    int16_t resource = (int16_t)call_far_function(map_special_resource, 2, (uint16_t)x, (uint16_t)y);
    uint8_t terrain = (uint8_t)call_far_function(map_terrain, 2, (uint16_t)x, (uint16_t)y);
    uint8_t river = terrain & TERRAIN_RIVER ? (terrain & TERRAIN_MAJOR_RIVER ? 2 : 1) : 0;
    if (resource == OASIS || resource == GAME || resource == WHEAT)
        food = (uint8_t)(food + 2);
    if (selected_byte(COLONY_FLAGS) & 4)
        food++;
    if (selected_byte(COLONY_FLAGS) & 2)
        food++;
    set_data_byte(COLONY_TILE_FOOD, food);
    int8_t other = -1, other_amount = 0;
    for (int16_t job = 1; job < 8; job++) {
        if (job == EXPERT_LUMBERJACK)
            continue;
        int16_t amount = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + job));
        int16_t bonus = (int16_t)call_far_function(resource_production_bonus, 2, (uint16_t)resource, (uint16_t)job);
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
        if (selected_byte(COLONY_FLAGS) & 4)
            other_amount++;
        if (selected_byte(COLONY_FLAGS) & 2)
            other_amount++;
    }
    set_data_byte(COLONY_TILE_OTHER_CARGO, (uint8_t)other);
    set_data_byte(COLONY_TILE_OTHER_AMOUNT, (uint8_t)other_amount);
    for (int16_t cargo = 0; cargo < 20; cargo++)
        set_data_word((uint16_t)(PRODUCTION + cargo * 2), 0);
    add_production(FOOD, food);
    if (other >= 0)
        add_production(other, other_amount);
    uint16_t out = stack_scratch(2);
    for (int16_t dy = 0; dy < 5; dy++)
        for (int16_t dx = 0; dx < 5; dx++) {
            int16_t amount =
                (int16_t)call_far_function(selected_colony_tile_production, 4, (uint16_t)dx, (uint16_t)dy, out, 1);
            int16_t job = (int16_t)data_word(out);
            if (job < 0)
                continue;
            int16_t worker = (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)dx, (uint16_t)dy);
            if (selected_byte((uint16_t)(COLONY_JOBS + worker)) == EXPERT_FISHERMAN)
                set_data_byte(FISHERMEN_FOOD, (uint8_t)(data_byte(FISHERMEN_FOOD) + amount));
            add_production(job, amount);
        }
    for (int16_t colonist = 0; population() > colonist; colonist++) {
        int16_t amount = (int16_t)call_far_function(selected_colony_colonist_production, 2, (uint16_t)colonist, out);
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
    if (call_far_function(nation_has_founding_father, 2, selected_nation(), THOMAS_JEFFERSON))
        add_production(bells, (int16_t)(data_word(bells_address) >> 1));
    if (call_far_function(nation_has_founding_father, 2, selected_nation(), THOMAS_PAINE)) {
        uint16_t tax = (uint16_t)(int16_t)(int8_t)data_byte(
            (uint16_t)(EUROPEAN_NATIONS + selected_nation() * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_TAX_RATE));
        add_production(bells, (int16_t)((uint16_t)(tax * data_word(bells_address)) / 100));
    }
    if (call_far_function(nation_has_founding_father, 2, selected_nation(), SIMON_BOLIVAR) &&
        !is_human_nation(selected_nation()))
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
    uint16_t room = (uint16_t)(call_far_function(selected_colony_storage_capacity, 0) - data_word(goods_address(HORSES)));
    if (room & 0x8000)
        room = 0;
    if ((int16_t)room > fed)
        room = (uint16_t)fed;
    add_production(HORSES, breeding);
    set_data_word((uint16_t)(DEMAND_BEYOND_STOCK + HORSES * 2), (uint16_t)(breeding - (int16_t)room));
    eaten = (int16_t)(eaten + (int16_t)room);
    call_far_function(selected_colony_set_demand, 2, FOOD, (uint16_t)eaten);
    call_far_function(selected_colony_set_demand, 2, LUMBER, data_word((uint16_t)(PRODUCTION + CARGO_COUNT * 2)));
    call_far_function(selected_colony_set_manufacturing_demand, 2, ORE, MASTER_BLACKSMITH);
    call_far_function(selected_colony_set_manufacturing_demand, 2, TOBACCO, MASTER_TOBACCONIST);
    call_far_function(selected_colony_set_manufacturing_demand, 2, COTTON, MASTER_WEAVER);
    call_far_function(selected_colony_set_manufacturing_demand, 2, FURS, MASTER_FUR_TRADER);
    call_far_function(selected_colony_set_manufacturing_demand, 2, SUGAR, MASTER_DISTILLER);
    call_far_function(selected_colony_set_demand, 2, TOOLS, data_word((uint16_t)(PRODUCTION + MUSKETS * 2)));
    return_nothing();
}

/* What a colonist makes in its job (factory jobs 9 to 17; others 1, an expert 3) and of what
 * (*cargo, when not NULL: the job's goods, 16 hammers, 17 crosses, 18 bells; -1). From the skill
 * (servants 2, criminals and converts 1, others 3; experts more), less the tories' penalty for a
 * human player (a tenth, or less with the difficulty, of the tories), plus 1 for each of the
 * colony's flags 2 and 4 (judging by their use); doubled by the building's level 3 or a lumber
 * mill or cathedral, half more with William Penn for crosses. At least 0. */
LIFTED_FAR(selected_colony_colonist_production) /* int (int colonist, int *cargo) */
{
    int16_t job = (int16_t)call_far_function(selected_colony_colonist_job, 1, arg_far(0));
    int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, arg_far(0));
    int expert = specialty == job;
    int16_t bonus = production_bonus();
    int16_t amount = expert ? 3 : 1, cargo = -1;
    uint16_t building = call_far_function(job_building, 1, (uint16_t)job);
    call_far_function(selected_colony_highest_level, 1, building);
    int16_t skill = specialty == INDENTURED_SERVANT ? 2
                    : specialty == PETTY_CRIMINAL || specialty == INDIAN_CONVERT ? 1
                                                                                  : 3;
    switch (job) {
    case MASTER_DISTILLER: case MASTER_TOBACCONIST: case MASTER_WEAVER: case MASTER_FUR_TRADER:
    case MASTER_BLACKSMITH: case MASTER_GUNSMITH: {
        cargo = job;
        amount = (int16_t)(skill + bonus);
        int16_t level = (int16_t)call_far_function(selected_colony_building_level, 1, building);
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
        if (call_far_function(nation_has_founding_father, 2, selected_nation(), WILLIAM_PENN))
            amount = (int16_t)(amount + (amount >> 1));
        break;
    case ELDER_STATESMAN:
        amount = (int16_t)(skill + bonus);
        cargo = CARGO_COUNT + 2;        /* liberty bells */
        if (expert)
            amount = (int16_t)(amount << 1);
        break;
    }
    if (arg_far(1))
        set_data_word(arg_far(1), (uint16_t)cargo);
    AX = (uint16_t)(amount < 0 ? 0 : amount);
}

/* Whether the colonist selected on the colony screen (COLONY_SCREEN_SELECTED_COLONIST) can take
 * the job: -2 yes, 0 no (the building missing; a teacher's school too low for the colonist's
 * skill; a convert outside, a Jesuit missionary as a colonist of a human player (sic: the colony
 * index is taken for the nation), a missionary without a church unless a Jesuit), -1 the goods
 * the job takes are missing (20 tools, 50 muskets or horses). */
LIFTED_FAR(selected_colony_job_availability) /* int (int job) */
{
    int16_t job = (int16_t)arg_far(0), result = -2;
    if (job < 19) {
        int16_t building = (int16_t)call_far_function(job_building, 1, (uint16_t)job);
        if (building >= 0 && !has_selected_building((uint16_t)building))
            result = 0;
        if (job == EXPERT_TEACHER) {
            int16_t specialty =
                (int16_t)call_far_function(selected_colony_colonist_specialty, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST));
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
        AX = (uint16_t)result;
        return;
    }
    uint16_t cargoes = stack_scratch(16);
    int16_t count = (int16_t)call_far_function(job_equipment_cargoes, 2, cargoes, (uint16_t)job);
    int16_t specialty =
        (int16_t)call_far_function(selected_colony_colonist_specialty, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST));
    int refused = job > 19 && specialty == INDIAN_CONVERT;
    int16_t colony = (int16_t)data_word(SELECTED_COLONY);
    if (!refused && job == 19 && specialty == JESUIT_MISSIONARY && colony < EUROPEAN_NATION_COUNT &&
        data_byte((uint16_t)(PLAYERS + colony * PLAYER_SIZE + PLAYER_CONTROL)) == 0)
        refused = 1;
    if (!refused && job == 24 && !has_selected_building(CHURCH) && specialty != JESUIT_MISSIONARY)
        refused = 1;
    if (refused) {
        stack_scratch_free(16);
        AX = 0;
        return;
    }
    for (int16_t i = 0; i < count; i++) {
        int16_t cargo = (int16_t)data_word((uint16_t)(cargoes + i * 2));
        int16_t needed = cargo == TOOLS ? 20 : cargo == FOOD ? 0 : 50;
        if ((int16_t)data_word(goods_address(cargo)) < needed)
            result = -1;
    }
    stack_scratch_free(16);
    AX = (uint16_t)result;
}

/* Whether the selected colony can build a production number (production_decode): buildings
 * need the population, the level below, not to be there; docks a water tile in reach, a drydock
 * a coastal colony, the custom house Peter Stuyvesant, factories (and the arsenal) Adam Smith; the
 * town halls' upper levels and the capitol cannot be built, a warehouse expansion only below 300
 * storage. Ships need a shipyard, artillery an armory (its bit is the result), wagon trains are
 * one per colony. What the colony builds already is accepted (unless the unit with that index
 * (sic) is a soldier and the building is there). */
LIFTED_FAR(selected_colony_can_build) /* int (int item) */
{
    int16_t item = (int16_t)arg_far(0);
    uint16_t ok = 1;
    uint16_t index_address = stack_scratch(2);
    int16_t kind = (int16_t)call_far_function(production_decode, 2, (uint16_t)item, index_address);
    int16_t index = (int16_t)data_word(index_address);
    stack_scratch_free(2);
    if (kind == PRODUCING_NOTHING) {
        AX = 1;
        return;
    }
    if (kind == PRODUCING_BUILDING) {
        uint16_t record = (uint16_t)(BUILDINGS + index * BUILDING_SIZE);
        if ((int8_t)data_byte((uint16_t)(record + BUILDING_MINIMUM_POPULATION)) > (int8_t)selected_byte(COLONY_POPULATION))
            ok = 0;
        int16_t previous = (int8_t)data_byte((uint16_t)(record + BUILDING_PREVIOUS_LEVEL));
        if (previous >= 0 && !has_selected_building((uint16_t)previous))
            ok = 0;
        if (has_selected_building((uint16_t)index))
            ok = 0;
        if (index == DOCKS) {
            uint16_t level = call_far_function(selected_colony_town_hall_level, 0);
            int16_t count = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
            int found = 0;
            for (int16_t tile = 0; !found && tile < count; tile++) {
                int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile)) + selected_byte(COLONY_Y));
                int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile)) + selected_byte(COLONY_X));
                if (call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y) &&
                    call_far_function(map_is_water, 2, (uint16_t)x, (uint16_t)y))
                    found = 1;
            }
            if (!found)
                ok = 0;
        }
        if (index == DRYDOCK && !(selected_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL))
            ok = 0;
        if (index == CUSTOM_HOUSE && !call_far_function(nation_has_founding_father, 2, selected_nation(), PETER_STUYVESANT))
            ok = 0;
        if (index == TOWN_HALL_2 || index == TOWN_HALL_3 || index == CAPITOL)
            ok = 0;
        if (index == WAREHOUSE_EXPANSION && (int16_t)call_far_function(selected_colony_storage_capacity, 0) >= 300)
            ok = 0;
        if ((index == TEXTILE_MILL || index == CIGAR_FACTORY || index == RUM_FACTORY || index == FUR_FACTORY ||
             index == ARSENAL || index == IRON_WORKS) &&
            !call_far_function(nation_has_founding_father, 2, selected_nation(), ADAM_SMITH))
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
    if (selected_byte(COLONY_PRODUCING) == (uint8_t)item &&
        (data_byte((uint16_t)(UNITS + item * UNIT_SIZE + UNIT_TYPE)) != SOLDIER || !has_selected_building((uint16_t)index)))
        ok = 1;
    AX = ok;
}

/* Gives a colonist of the selected colony a job. The goods of its old job outside come back to
 * the colony (tools, 50 muskets or horses); a colonist going outside becomes a unit on the tile
 * (a pioneer with the tools in twenties, at most 100) and leaves the colony; a unit coming in
 * joins it (at most 32 colonists; Sieur de La Salle gives a stockade from 3, outside the job
 * menu), a unit outside changes type. The goods its new job takes are spent. Returns the
 * colonist's new number (uninitialised when it could not change: the stack word is returned). */
LIFTED_FAR(selected_colony_set_colonist_job) /* int (int colonist, int job) */
{
    uint16_t result = RW(SS, (uint16_t)(SP - 0x2c));
    int16_t colonist = (int16_t)arg_far(0), job = (int16_t)arg_far(1);
    uint16_t cargoes = stack_scratch(16);
    int16_t old_job = (int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)colonist);
    int16_t count = (int16_t)call_far_function(job_equipment_cargoes, 2, cargoes, (uint16_t)old_job);
    for (int16_t i = 0; i < count; i++) {
        int16_t unit = (int16_t)call_far_function(selected_colony_tile_colonist, 1, (uint16_t)(colonist - population()));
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
        call_far_function(selected_colony_set_colonist_experience, 2, (uint16_t)colonist, 0);
    int16_t unit, joined;
    switch (call_far_function(selected_colony_job_change_kind, 2, (uint16_t)colonist, (uint16_t)job)) {
    case 0:     /* a colonist of the colony to a job in it */
        set_data_byte((uint16_t)(selected_colony() + COLONY_JOBS + colonist), (uint8_t)job);
        result = (uint16_t)colonist;
        break;
    case 1:     /* a unit outside to a job outside */
        unit = (int16_t)call_far_function(selected_colony_tile_colonist, 1, (uint16_t)(colonist - population()));
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE), (uint8_t)call_far_function(job_unit_type, 1, (uint16_t)job));
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS), ORDERS_NONE);
        if (job == HARDY_PIONEER)
            set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS), needed[TOOLS]);
        call_far_function(unit_use_up_moves, 1, (uint16_t)unit);
        result = (uint16_t)colonist;
        call_far_function(selected_colony_count_tile_units, 0);
        break;
    case 2:     /* a colonist of the colony goes outside */
        unit = (int16_t)call_far_function(unit_create, 4, call_far_function(job_unit_type, 1, (uint16_t)job),
                                          selected_nation(), selected_byte(COLONY_X), selected_byte(COLONY_Y));
        if (unit < 0)
            break;
        call_far_function(unit_use_up_moves, 1, (uint16_t)unit);
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY),
                      (uint8_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)colonist));
        if (job == HARDY_PIONEER)
            set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS), needed[TOOLS]);
        call_far_function(selected_colony_remove_colonist, 1, (uint16_t)colonist);
        result = (uint16_t)population();
        call_far_function(selected_colony_count_tile_units, 0);
        break;
    default:    /* a unit outside joins the colony */
        if ((int8_t)selected_byte(COLONY_POPULATION) >= 32)
            break;
        unit = (int16_t)call_far_function(selected_colony_tile_colonist, 1, (uint16_t)(colonist - population()));
        {
            uint16_t record = selected_colony();
            int32_t denominator = data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR)) + 100;
            set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR), (uint16_t)denominator);
            set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR + 2), (uint16_t)((uint32_t)denominator >> 16));
            joined = population();
            set_data_byte((uint16_t)(record + COLONY_POPULATION), (uint8_t)(joined + 1));
        }
        call_far_function(selected_colony_set_colonist_job, 2, (uint16_t)joined, (uint16_t)job);
        call_far_function(selected_colony_set_colonist_specialty, 2, (uint16_t)joined,
                          (uint16_t)(int16_t)(int8_t)data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY)));
        call_far_function(unit_delete, 1, (uint16_t)unit);
        result = (uint16_t)joined;
        if ((int8_t)selected_byte(COLONY_POPULATION) >= 3 && !data_word(COLONY_SCREEN_JOB_MENU_OPEN) &&
            call_far_function(nation_has_founding_father, 2, selected_nation(), SIEUR_DE_LA_SALLE))
            call_far_function(selected_colony_set_building, 2, STOCKADE, 1);
        call_far_function(selected_colony_count_tile_units, 0);
        break;
    }
    count = (int16_t)call_far_function(job_equipment_cargoes, 2, cargoes, (uint16_t)job);
    for (int16_t i = 0; i < count; i++) {
        int16_t cargo = (int16_t)data_word((uint16_t)(cargoes + i * 2));
        uint16_t left = (uint16_t)(data_word(goods_address(cargo)) - needed[cargo]);
        set_data_word(goods_address(cargo), left & 0x8000 ? 0 : left);
    }
    stack_scratch_free(16);
    if (selected_byte(COLONY_POPULATION) == 0)
        set_data_word(COLONY_SCREEN_DELETE_COLONY, 1);
    AX = result;
}
