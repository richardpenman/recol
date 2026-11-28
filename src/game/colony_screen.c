/* The colony screen (overlay 02): a 320x200 picture (COLONY.PIK in the background surface) with
 * panels drawn over it. The land around the colony at the top right, the buildings at the left,
 * the colonists not working in the middle, the goods along the bottom, the port and the units
 * outside the colony, and an information panel with three tabs (production, the units there,
 * what is being built). The panel with the keyboard focus blinks.
 *
 * Panels (x, y, width, height on the screen):
 *   buildings 0, 8, 199, 120          land 200, 8, 120, 120 (3 x 3 tiles of 24 pixels)
 *   population 0, 128 ...             port, units present 0x7f ...
 *   information 211, 130, 91, 48      tabs 303, 132, 17, 45
 *   goods 0, 179, 320, 21             title: the status line at the top */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"

/* ---- loading and drawing the whole screen ---- */

LIFTED_FAR(colony_screen_load_picture) /* void (void): COLONY.PIK into the background */
{
    if (call_far_function(picture_load_into_surface, 6, COLONY_SCREEN_PICTURE_NAME, SURFACE_ARGS(BACKGROUND_SURFACE), 1)) {
        AX = 0xffad;
        DX = 2;
        BX = 0x2c;
        call_far_function_popping(error_report, 4, 0, 0, 0, 0);
    }
    return_nothing();
}

/* What is under a part of the screen: the picture. Returns surface_copy_rectangle's result. */
LIFTED_FAR(colony_screen_restore_background) /* int (int x, int y, int width, int height) */
{
    AX = arg_far(0);
    DX = arg_far(1);
    BX = arg_far(2);
    call_far_function_popping(surface_copy_rectangle, 9, arg_far(3), SURFACE_ARGS(SCREEN_SURFACE),
                              SURFACE_ARGS(BACKGROUND_SURFACE));
}

LIFTED_FAR(colony_screen_place_buildings_entry) /* void (void) */
{
    call_far_function(colony_screen_place_buildings, 0);
    return_nothing();
}

LIFTED_FAR(colony_screen_draw) /* void (int show) */
{
    call_far_function(selected_colony_update, 0);
    call_far_function(selected_colony_sort_colonists, 0);
    call_far_function(colony_screen_draw_land_map, 0);
    restore_background(0, 0, 320, 200);
    call_far_function(colony_screen_show_title, 1, 0);
    call_far_function(colony_screen_draw_land, 1, 0);
    call_far_function(colony_screen_draw_population, 1, 0);
    call_far_function(colony_screen_draw_goods, 1, 0);
    call_far_function(colony_screen_draw_info_tabs, 2, 0, 0);
    call_far_function(colony_screen_draw_port, 1, 0);
    call_far_function(colony_screen_draw_info_panel, 1, 0);
    call_far_function(colony_screen_draw_buildings, 1, 0);
    if (arg_far(0))
        show_rectangle(0, 0, 320, 200);
    return_nothing();
}

LIFTED_FAR(colony_screen_reload) /* void (void) */
{
    call_far_function(colony_screen_load_picture, 0);
    call_far_function(colony_screen_draw, 1, 1);
    return_nothing();
}

/* The panel with the focus drawn again, in the other phase of its blinking. */
LIFTED_FAR(colony_screen_blink) /* void (void) */
{
    set_data_word(COLONY_SCREEN_BLINK, data_word(COLONY_SCREEN_BLINK) == 0);
    switch (data_word(COLONY_SCREEN_FOCUS)) {
    case FOCUS_LAND:
        if (!data_byte(COLONY_SCREEN_REDRAW_LAND))
            call_far_function(colony_screen_draw_land, 1, 1);
        break;
    case FOCUS_POPULATION:
        call_far_function(colony_screen_draw_population, 1, 1);
        break;
    case FOCUS_PORT:
        call_far_function(colony_screen_draw_port, 1, 1);
        break;
    case FOCUS_INFORMATION:
        call_far_function(colony_screen_draw_info_panel, 1, 1);
        break;
    case FOCUS_GOODS:
        if (!data_byte(COLONY_SCREEN_REDRAW_GOODS))
            call_far_function(colony_screen_draw_goods, 1, 1);
        break;
    }
    if (data_byte(COLONY_SCREEN_INFO_MODE) == INFO_BUILDING && (colony_byte(COLONY_FLAGS) & COLONY_FLAG_CHOOSE_PRODUCTION))
        call_far_function(colony_screen_draw_change_button, 0);
    return_nothing();
}

static void redraw_panels(int tabs)
{
    set_data_word(COLONY_SCREEN_BLINK, 1);
    call_far_function(selected_colony_recompute, 0);
    call_far_function(colony_screen_draw_population, 1, 1);
    call_far_function(colony_screen_draw_buildings, 1, 1);
    call_far_function(colony_screen_draw_land, 1, 1);
    if (tabs)
        call_far_function(colony_screen_draw_info_tabs, 2, 1, 0);
    call_far_function(colony_screen_draw_info_panel, 1, 1);
    call_far_function(colony_screen_draw_port, 1, 1);
    call_far_function(colony_screen_draw_goods, 1, 1);
    call_far_function(colony_screen_show_title, 1, 1);
}

static void set_clock_long(uint16_t where, uint16_t ticks)
{
    call_far_function(clock_ticks, 0);
    uint32_t time = ((uint32_t)DX << 16 | AX) + ticks;
    set_data_word(where, (uint16_t)time);
    set_data_word((uint16_t)(where + 2), (uint16_t)(time >> 16));
}

/* After a change: everything drawn again; the first time goods run short (with the hints on), a
 * message says so. */
LIFTED_FAR_UNCHECKED(colony_screen_redraw_and_check_shortage) /* void (void) */
{
    redraw_panels(0);
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) && !(data_byte(HEADER_TUTORIAL_SHOWN) & TUTORIAL_SHORTAGE) &&
        (data_word(DEMAND_BEYOND_PRODUCTION) || data_word(DEMAND_BEYOND_STOCK))) {
        BX = COLONY_SHORTAGE_SECTION;
        call_far_function(message_show_game_text, 0);
        set_data_byte(HEADER_TUTORIAL_SHOWN, data_byte(HEADER_TUTORIAL_SHOWN) | TUTORIAL_SHORTAGE);
    }
    set_clock_long(COLONY_SCREEN_BLINK_TIME, 20);
    set_clock_long(COLONY_SCREEN_DRAG_TIME, 8);
    return_nothing();
}

LIFTED_FAR(colony_screen_redraw) /* void (void) */
{
    redraw_panels(1);
    set_clock_long(COLONY_SCREEN_BLINK_TIME, 20);
    return_nothing();
}

/* ---- the status line ---- */

LIFTED_FAR(colony_screen_status_show) /* void (int kind, long duration) */
{
    call_far_function(status_show, 3, arg_far(0), arg_far(1), arg_far(2));
    call_far_function(status_draw, 3, 1, 0, 0);
    return_nothing();
}

LIFTED_FAR(status_append_message_label_2) /* void (int label): COLONY_MESSAGE_LABELS */
{
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(COLONY_MESSAGE_LABELS + 2 * arg_far(0))));
    return_nothing();
}

