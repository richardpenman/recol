/* The computer players' colonies (overlay 14, and overlay 03's choice of exports): what the
 * selected colony builds, sells and wants, and the roads between colonies. */
#include "ai.h"

static uint16_t selected(void) { return data_word(SELECTED_COLONY_RECORD); }
static uint16_t colony_goods(uint16_t cargo) { return data_word((uint16_t)(selected() + COLONY_GOODS + cargo * 2)); }
static uint16_t production(uint16_t cargo) { return data_word((uint16_t)(PRODUCTION + cargo * 2)); }

/* What the custom house of a computer player's colony sells: neither food, lumber, horses, tools
 * nor muskets, and ore only if the colony has no armory and makes no tools or muskets. */
LIFTED_FAR(selected_colony_ai_exports) /* int (int cargo) */
{
    int16_t cargo = (int16_t)arg_far(0);
    int exports = 0;
    if (cargo != FOOD && cargo != LUMBER && cargo != HORSES && cargo != TOOLS && cargo != MUSKETS) {
        if (cargo != ORE || (!CALLF(current_colony_has_building, ARMORY) && !production(TOOLS) && !production(MUSKETS)))
            exports = 1;
    }
    AX = (uint16_t)exports;
}

/* Has the selected colony build the building, or (if it cannot yet) its lower levels: 1 when it
 * builds one or has it already (the CHANGE button no longer blinks otherwise). */
static uint16_t try_to_build(int16_t building)
{
    uint16_t result = 1;
    if (building >= 0 && !CALLF(current_colony_has_building, U16(building))) {
        result = 0;
        if (CALLF(selected_colony_can_build, U16(building)))
            set_data_byte((uint16_t)(selected() + COLONY_PRODUCING), (uint8_t)building);
        else if (try_to_build((int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE +
                                                          BUILDING_PREVIOUS_LEVEL))))
            result = 1;
    }
    if (!result)
        set_data_byte((uint16_t)(selected() + COLONY_FLAGS),
                      data_byte((uint16_t)(selected() + COLONY_FLAGS)) & (uint8_t)~COLONY_FLAG_CHOOSE_PRODUCTION);
    return result;
}

LIFTED_FAR(selected_colony_try_to_build) /* int (int building in AX) */
{
    AX = try_to_build((int16_t)AX);
}

/* Whether the colony's factory of a chain (AI_FACTORY_CHAINS) is below what its raw material
 * calls for: level 2 from 3 a turn, 3 from 8 a turn or 100 stored. */
LIFTED_FAR(ai_colony_needs_better_factory) /* int (int chain) */
{
    uint16_t chain = (uint16_t)(AI_FACTORY_CHAINS + arg_far(0) * 4);
    uint16_t input = data_byte((uint16_t)(chain + 2));
    int16_t level = (int16_t)CALLF(selected_colony_building_level, data_byte(chain));
    int16_t needed = 0;
    if (production(input) >= 3)
        needed = 2;
    if (production(input) >= 8)
        needed = 3;
    if ((int16_t)colony_goods(input) >= 100)
        needed = 3;
    AX = level < needed;
}

/* The production number of the unit type (PRODUCTION_FIRST_UNIT on), the CHANGE button no
 * longer blinking. */
LIFTED_FAR(selected_colony_unit_production_code) /* char (int unit type) */
{
    set_data_byte((uint16_t)(selected() + COLONY_FLAGS),
                  data_byte((uint16_t)(selected() + COLONY_FLAGS)) & (uint8_t)~COLONY_FLAG_CHOOSE_PRODUCTION);
    return_byte((uint8_t)(arg_far(0) + 0x1f));
}

/* The colony wants the cargo brought (COLONY_AI_WANTED_CARGO) if `wanted`, unless it makes it or
 * its warehouse is full; otherwise it no longer wants it. */
LIFTED_FAR(selected_colony_set_wanted_cargo) /* void (int cargo, int wanted) */
{
    uint16_t cargo = arg_far(0);
    uint16_t capacity = CALLF0(selected_colony_storage_capacity);
    if ((int16_t)colony_goods(cargo) >= (int16_t)capacity)
        set_arg_far(1, 0);
    if (production(cargo) != 0)
        set_arg_far(1, 0);
    uint16_t wanted = (uint16_t)(selected() + COLONY_AI_WANTED_CARGO);
    if (arg_far(1))
        set_data_byte(wanted, (uint8_t)cargo);
    else if (data_byte(wanted) == (uint8_t)cargo)
        set_data_byte(wanted, 0xff);
    AX = (uint16_t)((capacity & 0xff00) | (cargo & 0xff));
}

