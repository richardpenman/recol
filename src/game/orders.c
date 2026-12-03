/* The orders the player gives the selected unit (overlay 01): sentry, fortify, plow, road, sail to
 * Europe, build or join a colony, load and unload, disband, go to, a trade route, throwing goods
 * overboard, and the choice of the active unit of a stack. */
#include "orders.h"
#include "game/fixes.h"

/* ---- small orders ---- */

/* S: sentry (on board a ship, or waiting on land until an enemy comes). */
NATIVE_FAR void selected_unit_sentry_native(void)
{
    set_unit_orders(selected_unit(), ORDERS_SENTRY);
}

/* W: wait (the next unit wanting orders is selected, this one comes back later). Checked without
 * the tutorial (its hints wait for the player). */
int selected_unit_wait_checked(void) { return !tutorial_on(); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_wait_checked) void selected_unit_wait_native(void)
{
    c_unit_select_next(1);
}

/* Space: no orders this turn (the unit's moves are used up). */
NATIVE_FAR void selected_unit_no_orders_native(void)
{
    c_unit_use_up_moves(selected_unit());
}

/* What a unit's orders menu offers: *pioneer (a unit with a job: colonists can build colonies) and
 * *road (a pioneer: roads, plowing). */
NATIVE_FAR void unit_order_abilities_native(int16_t unit, uint16_t colonist, uint16_t pioneer)
{
    if (S16(c_unit_job(unit)) >= 0)
        set_data_word(colonist, 1);
    if (unit_type_of(unit) == PIONEER)
        set_data_word(pioneer, 1);
}

/* E: sail to Europe (not after the declaration of independence). */
int selected_unit_sail_to_europe_checked(void) { return !independence_declared(); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_sail_to_europe_checked) void selected_unit_sail_to_europe_native(void)
{
    if (independence_declared()) {
        show_game_text(EUROPE_NOT_LEAVE_SECTION);
        return;
    }
    c_unit_sail_to_europe();
    c_status_show_unit_sailing(selected_unit());
}

/* L: a wagon train or ship in a colony loads its goods. */
NATIVE_FAR void selected_unit_load_cargo_native(void)
{
    frame_enter_saving(0x44, 0);
    int16_t unit = selected_unit();
    int16_t colony = colony_on(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (colony >= 0) {
        c_colony_select(colony);
        if (CALLF(unit_load_colony_goods, U16(unit)) == 0)
            c_status_panel_draw(1, 0);
    }
    frame_leave();
}

/* U: unload everything in a colony. */
NATIVE_FAR void selected_unit_unload_cargo_native(void)
{
    frame_enter_saving(0x28, 0);
    int16_t unit = selected_unit();
    int16_t colony = colony_on(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (colony >= 0) {
        c_colony_select(colony);
        if (CALLF(unit_unload_all_cargo, U16(unit), 0) == 0)
            c_status_panel_draw(1, 0);
    }
    frame_leave();
}

/* G: go to a colony (or Europe), chosen from a list (it waits for the player: not checked). */
NATIVE_FAR_UNCHECKED void selected_unit_go_to_native(void)
{
    frame_enter_saving(4, 1);
    int16_t unit = selected_unit();
    int16_t destination = S16(c_unit_choose_destination(unit, 0xffff, 1, 0));
    if (destination == GOTO_EUROPE) {
        if (independence_declared())
            show_game_text(EUROPE_NOT_LEAVE_SECTION_2);
        else
            c_unit_head_for_sea_lane(unit);
    } else if (destination >= 0) {
        c_colony_select(destination);
        set_unit_orders(unit, ORDERS_GO_TO);
        uint16_t colony = data_word(SELECTED_COLONY_RECORD);
        set_unit_byte(unit, UNIT_GOTO_X, data_byte(colony));
        set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(colony + 1)));
    }
    frame_leave();
}

/* ---- fortify ---- */

/* The nation with a colony next to the tile with which the nation has a peace treaty (fortifying
 * there breaks it), or -1. */
static int16_t treaty_neighbour(int16_t nation, int16_t x, int16_t y)
{
    for (int d = 0; d < 8; d++) {
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        if (!c_map_is_inner_tile(tx, ty) || c_map_is_water(tx, ty))
            continue;
        int16_t other = S16(c_map_colony_nation(tx, ty));
        if (other >= 0 && other != nation && (c_nation_relation(nation, other) & RELATION_PEACE))
            return other;
    }
    return -1;
}

static int fortify_asks(void)
{
    int16_t unit = selected_unit();
    return !unit_is_ship(unit) &&
           treaty_neighbour((int16_t)unit_nation_of(unit), unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) >= 0;
}

/* F: fortify. Next to the colony of a nation at peace with the player the advisor warns that it
 * breaks the treaty (HAVETREATY): only on the answer 2 the unit fortifies, the other nation
 * remembering it and the peace gone. Checked when there is no such colony. */
