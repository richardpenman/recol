/* The colony screen (overlay 02): what is under the mouse, the clicks on the panels, and the
 * descriptions shown while the mouse is over the buildings, the land or the goods. The handlers
 * that can open a menu, a message or the Colonizopedia wait for the player: they are not checked
 * against the originals (LIFTED_FAR_UNCHECKED). */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"

static int mouse_in(int16_t x, int16_t y, int16_t width, int16_t height)
{
    return call_far_function(mouse_in_rectangle, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height) != 0;
}

/* The panel under the mouse (enum ColonyScreenArea), 0x14 for none. */
LIFTED_FAR(colony_screen_area_at_mouse) /* int (void) */
{
    uint16_t area = 0x14;
    if (mouse_in(0xc8, 8, 0x78, 0x78))
        area = AREA_LAND;
    else if (mouse_in(0x131, 0xb3, 0xf, 0x15))
        area = AREA_EXIT;
    else if (mouse_in(0, 0x82, 0x78, 0x30))
        area = AREA_POPULATION;
    else if (mouse_in(0, 8, 0xc7, 0x78))
        area = AREA_BUILDINGS;
    else if (mouse_in(0x12f, 0x84, 0x11, 0x2d))
        area = AREA_TABS;
    else if (mouse_in(0, 0xb3, 0x131, 0x15))
        area = AREA_GOODS;
    else if (mouse_in(0xd3, 0x82, 0x5b, 0x30))
        area = AREA_INFORMATION;
    else if (mouse_in(0x79, 0x82, 0x54, 0x30))
        area = AREA_PORT;
    else if (mouse_in(0, 0, 0x140, 7))
        area = AREA_NAME;
    AX = area;
}

/* The colonist (in the colony, then on its tile) under the mouse in the population panel, placed
 * as colony_screen_draw_population places them; the last one when the mouse is beyond them. */
LIFTED_FAR(colony_screen_colonist_at_mouse) /* int (void) */
{
    int16_t total = (int16_t)((int8_t)colony_byte(COLONY_POPULATION) + data_word(SELECTED_COLONY_TILE_COLONISTS));
    int16_t found = (int16_t)(total - 1), x = 2, owed = 0;
    for (int16_t i = 0; i < total; i++) {
        int16_t icon = (int16_t)call_far_function(selected_colony_colonist_icon, 1, (uint16_t)i);
        int16_t advance = (int16_t)((int8_t)data_byte(POPULATION_ICON_SPACING) + icon_width(icon));
        if (advance < 1)
            owed = (int16_t)(owed + 1 - advance);
        if (advance < 1)
            advance = 1;
        while (advance > 1 && owed > 0) {
            advance--;
            owed--;
        }
        x = (int16_t)(x + advance);
        if ((int8_t)colony_byte(COLONY_POPULATION) - i - 1 == 0)
            x = (int16_t)(x + 4);
        if (x > (int16_t)data_word(MOUSE_X)) {
            found = i;
            break;
        }
    }
    AX = (uint16_t)found;
}

/* A press on a colonist selects it (and puts the land's cursor on its tile); held, it is picked
 * up; a click on the selected one opens the job menu; the right button shows its job in the
 * Colonizopedia. A colonist dropped here from elsewhere gets the job menu too. */
LIFTED_FAR_UNCHECKED(colony_screen_click_population) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t tile = stack_reserve(4);
    uint16_t colonist = call_far_function(colony_screen_colonist_at_mouse, 0);
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_COLONIST) {
        if (data_word(MOUSE_RELEASED) && data_word(COLONY_SCREEN_MOUSE_AREA_COPY) != AREA_POPULATION)
            call_far_function(colony_screen_colonist_job_menu, 1, 0);
        SP = saved;
        return_nothing();
        return;
    }
    if (data_word(COLONY_SCREEN_PRESSED_COLONIST) != colonist || data_word(COLONY_SCREEN_FOCUS) != FOCUS_POPULATION) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
        set_data_word(COLONY_SCREEN_PRESSED_COLONIST, colonist);
        if (call_far_function(selected_colony_colonist_tile, 3, colonist, (uint16_t)(tile + 2), tile)) {
            set_data_word(COLONY_SCREEN_LAND_CURSOR_X, data_word((uint16_t)(tile + 2)));
            set_data_word(COLONY_SCREEN_LAND_CURSOR_Y, data_word(tile));
        }
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
        if (!data_word(MOUSE_PRESSED))
            set_data_word(COLONY_SCREEN_DRAG_ARMED, 0);
    }
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && !data_word(MOUSE_RIGHT_PRESS) && data_word(COLONY_SCREEN_DRAG_ARMED)) {
        call_far_function(clock_ticks, 0);
        int32_t now = (int32_t)((uint32_t)DX << 16 | AX);
        int32_t due = (int32_t)((uint32_t)data_word((uint16_t)(COLONY_SCREEN_DRAG_TIME + 2)) << 16 |
                                data_word(COLONY_SCREEN_DRAG_TIME));
        if (now >= due)
            call_far_function(colony_screen_drag_colonist, 1, data_word(COLONY_SCREEN_PRESSED_COLONIST));
    }
    if (data_word(MOUSE_RELEASED) && call_far_function(colony_screen_area_at_mouse, 0) == AREA_POPULATION) {
        if (data_word(COLONY_SCREEN_PRESSED_COLONIST) != data_word(COLONY_SCREEN_SELECTED_COLONIST))
            set_data_word(COLONY_SCREEN_SELECTED_COLONIST, data_word(COLONY_SCREEN_PRESSED_COLONIST));
        else if (!data_word(MOUSE_RIGHT_PRESS))
            call_far_function(colony_screen_colonist_job_menu, 1, 0);
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
        if (data_word(MOUSE_RIGHT_PRESS)) {
            int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1,
                                                           data_word(COLONY_SCREEN_SELECTED_COLONIST));
            if (specialty == NO_SPECIALTY)
                specialty = FREE_COLONIST;
            call_far_function(pedia_show_job, 1, (uint16_t)specialty);
            call_far_function(colony_screen_reload, 0);
        }
    }
    SP = saved;
    return_nothing();
}

/* The selected colonist put on the land's cursor tile (approved: a fisherman's or a farmer's job
 * by the water or not); on its own tile, the job menu; on another's, that one selected. */
