/* The units' actions (overlay 08): the pioneers' work (plowing, clearing the forest, roads),
 * founding a colony and its name, going somewhere, fortifying. */
#include "unit_actions.h"
#include "game/fixes.h"

static uint8_t unit_x(int16_t unit) { return unit_byte(unit, UNIT_X); }
static uint8_t unit_y(int16_t unit) { return unit_byte(unit, UNIT_Y); }

/* ---- colonies' names ---- */

/* The nation's next colony name (COLONY.TXT, its section), copied to `name` (a near pointer, 23
 * characters at most): the line after the last one given, the last line again once all have
 * been given (or "?" when the section has none). */
static void next_colony_name_body(void)
{
    int16_t nation = (int16_t)actions_arg(0);
    uint16_t name = actions_arg(1);
    uint16_t section = actions_local(0x64), line = actions_local(0x50), index = actions_local(0x66);
    CALLF(crt_strcpy, name, COLONY_NAME_UNKNOWN);
    static const uint16_t sections[] = {COLONY_NAMES_ENGLISH, COLONY_NAMES_FRENCH, COLONY_NAMES_SPANISH, COLONY_NAMES_DUTCH};
    /* (another nation's section: what the frame held) */
    if (nation >= 0 && nation < 4)
        CALLF(crt_strcpy, section, sections[nation]);
    uint16_t used = (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COLONY_NAMES_USED);
    if (!CALLF(text_file_open_section, COLONY_NAMES_FILE, section)) {
        int done = 0;
        for (WW(SS, index, 0); !done && (int16_t)RW(SS, index) <= (int16_t)data_word(used); WW(SS, index, (uint16_t)(RW(SS, index) + 1))) {
            CALLF0(text_file_read_line);
            CALLF(crt_strcpy, line, CALLF0(text_file_read_field));
            if (RB(SS, line) == '@')
                done = 1;
            else if (RW(SS, index) == 0 || data_word(used) == RW(SS, index))
                CALLF(crt_strcpy, name, line);
        }
        if (!done) {
            set_data_byte((uint16_t)(name + COLONY_NAME_LENGTH), 0);
            set_data_word(used, (uint16_t)(data_word(used) + 1));
        }
    }
    CALLF0(text_file_close);
    actions_return_void();
}

LIFTED_FAR(nation_next_colony_name) /* void (int nation, char *name) */
{
    actions_frame_open(0x66, 0);
    next_colony_name_body();
    actions_frame_close();
}

/* ---- the pioneers ---- */

/* The natives' land the pioneer works on bought without asking, when the nation is a computer
 * player's and has the gold (the price and half of it again): 1 when bought. */
static void auto_buy_native_land_body(void)
{
    int16_t village = (int16_t)actions_arg(0), nation = (int16_t)actions_arg(1);
    int16_t x = (int16_t)actions_arg(2), y = (int16_t)actions_arg(3);
    int16_t bought = 0;
    if (!actions_human(nation)) {
        int16_t price = (int16_t)CALLF(village_land_price, U16(village), U16(nation), U16(x), U16(y));
        CALLF(nation_gold, U16(nation));
        int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
        if (gold - price >= (int32_t)(price >> 1)) {
            CALLF(nation_spend_gold, U16(nation), U16(price), U16((int32_t)price >> 16));
            increment_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES));
            CALLF(map_set_flags, U16(x), U16(y), TILE_WORKED, 1);
            bought = 1;
        }
    }
    actions_return_word(U16(bought));
}

LIFTED_FAR(nation_auto_buy_native_land) /* int (int village, int nation, int x, int y) */
{
    actions_frame_open(4, 2);
    auto_buy_native_land_body();
    actions_frame_close();
}

static int tools_used_up_shown(int16_t unit)
{
    return actions_human(S16(unit_nation_of(unit))) && (uint8_t)(unit_byte(unit, UNIT_TOOLS) - 20) < 20;
}

