/* The Europe screen (overlay 04): what the mouse and the keys do, the menus of a ship in port and
 * of a unit on the docks, sailing for the New World, and the screen's loop. The handlers that can
 * open a menu, a message or the Colonizopedia wait for the player: they are not checked against
 * the originals (LIFTED_FAR_UNCHECKED).
 *
 * The places on the screen (x, y, width, height):
 *   market (the goods) 0, 179, 305, 21      ships in port from 146, 5 (holds 147, 165, 72, 12)
 *   docks' units 224, 120, 96, 59           ships bound for the New World from 73, expected from 2
 *   buttons 281, 89, 37, 32 (11 apart)      exit: europe_screen_area_at_mouse's area 11 */
#include "europe_screen.h"

static int mouse_in(int16_t x, int16_t y, int16_t width, int16_t height)
{
    return call_far_function(mouse_in_rectangle, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height) != 0;
}

static int16_t nth_ship(int16_t n) { return (int16_t)call_far_function(europe_nth_ship, 1, (uint16_t)n); }
static int16_t selected_ship(void) { return nth_ship((int16_t)data_word(EUROPE_SCREEN_SELECTED_SHIP)); }
static int16_t nth_dock_unit(int16_t n) { return (int16_t)call_far_function(europe_nth_dock_unit, 1, (uint16_t)n); }
static int boycotted(int16_t cargo) { return call_far_function(european_market_boycotted, 1, (uint16_t)cargo) != 0; }
/* Boycotted goods: the offer to pay the arrears; whether the goods may be traded now. */
static int tradable(int16_t cargo)
{
    return !boycotted(cargo) || call_far_function(europe_offer_lift_boycott, 1, (uint16_t)cargo) != 0;
}
static uint16_t shift_state(void) { return call_far_function(keyboard_shift_state, 0); }
static int is_ship_type(uint8_t type) { return type >= CARAVEL && type <= MAN_O_WAR; }
/* A ship that cannot leave: under repair (damaged artillery can, if one were here). */
static int under_repair(int16_t unit)
{
    return (unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_DAMAGED) && unit_byte(unit, UNIT_TYPE) != ARTILLERY;
}
static void show_unit_in_pedia(int16_t unit)
{
    call_far_function(pedia_show_unit, 1, unit_byte(unit, UNIT_TYPE));
    call_far_function(europe_screen_reload, 0);
}
static void redraw(void) { call_far_function(europe_screen_redraw, 0); }
static uint8_t market_cargo(void) { return data_byte(EUROPE_SCREEN_SELECTED_GOODS); }

static FarPointer load_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    return far_pointer(DX, AX);
}
static void free_message(FarPointer message)
{
    if (message.segment | message.offset)
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
}
static void add_icon(FarPointer message, uint16_t icon)
{
    FarPointer icons = data_far_pointer(ICON_SPRITES);
    call_far_function(message_add_icon, 8, message.offset, message.segment, icons.offset, icons.segment, icon, 0, 0, 0);
}

/* The rectangle of the n-th ship of a row (europe_ship_slot_position: the ships in port at x 146,
 * those at sea in their boxes): rect gets x, y, width, height. */
static void ship_slot(int16_t n, int16_t x, int16_t y, int16_t kind, uint16_t rect)
{
    call_far_function(europe_ship_slot_position, 9, (uint16_t)n, (uint16_t)x, (uint16_t)y, (uint16_t)kind,
                      (uint16_t)(rect + 8), rect, (uint16_t)(rect + 2), (uint16_t)(rect + 4), (uint16_t)(rect + 6));
}
static int mouse_in_slot(uint16_t rect)
{
    return mouse_in((int16_t)data_word(rect), (int16_t)data_word((uint16_t)(rect + 2)),
                    (int16_t)data_word((uint16_t)(rect + 4)), (int16_t)data_word((uint16_t)(rect + 6)));
}

/* ---- sailing, the ship's menu ---- */

/* The n-th ship in port asked whether to sail (SAILAWAY, with its passengers' and cargo's icons):
 * yes, it sails for the New World (the focus leaves a panel left empty; the screen closes when no
 * other ship that can sail is left). */
