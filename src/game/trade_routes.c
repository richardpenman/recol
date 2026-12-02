/* Trade routes (overlay 18): the routes' records and their stops, the menus that pick a route, a
 * stop, a destination or a cargo, the route editor (the Trade Routes command: a route's stops and
 * the goods unloaded and loaded at each), and making and deleting routes.
 *
 * A route (TRADE_ROUTE_SIZE bytes, in their own segment) has a name, whether ships or wagon trains
 * follow it, and up to 4 stops: a colony or Europe, the cargo unloaded there (up to 6) and the
 * cargo loaded (up to 6), a nibble each. trade_route_select and trade_route_select_stop point at
 * a route and a stop of it; the other functions work on those.
 *
 * The menus and the editor wait for the player (LIFTED_FAR_UNCHECKED); the editor's clicks are
 * checked when they open no menu. Locals stay in frames of the originals' sizes, with the
 * registers the originals save pushed where they keep them. */
#include "natives.h"
#include "colony_screen.h"

/* ---- helpers ---- */

/* The original's frame (enter locals, 0) and the registers it saves (DI, then SI). */
static void frame_open_saving(uint16_t locals, int saves_di, int saves_si)
{
    frame_enter_saving(locals, 0);
    if (saves_di)
        PUSH(DI);
    if (saves_si)
        PUSH(SI);
}

static FarPointer selected_stop(void) { return data_far_pointer(SELECTED_TRADE_ROUTE_STOP); }
static void set_stop_count(uint8_t count) { set_far_byte(selected_route(), TRADE_ROUTE_STOP_COUNT, count); }
static uint16_t colony_field(int16_t colony, uint16_t field) { return (uint16_t)(COLONIES + colony * COLONY_SIZE + field); }
static uint16_t route_label(int index) { return data_word((uint16_t)(TRADE_ROUTE_LABELS + 2 * index)); }

/* A GAME.TXT section loaded as a menu (message_load): null when it fails. */
static FarPointer load_menu(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    CALLF0(message_load);
    return far_pointer_result();
}
/* The menus' settings: shown as a list (flags bit 0), 10 lines at a time (+0x22). */
static void menu_set_list(FarPointer menu)
{
    set_far_byte(menu, 0x0a, (uint8_t)(far_byte(menu, 0x0a) | 1));
    set_far_word(menu, 0x22, 10);
}
static void menu_select(FarPointer menu, uint16_t line) { CALLF(message_select_element, menu.offset, menu.segment, line); }
static int16_t menu_run(FarPointer menu) { return (int16_t)CALLF(message_run, menu.offset, menu.segment); }

static int16_t show_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    return (int16_t)CALLF0(message_show);
}

/* Where ships reach Europe: the region of the map's east edge (x = width - 2, y = 1). */
static uint16_t high_seas_region(void) { return region_at((int16_t)(data_word(MAP_WIDTH) - 2), 1); }

/* ---- the selected route and stop ---- */

LIFTED_FAR(trade_route_select) /* void (int route) */
{
    uint16_t route = arg_far(0);
    set_data_word(SELECTED_TRADE_ROUTE_INDEX, route);
    AX = (uint16_t)(route * TRADE_ROUTE_SIZE);
    set_data_word(SELECTED_TRADE_ROUTE, AX);
    set_data_word(SELECTED_TRADE_ROUTE + 2, TRADE_ROUTES_SEGMENT);
}

LIFTED_FAR(trade_route_select_stop) /* void (int stop) */
{
    uint16_t stop = arg_far(0);
    set_data_word(SELECTED_TRADE_ROUTE_STOP_INDEX, stop);
    FarPointer route = selected_route();
    AX = (uint16_t)(stop * TRADE_STOP_SIZE + route.offset + TRADE_ROUTE_STOPS);
    DX = route.segment;
    set_data_word(SELECTED_TRADE_ROUTE_STOP, AX);
    set_data_word(SELECTED_TRADE_ROUTE_STOP + 2, DX);
}

/* The stop's colony's name, or the home port's (Europe). */
LIFTED_FAR(trade_route_stop_name) /* char far *(int stop) */
{
    frame_open_saving(4, 0, 1);
    int16_t stop = (int16_t)frame_arg(0);
    uint16_t colony = far_word(selected_route(), (uint16_t)(TRADE_ROUTE_STOPS + stop * TRADE_STOP_SIZE));
    if (colony == TRADE_STOP_EUROPE)
        return_far(table_string(data_word((uint16_t)(HOME_PORT_NAMES + 2 * playing_nation()))));
    else
        return_far(far_pointer(DS, colony_field((int16_t)colony, COLONY_NAME)));
    frame_leave();
}

/* Whether the unit (-1: none) can go to the colony (TRADE_STOP_EUROPE: Europe): the colony must
 * be the playing nation's; a land unit must be in its region (the land mass), a ship in the region
 * of the water next to it (Europe: the high seas' region at the map's east edge). With Europe, a
 * land unit is compared with the colony selected last (as the original does). */
static int16_t stop_reachable(int16_t colony, int16_t unit)
{
    if (colony != TRADE_STOP_EUROPE) {
        CALLF(colony_select, U16(colony));
        if (data_byte(selected_colony_field(COLONY_NATION)) != (uint8_t)playing_nation())
            return 0;
    }
    if (unit < 0)
        return 1;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    if (!unit_is_ship(unit)) {
        uint8_t region = (uint8_t)region_at(x, y);
        uint8_t there = (uint8_t)region_at(data_byte(selected_colony_field(COLONY_X)),
                                             data_byte(selected_colony_field(COLONY_Y)));
        return there == region;
    }
    uint8_t region;
    if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
        region = (uint8_t)high_seas_region();
    else if (!CALLF(tile_next_to_water, U16(x), U16(y)))
        region = (uint8_t)region_at(x, y);
    else
        region = (uint8_t)region_at((int16_t)data_word(WATER_NEIGHBOUR_X), (int16_t)data_word(WATER_NEIGHBOUR_Y));
    if (colony == TRADE_STOP_EUROPE)
        return (uint8_t)high_seas_region() == region;
    uint16_t record = data_word(SELECTED_COLONY_RECORD);
    if (!CALLF(tile_next_to_water, data_byte(record), data_byte((uint16_t)(record + 1))))
        return 0;
    return (uint8_t)region_at((int16_t)data_word(WATER_NEIGHBOUR_X), (int16_t)data_word(WATER_NEIGHBOUR_Y)) == region;
}