/* A pioneer's work done uses 20 tools: the last ones make it a colonist again (a Jesuit a
 * missionary), which a human player is told (USEDUPTOOLS). Checked unless that is shown. */
LIFTED_FAR_CHECKED_WHEN(unit_use_pioneer_tools, !tools_used_up_shown(S16(arg_far(0)))) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    actions_frame_open(0, 0);
    uint8_t tools = (uint8_t)(unit_byte(unit, UNIT_TOOLS) - 20);
    set_unit_byte(unit, UNIT_TOOLS, tools);
    if (tools < 20) {
        set_unit_byte(unit, UNIT_TOOLS, 0);
        set_unit_byte(unit, UNIT_TYPE, COLONIST);
        if (unit_byte(unit, UNIT_SPECIALTY) == JESUIT_MISSIONARY)
            set_unit_byte(unit, UNIT_TYPE, MISSIONARY);
        if (actions_human(S16(unit_nation_of(unit))))
            CALLF(message_show_with_advisor, USED_UP_TOOLS_SECTION, 3);
    }
    actions_frame_close();
    actions_return_void();
}

/* After a pioneer's work on a tile near a village (not a colony's, no colonist working it, the
 * village close enough for the tribe to care): unless the nation has Peter Minuit or a computer
 * player buys the land, the tribe's alarm grows, the more the closer the village (and the
 * harder the game, for a human player). */
static void natives_object(int16_t village, int16_t nation, int16_t x, int16_t y, int16_t base, int16_t kind, int clearing)
{
    if (village < 0 || (CALLF(map_flags, U16(x), U16(y)) & TILE_WORKED) || (int16_t)CALLF(map_colony_nation, U16(x), U16(y)) >= 0)
        return;
    int16_t reach = (int16_t)CALLF(tribe_settlement_class, data_word(SELECTED_TRIBE));
    if ((int16_t)data_word(NEAREST_DISTANCE) > reach)
        return;
    if (clearing) {
        if (CALLF(nation_has_founding_father, U16(nation), FATHER_PETER_MINUIT) ||
            CALLF(nation_auto_buy_native_land, U16(village), U16(nation), U16(x), U16(y)))
            return;
    } else {
        if (CALLF(nation_auto_buy_native_land, U16(village), U16(nation), U16(x), U16(y)) ||
            CALLF(nation_has_founding_father, U16(nation), FATHER_PETER_MINUIT))
            return;
    }
    int16_t playing = playing_nation();
    int16_t alarm = (int16_t)((actions_human(playing) ? data_byte(DIFFICULTY) : 0) + base);
    int16_t amount = alarm;
    if ((int16_t)data_word(NEAREST_DISTANCE) <= 2)
        amount = (int16_t)(alarm * 2);
    if ((int16_t)data_word(NEAREST_DISTANCE) <= 1)
        amount = (int16_t)(amount + alarm);
    CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(amount), U16(kind));
}

static void redraw_tile(int16_t x, int16_t y)
{
    if (playing_turn_drawn())
        CALLF(map_view_redraw_area, U16(x), U16(y), U16(x), U16(y), 1);
}
static void draw_around(int16_t x, int16_t y)
{
    if (playing_turn_drawn())
        CALLF(map_view_draw_area, U16(x - 1), U16(y - 1), 3, 3, 1);
}

/* Whether a pioneer's turn of work is checked: a computer player's, or a human player's that
 * does not finish the work (finished, the tools may run out and the forest's lumber be told,
 * USEDUPTOOLS, CLEARCUT, and the natives object). `extra`: the turns plowing takes more. */
static int work_turn_checked(int16_t unit, int extra)
{
    if (!actions_human(S16(unit_nation_of(unit))))
        return 1;
    Cpu saved = cpu;    /* (the terrain looked up below the stack, the registers kept) */
    int16_t type = (int16_t)CALLF(map_terrain_type, unit_x(unit), unit_y(unit));
    cpu = saved;
    if (type < 0 || type > 0x1f)
        return 0;
    int16_t needed = (int16_t)(data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_WORK_TURNS)) + extra);
    if (unit_byte(unit, UNIT_SPECIALTY) == HARDY_PIONEER)
        needed = (int16_t)(needed >> 1);
    return (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1) < (uint8_t)needed;
}