LIFTED_FAR_UNCHECKED(europe_ship_set_sail) /* void (int n) */
{
    int16_t ship = nth_ship((int16_t)arg_far(0));
    uint8_t orders = unit_byte(ship, UNIT_ORDERS);
    set_unit_byte(ship, UNIT_ORDERS, ORDERS_NONE);
    call_far_function(ship_lift_with_passengers, 1, (uint16_t)ship);
    set_data_word(MESSAGE_ADVISOR, 0);
    FarPointer message = load_message(SAIL_AWAY_SECTION);
    if (message.segment | message.offset) {
        call_far_function(unit_stack_sort, 2, (uint16_t)ship, 0);
        AX = (uint16_t)ship;
        for (int16_t unit = (int16_t)call_far_function(unit_first_on_tile, 0); unit >= 0;
             unit = europe_next_unit(unit)) {
            AX = (uint16_t)unit;
            add_icon(message, call_far_function(unit_icon, 0));
        }
        for (int16_t hold = 0; hold < unit_byte(ship, UNIT_CARGO_COUNT); hold++)
            add_icon(message, (uint16_t)(call_far_function(unit_cargo_type, 2, (uint16_t)ship, (uint16_t)hold) + 0x17));
        uint16_t place = (uint16_t)europe_position();
        call_far_function(unit_stack_move_to, 3, (uint16_t)ship, place, place);
        if (call_far_function(message_run, 2, message.offset, message.segment) == 1) {
            call_far_function(unit_sail_from_europe, 1, (uint16_t)ship);
            if (data_word(EUROPE_SCREEN_FOCUS) == EUROPE_FOCUS_DOCKS) {
                if ((int16_t)data_word(EUROPE_SHIP_COUNT) <= 1)
                    set_data_word(EUROPE_SCREEN_FOCUS, EUROPE_FOCUS_MARKET);
            } else if (data_word(EUROPE_SCREEN_FOCUS) == EUROPE_FOCUS_DOCK_UNITS) {
                call_far_function(europe_count_dock_units, 0);
                if (data_word(EUROPE_DOCK_UNIT_COUNT) == 0)
                    set_data_word(EUROPE_SCREEN_FOCUS, EUROPE_FOCUS_MARKET);
            }
            if ((int16_t)(data_word(EUROPE_SHIP_COUNT) - data_word(EUROPE_DAMAGED_SHIP_COUNT)) <= 1)
                set_data_word(EUROPE_SCREEN_RUNNING, 0);
            orders = 0;
        }
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    set_unit_byte(ship, UNIT_ORDERS, orders);
    free_message(message);
    call_far_function(europe_screen_draw, 0);
    return_nothing();
}

/* A ship in port's menu (EUROPESHIPCLICK, its options EUROPESHIPOPTIONS): to the front, sail for
 * the New World (not under repair, not when `no_sailing`), unload (sell) all its cargo (the
 * boycotted goods stay: SOMEBOYCOTT says so), no changes. */
LIFTED_FAR_UNCHECKED(europe_screen_ship_options) /* void (int ship, int no_sailing) */
{
    int16_t ship = (int16_t)arg_far(0);
    uint16_t no_sailing = arg_far(1);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    call_far_function(message_set_table_string, 2, 0,
                      data_word((uint16_t)(UNIT_TYPES + unit_byte(ship, UNIT_TYPE) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
    set_data_byte(text, 0);
    call_far_function(message_set_string, 3, 1, text, SS);
    FarPointer message = load_message(EUROPE_SHIP_CLICK_SECTION);
    if (message.segment | message.offset) {
        set_far_byte(message, 0xa, (uint8_t)(far_byte(message, 0xa) | 3));
        uint16_t failed = call_far_function(text_file_open_section, 2, GAME_TEXT_FILE, EUROPE_SHIP_OPTIONS_SECTION);
        if (!failed) {
            add_icon(message, (uint16_t)ship);
            for (int16_t line = 1; line <= 4; line++) {
                uint16_t read = call_far_function(text_file_read_line, 1, text);
                call_far_function(message_expand_text, 2, read, text);
                int shown = 1;
                if (line == 2)
                    shown = !no_sailing && !(unit_byte(ship, UNIT_STATUS) & UNIT_STATUS_DAMAGED);
                else if (line == 3)
                    shown = unit_byte(ship, UNIT_CARGO_COUNT) != 0 && !no_sailing;
                if (shown)
                    call_far_function(message_add_element, 5, message.offset, message.segment, text, SS, (uint16_t)line);
            }
            int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
            call_far_function_popping(memory_free, 2, message.offset, message.segment);
            message = far_pointer(0, 0);
            if (choice == 1) {
                call_far_function(unit_bring_to_front, 1, (uint16_t)ship);
                set_data_word(EUROPE_SCREEN_SHIP_CURSOR, 0);
                set_data_word(EUROPE_SCREEN_SELECTED_SHIP, 0);
            } else if (choice == 2) {
                call_far_function(europe_ship_set_sail, 1, data_word(EUROPE_SCREEN_SELECTED_SHIP));
            } else if (choice == 3) {
                /* from the last hold: each sold, unless boycotted (the last one looked at decides
                 * the message) */
                int some_boycotted = 0;
                for (int16_t hold = (int16_t)(unit_byte(ship, UNIT_CARGO_COUNT) - 1); hold >= 0; hold--) {
                    some_boycotted = 0;
                    int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)ship, (uint16_t)hold);
                    if (boycotted(cargo)) {
                        some_boycotted = 1;
                        continue;
                    }
                    if (call_far_function(europe_sell_goods, 3, (uint16_t)ship, (uint16_t)cargo, 0))
                        break;
                }
                if (some_boycotted)
                    call_far_function(message_show_with_advisor, 2, SOME_BOYCOTT_SECTION, 2);
            }
        }
    }
    redraw();
    free_message(message);
    SP = saved;
    return_nothing();
}

/* ---- the clicks ---- */

/* The ships in port: goods dropped on one (from another ship's hold: moved, a part with Shift;
 * from the market: bought); a click opens its menu (the right button: the Colonizopedia); a press
 * selects it and, held, picks it up (not one under repair). */
LIFTED_FAR_UNCHECKED(europe_screen_click_ship) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t rect = stack_reserve(10);
    int16_t found = -1;
    for (int16_t n = 0; found < 0 && n < (int16_t)data_word(EUROPE_SHIP_COUNT); n++) {
        ship_slot(n, 0x92, 5, 2, rect);
        if (mouse_in_slot(rect))
            found = n;
    }
    if (found < 0) {
    } else if (data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED)) {
            if (data_word(EUROPE_DRAG_FROM_MARKET) == 0) {
                int16_t from = selected_ship();
                int16_t to = nth_ship(found);
                uint16_t shift = shift_state();
                call_far_function(europe_screen_transfer_goods_amount, 4, (uint16_t)from, (uint16_t)to,
                                  data_word(EUROPE_DRAGGED_HOLD), shift);
            } else {
                int16_t to = nth_ship(found);
                if (tradable((int16_t)data_word(EUROPE_DRAGGED_CARGO))) {
                    uint16_t shift = shift_state();
                    call_far_function(europe_buy_goods, 4, (uint16_t)to, data_word(EUROPE_DRAGGED_CARGO), 1, shift);
                }
            }
        }
    } else if (data_word(MOUSE_RELEASED) && !data_word(MOUSE_RIGHT_PRESS)) {
        call_far_function(europe_screen_ship_options, 2, (uint16_t)nth_ship(found), 0);
    } else if (data_word(MOUSE_RELEASED) && data_word(EUROPE_SHIP_COUNT)) {
        show_unit_in_pedia(nth_ship(found));
    } else if (data_word(EUROPE_SCREEN_MOUSE_AREA) != EUROPE_AREA_DRAGGED_SHIP && data_word(MOUSE_ACTIVE)) {
        if (data_word(MOUSE_PRESSED))
            set_data_word(EUROPE_PRESSED_SHIP, data_word(EUROPE_SCREEN_SELECTED_SHIP));
        set_data_word(EUROPE_SCREEN_FOCUS, EUROPE_FOCUS_DOCKS);
        if (data_word(EUROPE_SCREEN_SELECTED_SHIP) != (uint16_t)found || data_word(EUROPE_SCREEN_SHIP_CURSOR) != (uint16_t)found) {
            set_data_word(EUROPE_SCREEN_SHIP_CURSOR, (uint16_t)found);
            set_data_word(EUROPE_SCREEN_SELECTED_SHIP, (uint16_t)found);
            redraw();
        }
        if (!under_repair(nth_ship(found)))
            call_far_function(europe_screen_drag_ship, 2, (uint16_t)selected_ship(), 0x1a);
    }
    SP = saved;
    return_nothing();
}

/* The selected ship's holds: goods from the market dropped there are bought (a part with Shift);
 * a press picks up the goods of the hold under the mouse (the right button: the Colonizopedia). */
LIFTED_FAR_UNCHECKED(europe_screen_click_ship_cargo) /* void (void) */
{
    if (data_word(EUROPE_SHIP_COUNT) == 0) {
        return_nothing();
        return;
    }
    int16_t hold = (int16_t)((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0x93), 0, 0x47) / 12);
    int16_t ship = selected_ship();
    int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)ship, (uint16_t)hold);
    if (data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED) && data_word(EUROPE_DRAG_FROM_MARKET) == 1 &&
            tradable((int16_t)data_word(EUROPE_DRAGGED_CARGO))) {
            uint16_t shift = shift_state();
            call_far_function(europe_buy_goods, 4, (uint16_t)ship, data_word(EUROPE_DRAGGED_CARGO), 1, shift);
        }
    } else if (data_word(MOUSE_RIGHT_PRESS)) {
        if (data_word(MOUSE_RELEASED) && cargo >= 0) {
            call_far_function(pedia_show_cargo, 1, (uint16_t)cargo);
            call_far_function(europe_screen_reload, 0);
        }
    } else if (data_word(MOUSE_PRESSED) && cargo >= 0) {
        set_data_word(EUROPE_DRAG_FROM_MARKET, 0);
        set_data_word(EUROPE_DRAGGED_CARGO, (uint8_t)cargo);
        set_data_word(EUROPE_DRAGGED_HOLD, (uint8_t)hold);
        uint8_t amount = (uint8_t)call_far_function(unit_cargo_amount, 2, (uint16_t)ship, (uint16_t)hold);
        set_data_word(EUROPE_DRAGGED_AMOUNT, amount);
        uint16_t price = call_far_function(european_market_sell_price, 1, (uint16_t)cargo);
        call_far_function(europe_screen_status_trade, 4, (uint16_t)cargo, price, 0, amount);
        call_far_function(europe_screen_drag_goods, 2, (uint16_t)cargo, data_word(EUROPE_DRAGGED_AMOUNT));
    }
    return_nothing();
}

