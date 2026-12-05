/* A computer player's colony each turn (overlay 14, ai_colony_plan): its defence against the
 * units around it, the soldiers and pioneers it makes of its colonists, the goods it wants, the
 * roads and plowing its tools pay for, its colonists placed again job by job, what it builds and
 * teaches, and the experts it buys.
 *
 * The original keeps nearly 0x1c0 bytes of locals, several of them arrays passed to the colony
 * functions or read before they are set (and some read past the arrays they belong to). The
 * replacement therefore keeps its locals where the original does: in a frame of the same size on
 * the emulated stack, BP pointing at it, so that every read of a local sees what the original
 * would. The locals are named by their offsets below BP. */
#include "ai_strategy.h"
#include "helpers.h"

enum { JOB_SIZE_SHIFT = 3 };

/* The frame's locals (offsets below BP). */
enum {
    F_DEBUG_COLONY = 0x02,          /* the colony at 46, 20 (unused) */
    F_CLAIMANT = 0x04,
    F_OWNERS_FREE = 0x06,
    F_FARMERS_FISHERS = 0x08,       /* experts in either */
    F_GOOD_LAND = 0x0a,
    F_WATER = 0x0c,
    F_EXPANSION = 0x0e,
    F_X = 0x10,                     /* a tile looked at (also 5x5 offsets) */
    F_LUMBER_LEFT = 0x12,
    F_HAS_TOOLS = 0x14,
    F_SPECIALTY = 0x16,
    F_WATER2 = 0x18,
    F_THREAT_CAP = 0x1a,
    F_HORSES_ROOM = 0x1c,
    F_PICKS = 0x1e,
    F_ADJACENT_EUROPEANS = 0x20,
    F_FLAG_22 = 0x22,
    F_ROAD_TILE_FOUND = 0x24,
    F_Y = 0x26,
    F_REGION_VALUE = 0x28,
    F_TOP_FACTORY = 0x2a,
    F_PLOW = 0x2c,
    F_PICKED = 0x2e,
    F_CHANGED = 0x30,
    F_BEST = 0x32,                  /* also the output of selected_colony_colonist_production */
    F_CAPACITY = 0x34,
    F_U3C = 0x3c,                   /* never set: what the stack held */
    F_U40 = 0x40,
    F_SPECIALTY_COUNTS = 0x66,      /* 25 words */
    F_TOTAL = 0x68,
    F_REGION = 0x6a,
    F_UNMANNED = 0x6c,
    F_HALL_LEVEL = 0x6e,
    F_PICK = 0x70,
    F_MAX_SOLDIERS = 0x72,
    F_SOLDIERS = 0x74,
    F_LEFT = 0x76,
    F_INDEX = 0x78,
    F_TORIES = 0x7a,
    F_NEED_FOOD = 0x7c,
    F_SMALL = 0x7e,
    F_GARRISON = 0x80,
    F_T82 = 0x82,
    F_ROADS = 0x84,
    F_WORKS = 0x86,
    F_TEACH = 0x88,
    F_LUMBERJACK = 0x8a,
    F_NEW_JOB = 0x8c,
    F_EXPEDITION = 0x8e,
    F_ARTILLERY = 0x90,
    F_SCHOOL = 0x92,
    F_WANTS_MUSKETS = 0x94,
    F_THREAT_UNIT = 0x96,
    F_THREAT = 0x98,
    F_T9A = 0x9a,
    F_RESOURCE = 0x9c,
    F_BUILD_DOCKS = 0x9e,
    F_TILES = 0xa0,
    F_DX = 0xa2,
    F_TX = 0xa4,
    F_PRICE = 0xa6,
    F_ROADED = 0xa8,
    F_I = 0xaa,
    F_TY = 0xac,
    F_LIBERTY = 0xae,
    F_VILLAGE_DISTANCE = 0xb0,
    F_JOB_COUNTS = 0xe2,            /* 25 words */
    F_PASS = 0xe4,
    F_VILLAGE = 0xe6,
    F_TERRAIN = 0xe8,
    F_EXPERTS = 0xea,
    F_JOB = 0xec,
    F_SPECIALTIES = 0x12c,          /* a word per colonist */
    F_DY = 0x12e,
    F_SCORE = 0x130,
    F_FARMS = 0x132,
    F_LEVEL = 0x134,
    F_TEACHING = 0x136,
    F_OUTPUT = 0x138,
    F_TOOLS_USED = 0x13a,
    F_UNIT = 0x13c,
    F_UNPLOWED = 0x13e,
    F_SEA = 0x140,
    F_POOR = 0x142,
    F_AVAILABLE = 0x168,            /* a word per job */
    F_STORAGE = 0x16a,
    F_BEST_SCORE = 0x16c,
    F_PLACED = 0x1ac,               /* a word per colonist */
    F_NATION = 0x1ae,
    F_SCHOOL_COST = 0x1b0,
    F_EXPERT_JOB = 0x1b2,
    F_ALARM = 0x1b4,
    F_FARMING = 0x1b6,
    F_WORKED = 0x1b8,
    F_DIVISOR = 0x1ba,
    F_WANT_1BC = 0x1bc,
    F_WANT_1BE = 0x1be,
    F_WANT_1C0 = 0x1c0,
    FRAME_SIZE = 0x1c0,
};

static void increment_local(uint16_t o) { set_local_word(o, local_word(o) + 1); }
static void decrement_local(uint16_t o) { set_local_word(o, local_word(o) - 1); }
static int16_t local_array_int(uint16_t array, int16_t i) { return (int16_t)RW(SS, (uint16_t)(BP - array + 2 * i)); }
static void set_local_array_int(uint16_t array, int16_t i, int v) { WW(SS, (uint16_t)(BP - array + 2 * i), (uint16_t)v); }

static void selected_colony_set_bits(uint16_t o, uint8_t bits) { set_selected_colony_byte(o, (uint8_t)(selected_colony_byte(o) | bits)); }
static void selected_colony_mask_bits(uint16_t o, uint8_t bits) { set_selected_colony_byte(o, (uint8_t)(selected_colony_byte(o) & bits)); }
static int16_t tile_colonists(void) { return (int16_t)data_word(SELECTED_COLONY_TILE_COLONISTS); }
static int expert(int16_t specialty) { return c_specialty_is_expert(specialty) != 0; }
static int selected_colony_has(int building) { return c_current_colony_has_building(building) != 0; }
static uint16_t try_build(int16_t building)
{
    return c_selected_colony_try_to_build(building);
}
static void set_job(int16_t colonist, int16_t job) { c_selected_colony_set_colonist_job(colonist, job); }
static int16_t place(int16_t colonist, int16_t specialty)
{
    return (int16_t)c_selected_colony_place_colonist_on_best_tile(colonist, specialty);
}
static int16_t best_production(void) { return (int16_t)data_word(BEST_TILE_PRODUCTION); }
static int16_t terrain_byte(int16_t type, int field) { return data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + field)); }
static uint16_t flags_at(uint16_t xo, uint16_t yo) { return c_map_flags(local_word(xo), local_word(yo)); }
static int16_t chain_byte(int16_t chain, int field) { return data_byte((uint16_t)(AI_FACTORY_CHAINS + chain * 4 + field)); }

/* A strategy's say in what the selected colony builds (ai_strategy.h): build_defenses (the
 * stockade, the fort, the fortress first), trade_focus from 150 (docks, a custom house), then its
 * hook. Only what the colony can build now. */
static void strategy_colony_build(int16_t nation, int16_t colony)
{
    int16_t people = (int8_t)selected_colony_byte(COLONY_POPULATION);
    int producing = selected_colony_byte(COLONY_PRODUCING);
    int wanted = -1;
    if (ai_knob(nation, AI_KNOB_BUILD_DEFENSES)) {
        static const int levels[3][2] = {{STOCKADE, 3}, {FORT, 4}, {FORTRESS, 8}};
        for (int i = 0; i < 3 && wanted < 0; i++)
            if (!selected_colony_has(levels[i][0])) {
                if (people >= levels[i][1] && c_selected_colony_can_build(levels[i][0]))
                    wanted = levels[i][0];
                break;
            }
    }
    if (wanted < 0 && ai_knob(nation, AI_KNOB_TRADE_FOCUS) >= 150) {
        if ((selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL) && !selected_colony_has(DOCKS) &&
            c_selected_colony_can_build(DOCKS))
            wanted = DOCKS;
        else if (people >= 3 && !selected_colony_has(CUSTOM_HOUSE) && c_selected_colony_can_build(CUSTOM_HOUSE))
            wanted = CUSTOM_HOUSE;
    }
    if (wanted >= 0)
        producing = wanted;
    producing = ai_strategy_decide(nation, AI_DECIDE_COLONY_BUILD, producing, colony, 0);
    set_selected_colony_byte(COLONY_PRODUCING, (uint8_t)producing);
}