LIFTED_FAR_UNCHECKED(colony_screen_put_colonist_on_tile) /* void (void) */
{
    uint16_t x = data_word(COLONY_SCREEN_LAND_CURSOR_X), y = data_word(COLONY_SCREEN_LAND_CURSOR_Y);
    if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * x + y)) == 0) {
        if ((uint8_t)call_far_function(selected_colony_tile_worker, 2, x, y) == 0xff) {
            call_far_function(colony_screen_set_job_tile, 2, data_word(COLONY_SCREEN_LAND_CURSOR_X),
                              data_word(COLONY_SCREEN_LAND_CURSOR_Y));
            int16_t job = (int16_t)call_far_function(selected_colony_colonist_job, 1,
                                                     data_word(COLONY_SCREEN_SELECTED_COLONIST));
            if (job >= 9 || job == 0 || job == 8) {
                /* not an outdoor job other than farming or fishing: the one the tile is for */
                uint16_t record = colony_record();
                int16_t map_y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + data_word(COLONY_SCREEN_LAND_CURSOR_Y) - 2);
                int16_t map_x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + data_word(COLONY_SCREEN_LAND_CURSOR_X) - 2);
                job = call_far_function(map_is_water, 2, (uint16_t)map_x, (uint16_t)map_y) ? EXPERT_FISHERMAN
                                                                                             : EXPERT_FARMER;
            }
            if (call_far_function(selected_colony_approve_job_change, 2, data_word(COLONY_SCREEN_SELECTED_COLONIST),
                                  (uint16_t)job) == 0) {
                call_far_function(selected_colony_free_colonist_tile, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST));
                call_far_function(selected_colony_set_tile_worker, 3, data_word(COLONY_SCREEN_LAND_CURSOR_X),
                                  data_word(COLONY_SCREEN_LAND_CURSOR_Y),
                                  (uint16_t)(data_word(COLONY_SCREEN_SELECTED_COLONIST) & 0xff));
            }
        } else if ((uint8_t)call_far_function(selected_colony_tile_worker, 2, data_word(COLONY_SCREEN_LAND_CURSOR_X),
                                              data_word(COLONY_SCREEN_LAND_CURSOR_Y)) !=
                   data_byte(COLONY_SCREEN_SELECTED_COLONIST)) {
            set_data_word(COLONY_SCREEN_SELECTED_COLONIST,
                          (uint16_t)(int8_t)call_far_function(selected_colony_tile_worker, 2,
                                                              data_word(COLONY_SCREEN_LAND_CURSOR_X),
                                                              data_word(COLONY_SCREEN_LAND_CURSOR_Y)));
        } else {
            call_far_function(colony_screen_colonist_job_menu, 1, 0);
        }
    }
    call_far_function(colony_screen_redraw_and_check_shortage, 0);
    return_nothing();
}

/* The information panel's tabs: pressed, the tab under the mouse is shown pressed; released on it,
 * the panel shows it (released on the tab already shown, the one shown before). */
LIFTED_FAR(colony_screen_click_info_tabs) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t metrics = stack_reserve(6);
    int16_t on_tabs = -1, hovered = -1;
    call_far_function(colony_screen_tab_metrics, 5, 3, 0x44, metrics, (uint16_t)(metrics + 2), (uint16_t)(metrics + 4));
    int16_t width = (int16_t)data_word(metrics), height = (int16_t)data_word((uint16_t)(metrics + 2));
    if (mouse_in(0x12f, 0x84, 0x11, 0x2d)) {
        on_tabs = 0;
        for (int16_t tab = 0; hovered < 0 && tab < 3; tab++)
            if (mouse_in(0x12f, (int16_t)(tab * (height + 2) + 0x84), width, height))
                hovered = tab;
    }
    if (data_word(MOUSE_PRESSED) || (int8_t)data_byte(COLONY_SCREEN_TABS_PRESS) < 0) {
        set_data_byte(COLONY_SCREEN_TABS_PRESS, (uint8_t)on_tabs);
        set_data_byte(COLONY_SCREEN_INFO_TAB_PRESSED, data_byte(COLONY_SCREEN_INFO_MODE));
    }
    int pressed_here = (int8_t)data_byte(COLONY_SCREEN_TABS_PRESS) == on_tabs && hovered >= 0;
    if (data_word(MOUSE_ACTIVE) && pressed_here && data_byte(COLONY_SCREEN_INFO_TAB_PRESSED) != (uint8_t)hovered) {
        set_data_byte(COLONY_SCREEN_INFO_TAB_PRESSED, (uint8_t)hovered);
        call_far_function(colony_screen_draw_info_tabs, 2, 1, 1);
    }
    if (data_word(MOUSE_RELEASED)) {
        if (pressed_here) {
            if (data_byte(COLONY_SCREEN_INFO_MODE) != data_byte(COLONY_SCREEN_INFO_TAB_PRESSED)) {
                if (on_tabs == 0)
                    set_data_byte(COLONY_SCREEN_PREVIOUS_INFO_MODE, data_byte(COLONY_SCREEN_INFO_MODE));
                set_data_byte(COLONY_SCREEN_INFO_MODE, data_byte(COLONY_SCREEN_INFO_TAB_PRESSED));
            } else {
                set_data_byte(COLONY_SCREEN_INFO_MODE, data_byte(COLONY_SCREEN_PREVIOUS_INFO_MODE));
            }
        }
        if (data_word(COLONY_SCREEN_RUNNING)) {
            if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION && data_byte(COLONY_SCREEN_INFO_MODE) != INFO_UNITS)
                set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
            call_far_function(colony_screen_redraw, 0);
        }
    }
    SP = saved;
    return_nothing();
}

/* The port: the ships, or the selected ship's holds. */
LIFTED_FAR_UNCHECKED(colony_screen_click_port) /* void (void) */
{
    if (data_word(MOUSE_ACTIVE) && data_word(COLONY_SCREEN_FOCUS) != FOCUS_PORT) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_PORT);
        call_far_function(colony_screen_redraw, 0);
    }
    uint8_t on_holds = mouse_in(0x7f, 0xa5, 0x48, 0x16) ? 1 : 0;
    if (data_word(MOUSE_PRESSED) || data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_GOODS)
        set_data_byte(COLONY_SCREEN_PORT_CARGO_PRESSED, on_holds);
    switch (data_byte(COLONY_SCREEN_PORT_CARGO_PRESSED)) {
    case 0:
        call_far_function(colony_screen_click_ship, 0);
        break;
    case 1:
        if (data_byte(COLONY_SCREEN_PORT_CARGO_PRESSED) == on_holds)
            call_far_function(colony_screen_click_ship_cargo, 0);
        break;
    }
    return_nothing();
}