/* The port: the holds (at the press: under the mouse) or the ships. */
LIFTED_FAR_UNCHECKED(europe_screen_click_port) /* void (void) */
{
    uint8_t on_holds = mouse_in(0x93, 0xa5, 0x48, 0xc) ? 1 : 0;
    if (data_word(MOUSE_PRESSED) || data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DRAGGED_GOODS)
        set_data_word(EUROPE_PORT_PRESS, on_holds);
    if (data_word(EUROPE_PORT_PRESS) == 0)
        call_far_function(europe_screen_click_ship, 0);
    else if (data_word(EUROPE_PORT_PRESS) == 1 && on_holds == data_word(EUROPE_PORT_PRESS))
        call_far_function(europe_screen_click_ship_cargo, 0);
    return_nothing();
}

/* The ships at sea (`area`: the box bound for the New World or the expected one). A ship of the
 * port dropped there sails; a ship at sea dragged to the other box turns back (with the units of
 * the docks it has room for, up to the next ship of its place); a press on a ship at sea picks it
 * up (the right button: the Colonizopedia). */
LIFTED_FAR_UNCHECKED(europe_screen_click_ships_at_sea) /* void (int area) */
{
    int16_t area = (int16_t)arg_far(0);
    int16_t nation = europe_nation();
    uint16_t mouse_area = data_word(EUROPE_SCREEN_MOUSE_AREA);
    if (mouse_area == EUROPE_AREA_DRAGGED_SHIP) {
        if (data_word(MOUSE_RELEASED))
            call_far_function(europe_ship_set_sail, 1, data_word(EUROPE_SCREEN_SELECTED_SHIP));
        return_nothing();
        return;
    }
    if (mouse_area == EUROPE_AREA_DRAGGED_SHIP_AT_SEA && data_word(MOUSE_RELEASED)) {
        int16_t unit = (int16_t)data_word(EUROPE_SCREEN_DRAGGED_UNIT);
        set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
        if (area != (int16_t)data_word(EUROPE_SCREEN_DRAG_SOURCE)) {
            uint8_t type = unit_byte(unit, UNIT_TYPE);
            uint16_t room = (uint16_t)(unit_type_byte(type, UNIT_TYPE_CARGO) - unit_byte(unit, UNIT_CARGO_COUNT));
            while (unit >= 0) {
                int16_t next = (int16_t)data_word((uint16_t)(unit_record(unit) + UNIT_NEXT_ON_TILE));
                if (unit == (int16_t)data_word(EUROPE_SCREEN_DRAGGED_UNIT)) {
                    call_far_function(unit_move_to, 3, (uint16_t)unit, (uint16_t)ASIDE_LIFTED, (uint16_t)ASIDE_LIFTED);
                } else {
                    type = unit_byte(unit, UNIT_TYPE);
                    if (is_ship_type(type))
                        break;
                    uint8_t size = unit_type_byte(type, UNIT_TYPE_TRANSPORT_SIZE);
                    if (size <= (uint8_t)room) {
                        call_far_function(unit_move_to, 3, (uint16_t)unit, (uint16_t)ASIDE_LIFTED, (uint16_t)ASIDE_LIFTED);
                        room = (uint16_t)(room - unit_type_byte(unit_byte(unit, UNIT_TYPE), UNIT_TYPE_TRANSPORT_SIZE));
                    }
                }
                unit = next;
            }
            uint16_t place = (uint16_t)(area == EUROPE_AREA_OUTBOUND ? nation - 0x18 : nation - 0xc);
            call_far_function(unit_stack_move_to, 3, data_word(EUROPE_SCREEN_DRAGGED_UNIT), place, place);
        }
        call_far_function(europe_screen_draw, 0);
        return_nothing();
        return;
    }
    /* the two places of the box's ships (x = y = nation + these) and where it is drawn */
    int16_t places[2], x, drag;
    if (mouse_area == EUROPE_AREA_OUTBOUND) {
        places[0] = -0x1c, places[1] = -0x18, x = 0x49, drag = 10;
    } else if (mouse_area == EUROPE_AREA_INBOUND) {
        places[0] = -0x10, places[1] = -0xc, x = 2, drag = 9;
    } else {
        return_nothing();
        return;
    }
    int16_t count = 0;
    for (int k = 0; k < 2; k++) {
        AX = DX = (uint16_t)(places[k] + europe_nation());
        for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0; unit = europe_next_unit(unit))
            count++;
    }
    if (count > 0x19)
        count = 0x19;
    if (count == 0) {
        set_data_word(EUROPE_SCREEN_MOUSE_AREA, EUROPE_AREA_NONE);
        return_nothing();
        return;
    }
    uint16_t saved = SP;
    uint16_t rect = stack_reserve(10);
    int16_t found = -1, n = 0;
    for (int k = 0; k < 2; k++) {
        AX = DX = (uint16_t)(places[k] + europe_nation());
        for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0 && found < 0;
             unit = europe_next_unit(unit)) {
            ship_slot(n, x, 0xd, 1, rect);
            if (mouse_in_slot(rect))
                found = unit;
            n++;
        }
    }
    SP = saved;
    if (data_word(MOUSE_RIGHT_PRESS)) {
        if (data_word(MOUSE_RELEASED) && found >= 0)
            show_unit_in_pedia(found);
    } else if (!is_ship_type(unit_byte(found, UNIT_TYPE)) || under_repair(found)) {
        set_data_word(EUROPE_SCREEN_MOUSE_AREA, EUROPE_AREA_NONE);
    } else if (data_word(MOUSE_ACTIVE)) {
        set_data_word(EUROPE_SCREEN_DRAG_SOURCE, data_word(EUROPE_SCREEN_MOUSE_AREA));
        set_data_word(EUROPE_SCREEN_DRAGGED_UNIT, (uint16_t)found);
        call_far_function(europe_screen_drag_ship_at_sea, 2, (uint16_t)found, (uint16_t)drag);
    }
    return_nothing();
}

/* The market: goods dragged from a hold are sold there (a part with Shift); the goods under the
 * mouse are described while it hovers; a press selects them and picks up 100 (bought when
 * dropped; boycotted goods: the offer to pay the arrears); the right button: the Colonizopedia. */