int selected_unit_fortify_checked(void) { return !fortify_asks(); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_fortify_checked) void selected_unit_fortify_native(void)
{
    frame_enter_saving(0x14, 1);
    int16_t unit = selected_unit();
    int16_t nation = (int16_t)unit_nation_of(unit);
    int16_t other = -1;
    if (!unit_is_ship(unit))
        other = treaty_neighbour(nation, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
    if (other >= 0) {
        c_message_set_table_string(0, c_nation_people_name(other));
        if (show_with_advisor(HAVE_TREATY_SECTION, 1) != 2) {
            frame_leave();
            return;
        }
        uint16_t relation = (uint16_t)(nation_record(other) + EUROPEAN_NATION_RELATIONS + nation);
        set_data_byte(relation, (uint8_t)(data_byte(relation) | RELATION_TREATY_BROKEN));
        c_nations_remove_relation_flags(nation, other, RELATION_PEACE);
    }
    sound_effect(SOUND_FORTIFY);
    set_unit_orders(unit, ORDERS_FORTIFY);
    set_unit_byte(unit, UNIT_WORK_TURNS, 0);
    c_unit_use_up_moves(unit);
    frame_leave();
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
    int16_t region = S16(c_map_land_region(x, y));
    int16_t terrain = S16(c_map_terrain_type(x, y));
    int16_t village;
    if (S16(c_map_colony_nation(x, y)) < 0 &&
        (village = S16(c_village_find_nearest(x, y, 0xffff, region))) >= 0 &&
        S16(c_tribe_settlement_class(data_word(SELECTED_TRIBE))) >= S16(data_word(NEAREST_DISTANCE)) &&
        (c_nation_relation(data_word(SELECTED_TRIBE_NATION), data_word(PLAYING_NATION)) & RELATION_PEACE) &&
        !(c_map_flags(x, y) & TILE_WORKED) &&
        (!plow || (terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC)))
        asks = S16(c_village_land_price(plow ? data_word(SELECTED_VILLAGE) : U16(village), data_word(PLAYING_NATION), x, y)) > 0;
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
    if (c_map_flags(x, y) & done)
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
    if (S16(c_map_colony_nation(x, y)) >= 0)
        return 1;
    int16_t village = S16(c_village_find_nearest(x, y, 0xffff, region));
    if (village < 0)
        return 1;
    if (S16(c_tribe_settlement_class(data_word(SELECTED_TRIBE))) < S16(data_word(NEAREST_DISTANCE)))
        return 1;
    if (!(c_nation_relation(data_word(SELECTED_TRIBE_NATION), data_word(PLAYING_NATION)) & RELATION_PEACE))
        return 1;
    if (c_map_flags(x, y) & TILE_WORKED)
        return 1;
    if (plow && !(terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC))
        return 1;
    c_message_set_table_string(0, c_nation_adjective(data_word(SELECTED_TRIBE_NATION)));
    /* (plowing asks the price of the village selected, a road that of the village found: the same) */
    int16_t price = S16(c_village_land_price(plow ? data_word(SELECTED_VILLAGE) : U16(village), data_word(PLAYING_NATION), x, y));
    if (price <= 0)
        return 1;
    c_message_set_number(1, U16(price));
    FarPointer message = load_game_message(plow ? INDIAN_FOREST_SECTION : INDIAN_ROAD_SECTION);
    set_local_word(6, message.offset);
    set_local_word(4, message.segment);
    if (far_pointer_is_null(message))
        return 0;
    int32_t gold = c_nation_gold(data_word(PLAYING_NATION));
    if (gold < price)
        c_message_element_set_disabled(message, 2, 1);
    set_data_word(MESSAGE_TRIBE, data_word(SELECTED_TRIBE));
    int16_t answer = S16(c_message_run(message));
    set_local_word(2, U16(answer));
    c_memory_free(message);
    if (answer == 1) {
        set_unit_orders(unit, ORDERS_NONE);
        c_unit_use_up_moves(unit);
        return 0;
    }
    if (answer == 2) {
        uint16_t sales = (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES);
        if (plow) {
            c_map_set_flags(x, y, TILE_WORKED, 1);
            set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
            c_nation_spend_gold(data_word(PLAYING_NATION), U16(price));
        } else {
            set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
            c_nation_spend_gold(data_word(PLAYING_NATION), U16(price));
            c_map_set_flags(x, y, TILE_WORKED, 1);
        }
        c_message_show_with_tribe_leader(plow ? LAND_BRIBE_SECTION : LAND_BRIBE_SECTION_2, data_word(SELECTED_TRIBE));
    }
    return 1;
}

/* P: plow (or clear the forest). Already plowed: NOPLOW. Then the natives' claim, then the work
 * (unit_work_plow: the order PLOW). Checked when nothing is asked. */
int selected_unit_plow_checked(void) { return !work_asks(TILE_PLOWED, 1); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_plow_checked) void selected_unit_plow_native(void)
{
    frame_enter_saving(0x16, 0);
    set_local_word(4, 0);
    set_local_word(6, 0);
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t region = S16(c_map_land_region(x, y));
    int16_t terrain = S16(c_map_terrain_type(x, y));
    if (c_map_flags(x, y) & TILE_PLOWED)
        show_with_advisor(NO_PLOW_SECTION, 3);
    else if (natives_claim_settled(unit, x, y, region, terrain, 1)) {
        start_new_work(unit, ORDERS_PLOW);
        set_unit_orders(unit, ORDERS_PLOW);
        c_unit_work_plow(unit);
    }
    frame_leave();
}

/* R: build a road. Already one, or a settlement: NOROAD. Then the natives' claim, then the work
 * (unit_work_road: the order ROAD). Checked when nothing is asked. */
int selected_unit_build_road_checked(void) { return !work_asks(TILE_ROAD | TILE_HAS_SETTLEMENT, 0); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_build_road_checked) void selected_unit_build_road_native(void)
{
    frame_enter_saving(0x14, 0);
    set_local_word(4, 0);
    set_local_word(6, 0);
    int16_t unit = selected_unit();
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t region = S16(c_map_land_region(x, y));
    if (c_map_flags(x, y) & (TILE_ROAD | TILE_HAS_SETTLEMENT))
        show_with_advisor(NO_ROAD_SECTION, 3);
    else if (natives_claim_settled(unit, x, y, region, 0, 0)) {
        start_new_work(unit, ORDERS_ROAD);
        set_unit_orders(unit, ORDERS_ROAD);
        c_unit_work_road(unit);
    }
    frame_leave();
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
    return S16(c_map_village_nation(x, y)) < 0;
}

/* B: build a colony, or join the colony the unit is in. Not after independence
 * (NOCOLONIESEITHER), nor beyond 48 colonies or 38 of the nation's (TOOMANYCOLONIES), at sea
 * (SEACOLONY), next to a colony (TOONEAR), on mountains (TOOMOUNTAIN) or next to a unit about to
 * found one (TOONEARBUILD). The advisor then warns of a colony without a port (NOPORT) and, at
 * the two easiest levels, of fewer than 4 good tiles (good land, or a special resource) or no forest
 * around (TUTNOSPACES, TUTNOLUMBER): the answer 2 goes on. The unit then founds the colony
 * (unit_found_colony: the order BUILD_COLONY). */
int selected_unit_build_colony_checked(void) { return joins_colony(); }

NATIVE_FAR_CHECKED_WHEN(selected_unit_build_colony_checked) void selected_unit_build_colony_native(void)
{
    frame_enter_saving(0x18, 1);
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
    if (c_map_is_water(x, y)) {
        show_with_advisor(SEA_COLONY_SECTION, 0);
        goto done;
    }
    if (S16(c_colony_find_nearest(x, y, 0xffff, 0xffff)) >= 0 && data_word(NEAREST_DISTANCE) == 1) {
        c_message_set_string(0, far_pointer(DS, U16(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME)));
        show_with_advisor(TOO_NEAR_SECTION, 5);
        goto done;
    }
    if (c_map_terrain_type(x, y) == TERRAIN_MOUNTAINS) {
        show_with_advisor(TOO_MOUNTAIN_SECTION, 3);
        goto done;
    }
    int16_t good_tiles = 0, forest = 0;
    for (int d = 0; d < 9; d++) {
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        for (int16_t other = stack_at(tx, ty); other >= 0; other = next_unit_on_tile(other))
            if (unit_byte(other, UNIT_ORDERS) == ORDERS_BUILD_COLONY) {
                show_with_advisor(TOO_NEAR_BUILD_SECTION, 3);
                goto done;
            }
        int16_t terrain = S16(c_map_terrain_type(tx, ty));
        if (good_colony_land(tx, ty, terrain))
            good_tiles++;
        if (S16(c_map_special_resource(tx, ty)) != -1)
            good_tiles++;
        if (terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC)
            forest = 1;
    }
    int port = 0;
    if (c_tile_next_to_water(x, y))
        port = (uint8_t)c_map_region(data_word(WATER_NEIGHBOUR_X), data_word(WATER_NEIGHBOUR_Y)) == 1;
    if (!port && show_with_advisor(NO_PORT_SECTION, 3) != 2)
        goto done;
    if (data_byte(DIFFICULTY) < 2) {
        if (good_tiles < 4 && show_with_advisor(TUT_NO_SPACES_SECTION, 3) != 2)
            goto done;
        if (!forest && show_with_advisor(TUT_NO_LUMBER_SECTION, 3) != 2)
            goto done;
    }
    set_unit_orders(unit, ORDERS_BUILD_COLONY);
    c_unit_found_colony(unit);
done:
    frame_leave();
}
