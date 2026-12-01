/* The orders the player gives the selected unit (overlay 01): sentry, fortify, plow, road, sail to
 * Europe, build or join a colony, load and unload, disband, go to, a trade route, throwing goods
 * overboard, and the choice of the active unit of a stack. */
#include "orders.h"
#include "game/fixes.h"

/* ---- small orders ---- */

/* S: sentry (on board a ship, or waiting on land until an enemy comes). */
LIFTED_FAR(selected_unit_sentry) /* void (void) */
{
    set_unit_orders(selected_unit(), ORDERS_SENTRY);
    orders_return_void();
}

/* W: wait (the next unit wanting orders is selected, this one comes back later). Checked without
 * the tutorial (its hints wait for the player). */
LIFTED_FAR_CHECKED_WHEN(selected_unit_wait, !tutorial_on()) /* void (void) */
{
    CALLF(unit_select_next, 1);
    orders_return_void();
}

/* Space: no orders this turn (the unit's moves are used up). */
LIFTED_FAR(selected_unit_no_orders) /* void (void) */
{
    CALLF(unit_use_up_moves, U16(selected_unit()));
    orders_return_void();
}

/* What a unit's orders menu offers: *pioneer (a unit with a job: colonists can build colonies) and
 * *road (a pioneer: roads, plowing). */
LIFTED_FAR(unit_order_abilities) /* void (int unit, int *colonist, int *pioneer) */
{
    int16_t unit = S16(arg_far(0));
    if (S16(CALLF(unit_job, U16(unit))) >= 0)
        set_data_word(arg_far(1), 1);
    if (unit_type_of(unit) == PIONEER)
        set_data_word(arg_far(2), 1);
    orders_return_void();
}

/* E: sail to Europe (not after the declaration of independence). */
LIFTED_FAR_CHECKED_WHEN(selected_unit_sail_to_europe, !independence_declared()) /* void (void) */
{
    if (independence_declared()) {
        show_game_text(EUROPE_NOT_LEAVE_SECTION);
        orders_return_void();
        return;
    }
    CALLF0(unit_sail_to_europe);
    CALLF(status_show_unit_sailing, U16(selected_unit()));
    orders_return_void();
}

/* L: a wagon train or ship in a colony loads its goods. */
LIFTED_FAR(selected_unit_load_cargo) /* void (void) */
{
    orders_frame_open(0x44, 0);
    int16_t unit = selected_unit();
    int16_t colony = colony_on(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (colony >= 0) {
        CALLF(colony_select, U16(colony));
        if (CALLF(unit_load_colony_goods, U16(unit)) == 0)
            CALLF(status_panel_draw, 1, 0);
    }
    orders_frame_close();
    orders_return_void();
}

/* U: unload everything in a colony. */
LIFTED_FAR(selected_unit_unload_cargo) /* void (void) */
{
    orders_frame_open(0x28, 0);
    int16_t unit = selected_unit();
    int16_t colony = colony_on(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (colony >= 0) {
        CALLF(colony_select, U16(colony));
        if (CALLF(unit_unload_all_cargo, U16(unit), 0) == 0)
            CALLF(status_panel_draw, 1, 0);
    }
    orders_frame_close();
    orders_return_void();
}

/* G: go to a colony (or Europe), chosen from a list (it waits for the player: not checked). */
LIFTED_FAR_UNCHECKED(selected_unit_go_to) /* void (void) */
{
    orders_frame_open(4, 1);
    int16_t unit = selected_unit();
    int16_t destination = S16(CALLF(unit_choose_destination, U16(unit), 0xffff, 1, 0));
    if (destination == GOTO_EUROPE) {
        if (independence_declared())
            show_game_text(EUROPE_NOT_LEAVE_SECTION_2);
        else
            CALLF(unit_head_for_sea_lane, U16(unit));
    } else if (destination >= 0) {
        CALLF(colony_select, U16(destination));
        set_unit_orders(unit, ORDERS_GO_TO);
        uint16_t colony = data_word(SELECTED_COLONY_RECORD);
        set_unit_byte(unit, UNIT_GOTO_X, data_byte(colony));
        set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(colony + 1)));
    }
    orders_frame_close();
    orders_return_void();
}