/* The units present in the information panel: one selected; a click gives its orders (the
 * right button: the Colonizopedia). */
LIFTED_FAR_UNCHECKED(colony_screen_click_units_present) /* void (void) */
{
    int16_t index;
    if ((int16_t)data_word(MOUSE_Y) >= 0x9e) {
        index = (int16_t)((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0xd5), 0, 0x59) / 0x12);
    } else {
        int16_t row = (int16_t)data_word(MOUSE_Y) >= 0x98 ? 1 : 2;
        int16_t column = (int16_t)(((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0xd5), 0, 0x53) + 1) / 5);
        index = (int16_t)(column + row * 0x11 - 0xc);
    }
    int16_t last = (int16_t)(data_word(SELECTED_COLONY_TILE_NON_CARRIERS) - 1);
    int16_t unit = last <= index ? last : index;
    if (data_word(MOUSE_ACTIVE)) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_INFORMATION);
        set_data_word(COLONY_SCREEN_SELECTED_UNIT, (uint16_t)unit);
        if (data_word(MOUSE_RELEASED)) {
            if (!data_word(MOUSE_RIGHT_PRESS)) {
                call_far_function(colony_screen_unit_options, 0);
            } else if (data_word(SELECTED_COLONY_TILE_COLONISTS)) {
                AX = data_word(SELECTED_COLONY_TILE_UNITS);
                DX = data_word(COLONY_SCREEN_SELECTED_UNIT);
                int16_t found = (int16_t)call_far_function(unit_nth_non_carrier_on_tile, 0);
                call_far_function(pedia_show_unit, 1, data_byte((uint16_t)(UNITS + found * UNIT_SIZE + UNIT_TYPE)));
                call_far_function(colony_screen_reload, 0);
            }
        }
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
    }
    return_nothing();
}

/* The goods row: hovering describes the goods; a press selects them and picks them up (loading
 * the selected ship as they are dragged: a hundred at most); goods dragged from the ship are
 * unloaded here; the right button shows them in the Colonizopedia. */
LIFTED_FAR_UNCHECKED(colony_screen_click_goods) /* void (void) */
{
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED) && !data_byte(COLONY_SCREEN_DRAG_FROM_COLONY)) {
            int16_t ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
            uint16_t shift = call_far_function(keyboard_shift_state, 0);
            call_far_function(colony_unload_cargo, 3, (uint16_t)ship, data_byte(COLONY_SCREEN_DRAGGED_CARGO), shift);
        }
        return_nothing();
        return;
    }
    int16_t cargo = (int16_t)((int16_t)call_far_function(clamp, 3, data_word(MOUSE_X), 0, 0x131) / 0x13);
    if (cargo >= CARGO_COUNT) {
        return_nothing();
        return;
    }
    if (!data_word(MOUSE_ACTIVE)) {
        set_data_byte(COLONY_SCREEN_REDRAW_GOODS, 1);
        if (data_byte(COLONY_SCREEN_DESCRIBED_GOODS) != (uint8_t)cargo) {
            set_data_byte(COLONY_SCREEN_DESCRIBED_GOODS, (uint8_t)cargo);
            call_far_function(colony_screen_draw_goods, 1, 0);
            call_far_function(colony_screen_describe_goods, 1, (uint16_t)cargo);
            show_rectangle(0, 0xb3, 0x131, 0x15);
        }
        return_nothing();
        return;
    }
    if (data_word(COLONY_SCREEN_FOCUS) != FOCUS_GOODS || data_byte(COLONY_SCREEN_SELECTED_GOODS) != (uint8_t)cargo) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_GOODS);
        set_data_byte(COLONY_SCREEN_SELECTED_GOODS, (uint8_t)cargo);
        call_far_function(colony_screen_redraw, 0);
    }
    if (data_word(MOUSE_RIGHT_PRESS)) {
        if (data_word(MOUSE_RELEASED)) {
            call_far_function(pedia_show_cargo, 1, (uint16_t)cargo);
            call_far_function(colony_screen_reload, 0);
        }
        return_nothing();
        return;
    }
    int16_t ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
    if (call_far_function(colony_load_cargo, 4, (uint16_t)ship, (uint16_t)cargo, 0, 0) == 0) {
        call_far_function(colony_screen_status_transfer, 3, (uint16_t)cargo, 0, 1);
        set_data_byte(COLONY_SCREEN_DRAG_FROM_COLONY, 1);
        set_data_byte(COLONY_SCREEN_DRAGGED_CARGO, (uint8_t)cargo);
        int16_t amount = (int16_t)data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo));
        if (amount > 100)
            amount = 100;
        set_data_byte(COLONY_SCREEN_DRAGGED_AMOUNT, (uint8_t)amount);
        call_far_function(colony_screen_drag_goods, 2, (uint16_t)cargo, (uint16_t)(amount & 0xff));
    }
    return_nothing();
}

/* The BUY and CHANGE buttons: pressed while the mouse is on them, acting when it is released. */
LIFTED_FAR_UNCHECKED(colony_screen_click_production) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t size = stack_reserve(4);
    uint16_t before = data_word(COLONY_SCREEN_PRESSED_BUTTON);
    set_data_word(COLONY_SCREEN_PRESSED_BUTTON, 0xffff);
    if ((int8_t)colony_byte(COLONY_PRODUCING) >= 0) {
        call_far_function(colony_screen_button_size, 3, data_word(LABEL_BUY), (uint16_t)(size + 2), size);
        if (mouse_in(0xd8, 0x8a, (int16_t)data_word((uint16_t)(size + 2)), (int16_t)data_word(size)))
            set_data_word(COLONY_SCREEN_PRESSED_BUTTON, 0);
    }
    call_far_function(colony_screen_button_size, 3, data_word(LABEL_CHANGE), (uint16_t)(size + 2), size);
    if (mouse_in(0x10e, 0x8a, (int16_t)data_word((uint16_t)(size + 2)), (int16_t)data_word(size)))
        set_data_word(COLONY_SCREEN_PRESSED_BUTTON, 1);
    if (data_word(COLONY_SCREEN_PRESSED_BUTTON) != before || data_word(MOUSE_CHANGED)) {
        call_far_function(colony_screen_draw_production_buttons, 0);
        show_rectangle(0xd3, 0x82, 0x5b, 0x30);
    }
    SP = saved;
    if (data_word(MOUSE_RELEASED)) {
        switch (data_word(COLONY_SCREEN_PRESSED_BUTTON)) {
        case 0:
            call_far_function(selected_colony_buy_production, 0);
            break;
        case 1:
            call_far_function(selected_colony_choose_production, 0);
            break;
        }
    }
    return_nothing();
}

