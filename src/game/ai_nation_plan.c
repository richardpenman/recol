/* A computer player's plan for its turn (overlay 13, ai_nation_plan): its units are marked
 * (ships full, soldiers and pioneers together, the coastal traders), goals are added for foreign
 * ships, colonies and villages near its own, its colonies' defence and cargo, its regions are
 * rated (AI_REGION_VALUES), and each idle unit gets the nearest worthwhile goal it can serve.
 *
 * The original keeps its many locals in a 0x1e4-byte stack frame and reads some of them before
 * setting them on some paths; this keeps them in the same frame, in the emulated stack (L(offset)
 * below is the word at bp - offset), so that every path reads what the original would. */
#include "ai.h"

/* Bitmasks of land regions: foreign colonies the nation may take over, or settle next to. */
enum {
    AI_REGIONS_TO_TAKE = 0x173c,        /* word: a bit per land region */
    AI_REGIONS_TO_SETTLE = 0x173e,      /* word */
    AI_COLONIES_WITH_GOODS = 0x1734,    /* a word per European nation: colonies with goods to carry */
    AI_COARSE_MAP = 0x9faa,             /* 15 x 18 bytes, a byte per 4 x 4 tiles ((x >> 2) * 18 +
                                           (y >> 2)): 1 the nation's units, 4 colonists, 2 colonies */
    AI_COARSE_MAP_SIZE = 0x10e,
    AI_UNKNOWN_A13C = 0xa13c,           /* 16 bytes cleared by ai_nation_plan */
    AI_REGION_THREATS = 0x9e98,         /* a byte per land region: the largest foreign colony there,
                                           or the foreign units (at most 4) */
    AI_CARGO_VALUES = 0x84bc,           /* per European nation a byte per cargo: what it is worth
                                           carrying */
    COLONY_UNKNOWN_1E = 0x1e,           /* byte: counted down with COLONY_AI_DEFENDERS_WANTED */
    COLONY_AI_DEFENDERS_WANTED = 0x8e,  /* signed byte: soldiers a computer player's colony wants */
    COLONY_AI_GOODS_BONUS = 0x8f,       /* signed byte: added (x 8) to its goods' worth */
    COLONY_KEPT_GOODS = 0x90,           /* word: a bit per cargo (tools, muskets: kept, not sold) */
    GOAL_KIND_SHIP = 0, GOAL_KIND_SETTLE = 1, GOAL_KIND_STACK = 2, GOAL_KIND_DEFEND = 3,
    GOAL_KIND_ATTACK = 4, GOAL_KIND_CAPTURE = 7,
};

#define L(offset) ((int16_t)RW(SS, (uint16_t)(BP - (offset))))
#define SET(offset, value) WW(SS, (uint16_t)(BP - (offset)), (uint16_t)(value))
#define INC(offset) SET(offset, L(offset) + 1)
#define WORDS_1D8(i) (uint16_t)(BP - 0x1d8 + (i) * 2)  /* 64 words: per goal, the units sent (and more) */
#define WORDS_14C(i) (uint16_t)(BP - 0x14c + (i) * 2)  /* 128 words: per tribe and region, villagers */

static uint16_t goal_record(int16_t nation, int16_t index) { return (uint16_t)(AI_GOALS + (nation * 64 + index) * 4); }
static uint16_t selected(void) { return data_word(SELECTED_COLONY_RECORD); }
static uint8_t col_byte(uint16_t field) { return data_byte((uint16_t)(selected() + field)); }
static uint8_t region_byte(uint16_t table, int16_t nation, int16_t region) { return data_byte((uint16_t)(table + nation * 16 + region)); }
static uint16_t region_bit(int16_t region) { return (uint16_t)(1u << (region & 0x1f)); }
static uint8_t built(int16_t nation, int type) { return data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 0x13 + type)); }
static void or_unit_status(int16_t unit, uint8_t bits) { set_unit_byte(unit, UNIT_STATUS, unit_byte(unit, UNIT_STATUS) | bits); }
static int16_t abs16(int16_t v) { return v > 0 ? v : (int16_t)-v; }
static int is_lake(int16_t x, int16_t y) { return (uint8_t)CALLF(map_region, U16(x), U16(y)) == 1; }

static void colony_stack_goal(int16_t nation, int16_t peace);

/* Lowers the colony's wanted defenders for each unit of the kind on its tile (they stay: 'A'). */
static void keep_defenders(int16_t first, int type, int veteran_wanted)
{
    for (int16_t unit = first; unit >= 0; unit = ai_next_on_tile(unit)) {
        SET(0x152, unit);
        if ((int8_t)col_byte(COLONY_AI_DEFENDERS_WANTED) <= 0)
            return;
        if (unit_type_of(unit) != type)
            continue;
        if (veteran_wanted >= 0 && (unit_byte(unit, UNIT_SPECIALTY) == VETERAN_SOLDIER) != veteran_wanted)
            continue;
        uint16_t record = selected();
        set_data_byte((uint16_t)(record + COLONY_AI_DEFENDERS_WANTED),
                      (uint8_t)(data_byte((uint16_t)(record + COLONY_AI_DEFENDERS_WANTED)) - 1));
        if (data_byte((uint16_t)(record + COLONY_UNKNOWN_1E)))
            set_data_byte((uint16_t)(record + COLONY_UNKNOWN_1E), (uint8_t)(data_byte((uint16_t)(record + COLONY_UNKNOWN_1E)) - 1));
        set_unit_byte(L(0x152), UNIT_AI_PLAN, 'A');
    }
    SET(0x152, -1);
}