NATIVE_FAR void ai_colony_plan_native(int16_t colony)
{
    uint16_t saved_ax;
    int16_t v, w;
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - FRAME_SIZE);
    PUSH(DI);
    PUSH(SI);

    set_local_word(F_FLAG_22, 0);
    set_local_word(F_LUMBERJACK, 0);
    set_local_word(F_GARRISON, 0);
    set_local_word(F_ARTILLERY, 0);
    c_colony_select(colony);
    set_local_word(F_DEBUG_COLONY, selected_colony_byte(COLONY_X) == 0x2e && selected_colony_byte(COLONY_Y) == 0x14);
    c_crt_memset(selected_colony() + COLONY_CUSTOM_HOUSE_EXPORTS, 0, 2);
    c_selected_colony_compute_native_claims();
    c_selected_colony_update();
    set_local_word(F_CAPACITY, c_selected_colony_storage_capacity());
    set_local_word(F_HALL_LEVEL, c_selected_colony_town_hall_level());
    set_local_word(F_TILES, data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + local_word(F_HALL_LEVEL))));
    if ((int8_t)selected_colony_byte(COLONY_UNKNOWN_8C) < 0x7f)
        set_selected_colony_byte(COLONY_UNKNOWN_8C, (uint8_t)(selected_colony_byte(COLONY_UNKNOWN_8C) + 1));
    if ((int8_t)selected_colony_byte(0x8f) < 0x7f)
        set_selected_colony_byte(0x8f, (uint8_t)(selected_colony_byte(0x8f) + 1));
    set_local_word(F_HAS_TOOLS, selected_colony_goods(TOOLS) >= 20);
    set_local_word(F_TX, selected_colony_byte(COLONY_X));
    set_local_word(F_TY, selected_colony_byte(COLONY_Y));
    set_local_word(F_NATION, selected_colony_byte(COLONY_NATION));
    set_local_word(F_REGION, c_map_land_region(local_word(F_TX), local_word(F_TY)));
    set_local_word(F_REGION_VALUE, data_byte((uint16_t)(AI_REGION_VALUES + local_word(F_NATION) * 16 + local_word(F_REGION))));
    set_local_word(F_SOLDIERS, 0);
    set_local_word(F_THREAT, 0);
    set_local_word(F_ADJACENT_EUROPEANS, 0);
    set_local_word(F_LIBERTY, c_selected_colony_liberty_percent());
    set_local_word(F_TORIES, (int16_t)((int16_t)((int16_t)(100 - local_int(F_LIBERTY)) * selected_colony_population()) + 50) / 100);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        set_local_word(F_TORIES, 0);
    set_local_word(F_VILLAGE, c_village_find_nearest(local_word(F_TX), local_word(F_TY), 0xffff, local_word(F_REGION)));
    set_local_word(F_VILLAGE_DISTANCE, data_word(NEAREST_DISTANCE));
    if (local_int(F_VILLAGE) >= 0)
        set_local_word(F_ALARM, c_tribe_alarm(data_word(SELECTED_TRIBE), local_word(F_NATION)));

    /* the threat: the armed units of others within 5 tiles */
    for (set_local_word(F_DY, -5); local_int(F_DY) <= 5; increment_local(F_DY))
        for (set_local_word(F_DX, -5); local_int(F_DX) <= 5; increment_local(F_DX)) {
            set_local_word(F_Y, local_int(F_DY) + local_int(F_TY));
            set_local_word(F_X, local_int(F_DX) + local_int(F_TX));
            if (!c_map_is_inner_tile(local_word(F_X), local_word(F_Y)))
                continue;
            set_local_word(F_UNIT, stack_at(local_int(F_X), local_int(F_Y)));
            if (local_int(F_UNIT) < 0 || unit_nation_of(local_int(F_UNIT)) == (uint8_t)local_word(F_NATION))
                continue;
            for (; local_int(F_UNIT) >= 0; set_local_word(F_UNIT, next_unit_on_tile(local_int(F_UNIT)))) {
                int16_t unit = local_int(F_UNIT);
                set_local_word(F_THREAT_UNIT, c_unit_combat_strength(unit, 1));
                if (is_ship_type(unit_type_of(unit)))
                    continue;
                if (unit_nation_of(unit) >= EUROPEAN_NATION_COUNT) {
                    set_local_word(F_ALARM, c_tribe_alarm(unit_nation_of(unit) - 4, local_word(F_NATION)));
                    if (local_int(F_ALARM) < 25)
                        set_local_word(F_THREAT_UNIT, 0);
                    int16_t village = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
                    if ((int16_t)data_word((uint16_t)(VILLAGES + 10 + (village * 9 + local_int(F_NATION)) * 2)) < 0x80)
                        set_local_word(F_THREAT_UNIT, 0);
                } else {
                    if (local_int(F_THREAT_UNIT) <= 1)
                        set_local_word(F_THREAT_UNIT, 0);
                    if (is_human_player(unit_nation_of(unit)))
                        set_local_word(F_THREAT_UNIT, local_int(F_THREAT_UNIT) + (local_int(F_THREAT_UNIT) >> 1));
                    if (local_int(F_THREAT_UNIT) == 0)
                        goto settled;
                    if (abs16(local_int(F_DX)) <= 1 && abs16(local_int(F_DY)) <= 1)
                        increment_local(F_ADJACENT_EUROPEANS);
                }
            settled:
                if ((int16_t)c_map_settlement_nation(local_word(F_X), local_word(F_Y)) >= 0)
                    set_local_word(F_THREAT_UNIT, local_int(F_THREAT_UNIT) >> 1);
                v = (int16_t)(8 - (int16_t)c_map_distance(local_word(F_DX), local_word(F_DY)));
                set_local_word(F_THREAT_UNIT, (int16_t)(v * local_int(F_THREAT_UNIT)) >> 3);
                set_local_word(F_THREAT, local_int(F_THREAT) + local_int(F_THREAT_UNIT));
            }
        }
    set_local_word(F_THREAT_CAP, local_int(F_THREAT) > 16 ? 16 : local_int(F_THREAT));
    v = (int16_t)(c_selected_colony_building_level(STOCKADE) + 1);
    set_local_word(F_THREAT, local_int(F_THREAT) / v);
    if (local_int(F_THREAT) < local_int(F_THREAT_CAP))
        set_local_word(F_THREAT, local_int(F_THREAT_CAP));
    w = (int16_t)(local_int(F_THREAT) >> 3);
    set_selected_colony_byte(0x1e, (uint8_t)w);
    {
        int16_t people = (int16_t)(selected_colony_population() + tile_colonists());
        int16_t half = (int16_t)(people >> 1);
        int16_t soldiers = (int16_t)((int16_t)(people - 1) / 2);
        if (soldiers < w)
            soldiers = w;
        if (soldiers > half)
            soldiers = half;
        set_local_word(F_SOLDIERS, soldiers);
    }
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        set_local_word(F_SOLDIERS, local_int(F_SOLDIERS) + 1);
    if (local_int(F_ADJACENT_EUROPEANS) != 0 && selected_colony_population() + tile_colonists() > 1 && local_int(F_SOLDIERS) < 1)
        set_local_word(F_SOLDIERS, 1);
    if (ai_strategy_on(local_int(F_NATION))) {
        /* (a strategy's colony_defenders, then its hook) */
        int wanted = ai_knob_scale(local_int(F_NATION), AI_KNOB_COLONY_DEFENDERS, local_int(F_SOLDIERS));
        wanted = ai_strategy_decide(local_int(F_NATION), AI_DECIDE_COLONY_DEFENDERS, wanted, colony, 0);
        set_local_word(F_SOLDIERS, wanted < 0 ? 0 : wanted > 16 ? 16 : wanted);
    }
    set_selected_colony_byte(0x8e, (uint8_t)local_word(F_SOLDIERS));
    /* the units on its tile belong to it; its armed ones count as soldiers */
    for (set_local_word(F_UNIT, stack_at(local_int(F_TX), local_int(F_TY))); local_int(F_UNIT) >= 0; set_local_word(F_UNIT, next_unit_on_tile(local_int(F_UNIT)))) {
        int16_t unit = local_int(F_UNIT);
        if (is_ship_type(unit_type_of(unit)))
            continue;
        if ((int8_t)unit_byte(unit, UNIT_HOME_VILLAGE) < 0)
            set_unit_byte(unit, UNIT_HOME_VILLAGE, data_byte(SELECTED_COLONY));
        if (unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) > 1 && local_int(F_SOLDIERS) != 0)
            decrement_local(F_SOLDIERS);
    }
    for (set_local_word(F_UNIT, 0); local_int(F_UNIT) < (int16_t)data_word(UNIT_COUNT); increment_local(F_UNIT)) {
        int16_t unit = local_int(F_UNIT);
        if (unit_nation_of(unit) == (uint8_t)local_word(F_NATION) &&
            unit_byte(unit, UNIT_HOME_VILLAGE) == data_byte(SELECTED_COLONY) && !is_ship_type(unit_type_of(unit)) &&
            unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) > 1)
            increment_local(F_GARRISON);
    }
    set_local_word(F_GARRISON, local_int(F_GARRISON) + (int16_t)(local_int(F_SOLDIERS) - (int8_t)selected_colony_byte(0x8e)));

    /* its land */
    set_local_word(F_POOR, 0);
    set_local_word(F_SEA, 0);
    set_local_word(F_WATER2, 0);
    set_local_word(F_WORKED, 0);
    set_local_word(F_ROADED, 0);
    set_local_word(F_FARMS, 0);
    set_local_word(F_UNMANNED, 0);
    set_local_word(F_WATER, 0);
    set_local_word(F_GOOD_LAND, 0);
    set_local_word(F_ROAD_TILE_FOUND, 0);
    set_local_word(F_UNPLOWED, 0);
    for (set_local_word(F_I, 0); local_int(F_I) < local_int(F_TILES); increment_local(F_I)) {
        int16_t i = local_int(F_I);
        set_local_word(F_TY, (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + i)) + selected_colony_byte(COLONY_Y));
        set_local_word(F_TX, (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + i)) + selected_colony_byte(COLONY_X));
        if (!c_map_is_inner_tile(local_word(F_TX), local_word(F_TY))) {
            increment_local(F_SEA);
            increment_local(F_POOR);
            continue;
        }
        int16_t type = (int16_t)c_map_terrain_type(local_word(F_TX), local_word(F_TY));
        set_local_word(F_TERRAIN, type);
        if (type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE) {
            increment_local(F_POOR);
            increment_local(F_WATER2);
            increment_local(F_SEA);
            increment_local(F_WATER);
        }
        if ((type >= 8 && type < 16) || (type >= 16 && type < 24)) {
            increment_local(F_FARMS);
            increment_local(F_POOR);
            if (terrain_byte((int16_t)(local_word(F_TERRAIN) & 7), 7) >= 3)
                increment_local(F_GOOD_LAND);
        } else if (terrain_byte(type, 7) >= 3)
            increment_local(F_WATER);
        else if (terrain_byte(type, 7) < 2)
            increment_local(F_POOR);
        set_local_word(F_ROADS, flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD));
        if ((int8_t)selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + local_int(F_I))) >= 0) {
            increment_local(F_WORKED);
            if (local_word(F_ROADS) == 0)
                increment_local(F_UNMANNED);
            if (local_word(F_ROADS) != 0)
                increment_local(F_ROADED);
            if (local_int(F_TERRAIN) <= 7) {
                if (flags_at(F_TX, F_TY) & TILE_PLOWED)
                    increment_local(F_ROAD_TILE_FOUND);
                else
                    increment_local(F_UNPLOWED);
            }
        }
    }
    if (selected_colony_has(DOCKS))
        set_local_word(F_SEA, 0);
    selected_colony_mask_bits(COLONY_AI_FLAGS, 7);
    if ((selected_colony_byte(COLONY_FLAGS) & 0x10) && selected_colony_population() < 0x20) {
        selected_colony_set_bits(COLONY_AI_FLAGS, 0x10);
        selected_colony_mask_bits(COLONY_FLAGS, 0xef);
    }
    if (local_int(F_SOLDIERS) > 0)
        selected_colony_set_bits(COLONY_AI_FLAGS, 0x40);
    {
        int16_t militarism = (int8_t)data_byte((uint16_t)(LEADER_TRAITS + local_int(F_NATION) * LEADER_TRAITS_SIZE + LEADER_MILITARISM));
        int16_t people = (int16_t)(((int16_t)(selected_colony_population() + tile_colonists()) * 3) >> 1);
        set_local_word(F_T82, (int16_t)(people - militarism) - ((int16_t)data_word(TURN) >> 7));
        set_local_word(F_DIVISOR, militarism + 5);
    }
    if (local_int(F_SOLDIERS) != 0)
        set_local_word(F_DIVISOR, local_int(F_DIVISOR) + 1);
    if (local_int(F_REGION_VALUE) == 4)
        decrement_local(F_DIVISOR);
    if (local_int(F_REGION_VALUE) == 0)
        set_local_word(F_T82, local_int(F_T82) + 2);
    if (local_int(F_REGION_VALUE) == 3)
        increment_local(F_T82);
    set_local_word(F_MAX_SOLDIERS, local_int(F_T82) / local_int(F_DIVISOR));
    {
        uint16_t region_flags = (uint16_t)(REGION_FLAGS + local_int(F_REGION));
        if (data_byte(region_flags) == 0 && local_int(F_REGION_VALUE) != 0)
            set_local_word(F_MAX_SOLDIERS, 0);
        if (data_byte(region_flags) & 1) {
            if ((data_byte(region_flags) & 6) && local_int(F_NATION) != 2) {
                if (local_int(F_MAX_SOLDIERS) > 1)
                    set_local_word(F_MAX_SOLDIERS, 1);
            } else if (nation_statistic((uint16_t)(REGION_FIELD_STRENGTH + local_int(F_NATION) * 16), local_int(F_REGION)) >= 2) {
                /* natives about: the nation may provoke them (Spain readily) */
                set_local_word(F_T82, (int16_t)data_word((uint16_t)(NATION_ATTACK + local_int(F_NATION) * 2)) << 1);
                if (local_int(F_NATION) == 2)
                    set_local_word(F_T82, local_int(F_T82) << 1);
                set_local_word(F_T9A, nation_statistic((uint16_t)(REGION_FIELD_STRENGTH + local_int(F_NATION) * 16), local_int(F_REGION)) << 2);
                if (local_int(F_NATION) == 2)
                    set_local_word(F_T9A, local_int(F_T9A) << 1);
                int16_t tribe = (int16_t)data_word(SELECTED_TRIBE);
                if (data_byte((uint16_t)(NATION_STRENGTH + 4 + tribe)) <= local_int(F_T82) &&
                    data_byte((uint16_t)(NATION_REGION_STRENGTH + 0x40 + tribe * 16 + local_int(F_REGION))) < local_int(F_T9A) &&
                    ((int16_t)c_tribe_alarm(tribe, local_word(F_NATION)) > 25 || local_int(F_NATION) == 2))
                    c_nations_add_relation_flags(local_word(F_NATION), data_word(SELECTED_TRIBE_NATION), 2);
            }
        }
    }
    if (local_int(F_MAX_SOLDIERS) > local_int(F_GARRISON))
        selected_colony_set_bits(COLONY_AI_FLAGS, 8);
    if ((int16_t)(local_int(F_MAX_SOLDIERS) + (local_int(F_MAX_SOLDIERS) > 1)) < local_int(F_GARRISON))
        selected_colony_set_bits(COLONY_AI_FLAGS, 4);
    if (local_int(F_TILES) - 1 <= local_int(F_POOR) && local_int(F_FARMS) > 1)
        selected_colony_set_bits(COLONY_AI_FLAGS, 0xa0);
    if (((int16_t)(selected_colony_population() + 3) >> 2) > local_int(F_WATER) && local_int(F_GOOD_LAND) != 0 && local_int(F_FARMS) > 1)
        selected_colony_set_bits(COLONY_AI_FLAGS, 0xa0);
    if (local_int(F_UNMANNED) != 0 || local_int(F_UNPLOWED) != 0)
        selected_colony_set_bits(COLONY_AI_FLAGS, 0x80);
    set_local_word(F_EXPANSION, c_ai_nation_expansion_score(selected_colony_byte(COLONY_NATION)));
    if (selected_colony_population() < 0x20) {
        uint8_t limit = (uint8_t)(c_selected_colony_population_limit() + (uint8_t)(local_word(F_HALL_LEVEL) << 1));
        if ((int8_t)limit > (int8_t)selected_colony_byte(COLONY_POPULATION) &&
            (int16_t)(selected_colony_population() - (local_int(F_HALL_LEVEL) << 1)) < (int16_t)(local_int(F_TILES) - local_int(F_SEA)))
            selected_colony_set_bits(COLONY_AI_FLAGS, 0x10);
    }
    c_crt_memset(BP - F_SPECIALTY_COUNTS, 0, 0x32);
    c_crt_memset(BP - F_JOB_COUNTS, 0, 0x32);
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        set_local_word(F_SPECIALTY, c_selected_colony_colonist_specialty(local_word(F_I)));
        if (!expert(local_int(F_SPECIALTY)))
            set_local_word(F_SPECIALTY, FREE_COLONIST);
        set_local_array_int(F_SPECIALTY_COUNTS, local_int(F_SPECIALTY), local_array_int(F_SPECIALTY_COUNTS, local_int(F_SPECIALTY)) + 1);
    }

    /* the units on its tile join as soldiers, scouts, pioneers when there is room */
    c_selected_colony_count_tile_units();
    if (data_word(SELECTED_COLONY_TILE_COLONISTS) != 0 && (selected_colony_byte(COLONY_AI_FLAGS) & 0x10)) {
        do {
            set_local_word(F_CHANGED, 0);
            for (set_local_word(F_I, selected_colony_population()); !local_word(F_CHANGED) && selected_colony_population() + tile_colonists() > local_int(F_I) && selected_colony_population() < 0x20; increment_local(F_I)) {
                set_local_word(F_JOB, c_selected_colony_colonist_job(local_word(F_I)));
                saved_ax = c_selected_colony_colonist_specialty(local_word(F_I));
                set_local_word(F_SPECIALTY, saved_ax);
                if (local_int(F_JOB) == JOB_SOLDIER || local_int(F_JOB) == JOB_DRAGOON) {
                    if (local_int(F_SOLDIERS) >= 0 || (selected_colony_byte(COLONY_AI_FLAGS) & 8)) {
                        if (c_specialty_is_expert(saved_ax) && local_int(F_SPECIALTY) != VETERAN_SOLDIER &&
                            (local_word(F_U40) != 0 || local_word(F_U3C) != 0))
                            goto join;
                        if (!(selected_colony_byte(COLONY_AI_FLAGS) & 4))
                            goto other_jobs;
                    }
                join:
                    set_job(local_int(F_I), 0x12);
                    increment_local(F_SOLDIERS);
                    set_local_word(F_CHANGED, 1);
                    selected_colony_mask_bits(COLONY_AI_FLAGS, 0xfb);
                    if (local_word(F_U3C) == 0) {
                        if (local_word(F_U40) != 0)
                            decrement_local(F_U40);
                    } else
                        decrement_local(F_U3C);
                }
            other_jobs:
                if (local_int(F_JOB) == 0x14 &&
                    (((selected_colony_byte(COLONY_AI_FLAGS) & 0x80) && local_word(F_HAS_TOOLS) == 0) || local_int(F_REGION_VALUE) == 0)) {
                    set_job(local_int(F_I), 0x12);
                    set_local_word(F_HAS_TOOLS, 1);
                    set_local_word(F_CHANGED, 1);
                }
                if (local_int(F_JOB) == 0x16 && (local_int(F_REGION_VALUE) == 0 || selected_colony_goods(HORSES) < 0x34)) {
                    set_job(local_int(F_I), 0x12);
                    set_local_word(F_CHANGED, 1);
                }
                if (local_int(F_JOB) == 0x13) {
                    set_job(local_int(F_I), 0x12);
                    set_local_word(F_CHANGED, 1);
                }
            }
        } while (local_word(F_CHANGED));
    }

    /* a colonist leaves to be a scout, pioneer, soldier or dragoon */
    if (selected_colony_population() > 1) {
        set_local_word(F_NEW_JOB, 0x13);
        set_local_word(F_LEVEL, 0);
        if (selected_colony_goods(HORSES) >= 0x66) {
            if (selected_colony_population() >= 10 || (int8_t)c_selected_colony_population_limit() <= (int8_t)selected_colony_byte(COLONY_POPULATION)) {
                if (!(selected_colony_byte(COLONY_AI_FLAGS) & 0x10)) {
                    set_local_word(F_NEW_JOB, 0x16);
                    set_local_word(F_LEVEL, 1);
                }
            }
        }
        if (local_int(F_REGION_VALUE) == 0 && selected_colony_population() > 10 && random_up_to(3) == 0 && !(selected_colony_byte(COLONY_AI_FLAGS) & 0x10))
            set_local_word(F_EXPEDITION, 1);
        else
            set_local_word(F_EXPEDITION, 0);
        if (local_word(F_EXPEDITION) && nation_unit_type_count(local_int(F_NATION), PIONEER) == 0 && local_word(F_EXPANSION) != 0 && selected_colony_goods(TOOLS) >= 20) {
            set_local_word(F_NEW_JOB, 0x14);
            set_local_word(F_LEVEL, 1);
        }
        if (((selected_colony_byte(COLONY_AI_FLAGS) & 0x48) || local_word(F_EXPEDITION)) && selected_colony_goods(MUSKETS) >= 50) {
            set_local_word(F_NEW_JOB, 0x15);
            if (selected_colony_goods(HORSES) >= 0x34)
                set_local_word(F_NEW_JOB, 0x17);
            set_local_word(F_LEVEL, 1);
        }
        if (local_word(F_LEVEL)) {
            set_local_word(F_EXPERT_JOB, local_word(F_NEW_JOB));
            if (local_int(F_NEW_JOB) == 0x17)
                set_local_word(F_EXPERT_JOB, 0x15);
            set_local_word(F_BEST_SCORE, -1);
            set_local_word(F_BEST, -1);
            for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
                set_local_word(F_POOR, 0);
                saved_ax = c_selected_colony_colonist_specialty(local_word(F_I));
                set_local_word(F_SPECIALTY, saved_ax);
                if (local_int(F_SPECIALTY) == local_int(F_EXPERT_JOB))
                    set_local_word(F_POOR, 4);
                else if (!c_specialty_is_expert(saved_ax))
                    increment_local(F_POOR);
                else if (local_int(F_EXPERT_JOB) == 0x15 && !(selected_colony_byte(COLONY_AI_FLAGS) & 0x40))
                    set_local_word(F_POOR, -99);
                if (local_int(F_SPECIALTY) == INDENTURED_SERVANT)
                    increment_local(F_POOR);
                if (local_int(F_SPECIALTY) == PETTY_CRIMINAL)
                    set_local_word(F_POOR, local_int(F_POOR) + 2);
                if (local_int(F_SPECIALTY) == INDIAN_CONVERT)
                    continue;
                if (local_int(F_POOR) >= local_int(F_BEST_SCORE)) {
                    set_local_word(F_BEST_SCORE, local_word(F_POOR));
                    set_local_word(F_BEST, local_word(F_I));
                }
            }
            if (local_int(F_BEST) >= 0) {
                /* (the specialty tested is the last colonist's) */
                if (expert(local_int(F_SPECIALTY)) && local_int(F_EXPERT_JOB) != local_int(F_SPECIALTY))
                    c_selected_colony_set_colonist_specialty(local_word(F_BEST), NO_SPECIALTY);
                set_job(local_int(F_BEST), local_int(F_NEW_JOB));
            }
        }
    }

    /* the goods it wants brought */
    c_selected_colony_count_tile_units();
    v = (int16_t)(((int8_t)data_byte((uint16_t)(LEADER_TRAITS + local_int(F_NATION) * LEADER_TRAITS_SIZE + LEADER_AGGRESSION)) + 2) * 50);
    c_selected_colony_set_wanted_cargo(MUSKETS, v > selected_colony_goods(MUSKETS));
    set_local_word(F_WANTS_MUSKETS, selected_colony_byte(COLONY_AI_WANTED_CARGO) == MUSKETS);
    set_local_word(F_WANT_1BE, selected_colony_goods(TRADE_GOODS) < 100 && data_byte((uint16_t)(AI_CARGO_VALUES + local_int(F_NATION) * 16 + TRADE_GOODS)) <= 3 &&
                       (selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN));
    c_selected_colony_set_wanted_cargo(TRADE_GOODS, local_word(F_WANT_1BE));
    c_selected_colony_set_wanted_cargo(HORSES, selected_colony_goods(HORSES) < 50);
    set_local_word(F_WANT_1BC, local_word(F_HAS_TOOLS) == 0 && (selected_colony_byte(COLONY_AI_FLAGS) & 0x80));
    c_selected_colony_set_wanted_cargo(TOOLS, local_word(F_WANT_1BC));
    if (local_int(F_SOLDIERS) > 0 && selected_colony_goods(MUSKETS) < 50)
        v = 1;
    else if (selected_colony_byte(0x8e) == 1 && selected_colony_goods(MUSKETS) < 50 && selected_colony_byte(COLONY_AI_WANTED_CARGO) != TOOLS)
        v = 1;
    else if ((selected_colony_byte(COLONY_AI_FLAGS) & 8) && selected_colony_goods(MUSKETS) < 50 && selected_colony_byte(COLONY_AI_WANTED_CARGO) != TOOLS)
        v = 1;
    else
        v = local_word(F_WANTS_MUSKETS) != 0 && selected_colony_byte(COLONY_AI_WANTED_CARGO) == MUSKETS;
    set_local_word(F_WANT_1C0, v);
    c_selected_colony_set_wanted_cargo(MUSKETS, local_word(F_WANT_1C0));
    if (local_word(F_SOLDIERS) == 0 && selected_colony_goods(MUSKETS) >= 200 && data_byte((uint16_t)(selected_nation_record() + 0x49)) < 20) {
        set_data_byte((uint16_t)(selected_nation_record() + 0x49), (uint8_t)(data_byte((uint16_t)(selected_nation_record() + 0x49)) + 1));
        set_selected_colony_goods(MUSKETS, selected_colony_goods(MUSKETS) - 50);
    }
    set_data_byte(SELECTED_COLONY_REACH_CACHED, 0);
    c_selected_colony_cache_tiles_in_reach();

    /* tools bought; a road toward a neighbour */
    if (((selected_colony_byte(COLONY_AI_FLAGS) & 0x80) || (int16_t)data_word(TURN) % 10 == 0) && local_word(F_HAS_TOOLS) == 0) {
        set_local_word(F_PRICE, 20 * data_byte((uint16_t)(AI_CARGO_VALUES + selected_colony_byte(COLONY_NATION) * 16 + TOOLS)));
        if ((int32_t)(int16_t)local_word(F_PRICE) <= selected_nation_gold()) {
            selected_nation_add_gold(-(int32_t)(int16_t)local_word(F_PRICE));
            c_european_market_record_purchase(TOOLS, 20);
            set_selected_colony_goods(TOOLS, selected_colony_goods(TOOLS) + 20);
            set_local_word(F_HAS_TOOLS, 1);
        }
    }
    set_local_word(F_TOOLS_USED, 0);
    if (local_word(F_HAS_TOOLS) && (int16_t)data_word(TURN) % 7 == 0 && c_ai_colony_build_road_to_neighbour()) {
        v = selected_colony_goods(TOOLS) > 20 ? 20 : selected_colony_goods(TOOLS);
        set_selected_colony_goods(TOOLS, selected_colony_goods(TOOLS) - v);
        set_selected_colony_byte(COLONY_UNKNOWN_8C, 0);
        set_local_word(F_TOOLS_USED, 1);
    }

    /* a road or plowing on one of its tiles */
    if (!(selected_colony_byte(COLONY_AI_FLAGS) & 0x80) || !local_word(F_HAS_TOOLS) || (int16_t)data_word(TURN) % 7 == 0)
        goto colonists;
    set_local_word(F_BEST, -1);
    set_local_word(F_BEST_SCORE, -1);
    for (set_local_word(F_INDEX, 0); local_int(F_INDEX) < local_int(F_TILES); increment_local(F_INDEX)) {
        int16_t i = local_int(F_INDEX);
        int16_t dy = (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + i));
        int16_t dx = (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + i));
        set_local_word(F_TY, dy + selected_colony_byte(COLONY_Y));
        set_local_word(F_X, dx + 2);
        set_local_word(F_Y, dy + 2);
        set_local_word(F_TX, dx + selected_colony_byte(COLONY_X));
        if (!c_map_is_inner_tile(local_word(F_TX), local_word(F_TY)) || c_map_is_water(local_word(F_TX), local_word(F_TY)))
            continue;
        if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + local_int(F_X) * 5 + local_int(F_Y))) != 0)
            continue;
        set_local_word(F_TERRAIN, c_map_terrain_type(local_word(F_TX), local_word(F_TY)));
        set_local_word(F_RESOURCE, c_map_special_resource(local_word(F_TX), local_word(F_TY)));
        set_local_word(F_SCORE, terrain_byte(local_int(F_TERRAIN), 5));
        if (local_int(F_RESOURCE) != -1)
            set_local_word(F_SCORE, data_byte((uint16_t)(RESOURCE_TILE_VALUES + local_int(F_RESOURCE))));
        if ((selected_colony_byte(COLONY_AI_FLAGS) & 0x20) && local_int(F_TERRAIN) >= 8 && local_int(F_TERRAIN) < 0x18)
            set_local_word(F_SCORE, local_int(F_SCORE) << 1);
        else {
            int8_t worker = (int8_t)selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + local_int(F_INDEX)));
            if (worker >= 0) {
                set_local_word(F_JOB, c_selected_colony_colonist_job(worker));
                uint16_t flags = flags_at(F_TX, F_TY);
                if (!(flags & (local_int(F_JOB) < 4 ? TILE_PLOWED : TILE_HAS_SETTLEMENT | TILE_ROAD)))
                    set_local_word(F_SCORE, local_int(F_SCORE) << 1);
            }
            if ((flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD)) && (flags_at(F_TX, F_TY) & TILE_PLOWED))
                continue;
        }
        set_local_word(F_CLAIMANT, (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + local_int(F_X) * 5 + local_int(F_Y))));
        if (local_int(F_CLAIMANT) >= 0) {
            set_local_word(F_ALARM, c_tribe_alarm(local_word(F_CLAIMANT), local_word(F_NATION)));
            set_local_word(F_ALARM, 4 - local_int(F_ALARM));
            if (local_int(F_RESOURCE) != -1)
                set_local_word(F_ALARM, local_int(F_ALARM) << 1);
            if ((data_byte((uint16_t)(REGION_FLAGS + local_int(F_REGION))) & 1) && !(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN)) {
                if (!(selected_colony_byte(COLONY_AI_FLAGS) & 0x20))
                    continue;
                set_local_word(F_ALARM, local_int(F_ALARM) << 1);
            }
            if (selected_nation_gold() >= 2000)
                v = (int16_t)(local_int(F_ALARM) >> 1);
            else
                v = (int16_t)(local_int(F_ALARM) << 1);
            set_local_word(F_SCORE, local_int(F_SCORE) - v);
        }
        if (local_int(F_SCORE) > local_int(F_BEST_SCORE)) {
            set_local_word(F_BEST_SCORE, local_word(F_SCORE));
            set_local_word(F_BEST, local_word(F_INDEX));
        }
    }
    if (local_int(F_BEST) < 0)
        goto colonists;
    set_local_word(F_TX, (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + local_int(F_BEST))) + selected_colony_byte(COLONY_X));
    set_local_word(F_TY, (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + local_int(F_BEST))) + selected_colony_byte(COLONY_Y));
    set_local_word(F_OWNERS_FREE, 1);
    for (set_local_word(F_INDEX, 0); local_int(F_INDEX) < 8; increment_local(F_INDEX)) {
        set_local_word(F_Y, direction_dy(local_int(F_INDEX)) + local_int(F_TY));
        set_local_word(F_X, direction_dx(local_int(F_INDEX)) + local_int(F_TX));
        set_local_word(F_NATION, c_map_owner_nation(local_word(F_X), local_word(F_Y)));    /* (the nation's local reused) */
        if (local_int(F_NATION) >= 0 && local_int(F_NATION) < EUROPEAN_NATION_COUNT && is_human_player(local_int(F_NATION)))
            set_local_word(F_OWNERS_FREE, 0);
    }
    if ((uint16_t)selected_colony_byte(COLONY_NATION) == U16(c_map_owner_nation(local_word(F_TX), local_word(F_TY))))
        set_local_word(F_OWNERS_FREE, 1);
    if (local_word(F_OWNERS_FREE) == 0)
        goto colonists;
    set_local_word(F_TERRAIN, c_map_terrain_type(local_word(F_TX), local_word(F_TY)));
    set_local_word(F_POOR, terrain_byte(local_int(F_TERRAIN), 4) + 2);
    set_local_word(F_PLOW, ((local_int(F_TERRAIN) >= 8 && local_int(F_TERRAIN) < 16) || (local_int(F_TERRAIN) >= 16 && local_int(F_TERRAIN) < 0x18)) &&
                   (selected_colony_byte(COLONY_AI_FLAGS) & 0x20));
    if (local_word(F_PLOW))
        set_local_word(F_POOR, local_int(F_POOR) + 2);
    if ((int8_t)selected_colony_byte(COLONY_UNKNOWN_8C) < (int8_t)(uint8_t)local_word(F_POOR))
        goto colonists;
    set_local_word(F_UNIT, c_colony_gun_unit_create(unit_type_byte(PIONEER, UNIT_TYPE_ICON), local_word(F_TX), local_word(F_TY), selected_colony_byte(COLONY_NATION), 0));
    set_unit_byte(local_int(F_UNIT), UNIT_WORK_TURNS, 0x63);
    if (local_word(F_PLOW))
        goto plow;
    set_local_word(F_JOB, -1);
    if ((int8_t)selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + local_int(F_BEST))) >= 0)
        set_local_word(F_JOB, c_selected_colony_colonist_job((int8_t)selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + local_int(F_BEST)))));
    if (local_int(F_JOB) >= 0 && local_int(F_JOB) < 4 && !(flags_at(F_TX, F_TY) & TILE_PLOWED))
        goto plow;
    if (local_int(F_JOB) >= 4 && !(flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD)))
        goto road;
    if (local_int(F_TERRAIN) >= 2 && local_int(F_TERRAIN) <= 7) {
        if (flags_at(F_TX, F_TY) & TILE_PLOWED)
            goto pioneer_done;
        goto plow;
    }
    if (flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD))
        goto pioneer_done;