LIFTED_FAR(trade_route_stop_reachable) /* int (int colony, int unit) */
{
    frame_open_saving(4, 0, 1);
    int16_t result = stop_reachable((int16_t)frame_arg(0), (int16_t)frame_arg(1));
    result_word_keeping_void(U16(result));
    frame_leave();
}

/* ---- the menu of destinations ---- */

/* A menu of the colonies the unit can reach (unit_choose_destination's), 10 to a page, with lines
 * to the previous and next pages; for a ship that can reach it, Europe first ("Amsterdam
 * (Holland)"). The colony the unit is in is disabled (a land unit's left out) when `here` is set;
 * the current destination is selected; `deletable` adds the line deleting the stop. The colony
 * chosen, 999 for Europe, 1000 to delete the stop, or -1. */
static void choose_destination_body(void)
{
    enum { LAST = 0x02, COUNT = 0x04, PAGE = 0x06, TEXT = 0x56, CHOICE = 0x58, PAGES = 0x5a, MENU = 0x5e,
           PER_PAGE = 0x60, I = 0x64, FIRST = 0x66, LINE = 0x68 };
    int16_t unit = (int16_t)frame_arg(0), current = (int16_t)frame_arg(1);
    uint16_t here_allowed = frame_arg(2), deletable = frame_arg(3);
    uint16_t text = local_address(TEXT);
    set_local_word(MENU, 0);
    set_local_word(MENU - 2, 0);
    set_local_word(CHOICE, 0);
    set_local_word(COUNT, 0);
    for (set_local_word(I, 0); local_int(I) < (int16_t)data_word(COLONY_COUNT); local_word_add(I, 1))
        if (CALLF(trade_route_stop_reachable, local_word(I), U16(unit)))
            local_word_add(COUNT, 1);
    set_local_word(PAGES, 1);
    set_local_word(PAGE, 0);
    if (local_int(COUNT) > 10) {
        set_local_word(PAGES, (local_int(COUNT) + 9) / 10);
        set_local_word(PER_PAGE, 10);
    } else
        set_local_word(PER_PAGE, local_int(COUNT) + 1);
    for (;;) {
        uint16_t section = unit < 0 ? TRADE_START_SECTION : unit_is_ship(unit) ? SAIL_PORT_SECTION : TRAVEL_PLACE_SECTION;
        FarPointer menu = load_menu(section);
        set_local_word(MENU, menu.offset);
        set_local_word(MENU - 2, menu.segment);
        if (far_pointer_is_null(menu))
            break;
        set_local_word(FIRST, local_int(PER_PAGE) * local_int(PAGE));
        set_local_word(LAST, local_int(FIRST) + local_int(PER_PAGE) - 1);
        set_local_word(LINE, 0);
        menu_set_list(menu);
        if (local_int(PAGE) > 0)
            add_message_line(menu, table_string(data_word(LABEL_MORE)), DESTINATION_PREVIOUS_PAGE);
        if (unit >= 0 && unit_is_ship(unit) && CALLF(trade_route_stop_reachable, TRADE_STOP_EUROPE, U16(unit))) {
            if (local_int(PAGE) == 0) {
                WB(SS, text, 0);
                int16_t nation = playing_nation();
                CALLF(text_append_table_string, text, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
                CALLF(text_append_space, text);
                CALLF(text_append_open_parenthesis, text);
                CALLF(text_append_table_string, text, data_word((uint16_t)(COUNTRY_NAMES + 2 * playing_nation())));
                CALLF(text_append_close_parenthesis, text);
                add_message_line(menu, far_pointer(SS, text), DESTINATION_EUROPE);
                if (current == TRADE_STOP_EUROPE)
                    menu_select(menu, DESTINATION_EUROPE);
            }
            local_word_add(LINE, 1);
        }
        for (set_local_word(I, 0); local_int(I) < (int16_t)data_word(COLONY_COUNT); local_word_add(I, 1)) {
            if (!CALLF(trade_route_stop_reachable, local_word(I), U16(unit)))
                continue;
            if (local_int(FIRST) <= local_int(LINE) && local_int(LINE) <= local_int(LAST)) {
                /* (the colony selected: the one just checked) */
                uint16_t record = data_word(SELECTED_COLONY_RECORD);
                int here = unit_byte(unit, UNIT_X) == data_byte(record) &&
                           unit_byte(unit, UNIT_Y) == data_byte((uint16_t)(record + 1));
                if (!here_allowed)
                    here = 0;
                if (!here || unit_is_ship(unit)) {
                    uint16_t line = U16(local_int(I) + 1);
                    add_message_line(menu, far_pointer(DS, (uint16_t)(record + COLONY_NAME)), line);
                    if (here)
                        CALLF(message_element_set_disabled, menu.offset, menu.segment, line, 1);
                    else if (local_int(I) == current)
                        menu_select(menu, line);
                }
            }
            local_word_add(LINE, 1);
        }
        if (local_int(PAGE) < local_int(PAGES) - 1)
            add_message_line(menu, table_string(data_word(LABEL_MORE)), DESTINATION_NEXT_PAGE);
        else if (deletable)
            add_message_line(menu, table_string(data_word(LABEL_DELETE_STOP)), DESTINATION_DELETE_STOP);
        if ((int16_t)far_word(menu, 2) < 1)
            break;
        set_local_word(CHOICE, menu_run(menu));
        free_memory(menu);
        set_local_word(MENU, 0);
        set_local_word(MENU - 2, 0);
        if (local_word(CHOICE) == DESTINATION_PREVIOUS_PAGE)
            local_word_add(PAGE, -1);
        if (local_word(CHOICE) == DESTINATION_NEXT_PAGE)
            local_word_add(PAGE, 1);
        if (local_word(CHOICE) != DESTINATION_PREVIOUS_PAGE && local_word(CHOICE) != DESTINATION_NEXT_PAGE)
            break;
    }
    FarPointer menu = far_pointer(local_word(MENU - 2), local_word(MENU));
    if (!far_pointer_is_null(menu))
        free_memory(menu);
    result_word_keeping_void(U16(local_int(CHOICE) - 1));
}

LIFTED_FAR_UNCHECKED(unit_choose_destination) /* int (int unit, int current, int here, int deletable) */
{
    frame_open_saving(0x68, 0, 1);
    choose_destination_body();
    frame_leave();
}

/* ---- the stops' cargo ---- */

/* The byte holding the cargo slot's nibble: slots 0 to 5 the cargo unloaded, 6 to 11 loaded. */
static FarPointer cargo_pointer(int16_t slot)
{
    FarPointer stop = selected_stop();
    if (slot >= TRADE_STOP_LOAD_SLOTS)
        return far_pointer_add(stop, (uint16_t)(((slot - TRADE_STOP_LOAD_SLOTS) >> 1) + TRADE_STOP_LOAD_CARGO));
    return far_pointer_add(stop, (uint16_t)((slot >> 1) + TRADE_STOP_UNLOAD_CARGO));
}

LIFTED_FAR(trade_route_stop_cargo_pointer) /* uint8_t far *(int slot) */
{
    return_far(cargo_pointer((int16_t)arg_far(0)));
}

/* The goods unloaded (0) or loaded (1) at the stop: how many. */
static int16_t cargo_count(int load)
{
    uint8_t counts = far_byte(selected_stop(), TRADE_STOP_CARGO_COUNTS);
    return load ? (int8_t)counts >> 4 : counts & 0x0f;
}

LIFTED_FAR(trade_route_stop_cargo_count) /* int (int load) */
{
    result_word_keeping_void(U16(cargo_count(arg_far(0) != 0)));
}

LIFTED_FAR(trade_route_stop_set_cargo_count) /* void (int load, int count) */
{
    FarPointer stop = selected_stop();
    uint8_t counts = far_byte(stop, TRADE_STOP_CARGO_COUNTS), count = (uint8_t)arg_far(1);
    if (arg_far(0))
        counts = (uint8_t)((counts & 0x0f) | count << 4);
    else
        counts = (uint8_t)((counts & 0xf0) | (count & 0x0f));
    set_far_byte(stop, TRADE_STOP_CARGO_COUNTS, counts);
    result_none();
}

/* The cargo in the slot (enum Cargo). */
LIFTED_FAR(trade_route_stop_cargo) /* int (int slot) */
{
    frame_enter_saving(2, 0);
    uint16_t slot = frame_arg(0);
    CALLF(trade_route_stop_cargo_pointer, slot);
    uint8_t cargo = far_byte(far_pointer_result(), 0);
    result_word_keeping_void(slot & 1 ? cargo >> 4 : cargo & 0x0f);
    frame_leave();
}

LIFTED_FAR(trade_route_stop_set_cargo) /* void (int slot, int cargo) */
{
    frame_enter_saving(6, 0);
    uint16_t slot = frame_arg(0), cargo = frame_arg(1);
    CALLF(trade_route_stop_cargo_pointer, slot);
    FarPointer pointer = far_pointer_result();
    uint8_t byte = far_byte(pointer, 0);
    if (slot & 1)
        byte = (uint8_t)((byte & 0x0f) | (uint8_t)(cargo << 4));
    else
        byte = (uint8_t)((byte & 0xf0) | (cargo & 0x0f));
    set_far_byte(pointer, 0, byte);
    result_none();
    frame_leave();
}

/* The stop goes to the colony, with no cargo unloaded or loaded. */
LIFTED_FAR(trade_route_stop_set_colony) /* void (int colony) */
{
    frame_enter_saving(0, 0);
    set_far_word(selected_stop(), TRADE_STOP_COLONY, frame_arg(0));
    CALLF(trade_route_stop_set_cargo_count, 1, 0);
    CALLF(trade_route_stop_set_cargo_count, 0, 0);
    result_none();
    frame_leave();
}

/* ---- deleting stops and routes ---- */

static void copy_far_bytes(FarPointer to, FarPointer from, uint16_t count)
{
    for (uint16_t i = 0; i < count; i++)
        set_far_byte(to, i, far_byte(from, i));
}

/* The selected route loses the stop: the playing nation's units on the route that were heading
 * to it or a later one head to the stop before (at least the first). */
LIFTED_FAR(trade_route_delete_stop) /* void (int stop) */
{
    frame_open_saving(8, 1, 1);
    int16_t stop = (int16_t)frame_arg(0);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)playing_nation() || !has_cargo_holds(unit))
            continue;
        if (CALLF(unit_trade_route, U16(unit)) != data_word(SELECTED_TRADE_ROUTE_INDEX))
            continue;
        int16_t next = (int16_t)CALLF(unit_trade_route_stop, U16(unit));
        if (next < stop)
            continue;
        next--;
        if (next < 0)
            next = 0;
        CALLF(unit_set_trade_route_stop, U16(unit), U16(next));
    }
    FarPointer route = selected_route();
    for (int16_t i = stop; i < route_stop_count() - 1; i++)
        copy_far_bytes(far_pointer_add(route, (uint16_t)(TRADE_ROUTE_STOPS + i * TRADE_STOP_SIZE)),
                       far_pointer_add(route, (uint16_t)(TRADE_ROUTE_STOPS + (i + 1) * TRADE_STOP_SIZE)), TRADE_STOP_SIZE);
    set_stop_count((uint8_t)(route_stop_count() - 1));
    result_none();
    frame_leave();
}

