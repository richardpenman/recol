/* The map screen's menu commands (overlay 01, menu_command_execute): MENU.TXT's GAME, VIEW, ORDERS,
 * REPORTS, TRADE, CHEAT and COLONIZOPEDIA menus, each option's command running the function that
 * does it, the menus' options updated after (orders_menu_update).
 *
 * menu_command_execute is lifted in zoom.c (Zoom In and Zoom Out a tile size at a time in the
 * resizable screen's map mode), which calls menu_command_execute_body here for the rest. */
#include "orders.h"

/* The commands (MENU.TXT's options; the ORDERS menu's are orders.h's ORDER_*). */
enum {
    COMMAND_GAME_OPTIONS = 0x01,
    COMMAND_COLONY_REPORT_OPTIONS = 0x02,
    COMMAND_SOUND_OPTIONS = 0x03,
    COMMAND_PICK_MUSIC = 0x04,
    COMMAND_SAVE_GAME = 0x1a,
    COMMAND_LOAD_GAME = 0x1b,
    COMMAND_DECLARE_INDEPENDENCE = 0x1c,
    COMMAND_RETIRE = 0x1e,
    COMMAND_EXIT_TO_DOS = 0x1f,
    COMMAND_MOVE_PIECES = 0x20,
    COMMAND_VIEW_PIECES = 0x21,
    COMMAND_EUROPEAN_STATUS = 0x22,
    COMMAND_FIND_COLONY = 0x23,
    COMMAND_ZOOM_IN = 0x24,
    COMMAND_ZOOM_OUT = 0x25,
    COMMAND_ZOOM_LEVEL_0 = 0x26,    /* 120 x 96 tiles (zoom 3) to 0x29: 15 x 12 (zoom 0) */
    COMMAND_ZOOM_LEVEL_3 = 0x29,
    COMMAND_HIDDEN_TERRAIN = 0x2a,
    COMMAND_CENTER_VIEW = 0x2b,
    COMMAND_TERRAIN_INFORMATION = 0x40,
    COMMAND_RELIGIOUS_ADVISER = 0x41,
    COMMAND_CONTINENTAL_CONGRESS = 0x42,
    COMMAND_LABOR_ADVISER = 0x43,
    COMMAND_ECONOMIC_ADVISER = 0x44,
    COMMAND_COLONY_ADVISER = 0x45,
    COMMAND_NAVAL_ADVISER = 0x46,
    COMMAND_FOREIGN_AFFAIRS = 0x47,
    COMMAND_INDIAN_ADVISER = 0x48,
    COMMAND_SCORE = 0x49,
    COMMAND_EDIT_TRADE_ROUTE = 0x50,
    COMMAND_CREATE_TRADE_ROUTE = 0x51,
    COMMAND_DELETE_TRADE_ROUTE = 0x52,
    COMMAND_CREATE_UNIT = 0x62,     /* the CHEAT menu */
    COMMAND_DEBUG_FLAGS = 0x63,
    COMMAND_REVEAL_MAP = 0x65,
    COMMAND_SET_HUMAN_PLAYER = 0x66,
    COMMAND_KILL_INDIANS = 0x67,
    COMMAND_ADVANCE_REVOLUTION = 0x68,
    COMMAND_SOUND_TEST = 0x69,
    COMMAND_MEMORY_CHECK = 0x6a,
    COMMAND_SHOW_STRATEGY = 0x6b,
    COMMAND_SHOW_COLONY_SITES = 0x6c,
    COMMAND_TEST_ROUTINE = 0x6f,
    COMMAND_PEDIA_FIRST = 0x70,     /* the COLONIZOPEDIA's 8 parts (Cargo Types ... Complete) */
    COMMAND_PEDIA_LAST = 0x77,
};