road:
    c_unit_work_road(local_word(F_UNIT));
    goto worked;
plow:
    c_unit_work_plow(local_word(F_UNIT));
worked:
    set_local_word(F_TOOLS_USED, 1);
pioneer_done:
    c_colony_gun_unit_delete();
    if (local_word(F_TOOLS_USED)) {
        v = selected_colony_goods(TOOLS) > 20 ? 20 : selected_colony_goods(TOOLS);
        set_selected_colony_goods(TOOLS, selected_colony_goods(TOOLS) - v);
        set_selected_colony_byte(COLONY_UNKNOWN_8C, 0);
    }

colonists:
    /* every colonist is taken off its job, then placed again */
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        set_local_array_int(F_SPECIALTIES, local_int(F_I), c_selected_colony_colonist_specialty(local_word(F_I)));
        set_local_array_int(F_PLACED, local_int(F_I), 0);
        c_selected_colony_set_colonist_experience(local_word(F_I), 0);
        set_job(local_int(F_I), 0x12);
    }
    for (set_local_word(F_I, 0); local_int(F_I) < COLONY_TILES; increment_local(F_I))
        set_selected_colony_byte((uint16_t)(COLONY_TILE_WORKERS + local_int(F_I)), 0xff);
    for (set_local_word(F_I, 0); local_int(F_I) < 0x13; increment_local(F_I))
        set_local_array_int(F_AVAILABLE, local_int(F_I), c_selected_colony_job_availability(local_word(F_I)));
    c_crt_memset(selected_colony() + COLONY_TILE_WORKERS, 0xffff, COLONY_TILES);
    c_selected_colony_compute_production();
    set_local_word(F_SMALL, selected_colony_population() < local_int(F_TILES) * 2);
    set_local_word(F_HORSES_ROOM, selected_colony_goods(HORSES) > 1 && selected_colony_goods(HORSES) < local_int(F_CAPACITY));
    set_local_word(F_NEED_FOOD, local_word(F_SMALL) || local_word(F_HORSES_ROOM));
    if (local_word(F_NEED_FOOD) == 0 && selected_colony_goods(FOOD) >= 0x4b)
        goto planning;
    /* farmers and fishermen on the best food tiles */
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        if (local_word(F_SMALL) == 0 && production_of(FOOD) > (int16_t)data_word(DEMAND) && local_word(F_HORSES_ROOM) == 0)
            goto food_passes;
        if (local_array_int(F_PLACED, local_int(F_I)) != 0)
            continue;
        v = local_array_int(F_SPECIALTIES, local_int(F_I));
        if (v != EXPERT_FARMER && (v != EXPERT_FISHERMAN || !selected_colony_has(DOCKS)))
            continue;
        if (place(local_int(F_I), local_array_int(F_SPECIALTIES, local_int(F_I))) != 0)
            continue;
        if (best_production() < 3)
            goto give_up;
        set_local_array_int(F_PLACED, local_int(F_I), 1);
        c_selected_colony_compute_production();
    }
