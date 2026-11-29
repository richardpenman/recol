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
#include "ai.h"

/* Data of the computer players this file reads. */
enum {
    AI_NATION_CARGO_VALUES = 0x84bc,    /* 16 bytes per European nation: what each cargo is worth
                                           to it (less certain) */
    AI_NATION_CARGO_COSTS = 0x84b4,     /* read as nation * 16 + cargo from here (8 bytes before the
                                           values: their previous nation's 8 last; less certain) */
    RESOURCE_TILE_VALUES = 0x97b2,      /* a byte per special resource: its tile's worth */
    JOB_CARGOS = 0x2b6,                 /* a signed byte per job: the goods it makes (-1: none) */
    JOB_SIZE_SHIFT = 3,
};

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

static uint16_t lv(uint16_t o) { return RW(SS, (uint16_t)(BP - o)); }
static int16_t ls(uint16_t o) { return (int16_t)RW(SS, (uint16_t)(BP - o)); }
static void sv(uint16_t o, int v) { WW(SS, (uint16_t)(BP - o), (uint16_t)v); }
static void inc(uint16_t o) { sv(o, lv(o) + 1); }
static void dec(uint16_t o) { sv(o, lv(o) - 1); }
static int16_t la(uint16_t array, int16_t i) { return (int16_t)RW(SS, (uint16_t)(BP - array + 2 * i)); }
static void sa(uint16_t array, int16_t i, int v) { WW(SS, (uint16_t)(BP - array + 2 * i), (uint16_t)v); }

static uint16_t rec(void) { return data_word(SELECTED_COLONY_RECORD); }
static uint8_t cb(uint16_t o) { return data_byte((uint16_t)(rec() + o)); }
static void scb(uint16_t o, uint8_t v) { set_data_byte((uint16_t)(rec() + o), v); }
static void cor(uint16_t o, uint8_t bits) { scb(o, (uint8_t)(cb(o) | bits)); }
static void cand(uint16_t o, uint8_t bits) { scb(o, (uint8_t)(cb(o) & bits)); }
static int16_t pop(void) { return (int8_t)cb(COLONY_POPULATION); }
static int16_t goods(int c) { return (int16_t)data_word((uint16_t)(rec() + COLONY_GOODS + 2 * c)); }
static void set_goods(int c, int v) { set_data_word((uint16_t)(rec() + COLONY_GOODS + 2 * c), (uint16_t)v); }
static int16_t prod(int c) { return (int16_t)data_word((uint16_t)(PRODUCTION + 2 * c)); }
static int16_t tile_colonists(void) { return (int16_t)data_word(SELECTED_COLONY_TILE_COLONISTS); }
static uint16_t nrec(void) { return data_word(SELECTED_EUROPEAN_NATION_RECORD); }
static int32_t gold(void) { return ai_data_long((uint16_t)(nrec() + EUROPEAN_NATION_GOLD)); }
static void add_gold(int32_t v) { ai_set_data_long((uint16_t)(nrec() + EUROPEAN_NATION_GOLD), gold() + v); }
static uint8_t stat(uint16_t table, int16_t nation) { return data_byte((uint16_t)(table + nation)); }
static uint8_t built(int16_t nation, int type) { return data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 0x13 + type)); }
static int expert(int16_t specialty) { return CALLF(specialty_is_expert, U16(specialty)) != 0; }
static int has(int building) { return CALLF(current_colony_has_building, U16(building)) != 0; }
static uint16_t try_build(int16_t building)
{
    AX = (uint16_t)building;
    return CALLF0(selected_colony_try_to_build);
}
static void set_job(int16_t colonist, int16_t job) { CALLF(selected_colony_set_colonist_job, U16(colonist), U16(job)); }
static int16_t place(int16_t colonist, int16_t specialty)
{
    return (int16_t)CALLF(selected_colony_place_colonist_on_best_tile, U16(colonist), U16(specialty));
}
static int16_t best_production(void) { return (int16_t)data_word(BEST_TILE_PRODUCTION); }
static int16_t terrain_byte(int16_t type, int field) { return data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + field)); }
static uint16_t flags_at(uint16_t xo, uint16_t yo) { return CALLF(map_flags, lv(xo), lv(yo)); }
static int16_t random(int16_t high) { return (int16_t)CALLF(random_between, 0, U16(high)); }
static int16_t abs16(int16_t v) { return v > 0 ? v : (int16_t)-v; }
static int16_t chain_byte(int16_t chain, int field) { return data_byte((uint16_t)(AI_FACTORY_CHAINS + chain * 4 + field)); }