/* The messages' sections (GAME.TXT's, DEBUG.TXT's) and files' names in the data segment. */
enum {
    RETIRE_SECTION = 0xac9,             /* "RETIRE" (GAME) */
    DOS_SECTION = 0xad0,                /* "DOS" (GAME): exit to DOS? */
    EUROPE_NOT_AVAILABLE_SECTION = 0xad4,   /* "EUROPENOTAVAIL": after independence */
    SET_EUROPE_SECTION = 0xae3,         /* "SETEUROPE" (DEBUG): whose Europe */
    SET_EUROPE_FILE = 0xaed,
    SET_REPORT_SECTION = 0xaf3,         /* "SETREPORT" (DEBUG): whose report */
    SET_REPORT_FILE = 0xafd,
    FORCED_SECTION = 0xb03,             /* "FORCED" (DEBUG): the war of independence won */
    FORCED_FILE = 0xb0a,
    CREATE2_SECTION = 0xb10,            /* "CREATE2" (DEBUG): the unit to create, after independence */
    CREATE2_FILE = 0xb18,
    CREATE_SECTION = 0xb1e,             /* "CREATE" (DEBUG) */
    CREATE_FILE = 0xb25,
    CREATE_SHIP_SECTION = 0xb2b,        /* "CSHIP" (DEBUG) */
    CREATE_SHIP_FILE = 0xb31,
    FOREIGN_SECTION = 0xb37,            /* "FOREIGN" (DEBUG): the unit's nation */
    FOREIGN_FILE = 0xb3f,
    FOREIGN2_SECTION = 0xb45,           /* "FOREIGN2" (DEBUG): Rebel or Loyal, after independence */
    FOREIGN2_FILE = 0xb4e,
    SET_VIEW_SECTION = 0xb54,           /* "SETVIEW" (DEBUG): a nation's map, the complete map, none */
    SET_VIEW_FILE = 0xb5c,
    SET_HUMAN_SECTION = 0xb62,          /* "SETHUMAN" (DEBUG) */
    SET_HUMAN_FILE = 0xb6b,
    SET_AUTO_SECTION = 0xb71,           /* "SETAUTO" (DEBUG): no human player, automate the game? */
    SET_AUTO_FILE = 0xb79,
    SOUND_SECTION = 0xb7f,              /* "SOUND" (DEBUG): the sound command to play */
    SOUND_FILE = 0xb85,
};

enum {
    MAX_UNIT_COUNT = 300,               /* no unit created from the CHEAT menu at as many */
    REBELS_FOR_INDEPENDENCE = 75,       /* REBEL_PERCENT: independence may be declared */
    MESSAGE_ADVISOR_CREATE = 1,         /* MESSAGE_ADVISOR's advisors shown with the cheat messages */
    MESSAGE_ADVISOR_FOREIGN = 2,
    MESSAGE_ADVISOR_SETTINGS = 3,
    MESSAGE_ADVISOR_EUROPE = 4,
    MESSAGE_ADVISOR_REPORT = 5,
    TRIBE_COUNT = 8,
    FIRST_TRIBE_NATION = 4,             /* nation_people_name's nations: the tribes after the Europeans */
    SET_VIEW_COMPLETE_MAP = 5,          /* SETVIEW's answers: a nation's map, the complete map, none */
    SET_VIEW_NO_SPECIAL_VIEW = 6,
};

static uint16_t cursor_x(void) { return data_word(CURSOR_X); }
static uint16_t cursor_y(void) { return data_word(CURSOR_Y); }
static int reveal_map(void) { return data_word(REVEAL_MAP) != 0; }

/* message_show: the section of a file, the answer (DX: the value shown, the default choice ...). */
static int16_t show_message(uint16_t section, uint16_t file, uint16_t value)
{
    AX = section;
    BX = file;
    DX = value;
    return (int16_t)CALLF0(message_show);
}

static void redraw_screen(void) { CALLF0(screen_redraw_all); }

/* Retire, Exit to DOS, Load Game: the game's loop ends. */
static void end_game_loop(void) { set_data_word(DEMONSTRATION_RUNNING, 0); }

static int16_t create_unit(uint16_t type, uint16_t nation)
{
    return (int16_t)CALLF(unit_create, type, nation, cursor_x(), cursor_y());
}