/* The nation's own colony: its goods are a candidate for transport, its defenders are counted. */
static void own_colony(int16_t nation)
{
    uint16_t record = selected();
    uint16_t coarse = (uint16_t)(AI_COARSE_MAP + (data_byte(record) >> 2) * 18 + (data_byte((uint16_t)(record + 1)) >> 2));
    set_data_byte(coarse, data_byte(coarse) | 2);
    if (!(data_byte((uint16_t)(COLONIES + L(0x3c) * COLONY_SIZE + COLONY_FLAGS)) & COLONY_FLAG_COASTAL))
        return;
    if (col_byte(COLONY_AI_FLAGS) & 3)
        CALLF(ai_goal_add, U16(nation), col_byte(COLONY_X), col_byte(COLONY_Y), GOAL_KIND_SHIP,
              (col_byte(COLONY_AI_FLAGS) & 2) ? 8 : 5);
    SET(0x16, 0);
    SET(0x18, 0);
    SET(0x3e, 0);
    SET(0x42, 0);
    SET(0x1de, 0);
    SET(0x46, CALLF0(selected_colony_storage_capacity));
    SET(0x12, CALLF(map_land_region, col_byte(COLONY_X), col_byte(COLONY_Y)));
    SET(0x14, ai_stack_at(col_byte(COLONY_X), col_byte(COLONY_Y)));
    int32_t worth = 0;
    for (int16_t unit = L(0x14); SET(0x152, unit), unit >= 0; unit = ai_next_on_tile(L(0x152))) {
        if (unit_type_of(unit) == PIONEER && !(col_byte(COLONY_AI_FLAGS) & 0x80)) {
            INC(0x3e);
            SET(0x1de, 1);
            worth += 800;
        }
        if (region_byte(AI_REGION_VALUES, nation, L(0x12)) == 0 && !is_ship_type(unit_type_of(unit)) &&
            unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) > 1 && unit_byte(unit, UNIT_AI_PLAN) != 'G' &&
            unit_byte(unit, UNIT_AI_PLAN) != 'A') {
            SET(0x42, 1);
            SET(0x1de, 1);
            worth += 1500;
            INC(0x3e);
        }
    }
    for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        SET(0x14e, cargo);
        int16_t amount = (int16_t)data_word((uint16_t)(selected() + COLONY_GOODS + cargo * 2));
        int16_t capacity = L(0x46);
        SET(0x28, amount);
        if (amount < capacity) {
            if (cargo == HORSES) {
                amount = (int16_t)(L(0x28) + (int16_t)(25 - capacity));
                if (amount < 0)
                    amount = 0;
                SET(0x28, amount);
            }
        } else {
            amount = (int16_t)(amount << 1);
            SET(0x28, amount);
        }
        if (amount > capacity)
            amount = capacity;
        SET(0x30, (int16_t)(amount + 25) / 100);
        if (cargo == FOOD || cargo == LUMBER || cargo == TRADE_GOODS)
            continue;
        if (cargo == TOOLS || cargo == MUSKETS) {
            if (!(data_word((uint16_t)(selected() + COLONY_KEPT_GOODS)) & (1u << cargo)))
                continue;
            SET(0x28, L(0x28) - 100);
        }
        if (L(0x28) >= 75)
            SET(0x1de, 1);
        if (L(0x28) < 0)
            continue;
        worth += (int32_t)data_byte((uint16_t)(AI_CARGO_VALUES + nation * 16 + cargo)) * L(0x28);
        SET(0x3e, L(0x3e) + L(0x30));
    }
    SET(0x18, (uint16_t)worth);
    SET(0x16, (uint16_t)((uint32_t)worth >> 16));
    if (L(0x1de)) {
        uint16_t count = (uint16_t)(AI_COLONIES_WITH_GOODS + nation * 2);
        set_data_word(count, (uint16_t)(data_word(count) + 1));
        worth += (int16_t)((int8_t)col_byte(COLONY_AI_GOODS_BONUS) << 3);
        if (worth > 0x7fff)
            worth = 0x7fff;
        SET(0x18, (uint16_t)worth);
        SET(0x16, (uint16_t)((uint32_t)worth >> 16));
        CALLF(ai_candidate_add, U16(L(0x3c)), U16(worth), U16(L(0x3e)), U16(L(0x42)));
    }
    if ((int8_t)col_byte(COLONY_AI_DEFENDERS_WANTED) <= 0)
        return;
    SET(0x26, CALLF(unit_stack_total, U16(L(0x14)), STACK_ARMED_LAND_UNITS));
    int16_t wanted = (int8_t)col_byte(COLONY_AI_DEFENDERS_WANTED);
    if (wanted > L(0x26)) {
        SET(0x1e2, wanted);
        SET(0x1e4, col_byte(COLONY_NATION) == (uint8_t)nation ? (int16_t)(wanted - L(0x26) + 2) : 2);
        CALLF(ai_goal_add, U16(nation), col_byte(COLONY_X), col_byte(COLONY_Y), GOAL_KIND_DEFEND, U16(L(0x1e4)));
    }
    keep_defenders(L(0x14), ARTILLERY, -1);
    keep_defenders(L(0x14), SOLDIER, 0);
    keep_defenders(L(0x14), SOLDIER, 1);
    keep_defenders(L(0x14), DRAGOON, 0);
    keep_defenders(L(0x14), DRAGOON, 1);
}