food_passes:
    for (set_local_word(F_PASS, 0); local_int(F_PASS) < 2; increment_local(F_PASS))
        for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
            int16_t short_food = (int16_t)data_word(DEMAND_BEYOND_PRODUCTION);
            if (!((short_food != 0 && selected_colony_goods(FOOD) <= (int16_t)(short_food << 4)) || local_word(F_NEED_FOOD) != 0))
                break;
            if (local_array_int(F_PLACED, local_int(F_I)) != 0)
                continue;
            set_local_word(F_T82, selected_colony_goods(FOOD) > (int16_t)((int16_t)data_word(DEMAND_BEYOND_PRODUCTION) << 4));
            if (expert(local_array_int(F_SPECIALTIES, local_int(F_I)))) {
                if (local_word(F_T82) != 0 || local_word(F_PASS) == 0)
                    continue;
            }
            if (local_word(F_T82) != 0 && local_word(F_PASS) == 0 && local_array_int(F_SPECIALTIES, local_int(F_I)) != INDIAN_CONVERT)
                continue;
            if (place(local_int(F_I), -1) != 0)
                continue;
            if (best_production() < 3)
                goto give_up;
            if (local_word(F_T82) != 0 && best_production() < 5)
                goto give_up;
            set_local_array_int(F_PLACED, local_int(F_I), 1);
            c_selected_colony_compute_production();
        }
    goto planning;