/* The ships in port: a press selects one (a click on the one selected gives its orders, the right
 * button the Colonizopedia); goods dropped on one are loaded (from another ship: moved). */
LIFTED_FAR_UNCHECKED(colony_screen_click_ship) /* void (void) */
{
    int16_t index;
    if ((int16_t)data_word(MOUSE_Y) >= 0x93)
        index = (int16_t)((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0x82), 0, 0x47) / 0x12);
    else
        index = (int16_t)(((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0x7c), 0, 0x4e) + 1) / 5 + 4);
    int16_t last = (int16_t)(data_word(SELECTED_COLONY_CARRIER_COUNT) - 1);
    index = last <= index ? last : index;
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED)) {
            if (!data_byte(COLONY_SCREEN_DRAG_FROM_COLONY)) {
                uint16_t from = call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
                uint16_t to = call_far_function(selected_colony_nth_carrier, 1, (uint16_t)index);
                uint16_t shift = call_far_function(keyboard_shift_state, 0);
                call_far_function(colony_screen_transfer_goods_amount, 4, from, to, data_byte(COLONY_SCREEN_DRAGGED_HOLD),
                                  shift);
            } else {
                uint16_t ship = call_far_function(selected_colony_nth_carrier, 1, (uint16_t)index);
                uint16_t shift = call_far_function(keyboard_shift_state, 0);
                call_far_function(colony_load_cargo, 4, ship, data_byte(COLONY_SCREEN_DRAGGED_CARGO), 1, shift);
            }
        }
        return_nothing();
        return;
    }
    if (data_word(MOUSE_PRESSED))
        set_data_word(COLONY_SCREEN_SHIP_AT_PRESS, data_word(COLONY_SCREEN_SELECTED_SHIP));
    if (data_word(MOUSE_ACTIVE)) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_PORT);
        set_data_word(COLONY_SCREEN_SHIP_CURSOR, (uint16_t)index);
        set_data_word(COLONY_SCREEN_SELECTED_SHIP, (uint16_t)index);
        call_far_function(colony_screen_redraw, 0);
    }
    if (data_word(MOUSE_RELEASED)) {
        if (!data_word(MOUSE_RIGHT_PRESS)) {
            if (data_word(COLONY_SCREEN_SHIP_AT_PRESS) == data_word(COLONY_SCREEN_SELECTED_SHIP))
                call_far_function(colony_screen_ship_options, 0);
        } else if (data_word(SELECTED_COLONY_CARRIER_COUNT)) {
            int16_t ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
            call_far_function(pedia_show_unit, 1, data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE)));
            call_far_function(colony_screen_reload, 0);
        }
    }
    return_nothing();
}

/* The selected ship's holds: a press picks up a hold's goods (unloading as they are dragged);
 * goods dragged from the colony are loaded; the right button shows the goods in the
 * Colonizopedia. */
LIFTED_FAR_UNCHECKED(colony_screen_click_ship_cargo) /* void (void) */
{
    if (!data_word(SELECTED_COLONY_CARRIER_COUNT)) {
        return_nothing();
        return;
    }
    int16_t hold = (int16_t)((int16_t)call_far_function(clamp, 3, (uint16_t)(data_word(MOUSE_X) - 0x7f), 0, 0x47) / 0xc);
    uint16_t ship = call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
    int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, ship, (uint16_t)hold);
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_GOODS) {
        if (data_word(MOUSE_RELEASED) && data_byte(COLONY_SCREEN_DRAG_FROM_COLONY) == 1) {
            uint16_t shift = call_far_function(keyboard_shift_state, 0);
            call_far_function(colony_load_cargo, 4, ship, data_byte(COLONY_SCREEN_DRAGGED_CARGO), 1, shift);
        }
        return_nothing();
        return;
    }
    if (data_word(MOUSE_PRESSED) && cargo >= 0 && !data_word(MOUSE_RIGHT_PRESS)) {
        call_far_function(colony_screen_status_transfer, 3, (uint16_t)cargo, 0, 0);
        set_data_byte(COLONY_SCREEN_DRAG_FROM_COLONY, 0);
        set_data_byte(COLONY_SCREEN_DRAGGED_CARGO, (uint8_t)cargo);
        set_data_byte(COLONY_SCREEN_DRAGGED_HOLD, (uint8_t)hold);
        uint8_t amount = (uint8_t)call_far_function(unit_cargo_amount, 2, ship, (uint16_t)hold);
        set_data_byte(COLONY_SCREEN_DRAGGED_AMOUNT, amount);
        call_far_function(colony_screen_drag_goods, 2, (uint16_t)cargo, amount);
    }
    if (data_word(MOUSE_RELEASED) && cargo >= 0 && data_word(MOUSE_RIGHT_PRESS)) {
        call_far_function(pedia_show_cargo, 1, (uint16_t)cargo);
        call_far_function(colony_screen_reload, 0);
    }
    return_nothing();
}

static void free_message(FarPointer *message)
{
    if (message->segment | message->offset)
        call_far_function_popping(memory_free, 2, message->offset, message->segment);
    message->segment = message->offset = 0;
}

/* The orders menu of a unit at the colony (COLONYUNIT, its options from the section `options`):
 * the title's detail (`text`), the unit's icon, the options `shown` offers (the menu's lines
 * numbered from 1). Returns the option chosen, 0 when there is no menu; *message is the message
 * still to free. */
static int16_t run_unit_menu(int16_t unit, uint16_t text, uint16_t section, uint16_t options, int16_t lines,
                             int (*shown)(int16_t unit, int16_t line), FarPointer *message)
{
    call_far_function(message_set_string, 3, 1, text, SS);
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    *message = far_pointer(DX, AX);
    if (!(message->segment | message->offset))
        return 0;
    set_far_byte(*message, 0xa, (uint8_t)(far_byte(*message, 0xa) | 3));
    if (call_far_function(text_file_open_section, 2, GAME_TEXT_FILE, options))
        return 0;
    FarPointer icons = data_far_pointer(ICON_SPRITES);
    call_far_function(message_add_icon, 8, message->offset, message->segment, icons.offset, icons.segment,
                      (uint16_t)unit, 0, 0, 0);
    for (int16_t line = 1; line <= lines; line++) {
        uint16_t read = call_far_function(text_file_read_line, 1, text);
        call_far_function(message_expand_text, 2, read, text);
        if (shown(unit, line))
            call_far_function(message_add_element, 5, message->offset, message->segment, text, SS, (uint16_t)line);
    }
    int16_t choice = (int16_t)call_far_function(message_run, 2, message->offset, message->segment);
    free_message(message);
    return choice;
}

