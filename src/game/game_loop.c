/* The game's main loop and the hand-over to the other programs (segment 030d): a round of the
 * four European nations' turns (the human player's, the computer players', each nation's colonies
 * first), the natives', then the next season or year; in a demonstration (DEMONSTRATION_MODE) the
 * computer plays every nation and the screens are shown now and then. At the end of the game, or of
 * the demonstration, VICEROY.EXE runs CLOSING.EXE or OPENING.EXE in its place (program_chain). */
#include "frame.h"

enum {
    DEMONSTRATION_EVENT = 0x150,        /* word: the last "first" a demonstration showed (up to 25) */
    YEAR_SEASONS_BEGIN = 1600,          /* from 1600 a year has two seasons (turns) */
    DEMONSTRATION_LAST_YEAR = 1725,     /* a demonstration ends after this year ... */
    DEMONSTRATION_TICKS = 0x3840,       /* ... or after this many clock ticks (about 13 minutes) */
    CHAIN_ARGUMENTS = 10,               /* at most: program_chain's words */
    SOUND_STOP = 1,                     /* sound_driver_command: stop the music */
    SOUND_PLAYING = 8,                  /* ...: whether the music still plays */
};

/* Runs the program named in the command line (its words separated by spaces) in place of this one:
 * the music stopped (waiting a while for the driver), the screen faded to black, the timer, the
 * mouse and the run-time library put back as they were. Only comes back if that fails (it then
 * prints "Chain failed." and exits). Not checked: it ends the program. */
LIFTED_FAR_UNCHECKED(program_chain) /* void (char *command_line) */
{
    enum { COUNT = 2, WORDS = 0x322, WAITED = 0x324, ARGUMENTS = 0x33a, AT = 0x33c, SPACE = 0x33e };
    frame_enter(0x340);
    PUSH(DI);
    PUSH(SI);
    set_local_word(COUNT, 0);
    set_local_word(WAITED, 0);
    set_local_word(AT, frame_arg(0));
    while (RB(DS, local_word(AT))) {
        set_local_word(SPACE, call_far_function(crt_strchr, 2, local_word(AT), ' '));
        if (local_word(SPACE))
            WB(DS, local_word(SPACE), 0);
        if (local_int(COUNT) < CHAIN_ARGUMENTS) {
            uint16_t word = (uint16_t)(local_address(WORDS) + local_int(COUNT) * 0x50);
            call_far_function(crt_strcpy, 2, word, local_word(AT));
            WW(SS, (uint16_t)(local_address(ARGUMENTS) + 2 * local_int(COUNT)), word);
            set_local_word(COUNT, local_int(COUNT) + 1);
        }
        if (local_word(SPACE))
            WB(DS, local_word(SPACE), ' ');
        while (RB(DS, local_word(AT)) && RB(DS, local_word(AT)) != ' ')
            set_local_word(AT, local_word(AT) + 1);
        while (RB(DS, local_word(AT)) == ' ')
            set_local_word(AT, local_word(AT) + 1);
    }
    WW(SS, (uint16_t)(local_address(ARGUMENTS) + 2 * local_int(COUNT)), 0);
    if (local_int(COUNT) > 0) {
        if (call_far_function(sound_driver_linked, 0)) {
            set_data_word(BACKGROUND_MUSIC_ON, 0);
            call_far_function(sound_driver_command, 1, SOUND_STOP);
        }
        set_data_word(PALETTE_CYCLING, 0);
        call_far_function(screen_fade_out, 0);
        surface_clear(SCREEN_SURFACE, 0);
        AX = 0;
        DX = 0;
        BX = 0;
        call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
        if (call_far_function(sound_driver_linked, 0)) {
            for (;;) {
                if (!call_far_function(sound_driver_command, 1, SOUND_PLAYING))
                    break;
                int16_t waited = local_int(WAITED);
                set_local_word(WAITED, waited + 1);
                if (waited >= 30000)
                    break;
            }
            call_far_function(sound_driver_shutdown, 0);
        }
        call_far_function(timer_uninstall, 0);
        call_far_function(mouse_initialize, 2, 0, 0x13);
        /* The original calls RTLink's 175D:06B3 here, which puts back the PSP terminate address
         * RTLink saved at start-up. RTLink never runs in reCol, so there is nothing to put back
         * (docs/RTLINK.md, section 4). */
        call_far_function(crt_execv, 2, local_word(ARGUMENTS), local_address(ARGUMENTS));
        call_far_function(crt_printf, 1, CHAIN_FAILED_TEXT);
        call_far_function(crt_exit, 1, 3);
    }
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* Saves the game each turn when the option is on: COLONY08.SAV in the spring of every tenth year
 * (after the second turn), COLONY09.SAV otherwise. */
LIFTED_FAR(game_autosave) /* void (void) */
{
    int16_t year = (int16_t)data_word(YEAR);
    int decade = year % 10 == 0 && data_word(SEASON) == 0 && (int16_t)data_word(TURN) > 2;
    call_far_function(game_save_slot, 1, decade ? 8 : 9);
    result_none();
}

/* Does nothing: the hook before the opening menu, after a village destroyed for treasure and after
 * a rumour's treasure, all empty in this version (overlays 16 and 25 have copies of it). */
LIFTED_FAR(empty_function) /* void (void) */
{
    return_nothing();
}

/* The command line of OPENING.EXE or CLOSING.EXE: the program, its options, then -p: and the
 * game's folder when it was given; run in place of this one. */
static void run_program(uint16_t program, uint16_t options, uint16_t option_l, uint16_t option_d, uint16_t option_p)
{
    enum { COMMAND = 0x114 };
    frame_enter(0x114);
    call_far_function(crt_strcpy, 2, local_address(COMMAND), program);
    call_far_function(crt_strcat, 2, local_address(COMMAND), options);
    if (data_word(OPTION_L))
        call_far_function(crt_strcat, 2, local_address(COMMAND), option_l);
    if (option_d && data_byte(DEMONSTRATION_MODE))
        call_far_function(crt_strcat, 2, local_address(COMMAND), option_d);
    if (data_word(GAME_FOLDER_SET)) {
        call_far_function(crt_strcat, 2, local_address(COMMAND), option_p);
        call_far_function(crt_strcat, 2, local_address(COMMAND), GAME_FOLDER);
    }
    call_far_function(program_chain, 1, local_address(COMMAND));
    frame_leave();
    result_none();
}

/* Back to OPENING.EXE ("opening -o", with l and d (a demonstration) as given). */
LIFTED_FAR_UNCHECKED(program_run_opening) /* void (void) */
{
    run_program(OPENING_PROGRAM_TEXT, OPENING_OPTIONS_TEXT, OPENING_OPTION_L_TEXT, OPENING_OPTION_D_TEXT,
                OPENING_OPTION_P_TEXT);
}

/* On to CLOSING.EXE, the end of the game ("closing -gok"). */
LIFTED_FAR_UNCHECKED(program_run_closing) /* void (void) */
{
    run_program(CLOSING_PROGRAM_TEXT, CLOSING_OPTIONS_TEXT, CLOSING_OPTION_L_TEXT, 0, CLOSING_OPTION_P_TEXT);
}

static uint8_t player_control(int16_t nation)
{
    return data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL));
}