/* A pioneer plowing: a turn of work; when the terrain's turns are done (half for a hardy
 * pioneer), a forest is cleared (its terrain type 8 less; the nearest colony of the nation within
 * 3 tiles gets its lumber, CLEARCUT) or open land plowed, the tools used, and the natives may
 * object. Land already plowed, the ocean and the sea lanes: the orders end. */
static void work_plow_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    int16_t x = unit_x(unit), y = unit_y(unit);
    int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
    CALLF(map_terrain_pointer, U16(x), U16(y));
    FarPointer terrain = far_pointer_result();
    CALLF(map_flags_pointer, U16(x), U16(y));
    FarPointer flags = far_pointer_result();
    int16_t type = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
    int16_t nation = S16(unit_nation_of(unit));
    int plowing = 0;
    if (!((type >= 8 && type < 16) || (type >= 16 && type < 24))) {
        if ((CALLF(map_flags, U16(x), U16(y)) & TILE_PLOWED) || type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE) {
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
            return;
        }
        plowing = 1;
    }
    CALLF(unit_use_up_moves, U16(unit));
    set_unit_byte(unit, UNIT_WORK_TURNS, (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1));
    int16_t needed = (int16_t)(data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_WORK_TURNS)) + 2);
    int expert = unit_byte(unit, UNIT_SPECIALTY) == HARDY_PIONEER;
    if (expert)
        needed = (int16_t)(needed >> 1);
    if (unit_byte(unit, UNIT_WORK_TURNS) < (uint8_t)needed)
        return;
    set_unit_byte(unit, UNIT_WORK_TURNS, 0);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    if (data_word(COLONY_COUNT) && !plowing &&
        (int16_t)CALLF(colony_find_nearest, U16(x), U16(y), U16(nation), 0xffff) >= 0 && (int16_t)data_word(NEAREST_DISTANCE) <= 3) {
        int16_t lumber = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + LUMBER));
        uint16_t colony = colony_record();
        if (CALLF(map_flags, data_byte(colony), data_byte((uint16_t)(colony + 1))) & (TILE_HAS_SETTLEMENT | TILE_ROAD))
            lumber++;
        if (!CALLF(current_colony_has_building, LUMBER_MILL))
            lumber = 1;
        int16_t room = (int16_t)(CALLF0(selected_colony_storage_capacity) - data_word(colony_goods_field(LUMBER)));
        int16_t most = (int16_t)((int16_t)(lumber * 20) << expert);
        int16_t amount = room > most ? most : room;
        if (amount < 0)
            amount = 0;
        if (amount && actions_human(nation)) {
            CALLF(message_set_number, 0, U16(amount), U16(amount >> 15));
            CALLF(message_set_string, 0, U16(colony_record() + COLONY_NAME), DS);
            CALLF(message_show_with_advisor, CLEAR_CUT_SECTION, 5);
        }
        uint16_t goods = colony_goods_field(LUMBER);
        set_data_word(goods, (uint16_t)(data_word(goods) + amount));
    }
    redraw_tile(x, y);
    /* (another pioneer plowing the same forest would carry its turns over to plowing the cleared
     * land, which it then finishes at once: FIX_PIONEER starts it again) */
    if (!plowing && fix_enabled(FIX_PIONEER))
        for (int16_t other = 0; other < (int16_t)data_word(UNIT_COUNT); other++)
            if (other != unit && unit_x(other) == x && unit_y(other) == y &&
                unit_byte(other, UNIT_ORDERS) == ORDERS_PLOW)
                set_unit_byte(other, UNIT_WORK_TURNS, 0);
    if (!plowing)
        set_far_byte(terrain, 0, (uint8_t)(far_byte(terrain, 0) - 8));
    else
        set_far_byte(flags, 0, (uint8_t)(far_byte(flags, 0) | TILE_PLOWED));
    CALLF(unit_use_pioneer_tools, U16(unit));
    draw_around(x, y);
    if (!plowing)
        natives_object((int16_t)CALLF(village_find_nearest, U16(x), U16(y), 0xffff, U16(region)), nation, x, y, 5, 2, 1);
}

