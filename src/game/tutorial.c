/* The tutorial's hints about the selected unit (overlay 01), each given once (the header's
 * HEADER_TUTORIAL_SHOWN bytes). They wait for the player: not checked against the original. */
#include "orders.h"

enum {
    TUTORIAL1_SECTION = 0x8b3,      /* the first unit, at the first turn (the easiest level) */
    TUTORIAL11_SECTION = 0x8bd,     /* an empty ship alone at sea: back to the home port */
    TUTORIAL13_SECTION = 0x8c8,     /* a pioneer before the first colony */
    TUTORIAL14_SECTION = 0x8d3,     /* a soldier on land */
    TUTORIAL15_SECTION = 0x8de,     /* a colonist in a colony */
    TUTORIAL3_SECTION = 0x8e9,      /* a good site for the first colony (its special resource) */
    TUTORIAL8_SECTION = 0x8f3,      /* a colonist without skills once a tribe is met: learn from them */
    TUTORIAL9_SECTION = 0x8fd,      /* a pioneer next to a colony: a road */
    TUTORIAL10_SECTION = 0x907,     /* a pioneer next to a colony: plowing or clearing the forest */
    TUTORIAL19_SECTION = 0x912,     /* an Indian convert */
    /* the bits of the hints given */
    SHOWN_FIRST_UNIT = 0x10,        /* HEADER_TUTORIAL_SHOWN_3 */
    SHOWN_COLONY_SITE = 0x40,       /* HEADER_TUTORIAL_SHOWN_3 */
    SHOWN_SHIP_HOME = 0x40,         /* HEADER_TUTORIAL_SHOWN_2 */
    SHOWN_LEARN = 0x08,             /* HEADER_TUTORIAL_SHOWN_2 */
    SHOWN_ROAD = 0x10,              /* HEADER_TUTORIAL_SHOWN_2 */
    SHOWN_PLOW = 0x20,              /* HEADER_TUTORIAL_SHOWN_2 */
    SHOWN_PIONEER = 0x01,           /* HEADER_TUTORIAL_SHOWN */
    SHOWN_SOLDIER = 0x02,           /* HEADER_TUTORIAL_SHOWN */
    SHOWN_COLONIST_IN_COLONY = 0x08,    /* HEADER_TUTORIAL_SHOWN */
    SHOWN_CONVERT = 0x80,           /* HEADER_TUTORIAL_SHOWN */
};

static int given(uint16_t byte, uint8_t bit) { return data_byte(byte) & bit; }
static void mark_given(uint16_t byte, uint8_t bit) { set_data_byte(byte, (uint8_t)(data_byte(byte) | bit)); }
static int is_forest_or_open_land(int16_t terrain)
{
    return terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC;
}
static int16_t terrain_at(int16_t x, int16_t y) { return S16(CALLF(map_terrain_type, U16(x), U16(y))); }
/* The nearest colony is next to the tile and the nation's (it is selected). */
static int next_to_own_colony(int16_t x, int16_t y, int16_t nation)
{
    return S16(CALLF(colony_find_nearest, U16(x), U16(y), 0xffff, 0xffff)) >= 0 && data_word(NEAREST_DISTANCE) == 1 &&
           data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION)) == (uint8_t)nation;
}
static void set_unit_type_string(int16_t unit)
{
    CALLF(message_set_table_string, 0, unit_type_name_index(unit_type_of(unit)));
}

/* The cargo a special resource makes (a hint of what the site's colony will make), or -1. */
static int16_t resource_cargo(int16_t resource, int16_t cargo)
{
    switch (resource) {
    case 2: return cargo < 0 ? 0 : cargo;
    case 3: return 3;
    case 4: return 2;
    case 5: return 1;
    case 6: case 13: return 6;
    case 8: case 9: return 4;
    case 10: return cargo < 0 ? 5 : cargo;
    case 12: return 7;
    default: return cargo;
    }
}

/* TUTORIAL3: a pioneer's tile (no colony yet) where a colony would do well: land (not hills or
 * mountains), not next to a colony, by the sea, with a special resource around and 5 good things
 * (tiles that grow food, a small island). The resource's cargo is named. */