static uint16_t unit_field(int16_t unit, uint16_t field) { return (uint16_t)(UNITS + unit * UNIT_SIZE + field); }

/* Create Unit (CHEAT): a unit on the cursor's tile, of the playing nation or one chosen (Foreign
 * Unit, then the unit again), seen by every European nation. */
static void cheat_create_unit(void)
{
    /* CREATE's first 6 answers: Colonists, Pioneers, Militia, Missionary, Scout, Artillery */
    static const uint8_t TYPES[] = {COLONIST, PIONEER, SOLDIER, MISSIONARY, SCOUT, ARTILLERY};
    /* CREATE2's answers 10 to 13: Continental Army, Continental Army Cavalry, King's Regulars, King's
     * Cavalry */
    static const uint8_t INDEPENDENCE_TYPES[] = {CONTINENTAL_ARMY, CONTINENTAL_CAVALRY, REGULAR, CAVALRY};
    if ((int16_t)data_word(UNIT_COUNT) >= MAX_UNIT_COUNT)
        return;
    uint16_t nation = data_word(PLAYING_NATION);
    int16_t unit = -1, answer;
    do {
        set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_CREATE);
        if (independence_declared())
            answer = show_message(CREATE2_SECTION, CREATE2_FILE, 0);
        else
            answer = show_message(CREATE_SECTION, CREATE_FILE, 0);
        switch (answer) {
        case 1: case 2: case 3: case 4: case 5: case 6:
            unit = create_unit(TYPES[answer - 1], nation);
            break;
        case 7:     /* a wagon train, of the colony nearest */
            unit = create_unit(WAGON_TRAIN, nation);
            CALLF(colony_find_nearest, cursor_x(), cursor_y(), nation, 0xffff);
            set_data_byte(unit_field(unit, UNIT_HOME_VILLAGE), AL);
            break;
        case 8:     /* a treasure of 100 (UNIT_SPECIALTY: its hundreds) */
            unit = create_unit(TREASURE, nation);
            set_data_byte(unit_field(unit, UNIT_SPECIALTY), 1);
            break;
        case 9:     /* a ship (CSHIP: Caravel ... Man-O-War) */
            set_data_word(MESSAGE_ADVISOR, 0);
            answer = show_message(CREATE_SHIP_SECTION, CREATE_SHIP_FILE, 0);
            if (answer > 0)
                unit = create_unit((uint16_t)(answer + WAGON_TRAIN), nation);
            break;
        case 10: case 11: case 12: case 13:
            if (!independence_declared()) {
                /* braves (armed, mounted ...) of the tribe of the village nearest */
                if ((int16_t)CALLF(village_find_nearest, cursor_x(), cursor_y(), 0xffff, 0xffff) >= 0)
                    unit = create_unit((uint16_t)(answer + BRAVE - 10), data_word(SELECTED_TRIBE_NATION));
            } else {
                /* the rebels' (the player's nation) or the Tories' */
                nation = data_word(answer >= 12 ? TORY_NATION : PLAYER_NATION);
                unit = create_unit(INDEPENDENCE_TYPES[answer - 10], nation);
            }
            break;
        case 14:    /* Foreign Unit: the nation (Rebel or Loyal after independence), then the unit */
            set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_FOREIGN);
            if (!independence_declared()) {
                int16_t chosen = (int16_t)(show_message(FOREIGN_SECTION, FOREIGN_FILE, 0) - 1);
                nation = chosen < 0 ? data_word(PLAYING_NATION) : (uint16_t)chosen;
            } else {
                int16_t chosen = (int16_t)(show_message(FOREIGN2_SECTION, FOREIGN2_FILE, 0) - 1);
                nation = data_word(chosen == 1 ? TORY_NATION : PLAYER_NATION);
            }
            break;
        }
    } while (answer == 14);
    if (unit >= 0)
        set_data_byte(unit_field(unit, UNIT_NATION), (uint8_t)(data_byte(unit_field(unit, UNIT_NATION)) | 0xf0));
    redraw_map_view();
}