/* A foreign colony seen: whether to take it (a stronger presence in its region) or settle next
 * to it (no colony of the nation's there yet); the goal goes to the best land tile around. */
static int foreign_colony_goals(int16_t nation)
{
    SET(0x2c, 0);
    SET(0x1da, 0);
    int16_t region = L(0x12);
    int16_t owner = col_byte(COLONY_NATION);
    if (region_byte(REGION_COLONY_COUNTS, owner, region) > region_byte(REGION_COLONY_COUNTS, nation, region) &&
        region_byte(REGION_PEOPLE, owner, region) >= 8)
        SET(0x2c, 1);
    if (region_byte(REGION_COLONY_COUNTS, nation, region) == 0 && region_byte(REGION_PEOPLE, owner, region) < 8)
        SET(0x1da, 1);
    if (!L(0x2c) && !L(0x1da))
        return 0;
    SET(0x158, -99);
    SET(0x22, col_byte(COLONY_X));
    SET(0x2a, col_byte(COLONY_Y));
    for (SET(4, -3); L(4) <= 3; INC(4))
        for (SET(8, -3); L(8) <= 3; INC(8)) {
            SET(0x38, col_byte(COLONY_Y) + L(8));
            SET(0x34, col_byte(COLONY_X) + L(4));
            if (!CALLF(map_is_water, U16(L(0x34)), U16(L(0x38))) || !is_lake(L(0x34), L(0x38)))
                continue;
            SET(2, 0);
            for (SET(0x2e, 0); L(0x2e) < 8; INC(0x2e)) {
                SET(0x4a, direction_dy(L(0x2e)) + L(0x38));
                SET(0x32, direction_dx(L(0x2e)) + L(0x34));
                if (!CALLF(map_is_water, U16(L(0x32)), U16(L(0x4a))) &&
                    (int16_t)CALLF(map_land_region, U16(L(0x32)), U16(L(0x4a))) == region)
                    INC(2);
            }
            if (L(2) == 0)
                continue;
            SET(0x1e4, abs16(L(4)));
            SET(0xc, (int16_t)((abs16(L(8)) + L(2) + L(0x1e4)) << 1));
            if (L(0xc) >= L(0x158)) {
                SET(0x158, L(0xc));
                SET(0x22, L(0x34));
                SET(0x2a, L(0x38));
            }
        }
    if (L(0x158) <= 0 || (int16_t)CALLF(map_unit_nation, U16(L(0x22)), U16(L(0x2a))) >= 0)
        return 0;
    if (L(0x2c))
        set_data_word(AI_REGIONS_TO_TAKE, data_word(AI_REGIONS_TO_TAKE) | region_bit(region));
    else
        set_data_word(AI_REGIONS_TO_SETTLE, data_word(AI_REGIONS_TO_SETTLE) | region_bit(region));
    SET(0xc, L(0x2c) ? 3 : 2);
    owner = col_byte(COLONY_NATION);
    if (owner < EUROPEAN_NATION_COUNT && is_human_player(owner)) {
        INC(0xc);
        int16_t colonies = 0;
        for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
            colonies = (int16_t)(colonies + region_byte(REGION_COLONY_COUNTS, other, region));
        if (colonies == region_byte(REGION_COLONY_COUNTS, owner, region)) {
            if ((int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)) >= 16)
                INC(0xc);
            if ((int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)) >= 64)
                INC(0xc);
        }
    }
    int16_t colonies = 0;
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        colonies = (int16_t)(colonies + region_byte(REGION_COLONY_COUNTS, other, region));
    if ((int16_t)(colonies << 4) > (int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)))
        SET(0xc, L(0xc) - 1);
    if ((CALLF(nation_relation, U16(nation), col_byte(COLONY_NATION)) & 0x60) == 0x20)
        INC(0xc);
    if ((int16_t)data_word(TURN) < 150)
        SET(0xc, L(0xc) << 1);
    SET(0x152, ai_stack_at(col_byte(COLONY_X), col_byte(COLONY_Y)));
    SET(0xe, (int16_t)(CALLF(unit_stack_total, U16(L(0x152)), STACK_UNITS) + (int8_t)col_byte(COLONY_POPULATION)));
    if ((int16_t)((int16_t)data_word(TURN) / -50 + 6) >= L(0xe)) {
        SET(0x2c, 0);
        SET(0x1da, 0);
    }
    if (!L(0x2c) && !L(0x1da))
        return 0;
    CALLF(ai_goal_add, U16(nation), U16(L(0x22)), U16(L(0x2a)), L(0x2c) ? GOAL_KIND_CAPTURE : GOAL_KIND_SETTLE,
          U16(L(0xc)));
    return 0;
}