LIFTED_FAR_CHECKED_WHEN(unit_work_plow, work_turn_checked(S16(arg_far(0)), 2)) /* void (int unit) */
{
    actions_frame_open(0x2a, 1);
    work_plow_body();
    actions_frame_close();
    actions_return_void();
}

/* A pioneer building a road: a turn of work; when the terrain's turns are done (half for a hardy
 * pioneer), the road is there (the nearest colony, if the nation's, gets 10 hammers), the tools
 * used, and the natives may object. A road (or a settlement) there already: the orders end. */
static void work_road_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    int16_t x = unit_x(unit), y = unit_y(unit);
    int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
    CALLF(map_flags_pointer, U16(x), U16(y));
    FarPointer flags = far_pointer_result();
    int16_t type = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
    int16_t nation = S16(unit_nation_of(unit));
    if (far_byte(flags, 0) & (TILE_HAS_SETTLEMENT | TILE_ROAD)) {
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        return;
    }
    CALLF(unit_use_up_moves, U16(unit));
    set_unit_byte(unit, UNIT_WORK_TURNS, (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1));
    uint16_t needed = data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_WORK_TURNS));
    if (unit_byte(unit, UNIT_SPECIALTY) == HARDY_PIONEER)
        needed >>= 1;
    if (unit_byte(unit, UNIT_WORK_TURNS) < (uint8_t)needed)
        return;
    set_unit_byte(unit, UNIT_WORK_TURNS, 0);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    if (data_word(COLONY_COUNT)) {
        CALLF(colony_find_nearest, U16(x), U16(y), 0xffff, 0xffff);
        /* (the colony selected last when none was found) */
        uint16_t colony = colony_record();
        if ((uint8_t)nation == data_byte((uint16_t)(colony + COLONY_NATION)))
            set_data_word((uint16_t)(colony + COLONY_HAMMERS_BOUGHT), (uint16_t)(data_word((uint16_t)(colony + COLONY_HAMMERS_BOUGHT)) + 10));
    }
    redraw_tile(x, y);
    set_far_byte(flags, 0, (uint8_t)(far_byte(flags, 0) | TILE_ROAD));
    CALLF(unit_use_pioneer_tools, U16(unit));
    draw_around(x, y);
    natives_object((int16_t)CALLF(village_find_nearest, U16(x), U16(y), 0xffff, U16(region)), nation, x, y, 3, 1, 0);
}

LIFTED_FAR_CHECKED_WHEN(unit_work_road, work_turn_checked(S16(arg_far(0)), 0)) /* void (int unit) */
{
    actions_frame_open(0x1c, 1);
    work_road_body();
    actions_frame_close();
    actions_return_void();
}

/* ---- colonies founded ---- */

/* The unit founds a colony of the playing nation on its tile: its name (COLONY.TXT's next; a
 * human player may change it, or think better of it), the houses of a new colony, then (a human
 * player's) the colony screen. */