static int colony_site_hint(int16_t x, int16_t y)
{
    /* (all asked, as the original: the colony found is selected) */
    int16_t terrain = terrain_at(x, y);
    int site = !(terrain == TERRAIN_OCEAN || terrain == TERRAIN_SEA_LANE || terrain == TERRAIN_MOUNTAINS ||
                 terrain == TERRAIN_HILLS);
    if (S16(CALLF(colony_find_nearest, U16(x), U16(y), 0xffff, 0xffff)) >= 0 && data_word(NEAREST_DISTANCE) == 1)
        site = 0;
    if (!CALLF(tile_next_to_water, U16(x), U16(y)) ||
        (uint8_t)CALLF(map_region, data_word(WATER_NEIGHBOUR_X), data_word(WATER_NEIGHBOUR_Y)) != 1)
        site = 0;
    if (!site)
        return 0;
    int16_t cargo = -1, good = 0;
    for (int d = 0; d < 9; d++) {
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        int16_t type = terrain_at(tx, ty);
        if (data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS)) != 0)
            good++;
        int16_t resource = S16(CALLF(map_special_resource, U16(tx), U16(ty)));
        if (resource != -1)
            cargo = resource_cargo(resource, cargo);
    }
    int16_t region = S16(CALLF(map_land_region, U16(x), U16(y)));
    if (region > 0 && S16(data_word((uint16_t)(REGION_TILE_COUNTS + region * 2))) < 7)
        good++;
    if (cargo < 0 || good < 5)
        return 0;
    CALLF(message_set_table_string, 0, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
    show_with_advisor(TUTORIAL3_SECTION, 3);
    mark_given(HEADER_TUTORIAL_SHOWN_3, SHOWN_COLONY_SITE);
    return 1;
}

/* TUTORIAL10: a pioneer next to its colony on unplowed land worth plowing: farmland (terrain types
 * 2-5) or, after turn 16, a forest of those kinds in a colony with at least 2 forests around and
 * no farmland. */
static int plow_hint(int16_t x, int16_t y)
{
    int16_t terrain = terrain_at(x, y);
    int clear = is_forest_or_open_land(terrain);
    int16_t forests = 0;
    if ((terrain & 7) < 2 || (terrain & 7) > 5)
        clear = 0;
    if (S16(data_word(TURN)) < 16)
        clear = 0;
    uint16_t colony = data_word(SELECTED_COLONY_RECORD);
    for (int d = 0; d < 8; d++) {
        int16_t around = terrain_at((int16_t)(data_byte(colony) + direction_dx(d)),
                                    (int16_t)(data_byte((uint16_t)(colony + 1)) + direction_dy(d)));
        if (around >= 2 && around <= 5)
            clear = 0;
        if (is_forest_or_open_land(around))
            forests++;
    }
    if (forests < 2)
        clear = 0;
    return clear || (terrain >= 2 && terrain <= 5);
}

/* The hints, in this order: the first unit (turn 0, the easiest level), a lone empty ship in the
 * first 20 turns, a pioneer before the first colony, a soldier on land, a colonist in a colony (40
 * turns), a good colony site, a colonist without skills once a tribe is met, a pioneer by its colony
 * (a road, then plowing), an Indian convert. Only for the human player's unit without orders, on the
 * map's inner tiles. */