/* The routes after it move down one. */
static void remove_route_record(int16_t route)
{
    for (int16_t i = route; i < (int16_t)data_word(TRADE_ROUTE_COUNT) - 1; i++)
        copy_far_bytes(far_pointer(TRADE_ROUTES_SEGMENT, (uint16_t)(i * TRADE_ROUTE_SIZE)),
                       far_pointer(TRADE_ROUTES_SEGMENT, (uint16_t)((i + 1) * TRADE_ROUTE_SIZE)), TRADE_ROUTE_SIZE);
    set_data_word(TRADE_ROUTE_COUNT, (uint16_t)(data_word(TRADE_ROUTE_COUNT) - 1));
}

/* The playing nation's units on the route lose it (those following it stop); those on later
 * routes get their next stop changed instead of their route (a slip of the original's). Nothing
 * calls it: trade_route_delete_dialog does the same, right. */
LIFTED_FAR(trade_route_delete) /* void (int route) */
{
    frame_open_saving(6, 1, 1);
    int16_t route = (int16_t)frame_arg(0);
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)playing_nation() || !has_cargo_holds(unit))
            continue;
        int16_t on = (int16_t)CALLF(unit_trade_route, U16(unit));
        if (on == route) {
            CALLF(unit_set_trade_route, U16(unit), 0);
            CALLF(unit_set_trade_route_stop, U16(unit), 0);
            if (unit_byte(unit, UNIT_ORDERS) == ORDERS_TRADE_ROUTE)
                set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        } else if (on > route)
            CALLF(unit_set_trade_route_stop, U16(unit), U16(on - 1));
    }
    remove_route_record(route);
    result_none();
    frame_leave();
}

/* A route chosen from a menu and deleted, when the player is sure: the units following it stop,
 * those on later routes follow them still (one down). */