LIFTED_FAR(ai_colony_plan) /* void (int colony) */
{
    uint16_t saved_ax;
    int16_t v, w;
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - FRAME_SIZE);
    PUSH(DI);
    PUSH(SI);
    uint16_t colony = RW(SS, (uint16_t)(BP + 6));

    sv(F_FLAG_22, 0);
    sv(F_LUMBERJACK, 0);
    sv(F_GARRISON, 0);
    sv(F_ARTILLERY, 0);
    CALLF(colony_select, colony);
    sv(F_DEBUG_COLONY, cb(COLONY_X) == 0x2e && cb(COLONY_Y) == 0x14);
    CALLF(crt_memset, U16(rec() + COLONY_CUSTOM_HOUSE_EXPORTS), 0, 2);
    CALLF0(selected_colony_compute_native_claims);
    CALLF0(selected_colony_update);
    sv(F_CAPACITY, CALLF0(selected_colony_storage_capacity));
    sv(F_HALL_LEVEL, CALLF0(selected_colony_town_hall_level));
    sv(F_TILES, data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + lv(F_HALL_LEVEL))));
    if ((int8_t)cb(COLONY_UNKNOWN_8C) < 0x7f)
        scb(COLONY_UNKNOWN_8C, (uint8_t)(cb(COLONY_UNKNOWN_8C) + 1));
    if ((int8_t)cb(0x8f) < 0x7f)
        scb(0x8f, (uint8_t)(cb(0x8f) + 1));
    sv(F_HAS_TOOLS, goods(TOOLS) >= 20);
    sv(F_TX, cb(COLONY_X));
    sv(F_TY, cb(COLONY_Y));
    sv(F_NATION, cb(COLONY_NATION));
    sv(F_REGION, CALLF(map_land_region, lv(F_TX), lv(F_TY)));
    sv(F_REGION_VALUE, data_byte((uint16_t)(AI_REGION_VALUES + lv(F_NATION) * 16 + lv(F_REGION))));
    sv(F_SOLDIERS, 0);
    sv(F_THREAT, 0);
    sv(F_ADJACENT_EUROPEANS, 0);
    sv(F_LIBERTY, CALLF0(selected_colony_liberty_percent));
    sv(F_TORIES, (int16_t)((int16_t)((int16_t)(100 - ls(F_LIBERTY)) * pop()) + 50) / 100);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        sv(F_TORIES, 0);
    sv(F_VILLAGE, CALLF(village_find_nearest, lv(F_TX), lv(F_TY), 0xffff, lv(F_REGION)));
    sv(F_VILLAGE_DISTANCE, data_word(NEAREST_DISTANCE));
    if (ls(F_VILLAGE) >= 0)
        sv(F_ALARM, CALLF(tribe_alarm, data_word(SELECTED_TRIBE), lv(F_NATION)));

    /* the threat: the armed units of others within 5 tiles */
    for (sv(F_DY, -5); ls(F_DY) <= 5; inc(F_DY))
        for (sv(F_DX, -5); ls(F_DX) <= 5; inc(F_DX)) {
            sv(F_Y, ls(F_DY) + ls(F_TY));
            sv(F_X, ls(F_DX) + ls(F_TX));
            if (!CALLF(map_is_inner_tile, lv(F_X), lv(F_Y)))
                continue;
            sv(F_UNIT, ai_stack_at(ls(F_X), ls(F_Y)));
            if (ls(F_UNIT) < 0 || unit_nation_of(ls(F_UNIT)) == (uint8_t)lv(F_NATION))
                continue;
            for (; ls(F_UNIT) >= 0; sv(F_UNIT, ai_next_on_tile(ls(F_UNIT)))) {
                int16_t unit = ls(F_UNIT);
                sv(F_THREAT_UNIT, CALLF(unit_combat_strength, U16(unit), 1));
                if (is_ship_type(unit_type_of(unit)))
                    continue;
                if (unit_nation_of(unit) >= EUROPEAN_NATION_COUNT) {
                    sv(F_ALARM, CALLF(tribe_alarm, U16(unit_nation_of(unit) - 4), lv(F_NATION)));
                    if (ls(F_ALARM) < 25)
                        sv(F_THREAT_UNIT, 0);
                    int16_t village = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
                    if ((int16_t)data_word((uint16_t)(VILLAGES + 10 + (village * 9 + ls(F_NATION)) * 2)) < 0x80)
                        sv(F_THREAT_UNIT, 0);
                } else {
                    if (ls(F_THREAT_UNIT) <= 1)
                        sv(F_THREAT_UNIT, 0);
                    if (is_human_player(unit_nation_of(unit)))
                        sv(F_THREAT_UNIT, ls(F_THREAT_UNIT) + (ls(F_THREAT_UNIT) >> 1));
                    if (ls(F_THREAT_UNIT) == 0)
                        goto settled;
                    if (abs16(ls(F_DX)) <= 1 && abs16(ls(F_DY)) <= 1)
                        inc(F_ADJACENT_EUROPEANS);
                }
            settled:
                if ((int16_t)CALLF(map_settlement_nation, lv(F_X), lv(F_Y)) >= 0)
                    sv(F_THREAT_UNIT, ls(F_THREAT_UNIT) >> 1);
                v = (int16_t)(8 - (int16_t)CALLF(map_distance, lv(F_DX), lv(F_DY)));
                sv(F_THREAT_UNIT, (int16_t)(v * ls(F_THREAT_UNIT)) >> 3);
                sv(F_THREAT, ls(F_THREAT) + ls(F_THREAT_UNIT));
            }
        }
    sv(F_THREAT_CAP, ls(F_THREAT) > 16 ? 16 : ls(F_THREAT));
    v = (int16_t)(CALLF(selected_colony_building_level, STOCKADE) + 1);
    sv(F_THREAT, ls(F_THREAT) / v);
    if (ls(F_THREAT) < ls(F_THREAT_CAP))
        sv(F_THREAT, ls(F_THREAT_CAP));
    w = (int16_t)(ls(F_THREAT) >> 3);
    scb(0x1e, (uint8_t)w);
    {
        int16_t people = (int16_t)(pop() + tile_colonists());
        int16_t half = (int16_t)(people >> 1);
        int16_t soldiers = (int16_t)((int16_t)(people - 1) / 2);
        if (soldiers < w)
            soldiers = w;
        if (soldiers > half)
            soldiers = half;
        sv(F_SOLDIERS, soldiers);
    }
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        sv(F_SOLDIERS, ls(F_SOLDIERS) + 1);
    if (ls(F_ADJACENT_EUROPEANS) != 0 && pop() + tile_colonists() > 1 && ls(F_SOLDIERS) < 1)
        sv(F_SOLDIERS, 1);
    scb(0x8e, (uint8_t)lv(F_SOLDIERS));
    /* the units on its tile belong to it; its armed ones count as soldiers */
    for (sv(F_UNIT, ai_stack_at(ls(F_TX), ls(F_TY))); ls(F_UNIT) >= 0; sv(F_UNIT, ai_next_on_tile(ls(F_UNIT)))) {
        int16_t unit = ls(F_UNIT);
        if (is_ship_type(unit_type_of(unit)))
            continue;
        if ((int8_t)unit_byte(unit, UNIT_HOME_VILLAGE) < 0)
            set_unit_byte(unit, UNIT_HOME_VILLAGE, data_byte(SELECTED_COLONY));
        if (unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) > 1 && ls(F_SOLDIERS) != 0)
            dec(F_SOLDIERS);
    }
    for (sv(F_UNIT, 0); ls(F_UNIT) < (int16_t)data_word(UNIT_COUNT); inc(F_UNIT)) {
        int16_t unit = ls(F_UNIT);
        if (unit_nation_of(unit) == (uint8_t)lv(F_NATION) &&
            unit_byte(unit, UNIT_HOME_VILLAGE) == data_byte(SELECTED_COLONY) && !is_ship_type(unit_type_of(unit)) &&
            unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) > 1)
            inc(F_GARRISON);
    }
    sv(F_GARRISON, ls(F_GARRISON) + (int16_t)(ls(F_SOLDIERS) - (int8_t)cb(0x8e)));

    /* its land */
    sv(F_POOR, 0);
    sv(F_SEA, 0);
    sv(F_WATER2, 0);
    sv(F_WORKED, 0);
    sv(F_ROADED, 0);
    sv(F_FARMS, 0);
    sv(F_UNMANNED, 0);
    sv(F_WATER, 0);
    sv(F_GOOD_LAND, 0);
    sv(F_ROAD_TILE_FOUND, 0);
    sv(F_UNPLOWED, 0);
    for (sv(F_I, 0); ls(F_I) < ls(F_TILES); inc(F_I)) {
        int16_t i = ls(F_I);
        sv(F_TY, (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + i)) + cb(COLONY_Y));
        sv(F_TX, (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + i)) + cb(COLONY_X));
        if (!CALLF(map_is_inner_tile, lv(F_TX), lv(F_TY))) {
            inc(F_SEA);
            inc(F_POOR);
            continue;
        }
        int16_t type = (int16_t)CALLF(map_terrain_type, lv(F_TX), lv(F_TY));
        sv(F_TERRAIN, type);
        if (type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE) {
            inc(F_POOR);
            inc(F_WATER2);
            inc(F_SEA);
            inc(F_WATER);
        }
        if ((type >= 8 && type < 16) || (type >= 16 && type < 24)) {
            inc(F_FARMS);
            inc(F_POOR);
            if (terrain_byte((int16_t)(lv(F_TERRAIN) & 7), 7) >= 3)
                inc(F_GOOD_LAND);
        } else if (terrain_byte(type, 7) >= 3)
            inc(F_WATER);
        else if (terrain_byte(type, 7) < 2)
            inc(F_POOR);
        sv(F_ROADS, flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD));
        if ((int8_t)cb((uint16_t)(COLONY_TILE_WORKERS + ls(F_I))) >= 0) {
            inc(F_WORKED);
            if (lv(F_ROADS) == 0)
                inc(F_UNMANNED);
            if (lv(F_ROADS) != 0)
                inc(F_ROADED);
            if (ls(F_TERRAIN) <= 7) {
                if (flags_at(F_TX, F_TY) & TILE_UNKNOWN_40)
                    inc(F_ROAD_TILE_FOUND);
                else
                    inc(F_UNPLOWED);
            }
        }
    }
    if (has(DOCKS))
        sv(F_SEA, 0);
    cand(COLONY_AI_FLAGS, 7);
    if ((cb(COLONY_FLAGS) & 0x10) && pop() < 0x20) {
        cor(COLONY_AI_FLAGS, 0x10);
        cand(COLONY_FLAGS, 0xef);
    }
    if (ls(F_SOLDIERS) > 0)
        cor(COLONY_AI_FLAGS, 0x40);
    {
        int16_t militarism = (int8_t)data_byte((uint16_t)(LEADER_TRAITS + ls(F_NATION) * LEADER_TRAITS_SIZE + LEADER_MILITARISM));
        int16_t people = (int16_t)(((int16_t)(pop() + tile_colonists()) * 3) >> 1);
        sv(F_T82, (int16_t)(people - militarism) - ((int16_t)data_word(TURN) >> 7));
        sv(F_DIVISOR, militarism + 5);
    }
    if (ls(F_SOLDIERS) != 0)
        sv(F_DIVISOR, ls(F_DIVISOR) + 1);
    if (ls(F_REGION_VALUE) == 4)
        dec(F_DIVISOR);
    if (ls(F_REGION_VALUE) == 0)
        sv(F_T82, ls(F_T82) + 2);
    if (ls(F_REGION_VALUE) == 3)
        inc(F_T82);
    sv(F_MAX_SOLDIERS, ls(F_T82) / ls(F_DIVISOR));
    {
        uint16_t region_flags = (uint16_t)(REGION_FLAGS + ls(F_REGION));
        if (data_byte(region_flags) == 0 && ls(F_REGION_VALUE) != 0)
            sv(F_MAX_SOLDIERS, 0);
        if (data_byte(region_flags) & 1) {
            if ((data_byte(region_flags) & 6) && ls(F_NATION) != 2) {
                if (ls(F_MAX_SOLDIERS) > 1)
                    sv(F_MAX_SOLDIERS, 1);
            } else if (stat((uint16_t)(REGION_FIELD_STRENGTH + ls(F_NATION) * 16), ls(F_REGION)) >= 2) {
                /* natives about: the nation may provoke them (Spain readily) */
                sv(F_T82, (int16_t)data_word((uint16_t)(NATION_ATTACK + ls(F_NATION) * 2)) << 1);
                if (ls(F_NATION) == 2)
                    sv(F_T82, ls(F_T82) << 1);
                sv(F_T9A, stat((uint16_t)(REGION_FIELD_STRENGTH + ls(F_NATION) * 16), ls(F_REGION)) << 2);
                if (ls(F_NATION) == 2)
                    sv(F_T9A, ls(F_T9A) << 1);
                int16_t tribe = (int16_t)data_word(SELECTED_TRIBE);
                if (data_byte((uint16_t)(NATION_STRENGTH + 4 + tribe)) <= ls(F_T82) &&
                    data_byte((uint16_t)(NATION_REGION_STRENGTH + 0x40 + tribe * 16 + ls(F_REGION))) < ls(F_T9A) &&
                    ((int16_t)CALLF(tribe_alarm, U16(tribe), lv(F_NATION)) > 25 || ls(F_NATION) == 2))
                    CALLF(nations_add_relation_flags, lv(F_NATION), data_word(SELECTED_TRIBE_NATION), 2);
            }
        }
    }
    if (ls(F_MAX_SOLDIERS) > ls(F_GARRISON))
        cor(COLONY_AI_FLAGS, 8);
    if ((int16_t)(ls(F_MAX_SOLDIERS) + (ls(F_MAX_SOLDIERS) > 1)) < ls(F_GARRISON))
        cor(COLONY_AI_FLAGS, 4);
    if (ls(F_TILES) - 1 <= ls(F_POOR) && ls(F_FARMS) > 1)
        cor(COLONY_AI_FLAGS, 0xa0);
    if (((int16_t)(pop() + 3) >> 2) > ls(F_WATER) && ls(F_GOOD_LAND) != 0 && ls(F_FARMS) > 1)
        cor(COLONY_AI_FLAGS, 0xa0);
    if (ls(F_UNMANNED) != 0 || ls(F_UNPLOWED) != 0)
        cor(COLONY_AI_FLAGS, 0x80);
    sv(F_EXPANSION, CALLF(ai_nation_expansion_score, cb(COLONY_NATION)));
    if (pop() < 0x20) {
        uint8_t limit = (uint8_t)(CALLF0(selected_colony_population_limit) + (uint8_t)(lv(F_HALL_LEVEL) << 1));
        if ((int8_t)limit > (int8_t)cb(COLONY_POPULATION) &&
            (int16_t)(pop() - (ls(F_HALL_LEVEL) << 1)) < (int16_t)(ls(F_TILES) - ls(F_SEA)))
            cor(COLONY_AI_FLAGS, 0x10);
    }
    CALLF(crt_memset, U16(BP - F_SPECIALTY_COUNTS), 0, 0x32);
    CALLF(crt_memset, U16(BP - F_JOB_COUNTS), 0, 0x32);
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        sv(F_SPECIALTY, CALLF(selected_colony_colonist_specialty, lv(F_I)));
        if (!expert(ls(F_SPECIALTY)))
            sv(F_SPECIALTY, FREE_COLONIST);
        sa(F_SPECIALTY_COUNTS, ls(F_SPECIALTY), la(F_SPECIALTY_COUNTS, ls(F_SPECIALTY)) + 1);
    }

    /* the units on its tile join as soldiers, scouts, pioneers when there is room */
    CALLF0(selected_colony_count_tile_units);
    if (data_word(SELECTED_COLONY_TILE_COLONISTS) != 0 && (cb(COLONY_AI_FLAGS) & 0x10)) {
        do {
            sv(F_CHANGED, 0);
            for (sv(F_I, pop()); !lv(F_CHANGED) && pop() + tile_colonists() > ls(F_I) && pop() < 0x20; inc(F_I)) {
                sv(F_JOB, CALLF(selected_colony_colonist_job, lv(F_I)));
                saved_ax = CALLF(selected_colony_colonist_specialty, lv(F_I));
                sv(F_SPECIALTY, saved_ax);
                if (ls(F_JOB) == JOB_SOLDIER || ls(F_JOB) == JOB_DRAGOON) {
                    if (ls(F_SOLDIERS) >= 0 || (cb(COLONY_AI_FLAGS) & 8)) {
                        if (CALLF(specialty_is_expert, saved_ax) && ls(F_SPECIALTY) != VETERAN_SOLDIER &&
                            (lv(F_U40) != 0 || lv(F_U3C) != 0))
                            goto join;
                        if (!(cb(COLONY_AI_FLAGS) & 4))
                            goto other_jobs;
                    }
                join:
                    set_job(ls(F_I), 0x12);
                    inc(F_SOLDIERS);
                    sv(F_CHANGED, 1);
                    cand(COLONY_AI_FLAGS, 0xfb);
                    if (lv(F_U3C) == 0) {
                        if (lv(F_U40) != 0)
                            dec(F_U40);
                    } else
                        dec(F_U3C);
                }
            other_jobs:
                if (ls(F_JOB) == 0x14 &&
                    (((cb(COLONY_AI_FLAGS) & 0x80) && lv(F_HAS_TOOLS) == 0) || ls(F_REGION_VALUE) == 0)) {
                    set_job(ls(F_I), 0x12);
                    sv(F_HAS_TOOLS, 1);
                    sv(F_CHANGED, 1);
                }
                if (ls(F_JOB) == 0x16 && (ls(F_REGION_VALUE) == 0 || goods(HORSES) < 0x34)) {
                    set_job(ls(F_I), 0x12);
                    sv(F_CHANGED, 1);
                }
                if (ls(F_JOB) == 0x13) {
                    set_job(ls(F_I), 0x12);
                    sv(F_CHANGED, 1);
                }
            }
        } while (lv(F_CHANGED));
    }

    /* a colonist leaves to be a scout, pioneer, soldier or dragoon */
    if (pop() > 1) {
        sv(F_NEW_JOB, 0x13);
        sv(F_LEVEL, 0);
        if (goods(HORSES) >= 0x66) {
            if (pop() >= 10 || (int8_t)CALLF0(selected_colony_population_limit) <= (int8_t)cb(COLONY_POPULATION)) {
                if (!(cb(COLONY_AI_FLAGS) & 0x10)) {
                    sv(F_NEW_JOB, 0x16);
                    sv(F_LEVEL, 1);
                }
            }
        }
        if (ls(F_REGION_VALUE) == 0 && pop() > 10 && random(3) == 0 && !(cb(COLONY_AI_FLAGS) & 0x10))
            sv(F_EXPEDITION, 1);
        else
            sv(F_EXPEDITION, 0);
        if (lv(F_EXPEDITION) && built(ls(F_NATION), PIONEER) == 0 && lv(F_EXPANSION) != 0 && goods(TOOLS) >= 20) {
            sv(F_NEW_JOB, 0x14);
            sv(F_LEVEL, 1);
        }
        if (((cb(COLONY_AI_FLAGS) & 0x48) || lv(F_EXPEDITION)) && goods(MUSKETS) >= 50) {
            sv(F_NEW_JOB, 0x15);
            if (goods(HORSES) >= 0x34)
                sv(F_NEW_JOB, 0x17);
            sv(F_LEVEL, 1);
        }
        if (lv(F_LEVEL)) {
            sv(F_EXPERT_JOB, lv(F_NEW_JOB));
            if (ls(F_NEW_JOB) == 0x17)
                sv(F_EXPERT_JOB, 0x15);
            sv(F_BEST_SCORE, -1);
            sv(F_BEST, -1);
            for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
                sv(F_POOR, 0);
                saved_ax = CALLF(selected_colony_colonist_specialty, lv(F_I));
                sv(F_SPECIALTY, saved_ax);
                if (ls(F_SPECIALTY) == ls(F_EXPERT_JOB))
                    sv(F_POOR, 4);
                else if (!CALLF(specialty_is_expert, saved_ax))
                    inc(F_POOR);
                else if (ls(F_EXPERT_JOB) == 0x15 && !(cb(COLONY_AI_FLAGS) & 0x40))
                    sv(F_POOR, -99);
                if (ls(F_SPECIALTY) == INDENTURED_SERVANT)
                    inc(F_POOR);
                if (ls(F_SPECIALTY) == PETTY_CRIMINAL)
                    sv(F_POOR, ls(F_POOR) + 2);
                if (ls(F_SPECIALTY) == INDIAN_CONVERT)
                    continue;
                if (ls(F_POOR) >= ls(F_BEST_SCORE)) {
                    sv(F_BEST_SCORE, lv(F_POOR));
                    sv(F_BEST, lv(F_I));
                }
            }
            if (ls(F_BEST) >= 0) {
                /* (the specialty tested is the last colonist's) */
                if (expert(ls(F_SPECIALTY)) && ls(F_EXPERT_JOB) != ls(F_SPECIALTY))
                    CALLF(selected_colony_set_colonist_specialty, lv(F_BEST), NO_SPECIALTY);
                set_job(ls(F_BEST), ls(F_NEW_JOB));
            }
        }
    }

    /* the goods it wants brought */
    CALLF0(selected_colony_count_tile_units);
    v = (int16_t)(((int8_t)data_byte((uint16_t)(LEADER_TRAITS + ls(F_NATION) * LEADER_TRAITS_SIZE + LEADER_AGGRESSION)) + 2) * 50);
    CALLF(selected_colony_set_wanted_cargo, MUSKETS, U16(v > goods(MUSKETS)));
    sv(F_WANTS_MUSKETS, cb(COLONY_AI_WANTED_CARGO) == MUSKETS);
    sv(F_WANT_1BE, goods(TRADE_GOODS) < 100 && data_byte((uint16_t)(AI_NATION_CARGO_VALUES + ls(F_NATION) * 16 + TRADE_GOODS)) <= 3 &&
                       (cb(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN));
    CALLF(selected_colony_set_wanted_cargo, TRADE_GOODS, lv(F_WANT_1BE));
    CALLF(selected_colony_set_wanted_cargo, HORSES, U16(goods(HORSES) < 50));
    sv(F_WANT_1BC, lv(F_HAS_TOOLS) == 0 && (cb(COLONY_AI_FLAGS) & 0x80));
    CALLF(selected_colony_set_wanted_cargo, TOOLS, lv(F_WANT_1BC));
    if (ls(F_SOLDIERS) > 0 && goods(MUSKETS) < 50)
        v = 1;
    else if (cb(0x8e) == 1 && goods(MUSKETS) < 50 && cb(COLONY_AI_WANTED_CARGO) != TOOLS)
        v = 1;
    else if ((cb(COLONY_AI_FLAGS) & 8) && goods(MUSKETS) < 50 && cb(COLONY_AI_WANTED_CARGO) != TOOLS)
        v = 1;
    else
        v = lv(F_WANTS_MUSKETS) != 0 && cb(COLONY_AI_WANTED_CARGO) == MUSKETS;
    sv(F_WANT_1C0, v);
    CALLF(selected_colony_set_wanted_cargo, MUSKETS, lv(F_WANT_1C0));
    if (lv(F_SOLDIERS) == 0 && goods(MUSKETS) >= 200 && data_byte((uint16_t)(nrec() + 0x49)) < 20) {
        set_data_byte((uint16_t)(nrec() + 0x49), (uint8_t)(data_byte((uint16_t)(nrec() + 0x49)) + 1));
        set_goods(MUSKETS, goods(MUSKETS) - 50);
    }
    set_data_byte(SELECTED_COLONY_REACH_CACHED, 0);
    CALLF0(selected_colony_cache_tiles_in_reach);

    /* tools bought; a road toward a neighbour */
    if (((cb(COLONY_AI_FLAGS) & 0x80) || (int16_t)data_word(TURN) % 10 == 0) && lv(F_HAS_TOOLS) == 0) {
        sv(F_PRICE, 20 * data_byte((uint16_t)(AI_NATION_CARGO_VALUES + cb(COLONY_NATION) * 16 + TOOLS)));
        if ((int32_t)(int16_t)lv(F_PRICE) <= gold()) {
            add_gold(-(int32_t)(int16_t)lv(F_PRICE));
            CALLF(european_market_record_purchase, TOOLS, 20);
            set_goods(TOOLS, goods(TOOLS) + 20);
            sv(F_HAS_TOOLS, 1);
        }
    }
    sv(F_TOOLS_USED, 0);
    if (lv(F_HAS_TOOLS) && (int16_t)data_word(TURN) % 7 == 0 && CALLF0(ai_colony_build_road_to_neighbour)) {
        v = goods(TOOLS) > 20 ? 20 : goods(TOOLS);
        set_goods(TOOLS, goods(TOOLS) - v);
        scb(COLONY_UNKNOWN_8C, 0);
        sv(F_TOOLS_USED, 1);
    }

    /* a road or plowing on one of its tiles */
    if (!(cb(COLONY_AI_FLAGS) & 0x80) || !lv(F_HAS_TOOLS) || (int16_t)data_word(TURN) % 7 == 0)
        goto colonists;
    sv(F_BEST, -1);
    sv(F_BEST_SCORE, -1);
    for (sv(F_INDEX, 0); ls(F_INDEX) < ls(F_TILES); inc(F_INDEX)) {
        int16_t i = ls(F_INDEX);
        int16_t dy = (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + i));
        int16_t dx = (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + i));
        sv(F_TY, dy + cb(COLONY_Y));
        sv(F_X, dx + 2);
        sv(F_Y, dy + 2);
        sv(F_TX, dx + cb(COLONY_X));
        if (!CALLF(map_is_inner_tile, lv(F_TX), lv(F_TY)) || CALLF(map_is_water, lv(F_TX), lv(F_TY)))
            continue;
        if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + ls(F_X) * 5 + ls(F_Y))) != 0)
            continue;
        sv(F_TERRAIN, CALLF(map_terrain_type, lv(F_TX), lv(F_TY)));
        sv(F_RESOURCE, CALLF(map_special_resource, lv(F_TX), lv(F_TY)));
        sv(F_SCORE, terrain_byte(ls(F_TERRAIN), 5));
        if (ls(F_RESOURCE) != -1)
            sv(F_SCORE, data_byte((uint16_t)(RESOURCE_TILE_VALUES + ls(F_RESOURCE))));
        if ((cb(COLONY_AI_FLAGS) & 0x20) && ls(F_TERRAIN) >= 8 && ls(F_TERRAIN) < 0x18)
            sv(F_SCORE, ls(F_SCORE) << 1);
        else {
            int8_t worker = (int8_t)cb((uint16_t)(COLONY_TILE_WORKERS + ls(F_INDEX)));
            if (worker >= 0) {
                sv(F_JOB, CALLF(selected_colony_colonist_job, U16(worker)));
                uint16_t flags = flags_at(F_TX, F_TY);
                if (!(flags & (ls(F_JOB) < 4 ? TILE_UNKNOWN_40 : TILE_HAS_SETTLEMENT | TILE_ROAD)))
                    sv(F_SCORE, ls(F_SCORE) << 1);
            }
            if ((flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD)) && (flags_at(F_TX, F_TY) & TILE_UNKNOWN_40))
                continue;
        }
        sv(F_CLAIMANT, (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + ls(F_X) * 5 + ls(F_Y))));
        if (ls(F_CLAIMANT) >= 0) {
            sv(F_ALARM, CALLF(tribe_alarm, lv(F_CLAIMANT), lv(F_NATION)));
            sv(F_ALARM, 4 - ls(F_ALARM));
            if (ls(F_RESOURCE) != -1)
                sv(F_ALARM, ls(F_ALARM) << 1);
            if ((data_byte((uint16_t)(REGION_FLAGS + ls(F_REGION))) & 1) && !(cb(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN)) {
                if (!(cb(COLONY_AI_FLAGS) & 0x20))
                    continue;
                sv(F_ALARM, ls(F_ALARM) << 1);
            }
            if (gold() >= 2000)
                v = (int16_t)(ls(F_ALARM) >> 1);
            else
                v = (int16_t)(ls(F_ALARM) << 1);
            sv(F_SCORE, ls(F_SCORE) - v);
        }
        if (ls(F_SCORE) > ls(F_BEST_SCORE)) {
            sv(F_BEST_SCORE, lv(F_SCORE));
            sv(F_BEST, lv(F_INDEX));
        }
    }
    if (ls(F_BEST) < 0)
        goto colonists;
    sv(F_TX, (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + ls(F_BEST))) + cb(COLONY_X));
    sv(F_TY, (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + ls(F_BEST))) + cb(COLONY_Y));
    sv(F_OWNERS_FREE, 1);
    for (sv(F_INDEX, 0); ls(F_INDEX) < 8; inc(F_INDEX)) {
        sv(F_Y, direction_dy(ls(F_INDEX)) + ls(F_TY));
        sv(F_X, direction_dx(ls(F_INDEX)) + ls(F_TX));
        sv(F_NATION, CALLF(map_owner_nation, lv(F_X), lv(F_Y)));    /* (the nation's local reused) */
        if (ls(F_NATION) >= 0 && ls(F_NATION) < EUROPEAN_NATION_COUNT && is_human_player(ls(F_NATION)))
            sv(F_OWNERS_FREE, 0);
    }
    if ((uint16_t)cb(COLONY_NATION) == CALLF(map_owner_nation, lv(F_TX), lv(F_TY)))
        sv(F_OWNERS_FREE, 1);
    if (lv(F_OWNERS_FREE) == 0)
        goto colonists;
    sv(F_TERRAIN, CALLF(map_terrain_type, lv(F_TX), lv(F_TY)));
    sv(F_POOR, terrain_byte(ls(F_TERRAIN), 4) + 2);
    sv(F_PLOW, ((ls(F_TERRAIN) >= 8 && ls(F_TERRAIN) < 16) || (ls(F_TERRAIN) >= 16 && ls(F_TERRAIN) < 0x18)) &&
                   (cb(COLONY_AI_FLAGS) & 0x20));
    if (lv(F_PLOW))
        sv(F_POOR, ls(F_POOR) + 2);
    if ((int8_t)cb(COLONY_UNKNOWN_8C) < (int8_t)(uint8_t)lv(F_POOR))
        goto colonists;
    sv(F_UNIT, CALLF(colony_gun_unit_create, unit_type_byte(PIONEER, UNIT_TYPE_ICON), lv(F_TX), lv(F_TY), cb(COLONY_NATION), 0));
    set_unit_byte(ls(F_UNIT), UNIT_UNKNOWN_16, 0x63);
    if (lv(F_PLOW))
        goto plow;
    sv(F_JOB, -1);
    if ((int8_t)cb((uint16_t)(COLONY_TILE_WORKERS + ls(F_BEST))) >= 0)
        sv(F_JOB, CALLF(selected_colony_colonist_job, U16((int8_t)cb((uint16_t)(COLONY_TILE_WORKERS + ls(F_BEST))))));
    if (ls(F_JOB) >= 0 && ls(F_JOB) < 4 && !(flags_at(F_TX, F_TY) & TILE_UNKNOWN_40))
        goto plow;
    if (ls(F_JOB) >= 4 && !(flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD)))
        goto road;
    if (ls(F_TERRAIN) >= 2 && ls(F_TERRAIN) <= 7) {
        if (flags_at(F_TX, F_TY) & TILE_UNKNOWN_40)
            goto pioneer_done;
        goto plow;
    }
    if (flags_at(F_TX, F_TY) & (TILE_HAS_SETTLEMENT | TILE_ROAD))
        goto pioneer_done;