static void found_colony_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    uint16_t name = actions_local(0x52);
    int16_t x = unit_x(unit), y = unit_y(unit);
    CALLF(map_terrain_pointer, U16(x), U16(y));
    CALLF(map_terrain_type, U16(x), U16(y));
    set_unit_byte(unit, UNIT_WORK_TURNS, 0);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    redraw_tile(x, y);
    CALLF(nation_next_colony_name, data_word(PLAYING_NATION), name);
    if (actions_human(playing_nation())) {
        set_data_word(MESSAGE_ADVISOR, 5);
        AX = NAME_COLONY_SECTION;
        BX = GAME_TEXT_FILE;
        DX = name;
        if (call_far_function_popping(message_show_text_input, 1, COLONY_NAME_LENGTH))
            return;
        set_data_word(MESSAGE_ADVISOR, 0xffff);
    }
    CALLF(unit_use_up_moves, U16(unit));
    set_data_word((uint16_t)(nation_record(playing_nation()) + EUROPEAN_NATION_LAST_COLONY_TURN), data_word(TURN));
    int16_t colony = (int16_t)CALLF(colony_create, data_word(PLAYING_NATION), U16(x), U16(y), U16(unit));
    if (colony < 0)
        return;
    if (!actions_human(playing_nation()))
        CALLF(crt_strcpy, U16(colony_record() + COLONY_NAME), name);
    static const uint16_t houses[] = {FUR_TRADERS_HOUSE, TOBACCONISTS_HOUSE, WEAVERS_HOUSE, RUM_DISTILLERS_HOUSE,
                                      BLACKSMITHS_HOUSE};
    for (int i = 0; i < 5; i++)
        CALLF(selected_colony_set_building, houses[i], 1);
    if (actions_human(playing_nation()))
        CALLF(crt_strcpy, U16(colony_record() + COLONY_NAME), MESSAGE_INPUT_TEXT);
    if (playing_turn_drawn())
        CALLF(map_view_redraw, 1);
    if (actions_human(playing_nation())) {
        AX = FOUND_COLONY_SOUND;
        CALLF0(sound_command);
        CALLF(first_event_show, FIRST_EVENT_COLONY);
        set_data_byte(COLONY_SCREEN_INFO_MODE, 0);
        set_data_word(COLONY_SCREEN_JOINED_COLONIST, 0);
        CALLF(colony_screen_run, U16(colony));
    }
}

/* Checked when the playing nation is a computer player's (a human player names the colony and
 * sees its screen). */
LIFTED_FAR_CHECKED_WHEN(unit_found_colony, !actions_human(playing_nation())) /* void (int unit) */
{
    actions_frame_open(0x66, 1);
    found_colony_body();
    actions_frame_close();
    actions_return_void();
}

/* ---- going somewhere ---- */

/* A step of a unit going somewhere (UNIT_GOTO_X, UNIT_GOTO_Y; the path found for its nation, or
 * any nation's in the orders 12): a human player's unit moves as if the player moved it (the
 * orders end if it cannot), a computer player's tries the tile. There: a ship on a sea lane
 * sent to Europe (a human player's, or a computer player's sailing to Europe; after the
 * declaration of independence only the tories' men-of-war) sails, a pioneer searches for its
 * site afresh, and the orders end (not a trade route's or the orders 12; the orders 11 use the
 * moves up). Nowhere to go: the orders end (a trade route's stay when it waits, direction 8). */