LIFTED_FAR_UNCHECKED(trade_route_delete_dialog) /* void (void) */
{
    frame_open_saving(6, 1, 1);
    int16_t route = (int16_t)CALLF(trade_route_choose, 0, 0, TRADE_DELETE_SECTION);
    if (route >= 0) {
        CALLF(trade_route_select, U16(route));
        FarPointer record = selected_route();
        CALLF(message_set_string, 0, record.offset, record.segment);
        BX = SURE_DELETE_SECTION;
        if (CALLF0(message_show_game_text) == 1) {
            for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
                if (!has_cargo_holds(unit))
                    continue;
                int16_t on = (int16_t)CALLF(unit_trade_route, U16(unit));
                if (on == route) {
                    CALLF(unit_set_trade_route, U16(unit), 0);
                    CALLF(unit_set_trade_route_stop, U16(unit), 0);
                    if (unit_byte(unit, UNIT_ORDERS) == ORDERS_TRADE_ROUTE)
                        set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
                } else if (on > route)
                    CALLF(unit_set_trade_route, U16(unit), U16(on - 1));
            }
            remove_route_record(route);
        }
    }
    frame_leave();
}

/* ---- the menus of routes, stops and cargo ---- */

/* A route chosen from the section's menu ("1. Name"): all of them (filter 0), those of wagon
 * trains (1) or of ships (2); `selected` is selected. -1 when none is chosen; TRADENONE when there
 * are no routes, TRADENONE2 when none of the kind. */
static void choose_route_body(void)
{
    enum { RESULT = 0x02, TEXT = 0x52, CHOICE = 0x54, MENU = 0x58, SHOWN = 0x5a, I = 0x5c };
    int16_t filter = (int16_t)frame_arg(0), selected = (int16_t)frame_arg(1);
    uint16_t section = frame_arg(2), text = local_address(TEXT);
    set_local_word(RESULT, -1);
    set_local_word(SHOWN, 0);
    set_local_word(MENU, 0);
    set_local_word(MENU - 2, 0);
    FarPointer menu = far_pointer(0, 0);
    if ((int16_t)data_word(TRADE_ROUTE_COUNT) < 1)
        show_game_message(TRADE_NONE_SECTION);
    else {
        menu = load_menu(section);
        set_local_word(MENU, menu.offset);
        set_local_word(MENU - 2, menu.segment);
        if (!far_pointer_is_null(menu)) {
            set_far_byte(menu, 0x0a, (uint8_t)(far_byte(menu, 0x0a) | 1));
            set_far_word(menu, 0x22, 10);
            for (set_local_word(I, 0); local_int(I) < (int16_t)data_word(TRADE_ROUTE_COUNT); local_word_add(I, 1)) {
                CALLF(trade_route_select, local_word(I));
                if (filter != 0 && (filter == 2) != far_byte(selected_route(), TRADE_ROUTE_BY_SEA))
                    continue;
                WB(SS, text, 0);
                uint16_t line = U16(local_int(I) + 1);
                CALLF(text_append_number, text, SS, line);
                CALLF(text_append_full_stop, text);
                FarPointer route = selected_route();
                CALLF(crt_far_strcat, text, SS, route.offset, route.segment);
                add_message_line(menu, far_pointer(SS, text), line);
                local_word_add(SHOWN, 1);
                if (selected == local_int(I))
                    menu_select(menu, line);
            }
            if (local_word(SHOWN) == 0) {
                /* (the kind of the last route looked at) */
                int same = (filter == 2) == far_byte(selected_route(), TRADE_ROUTE_BY_SEA);
                CALLF(message_set_table_string, 0, route_label(same ? TRADE_ROUTE_LABEL_SEA : TRADE_ROUTE_LABEL_LAND));
                show_game_message(TRADE_NONE_OF_TYPE_SECTION);
            } else {
                set_local_word(CHOICE, menu_run(menu));
                if (local_int(CHOICE) > 0)
                    set_local_word(RESULT, local_int(CHOICE) - 1);
            }
        }
    }
    menu = far_pointer(local_word(MENU - 2), local_word(MENU));
    if (!far_pointer_is_null(menu))
        free_memory(menu);
    result_word_keeping_void(local_word(RESULT));
}

LIFTED_FAR_UNCHECKED(trade_route_choose) /* int (int filter, int selected, char *section) */
{
    frame_open_saving(0x5c, 0, 1);
    choose_route_body();
    frame_leave();
}

/* A stop of the selected route chosen from a menu of their names (`selected` selected), or -1. */
LIFTED_FAR_UNCHECKED(trade_route_choose_stop) /* int (int selected) */
{
    enum { RESULT = 0x02, MENU = 0x08, I = 0x0a };
    frame_open_saving(0x0a, 0, 1);
    int16_t selected = (int16_t)frame_arg(0);
    set_local_word(RESULT, -1);
    set_local_word(MENU, 0);
    set_local_word(MENU - 2, 0);
    FarPointer menu = load_menu(far_byte(selected_route(), TRADE_ROUTE_BY_SEA) ? STOP_SAIL_PORT_SECTION
                                                                               : STOP_TRAVEL_PLACE_SECTION);
    set_local_word(MENU, menu.offset);
    set_local_word(MENU - 2, menu.segment);
    if (!far_pointer_is_null(menu)) {
        menu_set_list(menu);
        for (set_local_word(I, 0); local_int(I) < route_stop_count(); local_word_add(I, 1)) {
            uint16_t line = U16(local_int(I) + 1);
            CALLF(trade_route_stop_name, local_word(I));
            add_message_line(menu, far_pointer_result(), line);
            if (local_int(I) == selected)
                menu_select(menu, line);
        }
        int16_t choice = menu_run(menu);
        if (choice > 0)
            set_local_word(RESULT, choice - 1);
    }
    if (!far_pointer_is_null(menu))
        free_memory(menu);
    result_word_keeping_void(local_word(RESULT));
    frame_leave();
}

/* A cargo chosen from the section's menu of the 16 goods (in the tiny font), or -1. */
LIFTED_FAR_UNCHECKED(trade_route_choose_cargo) /* int (char *section) */
{
    enum { CHOICE = 0x02, MENU = 0x06, I = 0x08 };
    frame_enter_saving(8, 0);
    FarPointer tiny = data_far_pointer(TINY_FONT);
    CALLF(message_set_font, tiny.offset, tiny.segment, 0x800);
    set_local_word(CHOICE, 0);
    FarPointer menu = load_menu(frame_arg(0));
    set_local_word(MENU, menu.offset);
    set_local_word(MENU - 2, menu.segment);
    if (!far_pointer_is_null(menu)) {
        menu_set_list(menu);
        for (set_local_word(I, 0); local_int(I) < 16; local_word_add(I, 1))
            add_message_line(menu, table_string(data_word((uint16_t)(CARGO_NAMES + 2 * local_int(I)))), U16(local_int(I) + 1));
        set_local_word(CHOICE, menu_run(menu));
    }
    if (!far_pointer_is_null(menu))
        free_memory(menu);
    FarPointer large = data_far_pointer(LARGE_FONT);
    CALLF(message_set_font, large.offset, large.segment, 0x800);
    result_word_keeping_void(U16(local_int(CHOICE) - 1));
    frame_leave();
}