road:
    CALLF(unit_work_road, lv(F_UNIT));
    goto worked;
plow:
    CALLF(unit_work_plow, lv(F_UNIT));
worked:
    sv(F_TOOLS_USED, 1);
pioneer_done:
    CALLF0(colony_gun_unit_delete);
    if (lv(F_TOOLS_USED)) {
        v = goods(TOOLS) > 20 ? 20 : goods(TOOLS);
        set_goods(TOOLS, goods(TOOLS) - v);
        scb(COLONY_UNKNOWN_8C, 0);
    }

colonists:
    /* every colonist is taken off its job, then placed again */
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        sa(F_SPECIALTIES, ls(F_I), CALLF(selected_colony_colonist_specialty, lv(F_I)));
        sa(F_PLACED, ls(F_I), 0);
        CALLF(selected_colony_set_colonist_experience, lv(F_I), 0);
        set_job(ls(F_I), 0x12);
    }
    for (sv(F_I, 0); ls(F_I) < COLONY_TILES; inc(F_I))
        scb((uint16_t)(COLONY_TILE_WORKERS + ls(F_I)), 0xff);
    for (sv(F_I, 0); ls(F_I) < 0x13; inc(F_I))
        sa(F_AVAILABLE, ls(F_I), CALLF(selected_colony_job_availability, lv(F_I)));
    CALLF(crt_memset, U16(rec() + COLONY_TILE_WORKERS), 0xffff, COLONY_TILES);
    CALLF0(selected_colony_compute_production);
    sv(F_SMALL, pop() < ls(F_TILES) * 2);
    sv(F_HORSES_ROOM, goods(HORSES) > 1 && goods(HORSES) < ls(F_CAPACITY));
    sv(F_NEED_FOOD, lv(F_SMALL) || lv(F_HORSES_ROOM));
    if (lv(F_NEED_FOOD) == 0 && goods(FOOD) >= 0x4b)
        goto planning;
    /* farmers and fishermen on the best food tiles */
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        if (lv(F_SMALL) == 0 && prod(FOOD) > (int16_t)data_word(DEMAND) && lv(F_HORSES_ROOM) == 0)
            goto food_passes;
        if (la(F_PLACED, ls(F_I)) != 0)
            continue;
        v = la(F_SPECIALTIES, ls(F_I));
        if (v != EXPERT_FARMER && (v != EXPERT_FISHERMAN || !has(DOCKS)))
            continue;
        if (place(ls(F_I), la(F_SPECIALTIES, ls(F_I))) != 0)
            continue;
        if (best_production() < 3)
            goto give_up;
        sa(F_PLACED, ls(F_I), 1);
        CALLF0(selected_colony_compute_production);
    }