static void set_menu_title(int16_t unit)
{
    uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
    call_far_function(message_set_table_string, 2, 0,
                      data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
}

static uint8_t unit_orders(int16_t unit) { return data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS)); }
static void set_unit_orders(int16_t unit, uint8_t orders)
{
    set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_ORDERS), orders);
}

static int ship_option_shown(int16_t ship, int16_t line)
{
    switch (line) {
    case 1: return (int16_t)data_word(COLONY_SCREEN_SELECTED_SHIP) > 0;    /* to the front */
    case 2: return unit_orders(ship) != ORDERS_NONE;
    case 3: return unit_orders(ship) != ORDERS_SENTRY;
    case 4: return unit_orders(ship) != ORDERS_FORTIFY && unit_orders(ship) != ORDERS_FORTIFIED &&
                   data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE)) != WAGON_TRAIN;
    case 5: return data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_CARGO_COUNT)) != 0;    /* unload */
    default: return 1;
    }
}

/* The selected ship's orders (SHIPOPTIONS): to the front, clear orders, sentry, fortify, unload
 * the first hold (a treasure train's value in the title). */
LIFTED_FAR_UNCHECKED(colony_screen_ship_options) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    FarPointer message = far_pointer(0, 0);
    int16_t ship = (int16_t)call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
    if (ship >= 0) {
        AX = (uint16_t)ship;
        if (call_far_function(unit_can_move, 0))
            set_data_word(HEADER_UNIT_INDEX, (uint16_t)ship);
        uint16_t record = (uint16_t)(UNITS + ship * UNIT_SIZE);
        set_menu_title(ship);
        set_far_byte(far_pointer(SS, text), 0, 0);
        if (data_byte((uint16_t)(record + UNIT_TYPE)) == TREASURE) {
            uint32_t value = (uint32_t)data_byte((uint16_t)(record + UNIT_TOOLS)) * 100;
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_open_parenthesis, 1, text);
            call_far_function(text_append_gold, 4, text, SS, (uint16_t)value, (uint16_t)(value >> 16));
            call_far_function(text_append_close_parenthesis, 1, text);
        }
        switch (run_unit_menu(ship, text, COLONY_UNIT_SECTION, SHIP_OPTIONS_SECTION, 6, ship_option_shown, &message)) {
        case 1:
            call_far_function(unit_bring_to_front, 1, (uint16_t)ship);
            set_data_word(SELECTED_COLONY_TILE_UNITS, (uint16_t)ship);
            set_data_word(COLONY_SCREEN_SHIP_CURSOR, 0);
            set_data_word(COLONY_SCREEN_SELECTED_SHIP, 0);
            break;
        case 2: set_unit_orders(ship, ORDERS_NONE); break;
        case 3: set_unit_orders(ship, ORDERS_SENTRY); break;
        case 4: set_unit_orders(ship, ORDERS_FORTIFY); break;
        case 5:
            if (data_byte((uint16_t)(record + UNIT_CARGO_COUNT))) {
                uint16_t cargo = call_far_function(unit_cargo_type, 2, (uint16_t)ship, 0);
                call_far_function(colony_unload_cargo, 3, (uint16_t)ship, cargo, 0);
            }
            break;
        }
    }
    free_message(&message);
    SP = saved;
    return_nothing();
}

static int unit_option_shown(int16_t unit, int16_t line)
{
    switch (line) {
    case 1: return unit != (int16_t)data_word(SELECTED_COLONY_TILE_UNITS);    /* to the front */
    case 2: return unit_orders(unit) != ORDERS_NONE;
    case 3: return unit_orders(unit) != ORDERS_SENTRY;
    case 4: return unit_orders(unit) != ORDERS_FORTIFY && unit_orders(unit) != ORDERS_FORTIFIED;
    default: return 1;
    }
}

/* The selected unit's orders (UNITOPTIONS): to the front, clear orders, sentry, fortify (an
 * expert's specialty in the title). */
LIFTED_FAR_UNCHECKED(colony_screen_unit_options) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    FarPointer message = far_pointer(0, 0);
    AX = data_word(SELECTED_COLONY_TILE_UNITS);
    DX = data_word(COLONY_SCREEN_SELECTED_UNIT);
    int16_t unit = (int16_t)call_far_function(unit_nth_non_carrier_on_tile, 0);
    if (unit >= 0) {
        AX = (uint16_t)unit;
        if (call_far_function(unit_can_move, 0))
            set_data_word(HEADER_UNIT_INDEX, (uint16_t)unit);
        uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
        set_menu_title(unit);
        set_far_byte(far_pointer(SS, text), 0, 0);
        if (call_far_function(unit_can_join_colony, 1, (uint16_t)unit) &&
            (int8_t)data_byte((uint16_t)(record + UNIT_SPECIALTY)) != NO_SPECIALTY) {
            int8_t specialty = (int8_t)data_byte((uint16_t)(record + UNIT_SPECIALTY));
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_open_parenthesis, 1, text);
            call_far_function(text_append_table_string, 2, text,
                              data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_EXPERT_NAME)));
            call_far_function(text_append_close_parenthesis, 1, text);
        }
        switch (run_unit_menu(unit, text, COLONY_UNIT_SECTION_2, UNIT_OPTIONS_SECTION, 5, unit_option_shown, &message)) {
        case 1:
            call_far_function(unit_bring_to_front, 1, (uint16_t)unit);
            set_data_word(SELECTED_COLONY_TILE_UNITS, (uint16_t)unit);
            set_data_word(COLONY_SCREEN_SELECTED_UNIT, 0);
            break;
        case 2: set_unit_orders(unit, ORDERS_NONE); break;
        case 3: set_unit_orders(unit, ORDERS_SENTRY); break;
        case 4:
            set_unit_orders(unit, ORDERS_FORTIFY);
            AX = 0x58;
            call_far_function(sound_command, 0);
            break;
        }
    }
    free_message(&message);
    SP = saved;
    return_nothing();
}

/* After a press, held long enough: the colonist is picked up. */
static int drag_due(void)
{
    call_far_function(clock_ticks, 0);
    int32_t now = (int32_t)((uint32_t)DX << 16 | AX);
    int32_t due = (int32_t)((uint32_t)data_word((uint16_t)(COLONY_SCREEN_DRAG_TIME + 2)) << 16 |
                            data_word(COLONY_SCREEN_DRAG_TIME));
    return now >= due;
}