/* Kill Indians (CHEAT): a tribe chosen among those left loses its villages. */
static void cheat_kill_indians(void)
{
    int extinct = 0;
    for (int tribe = 0; tribe < TRIBE_COUNT; tribe++)
        if (data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_FLAGS)) & TRIBE_FLAGS_EXTINCT)
            extinct++;
    if (extinct >= TRIBE_COUNT) {
        redraw_map_view();
        return;
    }
    CALLF(message_create, 0x800, data_word(LARGE_FONT), data_word(LARGE_FONT + 2));
    FarPointer message = far_pointer_result();
    if (far_pointer_is_null(message)) {
        redraw_map_view();
        return;
    }
    for (int tribe = 0; tribe < TRIBE_COUNT; tribe++) {
        if (data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_FLAGS)) & TRIBE_FLAGS_EXTINCT)
            continue;
        /* (the element's value pushed first, under the calls for its text) */
        PUSH((uint16_t)(tribe + 1));
        uint16_t name = CALLF(nation_people_name, (uint16_t)(tribe + FIRST_TRIBE_NATION));
        CALLF(string_table_entry_far, name);
        FarPointer text = far_pointer_result();
        SP = (uint16_t)(SP + 2);
        CALLF(message_add_element, message.offset, message.segment, text.offset, text.segment, (uint16_t)(tribe + 1));
    }
    /* (message_run and memory_free remove their arguments themselves: retf 4) */
    PUSH(message.segment);
    PUSH(message.offset);
    int16_t answer = (int16_t)CALLF0(message_run);
    PUSH(message.segment);
    PUSH(message.offset);
    CALLF0(memory_free);
    if (answer > 0)
        CALLF(tribe_delete_villages, (uint16_t)(answer - 1));
    redraw_map_view();
}

/* Advance Revolution Status (CHEAT): the rebels at 75% (and the Tories' nation chosen, the war of
 * succession), unless they are there already outside a multi-player game: then independence
 * declared, else the intervention's war, else the war of independence won. */
static void cheat_advance_revolution(void)
{
    if ((int16_t)data_word(REBEL_PERCENT) < REBELS_FOR_INDEPENDENCE || (data_byte(MULTIPLAYER_FLAGS) & MULTIPLAYER_FLAG)) {
        set_data_word(REBEL_PERCENT, REBELS_FOR_INDEPENDENCE);
        if ((int16_t)data_word(TORY_NATION) < 0)
            CALLF0(war_of_succession);
    } else if (!independence_declared()) {
        CALLF0(nation_declare_independence);
    } else if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)) {
        CALLF0(intervention_declare_war);
    } else {
        set_data_byte(HEADER_FLAGS, (uint8_t)(data_byte(HEADER_FLAGS) | HEADER_FLAG_KING_SURRENDERS));
        show_message(FORCED_SECTION, FORCED_FILE, 0);
    }
}

/* Reveal Map (CHEAT): a nation's map shown, the complete map (the natives' turns not drawn), or
 * the playing nation's again. */
static void cheat_reveal_map(void)
{
    uint16_t choice = reveal_map() || (int16_t)data_word(FIXED_VIEWING_NATION) >= 0 ? SET_VIEW_NO_SPECIAL_VIEW
                                                                                     : SET_VIEW_COMPLETE_MAP;
    set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_SETTINGS);
    int16_t answer = show_message(SET_VIEW_SECTION, SET_VIEW_FILE, choice);
    set_data_word(REVEAL_MAP, answer == SET_VIEW_COMPLETE_MAP);
    int16_t fixed = answer >= SET_VIEW_COMPLETE_MAP ? -1 : (int16_t)(answer - 1);
    set_data_word(FIXED_VIEWING_NATION, (uint16_t)fixed);
    if (reveal_map())
        set_data_byte(HEADER_FLAGS_HIGH, (uint8_t)(data_byte(HEADER_FLAGS_HIGH) & ~(HEADER_FLAG_SHOW_NATIVE_TURNS >> 8)));
    if (fixed >= 0)
        set_data_word(VIEWING_NATION, (uint16_t)fixed);
    redraw_map_view();
}