food_passes:
    for (sv(F_PASS, 0); ls(F_PASS) < 2; inc(F_PASS))
        for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
            int16_t short_food = (int16_t)data_word(DEMAND_BEYOND_PRODUCTION);
            if (!((short_food != 0 && goods(FOOD) <= (int16_t)(short_food << 4)) || lv(F_NEED_FOOD) != 0))
                break;
            if (la(F_PLACED, ls(F_I)) != 0)
                continue;
            sv(F_T82, goods(FOOD) > (int16_t)((int16_t)data_word(DEMAND_BEYOND_PRODUCTION) << 4));
            if (expert(la(F_SPECIALTIES, ls(F_I)))) {
                if (lv(F_T82) != 0 || lv(F_PASS) == 0)
                    continue;
            }
            if (lv(F_T82) != 0 && lv(F_PASS) == 0 && la(F_SPECIALTIES, ls(F_I)) != INDIAN_CONVERT)
                continue;
            if (place(ls(F_I), -1) != 0)
                continue;
            if (best_production() < 3)
                goto give_up;
            if (lv(F_T82) != 0 && best_production() < 5)
                goto give_up;
            sa(F_PLACED, ls(F_I), 1);
            CALLF0(selected_colony_compute_production);
        }
    goto planning;
give_up:
    CALLF(selected_colony_free_colonist_tile, lv(F_I));
    set_job(ls(F_I), 0x12);
