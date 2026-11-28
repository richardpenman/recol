/* The colony screen (overlay 02): the keys. Tab moves the focus between the panels, the arrows
 * within the panel (Enter acts on what is there), F1 the Colonizopedia, F2 to F10 the reports,
 * M/1-3 the information panel's tabs, N the numbers, B buy, C change the production, L/+/= load,
 * U unload all, -/_ unload, Escape leaves; with the cheat mode on, more (T a colonist, S expert,
 * $ gold, % ^ goods, ! buildings, space a turn). Opens menus: not checked against the original. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"

enum {
    KEY_ENTER = 0x0d, KEY_TAB = 0x09, KEY_ESCAPE = 0x1b,
    KEY_F1 = 0x13b, KEY_F2 = 0x13c, KEY_F10 = 0x144,
    KEY_HOME = 0x147, KEY_UP = 0x148, KEY_PAGE_UP = 0x149, KEY_LEFT = 0x14b, KEY_RIGHT = 0x14d,
    KEY_END = 0x14f, KEY_DOWN = 0x150, KEY_PAGE_DOWN = 0x151,
    CHEAT_MODE_FLAGS = 0x5383, CHEAT_MODE = 0x20,   /* HEADER_FLAGS' high byte */
};

static uint16_t wrap(int16_t index, int16_t count)
{
    return call_far_function(wrap_index, 2, (uint16_t)index, (uint16_t)count);
}

static uint16_t selected_ship_unit(void)
{
    return call_far_function(selected_colony_nth_carrier, 1, data_word(COLONY_SCREEN_SELECTED_SHIP));
}

static void set_info_mode(uint8_t mode)
{
    set_data_byte(COLONY_SCREEN_PREVIOUS_INFO_MODE, mode);
    set_data_byte(COLONY_SCREEN_INFO_MODE, mode);
}

/* F1: the Colonizopedia on what the focus is on. */
static void show_pedia(void)
{
    switch (data_word(COLONY_SCREEN_FOCUS)) {
    case FOCUS_LAND: {
        uint16_t x = data_word(COLONY_SCREEN_LAND_CURSOR_X), y = data_word(COLONY_SCREEN_LAND_CURSOR_Y);
        if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + 5 * x + y)) != REACH_OUT_OF_REACH) {
            uint16_t record = colony_record();
            int16_t map_x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + x - 2);
            int16_t map_y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + y - 2);
            uint16_t type = call_far_function(map_terrain_type, 2, (uint16_t)map_x, (uint16_t)map_y);
            call_far_function(pedia_show_terrain, 1, type);
        }
        break;
    }
    case FOCUS_POPULATION: {
        int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1,
                                                       data_word(COLONY_SCREEN_SELECTED_COLONIST));
        call_far_function(pedia_show_job, 1, (uint16_t)(specialty == NO_SPECIALTY ? FREE_COLONIST : specialty));
        break;
    }
    case FOCUS_PORT:
        if (data_word(SELECTED_COLONY_CARRIER_COUNT)) {
            int16_t ship = (int16_t)selected_ship_unit();
            call_far_function(pedia_show_unit, 1, data_byte((uint16_t)(UNITS + ship * UNIT_SIZE + UNIT_TYPE)));
        }
        break;
    case FOCUS_INFORMATION:
        if (data_word(SELECTED_COLONY_TILE_COLONISTS)) {
            AX = data_word(SELECTED_COLONY_TILE_UNITS);
            DX = data_word(COLONY_SCREEN_SELECTED_UNIT);
            int16_t unit = (int16_t)call_far_function(unit_nth_non_carrier_on_tile, 0);
            call_far_function(pedia_show_unit, 1, data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE)));
        }
        break;
    case FOCUS_GOODS:
        call_far_function(pedia_show_cargo, 1, data_byte(COLONY_SCREEN_SELECTED_GOODS));
        break;
    }
    call_far_function(colony_screen_reload, 0);
}

/* F2 to F10: the advisers' reports (F10 the score), then the colony shown again. */
static void show_report(uint16_t key)
{
    static RecompFn const reports[] = {
        report_religious_advisor, report_continental_congress, report_labor_advisor,
        report_economic_advisor, report_colony_garrisons, report_naval_advisor,
        report_foreign_affairs, report_indian_advisor,
    };
    uint16_t colony = data_word(SELECTED_COLONY);
    for (uint16_t k = KEY_F2; k < KEY_F10; k++)
        if (key == k)
            call_far_function(reports[k - KEY_F2], 1, colony_byte(COLONY_NATION));
    if (key == KEY_F10) {
        if (data_byte(CHEAT_MODE_FLAGS) & CHEAT_MODE)
            call_far_function(game_end_show_score, 0);
        else
            call_far_function(report_score, 1, 1);
    }
    call_far_function(colony_select, 1, colony);
    call_far_function(colony_screen_draw, 1, 1);
}