/* The best water tile two tiles from a foreign colony (most water neighbours next to it) for a
 * ship to wait at. */
static void blockade_goal(int16_t nation)
{
    SET(0x158, 0);
    SET(0x44, CALLF(current_colony_has_building, FORT));
    for (SET(8, -2); L(8) <= 2; INC(8))
        for (SET(4, -2); L(4) <= 2; INC(4)) {
            if (L(4) == 0 && L(8) == 0)
                continue;
            if (abs16(L(4)) != 2 && abs16(L(8)) != 2)
                continue;
            SET(0x38, col_byte(COLONY_Y) + L(8));
            SET(0x34, col_byte(COLONY_X) + L(4));
            if (!CALLF(map_is_inner_tile, U16(L(0x34)), U16(L(0x38))) ||
                !CALLF(map_is_water, U16(L(0x34)), U16(L(0x38))) || !is_lake(L(0x34), L(0x38)))
                continue;
            SET(0xc, 0);
            for (SET(0x24, 0); L(0x24) < 8; INC(0x24)) {
                SET(0x4a, direction_dy(L(0x24)) + L(0x38));
                SET(0x32, direction_dx(L(0x24)) + L(0x34));
                if (!CALLF(map_is_inner_tile, U16(L(0x32)), U16(L(0x4a))) ||
                    !CALLF(map_is_water, U16(L(0x32)), U16(L(0x4a))) || !is_lake(L(0x32), L(0x4a)))
                    continue;
                SET(0x1e2, L(0x32) - col_byte(COLONY_X));
                if (abs16(L(0x1e2)) > 1)
                    continue;
                SET(0x1e2, L(0x4a) - col_byte(COLONY_Y));
                if (abs16(L(0x1e2)) <= 1)
                    INC(0xc);
            }
            if (L(0xc) > L(0x158)) {
                SET(0x158, L(0xc));
                SET(0x22, L(0x34));
                SET(0x2a, L(0x38));
            }
        }
    if (L(0x158) > 0) {
        int16_t priority = (int16_t)(((int8_t)col_byte(COLONY_POPULATION) + 4) >> 3);
        if (priority > 2)
            priority = 2;
        CALLF(ai_goal_add, U16(nation), U16(L(0x22)), U16(L(0x2a)), GOAL_KIND_SHIP, U16(priority + 2));
    }
}

/* Whether the nation sees the colony's tile (always, late in the game or for the natives). */
static int colony_seen(int16_t nation, int16_t limit)
{
    if ((int16_t)(data_byte(DIFFICULTY) * data_word(TURN)) > limit || nation >= EUROPEAN_NATION_COUNT)
        return 1;
    uint16_t seen = (uint8_t)CALLF(map_visibility, col_byte(COLONY_X), col_byte(COLONY_Y));
    return ((0x10u << (nation & 0xff)) & seen) != 0;
}

static void colony_goals(int16_t nation)
{
    SET(0x1e2, (AX & 0xff00) | (nation & 0xff));
    SET(0x12, CALLF(map_land_region, col_byte(COLONY_X), col_byte(COLONY_Y)));
    int16_t peace;
    if (!colony_seen(nation, 180) && col_byte(COLONY_NATION) < EUROPEAN_NATION_COUNT &&
        is_human_player(col_byte(COLONY_NATION)))
        goto unseen;
    peace = (CALLF(nation_relation, U16(nation), col_byte(COLONY_NATION)) & 0x48) == 0x40;
    SET(0x150, peace);
    colony_stack_goal(nation, peace);
    if (L(0x150) != 0)
        return;
    SET(0x152, ai_stack_at(col_byte(COLONY_X), col_byte(COLONY_Y)));
    if (!(col_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL))
        goto unseen;
    if ((int16_t)(L(0x152) + data_word(TURN)) % 4 == 0 && CALLF(unit_stack_total, U16(L(0x152)), STACK_CARGO_HOLDS) == 0)
        goto unseen;
    blockade_goal(nation);
unseen:
    if (!colony_seen(nation, 200))
        return;
    foreign_colony_goals(nation);
}

/* A foreign colony in a region where the nation has colonies or units, now and then: if its
 * people outnumber what the turn allows, a goal to attack (at peace: less so). */