/* ---- the route editor ---- */

enum {
    EDITOR_ROWS_TOP = 0x3d,         /* the stops' rows: 20 pixels each, 4 of them */
    EDITOR_ROW_HEIGHT = 0x14,
    EDITOR_ROWS_BOTTOM = 0x8d,
    EDITOR_UNLOAD_X = 0x7d,         /* the columns of the cargo unloaded and loaded */
    EDITOR_LOAD_X = 0xd0,
    EDITOR_UNLOAD_COLUMN = 0x73,    /* where clicks fall in them */
    EDITOR_LOAD_COLUMN = 0xc6,
    EDITOR_NAME_TOP = 0x19,
    EDITOR_OK_TOP = 0xaa,           /* clicks below end the editing */
    EDITOR_COLOR = 0x0f,
};

static int16_t draw_text(FarPointer text, int16_t x, int16_t y)
{
    return (int16_t)CALLF(tiny_text_draw_colored, text.offset, text.segment, U16(x), U16(y), EDITOR_COLOR);
}

/* A row's cargo icons from x (its slots from `first`). */
static void draw_cargo_icons(int load, int16_t y)
{
    enum { J = 0x52, CARGO = 0x5a, X = 0x5c, COUNT = 0x60 };
    set_local_word(COUNT, CALLF(trade_route_stop_cargo_count, U16(load)));
    for (set_local_word(J, 0); local_int(J) < local_int(COUNT); local_word_add(J, 1)) {
        set_local_word(CARGO, CALLF(trade_route_stop_cargo, U16(local_int(J) + (load ? TRADE_STOP_LOAD_SLOTS : 0))));
        if (local_int(CARGO) < 0)
            continue;
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)(local_int(CARGO) + 0x17), local_int(X), y);
        local_word_add(X, icon_width((int16_t)(local_int(CARGO) + 0x17)) + 2);
    }
}

/* The editor's screen: the route's number, name and kind, the column headings, the 4 rows (a
 * stop's number and name, the icons of the cargo unloaded and loaded) and the OK button. */
static void editor_draw_body(void)
{
    enum { TEXT = 0x50, TEN = 0x54, Y = 0x56, I = 0x58, X = 0x5c, ROW_Y = 0x5e };
    uint16_t text = local_address(TEXT);
    AX = (uint16_t)((AX & 0xff00) | 0x22);
    call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    FarPointer title = table_string(route_label(TRADE_ROUTE_LABEL_TITLE));
    CALLF(crt_far_strcpy, text, SS, title.offset, title.segment);
    CALLF(text_append_space, text);
    CALLF(text_append_number, text, SS, U16((int16_t)data_word(SELECTED_TRADE_ROUTE) / TRADE_ROUTE_SIZE + 1));
    CALLF(tiny_text_draw_centered, text, SS, 0, 0x140, 5, EDITOR_COLOR);
    WB(SS, text, 0);
    CALLF(text_append_table_string, text, route_label(TRADE_ROUTE_LABEL_NAME));
    CALLF(text_append_space, text);
    set_local_word(TEN, 0x0a);
    set_local_word(X, draw_text(far_pointer(SS, text), 0x0a, EDITOR_NAME_TOP));
    draw_text(selected_route(), local_int(X), EDITOR_NAME_TOP);
    set_local_word(Y, tiny_font_height() + 0x1b);
    WB(SS, text, 0);
    CALLF(text_append_table_string, text, route_label(TRADE_ROUTE_LABEL_TYPE));
    CALLF(text_append_space, text);
    draw_text(far_pointer(SS, text), 0x0a, local_int(Y));
    WB(SS, text, 0);
    CALLF(text_append_table_string, text,
          route_label(far_byte(selected_route(), TRADE_ROUTE_BY_SEA) ? TRADE_ROUTE_LABEL_SEA : TRADE_ROUTE_LABEL_LAND));
    draw_text(far_pointer(SS, text), local_int(X), local_int(Y));
    /* the headings */
    set_local_word(Y, 0x37 - tiny_font_height());
    set_local_word(X, CALLF(tiny_text_width, TRADE_STOP_NUMBER_WIDTH_TEXT, DS) + 0x0a);
    draw_text(table_string(route_label(TRADE_ROUTE_LABEL_STOP)), local_int(X), local_int(Y));
    draw_text(table_string(route_label(TRADE_ROUTE_LABEL_UNLOAD)), EDITOR_UNLOAD_X, local_int(Y));
    draw_text(table_string(route_label(TRADE_ROUTE_LABEL_LOAD)), EDITOR_LOAD_X, local_int(Y));
    /* the rows' lines */
    set_local_word(Y, EDITOR_ROWS_TOP);
    for (set_local_word(I, 0); local_int(I) <= 4; local_word_add(I, 1)) {
        set_local_word(ROW_Y, local_int(I) * EDITOR_ROW_HEIGHT + local_int(Y));
        AX = 0;
        DX = 0x13f;
        BX = local_word(ROW_Y);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0, SURFACE_ARGS(SCREEN_SURFACE));
    }
    AX = EDITOR_UNLOAD_COLUMN;
    DX = local_word(Y);
    BX = U16(local_int(Y) + 0x50);
    call_far_function_popping(surface_draw_vertical_line, 5, 0, SURFACE_ARGS(SCREEN_SURFACE));
    AX = EDITOR_LOAD_COLUMN;
    DX = local_word(Y);
    BX = U16(local_int(Y) + 0x50);
    call_far_function_popping(surface_draw_vertical_line, 5, 0, SURFACE_ARGS(SCREEN_SURFACE));
    /* the stops */
    for (set_local_word(I, 0); local_int(I) < route_stop_count(); local_word_add(I, 1)) {
        CALLF(trade_route_select_stop, local_word(I));
        WB(SS, text, 0);
        CALLF(text_append_number, text, SS, U16(local_int(I) + 1));
        CALLF(text_append_full_stop, text);
        CALLF(trade_route_stop_name, local_word(I));
        FarPointer name = far_pointer_result();
        CALLF(crt_far_strcat, text, SS, name.offset, name.segment);
        set_local_word(ROW_Y, local_int(Y) + 5);
        draw_text(far_pointer(SS, text), 0x0a, (int16_t)(local_int(ROW_Y) + 3));
        set_local_word(X, EDITOR_UNLOAD_X);
        draw_cargo_icons(0, local_int(ROW_Y));
        set_local_word(X, EDITOR_LOAD_X);
        draw_cargo_icons(1, local_int(ROW_Y));
        local_word_add(Y, EDITOR_ROW_HEIGHT);
    }
    /* the OK button */
    outline_rectangle(0x118, EDITOR_OK_TOP, 0x135, 0xbd, 0);
    set_local_word(ROW_Y, 0xb4 - (tiny_font_height() >> 1));
    set_local_word(X, 0x118);
    FarPointer ok = table_string(data_word(LABEL_OK));
    CALLF(tiny_text_draw_centered, ok.offset, ok.segment, 0x118, 0x1e, local_word(ROW_Y), EDITOR_COLOR);
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
}