LIFTED_FAR(colony_screen_status_cargo) /* void (int label, long duration) */
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_message_label_2, 1, arg_far(0));
    call_far_function(colony_screen_status_show, 3, 3, arg_far(1), arg_far(2));
    return_nothing();
}

/* "Loading <goods>" or "Unloading <goods>". */
LIFTED_FAR(colony_screen_status_transfer) /* void (int cargo, int unused, int loading) */
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_message_label_2, 1, arg_far(2) ? LABEL_LOADING : LABEL_UNLOADING);
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(CARGO_NAMES + 2 * arg_far(0))));
    call_far_function(colony_screen_status_show, 3, 1, 0, 0);
    return_nothing();
}

/* The colony's name, the season and year, and the treasury at the top (the computer players'
 * colonies, when the debug view shows them: their plans). */
LIFTED_FAR(colony_screen_show_title) /* void (int kind) */
{
    uint16_t kind = arg_far(0);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x54);
    FarPointer far_text = far_pointer(SS, text);
    uint8_t nation = colony_byte(COLONY_NATION);
    int human = nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
    if (!human && !data_word(COLONY_SCREEN_VIEW_ONLY) && !data_byte(QUIT_REQUESTED)) {
        set_far_byte(far_text, 0, 0);
        call_far_function(text_append_binary_byte, 3, text, SS, colony_byte(0x1b));
        call_far_function(text_append_space, 1, text);
        for (int16_t i = 0; i < 4; i++) {
            if (i == 1) {
                int8_t cargo = (int8_t)colony_byte(0x8d);
                call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
            } else {
                call_far_function(text_append_number, 3, text, SS, (uint16_t)(int8_t)colony_byte((uint16_t)(0x8c + i)));
            }
            call_far_function(text_append_space, 1, text);
        }
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_AI_PLAN));
        call_far_function(text_append_space, 1, text);
        int16_t region = (int16_t)call_far_function(map_land_region, 2, colony_byte(COLONY_X), colony_byte(COLONY_Y));
        call_far_function(text_append_number, 3, text, SS, (uint16_t)region);
        call_far_function(text_append_colon, 1, text);
        call_far_function(text_append_number, 3, text, SS,
                          data_byte((uint16_t)(AI_REGION_VALUES + nation * 16 + region)));
    } else {
        call_far_function(crt_strcpy, 2, text, (uint16_t)(colony_record() + COLONY_NAME));
        call_far_function(text_append_full_stop, 1, text);
        call_far_function(text_append_space, 1, text);
        call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(SEASON_NAMES + 2 * data_word(SEASON))));
        call_far_function(text_append_comma, 1, text);
        call_far_function(text_append_number, 3, text, SS, data_word(YEAR));
        call_far_function(text_append_full_stop, 1, text);
    }
    call_far_function(string_table_entry_far, 1, data_word(LABEL_TREASURY));
    call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
    call_far_function(text_append_space, 1, text);
    call_far_function(text_append_nation_gold, 2, nation, text);
    call_far_function(status_draw, 3, kind, text, SS);
    SP = saved;
    return_nothing();
}

/* ---- the land ---- */

/* The map around the colony drawn small, enlarged into the background, with the special
 * resources of the tiles in the colony's reach. */
LIFTED_FAR(colony_screen_draw_land_map) /* void (void) */
{
    uint16_t record = colony_record();
    set_data_word(VIEW_CENTRE_X, data_byte((uint16_t)(record + COLONY_X)));
    set_data_word(VIEW_CENTRE_Y, data_byte((uint16_t)(record + COLONY_Y)));
    DX = call_far_function(selected_colony_town_hall_level, 0);
    AX = data_byte((uint16_t)(colony_record() + COLONY_NATION));
    call_far_function(map_view_draw_small, 0);
    call_far_function(map_view_draw_all_colonies, 0);
    call_far_function(map_view_draw_all_villages, 0);
    call_far_function(surface_copy_enlarged_dithered, 14, SURFACE_ARGS(BACKGROUND_SURFACE),
                      SURFACE_ARGS(BACKGROUND_SURFACE), 0, 0, 200, 8, 80, 80);
    int16_t level = (int16_t)call_far_function(selected_colony_town_hall_level, 0);
    int16_t tiles = data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + level));
    for (int16_t tile = 0; tile < tiles; tile++) {
        int8_t dx = (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile));
        int8_t dy = (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile));
        record = colony_record();
        int16_t y = (int16_t)(dy + data_byte((uint16_t)(record + COLONY_Y)));
        int16_t x = (int16_t)(dx + data_byte((uint16_t)(record + COLONY_X)));
        if (!call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y))
            continue;
        uint8_t nation = colony_byte(COLONY_NATION);
        if (nation < EUROPEAN_NATION_COUNT) {
            uint8_t visibility = (uint8_t)call_far_function(map_visibility, 2, (uint16_t)x, (uint16_t)y);
            if (!(visibility & (0x10 << colony_byte(COLONY_NATION))))
                continue;
        }
        int16_t resource = (int16_t)call_far_function(map_special_resource, 2, (uint16_t)x, (uint16_t)y);
        if (resource == -1)
            continue;
        draw_sprite_on(BACKGROUND_SURFACE, PHYS0_SPRITES, (int16_t)(resource + 0x5a), (int16_t)(dx * 24 + 0xfc),
                       (int16_t)(dy * 24 + 0x3c));
    }
    return_nothing();
}

/* The 3 x 3 tiles: what each makes and who works it, the tiles another colony works, the native
 * land, foreign soldiers, the cursor. */