static void colony_stack_goal(int16_t nation, int16_t peace)
{
    int16_t region = L(0x12);
    if (region_byte(REGION_COLONY_COUNTS, nation, region) + region_byte(REGION_UNIT_COUNTS, nation, region) == 0)
        return;
    if (!(((uint8_t)L(0x3c) + (uint8_t)data_word(TURN)) & 3))
        return;
    SET(0x152, ai_stack_at(col_byte(COLONY_X), col_byte(COLONY_Y)));
    SET(0xe, (int16_t)(CALLF(unit_stack_total, U16(L(0x152)), STACK_UNITS) + (int8_t)col_byte(COLONY_POPULATION)));
    if ((int16_t)((int16_t)data_word(TURN) / -50 + 6) >= L(0xe))
        return;
    CALLF(ai_goal_add, U16(nation), col_byte(COLONY_X), col_byte(COLONY_Y), GOAL_KIND_ATTACK, peace ? 3 : 5);
}

/* The units are marked and their orders reset; foreign ships seen become goals. */
static void mark_units(int16_t nation)
{
    SET(0xa, 0);
    for (SET(0x152, 0); L(0x152) < (int16_t)data_word(UNIT_COUNT); INC(0x152)) {
        int16_t unit = L(0x152);
        if (unit_nation_of(unit) != (uint8_t)nation) {
            uint8_t type = unit_type_of(unit);
            if (!is_ship_type(type) || (type == FRIGATE && !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)))
                continue;
            uint8_t seen = unit_byte(unit, UNIT_NATION);
            if (!((0x10u << (nation & 0xff)) & seen))
                continue;
            if ((CALLF(nation_relation, U16(nation), U16(seen & 0x0f)) & 0x60) != 0x20 && unit_type_of(unit) != PRIVATEER)
                continue;
            CALLF(ai_goal_add, U16(nation), unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), GOAL_KIND_SHIP, 3);
            continue;
        }
        SET(0x34, unit_byte(unit, UNIT_X));
        SET(0x38, unit_byte(unit, UNIT_Y));
        if (unit_byte(unit, UNIT_AI_PLAN) == 'A')
            set_unit_byte(unit, UNIT_AI_PLAN, 'G');
        set_unit_byte(unit, UNIT_STATUS, unit_byte(unit, UNIT_STATUS) & 0xd1);
        if (unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFY || unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFIED)
            or_unit_status(unit, 2);
        if ((int16_t)CALLF(unit_stack_total, U16(unit), STACK_SOLDIERS) > 1 ||
            CALLF(unit_stack_total, U16(unit), STACK_SOLDIERS_AND_VETERANS) != 0)
            SET(0x1c, 1);
        else
            SET(0x1c, 0);
        SET(0x1a, CALLF(unit_stack_total, U16(unit), STACK_PIONEERS));
        if (L(0x1c) || L(0x1a)) {
            /* a ship counts only when it and the ships listed before it on its tile are full */
            SET(2, 1);
            if (is_ship_type(unit_type_of(unit))) {
                if (unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) != unit_byte(unit, UNIT_CARGO_COUNT))
                    SET(2, 0);
                if (L(2)) {
                    SET(0x40, unit);
                    AX = (uint16_t)unit;
                    int16_t other = (int16_t)CALLF0(unit_first_on_tile);
                    for (SET(0x152, other); L(2) && L(0x152) >= 0; SET(0x152, ai_next_on_tile(L(0x152)))) {
                        other = L(0x152);
                        if (is_ship_type(unit_type_of(other)) &&
                            unit_type_byte(unit_type_of(other), UNIT_TYPE_CARGO) != unit_byte(other, UNIT_CARGO_COUNT) &&
                            other < L(0x40))
                            SET(2, 0);
                    }
                    SET(0x152, L(0x40));
                }
            }
            if (L(2)) {
                if (L(0x1c))
                    or_unit_status(unit, 0xc);
                if (L(0x1a))
                    or_unit_status(unit, 4);
            }
        }
        /* one coastal trader: a merchantman (or a caravel when it has more than one) */
        if (L(0xa) == 0 && is_ship_type(unit_type_of(unit)) && !(unit_byte(unit, UNIT_STATUS) & 0xc)) {
            int mark;
            uint8_t merchantmen = built(nation, MERCHANTMAN);
            if (merchantmen + built(nation, GALLEON) >= 2 && merchantmen != 0)
                mark = unit_type_of(unit) == MERCHANTMAN;
            else
                mark = unit_type_of(unit) == CARAVEL && built(nation, CARAVEL) > 1;
            if (mark) {
                or_unit_status(unit, 0x20);
                SET(0xa, 1);
            }
        }
        if (!CALLF(map_is_inner_tile, U16(L(0x34)), U16(L(0x38)))) {
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_SENTRY);
            continue;
        }
        uint16_t coarse = (uint16_t)(AI_COARSE_MAP + (L(0x34) >> 2) * 18 + (L(0x38) >> 2));
        set_data_byte(coarse, data_byte(coarse) | (CALLF(unit_can_join_colony, U16(unit)) == 0 ? 1 : 5));
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        if (orders == ORDERS_GO_TO || orders == ORDERS_TRADE_ROUTE || orders == ORDERS_SENTRY ||
            (orders >= 10 && unit_byte(unit, UNIT_AI_PLAN) != '1'))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        if ((int16_t)CALLF(ai_find_adjacent_enemy, U16(L(0x34)), U16(L(0x38)), U16(nation), 1) >= 0)
            set_unit_byte(unit, UNIT_ORDERS, 10);
        if (CALLF(map_is_water, U16(L(0x34)), U16(L(0x38))) && !is_ship_type(unit_type_of(unit)))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_SENTRY);
    }
}