/* ---- fortify ---- */

/* The nation with a colony next to the tile with which the nation has a peace treaty (fortifying
 * there breaks it), or -1. */
static int16_t treaty_neighbour(int16_t nation, int16_t x, int16_t y)
{
    for (int d = 0; d < 8; d++) {
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        if (!CALLF(map_is_inner_tile, U16(tx), U16(ty)) || CALLF(map_is_water, U16(tx), U16(ty)))
            continue;
        int16_t other = S16(CALLF(map_colony_nation, U16(tx), U16(ty)));
        if (other >= 0 && other != nation && (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_PEACE))
            return other;
    }
    return -1;
}

static int fortify_asks(void)
{
    int16_t unit = selected_unit();
    return !unit_is_ship_type(unit) &&
           treaty_neighbour((int16_t)unit_nation_of(unit), unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) >= 0;
}

/* F: fortify. Next to the colony of a nation at peace with the player the advisor warns that it
 * breaks the treaty (HAVETREATY): only on the answer 2 the unit fortifies, the other nation
 * remembering it and the peace gone. Checked when there is no such colony. */
LIFTED_FAR_CHECKED_WHEN(selected_unit_fortify, !fortify_asks()) /* void (void) */
{
    orders_frame_open(0x14, 1);
    int16_t unit = selected_unit();
    int16_t nation = (int16_t)unit_nation_of(unit);
    int16_t other = -1;
    if (!unit_is_ship_type(unit))
        other = treaty_neighbour(nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (other >= 0) {
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(other)));
        if (show_with_advisor(HAVE_TREATY_SECTION, 1) != 2) {
            orders_frame_close();
            orders_return_void();
            return;
        }
        uint16_t relation = (uint16_t)(nation_record(other) + EUROPEAN_NATION_RELATIONS + nation);
        set_data_byte(relation, (uint8_t)(data_byte(relation) | RELATION_TREATY_BROKEN));
        CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
    }
    sound_effect(SOUND_FORTIFY);
    set_unit_orders(unit, ORDERS_FORTIFY);
    set_unit_byte(unit, UNIT_WORK_TURNS, 0);
    CALLF(unit_use_up_moves, U16(unit));
    orders_frame_close();
    orders_return_void();
}

/* ---- the natives' land: plowing and roads ---- */

/* Whether the natives ask a price for the tile (as natives_claim_settled below decides): the
 * selections and the distance it leaves behind are put back (only the check asks this). */
/* A plow or road order given anew: the original keeps the unit's turns of work from an earlier job
 * (abandoned, or on another tile), so the new one may finish at once; FIX_PIONEER starts again. */
static void start_new_work(int16_t unit, uint8_t orders)
{
    if (fix_enabled(FIX_PIONEER) && unit_byte(unit, UNIT_ORDERS) != orders)
        set_unit_byte(unit, UNIT_WORK_TURNS, 0);
}