LIFTED_FAR_UNCHECKED(europe_screen_click_market) /* void (void) */
{
    if (data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED) && data_word(EUROPE_DRAG_FROM_MARKET) == 0 &&
            tradable((int16_t)data_word(EUROPE_DRAGGED_CARGO))) {
            int16_t ship = selected_ship();
            uint16_t shift = shift_state();
            call_far_function(europe_sell_goods, 3, (uint16_t)ship, data_word(EUROPE_DRAGGED_CARGO), shift);
        }
        return_nothing();
        return;
    }
    int16_t cargo = (int16_t)((int16_t)call_far_function(clamp, 3, data_word(MOUSE_X), 0, 0x131) / 0x13);
    if (cargo >= CARGO_COUNT) {
    } else if (!data_word(MOUSE_ACTIVE)) {
        set_data_byte(EUROPE_MARKET_HOVERED, 1);
        if (data_byte(EUROPE_MARKET_DESCRIBED) != (uint8_t)cargo) {
            set_data_byte(EUROPE_MARKET_DESCRIBED, (uint8_t)cargo);
            call_near_function(europe_screen_draw_market, 1, 0);
            call_far_function(europe_screen_describe_goods, 1, (uint16_t)cargo);
            show_rectangle(0, 0xb3, 0x131, 0x15);
        }
    } else {
        if (data_word(EUROPE_SCREEN_FOCUS) != EUROPE_FOCUS_MARKET || market_cargo() != (uint8_t)cargo) {
            set_data_word(EUROPE_SCREEN_FOCUS, EUROPE_FOCUS_MARKET);
            set_data_byte(EUROPE_SCREEN_SELECTED_GOODS, (uint8_t)cargo);
            redraw();
        }
        if (data_word(MOUSE_RIGHT_PRESS)) {
            if (data_word(MOUSE_RELEASED)) {
                call_far_function(pedia_show_cargo, 1, (uint16_t)cargo);
                call_far_function(europe_screen_reload, 0);
            }
        } else if (data_word(MOUSE_RELEASED) && boycotted(cargo)) {
            call_far_function(europe_offer_lift_boycott, 1, (uint16_t)cargo);
        } else if (!boycotted(cargo) &&
                   call_far_function(europe_buy_goods, 4, (uint16_t)selected_ship(), (uint16_t)cargo, 0, 0) == 0) {
            set_data_word(EUROPE_DRAG_FROM_MARKET, 1);
            set_data_word(EUROPE_DRAGGED_CARGO, (uint8_t)cargo);
            set_data_word(EUROPE_DRAGGED_AMOUNT, 100);
            uint16_t price = call_far_function(european_market_buy_price, 1, (uint16_t)cargo);
            call_far_function(europe_screen_status_trade, 4, (uint16_t)cargo, price, 1, 100);
            call_far_function(europe_screen_drag_goods, 2, (uint16_t)cargo, data_word(EUROPE_DRAGGED_AMOUNT));
        }
    }
    return_nothing();
}

/* The status line: the selected unit on the docks ("English Expert Farmer (Farmer)"). */
LIFTED_FAR(europe_screen_describe_dock_unit) /* void (void) */
{
    int16_t unit = nth_dock_unit((int16_t)data_word(EUROPE_DOCK_SCROLL));
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(NATIONALITY_NAMES + 2 * europe_nation())));
    call_far_function(status_append_table_string, 1,
                      data_word((uint16_t)(UNIT_TYPES + unit_byte(unit, UNIT_TYPE) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
    if ((int16_t)call_far_function(unit_job, 1, (uint16_t)unit) >= 0 && unit_byte(unit, UNIT_SPECIALTY) != NO_SPECIALTY) {
        call_far_function(status_append, 2, EUROPE_ARM_OPEN_PARENTHESIS, DS);
        int8_t specialty = (int8_t)unit_byte(unit, UNIT_SPECIALTY);
        call_far_function(status_append_table_string, 1, data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_NAME)));
        call_far_function(status_append, 2, EUROPE_ARM_CLOSE_PARENTHESIS, DS);
    }
    call_far_function(europe_screen_status_show, 3, 1, data_word(MOUSE_PREVIOUS_BUTTONS) ? 0 : 0x78, 0);
    return_nothing();
}

/* The menu of the unit selected on the docks (EUROPEARM, its options ARMOPTIONS, the prices of 50
 * muskets, 100 tools and 50 horses in the title): board the next ship or not, to the front, arm
 * (a colonist or a scout; muskets sold back), equip with tools (sold back), with horses (sold
 * back), bless as a missionary, cancel the missionary, no changes. Lines that cost more than the
 * treasury are disabled; boycotted goods are not offered. */
enum {
    ARM_DONT_BOARD = 1, ARM_BOARD, ARM_TO_FRONT, ARM_BUY_MUSKETS, ARM_SELL_MUSKETS, ARM_BUY_TOOLS,
    ARM_SELL_TOOLS, ARM_BUY_HORSES, ARM_SELL_HORSES, ARM_BLESS, ARM_UNBLESS, ARM_NO_CHANGES
};

static int32_t nation_gold_value(void)
{
    uint16_t record = europe_nation_record();
    return (int32_t)((uint32_t)data_word((uint16_t)(record + EUROPEAN_NATION_GOLD + 2)) << 16 |
                     data_word((uint16_t)(record + EUROPEAN_NATION_GOLD)));
}
static void set_nation_gold_value(int32_t gold)
{
    uint16_t record = europe_nation_record();
    set_data_word((uint16_t)(record + EUROPEAN_NATION_GOLD), (uint16_t)gold);
    set_data_word((uint16_t)(record + EUROPEAN_NATION_GOLD + 2), (uint16_t)((uint32_t)gold >> 16));
}

static void set_number(uint16_t slot, int16_t value)
{
    call_far_function(message_set_number, 3, slot, (uint16_t)value, (uint16_t)(value < 0 ? 0xffff : 0));
}