/* The job a colonist put on the tile gets: its own outdoor job, unless it is farming, fishing or
 * an indoor job: then fishing on water, farming on land. */
static int16_t tile_job(uint16_t colonist)
{
    int16_t job = (int16_t)call_far_function(selected_colony_colonist_job, 1, colonist);
    if (job >= 9 || job == EXPERT_FISHERMAN || job == EXPERT_FARMER) {
        uint16_t record = colony_record();
        int16_t map_y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + data_word(COLONY_SCREEN_LAND_CURSOR_Y) - 2);
        int16_t map_x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + data_word(COLONY_SCREEN_LAND_CURSOR_X) - 2);
        job = call_far_function(map_is_water, 2, (uint16_t)map_x, (uint16_t)map_y) ? EXPERT_FISHERMAN : EXPERT_FARMER;
    }
    return job;
}

/* The land: hovering describes a tile; a press moves the cursor there (held: the worker is picked
 * up); a click puts the selected colonist there; the right button shows the terrain in the
 * Colonizopedia; a colonist dropped on a free tile works it. */
LIFTED_FAR_UNCHECKED(colony_screen_click_land) /* void (void) */
{
    int16_t y = (int16_t)(data_word(MOUSE_Y) - 8), x = (int16_t)(data_word(MOUSE_X) - 0xc8);
    if (y > 0x77)
        y = 0x77;
    if (x > 0x77)
        x = 0x77;
    int16_t tile_x = (int16_t)(x / 0x18), tile_y = (int16_t)(y / 0x18);
    if (tile_x == 0 || tile_y == 0 || tile_x == 4 || tile_y == 4) {
        return_nothing();
        return;
    }
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_COLONIST) {
        if (data_word(MOUSE_RELEASED) &&
            (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)tile_x, (uint16_t)tile_y) < 0 &&
            data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * tile_x + tile_y)) == 0) {
            set_data_word(COLONY_SCREEN_LAND_CURSOR_X, (uint16_t)tile_x);
            set_data_word(COLONY_SCREEN_LAND_CURSOR_Y, (uint16_t)tile_y);
            call_far_function(colony_screen_set_job_tile, 2, (uint16_t)tile_x, (uint16_t)tile_y);
            int16_t job = tile_job(data_word(COLONY_SCREEN_SELECTED_COLONIST));
            if (call_far_function(selected_colony_approve_job_change, 2, data_word(COLONY_SCREEN_SELECTED_COLONIST),
                                  (uint16_t)job) == 0) {
                call_far_function(selected_colony_free_colonist_tile, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST));
                call_far_function(selected_colony_set_tile_worker, 3, data_word(COLONY_SCREEN_LAND_CURSOR_X),
                                  data_word(COLONY_SCREEN_LAND_CURSOR_Y),
                                  (uint16_t)(data_word(COLONY_SCREEN_SELECTED_COLONIST) & 0xff));
            }
            call_far_function(colony_screen_redraw_and_check_shortage, 0);
        }
        return_nothing();
        return;
    }
    if (!data_word(MOUSE_ACTIVE)) {
        set_data_byte(COLONY_SCREEN_REDRAW_LAND, 1);
        uint16_t tile = (uint16_t)(tile_y * 8 + tile_x);
        if ((uint8_t)tile != data_byte(COLONY_SCREEN_DESCRIBED_TILE)) {
            set_data_byte(COLONY_SCREEN_DESCRIBED_TILE, (uint8_t)tile);
            call_far_function(colony_screen_draw_land, 1, 0);
            call_far_function(colony_screen_describe_tile, 1, tile);
            show_rectangle(0xc8, 8, 0x78, 0x78);
        }
        return_nothing();
        return;
    }
    if (tile_x != (int16_t)data_word(COLONY_SCREEN_LAND_CURSOR_X) || tile_y != (int16_t)data_word(COLONY_SCREEN_LAND_CURSOR_Y) ||
        data_word(COLONY_SCREEN_FOCUS) != FOCUS_LAND) {
        set_data_word(COLONY_SCREEN_FOCUS, FOCUS_LAND);
        set_data_word(COLONY_SCREEN_LAND_CURSOR_X, (uint16_t)tile_x);
        set_data_word(COLONY_SCREEN_LAND_CURSOR_Y, (uint16_t)tile_y);
        if (!data_word(MOUSE_PRESSED))
            set_data_word(COLONY_SCREEN_DRAG_ARMED, 0);
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
    }
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && !data_word(MOUSE_RIGHT_PRESS) && data_word(COLONY_SCREEN_DRAG_ARMED) &&
        drag_due()) {
        int8_t worker = (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)tile_x, (uint16_t)tile_y);
        if (worker >= 0)
            call_far_function(colony_screen_drag_colonist, 1, (uint16_t)worker);
    }
    if (data_word(MOUSE_RELEASED) && call_far_function(colony_screen_area_at_mouse, 0) == AREA_LAND) {
        if (!data_word(MOUSE_RIGHT_PRESS)) {
            call_far_function(colony_screen_put_colonist_on_tile, 0);
        } else if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * tile_x + tile_y)) != REACH_OUT_OF_REACH) {
            uint16_t record = colony_record();
            int16_t map_y = (int16_t)(tile_y + data_byte((uint16_t)(record + COLONY_Y)) - 2);
            int16_t map_x = (int16_t)(tile_x + data_byte((uint16_t)(record + COLONY_X)) - 2);
            uint16_t type = call_far_function(map_terrain_type, 2, (uint16_t)map_x, (uint16_t)map_y);
            call_far_function(pedia_show_terrain, 1, type);
            call_far_function(colony_screen_reload, 0);
        }
    }
    return_nothing();
}

/* The buildings: hovering names one; a press on a worker selects it (held: picks it up); a click
 * on the selected one opens the job menu; a click elsewhere in a building gives the selected
 * colonist its job (the stockade's: the job menu; the custom house: its dialog); the right button
 * shows the job or the building in the Colonizopedia; a colonist dropped there takes the job. */