/* The cheat mode's keys. */
static void cheat_key(uint16_t key)
{
    uint16_t record = colony_record();
    switch (key) {
    case 't': case 'T': {
        int16_t colonist = (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION));
        set_data_byte((uint16_t)(record + COLONY_POPULATION), (uint8_t)(colonist + 1));
        call_far_function(selected_colony_set_colonist_job, 2, (uint16_t)colonist, 0);
        call_far_function(selected_colony_set_colonist_specialty, 2, (uint16_t)colonist, NO_SPECIALTY);
        call_far_function(colony_screen_draw, 1, 1);
        break;
    }
    case 's': case 'S': {
        uint16_t job = call_far_function(selected_colony_colonist_job, 1, data_word(COLONY_SCREEN_SELECTED_COLONIST));
        call_far_function(selected_colony_set_colonist_specialty, 2, data_word(COLONY_SCREEN_SELECTED_COLONIST), job);
        call_far_function(colony_screen_draw, 1, 1);
        break;
    }
    case '$': {
        uint16_t gold = (uint16_t)(EUROPEAN_NATIONS + data_byte((uint16_t)(record + COLONY_NATION)) * EUROPEAN_NATION_SIZE +
                                   EUROPEAN_NATION_GOLD);
        uint32_t value = (uint32_t)data_word(gold) + 1000 + ((uint32_t)data_word((uint16_t)(gold + 2)) << 16);
        set_data_word(gold, (uint16_t)value);
        set_data_word((uint16_t)(gold + 2), (uint16_t)(value >> 16));
        call_far_function(colony_screen_redraw, 0);
        break;
    }
    case '%': case '^': {
        uint16_t goods = (uint16_t)(record + COLONY_GOODS + 2 * data_byte(COLONY_SCREEN_SELECTED_GOODS));
        int16_t amount = (int16_t)data_word(goods);
        if (key == '%') {
            amount = (int16_t)(amount + 100);
        } else {
            amount = (int16_t)(amount - 100);
            if (amount < 0)
                amount = 0;
        }
        set_data_word(goods, (uint16_t)amount);
        call_far_function(colony_screen_redraw, 0);
        break;
    }
    case '!':
        for (int16_t i = 0; i < 6; i++)
            set_data_byte((uint16_t)(colony_record() + COLONY_BUILDINGS + i), 0xff);
        call_far_function(selected_colony_set_building, 2, WAREHOUSE_EXPANSION, 0);
        call_far_function(selected_colony_set_building, 2, CAPITOL_EXPANSION, 0);
        call_far_function(selected_colony_set_building, 2, TOWN_HALL_3, 0);
        call_far_function(selected_colony_set_building, 2, TOWN_HALL_2, 0);
        call_far_function(selected_colony_set_building, 2, CAPITOL, 0);
        record = colony_record();
        set_data_byte((uint16_t)(record + COLONY_STORAGE_LEVEL), (uint8_t)(data_byte((uint16_t)(record + COLONY_STORAGE_LEVEL)) + 1));
        set_data_byte((uint16_t)(record + COLONY_UNKNOWN_96), (uint8_t)(data_byte((uint16_t)(record + COLONY_UNKNOWN_96)) + 1));
        call_far_function(colony_screen_place_buildings, 0);
        call_far_function(colony_screen_draw, 1, 1);
        break;
    case ' ':
        call_far_function(colony_process_turn, 1, data_word(SELECTED_COLONY));
        call_far_function(colony_screen_draw, 1, 1);
        break;
    }
}