LIFTED_FAR(colony_screen_draw_land) /* void (int show) */
{
    uint16_t show = arg_far(0);
    uint16_t saved = SP;
    uint16_t job_pointer = stack_reserve(2);
    set_data_word(ICON_ROW_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS));
    call_far_function(fill_with_background_pattern, 9, SURFACE_ARGS(SCREEN_SURFACE), 200, 8, 120, 120,
                      data_byte(LAND_PANEL_PATTERN));
    restore_background(0xe0, 0x20, 0x48, 0x48);
    outline_rectangle(0xc7, 7, 0x140, 0x80, 0);
    outline_rectangle(0xdf, 0x1f, 0x128, 0x68, 0);
    for (int16_t y = 0; y < 5; y++) {
        for (int16_t x = 0; x < 5; x++) {
            int16_t pixel_x = (int16_t)(x * 24 + 200), pixel_y = (int16_t)(y * 24 + 8);
            if (x == 0 || y == 0 || x == 4 || y == 4)
                continue;
            uint8_t reach = data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * x + y));
            if (reach & REACH_WORKED_BY_OTHER_COLONY)
                outline_rectangle(pixel_x, pixel_y, (int16_t)(pixel_x + 0x17), (int16_t)(pixel_y + 0x17), 0xc);
            if (reach == 0 && (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + 5 * x + y)) >= 0)
                draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x6d, (int16_t)(pixel_x + 8), (int16_t)(pixel_y + 4));
            if (reach & REACH_FORTIFIED_FOREIGNERS) {
                uint16_t record = colony_record();
                AX = (uint16_t)(data_byte((uint16_t)(record + COLONY_X)) + x - 2);
                DX = (uint16_t)(data_byte((uint16_t)(record + COLONY_Y)) + y - 2);
                int16_t unit = (int16_t)call_far_function(unit_stack_at, 0);
                while (unit >= 0) {
                    uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
                    if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ATTACK)) > 1)
                        break;
                    AX = (uint16_t)unit;
                    unit = (int16_t)call_far_function(unit_next_on_tile, 0);
                }
                if (unit >= 0) {
                    AX = (uint16_t)unit;
                    DX = 0xe0;
                    BX = (uint16_t)(pixel_x + 4);
                    call_far_function_popping(unit_draw, 3, 100, 16, (uint16_t)(pixel_y + 4));
                }
            }
            if (reach & REACH_COLONY_TILE) {
                draw_icon_row(0x17, data_byte(COLONY_TILE_FOOD), pixel_x, pixel_y, 0x18, 0x10, 0);
                if ((int8_t)data_byte(COLONY_TILE_OTHER_CARGO) >= 0)
                    draw_icon_row((int16_t)((int8_t)data_byte(COLONY_TILE_OTHER_CARGO) + 0x17),
                                  (int8_t)data_byte(COLONY_TILE_OTHER_AMOUNT), pixel_x, (int16_t)(pixel_y + 0xd),
                                  0x18, 0x10, 0);
            }
            int16_t production = (int16_t)call_far_function(selected_colony_tile_production, 4, (uint16_t)x,
                                                             (uint16_t)y, job_pointer, 1);
            int16_t job = (int16_t)data_word(job_pointer);
            int16_t icon = (int16_t)(job + 0x17);
            int16_t worker = (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)x, (uint16_t)y);
            if ((int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)worker) == 8)
                icon = 0x3a;    /* a fisherman: fish */
            if (production > 0) {
                draw_icon_row(icon, production, pixel_x, pixel_y, 0x18, production > 2 ? 0x10 : 0x18, 0);
            } else if (job >= 0) {
                int16_t width = icon_width((int16_t)(job + 0x17));
                draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, icon, (int16_t)(pixel_x + ((0x10 - width) >> 1)),
                               (int16_t)(pixel_y + 1));
                draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, 0x41, pixel_x, pixel_y);
            }
            if (job >= 0)
                draw_icon_with_shadow((int16_t)call_far_function(selected_colony_colonist_icon, 1, (uint16_t)worker),
                                      (int16_t)(pixel_x + 0xc), (int16_t)(pixel_y + 6), 3);
            if (data_word(COLONY_SCREEN_VIEW_ONLY))
                continue;
            worker = (int8_t)call_far_function(selected_colony_tile_worker, 2, (uint16_t)x, (uint16_t)y);
            if (data_word(COLONY_SCREEN_SELECTED_COLONIST) == (uint16_t)worker &&
                (!data_word(MOUSE_PREVIOUS_BUTTONS) || data_word(COLONY_SCREEN_MOUSE_AREA) != AREA_POPULATION))
                outline_rectangle(pixel_x, pixel_y, (int16_t)(pixel_x + 0x17), (int16_t)(pixel_y + 0x17), 0xa);
            int cursor;
            if ((data_word(COLONY_SCREEN_BLINK) || data_word(MOUSE_PREVIOUS_BUTTONS)) &&
                data_word(COLONY_SCREEN_FOCUS) == FOCUS_LAND)
                cursor = 1;
            else
                cursor = data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_POPULATION &&
                         (uint8_t)call_far_function(selected_colony_tile_worker, 2,
                                                    data_word(COLONY_SCREEN_LAND_CURSOR_X),
                                                    data_word(COLONY_SCREEN_LAND_CURSOR_Y)) ==
                             data_byte(COLONY_SCREEN_PRESSED_COLONIST);
            if (cursor && x == (int16_t)data_word(COLONY_SCREEN_LAND_CURSOR_X) &&
                y == (int16_t)data_word(COLONY_SCREEN_LAND_CURSOR_Y))
                outline_rectangle(pixel_x, pixel_y, (int16_t)(pixel_x + 0x17), (int16_t)(pixel_y + 0x17), 0xf);
        }
    }
    set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
    SP = saved;
    if (show)
        show_rectangle(200, 8, 120, 120);
    return_nothing();
}

/* ---- the buildings ---- */

/* The units on the colony's tile that could join it, in a row from (x, y) (the argument moves
 * along). */
LIFTED_FAR(colony_screen_draw_tile_colonists) /* void (int x, int y, int count) */
{
    uint16_t x_argument = (uint16_t)(SP + 4), y = arg_far(1), count = arg_far(2);
    uint16_t saved = SP;
    uint16_t spacing_pointers = stack_reserve(4);
    int8_t width = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_ROW_WIDTH + 3));
    AX = 0x67;
    DX = BX = count;
    int16_t spacing = (int16_t)call_far_function_popping(icon_row_spacing, 7, 2, spacing_pointers,
                                                         (uint16_t)(spacing_pointers + 2), (uint16_t)width,
                                                         (uint16_t)width, y, x_argument);
    int16_t shown = 0;
    AX = colony_byte(COLONY_X);
    DX = colony_byte(COLONY_Y);
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        if (call_far_function(unit_can_join_colony, 1, (uint16_t)unit) &&
            ++shown <= (int16_t)data_word(SELECTED_COLONY_TILE_COLONISTS)) {
            call_far_function(unit_job, 1, (uint16_t)unit);
            uint16_t number = call_far_function(selected_colony_tile_colonist_number, 1, (uint16_t)unit);
            int16_t icon = (int16_t)call_far_function(selected_colony_colonist_icon, 1, number);
            int16_t x = (int16_t)RW(SS, x_argument), y = (int16_t)RW(SS, (uint16_t)(x_argument + 2));
            draw_icon_with_shadow(icon, x, y, 7);
            if (shown_selected_colonist() == number)
                outline_rectangle((int16_t)(x - 1), (int16_t)(y + 1), (int16_t)(x + icon_width(icon) + 2),
                                  (int16_t)(icon_height(icon) + y), 0xa);
            WW(SS, x_argument, (uint16_t)(RW(SS, x_argument) + spacing));
        }
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    SP = saved;
    return_nothing();
}

/* The colonists working in a building, in a row from (x, y) (the argument moves along). */
LIFTED_FAR(colony_screen_draw_building_workers) /* void (int job, int x, int y, int layout) */
{
    uint16_t x_argument = (uint16_t)(SP + 6);
    int16_t job = (int16_t)arg_far(0), y = (int16_t)arg_far(2);
    uint16_t layout = arg_far(3);
    uint16_t saved = SP;
    uint16_t spacing_pointers = stack_reserve(4);
    int16_t count = (int16_t)call_far_function(selected_colony_count_job, 1, (uint16_t)job);
    int8_t width = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_ROW_WIDTH + layout));
    AX = (uint16_t)(job + 0x52);
    DX = BX = (uint16_t)count;
    int16_t spacing = (int16_t)call_far_function_popping(icon_row_spacing, 7, 2, spacing_pointers,
                                                         (uint16_t)(spacing_pointers + 2), (uint16_t)width,
                                                         (uint16_t)width, (uint16_t)y, x_argument);
    for (int16_t colonist = 0; colonist < (int8_t)colony_byte(COLONY_POPULATION); colonist++) {
        if ((int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)colonist) != job)
            continue;
        int16_t icon = (int16_t)call_far_function(selected_colony_colonist_icon, 1, (uint16_t)colonist);
        int16_t x = (int16_t)RW(SS, x_argument);
        draw_icon_with_shadow(icon, x, (int16_t)(y + 1), 7);
        if (shown_selected_colonist() == (uint16_t)colonist)
            outline_rectangle((int16_t)(x - 1), (int16_t)(y + 2), (int16_t)(x + icon_width(icon) + 2),
                              (int16_t)(icon_height(icon) + y + 1), 0xa);
        WW(SS, x_argument, (uint16_t)(RW(SS, x_argument) + spacing));
    }
    SP = saved;
    return_nothing();
}