/* Villages: their villagers are counted per tribe and region; hostile ones near the nation's
 * colonies become goals; a region of villages without colonies, a place to settle. */
static void village_goals(int16_t nation)
{
    for (SET(0x3c, 0); L(0x3c) < (int16_t)data_word(VILLAGE_COUNT); INC(0x3c)) {
        CALLF(village_select, U16(L(0x3c)));
        uint16_t village = data_word(SELECTED_VILLAGE_RECORD);
        SET(0x12, CALLF(map_land_region, data_byte(village), data_byte((uint16_t)(village + 1))));
        int16_t region = L(0x12);
        SET(0x1dc, CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)));
        village = data_word(SELECTED_VILLAGE_RECORD);
        uint16_t count = WORDS_14C(data_word(SELECTED_TRIBE) * 16 + region);
        WW(SS, count, (uint16_t)(RW(SS, count) + data_byte((uint16_t)(village + VILLAGE_POPULATION))));
        if (region_byte(REGION_COLONY_COUNTS, nation, region) + region_byte(REGION_UNIT_COUNTS, nation, region) != 0 &&
            (L(0x1dc) >= 75 || (CALLF(nation_relation, U16(nation), data_word(SELECTED_TRIBE_NATION)) & 2))) {
            village = data_word(SELECTED_VILLAGE_RECORD);
            CALLF(ai_goal_add, U16(nation), data_byte(village), data_byte((uint16_t)(village + 1)), GOAL_KIND_ATTACK,
                  (int8_t)data_byte((uint16_t)(village + 5)) < 0 ? 2 : 4);
        }
        if ((data_word(AI_REGIONS_TO_TAKE) & region_bit(L(0x12))) || (data_word(AI_REGIONS_TO_SETTLE) & region_bit(L(0x12))) ||
            region_byte(REGION_COLONY_COUNTS, nation, L(0x12)) != 0)
            continue;
        SET(0x22, -1);
        SET(0x2a, -1);
        SET(0x158, -1);
        for (SET(0x24, 0); L(0x24) < 8; INC(0x24)) {
            village = data_word(SELECTED_VILLAGE_RECORD);
            SET(0x38, direction_dy(L(0x24)) + data_byte((uint16_t)(village + 1)));
            SET(0x34, direction_dx(L(0x24)) + data_byte(village));
            if (!CALLF(map_is_water, U16(L(0x34)), U16(L(0x38))) || !is_lake(L(0x34), L(0x38)))
                continue;
            SET(0xc, 0);
            for (SET(0x2e, 0); L(0x2e) < 8; INC(0x2e)) {
                SET(0x4a, direction_dy(L(0x2e)) + L(0x38));
                SET(0x32, direction_dx(L(0x2e)) + L(0x34));
                if (!CALLF(map_is_water, U16(L(0x32)), U16(L(0x4a))) &&
                    (int16_t)CALLF(map_land_region, U16(L(0x32)), U16(L(0x4a))) == L(0x12))
                    INC(0xc);
            }
            if (L(0xc) > L(0x158)) {
                SET(0x158, L(0xc));
                SET(0x22, L(0x34));
                SET(0x2a, L(0x38));
            }
        }
        if (L(0x22) <= 0)
            continue;
        CALLF(ai_goal_add, U16(nation), U16(L(0x22)), U16(L(0x2a)), GOAL_KIND_SETTLE, 2);
        set_data_word(AI_REGIONS_TO_SETTLE, data_word(AI_REGIONS_TO_SETTLE) | region_bit(L(0x12)));
    }
}

/* Rates each land region for the nation (AI_REGION_VALUES: 0 crowded, 3 contested, 4 threatened
 * or empty of its own, 6 room) and the threats there (AI_REGION_THREATS). */