planning:
    set_data_word(AI_COLONY_PLANNING, 1);
    if (lv(F_SEA) != 0 && ls(F_TILES) - ls(F_SEA) <= pop())
        goto lumber;
    if ((int8_t)CALLF0(selected_colony_population_limit) <= (int8_t)cb(COLONY_POPULATION))
        goto lumber;
    /* the best tile for one more colonist */
    sv(F_BEST_SCORE, -1);
    sv(F_BEST, -1);
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        if (la(F_PLACED, ls(F_I)) != 0 || place(ls(F_I), -2) != 0)
            continue;
        set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) << 2));
        if (!expert(la(F_SPECIALTIES, ls(F_I))))
            set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) + 1));
        if (la(F_SPECIALTIES, ls(F_I)) == (int16_t)data_word(BEST_TILE_SCORE + 2))
            set_data_word(BEST_TILE_SCORE, (uint16_t)(data_word(BEST_TILE_SCORE) + 2));
        if ((int16_t)data_word(BEST_TILE_SCORE) > ls(F_BEST_SCORE) && best_production() >= 2) {
            sv(F_BEST_SCORE, data_word(BEST_TILE_SCORE));
            sv(F_BEST, lv(F_I));
        }
    }
    if (ls(F_BEST) >= 0 && place(ls(F_BEST), -1) == 0) {
        sa(F_PLACED, ls(F_BEST), 1);
        CALLF0(selected_colony_compute_production);
        if (CALLF(selected_colony_colonist_job, lv(F_BEST)) == 5)
            sv(F_LUMBERJACK, 1);
    }