/* What a building makes (the amount), with the cargo (or -1) and its icon. */
LIFTED_FAR(selected_colony_building_output) /* int (int building, int *cargo, int *icon, int *crossed) */
{
    int16_t building = (int16_t)arg_far(0);
    int16_t cargo = -1, amount = 0, icon = 0;
    if (building == PRINTING_PRESS || building == NEWSPAPER) {
        amount = data_byte(EXTRA_BELLS);
        icon = 0x3f;
    } else if (building == STABLE) {
        amount = (int16_t)data_word((uint16_t)(PRODUCTION + 2 * HORSES));
        icon = 0x1f;
    } else {
        int16_t job = (int16_t)call_far_function(building_job, 1, (uint16_t)building);
        if (job >= 0 && (int16_t)call_far_function(selected_colony_building_workers, 1, (uint16_t)building) >= 0) {
            switch (job) {
            case MASTER_DISTILLER: case MASTER_TOBACCONIST: case MASTER_WEAVER: case MASTER_FUR_TRADER:
            case MASTER_BLACKSMITH: case MASTER_GUNSMITH:
                cargo = job;    /* rum ... muskets: the same numbers */
                icon = (int16_t)(job + 0x17);
                break;
            case MASTER_CARPENTER:
                cargo = PRODUCTION_HAMMERS;
                icon = 0x37;
                break;
            case FIREBRAND_PREACHER:
                cargo = PRODUCTION_CROSSES;
                icon = 0x39;
                break;
            case ELDER_STATESMAN:
                cargo = PRODUCTION_BELLS;
                icon = 0x3f;
                break;
            }
            if (cargo > 0)
                amount = (int16_t)data_word((uint16_t)(PRODUCTION + 2 * cargo));
            if (job == ELDER_STATESMAN)
                amount = (int16_t)(amount - data_byte(EXTRA_BELLS));
        }
    }
    if (arg_far(1))
        set_data_word(arg_far(1), (uint16_t)cargo);
    if (arg_far(2))
        set_data_word(arg_far(2), (uint16_t)icon);
    if (arg_far(3))
        set_data_word(arg_far(3), 0);
    AX = (uint16_t)amount;
}

/* A building at (x, y) with what it makes and who works in it; the warehouse's and the custom
 * house's levels. The layout (BUILDING_LAYOUT_*) places them. The argument changes (a warehouse
 * with a stable is drawn as the stable and back). */
LIFTED_FAR(colony_screen_draw_building) /* void (int building, int x, int y, int layout) */
{
    int16_t x = (int16_t)arg_far(1), y = (int16_t)arg_far(2);
    uint16_t layout = arg_far(3);
    uint16_t building_argument = (uint16_t)(SP + 4);   /* (changed in place) */
    uint16_t saved = SP;
    uint16_t locals = stack_reserve(0x10);
    uint16_t number_text = stack_reserve(0x0a);
    int16_t row_offset = 0;
    set_data_word(ICON_ROW_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS));
    int16_t sprite = (int16_t)(RW(SS, building_argument) + 1);
    if (RW(SS, building_argument) == STOCKADE && !has_building(STOCKADE))
        sprite = 0x11;
    if (RW(SS, building_argument) == WAREHOUSE || RW(SS, building_argument) == STABLE) {
        if (!has_building(WAREHOUSE))
            sprite = 0x2f;
        else if (has_building(STABLE))
            sprite = 0x30;
    }
    draw_sprite_on(SCREEN_SURFACE, BUILDING_SPRITES, sprite, x, y);
    int16_t job = (int16_t)call_far_function(building_job, 1, RW(SS, building_argument));
    if (RW(SS, building_argument) == WAREHOUSE && has_building(STABLE))
        WW(SS, building_argument, STABLE);
    int16_t building = (int16_t)RW(SS, building_argument);
    if (job >= 0 || building == PRINTING_PRESS || building == NEWSPAPER || building == STABLE) {
        int16_t workers = (int16_t)call_far_function(selected_colony_building_workers, 1, (uint16_t)building);
        int16_t amount = (int16_t)call_far_function(selected_colony_building_output, 4, (uint16_t)building, locals,
                                                    (uint16_t)(locals + 2), (uint16_t)(locals + 4));
        if (building == STABLE)
            row_offset = 9;
        if (amount != 0) {
            int8_t width = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_OUTPUT_WIDTH + layout));
            draw_icon_row((int16_t)data_word((uint16_t)(locals + 2)), amount,
                          (int16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_OUTPUT_X + layout)) + x),
                          (int16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_OUTPUT_Y + layout)) + y + row_offset),
                          width, width, (int16_t)data_word((uint16_t)(locals + 4)));
        }
        if (workers > 0) {
            call_far_function(building_base_level, 1, (uint16_t)building);
            call_far_function(colony_screen_draw_building_workers, 4, (uint16_t)job,
                              (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_X + layout)) + x),
                              (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_Y + layout)) + y), layout);
        } else if (workers < 0 && call_far_function(building_base_level, 1, (uint16_t)building) == 0) {
            call_far_function(colony_screen_draw_tile_colonists, 3,
                              (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_X + layout)) + x),
                              (uint16_t)((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WORKERS_Y + layout)) + y),
                              (uint16_t)-workers);
        }
    }
    if (RW(SS, building_argument) == STABLE && has_building(WAREHOUSE))
        WW(SS, building_argument, WAREHOUSE);
    int16_t level = 0;
    if (RW(SS, building_argument) == WAREHOUSE)
        level = colony_byte(COLONY_STORAGE_LEVEL);
    if (RW(SS, building_argument) == CAPITOL)
        level = colony_byte(COLONY_UNKNOWN_96);
    if (level > 1) {
        call_far_function(crt_itoa, 3, (uint16_t)level, number_text, 10);
        call_far_function(tiny_text_draw_colored, 5, number_text, SS,
                          (uint16_t)(((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_WIDTH + layout)) >> 1) + x - 1),
                          (uint16_t)(((int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_HEIGHT + layout)) >> 1) + y - 3), 0xf);
    }
    set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
    SP = saved;
    return_nothing();
}

/* An empty lot. */
LIFTED_FAR(colony_screen_draw_building_sprite) /* void (int x, int y, int layout) */
{
    int8_t sprite = (int8_t)data_byte((uint16_t)(BUILDING_LAYOUT_EMPTY_SPRITE + arg_far(2)));
    if (sprite)
        draw_sprite_on(SCREEN_SURFACE, BUILDING_SPRITES, sprite, (int16_t)arg_far(0), (int16_t)arg_far(1));
    return_nothing();
}