LIFTED_FAR_UNCHECKED(colony_screen_click_buildings) /* void (void) */
{
    int16_t building = -1, worker_index = -1, job = -1, colonist = 0;
    if (call_far_function(colony_screen_area_at_mouse, 0) != AREA_BUILDINGS) {
        return_nothing();
        return;
    }
    for (int16_t slot = 0; slot < BUILDING_SLOTS && building < 0; slot++) {
        int16_t x = (int16_t)data_word((uint16_t)(BUILDING_SLOT_POSITIONS + 4 * slot));
        int16_t y = (int16_t)(data_word((uint16_t)(BUILDING_SLOT_POSITIONS + 4 * slot + 2)) + 8);
        uint8_t layout = data_byte((uint16_t)(BUILDING_SLOT_LAYOUTS + slot));
        if (!mouse_in(x, y, (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WIDTH + layout)),
                      (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_HEIGHT + layout))))
            continue;
        building = (int8_t)data_byte((uint16_t)(BUILDING_SLOT_BUILDINGS + slot));
        if (!data_word(MOUSE_ACTIVE)) {
            set_data_byte(COLONY_SCREEN_REDRAW_BUILDINGS, 1);
            if ((uint8_t)building != data_byte(COLONY_SCREEN_DESCRIBED_BUILDING)) {
                set_data_byte(COLONY_SCREEN_DESCRIBED_BUILDING, (uint8_t)building);
                call_far_function(colony_screen_draw_buildings, 1, 0);
                call_far_function(colony_screen_describe_building, 4, (uint16_t)building, (uint16_t)x, (uint16_t)y, layout);
                show_rectangle(0, 8, 0xc7, 0x78);
            }
            return_nothing();
            return;
        }
        if (building < 0)
            continue;
        job = (int16_t)call_far_function(building_job, 1, (uint16_t)building);
        if (job < 0)
            continue;
        int16_t workers;
        if ((int16_t)call_far_function(selected_colony_building_workers, 1, (uint16_t)building) > 0)
            workers = (int16_t)call_far_function(selected_colony_building_workers, 1, (uint16_t)building);
        else
            workers = (int16_t)-(int16_t)call_far_function(selected_colony_building_workers, 1, (uint16_t)building);
        int8_t width = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_ROW_WIDTH + layout));
        AX = (uint16_t)(job + 0x52);
        DX = BX = (uint16_t)workers;
        worker_index = (int16_t)call_far_function_popping(
            icon_row_icon_at, 5, 2, (uint16_t)width, (uint16_t)width,
            (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_Y + layout)) + y),
            (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_X + layout)) + x));
        if (call_far_function(building_base_level, 1, (uint16_t)building) == 0) {
            /* (the units on the tile, drawn in the building of level 0 of their kind) */
            if (worker_index >= 0)
                colonist = (int16_t)((int8_t)colony_byte(COLONY_POPULATION) + worker_index);
        } else if (worker_index >= 0) {
            colonist = (int16_t)call_far_function(selected_colony_nth_colonist_with_job, 2, (uint16_t)job,
                                                  (uint16_t)worker_index);
        }
    }
    if (building < 0) {
        return_nothing();
        return;
    }
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_DRAGGED_COLONIST) {
        if (data_word(MOUSE_RELEASED) && job >= 0) {
            if (job == JOB_SOLDIER) {
                if ((int16_t)call_far_function(selected_colony_colonist_job, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST)) < 0x13)
                    call_far_function(colony_screen_colonist_job_menu, 1, 1);
            } else {
                call_far_function(selected_colony_approve_job_change, 2, data_word(COLONY_SCREEN_SELECTED_COLONIST),
                                  (uint16_t)job);
                call_far_function(colony_screen_redraw_and_check_shortage, 0);
            }
        }
        return_nothing();
        return;
    }
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && worker_index >= 0) {
        if (data_word(COLONY_SCREEN_PRESSED_COLONIST) != (uint16_t)colonist) {
            set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
            set_data_word(COLONY_SCREEN_PRESSED_COLONIST, (uint16_t)colonist);
            if (!data_word(MOUSE_PRESSED))
                set_data_word(COLONY_SCREEN_DRAG_ARMED, 0);
            call_far_function(colony_screen_redraw_and_check_shortage, 0);
        } else if (data_word(COLONY_SCREEN_DRAG_ARMED) && !data_word(MOUSE_RIGHT_PRESS) && drag_due()) {
            call_far_function(colony_screen_drag_colonist, 1, (uint16_t)colonist);
        }
    }
    if (!data_word(MOUSE_RELEASED)) {
        return_nothing();
        return;
    }
    if (worker_index >= 0) {
        if (data_word(COLONY_SCREEN_SELECTED_COLONIST) != (uint16_t)colonist) {
            set_data_word(COLONY_SCREEN_SELECTED_COLONIST, (uint16_t)colonist);
            set_data_word(COLONY_SCREEN_PRESSED_COLONIST, (uint16_t)colonist);
            call_far_function(colony_screen_redraw_and_check_shortage, 0);
        } else if (!data_word(MOUSE_RIGHT_PRESS)) {
            call_far_function(colony_screen_colonist_job_menu, 1, 0);
        }
        if (data_word(MOUSE_RIGHT_PRESS)) {
            int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1,
                                                           data_word(COLONY_SCREEN_SELECTED_COLONIST));
            if (specialty == NO_SPECIALTY)
                specialty = FREE_COLONIST;
            call_far_function(pedia_show_job, 1, (uint16_t)specialty);
            call_far_function(colony_screen_reload, 0);
        }
    } else if (data_word(MOUSE_RIGHT_PRESS)) {
        call_far_function(pedia_show_building, 1, (uint16_t)building);
        call_far_function(colony_screen_reload, 0);
    } else if (job >= 0) {
        if (job == JOB_SOLDIER) {
            call_far_function(colony_screen_colonist_job_menu, 1, 1);
        } else {
            call_far_function(selected_colony_approve_job_change, 2, data_word(COLONY_SCREEN_SELECTED_COLONIST),
                              (uint16_t)job);
            call_far_function(colony_screen_redraw_and_check_shortage, 0);
        }
    } else if (call_far_function(building_base_level, 1, (uint16_t)building) == CUSTOM_HOUSE) {
        call_far_function(colony_screen_custom_house_dialog, 0);
    }
    return_nothing();
}

/* The custom house: a check box per cargo, set for those it sells. */
LIFTED_FAR_UNCHECKED(colony_screen_custom_house_dialog) /* void (void) */
{
    AX = CUSTOM_HOUSE_SECTION;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    FarPointer message = far_pointer(DX, AX);
    if (message.segment | message.offset) {
        for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
            call_far_function(string_table_entry_far, 1, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
            call_far_function(message_add_element, 5, message.offset, message.segment, AX, DX, (uint16_t)(cargo + 1));
            DX = call_far_function(selected_colony_exports, 1, (uint16_t)cargo);
            AX = (uint16_t)(cargo + 1);
            call_far_function(message_set_flag, 0);
        }
        call_far_function(message_run, 2, message.offset, message.segment);
        for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
            AX = (uint16_t)(cargo + 1);
            uint16_t on = call_far_function(message_flag, 0);
            call_far_function(selected_colony_set_export, 2, (uint16_t)cargo, on);
        }
    }
    call_far_function(colony_screen_redraw, 0);
    if (message.segment | message.offset)
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
    return_nothing();
}