give_up:
    c_selected_colony_free_colonist_tile(local_word(F_I));
    set_job(local_int(F_I), 0x12);
planning:
    set_data_word(AI_COLONY_PLANNING, 1);
    if (local_word(F_SEA) != 0 && local_int(F_TILES) - local_int(F_SEA) <= selected_colony_population())
        goto lumber;
    if ((int8_t)c_selected_colony_population_limit() <= (int8_t)selected_colony_byte(COLONY_POPULATION))
        goto lumber;
    /* the best tile for one more colonist */
    set_local_word(F_BEST_SCORE, -1);
    set_local_word(F_BEST, -1);
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        if (local_array_int(F_PLACED, local_int(F_I)) != 0 || place(local_int(F_I), -2) != 0)
            continue;
        set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) << 2));
        if (!expert(local_array_int(F_SPECIALTIES, local_int(F_I))))
            set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) + 1));
        if (local_array_int(F_SPECIALTIES, local_int(F_I)) == (int16_t)data_word(BEST_TILE_SCORE + 2))
            set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) + 2));
        if ((int16_t)data_word(BEST_TILE_SCORE) > local_int(F_BEST_SCORE) && best_production() >= 2) {
            set_local_word(F_BEST_SCORE, data_word(BEST_TILE_SCORE));
            set_local_word(F_BEST, local_word(F_I));
        }
    }
    if (local_int(F_BEST) >= 0 && place(local_int(F_BEST), -1) == 0) {
        set_local_array_int(F_PLACED, local_int(F_BEST), 1);
        c_selected_colony_compute_production();
        if (c_selected_colony_colonist_job(local_word(F_BEST)) == 5)
            set_local_word(F_LUMBERJACK, 1);
    }