lumber:
    /* a lumberjack, then carpenters */
    sv(F_LUMBER_LEFT, 0);
    if (cb(0x1d) & 0x80)
        goto experts;
    sv(F_LUMBER_LEFT, 1);
    if (lv(F_LUMBERJACK) == 0 && goods(LUMBER) < 10)
        for (sv(F_PASS, 0); ls(F_PASS) < 3; inc(F_PASS))
            for (sv(F_I, 0); pop() > ls(F_I) && prod(LUMBER) == 0; inc(F_I)) {
                if (la(F_PLACED, ls(F_I)) != 0)
                    continue;
                if (ls(F_PASS) == 0) {
                    if (la(F_SPECIALTIES, ls(F_I)) != EXPERT_LUMBERJACK)
                        continue;
                } else if (ls(F_PASS) == 1) {
                    if (expert(la(F_SPECIALTIES, ls(F_I))))
                        continue;
                }
                if (place(ls(F_I), 5) != 0)
                    continue;
                sa(F_PLACED, ls(F_I), 1);
                sv(F_LUMBERJACK, 1);
                CALLF0(selected_colony_compute_production);
            }
    if (lv(F_LUMBERJACK) == 0 && goods(LUMBER) < 2 && (data_byte(TURN) & 7) == 0) {
        set_goods(LUMBER, goods(LUMBER) + 100);
        if (gold() >= 200)
            add_gold(-200);
    }
    sv(F_TOTAL, goods(LUMBER) + prod(LUMBER));
    if (ls(F_TOTAL) >= 2)
        for (sv(F_PASS, 0); ls(F_PASS) < 4; inc(F_PASS))
            for (sv(F_I, 0); pop() > ls(F_I) && prod(PRODUCTION_HAMMERS) == 0; inc(F_I)) {
                if (la(F_PLACED, ls(F_I)) != 0)
                    continue;
                v = la(F_SPECIALTIES, ls(F_I));
                if (ls(F_PASS) == 0 ? v != MASTER_CARPENTER
                                    : ls(F_PASS) == 1 ? v != NO_SPECIALTY : ls(F_PASS) == 2 ? v != INDENTURED_SERVANT : 0)
                    continue;
                if (v == PETTY_CRIMINAL || v == INDENTURED_SERVANT)
                    CALLF(selected_colony_set_colonist_specialty, lv(F_I), NO_SPECIALTY);
                if (!expert(la(F_SPECIALTIES, ls(F_I))) && la(F_SPECIALTY_COUNTS, MASTER_CARPENTER) == 0 && pop() >= 6 &&
                    random((int16_t)(16 - data_byte(DIFFICULTY))) == 0)
                    CALLF(selected_colony_set_colonist_specialty, lv(F_I), MASTER_CARPENTER);
                set_job(ls(F_I), 0xd);
                sa(F_JOB_COUNTS, 13, la(F_JOB_COUNTS, 13) + 1);
                sa(F_PLACED, ls(F_I), 1);
                CALLF0(selected_colony_compute_production);
            }