static int natives_would_ask(int16_t x, int16_t y, int plow)
{
    static const uint16_t kept[] = {SELECTED_VILLAGE_RECORD, SELECTED_VILLAGE, SELECTED_TRIBE_RECORD,
                                    SELECTED_TRIBE_NATION, SELECTED_TRIBE, NEAREST_DISTANCE};
    uint16_t saved[sizeof kept / sizeof *kept];
    for (unsigned i = 0; i < sizeof kept / sizeof *kept; i++)
        saved[i] = data_word(kept[i]);
    int asks = 0;
    int16_t region = S16(CALLF(map_land_region, U16(x), U16(y)));
    int16_t terrain = S16(CALLF(map_terrain_type, U16(x), U16(y)));
    int16_t village;
    if (S16(CALLF(map_colony_nation, U16(x), U16(y))) < 0 &&
        (village = S16(CALLF(village_find_nearest, U16(x), U16(y), 0xffff, U16(region)))) >= 0 &&
        S16(CALLF(tribe_settlement_class, data_word(SELECTED_TRIBE))) >= S16(data_word(NEAREST_DISTANCE)) &&
        (CALLF(nation_relation, data_word(SELECTED_TRIBE_NATION), data_word(PLAYING_NATION)) & RELATION_PEACE) &&
        !(CALLF(map_flags, U16(x), U16(y)) & TILE_WORKED) &&
        (!plow || (terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC)))
        asks = S16(CALLF(village_land_price, plow ? data_word(SELECTED_VILLAGE) : U16(village), data_word(PLAYING_NATION),
                         U16(x), U16(y))) > 0;
    for (unsigned i = 0; i < sizeof kept / sizeof *kept; i++)
        set_data_word(kept[i], saved[i]);
    return asks;
}

/* Whether the order on the tile asks the player something: already done there (the flags'
 * `done` bits), or a tribe's land, which it may ask a price for. */
static int work_asks(uint8_t done, int plow)
{
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    if (CALLF(map_flags, U16(x), U16(y)) & done)
        return 1;
    return natives_would_ask(x, y, plow);
}

/* The natives' claim on the tile a pioneer is ordered to work (P plow, R road): the tribe of the
 * nearest village of the land region, when the tile is within its reach (tribe_settlement_class),
 * at peace with the player and the tile not yet bought (TILE_WORKED); for plowing only a forest or
 * open land below the arctic. Its price (village_land_price) is asked in the section `ask`: the
 * player may leave the tile (1: the unit's moves used up, no orders, no work), pay (2: the tile
 * bought, the tribe's land sales counted, INDIANBRIBE) or take it anyway. Returns 0 when the order
 * is given up. Its locals are the original's (the message at bp - 6, the answer at bp - 2). */
static int natives_claim_settled(int16_t unit, int16_t x, int16_t y, int16_t region, int16_t terrain, int plow)
{
    if (S16(CALLF(map_colony_nation, U16(x), U16(y))) >= 0)
        return 1;
    int16_t village = S16(CALLF(village_find_nearest, U16(x), U16(y), 0xffff, U16(region)));
    if (village < 0)
        return 1;
    if (S16(CALLF(tribe_settlement_class, data_word(SELECTED_TRIBE))) < S16(data_word(NEAREST_DISTANCE)))
        return 1;
    if (!(CALLF(nation_relation, data_word(SELECTED_TRIBE_NATION), data_word(PLAYING_NATION)) & RELATION_PEACE))
        return 1;
    if (CALLF(map_flags, U16(x), U16(y)) & TILE_WORKED)
        return 1;
    if (plow && !(terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC))
        return 1;
    CALLF(message_set_table_string, 0, CALLF(nation_adjective, data_word(SELECTED_TRIBE_NATION)));
    /* (plowing asks the price of the village selected, a road that of the village found: the same) */
    int16_t price = S16(CALLF(village_land_price, plow ? data_word(SELECTED_VILLAGE) : U16(village),
                              data_word(PLAYING_NATION), U16(x), U16(y)));
    if (price <= 0)
        return 1;
    CALLF(message_set_number, 1, U16(price), 0);
    FarPointer message = load_game_message(plow ? INDIAN_FOREST_SECTION : INDIAN_ROAD_SECTION);
    set_local_word(6, message.offset);
    set_local_word(4, message.segment);
    if (far_pointer_is_null(message))
        return 0;
    CALLF(nation_gold, data_word(PLAYING_NATION));
    int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
    if (gold < price)
        CALLF(message_element_set_disabled, message.offset, message.segment, 2, 1);
    set_data_word(MESSAGE_TRIBE, data_word(SELECTED_TRIBE));
    int16_t answer = S16(call_far_function_popping(message_run, 2, message.offset, message.segment));
    set_local_word(2, U16(answer));
    call_far_function_popping(memory_free, 2, message.offset, message.segment);
    if (answer == 1) {
        set_unit_orders(unit, ORDERS_NONE);
        CALLF(unit_use_up_moves, U16(unit));
        return 0;
    }
    if (answer == 2) {
        uint16_t sales = (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES);
        if (plow) {
            CALLF(map_set_flags, U16(x), U16(y), TILE_WORKED, 1);
            set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
            CALLF(nation_spend_gold, data_word(PLAYING_NATION), U16(price), 0);
        } else {
            set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
            CALLF(nation_spend_gold, data_word(PLAYING_NATION), U16(price), 0);
            CALLF(map_set_flags, U16(x), U16(y), TILE_WORKED, 1);
        }
        CALLF(message_show_with_tribe_leader, plow ? LAND_BRIBE_SECTION : LAND_BRIBE_SECTION_2,
              data_word(SELECTED_TRIBE));
    }
    return 1;
}