LIFTED_FAR_UNCHECKED(europe_screen_dock_unit_options) /* void (void) */
{
    FarPointer message = far_pointer(0, 0);
    int16_t unit = nth_dock_unit((int16_t)data_word(EUROPE_DOCK_SCROLL));
    if (unit < 0) {
        return_nothing();
        return;
    }
    int16_t buy_muskets = (int16_t)(call_far_function(european_market_buy_price, 1, MUSKETS) * 50);
    int16_t buy_tools = (int16_t)(call_far_function(european_market_buy_price, 1, TOOLS) * 100);
    int16_t buy_horses = (int16_t)(call_far_function(european_market_buy_price, 1, HORSES) * 50);
    int16_t sell_muskets = (int16_t)(call_far_function(european_market_sell_price, 1, MUSKETS) * 50);
    int16_t sell_tools = (int16_t)(call_far_function(european_market_sell_price, 1, TOOLS) * 100);
    int16_t sell_horses = (int16_t)(call_far_function(european_market_sell_price, 1, HORSES) * 50);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    message = load_message(EUROPE_ARM_SECTION);
    if (message.segment | message.offset) {
        uint8_t type = unit_byte(unit, UNIT_TYPE);
        set_number(0, type == SOLDIER || type == DRAGOON ? sell_muskets : buy_muskets);
        type = unit_byte(unit, UNIT_TYPE);
        set_number(1, type == PIONEER ? sell_tools : buy_tools);
        type = unit_byte(unit, UNIT_TYPE);
        set_number(2, type == SCOUT || type == DRAGOON ? sell_horses : buy_horses);
        set_far_byte(message, 0xa, (uint8_t)(far_byte(message, 0xa) | 3));
        if (call_far_function(text_file_open_section, 2, GAME_TEXT_FILE, ARM_OPTIONS_SECTION) == 0) {
            add_icon(message, (uint16_t)unit);
            for (int16_t line = 1; line <= 12; line++) {
                uint16_t read = call_far_function(text_file_read_line, 1, text);
                call_far_function(message_expand_text, 2, read, text);
                int16_t price = 0;
                int shown = 0, goods = -1;
                uint8_t orders = unit_byte(unit, UNIT_ORDERS), specialty = unit_byte(unit, UNIT_SPECIALTY);
                type = unit_byte(unit, UNIT_TYPE);
                switch (line) {
                case ARM_DONT_BOARD: shown = orders == ORDERS_SENTRY; break;
                case ARM_BOARD: shown = orders != ORDERS_SENTRY; break;
                case ARM_TO_FRONT: shown = (int16_t)data_word(EUROPE_DOCK_SCROLL) > 0; break;
                case ARM_BUY_MUSKETS:
                    shown = (type == COLONIST || type == SCOUT) && specialty != INDIAN_CONVERT;
                    price = buy_muskets;
                    goods = MUSKETS;
                    break;
                case ARM_SELL_MUSKETS: shown = type == SOLDIER || type == DRAGOON; goods = MUSKETS; break;
                case ARM_BUY_TOOLS:
                    shown = type == COLONIST && specialty != INDIAN_CONVERT;
                    if (boycotted(TOOLS))
                        shown = 0;
                    price = buy_tools;
                    break;
                case ARM_SELL_TOOLS: shown = type == PIONEER; goods = TOOLS; break;
                case ARM_BUY_HORSES:
                    shown = (type == COLONIST || type == SOLDIER) && specialty != INDIAN_CONVERT;
                    price = buy_horses;
                    goods = HORSES;
                    break;
                case ARM_SELL_HORSES: shown = type == SCOUT || type == DRAGOON; goods = HORSES; break;
                case ARM_BLESS: shown = type == COLONIST && specialty != INDIAN_CONVERT; break;
                case ARM_UNBLESS: shown = type == MISSIONARY && specialty != JESUIT_MISSIONARY; break;
                case ARM_NO_CHANGES: shown = 1; break;
                }
                if (goods >= 0 && boycotted((int16_t)goods))
                    shown = 0;
                if (shown) {
                    call_far_function(message_add_element, 5, message.offset, message.segment, text, SS, (uint16_t)line);
                    if (price != 0 && nation_gold_value() < (int32_t)price)
                        call_far_function(message_element_set_disabled, 4, message.offset, message.segment,
                                          (uint16_t)line, 1);
                }
            }
            int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
            call_far_function_popping(memory_free, 2, message.offset, message.segment);
            message = far_pointer(0, 0);
            switch (choice) {
            case ARM_DONT_BOARD: set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE); break;
            case ARM_BOARD: set_unit_byte(unit, UNIT_ORDERS, ORDERS_SENTRY); break;
            case ARM_TO_FRONT:
                call_far_function(unit_bring_to_front, 1, (uint16_t)unit);
                set_data_word(EUROPE_DOCK_SCROLL, 0);
                break;
            case ARM_BUY_MUSKETS:
                AX = 0x58;
                call_far_function(sound_command, 0);
                set_unit_byte(unit, UNIT_TYPE, unit_byte(unit, UNIT_TYPE) == SCOUT ? DRAGOON : SOLDIER);
                set_nation_gold_value(nation_gold_value() - buy_muskets);
                call_far_function(european_market_record_purchase, 2, MUSKETS, 50);
                break;
            case ARM_SELL_MUSKETS:
                set_unit_byte(unit, UNIT_TYPE, unit_byte(unit, UNIT_TYPE) == DRAGOON ? SCOUT : COLONIST);
                set_nation_gold_value(nation_gold_value() + sell_muskets);
                call_far_function(european_market_record_sale, 2, MUSKETS, 50);
                break;
            case ARM_BUY_TOOLS:
                set_unit_byte(unit, UNIT_TYPE, PIONEER);
                set_unit_byte(unit, UNIT_TOOLS, 100);
                set_nation_gold_value(nation_gold_value() - buy_tools);
                call_far_function(european_market_record_purchase, 2, TOOLS, 100);
                break;
            case ARM_SELL_TOOLS:
                set_unit_byte(unit, UNIT_TYPE, COLONIST);
                set_nation_gold_value(nation_gold_value() + sell_tools);
                call_far_function(european_market_record_sale, 2, TOOLS, 100);
                break;
            case ARM_BUY_HORSES:
                set_unit_byte(unit, UNIT_TYPE, unit_byte(unit, UNIT_TYPE) == SOLDIER ? DRAGOON : SCOUT);
                AX = 0x5c;
                call_far_function(sound_command, 0);
                call_far_function(european_market_record_purchase, 2, HORSES, 50);
                set_nation_gold_value(nation_gold_value() - buy_horses);
                break;
            case ARM_SELL_HORSES:
                set_unit_byte(unit, UNIT_TYPE, unit_byte(unit, UNIT_TYPE) == DRAGOON ? SOLDIER : COLONIST);
                set_nation_gold_value(nation_gold_value() + sell_horses);
                call_far_function(european_market_record_sale, 2, HORSES, 50);
                break;
            case ARM_BLESS:
                set_unit_byte(unit, UNIT_TYPE, MISSIONARY);
                AX = 0x8024;
                call_far_function(sound_command, 0);
                break;
            case ARM_UNBLESS: set_unit_byte(unit, UNIT_TYPE, COLONIST); break;
            }
        }
    }
    free_message(message);
    SP = saved;
    return_nothing();
}

/* The units on the docks: goods dragged from a hold are sold (a part with Shift); a press selects
 * the unit under the mouse (described on the status line); released on the docks, its menu (the
 * right button: the Colonizopedia). */
LIFTED_FAR_UNCHECKED(europe_screen_click_dock_units) /* void (void) */
{
    if (data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED) && data_word(EUROPE_DRAG_FROM_MARKET) == 0 &&
            tradable((int16_t)data_word(EUROPE_DRAGGED_CARGO))) {
            int16_t ship = selected_ship();
            uint16_t shift = shift_state();
            call_far_function(europe_sell_goods, 3, (uint16_t)ship, data_word(EUROPE_DRAGGED_CARGO), shift);
        }
        return_nothing();
        return;
    }
    uint16_t saved = SP;
    uint16_t rect = stack_reserve(10);
    int16_t found = -1;
    for (int16_t n = 0; found < 0 && n < (int16_t)data_word(EUROPE_DOCK_UNIT_COUNT); n++) {
        call_far_function(europe_dock_unit_slot_position, 7, (uint16_t)n, 0xe9, (uint16_t)(rect + 8), rect,
                          (uint16_t)(rect + 2), (uint16_t)(rect + 4), (uint16_t)(rect + 6));
        if (mouse_in_slot(rect))
            found = n;
    }
    SP = saved;
    if (found >= 0 && data_word(MOUSE_ACTIVE)) {
        set_data_word(EUROPE_SCREEN_FOCUS, EUROPE_FOCUS_DOCK_UNITS);
        set_data_word(EUROPE_DOCK_SCROLL, (uint16_t)found);
        if (data_word(MOUSE_PRESSED))
            call_far_function(europe_screen_describe_dock_unit, 0);
        if (data_word(MOUSE_RELEASED) && mouse_in(0xe0, 0x78, 0x60, 0x3b)) {
            if (!data_word(MOUSE_RIGHT_PRESS))
                call_far_function(europe_screen_dock_unit_options, 0);
            else if (data_word(EUROPE_DOCK_UNIT_COUNT))
                show_unit_in_pedia(nth_dock_unit((int16_t)data_word(EUROPE_DOCK_SCROLL)));
        }
        redraw();
    }
    return_nothing();
}

