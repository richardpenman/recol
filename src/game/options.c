/* The GAME menu's dialogs and the cheat menu's displays (overlay 01): the game, colony report and
 * sound options, the music, finding a colony by name, the country's name at landfall, the debug
 * flags and the debug displays. They wait for the player: not checked against the original (but
 * message_set_version_strings). */
#include "orders.h"

/* The options shown with check boxes (message_set_flag n, AX, to DX's truth) and read back. */
static void set_check_box(uint16_t box, uint16_t on)
{
    AX = box;
    DX = on;
    CALLF0(message_set_flag);
}
static uint16_t check_box(uint16_t box)
{
    AX = box;
    return CALLF0(message_flag);
}

/* GAMEOPTIONS: the boxes for HEADER_FLAGS_HIGH's bits (water colour cycling: the bit set when off)
 * and the tutorial's hints. */
static const uint8_t GAME_OPTION_BITS[] = {
    OPTION_INDIAN_MOVES, OPTION_FOREIGN_MOVES, OPTION_FAST_SLIDE, HEADER_FLAG_END_OF_TURN, OPTION_AUTOSAVE,
    OPTION_COMBAT_ANALYSIS,
};

/* The game options (GAMEOPTIONS): showing the natives' and foreign moves, fast slides, End of Turn,
 * autosave, combat analysis, the water's colour cycling and the tutorial's hints. Cycling off, the
 * palette is set back. */
LIFTED_FAR_UNCHECKED(game_options_dialog) /* void (void) */
{
    CALLF0(message_clear_flags);
    for (unsigned i = 0; i < sizeof GAME_OPTION_BITS; i++)
        set_check_box((uint16_t)(i + 1), (uint16_t)((data_byte(HEADER_FLAGS_HIGH) & GAME_OPTION_BITS[i]) << 8));
    set_check_box(7, !(data_byte(HEADER_FLAGS_HIGH) & OPTION_NO_WATER_CYCLING));
    set_check_box(8, data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL);
    show_game_text(GAME_OPTIONS_SECTION);
    set_data_word(HEADER_FLAGS, data_word(HEADER_FLAGS) & (HEADER_FLAG_CHEAT_MODE << 8 | 0x7f));
    for (unsigned i = 0; i < sizeof GAME_OPTION_BITS; i++)
        if (check_box((uint16_t)(i + 1)))
            set_data_byte(HEADER_FLAGS_HIGH, data_byte(HEADER_FLAGS_HIGH) | GAME_OPTION_BITS[i]);
    if (!check_box(7))
        set_data_byte(HEADER_FLAGS_HIGH, data_byte(HEADER_FLAGS_HIGH) | OPTION_NO_WATER_CYCLING);
    if (check_box(8))
        set_data_byte(HEADER_FLAGS, data_byte(HEADER_FLAGS) | HEADER_FLAG_TUTORIAL);
    uint16_t cycling = !(data_byte(HEADER_FLAGS_HIGH) & OPTION_NO_WATER_CYCLING);
    set_data_word(PALETTE_CYCLING, cycling);
    if (!cycling)
        call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
    orders_return_void();
}

/* COLONYOPTIONS: a box per colony report (COLONY_REPORT_OPTIONS: the bit set when it is off), in
 * the order of the lines. */
static const uint16_t COLONY_REPORT_BITS[] = {0x002, 0x001, 0x080, 0x040, 0x020, 0x010, 0x008, 0x004, 0x100, 0x200};

LIFTED_FAR_UNCHECKED(colony_report_options_dialog) /* void (void) */
{
    CALLF0(message_clear_flags);
    for (unsigned i = 0; i < 10; i++)
        set_check_box((uint16_t)(i + 1), !(data_word(COLONY_REPORT_OPTIONS) & COLONY_REPORT_BITS[i]));
    show_game_text(COLONY_OPTIONS_SECTION);
    set_data_word(COLONY_REPORT_OPTIONS, data_word(COLONY_REPORT_OPTIONS) & 0xfc00);
    for (unsigned i = 0; i < 10; i++)
        if (!check_box((uint16_t)(i + 1)))
            set_data_word(COLONY_REPORT_OPTIONS, data_word(COLONY_REPORT_OPTIONS) | COLONY_REPORT_BITS[i]);
    orders_return_void();
}

/* SOUNDOPTIONS: the background music, the event music and the sound effects (kept in the header:
 * HEADER_TUTORIAL_SHOWN_3's bits 2, 4, 8). Not all on, the sound driver is told (command 1). */