/* Set Human Player (CHEAT): the nation the human plays, the others computer players; with None, the
 * game may be automated (the waits for the player time out). */
static void cheat_set_human_player(void)
{
    set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_SETTINGS);
    int16_t answer = show_message(SET_HUMAN_SECTION, SET_HUMAN_FILE, 0);
    if (!answer)
        return;
    int16_t nation = (int16_t)(answer - 1);
    for (int i = 0; i < EUROPEAN_NATION_COUNT; i++)
        set_data_byte((uint16_t)(PLAYERS + i * PLAYER_SIZE + PLAYER_CONTROL), PLAYER_CONTROL_COMPUTER);
    if (nation < EUROPEAN_NATION_COUNT) {
        set_data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL), 0);
        set_data_word(PLAYER_NATION, (uint16_t)nation);
        set_data_word(PLAYING_NATION, (uint16_t)nation);
        set_data_word(VIEWING_NATION, (uint16_t)nation);
        redraw_map_view();
    } else if (show_message(SET_AUTO_SECTION, SET_AUTO_FILE, 0) == 1) {
        set_data_word(WAIT_TIMES_OUT, 1);
    }
}

/* European Status: Europe's screen, of the nation shown (after independence, not available but in
 * the complete map's view, where the nation is asked). */
static void european_status(void)
{
    if (independence_declared() && !reveal_map()) {
        show_game_text(EUROPE_NOT_AVAILABLE_SECTION);
        return;
    }
    uint16_t nation;
    if (reveal_map()) {
        set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_EUROPE);
        int16_t answer = show_message(SET_EUROPE_SECTION, SET_EUROPE_FILE, (uint16_t)(data_word(VIEWING_NATION) + 1));
        if (answer <= 0)
            return;
        nation = (uint16_t)(answer - 1);
    } else {
        nation = (int16_t)data_word(FIXED_VIEWING_NATION) >= 0 ? data_word(FIXED_VIEWING_NATION) : data_word(PLAYING_NATION);
    }
    CALLF(europe_screen_run, nation, 0xffff);
}

/* Terrain Information (F1): the cursor's tile in the Colonizopedia, if the nation shown has seen it
 * (or the complete map is shown). */
static void terrain_information(void)
{
    int16_t viewing = (int16_t)data_word(VIEWING_NATION);
    if (viewing < EUROPEAN_NATION_COUNT) {
        uint8_t seen = (uint8_t)CALLF(map_visibility, cursor_x(), cursor_y());
        uint16_t bit = (uint16_t)(0x10u << (viewing & 0x1f));
        if (!(bit & seen) && !reveal_map())
            return;
    }
    uint16_t terrain = CALLF(map_terrain_type, cursor_x(), cursor_y());
    CALLF(pedia_show_terrain, terrain);
    redraw_screen();
}

/* The advisers' reports (F2 to F10): of the nation shown, asked in the complete map's view. */
static void adviser_report(uint16_t command)
{
    int16_t nation = (int16_t)data_word(VIEWING_NATION);
    if (reveal_map()) {
        set_data_word(MESSAGE_ADVISOR, MESSAGE_ADVISOR_REPORT);
        nation = (int16_t)(show_message(SET_REPORT_SECTION, SET_REPORT_FILE, (uint16_t)(nation + 1)) - 1);
    }
    if (nation < 0)
        return;
    switch (command) {
    case COMMAND_INDIAN_ADVISER: CALLF(report_indian_advisor, U16(nation)); break;
    case COMMAND_RELIGIOUS_ADVISER: CALLF(report_religious_advisor, U16(nation)); break;
    case COMMAND_CONTINENTAL_CONGRESS: CALLF(report_continental_congress, U16(nation)); break;
    case COMMAND_LABOR_ADVISER: CALLF(report_labor_advisor, U16(nation)); break;
    case COMMAND_ECONOMIC_ADVISER: CALLF(report_economic_advisor, U16(nation)); break;
    case COMMAND_COLONY_ADVISER: CALLF(report_colony_garrisons, U16(nation)); break;
    case COMMAND_NAVAL_ADVISER: CALLF(report_naval_advisor, U16(nation)); break;
    case COMMAND_FOREIGN_AFFAIRS: CALLF(report_foreign_affairs, U16(nation)); break;
    case COMMAND_SCORE:     /* in the cheat mode, the game's end's score */
        if (cheat_mode())
            CALLF0(game_end_show_score);
        else
            CALLF(report_score, 1);
        break;
    }
    redraw_screen();
}