experts:
    /* the experts of raw goods on their tiles */
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        if (la(F_PLACED, ls(F_I)) != 0 || !expert(la(F_SPECIALTIES, ls(F_I))))
            continue;
        v = la(F_SPECIALTIES, ls(F_I));
        if (v >= 9 || v == EXPERT_FARMER || v == EXPERT_FISHERMAN)
            continue;
        if (v == EXPERT_LUMBERJACK) {
            if (lv(F_LUMBER_LEFT) == 0)
                sv(F_LUMBER_LEFT, 1);
            else if (!(cb(COLONY_AI_FLAGS) & 0x20) && data_word(DEMAND_BEYOND_STOCK + 2 * LUMBER) == 0)
                continue;
        }
        if (goods(v) > ls(F_CAPACITY))
            continue;
        if (place(ls(F_I), v) != 0)
            continue;
        sa(F_PLACED, ls(F_I), 1);
        CALLF0(selected_colony_compute_production);
    }
    /* the experts of the buildings in them */
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        if (la(F_PLACED, ls(F_I)) != 0 || !expert(la(F_SPECIALTIES, ls(F_I))))
            continue;
        v = la(F_SPECIALTIES, ls(F_I));
        if (v < 9 || v >= 0x13 || la(F_AVAILABLE, v) == 0 || la(F_JOB_COUNTS, v) >= 3)
            continue;
        sv(F_WORKS, 0);
        switch (v) {
        case MASTER_DISTILLER: case MASTER_TOBACCONIST: case MASTER_WEAVER: case MASTER_FUR_TRADER:
        case MASTER_BLACKSMITH: case MASTER_GUNSMITH: {
            int16_t from = (int8_t)data_byte((uint16_t)(CARGO_MADE_FROM + v));
            sv(F_T82, from);
            if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * from)) != 0)
                break;
            if (goods(from) > 0 || prod(from) != 0)
                sv(F_WORKS, 1);
            break;
        }
        case FIREBRAND_PREACHER:
            sv(F_WORKS, !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE));
            if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
                sa(F_SPECIALTIES, ls(F_I), NO_SPECIALTY);
                CALLF(selected_colony_set_colonist_specialty, lv(F_I), NO_SPECIALTY);
                dec(F_SPECIALTY_COUNTS - 2 * FIREBRAND_PREACHER);
                continue;
            }
            break;
        case ELDER_STATESMAN:
            sv(F_WORKS, !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE));
            break;
        case MASTER_CARPENTER:
            if ((cb(0x1d) & 0x80) && la(F_SPECIALTY_COUNTS, MASTER_CARPENTER) > 1) {
                sa(F_SPECIALTIES, ls(F_I), NO_SPECIALTY);
                CALLF(selected_colony_set_colonist_specialty, lv(F_I), NO_SPECIALTY);
                dec(F_SPECIALTY_COUNTS - 2 * MASTER_CARPENTER);
                continue;
            }
            if (data_word(DEMAND_BEYOND_STOCK + 2 * LUMBER) != 0)
                break;
            if ((uint16_t)(goods(LUMBER) + prod(LUMBER)) != 0)
                sv(F_WORKS, 1);
            break;
        default:
            break;
        }
        if (lv(F_WORKS) == 0)
            continue;
        set_job(ls(F_I), la(F_SPECIALTIES, ls(F_I)));
        v = la(F_SPECIALTIES, ls(F_I));
        sa(F_JOB_COUNTS, v, la(F_JOB_COUNTS, v) + 1);
        sa(F_PLACED, ls(F_I), 1);
        CALLF0(selected_colony_compute_production);
    }
    /* the others: the job (or tile) whose output is worth most */
    for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
        if (la(F_PLACED, ls(F_I)) != 0)
            continue;
        place(ls(F_I), -2);
        sv(F_BEST_SCORE, 0);
        sv(F_JOB, 0xd);
        for (sv(F_INDEX, 9); ls(F_INDEX) < 0x13; inc(F_INDEX)) {
            int16_t job = ls(F_INDEX);
            if (la(F_AVAILABLE, job) == 0 || job == 0x12 || la(F_JOB_COUNTS, job) >= 3)
                continue;
            set_job(ls(F_I), job);
            sv(F_OUTPUT, (int8_t)data_byte((uint16_t)(JOB_CARGOS + job)));
            if (job == 0xf)
                sv(F_OUTPUT, 0xe);
            if (job == 0xd)
                sv(F_OUTPUT, 5);
            if (ls(F_OUTPUT) >= 0) {
                int16_t c = ls(F_OUTPUT);
                sv(F_LEFT, (int16_t)(goods(c) - (int16_t)data_word((uint16_t)(DEMAND + 2 * c))) + prod(c));
                if (ls(F_LEFT) < 0)
                    continue;
                if (ls(F_LEFT) == 0)
                    inc(F_LEFT);
            }
            sv(F_POOR, CALLF(selected_colony_colonist_production, lv(F_I), U16(BP - F_BEST)));
            if (ls(F_POOR) > ls(F_LEFT))
                sv(F_POOR, lv(F_LEFT));
            if (ls(F_BEST) < 0x10) {
                int16_t c = ls(F_BEST);
                uint16_t index = (uint16_t)(cb(COLONY_NATION) * 16 + c);
                sv(F_DIVISOR, data_byte((uint16_t)(AI_NATION_CARGO_VALUES + index)));
                if (c != MUSKETS && c != TOOLS)
                    sv(F_DIVISOR, ls(F_DIVISOR) - data_byte((uint16_t)(AI_NATION_CARGO_COSTS + index)));
                if (ls(F_BEST) == TOOLS || ls(F_BEST) == MUSKETS) {
                    sv(F_DIVISOR, ls(F_DIVISOR) + 4);
                    if ((int16_t)data_word(TURN) >= 0x32 &&
                        data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION))) <=
                            data_byte((uint16_t)(NATION_RANKS + ls(F_NATION))))
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                }
            } else {
                sv(F_DIVISOR, 3);
                if (ls(F_INDEX) == 0x11) {
                    /* liberty bells */
                    sv(F_DIVISOR, (int16_t)(CALLF(selected_colony_building_level, PRINTING_PRESS) << 2) + ls(F_TORIES) + 7);
                    sv(F_DIVISOR, ls(F_DIVISOR) + (cb(0x96) << 2));
                    if (ls(F_TORIES) >= 10)
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                    if (CALLF(nation_has_founding_father, cb(COLONY_NATION), THOMAS_JEFFERSON))
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                    if ((int16_t)data_word(YEAR) < 0x604)
                        sv(F_DIVISOR, 0);
                    if ((int16_t)data_word(YEAR) > 0x640)
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                    if ((int16_t)data_word(YEAR) > 0x6a4)
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
                        sv(F_DIVISOR, 0);
                    if (pop() <= 3)
                        sv(F_DIVISOR, ls(F_DIVISOR) >> 1);
                    if (pop() < 6)
                        sv(F_DIVISOR, ls(F_DIVISOR) >> 1);
                    uint8_t own = data_byte((uint16_t)(NATION_RANKS + ls(F_NATION)));
                    uint8_t player = data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION)));
                    if (player < own)
                        sv(F_DIVISOR, ls(F_DIVISOR) >> 1);
                    if (player > own)
                        sv(F_DIVISOR, ls(F_DIVISOR) << 1);
                    if (data_byte(nrec()) & 4)
                        sv(F_DIVISOR, ls(F_DIVISOR) >> 1);
                    sv(F_DIVISOR, ls(F_DIVISOR) - prod(ls(F_BEST)));
                    sv(F_DIVISOR, CALLF(clamp, lv(F_DIVISOR), 1, 100));
                }
                if (ls(F_INDEX) == 0xd) {
                    /* hammers */
                    v = (int16_t)(5 - (int16_t)((uint16_t)prod(ls(F_BEST)) / 3));
                    sv(F_DIVISOR, v);
                    if (cb(0x1d) & 0x80) {
                        v = (int16_t)(v >> 1);
                        sv(F_DIVISOR, v);
                    }
                    sv(F_DIVISOR, v < 1 ? 1 : v);
                }
                if (ls(F_INDEX) == 0x10) {
                    /* crosses */
                    v = (int16_t)(((uint16_t)prod(ls(F_BEST)) >> 1) + (int16_t)data_word(TURN) / 100 - 6);
                    sv(F_DIVISOR, ls(F_DIVISOR) - v);
                    sv(F_DIVISOR, ls(F_DIVISOR) < 1 ? 1 : ls(F_DIVISOR));
                }
            }
            sv(F_POOR, (int16_t)(((int16_t)(ls(F_POOR) << 3) + 5) * ls(F_DIVISOR)));
            if (ls(F_POOR) > ls(F_BEST_SCORE)) {
                sv(F_BEST_SCORE, lv(F_POOR));
                sv(F_JOB, lv(F_INDEX));
            }
        }
        set_job(ls(F_I), 0x12);
        if ((int16_t)data_word(BEST_TILE_SCORE) >= ls(F_BEST_SCORE)) {
            place(ls(F_I), -1);
            if (data_word(BEST_TILE_PRODUCTION) != 0)
                goto next_colonist;
            if (has(CHURCH) && CALLF(selected_colony_meets_demand, 5) && la(F_JOB_COUNTS, 16) < 3)
                sv(F_JOB, 0x10);
            else
                sv(F_JOB, 0xd);
        }
        set_job(ls(F_I), ls(F_JOB));
        sa(F_JOB_COUNTS, ls(F_JOB), la(F_JOB_COUNTS, ls(F_JOB)) + 1);
    next_colonist:
        CALLF0(selected_colony_compute_production);
    }

    /* what it builds */
    sv(F_FARMING, (int16_t)(CALLF(selected_colony_count_job, 0) + CALLF(selected_colony_count_job, 8)));
    sv(F_FARMERS_FISHERS, (int16_t)(CALLF(selected_colony_count_specialty, 0) + CALLF(selected_colony_count_specialty, 8)));
    cand(0x1d, 0x7f);
    scb(COLONY_PRODUCING, 0xff);
    sv(F_BUILD_DOCKS, 0);
    sv(F_EXPERTS, 0);
    sv(F_TEACHING, 0);
    for (sv(F_I, 0); pop() + tile_colonists() > ls(F_I); inc(F_I)) {
        if (pop() <= ls(F_I))
            saved_ax = CALLF(selected_colony_colonist_specialty, lv(F_I));
        else
            saved_ax = (uint16_t)la(F_SPECIALTIES, ls(F_I));
        sv(F_SPECIALTY, saved_ax);
        if (!CALLF(specialty_is_expert, saved_ax))
            continue;
        inc(F_EXPERTS);
        v = (int16_t)((int16_t)data_word((uint16_t)(JOBS + JOB_SKILL + (ls(F_SPECIALTY) << JOB_SIZE_SHIFT))) % 4);
        if (v < ls(F_TEACHING))
            v = ls(F_TEACHING);
        sv(F_TEACHING, v);
    }
    if ((int16_t)(int8_t)((int8_t)cb(COLONY_POPULATION) >> 1) < ls(F_FARMING) && ls(F_FARMING) > 1)
        sv(F_BUILD_DOCKS, 1);
    if (data_word(DEMAND_BEYOND_STOCK) != 0)
        sv(F_BUILD_DOCKS, 1);
    if (ls(F_TILES) - ls(F_SEA) <= pop() || (lv(F_SEA) != 0 && lv(F_BUILD_DOCKS) != 0)) {
        if (!try_build(DOCKS)) {
            sv(F_BUILD_DOCKS, 0);
            goto school;
        }
    }
    if (!try_build(STOCKADE))
        goto school;
    if (goods(HORSES) >= 2 && !try_build(STABLE))
        goto school;
    if (pop() < 4)
        goto done_building;
    v = (int16_t)(int8_t)((int16_t)pop() / 6);
    sv(F_STORAGE, v);
    if ((uint8_t)v > cb(COLONY_STORAGE_LEVEL) && cb(COLONY_STORAGE_LEVEL) < 1 && !try_build(WAREHOUSE_EXPANSION))
        goto school;
    if (pop() >= 6) {
        if ((cb(COLONY_AI_FLAGS) & 3) ||
            (int16_t)(stat(NATION_WARSHIPS, (int16_t)data_word(PLAYER_NATION)) - 2) > (int16_t)stat(NATION_WARSHIPS, ls(F_NATION)) ||
            pop() >= 0xc)
            if (!try_build(CUSTOM_HOUSE))
                goto school;
    }
    if (!(cb(COLONY_FLAGS) & COLONY_FLAG_WAGON_TRAIN) && (int16_t)data_word(YEAR) < 0x640 &&
        (data_byte((uint16_t)(REGION_FLAGS + ls(F_REGION))) & 1) &&
        (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), lv(F_NATION)) < 0x32 && lv(F_ADJACENT_EUROPEANS) == 0) {
        v = WAGON_TRAIN;
        goto produce_unit;
    }
    if (ls(F_TEACHING) >= 1 && pop() + ls(F_EXPERTS) >= 4 && !try_build(SCHOOLHOUSE))
        goto school;
    if (pop() < 6)
        cor(0x1d, 0x80);
    v = (int16_t)(data_byte((uint16_t)(AI_NATION_CARGO_VALUES + ls(F_NATION) * 16 + MUSKETS)) + (data_byte(DIFFICULTY) >> 1));
    if (((v >= 4 || (int16_t)data_word(TURN) > 0x50) && pop() >= 6 && (goods(TOOLS) >= 0x28 || prod(TOOLS) != 0)) ||
        la(F_SPECIALTY_COUNTS, MASTER_GUNSMITH) != 0)
        if (!try_build(ARMORY))
            goto school;
    if (la(F_SPECIALTY_COUNTS, FIREBRAND_PREACHER) != 0 && !try_build(CHURCH))
        goto school;
    if (!try_build(LUMBER_MILL) || !try_build(FORT))
        goto school;
    if (data_byte((uint16_t)(AI_NATION_CARGO_VALUES + ls(F_NATION) * 16 + MUSKETS)) >= 4 && pop() >= 4 &&
        (goods(ORE) >= 0x28 || prod(ORE) != 0) && !try_build(BLACKSMITHS_SHOP))
        goto school;
    if (cb(COLONY_STORAGE_LEVEL) < (uint8_t)lv(F_STORAGE) && !try_build(WAREHOUSE_EXPANSION))
        goto school;
    if (data_word(PRODUCTION + 2 * PRODUCTION_BELLS) >= 0x18 && !try_build(NEWSPAPER))
        goto school;
    if (data_word(PRODUCTION + 2 * PRODUCTION_BELLS) >= 4 && !try_build(NEWSPAPER))
        goto school;
    if (ls(F_TEACHING) >= 2 && pop() + ls(F_EXPERTS) >= 10 && !try_build(COLLEGE))
        goto school;
    if (pop() < 8)
        goto done_building;
    if (ls(F_TEACHING) >= 3 && pop() + ls(F_EXPERTS) >= 0x10 && !try_build(UNIVERSITY))
        goto school;
    if (!try_build(CHURCH))
        goto school;
    if (pop() >= 10 && !try_build(FORTRESS))
        goto school;
    sv(F_TOP_FACTORY, 0);
    for (sv(F_I, 5); ls(F_I) >= 0; dec(F_I))
        if (CALLF(selected_colony_building_level, U16(chain_byte(ls(F_I), 0))) == 3)
            sv(F_TOP_FACTORY, 1);
    if (lv(F_TOP_FACTORY) && (cb(COLONY_FLAGS) & COLONY_FLAG_COASTAL)) {
        if (!try_build(SHIPYARD))
            goto school;
        if (has(SHIPYARD)) {
            if ((int16_t)((stat(NATION_PEOPLE, ls(F_NATION)) >> 1) + stat(NATION_COLONY_COUNTS, ls(F_NATION))) >=
                stat(NATION_SHIP_HOLDS, ls(F_NATION)))
                goto galleon;
            if (!(built(ls(F_NATION), FRIGATE) == 0 && stat(NATION_WARSHIPS, ls(F_NATION)) != 0) &&
                stat(NATION_WARSHIPS, ls(F_NATION)) < 4) {
                v = PRIVATEER;
                goto produce_unit;
            }
            if (built(ls(F_NATION), FRIGATE) < 1)
                goto frigate;
        }
    }
    sv(F_ARTILLERY, 0);
    for (sv(F_UNIT, ai_stack_at(ls(F_TX), ls(F_TY))); ls(F_UNIT) >= 0; sv(F_UNIT, ai_next_on_tile(ls(F_UNIT))))
        if (unit_type_of(ls(F_UNIT)) == ARTILLERY)
            inc(F_ARTILLERY);
    if (lv(F_TOP_FACTORY) && (lv(F_ARTILLERY) == 0 || lv(F_SOLDIERS) == 0)) {
        if (goods(TOOLS) == 0)
            goto artillery;
        v = ARMORY;
        goto armory_then_artillery;
    }
    for (sv(F_I, 5); ls(F_I) >= 0; dec(F_I))
        if (CALLF(ai_colony_needs_better_factory, lv(F_I)) &&
            !try_build((int16_t)CALLF(building_top_level, U16(chain_byte(ls(F_I), 0)))))
            goto school;
    if (!try_build(CATHEDRAL))
        goto school;
    if (has(SHIPYARD)) {
        v = stat(NATION_WARSHIPS, ls(F_NATION));
        if (built(ls(F_NATION), GALLEON) < (uint8_t)(v < 8 ? v : 8))
            goto galleon;
        if (stat(NATION_WARSHIPS, ls(F_NATION)) < 8)
            goto frigate;
    }
    if (pop() < 10)
        cor(COLONY_FLAGS, 0x10);
    if (ls(F_ARTILLERY) < 3) {
        if (!try_build(ARMORY))
            goto school;
        if (prod(MUSKETS) == 0)
            goto artillery;
        v = ARSENAL;
        goto armory_then_artillery;
    }
    scb(COLONY_PRODUCING, 0xff);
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
    scb(COLONY_PRODUCING, (uint8_t)CALLF(selected_colony_unit_production_code, U16(v)));
    goto school;