LIFTED_FAR_UNCHECKED(sound_options_dialog) /* void (void) */
{
    CALLF0(message_clear_flags);
    set_check_box(1, data_word(BACKGROUND_MUSIC_ON));
    set_check_box(2, data_word(EVENT_MUSIC_ON));
    set_check_box(3, data_word(SOUND_EFFECTS_ON));
    show_game_text(SOUND_OPTIONS_SECTION);
    set_data_word(BACKGROUND_MUSIC_ON, check_box(1));
    set_data_word(EVENT_MUSIC_ON, check_box(2));
    uint16_t effects = check_box(3);
    set_data_word(SOUND_EFFECTS_ON, effects);
    uint8_t saved = (uint8_t)(data_byte(HEADER_TUTORIAL_SHOWN_3) & 0xf1);
    if (data_word(BACKGROUND_MUSIC_ON))
        saved |= 2;
    if (data_word(EVENT_MUSIC_ON))
        saved |= 4;
    if (effects)
        saved |= 8;
    set_data_byte(HEADER_TUTORIAL_SHOWN_3, saved);
    if (!data_word(EVENT_MUSIC_ON) || !data_word(BACKGROUND_MUSIC_ON) || !effects)
        CALLF(sound_driver_command, 1);
    orders_return_void();
}

/* The menu's line of a music track (PICKMUSIC: 1-8 the tracks 0x20-0x27, 9-12 the tracks 0x39, 0x38,
 * 0x3a, 0x3b, 13-15 the independence, military and Indian tunes asked in a second menu), from 0x20;
 * 0 for none. */
static const uint8_t MUSIC_LINES[] = {1, 2, 3, 4, 5, 6, 7, 8, 13, 13, 13, 13, 13, 13, 14, 14,
                                      14, 14, 15, 15, 0, 15, 15, 0, 10, 9, 11, 12};
static const uint8_t MUSIC_TRACKS[] = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x39, 0x38, 0x3a, 0x3b};

/* The music played chosen (PICKMUSIC, the track playing highlighted; the independence
 * (PICKINDEPENDENCE), military (PICKMILITARY) and Indian (PICKINDIAN) tunes in second menus). */
LIFTED_FAR_UNCHECKED(music_pick_dialog) /* void (void) */
{
    orders_frame_open(8, 0);
    uint16_t line = 0, track = 0;
    uint16_t playing = (uint16_t)(data_word(MUSIC_TRACK) - 0x20);
    if (playing < sizeof MUSIC_LINES)
        line = MUSIC_LINES[playing];
    AX = PICK_MUSIC_SECTION;
    BX = GAME_TEXT_FILE;
    DX = line;
    CALLF0(message_load);
    FarPointer message = far_pointer_result();
    if (!far_pointer_is_null(message)) {
        if (line)
            CALLF(message_element_set_highlighted, message.offset, message.segment, line, 1);
        int16_t answer = S16(call_far_function_popping(message_run, 2, message.offset, message.segment));
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
        if (answer >= 1 && answer <= 12) {
            track = MUSIC_TRACKS[answer - 1];
        } else if (answer == 13) {
            int16_t tune = show_game_text(PICK_INDEPENDENCE_SECTION);
            if (tune)
                track = U16(tune + 0x28);
        } else if (answer == 14) {
            int16_t tune = show_game_text(PICK_MILITARY_SECTION);
            if (tune)
                track = U16(tune + 0x2d);
        } else if (answer == 15) {
            int16_t tune = show_game_text(PICK_INDIAN_SECTION);
            if (tune > 2)
                tune++;
            if (tune)
                track = U16(tune + 0x31);
        }
        if (track) {
            set_data_word(MUSIC_TRACK, track);
            sound_effect(track);
        }
    }
    orders_frame_close();
    orders_return_void();
}

/* The cheat menu's debug flags (DEBUG.TXT's OPTIONS): DEBUG_FLAGS' 7 bits. */
LIFTED_FAR_UNCHECKED(debug_flags_dialog) /* void (void) */
{
    orders_frame_open(2, 0);
    CALLF0(message_clear_flags);
    for (uint16_t bit = 0; bit < 7; bit++)
        set_check_box((uint16_t)(bit + 1), (uint16_t)((1 << bit) & data_word(DEBUG_FLAGS)));
    AX = DEBUG_OPTIONS_SECTION;
    BX = DEBUG_FILE_2;
    DX = 0;
    CALLF0(message_show);
    set_data_word(DEBUG_FLAGS, 0);
    for (uint16_t bit = 0; bit < 7; bit++)
        if (check_box((uint16_t)(bit + 1)))
            set_data_word(DEBUG_FLAGS, (uint16_t)(data_word(DEBUG_FLAGS) | 1 << bit));
    orders_frame_close();
    orders_return_void();
}

/* The view centred on the colony whose name the player types (FINDCITY; the view mode), if the
 * viewing nation has seen it (or the whole map is shown); otherwise NOCITY. */