LIFTED_FAR(colony_screen_draw_buildings) /* void (int show) */
{
    outline_rectangle(-1, 7, 0xc7, 0x80, 0);
    call_far_function(fill_with_colony_pattern, 9, SURFACE_ARGS(SCREEN_SURFACE), 0, 8, 0xc7, 0x78, 7);
    for (int16_t slot = 0; slot < BUILDING_SLOTS; slot++) {
        int16_t x = (int16_t)data_word((uint16_t)(BUILDING_SLOT_POSITIONS + 4 * slot));
        int16_t y = (int16_t)(data_word((uint16_t)(BUILDING_SLOT_POSITIONS + 4 * slot + 2)) + 8);
        uint8_t layout = data_byte((uint16_t)(BUILDING_SLOT_LAYOUTS + slot));
        int8_t building = (int8_t)data_byte((uint16_t)(BUILDING_SLOT_BUILDINGS + slot));
        if (building < 0)
            call_far_function(colony_screen_draw_building_sprite, 3, (uint16_t)x, (uint16_t)y, layout);
        else
            call_far_function(colony_screen_draw_building, 4, (uint16_t)building, (uint16_t)x, (uint16_t)y, layout);
    }
    if (arg_far(0))
        show_rectangle(0, 8, 0xc7, 0x78);
    return_nothing();
}

/* Where the buildings go: each layout (size) has its slots; the levels of a building share a
 * place, the places of a layout dealt out at random (seeded by the colony: always the same). */
LIFTED_FAR(colony_screen_place_buildings) /* void (void) */
{
    int16_t family_place[BUILDING_SLOTS], layout_used[5];
    call_far_function(selected_colony_seed_random, 0);
    for (int16_t i = 0; i < BUILDING_SLOTS; i++) {
        set_data_byte((uint16_t)(BUILDING_PLACE_SLOTS + i), 0xff);
        set_data_byte((uint16_t)(BUILDING_SLOT_BUILDINGS + i), 0xff);
        family_place[i] = -1;
    }
    for (int16_t i = 0; i < 5; i++)
        layout_used[i] = 0;
    for (int16_t layout = 0; layout < 5; layout++)
        for (int16_t k = 0; k < data_byte((uint16_t)(BUILDING_LAYOUT_SLOT_COUNTS + layout)); k++)
            set_data_byte((uint16_t)(BUILDING_SLOT_LAYOUTS + data_byte((uint16_t)(BUILDING_LAYOUT_FIRST_SLOTS + layout)) + k),
                          (uint8_t)layout);
    for (int16_t slot = 0; slot < BUILDING_SLOTS; slot++) {
        uint8_t layout = data_byte((uint16_t)(BUILDING_SLOT_LAYOUTS + slot));
        uint16_t first = data_byte((uint16_t)(BUILDING_LAYOUT_FIRST_SLOTS + layout));
        uint16_t count = data_byte((uint16_t)(BUILDING_LAYOUT_SLOT_COUNTS + layout));
        uint16_t place;
        do
            place = (uint16_t)(call_far_function(random_between, 2, 0, (uint16_t)(count - 1)) + first);
        while ((int8_t)data_byte((uint16_t)(BUILDING_PLACE_SLOTS + place)) >= 0);
        set_data_byte((uint16_t)(BUILDING_PLACE_SLOTS + place), (uint8_t)slot);
    }
    for (int16_t building = 0; building < BUILDING_COUNT; building++) {
        uint16_t record = (uint16_t)(BUILDINGS + building * BUILDING_SIZE);
        int8_t family = (int8_t)data_byte((uint16_t)(record + BUILDING_FAMILY));
        if (family_place[family] < 0) {
            int8_t layout = (int8_t)data_byte((uint16_t)(record + BUILDING_SIZE_CLASS));
            family_place[family] = (int16_t)(layout_used[layout]++ +
                                             data_byte((uint16_t)(BUILDING_LAYOUT_FIRST_SLOTS + layout)));
        }
    }
    for (int16_t building = 0; building < BUILDING_COUNT; building++) {
        if (!has_building(building) && building != 0)
            continue;
        int8_t family = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_FAMILY));
        int8_t slot = (int8_t)data_byte((uint16_t)(BUILDING_PLACE_SLOTS + family_place[family]));
        set_data_byte((uint16_t)(BUILDING_SLOT_BUILDINGS + slot), (uint8_t)building);
    }
    return_nothing();
}

/* The colonists sorted by job (with their specialties and experience), the selected colonist and
 * the tiles' workers renumbered. The original's frame is kept: with no colonist selected (-1) it
 * reads the byte below its table (the loop counter's high byte: 0). */
LIFTED_FAR(selected_colony_sort_colonists) /* void (void) */
{
    if ((int8_t)colony_byte(COLONY_POPULATION) < 2) {
        return_nothing();
        return;
    }
    uint16_t saved = SP;
    uint16_t frame = (uint16_t)(SP - 2);    /* the original's BP */
    uint16_t order = (uint16_t)(frame - 0xa4), specialties = (uint16_t)(frame - 0x84),
             jobs = (uint16_t)(frame - 0x64), counter = (uint16_t)(frame - 0x44), place = (uint16_t)(frame - 0x42),
             experience = (uint16_t)(frame - 0x22);
    WW(SS, frame, BP);
    WW(SS, (uint16_t)(frame - 0xa6), DI);
    WW(SS, (uint16_t)(frame - 0xa8), SI);
    SP = (uint16_t)(frame - 0xa8);
    int16_t i;
    for (i = 0; i < (int8_t)colony_byte(COLONY_POPULATION); i++) {
        WB(SS, (uint16_t)(order + i), (uint8_t)i);
        WB(SS, (uint16_t)(specialties + i), colony_byte((uint16_t)(COLONY_SPECIALTIES + i)));
        WB(SS, (uint16_t)(experience + i), (uint8_t)call_far_function(selected_colony_colonist_experience, 1, (uint16_t)i));
        WB(SS, (uint16_t)(jobs + i), colony_byte((uint16_t)(COLONY_JOBS + i)));
    }
    AX = (uint16_t)(int8_t)colony_byte(COLONY_POPULATION);
    call_far_function_popping(sort_byte_keys_with_bytes, 4, jobs, SS, order, SS);
    for (i = 0; i < (int8_t)colony_byte(COLONY_POPULATION); i++)
        WB(SS, (uint16_t)(place + RB(SS, (uint16_t)(order + i))), (uint8_t)i);
    for (i = 0; i < (int8_t)colony_byte(COLONY_POPULATION); i++) {
        uint8_t new_place = RB(SS, (uint16_t)(place + i));
        set_data_byte((uint16_t)(colony_record() + COLONY_SPECIALTIES + new_place), RB(SS, (uint16_t)(specialties + i)));
        set_data_byte((uint16_t)(colony_record() + COLONY_JOBS + i), RB(SS, (uint16_t)(jobs + i)));
        call_far_function(selected_colony_set_colonist_experience, 2, new_place, RB(SS, (uint16_t)(experience + i)));
    }
    WW(SS, counter, (uint16_t)i);
    set_data_word(COLONY_SCREEN_SELECTED_COLONIST,
                  RB(SS, (uint16_t)(place + data_word(COLONY_SCREEN_SELECTED_COLONIST))));
    for (i = 0; i < COLONY_TILES; i++) {
        int8_t worker = (int8_t)colony_byte((uint16_t)(COLONY_TILE_WORKERS + i));
        if (worker >= 0)
            set_data_byte((uint16_t)(colony_record() + COLONY_TILE_WORKERS + i), RB(SS, (uint16_t)(place + worker)));
    }
    SP = saved;
    return_nothing();
}