static void rate_regions(int16_t nation)
{
    for (SET(0x3c, 0); L(0x3c) < 16; INC(0x3c)) {
        int16_t region = L(0x3c);
        SET(6, region_byte(AI_REGION_VALUES, nation, region));
        SET(0x36, 0);
        SET(0x20, 0);
        SET(0x154, 0);
        SET(0x1e0, 0);
        for (SET(0x48, 0); L(0x48) < EUROPEAN_NATION_COUNT; INC(0x48)) {
            int16_t other = L(0x48);
            SET(0x154, L(0x154) + region_byte(REGION_PEOPLE, other, region));
            uint8_t colonies = region_byte(REGION_COLONY_COUNTS, other, region);
            SET(0x1e0, L(0x1e0) + colonies);
            if (nation == other)
                continue;
            if (colonies == 0 && region_byte(REGION_UNIT_COUNTS, other, region) == 0)
                continue;
            if ((CALLF(nation_relation, U16(nation), U16(other)) & 0x60) != 0x20 &&
                (CALLF(nation_relation, U16(nation), U16(L(0x48))) & 0x48) == 0x40)
                continue;
            if (region_byte(NATION_REGION_STRENGTH, nation, region) > region_byte(NATION_REGION_STRENGTH, L(0x48), region) ||
                region_byte(REGION_COLONY_COUNTS, nation, region) == 0)
                INC(0x20);
            else
                INC(0x36);
        }
        for (SET(0x48, 4); L(0x48) < 12; INC(0x48)) {
            CALLF(tribe_select, U16(L(0x48) - 4));
            int16_t index = (int16_t)(data_word(SELECTED_TRIBE) * 16 + region);
            int16_t villagers = (int16_t)RW(SS, WORDS_14C(index));
            SET(0x154, L(0x154) + (int16_t)(villagers << 1));
            if (data_byte((uint16_t)(NATION_REGION_STRENGTH + 4 * 16 + index)) == 0 && villagers == 0)
                continue;
            if ((int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)) < 75 &&
                !(CALLF(nation_relation, U16(nation), U16(L(0x48))) & 2))
                continue;
            uint8_t theirs = data_byte((uint16_t)(NATION_REGION_STRENGTH + 4 * 16 + data_word(SELECTED_TRIBE) * 16 + region));
            if (region_byte(NATION_REGION_STRENGTH, nation, region) > theirs || region_byte(REGION_COLONY_COUNTS, nation, region) == 0)
                INC(0x20);
            else
                INC(0x36);
        }
        uint16_t value = (uint16_t)(AI_REGION_VALUES + nation * 16 + region);
        SET(0x1e4, nation * 16 + region);
        int16_t crowd = (int16_t)((region_byte(REGION_COLONY_COUNTS, nation, region) + L(0x1e0)) * 20);
        set_data_byte(value, crowd > (int16_t)data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)) ? 0 : 6);
        if (L(0x20))
            set_data_byte(value, 4);
        if (L(0x36))
            set_data_byte(value, 3);
        if (region_byte(REGION_UNIT_COUNTS, nation, region) == 0 && region_byte(REGION_COLONY_COUNTS, nation, region) == 0)
            set_data_byte(value, 4);
        for (SET(0x14, 0); L(0x14) < (int16_t)data_word(COLONY_COUNT); INC(0x14)) {
            CALLF(colony_select, U16(L(0x14)));
            if (col_byte(COLONY_NATION) == (uint8_t)nation)
                continue;
            if ((int16_t)CALLF(map_land_region, col_byte(COLONY_X), col_byte(COLONY_Y)) != L(0x3c))
                continue;
            int16_t size = (int8_t)col_byte(COLONY_POPULATION);
            uint16_t threat = (uint16_t)(AI_REGION_THREATS + L(0x3c));
            if (data_byte(threat) < size)
                set_data_byte(threat, (uint8_t)size);
        }
        SET(0x1e, 0);
        for (SET(0x48, 0); L(0x48) < EUROPEAN_NATION_COUNT; INC(0x48))
            if (nation != L(0x48))
                SET(0x1e, L(0x1e) + region_byte(REGION_UNIT_COUNTS, L(0x48), L(0x3c)));
        if (L(0x1e) > 4)
            SET(0x1e, 4);
        uint16_t threat = (uint16_t)(AI_REGION_THREATS + L(0x3c));
        if (data_byte(threat) < L(0x1e))
            set_data_byte(threat, (uint8_t)L(0x1e));
    }
}

/* Each idle unit of the nation goes for the goal of a kind it can serve (unit type roles) that
 * is nearest for its priority and the units already sent there. */