/* menu_command_execute (void (int command)) as the original, but its return: in its frame (enter
 * 0x1e, 0), the command's function run, then the menus' options updated. */
void menu_command_execute_body(void)
{
    orders_frame_open(0x1e, 0);
    set_local_word(6, 0);   /* (the Kill Indians message's far pointer, cleared) */
    set_local_word(8, 0);
    uint16_t command = orders_arg(0);
    int16_t answer;
    switch (command) {
    case COMMAND_GAME_OPTIONS: CALLF0(game_options_dialog); break;
    case COMMAND_COLONY_REPORT_OPTIONS: CALLF0(colony_report_options_dialog); break;
    case COMMAND_SOUND_OPTIONS: CALLF0(sound_options_dialog); break;
    case COMMAND_PICK_MUSIC: CALLF0(music_pick_dialog); break;
    case COMMAND_SAVE_GAME: CALLF0(game_save_dialog); break;
    case COMMAND_LOAD_GAME:     /* 0: none loaded; 2: a game loaded */
        answer = (int16_t)CALLF0(game_load_dialog);
        if (!answer)
            redraw_screen();
        else if (answer == 2)
            end_game_loop();
        break;
    case COMMAND_DECLARE_INDEPENDENCE: CALLF0(menu_declare_independence); break;
    case COMMAND_RETIRE:        /* the score shown (unless final already), the game left */
        if (show_message(RETIRE_SECTION, GAME_TEXT_FILE, 0) == 1) {
            if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_SCORING_COMPLETE))
                CALLF0(game_end_show_score);
            end_game_loop();
        }
        break;
    case COMMAND_EXIT_TO_DOS:
        if (show_message(DOS_SECTION, GAME_TEXT_FILE, 0) == 1)
            end_game_loop();
        break;
    case COMMAND_MOVE_PIECES:   /* in the view mode, a unit selected (the mode left); else as Center View */
        if (data_word(VIEW_MODE)) {
            CALLF(unit_select_next, 0);
            break;
        }
        /* fall through */
    case COMMAND_CENTER_VIEW: CALLF(map_view_centre_on, cursor_x(), cursor_y(), 1); break;
    case COMMAND_VIEW_PIECES: CALLF0(view_mode_enter); break;
    case COMMAND_EUROPEAN_STATUS: european_status(); break;
    case COMMAND_FIND_COLONY: CALLF0(colony_find_by_name); break;
    case COMMAND_ZOOM_IN: CALLF(map_view_zoom_to, (uint16_t)(data_word(VIEW_ZOOM) - 1)); break;
    case COMMAND_ZOOM_OUT: CALLF(map_view_zoom_to, (uint16_t)(data_word(VIEW_ZOOM) + 1)); break;
    case COMMAND_ZOOM_LEVEL_0: case COMMAND_ZOOM_LEVEL_0 + 1: case COMMAND_ZOOM_LEVEL_0 + 2: case COMMAND_ZOOM_LEVEL_3:
        CALLF(map_view_zoom_to, (uint16_t)(COMMAND_ZOOM_LEVEL_3 - command));
        break;
    case COMMAND_HIDDEN_TERRAIN: CALLF0(map_view_show_hidden_terrain); break;
    case ORDER_ACTIVATE: CALLF(unit_stack_choose_active, cursor_x(), cursor_y()); break;
    case ORDER_WAIT: CALLF0(selected_unit_wait); break;
    case ORDER_FORTIFY: case ORDER_FORTIFY_SHIP: CALLF0(selected_unit_fortify); break;
    case ORDER_SENTRY: CALLF0(selected_unit_sentry); break;
    case ORDER_BUILD_COLONY: case ORDER_JOIN_COLONY: CALLF0(selected_unit_build_colony); break;
    case ORDER_CLEAR_FOREST: case ORDER_PLOW: CALLF0(selected_unit_plow); break;
    case ORDER_ROAD: CALLF0(selected_unit_build_road); break;
    case ORDER_LOAD: CALLF0(selected_unit_load_cargo); break;
    case ORDER_UNLOAD: CALLF0(selected_unit_unload_cargo); break;
    case ORDER_GO_TO_PORT: case ORDER_GO_TO_PLACE: CALLF0(selected_unit_go_to); break;
    case ORDER_TRADE_ROUTE: CALLF0(selected_unit_trade_route); break;
    case ORDER_RETURN_TO_EUROPE: CALLF0(selected_unit_sail_to_europe); break;
    case ORDER_NO_ORDERS: CALLF0(selected_unit_no_orders); break;
    case ORDER_DUMP_CARGO: CALLF0(selected_unit_dump_cargo); break;
    case ORDER_DISBAND: CALLF0(selected_unit_disband); break;
    case COMMAND_TERRAIN_INFORMATION: terrain_information(); break;
    case COMMAND_RELIGIOUS_ADVISER: case COMMAND_CONTINENTAL_CONGRESS: case COMMAND_LABOR_ADVISER:
    case COMMAND_ECONOMIC_ADVISER: case COMMAND_COLONY_ADVISER: case COMMAND_NAVAL_ADVISER:
    case COMMAND_FOREIGN_AFFAIRS: case COMMAND_INDIAN_ADVISER: case COMMAND_SCORE:
        adviser_report(command);
        break;
    case COMMAND_EDIT_TRADE_ROUTE: CALLF(trade_route_edit, 0xffff); break;
    case COMMAND_CREATE_TRADE_ROUTE: CALLF0(trade_route_create); break;
    case COMMAND_DELETE_TRADE_ROUTE: CALLF0(trade_route_delete_dialog); break;
    case COMMAND_CREATE_UNIT: cheat_create_unit(); break;
    case COMMAND_DEBUG_FLAGS: CALLF0(debug_flags_dialog); break;
    case COMMAND_REVEAL_MAP: cheat_reveal_map(); break;
    case COMMAND_SET_HUMAN_PLAYER: cheat_set_human_player(); break;
    case COMMAND_KILL_INDIANS: cheat_kill_indians(); break;
    case COMMAND_ADVANCE_REVOLUTION: cheat_advance_revolution(); break;
    case COMMAND_SOUND_TEST:    /* a sound command typed, played */
        AX = SOUND_SECTION;
        BX = SOUND_FILE;
        DX = 1;
        if (!CALLF0(message_show_number_input))
            sound_effect(data_word(MESSAGE_INPUT_NUMBER));
        break;
    case COMMAND_MEMORY_CHECK: CALLF0(debug_show_memory); break;
    case COMMAND_SHOW_STRATEGY: CALLF0(debug_show_strategy); break;
    case COMMAND_SHOW_COLONY_SITES: CALLF0(debug_show_colony_sites); break;
    case COMMAND_TEST_ROUTINE: CALLF0(debug_test_routine); break;
    default:
        if (command >= COMMAND_PEDIA_FIRST && command <= COMMAND_PEDIA_LAST) {
            CALLF(pedia_browse, (uint16_t)(command - COMMAND_PEDIA_FIRST));
            redraw_screen();
        }
        break;
    }
    CALLF0(orders_menu_update);
    orders_frame_close();
    orders_return_void();
}