lumber:
    /* a lumberjack, then carpenters */
    set_local_word(F_LUMBER_LEFT, 0);
    if (selected_colony_byte(0x1d) & 0x80)
        goto experts;
    set_local_word(F_LUMBER_LEFT, 1);
    if (local_word(F_LUMBERJACK) == 0 && selected_colony_goods(LUMBER) < 10)
        for (set_local_word(F_PASS, 0); local_int(F_PASS) < 3; increment_local(F_PASS))
            for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I) && production_of(LUMBER) == 0; increment_local(F_I)) {
                if (local_array_int(F_PLACED, local_int(F_I)) != 0)
                    continue;
                if (local_int(F_PASS) == 0) {
                    if (local_array_int(F_SPECIALTIES, local_int(F_I)) != EXPERT_LUMBERJACK)
                        continue;
                } else if (local_int(F_PASS) == 1) {
                    if (expert(local_array_int(F_SPECIALTIES, local_int(F_I))))
                        continue;
                }
                if (place(local_int(F_I), 5) != 0)
                    continue;
                set_local_array_int(F_PLACED, local_int(F_I), 1);
                set_local_word(F_LUMBERJACK, 1);
                c_selected_colony_compute_production();
            }
    if (local_word(F_LUMBERJACK) == 0 && selected_colony_goods(LUMBER) < 2 && (data_byte(TURN) & 7) == 0) {
        set_selected_colony_goods(LUMBER, selected_colony_goods(LUMBER) + 100);
        if (selected_nation_gold() >= 200)
            selected_nation_add_gold(-200);
    }
    set_local_word(F_TOTAL, selected_colony_goods(LUMBER) + production_of(LUMBER));
    if (local_int(F_TOTAL) >= 2)
        for (set_local_word(F_PASS, 0); local_int(F_PASS) < 4; increment_local(F_PASS))
            for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I) && production_of(PRODUCTION_HAMMERS) == 0; increment_local(F_I)) {
                if (local_array_int(F_PLACED, local_int(F_I)) != 0)
                    continue;
                v = local_array_int(F_SPECIALTIES, local_int(F_I));
                if (local_int(F_PASS) == 0 ? v != MASTER_CARPENTER
                                    : local_int(F_PASS) == 1 ? v != NO_SPECIALTY : local_int(F_PASS) == 2 ? v != INDENTURED_SERVANT : 0)
                    continue;
                if (v == PETTY_CRIMINAL || v == INDENTURED_SERVANT)
                    c_selected_colony_set_colonist_specialty(local_word(F_I), NO_SPECIALTY);
                if (!expert(local_array_int(F_SPECIALTIES, local_int(F_I))) && local_array_int(F_SPECIALTY_COUNTS, MASTER_CARPENTER) == 0 && selected_colony_population() >= 6 &&
                    random_up_to((int16_t)(16 - data_byte(DIFFICULTY))) == 0)
                    c_selected_colony_set_colonist_specialty(local_word(F_I), MASTER_CARPENTER);
                set_job(local_int(F_I), 0xd);
                set_local_array_int(F_JOB_COUNTS, 13, local_array_int(F_JOB_COUNTS, 13) + 1);
                set_local_array_int(F_PLACED, local_int(F_I), 1);
                c_selected_colony_compute_production();
            }