/* The buttons Recruit, Purchase and Train: the one under the mouse highlighted; a click on it. */
LIFTED_FAR_UNCHECKED(europe_screen_click_buttons) /* void (void) */
{
    uint16_t button = (uint16_t)((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_Y) - 0x59), 0, 0x20) / 0xb);
    if (data_word(MOUSE_ACTIVE)) {
        if (data_word(MOUSE_PRESSED) || data_word(MOUSE_RELEASED) || button != data_word(EUROPE_BUTTON_HIGHLIGHT)) {
            set_data_word(EUROPE_BUTTON_HIGHLIGHT, button);
            call_near_function(europe_screen_draw_buttons, 1, 1);
        }
        if (data_word(MOUSE_RELEASED) && mouse_in(0x119, 0x59, 0x25, 0x20)) {
            switch (data_word(EUROPE_BUTTON_HIGHLIGHT)) {
            case 0: call_far_function(europe_recruit, 2, 0, 0); break;
            case 1: call_far_function(europe_purchase, 0); break;
            case 2: call_far_function(europe_train, 0); break;
            }
        }
    }
    return_nothing();
}

/* The exit: released on it, the screen closes. */
LIFTED_FAR(europe_screen_click_exit) /* void (void) */
{
    if (data_word(EUROPE_SCREEN_MOUSE_AREA) == EUROPE_AREA_EXIT && data_word(MOUSE_RELEASED))
        set_data_word(EUROPE_SCREEN_RUNNING, 0);
    return_nothing();
}

/* The mouse: the area under it at a press (kept while the button is held); while something is
 * dragged, the area it is over if it may be dropped there (goods: the market, the port; a ship in
 * port: the port, the boxes at sea; a ship at sea: the boxes). Without a button, only hovering
 * over the market does something (unless COLONY_REPORT_OPTIONS' first bit is set). */
LIFTED_FAR_UNCHECKED(europe_screen_handle_mouse) /* void (void) */
{
    if (data_word(MOUSE_PRESSED) || !data_word(MOUSE_ACTIVE)) {
        uint16_t found = call_far_function(europe_screen_area_at_mouse, 0);
        set_data_word(EUROPE_SCREEN_MOUSE_AREA, found);
        set_data_word(EUROPE_SCREEN_MOUSE_AREA_COPY, found);
    }
    uint16_t pressed = data_word(EUROPE_SCREEN_MOUSE_AREA);
    int16_t area = (int16_t)pressed;
    if (pressed == EUROPE_AREA_DRAGGED_GOODS || pressed == EUROPE_AREA_DRAGGED_SHIP ||
        pressed == EUROPE_AREA_DRAGGED_SHIP_AT_SEA) {
        area = (int16_t)call_far_function(europe_screen_area_at_mouse, 0);
        int keep;
        switch (area) {
        case EUROPE_AREA_MARKET: keep = pressed == EUROPE_AREA_DRAGGED_GOODS; break;
        case EUROPE_AREA_PORT: keep = pressed == EUROPE_AREA_DRAGGED_GOODS || pressed == EUROPE_AREA_DRAGGED_SHIP; break;
        case EUROPE_AREA_OUTBOUND:
        case EUROPE_AREA_INBOUND:
            keep = pressed == EUROPE_AREA_DRAGGED_SHIP || pressed == EUROPE_AREA_DRAGGED_SHIP_AT_SEA;
            break;
        default: keep = 0; break;
        }
        if (!keep)
            area = EUROPE_AREA_NONE;
    }
    if (!data_word(MOUSE_ACTIVE) && (area != EUROPE_AREA_MARKET || (data_byte(COLONY_REPORT_OPTIONS) & 1))) {
        return_nothing();
        return;
    }
    switch ((uint16_t)area) {
    case EUROPE_AREA_MARKET: call_far_function(europe_screen_click_market, 0); break;
    case EUROPE_AREA_PORT: call_far_function(europe_screen_click_port, 0); break;
    case EUROPE_AREA_OUTBOUND:
    case EUROPE_AREA_INBOUND: call_far_function(europe_screen_click_ships_at_sea, 1, (uint16_t)area); break;
    case EUROPE_AREA_DOCK_UNITS: call_far_function(europe_screen_click_dock_units, 0); break;
    case EUROPE_AREA_BUTTONS: call_far_function(europe_screen_click_buttons, 0); break;
    case EUROPE_AREA_EXIT: call_far_function(europe_screen_click_exit, 0); break;
    }
    return_nothing();
}

/* Goods bought or sold with the keys: the market's selected goods, to or from the selected ship. */
static int trade_key(int buying, uint16_t key)
{
    if (data_word(EUROPE_SHIP_COUNT) == 0) {
        call_far_function(europe_screen_status_cargo, 3, 5, 0x78, 0);   /* no ship in port */
        return 1;
    }
    if (!tradable(market_cargo()))
        return 0;
    if (buying)
        call_far_function(europe_buy_goods, 4, (uint16_t)selected_ship(), market_cargo(), 1,
                          key == '+' || key == 'L');
    else
        call_far_function(europe_sell_goods, 3, (uint16_t)selected_ship(), market_cargo(), key == '_');
    return 1;
}

static uint16_t wrap(int16_t value, uint16_t count)
{
    return call_far_function(wrap_index, 2, (uint16_t)value, count);
}

enum { KEY_F1 = 0x13b, KEY_F2 = 0x13c, KEY_F10 = 0x144, KEY_UP = 0x148, KEY_LEFT = 0x14b, KEY_RIGHT = 0x14d,
       KEY_DOWN = 0x150 };

/* The keys: R (1) recruit, P (2) purchase, T (3) train, Escape or E leave, Tab the next panel, U
 * unload the selected ship, + = L buy (100, a part with + and L), - _ sell (a part with _), F1 the
 * Colonizopedia, F2-F10 the reports; in cheat mode ] and [ change the tax, $ adds 1000 gold. Then
 * the panel with the focus: the arrows move in it; Return, space (and S) the market's boycott
 * offer, the selected ship's menu, the dock unit's menu. */