static void assign_goals(int16_t nation)
{
    for (SET(0x152, 0); L(0x152) < (int16_t)data_word(UNIT_COUNT); INC(0x152)) {
        int16_t unit = L(0x152);
        if (unit_nation_of(unit) != (uint8_t)nation || unit_byte(unit, UNIT_AI_PLAN) == 'A')
            continue;
        if (unit_byte(unit, UNIT_ORDERS) < 10)
            set_unit_byte(unit, UNIT_AI_PLAN, '?');
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        if (orders != ORDERS_NONE && orders != ORDERS_FORTIFY && orders != ORDERS_FORTIFIED)
            continue;
        if (unit_byte(unit, UNIT_AI_PLAN) == 't' || unit_byte(unit, UNIT_AI_PLAN) == 'i')
            set_unit_byte(unit, UNIT_AI_PLAN, '?');
        SET(0x158, 9999);
        SET(0x4c, -1);
        SET(0x34, unit_byte(unit, UNIT_X));
        SET(0x38, unit_byte(unit, UNIT_Y));
        SET(0x12, CALLF(map_land_region, U16(L(0x34)), U16(L(0x38))));
        int16_t region = L(0x12);
        if (unit_type_of(unit) == SOLDIER || unit_type_of(unit) == DRAGOON) {
            uint8_t units = region_byte(REGION_UNIT_COUNTS, nation, region);
            SET(0x1e, units);
            if (units < 3 && (units < 2 || region_byte(REGION_COLONY_COUNTS, nation, region) == 0))
                continue;
        }
        for (SET(0x3c, 0); L(0x3c) < 64; INC(0x3c)) {
            uint16_t record = goal_record(nation, L(0x3c));
            uint8_t kind = data_byte((uint16_t)(record + AI_GOAL_KIND));
            if (kind == 0xff)
                continue;
            uint8_t type = unit_type_of(unit);
            if (!((1u << (kind & 0x1f)) & unit_type_byte(type, UNIT_TYPE_AI_ROLES)))
                continue;
            int16_t gx = (int8_t)data_byte((uint16_t)(record + AI_GOAL_X)), gy = (int8_t)data_byte((uint16_t)(record + AI_GOAL_Y));
            if ((int16_t)CALLF(map_land_region, U16(gx), U16(gy)) != L(0x12) && !is_ship_type(unit_type_of(unit)))
                continue;
            if (kind == GOAL_KIND_SETTLE && !(unit_byte(unit, UNIT_STATUS) & 4))
                continue;
            if (kind == GOAL_KIND_CAPTURE && !(unit_byte(unit, UNIT_STATUS) & 8))
                continue;
            int16_t distance = (int16_t)CALLF(map_distance_between, U16(L(0x34)), U16(L(0x38)), U16(gx), U16(gy));
            int16_t priority = (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY));
            int16_t sent = (int16_t)RW(SS, WORDS_1D8(L(0x3c)));
            SET(0x10, (int16_t)(sent * distance) / (int16_t)(priority + 1));
            orders = unit_byte(unit, UNIT_ORDERS);
            if ((orders == ORDERS_FORTIFY || orders == ORDERS_FORTIFIED) && !is_ship_type(unit_type_of(unit))) {
                /* a fortified unit leaves only its post outside a colony, for an important goal */
                if ((int16_t)CALLF(map_colony_nation, U16(L(0x34)), U16(L(0x38))) >= 0)
                    continue;
                if (priority <= 2)
                    continue;
                if ((int16_t)(priority * L(0x3a)) < L(0x10) && (int16_t)RW(SS, WORDS_1D8(L(0x3c))) != L(0x3a))
                    continue;
            }
            if (L(0x10) < L(0x158)) {
                int16_t weight = (int16_t)((priority * 3) >> 1);
                if (weight >= (int16_t)(L(0x10) / L(0x3a))) {
                    SET(0x158, L(0x10));
                    SET(0x4c, L(0x3c));
                }
            }
        }
        if (L(0x4c) < 0)
            continue;
        uint16_t record = goal_record(nation, L(0x4c));
        set_unit_byte(unit, UNIT_AI_PLAN, '1');
        if (data_byte((uint16_t)(record + AI_GOAL_KIND)) == GOAL_KIND_SETTLE)
            set_unit_byte(unit, UNIT_AI_PLAN, 't');
        else if (data_byte((uint16_t)(record + AI_GOAL_KIND)) == GOAL_KIND_CAPTURE)
            set_unit_byte(unit, UNIT_AI_PLAN, 'i');
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_AI_GO_TO);
        set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(record + AI_GOAL_X)));
        set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(record + AI_GOAL_Y)));
        if (data_byte((uint16_t)(record + AI_GOAL_KIND)) != GOAL_KIND_ATTACK)
            WW(SS, WORDS_1D8(L(0x4c)), (uint16_t)(RW(SS, WORDS_1D8(L(0x4c))) + 1));
    }
}

LIFTED_FAR(ai_nation_plan) /* void (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x1e4);
    PUSH(SI);
    CALLF(european_nation_select, U16(nation));
    CALLF(crt_memset, AI_COARSE_MAP, 0, AI_COARSE_MAP_SIZE);
    CALLF(crt_memset, AI_UNKNOWN_A13C, 0, 16);
    CALLF(crt_memset, AI_REGION_THREATS, 0, 16);
    CALLF(crt_memset, (uint16_t)(BP - 0x14c), 0, 0x100);
    SET(0x3a, CALLF(clamp, data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation)) >> 3, 3, 99));
    for (SET(0x3c, 0); L(0x3c) < 64; INC(0x3c))
        WW(SS, WORDS_1D8(L(0x3c)), (uint16_t)L(0x3a));
    mark_units(nation);
    CALLF0(ai_candidates_clear);
    set_data_word(AI_REGIONS_TO_TAKE, 0);
    set_data_word(AI_REGIONS_TO_SETTLE, 0);
    for (SET(0x3c, 0); L(0x3c) < (int16_t)data_word(COLONY_COUNT); INC(0x3c)) {
        CALLF(colony_select, U16(L(0x3c)));
        if (col_byte(COLONY_NATION) == (uint8_t)nation)
            own_colony(nation);
        else
            colony_goals(nation);
    }
    village_goals(nation);
    rate_regions(nation);
    assign_goals(nation);
    SI = POP();
    SP = BP;
    BP = POP();
    return_nothing();
}