done_building:
    cor(0x1d, 0x80);

school:
    /* the schoolhouse teaches a colonist a specialty */
    sv(F_SCHOOL, CALLF(selected_colony_building_level, SCHOOLHOUSE));
    sv(F_SCHOOL_COST, (int16_t)((ls(F_SCHOOL) + (ls(F_SCHOOL) == 3)) << 2));
    if (lv(F_SCHOOL) != 0 && (int8_t)(uint8_t)lv(F_SCHOOL_COST) <= (int8_t)cb(COLONY_UNKNOWN_8C)) {
        sv(F_TEACH, -1);
        if (pop() < 10 && ls(F_FARMERS_FISHERS) <= ls(F_FARMING))
            sv(F_TEACH, (int16_t)CALLF(selected_colony_count_specialty, 8) < ls(F_WATER2) ? 8 : 0);
        for (sv(F_I, 0); ls(F_I) < 6; inc(F_I)) {
            int16_t building = chain_byte(ls(F_I), 0);
            sv(F_WANT_1C0, building);
            sv(F_WANT_1BE, CALLF(selected_colony_building_level, U16(building)));
            v = (uint8_t)lv(F_WANT_1C0) == 3 ? 1 : 2;
            if (v > ls(F_WANT_1BE))
                continue;
            if (prod(chain_byte(ls(F_I), 2)) == 0)
                continue;
            if (la(F_SPECIALTY_COUNTS, chain_byte(ls(F_I), 1)) != 0)
                continue;
            sv(F_TEACH, lv(F_I));
        }
        sv(F_PICKS, 0);
        for (sv(F_I, 0); pop() + tile_colonists() > ls(F_I); inc(F_I)) {
            sv(F_JOB, CALLF(selected_colony_colonist_job, lv(F_I)));
            saved_ax = CALLF(selected_colony_colonist_specialty, lv(F_I));
            sv(F_SPECIALTY, saved_ax);
            if (CALLF(specialty_is_expert, saved_ax) && (ls(F_SPECIALTY) == ls(F_JOB) || ls(F_JOB) == 0x13))
                continue;
            if (ls(F_SPECIALTY) == INDIAN_CONVERT || ls(F_PICKS) >= 0x19)
                continue;
            sa(F_SPECIALTY_COUNTS, ls(F_PICKS), lv(F_I));
            inc(F_PICKS);
        }
        if (lv(F_PICKS) != 0) {
            sv(F_PICK, random((int16_t)(ls(F_PICKS) - 1)));
            sv(F_PICKED, la(F_SPECIALTY_COUNTS, ls(F_PICK)));
            if (ls(F_TEACH) >= 0)
                sv(F_JOB, lv(F_TEACH));
            else
                sv(F_JOB, CALLF(selected_colony_colonist_job, lv(F_PICKED)));
            CALLF(selected_colony_set_colonist_specialty, lv(F_PICKED), lv(F_JOB));
            scb(COLONY_UNKNOWN_8C, 0);
        }
    }

    /* an expert farmer or fisherman bought */
    if (lv(F_BUILD_DOCKS) != 0 && (int8_t)data_byte((uint16_t)(nrec() + EUROPEAN_NATION_TAX_RATE)) <= 0x19 &&
        gold() >= (int16_t)data_word(JOBS + JOB_EXPERT_PRICE)) {
        sv(F_PICKED, -1);
        sv(F_EXPERTS, 0);
        for (sv(F_I, 0); pop() > ls(F_I); inc(F_I)) {
            saved_ax = CALLF(selected_colony_colonist_specialty, lv(F_I));
            sv(F_JOB, saved_ax);
            if (saved_ax == EXPERT_FARMER)
                WB(SS, (uint16_t)(BP - F_EXPERTS), (uint8_t)(RB(SS, (uint16_t)(BP - F_EXPERTS)) | 1));
            if (saved_ax == EXPERT_FISHERMAN)
                WB(SS, (uint16_t)(BP - F_EXPERTS), (uint8_t)(RB(SS, (uint16_t)(BP - F_EXPERTS)) | 2));
            if (!CALLF(specialty_is_expert, saved_ax) && ls(F_JOB) != INDIAN_CONVERT)
                sv(F_PICKED, lv(F_I));
        }
        sv(F_JOB, NO_SPECIALTY);
        if (ls(F_PICKED) >= 0) {
            if (!(RB(SS, (uint16_t)(BP - F_EXPERTS)) & 2) && has(DOCKS))
                sv(F_JOB, EXPERT_FISHERMAN);
            else if (!(RB(SS, (uint16_t)(BP - F_EXPERTS)) & 1))
                sv(F_JOB, EXPERT_FARMER);
        }
        if (ls(F_JOB) != NO_SPECIALTY) {
            CALLF(selected_colony_set_colonist_specialty, lv(F_PICKED), lv(F_JOB));
            /* (the price is read with the colonist's index for the specialty) */
            add_gold(-(int32_t)(int16_t)data_word((uint16_t)(JOBS + JOB_EXPERT_PRICE + (ls(F_PICKED) << JOB_SIZE_SHIFT))));
            CALLF(nation_change_tax_rate, 0x17e0, 1);    /* "KINGTAX" */
        }
    }
    /* horses for a colony with a carrier */
    if (goods(HORSES) < 2 && (int16_t)data_word(TURN) >= 0x28) {
        sv(F_UNIT, ai_stack_at(cb(COLONY_X), cb(COLONY_Y)));
        if (unit_type_byte(unit_type_of(ls(F_UNIT)), UNIT_TYPE_CARGO) != 0 && gold() >= 10) {
            add_gold(-10);
            set_goods(HORSES, 2);
        }
    }
    set_data_word(AI_COLONY_PLANNING, 0);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return_nothing();
    lift_result_long = 0;   /* (a call made unchecked may have set it: DX is not this function's) */
}