LIFTED_FAR_UNCHECKED(europe_screen_handle_key) /* void (int key) */
{
    uint16_t key = arg_far(0);
    int nation = europe_nation();
    int redraw_after = 1;
    switch (key) {
    case 'R': case 'r': case '1': call_far_function(europe_recruit, 2, 0, 0); break;
    case 'P': case 'p': case '2': call_far_function(europe_purchase, 0); break;
    case 'T': case 't': case '3': call_far_function(europe_train, 0); break;
    case 0x1b: case 'E': case 'e':
        set_data_word(EUROPE_SCREEN_RUNNING, 0);
        redraw_after = 0;
        break;
    case '\t':
        /* the next panel with something in it */
        for (;;) {
            uint16_t focus = (uint16_t)(data_word(EUROPE_SCREEN_FOCUS) + 1);
            if ((int16_t)focus >= 3)
                focus = 0;
            set_data_word(EUROPE_SCREEN_FOCUS, focus);
            if (focus == EUROPE_FOCUS_DOCKS && data_word(EUROPE_SHIP_COUNT) == 0)
                continue;
            if (focus == EUROPE_FOCUS_DOCK_UNITS && data_word(EUROPE_DOCK_UNIT_COUNT) == 0)
                continue;
            break;
        }
        redraw();
        break;
    case 'U': case 'u':
        if (data_word(EUROPE_SHIP_COUNT)) {
            call_far_function(unit_unload_all_cargo, 2, (uint16_t)selected_ship(), 1);
            redraw();
        }
        break;
    case '-': case '_':
        if (!trade_key(0, key)) {
            return_nothing();
            return;
        }
        break;
    case '+': case '=': case 'L': case 'l':
        if (!trade_key(1, key)) {
            return_nothing();
            return;
        }
        break;
    case KEY_F1:
        switch (data_word(EUROPE_SCREEN_FOCUS)) {
        case EUROPE_FOCUS_MARKET: call_far_function(pedia_show_cargo, 1, market_cargo()); break;
        case EUROPE_FOCUS_DOCKS:
            if (data_word(EUROPE_SHIP_COUNT))
                call_far_function(pedia_show_unit, 1, unit_byte(selected_ship(), UNIT_TYPE));
            break;
        case EUROPE_FOCUS_DOCK_UNITS:
            if (data_word(EUROPE_DOCK_UNIT_COUNT))
                call_far_function(pedia_show_unit, 1,
                                  unit_byte(nth_dock_unit((int16_t)data_word(EUROPE_DOCK_SCROLL)), UNIT_TYPE));
            break;
        }
        call_far_function(europe_screen_reload, 0);
        break;
    default:
        if (key >= KEY_F2 && key <= KEY_F10) {
            static const RecompFn reports[8] = {
                report_religious_advisor, report_continental_congress, report_labor_advisor,
                report_economic_advisor, report_colony_garrisons, report_naval_advisor,
                report_foreign_affairs, report_indian_advisor,
            };
            if (key < KEY_F10)
                call_far_function(reports[key - KEY_F2], 1, (uint16_t)nation);
            else if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE)
                call_far_function(game_end_show_score, 0);
            else
                call_far_function(report_score, 1, 1);
            call_far_function(europe_screen_draw, 0);
        } else {
            redraw_after = 0;
        }
        break;
    }
    if (redraw_after)
        redraw();
    if (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) {
        uint16_t record = europe_nation_record();
        int cheat = 1;
        if (key == ']') {
            set_data_byte((uint16_t)(record + EUROPEAN_NATION_TAX_RATE),
                          (uint8_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_TAX_RATE)) + 1));
        } else if (key == '$') {
            uint32_t gold = (uint32_t)data_word((uint16_t)(record + EUROPEAN_NATION_GOLD + 2)) << 16 |
                            data_word((uint16_t)(record + EUROPEAN_NATION_GOLD));
            gold += 1000;
            set_data_word((uint16_t)(record + EUROPEAN_NATION_GOLD), (uint16_t)gold);
            set_data_word((uint16_t)(record + EUROPEAN_NATION_GOLD + 2), (uint16_t)(gold >> 16));
        } else if (key == '[') {
            set_data_byte((uint16_t)(record + EUROPEAN_NATION_TAX_RATE),
                          (uint8_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_TAX_RATE)) - 1));
        } else {
            cheat = 0;
        }
        if (cheat)
            redraw();
    }
    int select = key == '\r' || key == ' ' || key == 's' || key == 'S';
    switch (data_word(EUROPE_SCREEN_FOCUS)) {
    case EUROPE_FOCUS_MARKET:
        if (key == KEY_UP || key == KEY_LEFT || key == KEY_RIGHT || key == KEY_DOWN) {
            int16_t step = key == KEY_UP || key == KEY_LEFT ? -1 : 1;
            set_data_byte(EUROPE_SCREEN_SELECTED_GOODS, (uint8_t)wrap((int16_t)(market_cargo() + step), CARGO_COUNT));
            redraw();
        } else if ((key == '\r' || key == ' ') && boycotted(market_cargo())) {
            call_far_function(europe_offer_lift_boycott, 1, market_cargo());
        }
        break;
    case EUROPE_FOCUS_DOCKS: {
        /* the ships in port: 4 in the first row, 8 in the second, 13 in the third */
        int16_t cursor = (int16_t)data_word(EUROPE_SCREEN_SHIP_CURSOR);
        if (key == KEY_UP || key == KEY_DOWN || key == KEY_LEFT || key == KEY_RIGHT) {
            if (key == KEY_UP) {
                if (cursor < 4)
                    cursor = (int16_t)(cursor + 4);
                else if (cursor < 0xc)
                    cursor = (int16_t)(cursor + 8);
                else if (cursor < 0x19)
                    cursor = (int16_t)(cursor - 0xc);
                else
                    cursor = 0;
            } else if (key == KEY_DOWN) {
                if (cursor >= 0xc)
                    cursor = (int16_t)(cursor - 8);
                else if (cursor >= 8)
                    cursor = 3;
                else if (cursor >= 4)
                    cursor = (int16_t)(cursor - 4);
                else
                    cursor = (int16_t)(cursor + 0xc);
            } else {
                cursor = (int16_t)(cursor + (key == KEY_LEFT ? -1 : 1));
            }
            set_data_word(EUROPE_SCREEN_SHIP_CURSOR, (uint16_t)cursor);
            uint16_t wrapped = wrap((int16_t)data_word(EUROPE_SCREEN_SHIP_CURSOR), data_word(EUROPE_SHIP_COUNT));
            set_data_word(EUROPE_SCREEN_SHIP_CURSOR, wrapped);
            set_data_word(EUROPE_SCREEN_SELECTED_SHIP, wrapped);
            redraw();
        } else if (select) {
            int open = data_word(EUROPE_SCREEN_SHIP_CURSOR) == data_word(EUROPE_SCREEN_SELECTED_SHIP) || key != '\r';
            if (data_word(EUROPE_SCREEN_SHIP_CURSOR) != data_word(EUROPE_SCREEN_SELECTED_SHIP)) {
                set_data_word(EUROPE_SCREEN_SELECTED_SHIP, data_word(EUROPE_SCREEN_SHIP_CURSOR));
                redraw();
            }
            if (open && !under_repair(selected_ship()))
                call_far_function(europe_screen_ship_options, 2, (uint16_t)selected_ship(), 0);
        }
        break;
    }
    case EUROPE_FOCUS_DOCK_UNITS: {
        /* the docks' units: rows of 3 */
        int16_t scroll = (int16_t)data_word(EUROPE_DOCK_SCROLL);
        int moved = 1;
        if (key == KEY_UP) {
            if (scroll >= 6)
                scroll = 2;
            else if (scroll < 3)
                scroll = (int16_t)(scroll + 3);
            else
                scroll = (int16_t)(scroll - 3);
        } else if (key == KEY_DOWN) {
            if (scroll < 3)
                scroll = (int16_t)(scroll + 3);
            else if (scroll < 6)
                scroll = (int16_t)(scroll - 3);
            else
                scroll = 0;
        } else if (key == KEY_LEFT || key == KEY_RIGHT) {
            scroll = (int16_t)(scroll + (key == KEY_LEFT ? -1 : 1));
        } else {
            moved = 0;
            if (select)
                call_far_function(europe_screen_dock_unit_options, 0);
        }
        if (moved) {
            set_data_word(EUROPE_DOCK_SCROLL, (uint16_t)scroll);
            set_data_word(EUROPE_DOCK_SCROLL, wrap((int16_t)data_word(EUROPE_DOCK_SCROLL), data_word(EUROPE_DOCK_UNIT_COUNT)));
        }
        redraw();
        break;
    }
    }
    return_nothing();
}