/* ---- the information panel and its tabs ---- */

LIFTED_FAR(colony_screen_draw_info_panel) /* void (int show) */
{
    restore_background(0xd3, 0x82, 0x5b, 0x30);
    switch (data_byte(COLONY_SCREEN_INFO_MODE)) {
    case INFO_SUMMARY:
        call_far_function(colony_screen_draw_production_summary, 0);
        break;
    case INFO_UNITS:
        call_far_function(colony_screen_draw_units_present, 0);
        break;
    case INFO_BUILDING:
        call_far_function(colony_screen_draw_production, 0);
        break;
    }
    if (arg_far(0))
        show_rectangle(0xd3, 0x82, 0x5b, 0x30);
    return_nothing();
}

/* A tab's icon size and the tabs' total height. */
LIFTED_FAR(colony_screen_tab_metrics) /* void (int count, int icon, int *width, int *height, int *total) */
{
    int16_t icon = (int16_t)arg_far(1);
    int16_t height = icon_height(icon);
    set_data_word(arg_far(2), (uint16_t)icon_width(icon));
    set_data_word(arg_far(3), (uint16_t)height);
    AX = (uint16_t)((height + 2) * (int16_t)arg_far(0) - 2);
    set_data_word(arg_far(4), AX);
    return_nothing();
}

LIFTED_FAR(colony_screen_draw_info_tabs) /* void (int show, int pressed) */
{
    restore_background(0x12f, 0x84, 0x11, 0x2d);
    if (!data_word(COLONY_SCREEN_VIEW_ONLY))
        call_far_function(colony_screen_draw_tab_icons, 3,
                          arg_far(1) ? data_byte(COLONY_SCREEN_INFO_TAB_PRESSED) : data_byte(COLONY_SCREEN_INFO_MODE), 3,
                          0x44);
    if (arg_far(0))
        show_rectangle(0x12f, 0x84, 0x11, 0x2d);
    return_nothing();
}

/* The "CHANGE" button of what is being built, blinking with the focus. */
LIFTED_FAR(colony_screen_draw_change_button) /* void (void) */
{
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_INFORMATION) {
        return_nothing();
        return;
    }
    restore_background(0x10e, 0x8a, 0x1e, 9);
    call_far_function(colony_screen_draw_button, 4, data_word(LABEL_CHANGE), 0x10e, 0x8a,
                      (data_word(COLONY_SCREEN_BLINK) == 0) | 2);
    show_rectangle(0x10e, 0x8a, 0x1e, 9);
    return_nothing();
}

/* A button's size for its label (string table index). */
LIFTED_FAR(colony_screen_button_size) /* void (int label, int *width, int *height) */
{
    call_far_function(string_table_entry_far, 1, arg_far(0));
    int16_t width = (int16_t)call_far_function(tiny_text_width, 2, AX, DX);
    FarPointer font = data_far_pointer(TINY_FONT);
    set_data_word(arg_far(1), (uint16_t)(width + 6));
    set_data_word(arg_far(2), (uint16_t)(far_byte(font, 0) - 1 + 4));
    return_nothing();
}

/* Where a ship's cargo hold is drawn in the port. */
LIFTED_FAR(colony_screen_carrier_slot_position) /* void (int hold, int *x, int *y, int *width, int *height) */
{
    set_data_word(arg_far(1), (uint16_t)(arg_far(0) * 12 + 0x7f));
    set_data_word(arg_far(2), 0xa5);
    set_data_word(arg_far(3), 0xa);
    set_data_word(arg_far(4), 0x16);
    AX = (uint16_t)(arg_far(0) * 12 + 0x7f);
    return_nothing();
}

/* A frame around a cargo's cell in the goods row. */
LIFTED_FAR(colony_screen_outline_goods_cell) /* void (int cargo, char colour) */
{
    int16_t x = (int16_t)(arg_far(0) * 19 + 1);
    if (!data_word(COLONY_SCREEN_VIEW_ONLY))
        outline_rectangle((int16_t)(x - 1), 0xb3, (int16_t)(x + 0x12), 0xc7, (uint8_t)arg_far(1));
    return_nothing();
}

/* ---- the mouse and the keys ---- */

LIFTED_FAR_UNCHECKED(colony_screen_drag_colonist) /* void (int colonist) */
{
    uint16_t colonist = arg_far(0);
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = call_far_function(selected_colony_colonist_icon, 1, colonist);
    DX = 1;
    call_far_function_popping(mouse_pointer_set_image_centred, 2, sheet.offset, sheet.segment);
    set_data_word(COLONY_SCREEN_DRAGGING, 1);
    set_data_word(COLONY_SCREEN_MOUSE_AREA, AREA_DRAGGED_COLONIST);
    set_data_word(COLONY_SCREEN_SELECTED_COLONIST, colonist);
    set_data_word(COLONY_SCREEN_PRESSED_COLONIST, colonist);
    call_far_function(colony_screen_redraw_and_check_shortage, 0);
    return_nothing();
}

LIFTED_FAR(colony_screen_drag_goods) /* void (int cargo, int amount) */
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = (uint16_t)(((int16_t)arg_far(1) >= 100 ? 0x17 : 0x27) + arg_far(0));
    DX = 0;
    call_far_function_popping(mouse_pointer_set_image_centred, 2, sheet.offset, sheet.segment);
    set_data_word(COLONY_SCREEN_DRAGGING, 1);
    set_data_word(COLONY_SCREEN_MOUSE_AREA, AREA_DRAGGED_GOODS);
    return_nothing();
}

LIFTED_FAR(colony_screen_end_drag) /* void (void) */
{
    if (data_word(COLONY_SCREEN_DRAGGING)) {
        FarPointer arrow = data_far_pointer(MOUSE_ARROW_SPRITES);
        AX = 1;
        call_far_function_popping(mouse_pointer_set_image, 2, arrow.offset, arrow.segment);
        set_data_word(COLONY_SCREEN_DRAGGING, 0);
    }
    return_nothing();
}

LIFTED_FAR(colony_screen_set_job_tile) /* void (int x, int y) */
{
    set_data_word(COLONY_SCREEN_JOB_TILE_SET, 1);
    set_data_word(COLONY_SCREEN_JOB_TILE_X, arg_far(0));
    set_data_word(COLONY_SCREEN_JOB_TILE_Y, arg_far(1));
    return_nothing();
}

LIFTED_FAR(colony_screen_click_exit) /* void (void) */
{
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_EXIT && data_word(MOUSE_RELEASED))
        set_data_word(COLONY_SCREEN_RUNNING, 0);
    return_nothing();
}