experts:
    /* the experts of raw goods on their tiles */
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        if (local_array_int(F_PLACED, local_int(F_I)) != 0 || !expert(local_array_int(F_SPECIALTIES, local_int(F_I))))
            continue;
        v = local_array_int(F_SPECIALTIES, local_int(F_I));
        if (v >= 9 || v == EXPERT_FARMER || v == EXPERT_FISHERMAN)
            continue;
        if (v == EXPERT_LUMBERJACK) {
            if (local_word(F_LUMBER_LEFT) == 0)
                set_local_word(F_LUMBER_LEFT, 1);
            else if (!(selected_colony_byte(COLONY_AI_FLAGS) & 0x20) && data_word(DEMAND_BEYOND_STOCK + 2 * LUMBER) == 0)
                continue;
        }
        if (selected_colony_goods(v) > local_int(F_CAPACITY))
            continue;
        if (place(local_int(F_I), v) != 0)
            continue;
        set_local_array_int(F_PLACED, local_int(F_I), 1);
        c_selected_colony_compute_production();
    }
    /* the experts of the buildings in them */
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        if (local_array_int(F_PLACED, local_int(F_I)) != 0 || !expert(local_array_int(F_SPECIALTIES, local_int(F_I))))
            continue;
        v = local_array_int(F_SPECIALTIES, local_int(F_I));
        if (v < 9 || v >= 0x13 || local_array_int(F_AVAILABLE, v) == 0 || local_array_int(F_JOB_COUNTS, v) >= 3)
            continue;
        set_local_word(F_WORKS, 0);
        switch (v) {
        case MASTER_DISTILLER: case MASTER_TOBACCONIST: case MASTER_WEAVER: case MASTER_FUR_TRADER:
        case MASTER_BLACKSMITH: case MASTER_GUNSMITH: {
            int16_t from = (int8_t)data_byte((uint16_t)(CARGO_MADE_FROM + v));
            set_local_word(F_T82, from);
            if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * from)) != 0)
                break;
            if (selected_colony_goods(from) > 0 || production_of(from) != 0)
                set_local_word(F_WORKS, 1);
            break;
        }
        case FIREBRAND_PREACHER:
            set_local_word(F_WORKS, !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE));
            if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
                set_local_array_int(F_SPECIALTIES, local_int(F_I), NO_SPECIALTY);
                c_selected_colony_set_colonist_specialty(local_word(F_I), NO_SPECIALTY);
                decrement_local(F_SPECIALTY_COUNTS - 2 * FIREBRAND_PREACHER);
                continue;
            }
            break;
        case ELDER_STATESMAN:
            set_local_word(F_WORKS, !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE));
            break;
        case MASTER_CARPENTER:
            if ((selected_colony_byte(0x1d) & 0x80) && local_array_int(F_SPECIALTY_COUNTS, MASTER_CARPENTER) > 1) {
                set_local_array_int(F_SPECIALTIES, local_int(F_I), NO_SPECIALTY);
                c_selected_colony_set_colonist_specialty(local_word(F_I), NO_SPECIALTY);
                decrement_local(F_SPECIALTY_COUNTS - 2 * MASTER_CARPENTER);
                continue;
            }
            if (data_word(DEMAND_BEYOND_STOCK + 2 * LUMBER) != 0)
                break;
            if ((uint16_t)(selected_colony_goods(LUMBER) + production_of(LUMBER)) != 0)
                set_local_word(F_WORKS, 1);
            break;
        default:
            break;
        }
        if (local_word(F_WORKS) == 0)
            continue;
        set_job(local_int(F_I), local_array_int(F_SPECIALTIES, local_int(F_I)));
        v = local_array_int(F_SPECIALTIES, local_int(F_I));
        set_local_array_int(F_JOB_COUNTS, v, local_array_int(F_JOB_COUNTS, v) + 1);
        set_local_array_int(F_PLACED, local_int(F_I), 1);
        c_selected_colony_compute_production();
    }
    /* the others: the job (or tile) whose output is worth most */
    for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
        if (local_array_int(F_PLACED, local_int(F_I)) != 0)
            continue;
        place(local_int(F_I), -2);
        set_local_word(F_BEST_SCORE, 0);
        set_local_word(F_JOB, 0xd);
        for (set_local_word(F_INDEX, 9); local_int(F_INDEX) < 0x13; increment_local(F_INDEX)) {
            int16_t job = local_int(F_INDEX);
            if (local_array_int(F_AVAILABLE, job) == 0 || job == 0x12 || local_array_int(F_JOB_COUNTS, job) >= 3)
                continue;
            set_job(local_int(F_I), job);
            set_local_word(F_OUTPUT, (int8_t)data_byte((uint16_t)(JOB_CARGOS + job)));
            if (job == 0xf)
                set_local_word(F_OUTPUT, 0xe);
            if (job == 0xd)
                set_local_word(F_OUTPUT, 5);
            if (local_int(F_OUTPUT) >= 0) {
                int16_t c = local_int(F_OUTPUT);
                set_local_word(F_LEFT, (int16_t)(selected_colony_goods(c) - (int16_t)data_word((uint16_t)(DEMAND + 2 * c))) + production_of(c));
                if (local_int(F_LEFT) < 0)
                    continue;
                if (local_int(F_LEFT) == 0)
                    increment_local(F_LEFT);
            }
            set_local_word(F_POOR, c_selected_colony_colonist_production(local_word(F_I), BP - F_BEST));
            if (local_int(F_POOR) > local_int(F_LEFT))
                set_local_word(F_POOR, local_word(F_LEFT));
            if (local_int(F_BEST) < 0x10) {
                int16_t c = local_int(F_BEST);
                uint16_t index = (uint16_t)(selected_colony_byte(COLONY_NATION) * 16 + c);
                set_local_word(F_DIVISOR, data_byte((uint16_t)(AI_CARGO_VALUES + index)));
                if (c != MUSKETS && c != TOOLS)
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) - data_byte((uint16_t)(AI_CARGO_COSTS + index)));
                if (local_int(F_BEST) == TOOLS || local_int(F_BEST) == MUSKETS) {
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) + 4);
                    if ((int16_t)data_word(TURN) >= 0x32 &&
                        data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION))) <=
                            data_byte((uint16_t)(NATION_RANKS + local_int(F_NATION))))
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                }
            } else {
                set_local_word(F_DIVISOR, 3);
                if (local_int(F_INDEX) == 0x11) {
                    /* liberty bells */
                    set_local_word(F_DIVISOR, (int16_t)(c_selected_colony_building_level(PRINTING_PRESS) << 2) + local_int(F_TORIES) + 7);
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) + (selected_colony_byte(0x96) << 2));
                    if (local_int(F_TORIES) >= 10)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                    if (c_nation_has_founding_father(selected_colony_byte(COLONY_NATION), THOMAS_JEFFERSON))
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                    if ((int16_t)data_word(YEAR) < 0x604)
                        set_local_word(F_DIVISOR, 0);
                    if ((int16_t)data_word(YEAR) > 0x640)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                    if ((int16_t)data_word(YEAR) > 0x6a4)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
                        set_local_word(F_DIVISOR, 0);
                    if (selected_colony_population() <= 3)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) >> 1);
                    if (selected_colony_population() < 6)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) >> 1);
                    uint8_t own = data_byte((uint16_t)(NATION_RANKS + local_int(F_NATION)));
                    uint8_t player = data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION)));
                    if (player < own)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) >> 1);
                    if (player > own)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) << 1);
                    if (data_byte(selected_nation_record()) & 4)
                        set_local_word(F_DIVISOR, local_int(F_DIVISOR) >> 1);
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) - production_of(local_int(F_BEST)));
                    set_local_word(F_DIVISOR, c_clamp(local_word(F_DIVISOR), 1, 100));
                }
                if (local_int(F_INDEX) == 0xd) {
                    /* hammers */
                    v = (int16_t)(5 - (int16_t)((uint16_t)production_of(local_int(F_BEST)) / 3));
                    set_local_word(F_DIVISOR, v);
                    if (selected_colony_byte(0x1d) & 0x80) {
                        v = (int16_t)(v >> 1);
                        set_local_word(F_DIVISOR, v);
                    }
                    set_local_word(F_DIVISOR, v < 1 ? 1 : v);
                }
                if (local_int(F_INDEX) == 0x10) {
                    /* crosses */
                    v = (int16_t)(((uint16_t)production_of(local_int(F_BEST)) >> 1) + (int16_t)data_word(TURN) / 100 - 6);
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) - v);
                    set_local_word(F_DIVISOR, local_int(F_DIVISOR) < 1 ? 1 : local_int(F_DIVISOR));
                }
            }
            set_local_word(F_POOR, (int16_t)(((int16_t)(local_int(F_POOR) << 3) + 5) * local_int(F_DIVISOR)));
            if (local_int(F_POOR) > local_int(F_BEST_SCORE)) {
                set_local_word(F_BEST_SCORE, local_word(F_POOR));
                set_local_word(F_JOB, local_word(F_INDEX));
            }
        }
        set_job(local_int(F_I), 0x12);
        if ((int16_t)data_word(BEST_TILE_SCORE) >= local_int(F_BEST_SCORE)) {
            place(local_int(F_I), -1);
            if (data_word(BEST_TILE_PRODUCTION) != 0)
                goto next_colonist;
            if (selected_colony_has(CHURCH) && c_selected_colony_meets_demand(5) && local_array_int(F_JOB_COUNTS, 16) < 3)
                set_local_word(F_JOB, 0x10);
            else
                set_local_word(F_JOB, 0xd);
        }
        set_job(local_int(F_I), local_int(F_JOB));
        set_local_array_int(F_JOB_COUNTS, local_int(F_JOB), local_array_int(F_JOB_COUNTS, local_int(F_JOB)) + 1);
    next_colonist:
        c_selected_colony_compute_production();
    }

    /* what it builds */
    set_local_word(F_FARMING, (int16_t)(c_selected_colony_count_job(0) + c_selected_colony_count_job(8)));
    set_local_word(F_FARMERS_FISHERS, (int16_t)(c_selected_colony_count_specialty(0) + c_selected_colony_count_specialty(8)));
    selected_colony_mask_bits(0x1d, 0x7f);
    set_selected_colony_byte(COLONY_PRODUCING, 0xff);
    set_local_word(F_BUILD_DOCKS, 0);
    set_local_word(F_EXPERTS, 0);
    set_local_word(F_TEACHING, 0);
    for (set_local_word(F_I, 0); selected_colony_population() + tile_colonists() > local_int(F_I); increment_local(F_I)) {
        if (selected_colony_population() <= local_int(F_I))
            saved_ax = c_selected_colony_colonist_specialty(local_word(F_I));
        else
            saved_ax = (uint16_t)local_array_int(F_SPECIALTIES, local_int(F_I));
        set_local_word(F_SPECIALTY, saved_ax);
        if (!c_specialty_is_expert(saved_ax))
            continue;
        increment_local(F_EXPERTS);
        v = (int16_t)((int16_t)data_word((uint16_t)(JOBS + JOB_SKILL + (local_int(F_SPECIALTY) << JOB_SIZE_SHIFT))) % 4);
        if (v < local_int(F_TEACHING))
            v = local_int(F_TEACHING);
        set_local_word(F_TEACHING, v);
    }
    if ((int16_t)(int8_t)((int8_t)selected_colony_byte(COLONY_POPULATION) >> 1) < local_int(F_FARMING) && local_int(F_FARMING) > 1)
        set_local_word(F_BUILD_DOCKS, 1);
    if (data_word(DEMAND_BEYOND_STOCK) != 0)
        set_local_word(F_BUILD_DOCKS, 1);
    if (local_int(F_TILES) - local_int(F_SEA) <= selected_colony_population() || (local_word(F_SEA) != 0 && local_word(F_BUILD_DOCKS) != 0)) {
        if (!try_build(DOCKS)) {
            set_local_word(F_BUILD_DOCKS, 0);
            goto school;
        }
    }
    if (!try_build(STOCKADE))
        goto school;
    if (selected_colony_goods(HORSES) >= 2 && !try_build(STABLE))
        goto school;
    if (selected_colony_population() < 4)
        goto done_building;
    v = (int16_t)(int8_t)((int16_t)selected_colony_population() / 6);
    set_local_word(F_STORAGE, v);
    if ((uint8_t)v > selected_colony_byte(COLONY_STORAGE_LEVEL) && selected_colony_byte(COLONY_STORAGE_LEVEL) < 1 && !try_build(WAREHOUSE_EXPANSION))
        goto school;
    if (selected_colony_population() >= 6) {
        if ((selected_colony_byte(COLONY_AI_FLAGS) & 3) ||
            (int16_t)(nation_statistic(NATION_WARSHIPS, (int16_t)data_word(PLAYER_NATION)) - 2) > (int16_t)nation_statistic(NATION_WARSHIPS, local_int(F_NATION)) ||
            selected_colony_population() >= 0xc)
            if (!try_build(CUSTOM_HOUSE))
                goto school;
    }
    if (!(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN) && (int16_t)data_word(YEAR) < 0x640 &&
        (data_byte((uint16_t)(REGION_FLAGS + local_int(F_REGION))) & 1) &&
        (int16_t)c_tribe_alarm(data_word(SELECTED_TRIBE), local_word(F_NATION)) < 0x32 && local_word(F_ADJACENT_EUROPEANS) == 0) {
        v = WAGON_TRAIN;
        goto produce_unit;
    }
    if (local_int(F_TEACHING) >= 1 && selected_colony_population() + local_int(F_EXPERTS) >= 4 && !try_build(SCHOOLHOUSE))
        goto school;
    if (selected_colony_population() < 6)
        selected_colony_set_bits(0x1d, 0x80);
    v = (int16_t)(data_byte((uint16_t)(AI_CARGO_VALUES + local_int(F_NATION) * 16 + MUSKETS)) + (data_byte(DIFFICULTY) >> 1));
    if (((v >= 4 || (int16_t)data_word(TURN) > 0x50) && selected_colony_population() >= 6 && (selected_colony_goods(TOOLS) >= 0x28 || production_of(TOOLS) != 0)) ||
        local_array_int(F_SPECIALTY_COUNTS, MASTER_GUNSMITH) != 0)
        if (!try_build(ARMORY))
            goto school;
    if (local_array_int(F_SPECIALTY_COUNTS, FIREBRAND_PREACHER) != 0 && !try_build(CHURCH))
        goto school;
    if (!try_build(LUMBER_MILL) || !try_build(FORT))
        goto school;
    if (data_byte((uint16_t)(AI_CARGO_VALUES + local_int(F_NATION) * 16 + MUSKETS)) >= 4 && selected_colony_population() >= 4 &&
        (selected_colony_goods(ORE) >= 0x28 || production_of(ORE) != 0) && !try_build(BLACKSMITHS_SHOP))
        goto school;
    if (selected_colony_byte(COLONY_STORAGE_LEVEL) < (uint8_t)local_word(F_STORAGE) && !try_build(WAREHOUSE_EXPANSION))
        goto school;
    if (data_word(PRODUCTION + 2 * PRODUCTION_BELLS) >= 0x18 && !try_build(NEWSPAPER))
        goto school;
    if (data_word(PRODUCTION + 2 * PRODUCTION_BELLS) >= 4 && !try_build(NEWSPAPER))
        goto school;
    if (local_int(F_TEACHING) >= 2 && selected_colony_population() + local_int(F_EXPERTS) >= 10 && !try_build(COLLEGE))
        goto school;
    if (selected_colony_population() < 8)
        goto done_building;
    if (local_int(F_TEACHING) >= 3 && selected_colony_population() + local_int(F_EXPERTS) >= 0x10 && !try_build(UNIVERSITY))
        goto school;
    if (!try_build(CHURCH))
        goto school;
    if (selected_colony_population() >= 10 && !try_build(FORTRESS))
        goto school;
    set_local_word(F_TOP_FACTORY, 0);
    for (set_local_word(F_I, 5); local_int(F_I) >= 0; decrement_local(F_I))
        if (c_selected_colony_building_level(chain_byte(local_int(F_I), 0)) == 3)
            set_local_word(F_TOP_FACTORY, 1);
    if (local_word(F_TOP_FACTORY) && (selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL)) {
        if (!try_build(SHIPYARD))
            goto school;
        if (selected_colony_has(SHIPYARD)) {
            if ((int16_t)((nation_statistic(NATION_PEOPLE, local_int(F_NATION)) >> 1) + nation_statistic(NATION_COLONY_COUNTS, local_int(F_NATION))) >=
                nation_statistic(NATION_SHIP_HOLDS, local_int(F_NATION)))
                goto galleon;
            if (!(nation_unit_type_count(local_int(F_NATION), FRIGATE) == 0 && nation_statistic(NATION_WARSHIPS, local_int(F_NATION)) != 0) &&
                nation_statistic(NATION_WARSHIPS, local_int(F_NATION)) < 4) {
                v = PRIVATEER;
                goto produce_unit;
            }
            if (nation_unit_type_count(local_int(F_NATION), FRIGATE) < 1)
                goto frigate;
        }
    }
    set_local_word(F_ARTILLERY, 0);
    for (set_local_word(F_UNIT, stack_at(local_int(F_TX), local_int(F_TY))); local_int(F_UNIT) >= 0; set_local_word(F_UNIT, next_unit_on_tile(local_int(F_UNIT))))
        if (unit_type_of(local_int(F_UNIT)) == ARTILLERY)
            increment_local(F_ARTILLERY);
    if (local_word(F_TOP_FACTORY) && (local_word(F_ARTILLERY) == 0 || local_word(F_SOLDIERS) == 0)) {
        if (selected_colony_goods(TOOLS) == 0)
            goto artillery;
        v = ARMORY;
        goto armory_then_artillery;
    }
    for (set_local_word(F_I, 5); local_int(F_I) >= 0; decrement_local(F_I))
        if (c_ai_colony_needs_better_factory(local_word(F_I)) &&
            !try_build((int16_t)c_building_top_level(chain_byte(local_int(F_I), 0))))
            goto school;
    if (!try_build(CATHEDRAL))
        goto school;
    if (selected_colony_has(SHIPYARD)) {
        v = nation_statistic(NATION_WARSHIPS, local_int(F_NATION));
        if (nation_unit_type_count(local_int(F_NATION), GALLEON) < (uint8_t)(v < 8 ? v : 8))
            goto galleon;
        if (nation_statistic(NATION_WARSHIPS, local_int(F_NATION)) < 8)
            goto frigate;
    }
    if (selected_colony_population() < 10)
        selected_colony_set_bits(COLONY_FLAGS, 0x10);
    if (local_int(F_ARTILLERY) < 3) {
        if (!try_build(ARMORY))
            goto school;
        if (production_of(MUSKETS) == 0)
            goto artillery;
        v = ARSENAL;
        goto armory_then_artillery;
    }
    set_selected_colony_byte(COLONY_PRODUCING, 0xff);
    goto done_building;