LIFTED_FAR_UNCHECKED(colony_find_by_name) /* void (void) */
{
    orders_frame_open(4, 0);
    int16_t found = -1;
    AX = FIND_CITY_SECTION;
    BX = GAME_TEXT_FILE;
    DX = EMPTY_STRING;
    if (call_far_function_popping(message_show_text_input, 1, 0x17) == 0) {
        for (int16_t colony = 0; found < 0 && colony < S16(data_word(COLONY_COUNT)); colony++) {
            CALLF(colony_select, U16(colony));
            if (CALLF(crt_stricmp, MESSAGE_INPUT_TEXT, U16(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME)))
                continue;
            uint16_t record = data_word(SELECTED_COLONY_RECORD);
            if (S16(data_word(VIEWING_NATION)) >= 4 ||
                ((uint8_t)CALLF(map_visibility, data_byte(record), data_byte((uint16_t)(record + 1))) &
                 (0x10 << data_byte(VIEWING_NATION))) ||
                data_word(REVEAL_MAP))
                found = colony;
        }
        if (found >= 0) {
            CALLF0(view_mode_enter);
            uint16_t record = data_word(SELECTED_COLONY_RECORD);
            CALLF(map_view_centre_on, data_byte(record), data_byte((uint16_t)(record + 1)), 0);
        } else {
            CALLF(message_set_string, 0, MESSAGE_INPUT_TEXT, DS);
            show_game_text(NO_CITY_SECTION);
        }
    }
    orders_frame_close();
    orders_return_void();
}

/* The version and its date in the messages' strings 0 and 1. */
LIFTED_FAR(message_set_version_strings) /* void (void) */
{
    CALLF(message_set_string, 0, VERSION_STRING, DS);
    CALLF(message_set_string, 1, VERSION_DATE_STRING, DS);
    orders_return_void();
}

/* The first landfall: its event, then the name of the player's new country asked (LANDHO, the
 * country's name first shown; up to 23 characters), and the tutorial's TUTORIAL2. */
LIFTED_FAR_UNCHECKED(landfall_ask_country_name) /* void (void) */
{
    CALLF(first_event_show, 1);
    set_data_word(MESSAGE_ADVISOR, 0);
    uint16_t name = (uint16_t)(PLAYERS + data_word(PLAYING_NATION) * PLAYER_SIZE + PLAYER_COUNTRY_NAME);
    AX = LANDHO_SECTION;
    BX = GAME_TEXT_FILE;
    DX = name;
    call_far_function_popping(message_show_text_input, 1, 0x17);
    CALLF(crt_strcpy, (uint16_t)(PLAYERS + data_word(PLAYING_NATION) * PLAYER_SIZE + PLAYER_COUNTRY_NAME),
          MESSAGE_INPUT_TEXT);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL)
        show_with_advisor(TUTORIAL2_SECTION, 0);
    orders_return_void();
}

/* The cheat menu's test: the unit and colony counts (DEBUG.TXT's TEST); the header's flags 1, 2
 * and 8 cleared first. */
LIFTED_FAR_UNCHECKED(debug_test_routine) /* void (void) */
{
    set_data_byte(HEADER_FLAGS, (uint8_t)(data_byte(HEADER_FLAGS) & 0xf4));
    int16_t units = S16(data_word(UNIT_COUNT)), colonies = S16(data_word(COLONY_COUNT));
    CALLF(message_set_number, 0, U16(units), U16(units < 0 ? 0xffff : 0));
    CALLF(message_set_number, 1, U16(colonies), U16(colonies < 0 ? 0xffff : 0));
    AX = TEST_SECTION;
    BX = DEBUG_FILE;
    DX = 0;
    CALLF0(message_show);
    orders_return_void();
}

/* The cheat menu's memory display (DEBUG.TXT's MEMORY): the largest free block, the menu bar's
 * long at +0x4a, the near heap's largest free block (_memmax), the stack never used and the word at 0x27b2. */
LIFTED_FAR_UNCHECKED(debug_show_memory) /* void (void) */
{
    CALLF0(memory_largest_free);
    set_data_word(MESSAGE_NUMBERS, AX);
    set_data_word(MESSAGE_NUMBERS + 2, DX);
    FarPointer form = data_far_pointer(CURRENT_FORM);
    set_data_word(MESSAGE_NUMBERS + 4, far_word(form, 0x4a));
    set_data_word(MESSAGE_NUMBERS + 6, far_word(form, 0x4c));
    set_data_word(MESSAGE_NUMBERS + 8, CALLF0(crt_memmax));
    set_data_word(MESSAGE_NUMBERS + 10, 0);
    int16_t unused = S16(CALLF0(stack_measure_unused));
    set_data_word(MESSAGE_NUMBERS + 12, U16(unused));
    set_data_word(MESSAGE_NUMBERS + 14, unused < 0 ? 0xffff : 0);
    set_data_word(MESSAGE_NUMBERS + 16, data_word(0x27b2));
    set_data_word(MESSAGE_NUMBERS + 18, 0);
    AX = MEMORY_SECTION;
    BX = DEBUG_FILE_3;
    DX = 0;
    CALLF0(message_show);
    orders_return_void();
}