/* Sometimes (more often with more colonies in the region) has a pioneer of the selected
 * colony's build a step of road toward one of the nation's colonies nearby in the region: along
 * the path, at the first tile without a road or settlement, if the colony can spare the cost. 1
 * when a road was built. The search goes on from where the last path stopped. */
LIFTED_FAR(ai_colony_build_road_to_neighbour) /* int (void) */
{
    uint16_t record = selected();
    int16_t x = data_byte((uint16_t)(record + COLONY_X)), y = data_byte((uint16_t)(record + COLONY_Y));
    int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
    int16_t nation = data_byte((uint16_t)(selected() + COLONY_NATION));
    uint8_t count = data_byte((uint16_t)(REGION_COLONY_COUNTS + nation * 16 + region));
    AX = 0;
    if (count < 2)
        return;
    int16_t chance = (int16_t)(count - 2);
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t other = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        if (data_byte((uint16_t)(other + COLONY_NATION)) != (uint8_t)nation ||
            (int16_t)data_word(SELECTED_COLONY) == colony)
            continue;
        int16_t ox = data_byte((uint16_t)(other + COLONY_X)), oy = data_byte((uint16_t)(other + COLONY_Y));
        int16_t dx = (int16_t)(ox - x), dy = (int16_t)(oy - y);
        /* (either distance below 7 will do) */
        if ((dx > 0 ? dx : (int16_t)-dx) >= 7 && (dy > 0 ? dy : (int16_t)-dy) >= 7)
            continue;
        if ((int16_t)CALLF(map_land_region, U16(ox), U16(oy)) != region)
            continue;
        if (CALLF(random_between, 0, U16(chance)) != 0)
            continue;
        set_data_word(PATH_NATION, 0xffff);
        set_data_word(PATH_TARGET_X, (uint16_t)ox);
        set_data_word(PATH_TARGET_Y, (uint16_t)oy);
        set_data_word(PATH_FLAT_COST, 1);
        set_data_word(PATH_UNIT_TYPE, 1);
        int roads = 1;
        for (;;) {
            AX = (uint16_t)x;
            DX = (uint16_t)y;
            BX = 0x63;
            int16_t d = (int16_t)CALLF0(path_local_search);
            if (d < 0 || d == 8)
                break;
            y = (int16_t)(y + direction_dy(d));
            x = (int16_t)(x + direction_dx(d));
            if (x == ox && y == oy)
                break;
            if ((int16_t)CALLF(map_settlement_nation, U16(x), U16(y)) < 0 &&
                !(CALLF(map_flags, U16(x), U16(y)) & (TILE_HAS_SETTLEMENT | TILE_ROAD)))
                roads = 0;
            if (!roads)
                break;
        }
        set_data_word(PATH_FLAT_COST, 0);
        if (roads)
            continue;
        int16_t owner = (int16_t)CALLF(map_owner_nation, U16(x), U16(y));
        if (owner >= 0 && owner != nation)
            continue;
        int16_t peace = (int16_t)CALLF(map_nation_at_peace_on_tile, U16(x), U16(y), U16(nation));
        if (peace >= 0 && peace != nation)
            continue;
        uint16_t type = CALLF(map_terrain_type, U16(x), U16(y));
        uint8_t cost = (uint8_t)(data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + 4)) + 2);
        if ((int8_t)cost > (int8_t)data_byte((uint16_t)(selected() + COLONY_UNKNOWN_8C))) {
            AX = 0;
            return;
        }
        /* (the pioneer type's icon is passed where a unit type is expected) */
        int16_t pioneer = (int16_t)CALLF(colony_gun_unit_create, unit_type_byte(PIONEER, UNIT_TYPE_ICON), U16(x), U16(y),
                                        U16(nation), 0);
        set_unit_byte(pioneer, UNIT_UNKNOWN_16, 0x63);
        CALLF(unit_work_road, U16(pioneer));
        CALLF0(colony_gun_unit_delete);
        AX = 1;
        return;
    }
    AX = 0;
}