/* The nation whose turn is shown: the one given, or the one the debugging option fixes. */
static void show_nation(int16_t nation)
{
    set_data_word(VIEWING_NATION, U16(nation));
    if ((int16_t)data_word(FIXED_VIEWING_NATION) >= 0)
        set_data_word(VIEWING_NATION, data_word(FIXED_VIEWING_NATION));
}

static void draw_status_panel(void) { CALLF(status_panel_draw, 1, 1); }

/* In a game of several human players, the screen goes black for the next one ("MULTINEXT"), and the
 * view moves to the nation's colony nearest the middle of the map. */
static void hand_over_to_next_player(int16_t nation)
{
    enum { COLONY = 0x16 };
    surface_clear(SCREEN_SURFACE, 0);
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
    CALLF(message_set_table_string, 0, CALLF(nation_original_adjective, U16(nation)));
    CALLF(message_show_with_advisor, MULTINEXT_SECTION, 2);
    show_nation(nation);
    set_local_word(COLONY, CALLF(colony_find_nearest, U16(map_width() >> 1), U16(map_height() >> 1), U16(nation), 0xffff));
    if (local_int(COLONY) >= 0) {
        uint16_t record = data_word(SELECTED_COLONY_RECORD);
        set_data_word(CURSOR_X, data_byte(record));
        set_data_word(VIEW_CENTRE_X, data_byte(record));
        set_data_word(CURSOR_Y, data_byte((uint16_t)(record + 1)));
        set_data_word(VIEW_CENTRE_Y, data_byte((uint16_t)(record + 1)));
    }
    CALLF0(screen_redraw_all);
}

/* The European nations' turns of a round: the colonies' turn (nation_process_turn) first, then the
 * human player plays or the computer player's turn runs. Returns how many humans played. After a
 * loaded game the nations before the player's have had their turn already. */