LIFTED_NEAR_UNCHECKED(tutorial_advise_selected_unit) /* void (void) */
{
    orders_frame_open(0x2a, 1);
    int16_t unit = selected_unit();
    if (unit_byte(unit, UNIT_ORDERS) != ORDERS_NONE || unit < 0 || S16(data_word(UNIT_COUNT)) <= unit)
        goto done;
    int16_t nation = (int16_t)unit_nation_of(unit);
    if (nation != S16(data_word(PLAYER_NATION)))
        goto done;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
        goto done;
    int16_t turn = S16(data_word(TURN));
    uint8_t type = unit_type_of(unit);
    uint8_t specialty = unit_byte(unit, UNIT_SPECIALTY);
    int no_colony = data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) == 0;
    if (turn == 0 && data_byte(DIFFICULTY) == 0 && !given(HEADER_TUTORIAL_SHOWN_3, SHOWN_FIRST_UNIT)) {
        set_unit_type_string(unit);
        show_with_advisor(TUTORIAL1_SECTION, 0);
        mark_given(HEADER_TUTORIAL_SHOWN_3, SHOWN_FIRST_UNIT);
        goto done;
    }
    if (!given(HEADER_TUTORIAL_SHOWN_2, SHOWN_SHIP_HOME) && turn < 20 && is_ship_type(type) &&
        unit_byte(unit, UNIT_CARGO_COUNT) == 0 && S16(data_word((uint16_t)(ai_unit(unit) + UNIT_PREVIOUS_ON_TILE))) < 0 &&
        S16(data_word((uint16_t)(ai_unit(unit) + UNIT_NEXT_ON_TILE))) < 0) {
        set_unit_type_string(unit);
        CALLF(message_set_table_string, 1, data_word((uint16_t)(HOME_PORT_NAMES + nation * 2)));
        show_with_advisor(TUTORIAL11_SECTION, 0);
        mark_given(HEADER_TUTORIAL_SHOWN_2, SHOWN_SHIP_HOME);
        goto done;
    }
    if (!given(HEADER_TUTORIAL_SHOWN, SHOWN_PIONEER) && turn < 20 && type == PIONEER && no_colony &&
        !CALLF(map_is_water, U16(x), U16(y))) {
        show_with_advisor(TUTORIAL13_SECTION, 3);
        mark_given(HEADER_TUTORIAL_SHOWN, SHOWN_PIONEER);
        goto done;
    }
    if (!given(HEADER_TUTORIAL_SHOWN, SHOWN_SOLDIER) && turn < 20 && !CALLF(map_is_water, U16(x), U16(y)) &&
        type == SOLDIER) {
        show_with_advisor(TUTORIAL14_SECTION, 1);
        mark_given(HEADER_TUTORIAL_SHOWN, SHOWN_SOLDIER);
        goto done;
    }
    if (turn < 40 && !given(HEADER_TUTORIAL_SHOWN, SHOWN_COLONIST_IN_COLONY) && type == COLONIST) {
        int16_t colony = colony_on(x, y);
        if (colony >= 0) {
            CALLF(message_set_string, 0, U16(COLONIES + colony * COLONY_SIZE + COLONY_NAME), DS);
            show_with_advisor(TUTORIAL15_SECTION, 5);
            mark_given(HEADER_TUTORIAL_SHOWN, SHOWN_COLONIST_IN_COLONY);
            goto done;
        }
    }
    if (!given(HEADER_TUTORIAL_SHOWN_3, SHOWN_COLONY_SITE) && no_colony && type == PIONEER && colony_site_hint(x, y))
        goto done;
    if (!given(HEADER_TUTORIAL_SHOWN_2, SHOWN_LEARN) && type == COLONIST &&
        (specialty == NO_SPECIALTY || specialty == INDENTURED_SERVANT)) {
        int met = 0;
        for (int16_t tribe = 0; tribe < 8; tribe++)
            if (CALLF(nation_relation, U16(nation), U16(tribe + 4)) & RELATION_MET)
                met = 1;
        if (met) {
            int16_t shown = (int8_t)specialty == NO_SPECIALTY ? FREE_COLONIST : (int8_t)specialty;
            CALLF(message_set_table_string, 0, data_word((uint16_t)(JOBS + shown * JOB_SIZE + JOB_NAME)));
            show_with_advisor(TUTORIAL8_SECTION, 5);
            mark_given(HEADER_TUTORIAL_SHOWN_2, SHOWN_LEARN);
            goto done;
        }
    }
    if (!given(HEADER_TUTORIAL_SHOWN_2, SHOWN_ROAD) && type == PIONEER && next_to_own_colony(x, y, nation) &&
        !(CALLF(map_flags, U16(x), U16(y)) & (TILE_ROAD | TILE_HAS_SETTLEMENT))) {
        int16_t terrain = terrain_at(x, y);
        if (is_forest_or_open_land(terrain) || terrain == TERRAIN_MOUNTAINS || terrain == TERRAIN_HILLS) {
            show_with_advisor(TUTORIAL9_SECTION, 3);
            mark_given(HEADER_TUTORIAL_SHOWN_2, SHOWN_ROAD);
            goto done;
        }
    }
    if (!given(HEADER_TUTORIAL_SHOWN_2, SHOWN_PLOW) && type == PIONEER && next_to_own_colony(x, y, nation) &&
        !(CALLF(map_flags, U16(x), U16(y)) & TILE_UNKNOWN_40) && plow_hint(x, y)) {
        show_with_advisor(TUTORIAL10_SECTION, 3);
        mark_given(HEADER_TUTORIAL_SHOWN_2, SHOWN_PLOW);
        goto done;
    }
    if (!given(HEADER_TUTORIAL_SHOWN, SHOWN_CONVERT) && type == COLONIST && specialty == INDIAN_CONVERT) {
        show_with_advisor(TUTORIAL19_SECTION, 4);
        mark_given(HEADER_TUTORIAL_SHOWN, SHOWN_CONVERT);
    }
done:
    orders_frame_close();
    orders_return_void();
}