galleon:
    v = GALLEON;
    goto produce_unit;
frigate:
    v = FRIGATE;
    goto produce_unit;
armory_then_artillery:
    if (!try_build(v))
        goto school;
artillery:
    v = ARTILLERY;
produce_unit:
    set_selected_colony_byte(COLONY_PRODUCING, (uint8_t)c_selected_colony_unit_production_code(v));
    goto school;
done_building:
    selected_colony_set_bits(0x1d, 0x80);

school:
    if (ai_strategy_on(local_int(F_NATION)))
        strategy_colony_build(local_int(F_NATION), colony);
    /* the schoolhouse teaches a colonist a specialty */
    set_local_word(F_SCHOOL, c_selected_colony_building_level(SCHOOLHOUSE));
    set_local_word(F_SCHOOL_COST, (int16_t)((local_int(F_SCHOOL) + (local_int(F_SCHOOL) == 3)) << 2));
    if (local_word(F_SCHOOL) != 0 && (int8_t)(uint8_t)local_word(F_SCHOOL_COST) <= (int8_t)selected_colony_byte(COLONY_UNKNOWN_8C)) {
        set_local_word(F_TEACH, -1);
        if (selected_colony_population() < 10 && local_int(F_FARMERS_FISHERS) <= local_int(F_FARMING))
            set_local_word(F_TEACH, (int16_t)c_selected_colony_count_specialty(8) < local_int(F_WATER2) ? 8 : 0);
        for (set_local_word(F_I, 0); local_int(F_I) < 6; increment_local(F_I)) {
            int16_t building = chain_byte(local_int(F_I), 0);
            set_local_word(F_WANT_1C0, building);
            set_local_word(F_WANT_1BE, c_selected_colony_building_level(building));
            v = (uint8_t)local_word(F_WANT_1C0) == 3 ? 1 : 2;
            if (v > local_int(F_WANT_1BE))
                continue;
            if (production_of(chain_byte(local_int(F_I), 2)) == 0)
                continue;
            if (local_array_int(F_SPECIALTY_COUNTS, chain_byte(local_int(F_I), 1)) != 0)
                continue;
            set_local_word(F_TEACH, local_word(F_I));
        }
        set_local_word(F_PICKS, 0);
        for (set_local_word(F_I, 0); selected_colony_population() + tile_colonists() > local_int(F_I); increment_local(F_I)) {
            set_local_word(F_JOB, c_selected_colony_colonist_job(local_word(F_I)));
            saved_ax = c_selected_colony_colonist_specialty(local_word(F_I));
            set_local_word(F_SPECIALTY, saved_ax);
            if (c_specialty_is_expert(saved_ax) && (local_int(F_SPECIALTY) == local_int(F_JOB) || local_int(F_JOB) == 0x13))
                continue;
            if (local_int(F_SPECIALTY) == INDIAN_CONVERT || local_int(F_PICKS) >= 0x19)
                continue;
            set_local_array_int(F_SPECIALTY_COUNTS, local_int(F_PICKS), local_word(F_I));
            increment_local(F_PICKS);
        }
        if (local_word(F_PICKS) != 0) {
            set_local_word(F_PICK, random_up_to((int16_t)(local_int(F_PICKS) - 1)));
            set_local_word(F_PICKED, local_array_int(F_SPECIALTY_COUNTS, local_int(F_PICK)));
            if (local_int(F_TEACH) >= 0)
                set_local_word(F_JOB, local_word(F_TEACH));
            else
                set_local_word(F_JOB, c_selected_colony_colonist_job(local_word(F_PICKED)));
            c_selected_colony_set_colonist_specialty(local_word(F_PICKED), local_word(F_JOB));
            set_selected_colony_byte(COLONY_UNKNOWN_8C, 0);
        }
    }

    /* an expert farmer or fisherman bought */
    if (local_word(F_BUILD_DOCKS) != 0 && (int8_t)data_byte((uint16_t)(selected_nation_record() + EUROPEAN_NATION_TAX_RATE)) <= 0x19 &&
        selected_nation_gold() >= (int16_t)data_word(JOBS + JOB_EXPERT_PRICE)) {
        set_local_word(F_PICKED, -1);
        set_local_word(F_EXPERTS, 0);
        for (set_local_word(F_I, 0); selected_colony_population() > local_int(F_I); increment_local(F_I)) {
            saved_ax = c_selected_colony_colonist_specialty(local_word(F_I));
            set_local_word(F_JOB, saved_ax);
            if (saved_ax == EXPERT_FARMER)
                WB(SS, (uint16_t)(BP - F_EXPERTS), (uint8_t)(RB(SS, (uint16_t)(BP - F_EXPERTS)) | 1));
            if (saved_ax == EXPERT_FISHERMAN)
                WB(SS, (uint16_t)(BP - F_EXPERTS), (uint8_t)(RB(SS, (uint16_t)(BP - F_EXPERTS)) | 2));
            if (!c_specialty_is_expert(saved_ax) && local_int(F_JOB) != INDIAN_CONVERT)
                set_local_word(F_PICKED, local_word(F_I));
        }
        set_local_word(F_JOB, NO_SPECIALTY);
        if (local_int(F_PICKED) >= 0) {
            if (!(RB(SS, (uint16_t)(BP - F_EXPERTS)) & 2) && selected_colony_has(DOCKS))
                set_local_word(F_JOB, EXPERT_FISHERMAN);
            else if (!(RB(SS, (uint16_t)(BP - F_EXPERTS)) & 1))
                set_local_word(F_JOB, EXPERT_FARMER);
        }
        if (local_int(F_JOB) != NO_SPECIALTY) {
            c_selected_colony_set_colonist_specialty(local_word(F_PICKED), local_word(F_JOB));
            /* (the price is read with the colonist's index for the specialty) */
            selected_nation_add_gold(-(int32_t)(int16_t)data_word((uint16_t)(JOBS + JOB_EXPERT_PRICE + (local_int(F_PICKED) << JOB_SIZE_SHIFT))));
            c_nation_change_tax_rate(0x17e0, 1);    /* "KINGTAX" */
        }
    }
    /* horses for a colony with a carrier */
    if (selected_colony_goods(HORSES) < 2 && (int16_t)data_word(TURN) >= 0x28) {
        set_local_word(F_UNIT, stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
        if (unit_type_byte(unit_type_of(local_int(F_UNIT)), UNIT_TYPE_CARGO) != 0 && selected_nation_gold() >= 10) {
            selected_nation_add_gold(-10);
            set_selected_colony_goods(HORSES, 2);
        }
    }
    set_data_word(AI_COLONY_PLANNING, 0);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}