/* Once per frame: the mouse handled; the market drawn again once the mouse stops hovering over
 * it (and its description forgotten). */
LIFTED_NEAR_UNCHECKED(europe_screen_update) /* void (void) */
{
    uint8_t hovered = data_byte(EUROPE_MARKET_HOVERED);
    set_data_byte(EUROPE_MARKET_HOVERED, 0);
    call_far_function(europe_screen_handle_mouse, 0);
    if (!data_byte(EUROPE_MARKET_HOVERED) && hovered)
        call_near_function(europe_screen_draw_market, 1, 1);
    if (!data_byte(EUROPE_MARKET_HOVERED))
        set_data_byte(EUROPE_MARKET_DESCRIBED, 0xfe);
    return_nothing();
}

static int32_t clock_now(void)
{
    call_far_function(clock_ticks, 0);
    return (int32_t)((uint32_t)DX << 16 | AX);
}
static void set_data_long(uint16_t where, int32_t value)
{
    set_data_word(where, (uint16_t)value);
    set_data_word((uint16_t)(where + 2), (uint16_t)((uint32_t)value >> 16));
}
static int32_t data_long_value(uint16_t where)
{
    return (int32_t)((uint32_t)data_word((uint16_t)(where + 2)) << 16 | data_word(where));
}

/* The Europe screen of a nation, until it is left (Escape, E, the exit, the last ship that can
 * sail leaving). `unit` (not -1): the unit that just arrived, on the status line ("English Caravel
 * in London"). The first time (with the tutorial's hints), TUTORIAL17. In the demonstration mode
 * (QUIT_REQUESTED's byte) it is shown ten seconds or until a key or click, then the game saved.
 * The panel with the focus blinks every 20 ticks. */
LIFTED_FAR_UNCHECKED(europe_screen_run) /* void (int nation, int unit) */
{
    call_far_function(map_view_save_for_nation, 0);
    call_far_function(european_nation_select, 1, arg_far(0));
    call_far_function(status_hide, 1, 0);
    call_far_function(status_set_area, 4, 0, 0, 0x140, 7);
    set_data_word(EUROPE_SCREEN_OPEN, 1);
    call_far_function(europe_load_picture, 0);
    call_far_function(europe_screen_draw, 0);
    set_data_long(EUROPE_SCREEN_BLINK_TIME, clock_now() + 20);
    call_far_function(mouse_reset_events, 0);
    set_data_word(EUROPE_SCREEN_RUNNING, 1);
    int16_t unit = (int16_t)arg_far(1);
    if (unit >= 0) {
        set_arg_far(0, (uint16_t)unit);
        call_far_function(status_hide, 1, 0);
        call_far_function(status_append_table_string, 1,
                          data_word((uint16_t)(NATIONALITY_NAMES + 2 * (unit_byte(unit, UNIT_NATION) & 0xf))));
        call_far_function(status_append_table_string, 1,
                          data_word((uint16_t)(UNIT_TYPES + unit_byte(unit, UNIT_TYPE) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        call_far_function(status_append_table_string, 1, data_word(LABEL_IN));
        call_far_function(status_append_table_string, 1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
        call_far_function(europe_screen_status_show, 3, 1, 0x78, 0);
    }
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) && !(data_byte(HEADER_TUTORIAL_SHOWN) & TUTORIAL_EUROPE)) {
        call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
        call_far_function(message_set_country_name, 3, 1, 0, (uint16_t)europe_nation());
        call_far_function(message_set_string, 3, 2, (uint16_t)(PLAYERS + europe_nation() * PLAYER_SIZE + PLAYER_COUNTRY_NAME), DS);
        BX = EUROPE_TUTORIAL_SECTION;
        call_far_function(message_show_game_text, 0);
        set_data_byte(HEADER_TUTORIAL_SHOWN, data_byte(HEADER_TUTORIAL_SHOWN) | TUTORIAL_EUROPE);
    }
    if (data_byte(QUIT_REQUESTED)) {
        int32_t start = clock_now();
        do {
            call_far_function(music_update, 0);
            AX = 0;
            call_far_function(mouse_poll, 0);
            if (data_word(MOUSE_RELEASED) || call_far_function(key_available, 0)) {
                call_far_function(keyboard_flush, 0);
                call_far_function(game_save_slot, 1, 5);
                set_data_word(EUROPE_SCREEN_RUNNING, 0);
                set_data_word(DEMONSTRATION_RUNNING, 0);
            }
            AX = 0;
            DX = data_word(EUROPE_SCREEN_RUNNING);
            call_far_function(wait_for_next_tick, 0);
            if (clock_now() - start >= 600)
                set_data_word(EUROPE_SCREEN_RUNNING, 0);
        } while (data_word(EUROPE_SCREEN_RUNNING));
    } else {
        do {
            call_far_function(music_update, 0);
            AX = 0;
            call_far_function(mouse_poll, 0);
            int32_t now = clock_now();
            if (data_word(MOUSE_PRESSED))
                set_data_long(EUROPE_SCREEN_DRAG_TIME, now + 8);
            if (now >= data_long_value(EUROPE_SCREEN_BLINK_TIME)) {
                call_far_function(europe_screen_blink, 0);
                set_data_long(EUROPE_SCREEN_BLINK_TIME, now + 20);
            }
            if (call_far_function(key_available, 0)) {
                uint16_t key = call_far_function(key_read, 0);
                if (data_word(EUROPE_SCREEN_BLINK))
                    call_far_function(europe_screen_blink, 0);
                call_far_function(europe_screen_handle_key, 1, key);
            }
            if (data_word(EUROPE_SCREEN_DRAGGING) && !data_word(MOUSE_PREVIOUS_BUTTONS))
                call_far_function(europe_screen_end_drag, 0);
            if (data_word(MOUSE_PRESSED)) {
                call_far_function(status_hide, 1, 0);
                call_near_function(europe_screen_show_title, 1, 1);
            }
            if (call_far_function(status_expire, 0))
                call_near_function(europe_screen_show_title, 1, 1);
            call_near_function(europe_screen_update, 0);
            AX = 0;
            DX = data_word(EUROPE_SCREEN_RUNNING);
            call_far_function(wait_for_next_tick, 0);
        } while (data_word(EUROPE_SCREEN_RUNNING));
    }
    call_far_function(status_hide, 1, 0);
    call_far_function(map_view_restore_for_nation, 0);
    set_data_word(EUROPE_SCREEN_OPEN, 0);
    call_far_function(screen_redraw_all, 0);
    return_nothing();
}