/* P: plow (or clear the forest). Already plowed: NOPLOW. Then the natives' claim, then the work
 * (unit_work_plow: the order PLOW). Checked when nothing is asked. */
LIFTED_FAR_CHECKED_WHEN(selected_unit_plow, !work_asks(TILE_PLOWED, 1)) /* void (void) */
{
    orders_frame_open(0x16, 0);
    set_local_word(4, 0);
    set_local_word(6, 0);
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t region = S16(CALLF(map_land_region, U16(x), U16(y)));
    int16_t terrain = S16(CALLF(map_terrain_type, U16(x), U16(y)));
    if (CALLF(map_flags, U16(x), U16(y)) & TILE_PLOWED)
        show_with_advisor(NO_PLOW_SECTION, 3);
    else if (natives_claim_settled(unit, x, y, region, terrain, 1)) {
        start_new_work(unit, ORDERS_PLOW);
        set_unit_orders(unit, ORDERS_PLOW);
        CALLF(unit_work_plow, U16(unit));
    }
    orders_frame_close();
    orders_return_void();
}

/* R: build a road. Already one, or a settlement: NOROAD. Then the natives' claim, then the work
 * (unit_work_road: the order ROAD). Checked when nothing is asked. */
LIFTED_FAR_CHECKED_WHEN(selected_unit_build_road, !work_asks(TILE_ROAD | TILE_HAS_SETTLEMENT, 0)) /* void (void) */
{
    orders_frame_open(0x14, 0);
    set_local_word(4, 0);
    set_local_word(6, 0);
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t region = S16(CALLF(map_land_region, U16(x), U16(y)));
    if (CALLF(map_flags, U16(x), U16(y)) & (TILE_ROAD | TILE_HAS_SETTLEMENT))
        show_with_advisor(NO_ROAD_SECTION, 3);
    else if (natives_claim_settled(unit, x, y, region, 0, 0)) {
        start_new_work(unit, ORDERS_ROAD);
        set_unit_orders(unit, ORDERS_ROAD);
        CALLF(unit_work_road, U16(unit));
    }
    orders_frame_close();
    orders_return_void();
}

/* ---- build a colony, join one ---- */

/* Whether the unit's tile has a colony of the playing nation: B joins it (checked then; founding a
 * colony asks its name). */
static int joins_colony(void)
{
    int16_t unit = selected_unit();
    int16_t colony = colony_on(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    return colony >= 0 && !independence_declared() &&
           data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_NATION)) == data_byte(PLAYING_NATION);
}

/* Whether a tile's land counts as a good one around a new colony (TUTNOSPACES): not water, the
 * arctic or terrain type 1, nor a village's. */
static int good_colony_land(int16_t x, int16_t y, int16_t terrain)
{
    if (terrain == TERRAIN_OCEAN || terrain == TERRAIN_SEA_LANE || terrain == 1 || terrain == TERRAIN_ARCTIC)
        return 0;
    return S16(CALLF(map_village_nation, U16(x), U16(y))) < 0;
}