LIFTED_FAR_UNCHECKED(colony_screen_toggle_numbers) /* void (void) */
{
    if (data_word(MOUSE_RELEASED)) {
        set_data_byte(COLONY_SCREEN_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS) == 0);
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
    }
    return_nothing();
}

/* A click on the information panel: what it does depends on what it shows. */
LIFTED_FAR_UNCHECKED(colony_screen_click_info_panel) /* void (void) */
{
    switch (data_byte(COLONY_SCREEN_INFO_MODE)) {
    case INFO_SUMMARY:
        call_far_function(colony_screen_toggle_numbers, 0);
        break;
    case INFO_UNITS:
        call_far_function(colony_screen_click_units_present, 0);
        break;
    case INFO_BUILDING:
        call_far_function(colony_screen_click_production, 0);
        break;
    }
    return_nothing();
}

/* A click on the colony's name: a new name. */
LIFTED_FAR_UNCHECKED(colony_screen_rename_colony) /* void (void) */
{
    if (data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_NAME && data_word(MOUSE_RELEASED)) {
        AX = COLONY_NAME_SECTION;
        BX = GAME_TEXT_FILE;
        DX = (uint16_t)(colony_record() + COLONY_NAME);
        call_far_function_popping(message_show_text_input, 1, 0x17);
        if (call_far_function(crt_strlen, 1, MESSAGE_INPUT_TEXT)) {
            call_far_function(crt_strcpy, 2, (uint16_t)(colony_record() + COLONY_NAME), MESSAGE_INPUT_TEXT);
            call_far_function(colony_screen_redraw, 0);
        }
    }
    return_nothing();
}

/* The mouse: the area under it at a press (kept while the button is held), then that area's
 * handler. */
LIFTED_FAR_UNCHECKED(colony_screen_handle_mouse) /* void (void) */
{
    if (data_word(MOUSE_PRESSED) || !data_word(MOUSE_ACTIVE)) {
        uint16_t area = call_far_function(colony_screen_area_at_mouse, 0);
        set_data_word(COLONY_SCREEN_MOUSE_AREA, area);
        set_data_word(COLONY_SCREEN_MOUSE_AREA_COPY, area);
    }
    int16_t area = (int16_t)data_word(COLONY_SCREEN_MOUSE_AREA);
    if (area == AREA_DRAGGED_COLONIST || area == AREA_DRAGGED_GOODS) {
        /* dropped where? the land, population and buildings take colonists, the goods and the
         * port goods */
        area = (int16_t)call_far_function(colony_screen_area_at_mouse, 0);
        uint16_t dragged = data_word(COLONY_SCREEN_MOUSE_AREA);
        int takes;
        if (area == AREA_PORT || area == AREA_GOODS)
            takes = dragged == AREA_DRAGGED_GOODS;
        else if ((uint16_t)area <= AREA_BUILDINGS)
            takes = dragged == AREA_DRAGGED_COLONIST;
        else
            takes = 0;
        if (!takes)
            area = 0x14;
    }
    if (!data_word(MOUSE_ACTIVE)) {
        /* hovering over the buildings, goods or land describes them, unless that option is off
           (COLONY_REPORT_OPTIONS' bits 2 and 1) */
        if (area == AREA_BUILDINGS) {
            if (data_byte(COLONY_REPORT_OPTIONS) & 2) {
                return_nothing();
                return;
            }
        } else if (area == AREA_GOODS || area == AREA_LAND) {
            if (data_byte(COLONY_REPORT_OPTIONS) & 1) {
                return_nothing();
                return;
            }
        } else {
            return_nothing();
            return;
        }
    }
    switch (area) {
    case AREA_POPULATION: call_far_function(colony_screen_click_population, 0); break;
    case AREA_LAND: call_far_function(colony_screen_click_land, 0); break;
    case AREA_BUILDINGS: call_far_function(colony_screen_click_buildings, 0); break;
    case AREA_TABS: call_far_function(colony_screen_click_info_tabs, 0); break;
    case AREA_INFORMATION: call_far_function(colony_screen_click_info_panel, 0); break;
    case AREA_GOODS: call_far_function(colony_screen_click_goods, 0); break;
    case AREA_PORT: call_far_function(colony_screen_click_port, 0); break;
    case AREA_EXIT: call_far_function(colony_screen_click_exit, 0); break;
    case AREA_NAME: call_far_function(colony_screen_rename_colony, 0); break;
    }
    return_nothing();
}

/* The mouse handled, then the panels it asked to be drawn again (unless it asks again). */
LIFTED_NEAR_UNCHECKED(colony_screen_update) /* void (void) */
{
    uint8_t buildings = data_byte(COLONY_SCREEN_REDRAW_BUILDINGS), goods = data_byte(COLONY_SCREEN_REDRAW_GOODS),
            land = data_byte(COLONY_SCREEN_REDRAW_LAND);
    set_data_byte(COLONY_SCREEN_REDRAW_BUILDINGS, 0);
    set_data_byte(COLONY_SCREEN_REDRAW_GOODS, 0);
    set_data_byte(COLONY_SCREEN_REDRAW_LAND, 0);
    call_far_function(colony_screen_handle_mouse, 0);
    if (!data_byte(COLONY_SCREEN_REDRAW_BUILDINGS) && buildings)
        call_far_function(colony_screen_draw_buildings, 1, 1);
    if (!data_byte(COLONY_SCREEN_REDRAW_GOODS) && goods)
        call_far_function(colony_screen_draw_goods, 1, 1);
    if (!data_byte(COLONY_SCREEN_REDRAW_LAND) && land)
        call_far_function(colony_screen_draw_land, 1, 1);
    if (!data_byte(COLONY_SCREEN_REDRAW_BUILDINGS))
        set_data_byte(COLONY_SCREEN_DESCRIBED_BUILDING, 0xfe);
    if (!data_byte(COLONY_SCREEN_REDRAW_GOODS))
        set_data_byte(COLONY_SCREEN_DESCRIBED_GOODS, 0xfe);
    if (!data_byte(COLONY_SCREEN_REDRAW_LAND))
        set_data_byte(COLONY_SCREEN_DESCRIBED_TILE, 0xfe);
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

/* The tutorial's first hints at the colony screen: what the first colonist makes and could make
 * instead (TUTORIAL4), the ship in port (TUTORIAL12). */
static void show_tutorial_hints(void)
{
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) && !(data_byte(HEADER_TUTORIAL_SHOWN_3) & TUTORIAL_COLONY_SCREEN)) {
        uint16_t saved = SP;
        uint16_t tile = stack_reserve(4);
        int16_t job = (int16_t)call_far_function(selected_colony_colonist_job, 1, 0);
        int16_t shown, other = 0;
        if (job == MASTER_CARPENTER) {
            shown = PRODUCTION_HAMMERS;
        } else {
            shown = job;
            call_far_function(selected_colony_colonist_tile, 3, 0, tile, (uint16_t)(tile + 2));
            uint16_t record = colony_record();
            int16_t x = (int16_t)(data_word(tile) + data_byte((uint16_t)(record + COLONY_X)) - 2);
            int16_t y = (int16_t)(data_word((uint16_t)(tile + 2)) + data_byte((uint16_t)(record + COLONY_Y)) - 2);
            int16_t type = (int16_t)call_far_function(map_terrain_type, 2, (uint16_t)x, (uint16_t)y);
            for (int16_t k = 0; k < 8; k++)
                if (data_byte((uint16_t)(TERRAIN_TYPES + type * 16 + TERRAIN_TYPE_YIELDS + k)) && k != job)
                    other = k;
        }
        call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(CARGO_NAMES + 2 * shown)));
        call_far_function(message_set_table_string, 2, 1, data_word((uint16_t)(CARGO_NAMES + 2 * other)));
        call_far_function(message_show_with_advisor, 2, COLONY_TUTORIAL_SECTION, 5);
        set_data_byte(HEADER_TUTORIAL_SHOWN_3, data_byte(HEADER_TUTORIAL_SHOWN_3) | TUTORIAL_COLONY_SCREEN);
        SP = saved;
    }
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) && !(data_byte(HEADER_TUTORIAL_SHOWN_2) & TUTORIAL_SHIP_IN_PORT)) {
        int ship = 0;
        uint16_t record = colony_record();
        AX = data_byte((uint16_t)(record + COLONY_X));
        DX = data_byte((uint16_t)(record + COLONY_Y));
        for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
            uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
            if (type >= CARAVEL && type <= MAN_O_WAR)
                ship = 1;
            AX = (uint16_t)unit;
            unit = (int16_t)call_far_function(unit_next_on_tile, 0);
        }
        if (ship) {
            call_far_function(message_set_string, 3, 0, (uint16_t)(colony_record() + COLONY_NAME), DS);
            call_far_function(message_show_with_advisor, 2, SHIP_TUTORIAL_SECTION, 5);
            set_data_byte(HEADER_TUTORIAL_SHOWN_2, data_byte(HEADER_TUTORIAL_SHOWN_2) | TUTORIAL_SHIP_IN_PORT);
        }
    }
}