static int16_t nations_turns(void)
{
    enum { NATION = 0x14 };
    int16_t humans = 0;
    for (set_local_word(NATION, 0); data_word(DEMONSTRATION_RUNNING) && local_int(NATION) < 4; set_local_word(NATION, local_int(NATION) + 1)) {
        int16_t nation = local_int(NATION);
        if (data_byte(GAME_LOADED) && (int16_t)data_word(PLAYER_NATION) > nation)
            continue;
        set_data_word(PLAYING_NATION, U16(nation));
        if (player_control(nation) == 0 && (data_byte(MULTIPLAYER_FLAGS) & MULTIPLAYER_FLAG))
            hand_over_to_next_player(nation);
        if (!data_byte(GAME_LOADED) && player_control(nation) != 2)
            CALLF0(nation_process_turn);
        nation = local_int(NATION);
        if (player_control(nation) == 1) {
            if ((int16_t)data_word(VIEWING_NATION) == nation || data_word(REVEAL_MAP))
                draw_status_panel();
            if (!data_byte(GAME_LOADED) && (int16_t)data_word(PLAYER_NATION) == nation &&
                (data_byte(HEADER_FLAGS_HIGH) & HEADER_AUTOSAVE))
                CALLF0(game_autosave);
            CALLF(ai_nation_turn, U16(nation));
        } else if (player_control(nation) == 0) {
            show_nation(nation);
            draw_status_panel();
            if (!data_byte(GAME_LOADED) && (data_byte(HEADER_FLAGS_HIGH) & HEADER_AUTOSAVE))
                CALLF0(game_autosave);
            CALLF0(mercenaries_offer);
            CALLF0(human_turn_run);
            humans++;
        }
        set_data_byte(GAME_LOADED, 0);
        set_data_word(END_OF_TURN, 0);
    }
    return humans;
}

/* The demonstration shows something every fourth turn: the next "firsts" (as far as they are
 * shown), a colony of the player's near a random place, or Europe. */
static void demonstration_show(void)
{
    enum { COLONY = 0x16, SHOWN = 6 };
    int16_t turn = (int16_t)data_word(TURN);
    if (turn % 4)
        return;
    if (turn % 3 == 0) {
        if ((int16_t)data_word(DEMONSTRATION_EVENT) < 25)
            do {
                set_data_word(DEMONSTRATION_EVENT, (uint16_t)(data_word(DEMONSTRATION_EVENT) + 1));
                set_local_word(SHOWN, CALLF(first_event_show, data_word(DEMONSTRATION_EVENT)));
            } while (local_word(SHOWN) && (int16_t)data_word(DEMONSTRATION_EVENT) < 25);
    } else if (turn % 3 == 1) {
        int16_t y = (int16_t)CALLF(random_between, 2, U16(map_height() - 2));
        int16_t x = (int16_t)CALLF(random_between, 2, U16(map_width() - 2));
        set_local_word(COLONY, CALLF(colony_find_nearest, U16(x), U16(y), data_word(PLAYER_NATION), 0xffff));
        if (local_int(COLONY) >= 0)
            CALLF(colony_screen_run, local_word(COLONY));
    } else {
        CALLF(europe_screen_run, data_word(PLAYER_NATION), 0xffff);
    }
}

/* The game, round after round, until it ends (CLOSING.EXE), the demonstration ends (OPENING.EXE)
 * or the player leaves. Not checked: it is the whole game. */