/* B: build a colony, or join the colony the unit is in. Not after independence
 * (NOCOLONIESEITHER), nor beyond 48 colonies or 38 of the nation's (TOOMANYCOLONIES), at sea
 * (SEACOLONY), next to a colony (TOONEAR), on mountains (TOOMOUNTAIN) or next to a unit about to
 * found one (TOONEARBUILD). The advisor then warns of a colony without a port (NOPORT) and, at
 * the two easiest levels, of fewer than 4 good tiles (good land, or a special resource) or no forest
 * around (TUTNOSPACES, TUTNOLUMBER): the answer 2 goes on. The unit then founds the colony
 * (unit_found_colony: the order BUILD_COLONY). */
LIFTED_FAR_CHECKED_WHEN(selected_unit_build_colony, joins_colony()) /* void (void) */
{
    orders_frame_open(0x18, 1);
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t colony = colony_on(x, y);
    if (independence_declared()) {
        show_with_advisor(NO_COLONIES_EITHER_SECTION, 1);
        goto done;
    }
    int room = S16(data_word(COLONY_COUNT)) < 48 &&
               data_byte((uint16_t)(NATION_COLONY_COUNTS + unit_nation_of(unit))) < 38;
    if (!room && colony < 0) {
        show_game_text(TOO_MANY_COLONIES_SECTION);
        goto done;
    }
    if (colony >= 0) {
        if (data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_NATION)) == data_byte(PLAYING_NATION) &&
            CALLF(colony_unit_join, U16(colony), U16(unit)) == 0)
            redraw_map_view();
        goto done;
    }
    if (CALLF(map_is_water, U16(x), U16(y))) {
        show_with_advisor(SEA_COLONY_SECTION, 0);
        goto done;
    }
    if (S16(CALLF(colony_find_nearest, U16(x), U16(y), 0xffff, 0xffff)) >= 0 && data_word(NEAREST_DISTANCE) == 1) {
        CALLF(message_set_string, 0, U16(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME), DS);
        show_with_advisor(TOO_NEAR_SECTION, 5);
        goto done;
    }
    if (CALLF(map_terrain_type, U16(x), U16(y)) == TERRAIN_MOUNTAINS) {
        show_with_advisor(TOO_MOUNTAIN_SECTION, 3);
        goto done;
    }
    int16_t good_tiles = 0, forest = 0;
    for (int d = 0; d < 9; d++) {
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        for (int16_t other = stack_at(tx, ty); other >= 0; other = next_on_tile(other))
            if (unit_byte(other, UNIT_ORDERS) == ORDERS_BUILD_COLONY) {
                show_with_advisor(TOO_NEAR_BUILD_SECTION, 3);
                goto done;
            }
        int16_t terrain = S16(CALLF(map_terrain_type, U16(tx), U16(ty)));
        if (good_colony_land(tx, ty, terrain))
            good_tiles++;
        if (S16(CALLF(map_special_resource, U16(tx), U16(ty))) != -1)
            good_tiles++;
        if (terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC)
            forest = 1;
    }
    int port = 0;
    if (CALLF(tile_next_to_water, U16(x), U16(y)))
        port = (uint8_t)CALLF(map_region, data_word(WATER_NEIGHBOUR_X), data_word(WATER_NEIGHBOUR_Y)) == 1;
    if (!port && show_with_advisor(NO_PORT_SECTION, 3) != 2)
        goto done;
    if (data_byte(DIFFICULTY) < 2) {
        if (good_tiles < 4 && show_with_advisor(TUT_NO_SPACES_SECTION, 3) != 2)
            goto done;
        if (!forest && show_with_advisor(TUT_NO_LUMBER_SECTION, 3) != 2)
            goto done;
    }
    set_unit_orders(unit, ORDERS_BUILD_COLONY);
    CALLF(unit_found_colony, U16(unit));
done:
    orders_frame_close();
    orders_return_void();
}