static void follow_goto_body(void)
{
    int16_t unit = (int16_t)actions_arg(0);
    uint8_t orders = unit_byte(unit, UNIT_ORDERS);
    set_data_word(PATH_NATION, orders == ORDERS_AI_GO_TO + 1 ? 0xffff : U16(unit_nation_of(unit)));
    AX = U16(unit);
    int16_t direction = (int16_t)CALLF0(unit_goto_direction);
    if (direction < 0 || direction >= 8) {
        if (!(direction == 8 && unit_byte(unit, UNIT_ORDERS) == ORDERS_TRADE_ROUTE))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        set_data_word(PATH_NATION, 0xffff);
        return;
    }
    uint16_t units = data_word(UNIT_COUNT);
    int16_t nation = S16(unit_nation_of(unit));
    if (actions_human(nation)) {
        if (CALLF(selected_unit_move_by, U16(direction_dx(direction)), U16(direction_dy(direction))))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    } else {
        CALLF(unit_try_move_to, U16(unit), U16(unit_x(unit) + direction_dx(direction)), U16(unit_y(unit) + direction_dy(direction)));
    }
    if (units == data_word(UNIT_COUNT) && unit_byte(unit, UNIT_GOTO_X) == unit_x(unit) &&
        unit_byte(unit, UNIT_GOTO_Y) == unit_y(unit)) {
        int16_t playing = playing_nation();
        if (CALLF(map_terrain_type, unit_x(unit), unit_y(unit)) == TERRAIN_SEA_LANE &&
            unit_byte(unit, UNIT_ORDERS) != ORDERS_AI_GO_TO + 1 &&
            (actions_human(playing) || unit_byte(unit, UNIT_AI_PLAN) == AI_PLAN_SAIL_TO_EUROPE) &&
            (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) ||
             (playing == (int16_t)data_word(TORY_NATION) && unit_type_of(unit) == MAN_O_WAR))) {
            set_data_word(HEADER_UNIT_INDEX, U16(unit));
            CALLF0(unit_sail_to_europe);
            if ((uint8_t)unit_nation_of(unit) == data_byte(VIEWING_NATION))
                CALLF(status_show_unit_sailing, data_word(HEADER_UNIT_INDEX));
        }
        if (unit_type_of(unit) == PIONEER) {
            set_unit_byte(unit, UNIT_AI_SEARCH_WAIT, 0);
            set_unit_byte(unit, UNIT_AI_SEARCH_DIRECTION, 0xff);
        }
        if (unit_byte(unit, UNIT_ORDERS) == ORDERS_AI_GO_TO)
            CALLF(unit_use_up_moves, U16(unit));
        orders = unit_byte(unit, UNIT_ORDERS);
        if (orders != ORDERS_TRADE_ROUTE && orders != ORDERS_AI_GO_TO + 1)
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    }
    set_data_word(PATH_NATION, 0xffff);
}

/* Whether the step is checked: a computer player's unit whose turn is not drawn (its move is
 * animated otherwise, on the clock, as the status line of a ship sailing for Europe), while a
 * human player plays (in the automated game, the news of what the move brings, a battle or a
 * meeting, is shown and times out on the clock), away from other nations' units and
 * settlements (meeting them, a battle or a village destroyed and looted, is news for the
 * player). */
static int follow_goto_checked(int16_t unit)
{
    int16_t nation = S16(unit_nation_of(unit));
    return !actions_human(nation) && nation != (int16_t)data_byte(VIEWING_NATION) && !data_word(REVEAL_MAP) &&
           any_human_player_playing() && !foreign_near(unit_x(unit), unit_y(unit), nation, 2);
}

LIFTED_FAR_CHECKED_WHEN(unit_follow_goto, follow_goto_checked(S16(arg_far(0)))) /* void (int unit) */
{
    actions_frame_open(4, 1);
    follow_goto_body();
    actions_frame_close();
    actions_return_void();
}

/* What fish the tile gives a colony (the computer players' choice of a site): ocean 2, with a
 * fish resource 5; a sea lane 1; land 0. */
LIFTED_FAR(map_tile_fishing_value) /* int (int x, int y) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    actions_frame_open(4, 0);
    int16_t value = 0;
    int16_t type = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
    if (type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE) {
        value = 1;
        if (type != TERRAIN_SEA_LANE) {
            value = 2;
            if ((int16_t)CALLF(map_special_resource, U16(x), U16(y)) != -1)
                value = (int16_t)(value + 3);
        }
    }
    actions_frame_close();
    actions_return_word(U16(value));
}

/* The unit fortifies (at once: fortified) and its moves are used up. */
LIFTED_FAR(unit_fortify) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    actions_frame_open(0x12, 0);
    set_unit_byte(unit, UNIT_ORDERS, ORDERS_FORTIFIED);
    CALLF(unit_use_up_moves, U16(unit));
    actions_frame_close();
    actions_return_void();
}