/* The colony screen of a colony, until it is left (Escape, the exit, the last colonist leaving).
 * A building just completed (COLONY_SCREEN_NEW_BUILDING) appears with a sound; a foreign colony is
 * only looked at (until a key or a click); in the demonstration mode (QUIT_REQUESTED's byte) it is
 * shown ten seconds or until a key, then the game saved. The panel with the focus blinks every 20
 * ticks; a press held 8 ticks may pick up what is under it. */
LIFTED_FAR_UNCHECKED(colony_screen_run) /* void (int colony) */
{
    call_far_function(map_view_save_for_nation, 0);
    call_far_function(status_hide, 1, 0);
    call_far_function(status_set_area, 4, 0, 0, 0x140, 7);
    call_far_function(colony_select, 1, arg_far(0));
    set_data_word(COLONY_SCREEN_SELECTED_COLONIST, 0);
    call_far_function(selected_colony_compute_native_claims, 0);
    set_data_word(COLONY_SCREEN_OPEN, 1);
    call_far_function(colony_screen_load_picture, 0);
    if ((int16_t)data_word(COLONY_SCREEN_NEW_BUILDING) >= 0)
        call_far_function(selected_colony_set_building, 2, data_word(COLONY_SCREEN_NEW_BUILDING), 0);
    call_far_function(colony_screen_place_buildings_entry, 0);
    call_far_function(colony_screen_draw, 1, 1);
    if ((int16_t)data_word(COLONY_SCREEN_NEW_BUILDING) >= 0) {
        call_far_function(selected_colony_set_building, 2, data_word(COLONY_SCREEN_NEW_BUILDING), 1);
        call_far_function(colony_screen_place_buildings_entry, 0);
        call_far_function(colony_screen_draw, 1, 0);
        AX = 0x54;
        call_far_function(sound_command, 0);
        call_far_function(screen_show_bytes, 1, 8);
    }
    if (data_word(COLONY_SCREEN_VIEW_ONLY)) {
        call_far_function(wait_for_key_or_click, 0);
    } else {
        show_tutorial_hints();
        set_data_word(COLONY_SCREEN_RUNNING, 1);
        set_data_long(COLONY_SCREEN_BLINK_TIME, clock_now() + 20);
        call_far_function(mouse_reset_events, 0);
        if (data_byte(QUIT_REQUESTED)) {
            int32_t start = clock_now();
            do {
                call_far_function(music_update, 0);
                AX = 0;
                call_far_function(mouse_poll, 0);
                if (data_word(MOUSE_RELEASED) || call_far_function(key_available, 0)) {
                    call_far_function(keyboard_flush, 0);
                    call_far_function(game_save_slot, 1, 5);
                    set_data_word(COLONY_SCREEN_RUNNING, 0);
                    set_data_word(DEMONSTRATION_RUNNING, 0);
                }
                AX = 0;
                DX = data_word(COLONY_SCREEN_RUNNING);
                call_far_function(wait_for_next_tick, 0);
                if (clock_now() - start >= 600)
                    set_data_word(COLONY_SCREEN_RUNNING, 0);
            } while (data_word(COLONY_SCREEN_RUNNING));
        } else {
            do {
                call_far_function(music_update, 0);
                AX = 0;
                call_far_function(mouse_poll, 0);
                int32_t now = clock_now();
                if (data_word(MOUSE_PRESSED)) {
                    set_data_long(COLONY_SCREEN_DRAG_TIME, now + 8);
                    set_data_word(COLONY_SCREEN_DRAG_ARMED, 1);
                }
                if (now >= data_long_value(COLONY_SCREEN_BLINK_TIME)) {
                    call_far_function(colony_screen_blink, 0);
                    set_data_long(COLONY_SCREEN_BLINK_TIME, now + 20);
                }
                if (call_far_function(key_available, 0)) {
                    uint16_t key = call_far_function(key_read, 0);
                    if (data_word(COLONY_SCREEN_BLINK))
                        call_far_function(colony_screen_blink, 0);
                    call_far_function(colony_screen_handle_key, 1, key);
                }
                if (data_word(COLONY_SCREEN_DRAGGING) && !data_word(MOUSE_PREVIOUS_BUTTONS))
                    call_far_function(colony_screen_end_drag, 0);
                if (data_word(MOUSE_PRESSED)) {
                    call_far_function(status_hide, 1, 0);
                    call_far_function(colony_screen_show_title, 1, 1);
                }
                if (call_far_function(status_expire, 0))
                    call_far_function(colony_screen_show_title, 1, 1);
                PUSH(0);    /* a near call */
                colony_screen_update();
                AX = 0;
                DX = data_word(COLONY_SCREEN_RUNNING);
                call_far_function(wait_for_next_tick, 0);
            } while (data_word(COLONY_SCREEN_RUNNING));
        }
        call_far_function(colony_screen_end_drag, 0);
        call_far_function(status_hide, 1, 0);
        if (data_word(COLONY_SCREEN_DELETE_COLONY))
            call_far_function(colony_delete, 1, data_word(SELECTED_COLONY));
    }
    set_data_word(COLONY_SCREEN_JOINED_COLONIST, 0xffff);
    set_data_word(ICON_ROW_SHOW_NUMBERS, 0);
    call_far_function(map_view_restore_for_nation, 0);
    set_data_word(COLONY_SCREEN_OPEN, 0);
    call_far_function(screen_redraw_all, 0);
    return_nothing();
}