LIFTED_FAR(trade_route_editor_draw) /* void (void) */
{
    frame_open_saving(0x60, 0, 1);
    editor_draw_body();
    result_none();
    frame_leave();
}

/* The selected stop's colony changed from the menu of destinations (or the stop deleted); past
 * the last stop, a stop added. */
LIFTED_FAR_UNCHECKED(trade_route_editor_change_stop) /* void (void) */
{
    frame_enter_saving(2, 0);
    uint8_t count = route_stop_count();
    if ((int16_t)data_word(SELECTED_TRADE_ROUTE_STOP_INDEX) >= count) {
        set_data_word(SELECTED_TRADE_ROUTE_STOP_INDEX, count);
        CALLF(trade_route_select_stop, count);
        uint16_t first = far_word(selected_route(), TRADE_ROUTE_STOPS + TRADE_STOP_COLONY);
        int16_t colony = (int16_t)CALLF(unit_choose_destination, data_word(TRADE_ROUTE_EDITOR_UNIT), first, 0, 1);
        set_local_word(2, colony);
        if (colony >= 0 && colony != 1000) {
            set_stop_count((uint8_t)(route_stop_count() + 1));
            CALLF(trade_route_stop_set_colony, U16(colony));
        }
    } else {
        CALLF(trade_route_select_stop, data_word(SELECTED_TRADE_ROUTE_STOP_INDEX));
        uint16_t current = far_word(selected_stop(), TRADE_STOP_COLONY);
        int16_t colony = (int16_t)CALLF(unit_choose_destination, data_word(TRADE_ROUTE_EDITOR_UNIT), current, 0,
                                        route_stop_count() > 1);
        if (colony >= 0) {
            if (colony == 1000)
                CALLF(trade_route_delete_stop, data_word(SELECTED_TRADE_ROUTE_STOP_INDEX));
            else
                set_far_word(selected_stop(), TRADE_STOP_COLONY, U16(colony));
        }
    }
    CALLF0(trade_route_editor_draw);
    frame_leave();
}

/* The cargo icon of the selected stop's column (unloaded or loaded) under the mouse, or -1. */
static int16_t cargo_under_mouse(int load)
{
    int16_t found = -1, count = cargo_count(load);
    int16_t x = load ? EDITOR_LOAD_X : EDITOR_UNLOAD_X;
    FarPointer stop = selected_stop();
    for (int16_t i = 0; i < count && found < 0; i++) {
        int16_t slot = (int16_t)(i + (load ? TRADE_STOP_LOAD_SLOTS : 0));
        FarPointer byte = far_pointer_add(stop, (uint16_t)(slot >= TRADE_STOP_LOAD_SLOTS
                                                               ? ((slot - TRADE_STOP_LOAD_SLOTS) >> 1) + TRADE_STOP_LOAD_CARGO
                                                               : (slot >> 1) + TRADE_STOP_UNLOAD_CARGO));
        int16_t cargo = slot & 1 ? far_byte(byte, 0) >> 4 : far_byte(byte, 0) & 0x0f;
        x = (int16_t)(x + icon_width((int16_t)(cargo + 0x17)) + 2);
        if (x > (int16_t)data_word(MOUSE_X))
            found = i;
    }
    return found;
}

/* Whether a click on the selected stop's column (unloaded or loaded) opens the menu of goods: on
 * an existing stop, past its icons, with room for another. */
static int cargo_click_opens_menu(int load)
{
    if ((int16_t)data_word(SELECTED_TRADE_ROUTE_STOP_INDEX) >= route_stop_count())
        return 0;
    return cargo_under_mouse(load) < 0 && cargo_count(load) < 6;
}

/* A click on the selected stop's cargo unloaded (0) or loaded (1): on an icon, that cargo removed;
 * past them, one added from a menu (up to 6). */
static void edit_cargo_body(void)
{
    enum { COUNT = 0x02, I = 0x06, FIRST_SLOT = 0x08, J = 0x0a, X = 0x0c, FOUND = 0x0e, CARGO = 0x10 };
    uint16_t load = frame_arg(0);
    set_local_word(FOUND, -1);
    if (route_stop_count() > (int16_t)data_word(SELECTED_TRADE_ROUTE_STOP_INDEX)) {
        set_local_word(FIRST_SLOT, load >= 1 ? TRADE_STOP_LOAD_SLOTS : 0);
        uint16_t x = load >= 1 ? EDITOR_LOAD_X : EDITOR_UNLOAD_X;
        set_local_word(COUNT, CALLF(trade_route_stop_cargo_count, load));
        set_local_word(X, x);
        for (set_local_word(I, 0); local_int(I) < local_int(COUNT) && local_int(FOUND) < 0; local_word_add(I, 1)) {
            set_local_word(CARGO, CALLF(trade_route_stop_cargo, U16(local_int(I) + local_int(FIRST_SLOT))));
            local_word_add(X, icon_width((int16_t)(local_int(CARGO) + 0x17)) + 2);
            if (local_int(X) > (int16_t)data_word(MOUSE_X))
                set_local_word(FOUND, local_word(I));
        }
        if (local_int(FOUND) >= 0 || local_int(COUNT) < 6) {
            int16_t count;
            if (local_int(FOUND) >= 0) {
                for (set_local_word(J, local_word(FOUND)); local_int(J) < local_int(COUNT) - 1; local_word_add(J, 1)) {
                    int16_t slot = (int16_t)(local_int(J) + local_int(FIRST_SLOT));
                    uint16_t next = CALLF(trade_route_stop_cargo, U16(slot + 1));
                    CALLF(trade_route_stop_set_cargo, U16(slot), next);
                }
                count = (int16_t)(local_int(COUNT) - 1);
            } else {
                CALLF(trade_route_stop_name, data_word(SELECTED_TRADE_ROUTE_STOP_INDEX));
                FarPointer name = far_pointer_result();
                CALLF(message_set_string, 0, name.offset, name.segment);
                set_local_word(CARGO, CALLF(trade_route_choose_cargo, load ? CARGO_LOAD_SECTION : CARGO_UNLOAD_SECTION));
                if (local_int(CARGO) < 0)
                    goto draw;
                CALLF(trade_route_stop_set_cargo, U16(local_int(COUNT) + local_int(FIRST_SLOT)), local_word(CARGO));
                count = (int16_t)(local_int(COUNT) + 1);
            }
            CALLF(trade_route_stop_set_cargo_count, load, U16(count));
        }
    }
draw:
    CALLF0(trade_route_editor_draw);
}