/* The arrows and Enter in the panel with the focus. */
static void panel_key(uint16_t key)
{
    switch (data_word(COLONY_SCREEN_FOCUS)) {
    case FOCUS_POPULATION: {
        int16_t count = (int16_t)((int8_t)colony_byte(COLONY_POPULATION) + data_word(SELECTED_COLONY_TILE_COLONISTS));
        if (key == KEY_ENTER) {
            call_far_function(colony_screen_colonist_job_menu, 1, 0);
        } else if (key == KEY_LEFT || key == KEY_RIGHT) {
            int16_t colonist = (int16_t)(data_word(COLONY_SCREEN_SELECTED_COLONIST) + (key == KEY_LEFT ? -1 : 1));
            set_data_word(COLONY_SCREEN_SELECTED_COLONIST, wrap(colonist, count));
            call_far_function(colony_screen_redraw_and_check_shortage, 0);
        }
        break;
    }
    case FOCUS_LAND: {
        int16_t dx = 0, dy = 0;
        switch (key) {
        case KEY_LEFT: dx = -1; break;
        case KEY_RIGHT: dx = 1; break;
        case KEY_END: dx = -1; dy = 1; break;
        case KEY_DOWN: dy = 1; break;
        case KEY_PAGE_DOWN: dx = dy = 1; break;
        case KEY_HOME: dx = dy = -1; break;
        case KEY_UP: dy = -1; break;
        case KEY_PAGE_UP: dx = 1; dy = -1; break;
        case KEY_ENTER: call_far_function(colony_screen_put_colonist_on_tile, 0); break;
        }
        if (dx || dy) {
            set_data_word(COLONY_SCREEN_LAND_CURSOR_X,
                          (uint16_t)(wrap((int16_t)(dx + data_word(COLONY_SCREEN_LAND_CURSOR_X) - 1), 3) + 1));
            set_data_word(COLONY_SCREEN_LAND_CURSOR_Y,
                          (uint16_t)(wrap((int16_t)(dy + data_word(COLONY_SCREEN_LAND_CURSOR_Y) - 1), 3) + 1));
            set_data_word(COLONY_SCREEN_BLINK, 0);
            call_far_function(colony_screen_blink, 0);
        }
        break;
    }
    case FOCUS_GOODS:
        if (key == KEY_UP || key == KEY_LEFT || key == KEY_RIGHT || key == KEY_DOWN) {
            int16_t step = key == KEY_UP || key == KEY_LEFT ? -1 : 1;
            set_data_byte(COLONY_SCREEN_SELECTED_GOODS,
                          (uint8_t)wrap((int16_t)(data_byte(COLONY_SCREEN_SELECTED_GOODS) + step), CARGO_COUNT));
            call_far_function(colony_screen_redraw, 0);
        }
        break;
    case FOCUS_PORT: {
        int16_t cursor = (int16_t)data_word(COLONY_SCREEN_SHIP_CURSOR), count = (int16_t)data_word(SELECTED_COLONY_CARRIER_COUNT);
        int moved = 1;
        switch (key) {
        case 's': case 'S': case KEY_ENTER: case ' ':
            set_data_word(COLONY_SCREEN_SELECTED_SHIP, (uint16_t)cursor);
            call_far_function(colony_screen_ship_options, 0);
            moved = 0;
            break;
        case KEY_UP:    /* the rows: 0-3, 4-7 (and 8 up) */
            cursor = (int16_t)(cursor < 4 ? cursor + 4 : cursor >= 8 ? 0 : cursor - 4);
            break;
        case KEY_DOWN:
            cursor = (int16_t)(cursor >= 8 ? 3 : cursor >= 4 ? cursor - 4 : cursor + 4);
            break;
        case KEY_LEFT: cursor--; break;
        case KEY_RIGHT: cursor++; break;
        default: moved = 0; break;
        }
        if (moved) {
            cursor = (int16_t)wrap(cursor, count);
            set_data_word(COLONY_SCREEN_SHIP_CURSOR, (uint16_t)cursor);
            set_data_word(COLONY_SCREEN_SELECTED_SHIP, (uint16_t)cursor);
        }
        call_far_function(colony_screen_redraw, 0);
        break;
    }
    case FOCUS_INFORMATION: {
        if (data_byte(COLONY_SCREEN_INFO_MODE) != INFO_UNITS)
            break;
        int16_t unit = (int16_t)data_word(COLONY_SCREEN_SELECTED_UNIT);
        int moved = 1;
        switch (key) {
        case KEY_ENTER: call_far_function(colony_screen_unit_options, 0); moved = 0; break;
        case KEY_UP:    /* rows of 5 and of 17 */
            unit = (int16_t)(unit < 5 ? unit + 5 : unit < 0x16 ? unit + 0x11 : 4);
            break;
        case KEY_DOWN:
            unit = (int16_t)(unit >= 0x16 ? unit - 0x11 : unit >= 5 ? 0 : 0x16);
            break;
        case KEY_LEFT: unit--; break;
        case KEY_RIGHT: unit++; break;
        default: moved = 0; break;
        }
        if (moved)
            set_data_word(COLONY_SCREEN_SELECTED_UNIT, wrap(unit, (int16_t)data_word(SELECTED_COLONY_TILE_NON_CARRIERS)));
        call_far_function(colony_screen_redraw, 0);
        break;
    }
    }
}