LIFTED_FAR_UNCHECKED(game_loop) /* void (void) */
{
    enum { PANEL_DRAWN = 2, ANSWER = 4, MOUSE_X_LOCAL = 8, MOUSE_Y_LOCAL = 0xa, CARGO = 0xe, NATION = 0x14 };
    frame_enter(0x16);
    PUSH(SI);
    set_local_word(PANEL_DRAWN, 0);
    CALLF0(menu_bar_create);
    CALLF(turn_indicator_fill, 4);
    CALLF0(minimap_centre_on_view);
    CALLF(turn_indicator_fill, 5);
    CALLF0(screen_redraw_all);
    if (data_byte(GAME_LOADED)) {
        /* (the computer players' idea of the prices, from each nation's market) */
        for (set_local_word(NATION, 0); local_int(NATION) < 4; set_local_word(NATION, local_int(NATION) + 1)) {
            CALLF(european_nation_select, local_word(NATION));
            for (set_local_word(CARGO, 0); local_int(CARGO) < 16; set_local_word(CARGO, local_int(CARGO) + 1)) {
                int16_t value = (int16_t)(int8_t)data_byte((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) +
                                                                      EUROPEAN_NATION_PRICES + local_int(CARGO))) - 1;
                if (value < 0)
                    value = 0;
                set_data_byte((uint16_t)(AI_CARGO_VALUES + local_int(NATION) * 16 + local_int(CARGO)), (uint8_t)value);
            }
        }
    }
    int done = 0;
    if (data_word(INDEPENDENCE_WON_PENDING)) {
        CALLF0(keyboard_flush);
        CALLF(music_change_mood, 3);
        CALLF0(game_end_show_score);
        CALLF0(screen_redraw_all);
        set_data_word(DEMONSTRATION_RUNNING, 0);
        set_data_word(REVEAL_MAP, 1);
        BX = GAME_WON_SECTION;
        set_local_word(ANSWER, CALLF0(message_show_game_text));
        if (local_word(ANSWER) == 2)        /* play on */
            set_data_word(DEMONSTRATION_RUNNING, 1);
        set_data_byte(HEADER_FLAGS, (uint8_t)(data_byte(HEADER_FLAGS) | 0x10));
        set_data_word(INDEPENDENCE_WON_PENDING, 0);
        if (!data_word(DEMONSTRATION_RUNNING))
            done = 1;
    }
    while (!done) {
        if (!data_byte(GAME_LOADED))
            set_data_word(END_OF_TURN, 0);
        if (!local_word(PANEL_DRAWN)) {
            draw_status_panel();
            set_local_word(PANEL_DRAWN, 1);
        }
        if (!data_byte(GAME_LOADED)) {
            CALLF0(european_nations_rank);
            for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
                set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_MOVES_USED), 0);
            show_nation((int16_t)data_word(PLAYER_NATION));
            CALLF0(natives_process_turn);
        }
        int16_t humans = nations_turns();
        if (data_word(WAIT_TIMES_OUT) && !data_byte(DEMONSTRATION_MODE) &&
            call_far_function(mouse_state, 2, local_address(MOUSE_X_LOCAL), local_address(MOUSE_Y_LOCAL)))
            set_data_word(WAIT_TIMES_OUT, 0);
        if (humans == 0 && !data_word(WAIT_TIMES_OUT) && !data_byte(DEMONSTRATION_MODE)) {
            /* (all computer players: the player still has a turn) */
            show_nation((int16_t)data_word(PLAYER_NATION));
            CALLF0(human_turn_run);
        }
        if (data_word(DEMONSTRATION_RUNNING)) {
            set_data_word(TURN, (uint16_t)(data_word(TURN) + 1));
            int16_t year = (int16_t)data_word(YEAR);
            if (year >= YEAR_SEASONS_BEGIN) {
                if (year == YEAR_SEASONS_BEGIN && data_word(SEASON) == 0) {
                    BX = SEASONS_BEGIN_SECTION;
                    CALLF0(message_show_game_text);
                }
                set_data_word(SEASON, (uint16_t)(data_word(SEASON) + 1));
                if ((int16_t)data_word(SEASON) > 1) {
                    set_data_word(SEASON, 0);
                    set_data_word(YEAR, (uint16_t)(data_word(YEAR) + 1));
                }
            } else {
                set_data_word(YEAR, (uint16_t)(year + 1));
            }
        }
        if (!data_byte(DEMONSTRATION_MODE) && !data_word(WAIT_TIMES_OUT) && data_word(DEMONSTRATION_RUNNING)) {
            CALLF0(game_check_end_conditions);
            if (data_word(INDEPENDENCE_WON_PENDING)) {
                CALLF(game_save_slot, 10);
                set_data_word(DEMONSTRATION_RUNNING, 0);
                CALLF0(program_run_closing);
            }
        }
        if (data_byte(DEMONSTRATION_MODE)) {
            demonstration_show();
            if ((data_byte(HEADER_FLAGS) & 1) || (int16_t)data_word(YEAR) > DEMONSTRATION_LAST_YEAR)
                set_data_byte(AI_DEMONSTRATION_KEEP_GOING, 1);
            uint16_t low = CALLF0(clock_ticks);
            int32_t now = (int32_t)(low | (uint32_t)DX << 16);
            if (now >= DEMONSTRATION_TICKS || data_byte(AI_DEMONSTRATION_KEEP_GOING)) {
                CALLF(game_save_slot, 5);
                set_data_word(DEMONSTRATION_RUNNING, 0);
                CALLF0(program_run_opening);
            }
        }
        if (!data_word(DEMONSTRATION_RUNNING))
            done = 1;
    }
    SI = POP();
    frame_leave();
    result_none();
}