/* ---- descriptions, while the mouse is over something ---- */

/* A label in white on black, in the tiny font. */
static void draw_label(uint16_t text, int16_t x, int16_t y, int16_t width)
{
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    BX = (uint16_t)width;
    call_far_function_popping(fill_rectangle, 6, 0, 7, SURFACE_ARGS(SCREEN_SURFACE));
    AX = 0xffff;
    DX = BX = 0xf;
    call_far_function_popping(font_set_colors, 1, 0xf);
    AX = (uint16_t)(x + 1);
    DX = (uint16_t)(y + 1);
    BX = SCREEN_SURFACE;
    call_far_function_popping(font_draw_text, 5, 0, text, SS, font.offset, font.segment);
}

static int16_t tiny_width(uint16_t text)
{
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = 0;
    return (int16_t)call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment);
}

/* A building's name over it (an empty lot: "empty"? the label at 0x2eae; layout 3 adds the one at
 * 0x2eb0). */
LIFTED_FAR(colony_screen_describe_building) /* void (int building, int x, int y, int layout) */
{
    int16_t building = (int16_t)arg_far(0), layout = (int16_t)arg_far(3);
    int16_t argument_x = (int16_t)arg_far(1), argument_y = (int16_t)arg_far(2);
    int16_t layout_width = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WIDTH + layout));
    int16_t layout_height = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_HEIGHT + layout));
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    set_far_byte(far_pointer(SS, text), 0, 0);
    if (building < 0) {
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_EMPTY_LOT));
    } else {
        if (call_far_function(current_colony_has_building, 1, (uint16_t)building))
            call_far_function(text_append_table_string, 2, text,
                              data_word((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NAME)));
        if (layout == 3) {
            call_far_function(text_append_space, 1, text);
            call_far_function(text_append_table_string, 2, text, data_word(LABEL_BUILDING_LOT));
        }
    }
    int16_t width = (int16_t)(tiny_width(text) - 1 + 2);
    int16_t x = (int16_t)((layout_width >> 1) - (width >> 1) + argument_x), y = argument_y;
    if (layout == 2 || layout == 4 || building < 0)
        y = (int16_t)(y + (layout_height >> 1) - (7 >> 1));
    x = (int16_t)call_far_function(clamp, 3, (uint16_t)x, 0, (uint16_t)(0xc7 - width));
    draw_label(text, x, y, width);
    SP = saved;
    return_nothing();
}

/* The goods' name and amount over the goods row. */
LIFTED_FAR(colony_screen_describe_goods) /* void (int cargo) */
{
    int16_t cargo = (int16_t)arg_far(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    set_far_byte(far_pointer(SS, text), 0, 0);
    call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_open_parenthesis, 1, text);
    call_far_function(text_append_number, 3, text, SS, data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo)));
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_GOODS_UNITS));
    call_far_function(text_append_close_parenthesis, 1, text);
    int16_t centre = (int16_t)(cargo * 0x13 + 0xa);
    int16_t width = (int16_t)(tiny_width(text) - 1 + 2);
    int16_t x = (int16_t)call_far_function(clamp, 3, (uint16_t)(centre - (width >> 1)), 0, (uint16_t)(0x131 - width));
    draw_label(text, x, 0xc1, width);
    SP = saved;
    return_nothing();
}

/* A tile's terrain, river, road and plowing over it in the land panel (tile: y * 8 + x). */
LIFTED_FAR(colony_screen_describe_tile) /* void (int tile) */
{
    int16_t tile = (int16_t)arg_far(0);
    if (tile < 0) {
        return_nothing();
        return;
    }
    int16_t y = (int16_t)(tile >> 3), x = (int16_t)(tile & 7);
    if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * x + y)) & REACH_OUT_OF_REACH) {
        return_nothing();
        return;
    }
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    uint16_t record = colony_record();
    int16_t map_y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + y - 2);
    set_far_byte(far_pointer(SS, text), 0, 0);
    int16_t map_x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + x - 2);
    int16_t type = (int16_t)call_far_function(map_terrain_type, 2, (uint16_t)map_x, (uint16_t)map_y);
    if (type == TERRAIN_OCEAN && (uint8_t)call_far_function(map_region, 2, (uint16_t)map_x, (uint16_t)map_y) != 1)
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_LAKE));
    else
        call_far_function(text_append_terrain_name, 2, text, (uint16_t)type);
    if (call_far_function(map_terrain, 2, (uint16_t)map_x, (uint16_t)map_y) & TERRAIN_RIVER) {
        call_far_function(crt_strcat, 2, text, DESCRIPTION_SEPARATOR_RIVER);
        int major = (call_far_function(map_terrain, 2, (uint16_t)map_x, (uint16_t)map_y) & TERRAIN_MAJOR_RIVER) != 0;
        call_far_function(text_append_table_string, 2, text, data_word(major ? OTHER_NAMES + 4 : OTHER_NAMES + 6));
    }
    /* (the original compares the map position, not the tile, with 2, 2) */
    if ((call_far_function(map_flags, 2, (uint16_t)map_x, (uint16_t)map_y) & (TILE_ROAD | TILE_HAS_SETTLEMENT)) ||
        (map_x == 2 && map_y == 2)) {
        call_far_function(crt_strcat, 2, text, DESCRIPTION_SEPARATOR_ROAD);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_ROAD));
    }
    if (call_far_function(map_flags, 2, (uint16_t)map_x, (uint16_t)map_y) & TILE_UNKNOWN_40) {
        call_far_function(crt_strcat, 2, text, DESCRIPTION_SEPARATOR_PLOWED);
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_PLOWED));
    }
    int16_t pixel_y = (int16_t)(y * 0x18 + 8);
    int16_t width = (int16_t)(tiny_width(text) - 1 + 2);
    int16_t centre = (int16_t)(x * 0x18 + 0xd4);
    int16_t pixel_x = (int16_t)call_far_function(clamp, 3, (uint16_t)(centre - (width >> 1)), 0xc8, (uint16_t)(0x140 - width));
    draw_label(text, pixel_x, pixel_y, width);
    SP = saved;
    return_nothing();
}