LIFTED_FAR_UNCHECKED(colony_screen_handle_key) /* void (int key) */
{
    uint16_t key = arg_far(0);
    uint8_t entry_dl = (uint8_t)DX;     /* (the original's '1'-'3' with the focus on the
                                           information panel compares DL, left from the caller) */
    int redraw = 1;
    switch (key) {
    case KEY_ESCAPE:
        set_data_word(COLONY_SCREEN_RUNNING, 0);
        redraw = 0;
        break;
    case KEY_TAB: {
        uint16_t focus = wrap((int16_t)(data_word(COLONY_SCREEN_FOCUS) + 1), 5);
        set_data_word(COLONY_SCREEN_FOCUS, focus);
        if (focus == FOCUS_PORT && data_word(SELECTED_COLONY_CARRIER_COUNT) == 0)
            set_data_word(COLONY_SCREEN_FOCUS, (uint16_t)(data_word(COLONY_SCREEN_FOCUS) + 1));
        if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION &&
            (data_byte(COLONY_SCREEN_INFO_MODE) != INFO_UNITS || data_word(SELECTED_COLONY_TILE_NON_CARRIERS) == 0))
            set_data_word(COLONY_SCREEN_FOCUS, (uint16_t)(data_word(COLONY_SCREEN_FOCUS) + 1));
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
        break;
    }
    case 'l': case 'L':
        if (data_word(SELECTED_COLONY_CARRIER_COUNT)) {
            call_far_function(unit_load_colony_goods, 1, selected_ship_unit());
            call_far_function(colony_screen_redraw, 0);
        }
        break;
    case 'm': case 'M': {
        uint8_t mode = (uint8_t)((data_byte(COLONY_SCREEN_INFO_MODE) + 1) % 3);
        set_info_mode(mode);
        if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION && mode != INFO_UNITS)
            set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
        call_far_function(colony_screen_redraw, 0);
        break;
    }
    case '1': case '2': case '3':
        set_info_mode((uint8_t)(key - '1'));
        if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION && entry_dl != 1)
            set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
        call_far_function(colony_screen_redraw, 0);
        break;
    case 'n': case 'N':
        set_data_byte(COLONY_SCREEN_SHOW_NUMBERS, data_byte(COLONY_SCREEN_SHOW_NUMBERS) == 0);
        call_far_function(colony_screen_redraw_and_check_shortage, 0);
        break;
    case 'u': case 'U':
        if (data_word(SELECTED_COLONY_CARRIER_COUNT)) {
            call_far_function(unit_unload_all_cargo, 2, selected_ship_unit(), 0);
            call_far_function(colony_screen_redraw, 0);
        }
        break;
    case '-': case '_':
        if (data_word(SELECTED_COLONY_CARRIER_COUNT))
            call_far_function(colony_unload_cargo, 3, selected_ship_unit(), data_byte(COLONY_SCREEN_SELECTED_GOODS),
                              key == '_');
        else
            call_far_function(colony_screen_status_cargo, 3, 5, 0x78, 0);
        break;
    case '+': case '=':
        if (data_word(SELECTED_COLONY_CARRIER_COUNT))
            call_far_function(colony_load_cargo, 4, selected_ship_unit(), data_byte(COLONY_SCREEN_SELECTED_GOODS), 1,
                              key == '+');
        else
            call_far_function(colony_screen_status_cargo, 3, 5, 0x78, 0);
        break;
    case 'b': case 'c': case 'B': case 'C':
        if (data_byte(COLONY_SCREEN_INFO_MODE) != INFO_BUILDING) {
            set_data_byte(COLONY_SCREEN_INFO_MODE, INFO_BUILDING);
            if (data_word(COLONY_SCREEN_FOCUS) == FOCUS_INFORMATION)
                set_data_word(COLONY_SCREEN_FOCUS, FOCUS_POPULATION);
            call_far_function(colony_screen_redraw, 0);
        }
        if (key == 'B' || key == 'b')
            call_far_function(selected_colony_buy_production, 0);
        else
            call_far_function(selected_colony_choose_production, 0);
        break;
    case KEY_F1:
        show_pedia();
        redraw = 0;
        break;
    default:
        if (key >= KEY_F2 && key <= KEY_F10)
            show_report(key);
        else
            redraw = 0;
        break;
    }
    if (data_byte(CHEAT_MODE_FLAGS) & CHEAT_MODE)
        cheat_key(key);
    if (redraw)
        call_far_function(colony_screen_redraw, 0);
    panel_key(key);
    return_nothing();
}