/* The cheat menu's colony sites: each tile of the view shows its visibility layer's low 4 bits
 * (the computer players' value of a colony there), until a key or click. */
LIFTED_FAR_UNCHECKED(debug_show_colony_sites) /* void (void) */
{
    orders_frame_open(4, 0);
    for (int16_t x = S16(data_word(VIEW_LEFT)); x <= S16(data_word(VIEW_RIGHT)); x++)
        for (int16_t y = S16(data_word(VIEW_TOP)); y <= S16(data_word(VIEW_BOTTOM)); y++)
            CALLF(map_tile_draw_number, U16(x), U16(y), CALLF(map_visibility, U16(x), U16(y)) & 0x0f, 0x0f);
    CALLF0(wait_for_key_or_click);
    CALLF(map_view_redraw, 1);
    orders_frame_close();
    orders_return_void();
}

/* The cheat menu's strategy: the viewing nation's 64 computer goals (AI_GOALS: x, y, the kind and a
 * number, drawn on their tiles in the kind's colour), then per land region 1-14 a line: its tiles,
 * the nation's value of it and the region's flags in binary. */
LIFTED_FAR_UNCHECKED(debug_show_strategy) /* void (void) */
{
    orders_frame_open(0x54, 1);
    int16_t nation = S16(data_word(VIEWING_NATION));
    for (int16_t i = 0; i < 64; i++) {
        uint16_t goal = (uint16_t)(AI_GOALS + (nation * 64 + i) * 4);
        if (data_byte((uint16_t)(goal + 2)) != 0xff)
            CALLF(map_tile_draw_number, U16((int8_t)data_byte(goal)), U16((int8_t)data_byte((uint16_t)(goal + 1))),
                  U16((int8_t)data_byte((uint16_t)(goal + 3))), U16((int8_t)data_byte((uint16_t)(goal + 2)) + 1));
    }
    CALLF0(wait_for_key_or_click);
    CALLF(map_view_redraw, 1);
    uint16_t text = orders_local(0x50);
    for (int16_t region = 1; region < 15; region++) {
        WB(SS, text, 0);
        CALLF(text_append_number, text, SS, U16(region));
        CALLF(text_append_full_stop, text);
        CALLF(text_append_open_parenthesis, text);
        CALLF(text_append_number, text, SS, data_word((uint16_t)(REGION_TILE_COUNTS + region * 2)));
        CALLF(text_append_close_parenthesis, text);
        CALLF(text_append_space, text);
        CALLF(text_append_number, text, SS, data_byte((uint16_t)(AI_REGION_VALUES + nation * 16 + region)));
        CALLF(text_append_space, text);
        CALLF(text_append_binary_byte, text, SS, data_byte((uint16_t)(REGION_FLAGS + region)));
        CALLF(tiny_text_draw_colored, text, SS, 5, U16(region * 7 + 10), 0x0f);
    }
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 200, 320, 0);
    CALLF0(wait_for_key_or_click);
    CALLF(map_view_redraw, 1);
    orders_frame_close();
    orders_return_void();
}

/* The hidden terrain (the cheat menu): the view drawn three times more with VIEW_HIDDEN_TERRAIN 1 to
 * 3, dissolving into each, then after a key or click back (H: dissolving back step by step). */
LIFTED_FAR_UNCHECKED(map_view_show_hidden_terrain) /* void (void) */
{
    orders_frame_open(6, 0);
    for (uint16_t step = 0; step <= 3; step++) {
        set_data_word(VIEW_HIDDEN_TERRAIN, step);
        AX = data_word(REVEAL_MAP) ? 0xffff : data_word(VIEWING_NATION);
        CALLF0(map_view_draw);
        CALLF0(map_view_copy_background);
        CALLF0(map_view_dissolve);
    }
    set_data_word(VIEW_HIDDEN_TERRAIN, 0);
    uint16_t key = CALLF0(wait_for_key_or_click);
    if (data_byte((uint16_t)(CTYPE_CLASSES + key)) & CTYPE_LOWER)
        key = (uint16_t)(key - 0x20);
    if (key == 'H') {
        for (int16_t step = 2; step >= 0; step--) {
            set_data_word(VIEW_HIDDEN_TERRAIN, U16(step));
            AX = data_word(REVEAL_MAP) ? 0xffff : data_word(VIEWING_NATION);
            CALLF0(map_view_draw);
            CALLF0(map_view_copy_background);
            CALLF0(map_view_dissolve);
        }
    }
    CALLF(map_view_redraw, 1);
    orders_frame_close();
    orders_return_void();
}