LIFTED_FAR_CHECKED_WHEN(trade_route_editor_edit_cargo, !cargo_click_opens_menu(arg_far(0) != 0)) /* void (int load) */
{
    frame_open_saving(0x10, 0, 1);
    edit_cargo_body();
    result_none();
    frame_leave();
}

/* The stop's row and the column clicked: the stop (the row, at most the fourth), and 0 for its
 * colony, 1 for the cargo unloaded, 2 for the cargo loaded. */
static int16_t clicked_row(void)
{
    int16_t row = (int16_t)(((int16_t)data_word(MOUSE_Y) - EDITOR_ROWS_TOP) / EDITOR_ROW_HEIGHT);
    return row > 3 ? 3 : row;
}
static int clicked_column(void)
{
    int column = 0;
    if ((int16_t)data_word(MOUSE_X) >= EDITOR_UNLOAD_COLUMN)
        column = 1;
    if ((int16_t)data_word(MOUSE_X) >= EDITOR_LOAD_COLUMN)
        column = 2;
    return column;
}

/* Whether a click on the stops' rows waits for the player: the colony's column (the menu of
 * destinations) or a cargo column's menu of goods. */
static int stop_row_click_waits(void)
{
    int column = clicked_column();
    if (column == 0)
        return 1;
    /* (as trade_route_select_stop will select it) */
    FarPointer saved = selected_stop();
    uint16_t saved_index = data_word(SELECTED_TRADE_ROUTE_STOP_INDEX);
    int16_t row = clicked_row();
    FarPointer route = selected_route();
    set_data_word(SELECTED_TRADE_ROUTE_STOP_INDEX, U16(row));
    set_data_word(SELECTED_TRADE_ROUTE_STOP, U16(row * TRADE_STOP_SIZE + route.offset + TRADE_ROUTE_STOPS));
    set_data_word(SELECTED_TRADE_ROUTE_STOP + 2, route.segment);
    int waits = cargo_click_opens_menu(column == 2);
    set_data_word(SELECTED_TRADE_ROUTE_STOP_INDEX, saved_index);
    set_data_word(SELECTED_TRADE_ROUTE_STOP, saved.offset);
    set_data_word(SELECTED_TRADE_ROUTE_STOP + 2, saved.segment);
    return waits;
}

LIFTED_FAR_CHECKED_WHEN(trade_route_editor_click_stop_row, !stop_row_click_waits()) /* void (void) */
{
    frame_enter_saving(4, 0);
    CALLF(trade_route_select_stop, U16(clicked_row()));
    set_local_word(4, clicked_column());
    switch (local_word(4)) {
    case 0:
        CALLF0(trade_route_editor_change_stop);
        break;
    case 1:
    case 2:
        CALLF(trade_route_editor_edit_cargo, local_word(4) == 2);
        break;
    }
    result_none();
    frame_leave();
}

static int on_stop_rows(void)
{
    int16_t y = (int16_t)data_word(MOUSE_Y);
    return y >= EDITOR_ROWS_TOP && y < EDITOR_ROWS_BOTTOM;
}
static int on_route_name(void)
{
    int16_t y = (int16_t)data_word(MOUSE_Y);
    return y >= EDITOR_NAME_TOP && y < tiny_font_height() * 2 + 0x1d;
}
/* Whether the click waits for the player: the menus of the stops' rows, the name's input. */
static int editor_click_waits(void) { return on_stop_rows() ? stop_row_click_waits() : on_route_name(); }

/* A click in the editor: on the stops' rows, those changed; on the name or the kind, a new name
 * typed (TRADENAME); below the rows (the OK button), the editing ends. */
LIFTED_FAR_CHECKED_WHEN(trade_route_editor_handle_click, !editor_click_waits()) /* void (void) */
{
    frame_enter_saving(0x50, 0);
    if (on_stop_rows())
        CALLF0(trade_route_editor_click_stop_row);
    else if (on_route_name()) {
        uint16_t text = local_address(0x50);
        FarPointer route = selected_route();
        CALLF(crt_far_strcpy, text, SS, route.offset, route.segment);
        AX = TRADE_RENAME_SECTION;
        BX = GAME_TEXT_FILE;
        DX = text;
        if (call_far_function_popping(message_show_text_input, 1, 0x1f) == 0) {
            route = selected_route();
            CALLF(crt_far_strcpy, route.offset, route.segment, MESSAGE_INPUT_TEXT, DS);
            CALLF0(trade_route_editor_draw);
        }
    } else if ((int16_t)data_word(MOUSE_Y) >= EDITOR_OK_TOP)
        set_data_byte(TRADE_ROUTE_EDITOR_RUNNING, 0);
    result_none();
    frame_leave();
}

/* The editor of the route (-1: one chosen from TRADESELECT's menu): a unit of the route's kind is
 * made at its first stop for the menus of destinations, and the clicks are handled until Return,
 * Escape or the OK button. */
LIFTED_FAR_UNCHECKED(trade_route_edit) /* void (int route) */
{
    frame_enter_saving(6, 0);
    int ok = 1;
    if ((int16_t)frame_arg(0) < 0) {
        uint16_t route = CALLF(trade_route_choose, 0, U16((int8_t)data_byte(TRADE_ROUTE_LAST_EDITED)), TRADE_SELECT_SECTION);
        set_frame_arg(0, route);
        ok = (int16_t)route >= 0;
    }
    if (ok) {
        set_data_byte(TRADE_ROUTE_LAST_EDITED, (uint8_t)frame_arg(0));
        CALLF(trade_route_select, frame_arg(0));
        CALLF(trade_route_select_stop, 0);
        uint16_t colony = far_word(selected_stop(), TRADE_STOP_COLONY);
        uint16_t x, y;
        if (colony == TRADE_STOP_EUROPE)
            /* (off the map, as units in Europe) */
            x = y = (uint16_t)(data_word(PLAYING_NATION) - 0x14);
        else {
            x = data_byte(colony_field((int16_t)colony, COLONY_X));
            y = data_byte(colony_field((int16_t)colony, COLONY_Y));
        }
        set_local_word(2, x);
        set_data_word(TRADE_ROUTE_EDITOR_UNIT, CALLF(display_unit_create, far_byte(selected_route(), TRADE_ROUTE_BY_SEA),
                                                     x, y, data_word(PLAYING_NATION)));
        CALLF0(trade_route_editor_draw);
        set_data_byte(TRADE_ROUTE_EDITOR_RUNNING, 1);
        CALLF0(mouse_reset_events);
        do {
            CALLF0(music_update);
            AX = 0;
            CALLF0(mouse_poll);
            if (CALLF0(key_available)) {
                uint16_t key = CALLF0(key_read);
                if (key == 0x0d || key == 0x1b)
                    set_data_byte(TRADE_ROUTE_EDITOR_RUNNING, 0);
            }
            if (data_word(MOUSE_RELEASED))
                CALLF0(trade_route_editor_handle_click);
            DX = U16((int8_t)data_byte(TRADE_ROUTE_EDITOR_RUNNING));
            AX = 0;
            CALLF0(wait_for_next_tick);
        } while (data_byte(TRADE_ROUTE_EDITOR_RUNNING));
        CALLF(unit_delete, U16(data_word(UNIT_COUNT) - 1));
        CALLF0(screen_redraw_all);
    }
    frame_leave();
}

/* A new route (at most 12): its first stop chosen, its kind (TRADETYPE, when the colony is on the
 * water), its name (the colony's and one of TRADENAMES's, a letter after it if taken, then as the
 * player types it), its second stop; then the editor. */
static void create_body(void)
{
    enum { NEW = 0x04, TEXT = 0x54, COLONY = 0x56, ROLL = 0x58, SUFFIXED = 0x5a, I = 0x5c, SEA = 0x5e, FOUND = 0x60,
           ANSWER = 0x62 };
    uint16_t text = local_address(TEXT);
    if ((int16_t)data_word(TRADE_ROUTE_COUNT) >= TRADE_ROUTE_MAXIMUM) {
        set_data_word(MESSAGE_NUMBERS, TRADE_ROUTE_MAXIMUM);
        set_data_word(MESSAGE_NUMBERS + 2, 0);
        show_game_message(TRADE_MANY_SECTION);
        return;
    }
    CALLF(message_set_number, 0, 1, 0);
    set_local_word(COLONY, CALLF(unit_choose_destination, 0xffff, 0xffff, 0, 0));
    if (local_int(COLONY) < 0)
        return;
    int16_t sea = (int16_t)CALLF(tile_next_to_water, data_byte(colony_field(local_int(COLONY), COLONY_X)),
                                 data_byte(colony_field(local_int(COLONY), COLONY_Y)));
    if (sea) {
        sea = show_game_message(TRADE_TYPE_SECTION);
        set_local_word(ANSWER, sea);
        if (sea < 0)
            return;
        if (sea != 1)
            sea = 0;
    }
    set_local_word(SEA, sea);
    CALLF(crt_far_strcpy, text, SS, colony_field(local_int(COLONY), COLONY_NAME), DS);
    if (CALLF(text_file_open_section, GAME_TEXT_FILE, TRADE_NAMES_SECTION) == 0) {
        CALLF(text_append_space, text);
        set_local_word(2, CALLF(crt_atoi, CALLF0(text_file_read_line)));
        CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
        set_local_word(ROLL, CALLF(random_between, 1, local_word(2)));
        for (set_local_word(I, 0); local_int(I) < local_int(ROLL); local_word_add(I, 1))
            CALLF0(text_file_read_line);
        CALLF(crt_far_strcat, text, SS, TEXT_FILE_LINE, DS);
        /* a name taken: " A" after it, then B, C ... */
        set_local_word(SUFFIXED, 0);
        do {
            set_local_word(FOUND, 0);
            for (set_local_word(I, 0); !local_word(FOUND) && local_int(I) < (int16_t)data_word(TRADE_ROUTE_COUNT); local_word_add(I, 1)) {
                if (CALLF(crt_far_strcmp, text, SS, U16(local_int(I) * TRADE_ROUTE_SIZE), TRADE_ROUTES_SEGMENT))
                    continue;
                set_local_word(FOUND, 1);
                if (local_word(SUFFIXED)) {
                    uint16_t length = CALLF(crt_strlen, text);
                    uint16_t last = (uint16_t)(text + length - 1);
                    WB(SS, last, (uint8_t)(RB(SS, last) + 1));
                } else {
                    CALLF(crt_strcat, text, TRADE_NAME_SUFFIX);
                    set_local_word(SUFFIXED, 1);
                }
            }
        } while (local_word(FOUND));
    }
    AX = TRADE_NAME_SECTION;
    BX = GAME_TEXT_FILE;
    DX = text;
    if (call_far_function_popping(message_show_text_input, 1, 0x1f))
        return;
    set_local_word(NEW, data_word(TRADE_ROUTE_COUNT));
    CALLF(trade_route_select, local_word(NEW));
    FarPointer route = selected_route();
    CALLF(crt_far_strcpy, route.offset, route.segment, MESSAGE_INPUT_TEXT, DS);
    route = selected_route();
    set_far_byte(route, TRADE_ROUTE_BY_SEA, local_byte(SEA));
    set_far_byte(route, TRADE_ROUTE_STOP_COUNT, 2);
    CALLF(trade_route_select_stop, 0);
    CALLF(trade_route_stop_set_colony, local_word(COLONY));
    CALLF(message_set_number, 0, 2, 0);
    set_local_word(COLONY, CALLF(unit_choose_destination, 0xffff, 0xffff, 0, 0));
    if (local_int(COLONY) < 0)
        return;
    CALLF(trade_route_select_stop, 1);
    CALLF(trade_route_stop_set_colony, local_word(COLONY));
    set_data_word(TRADE_ROUTE_COUNT, U16(data_word(TRADE_ROUTE_COUNT) + 1));
    CALLF(trade_route_edit, local_word(NEW));
}

LIFTED_FAR_UNCHECKED(trade_route_create) /* void (void) */
{
    frame_open_saving(0x64, 0, 1);
    create_body();
    frame_leave();
}
