/* Starting the program and a game (overlay 26, segments 0000 and 011e): program_run sets up the
 * screen, the fonts, the names and the sprites, then the opening menu (a new game in the New
 * World or America, a game loaded, the Hall of Fame), then the game; new_game_create makes the new
 * game: the player's choices (new_game_choose_settings), the King's audience, the map, the
 * nations and their first units. Also the message boxes' two styles (the opening's, the game's).
 *
 * The functions that wait for the player or animate are LIFTED_FAR_UNCHECKED; the others are
 * checked against the originals. */
#include "start.h"

#include <stdio.h>

#include "platform/platform.h"
#include "helpers.h"

/* ---- the screen and the message boxes' styles ---- */

static void set_game_message_style(void)
{
    static const struct {
        uint16_t word, color;
    } styles[] = {
        {0x1f50, 3}, {0x1f52, 4}, {0x1f4a, 0}, {0x1f4e, 1}, {0x1f4c, 2}, {0x1f42, 5}, {0x1f40, 5},
        {0x1f44, 7}, {0x1f46, 8}, {0x1f48, 9},
    };
    for (unsigned i = 0; i < sizeof styles / sizeof styles[0]; i++)
        set_data_word(styles[i].word, data_byte(U(GAME_COLORS + styles[i].color)));
    set_data_word(MESSAGE_BOX_BACKGROUND, GAME_MESSAGE_BACKGROUND);
    set_data_word(MESSAGE_GAME_STYLE, 1);
    AX = data_byte(U(GAME_COLORS + 9));
}

/* The game's: the colours of NAMES.TXT's @COLORS, the wood behind the boxes. */
LIFTED_FAR(message_style_set_game) /* void (void) */
{
    set_game_message_style();
    result_none();
}

/* The opening's: fixed colours, the opening's tiles behind the boxes. */
LIFTED_FAR(message_style_set_opening) /* void (void) */
{
    static const struct {
        uint16_t word, value;
    } styles[] = {
        {0x1f4a, 0xfe}, {0x1f4e, 0xfc}, {0x1f4c, 8}, {0x1f44, 0x2e}, {0x1f50, 0xfd}, {0x1f46, 0xfd},
        {0x1f42, 0x37}, {0x1f40, 0x37}, {0x1f48, 0x37},
    };
    for (unsigned i = 0; i < sizeof styles / sizeof styles[0]; i++)
        set_data_word(styles[i].word, styles[i].value);
    set_data_word(MESSAGE_BOX_BACKGROUND, OPENING_MESSAGE_BACKGROUND);
    set_data_word(U(MESSAGE_STYLE_COLORS + 0x12), 0);
    set_data_word(MESSAGE_GAME_STYLE, 0);
    AX = 0;
    result_none();
}

static void set_game_palette(void) { call_far_function_popping(palette_set, 2, 0xfc00, 0xa000); }

/* The screen cleared, the game's palette and message style. */
static void prepare_for_game(void)
{
    CF0(screen_clear);
    set_game_palette();
    CF0(message_style_set_game);
}
LIFTED_FAR(screen_prepare_for_game) /* void (void) */
{
    prepare_for_game();
    result_none();
}

/* The screen cleared, the opening's message style. */
LIFTED_FAR(screen_prepare_for_opening) /* void (void) */
{
    CF0(screen_clear);
    CF0(message_style_set_opening);
    result_none();
}

/* The VGA's palette faded to black. */
LIFTED_FAR_UNCHECKED(screen_fade_out) /* void (void) */
{
    enum { PALETTE = 0x300 };
    frame_enter(0x300);
    call_far_function_popping(palette_read_vga, 2, local_address(PALETTE), SS);
    AX = 0;
    call_far_function_popping(palette_fade_out, 2, local_address(PALETTE), SS);
    frame_leave();
    result_none();
}

/* The background surface copied to the screen surface, and the whole screen shown. */
static void show_background(void)
{
    AX = 0;
    DX = 0;
    BX = 0x140;
    call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_ARGS(SCREEN_SURFACE),
                              SURFACE_ARGS(BACKGROUND_SURFACE));
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
}

/* The same after a message drawn without its box (message_next_without_box): the pictures shown
 * between the new game's questions. */
static void show_background_for_message(void)
{
    CF0(message_next_without_box);
    show_background();
}

/* ---- the terrain's tiles ---- */

/* A sprite sheet's first 12 sprites drawn into 16 x 16 tiles of memory pages (a page each): the
 * pages, or a null pointer (STARTUP_ERROR says why). */
LIFTED_FAR(tile_sheet_load) /* void far *(char *name) */
{
    enum {
        TILE_RECORD = 0x24, TILE_HEIGHT = 0x22, TILE_PIXELS = 0x20, TILE_PIXELS_SEGMENT = 0x1e, PAGES = 0x1c,
        PAGES_SEGMENT = 0x1a, SHEET = 0x18, SHEET_SEGMENT = 0x16, RESULT = 0x14, RESULT_SEGMENT = 0x12,
        SEGMENT = 0x0a, COUNT = 0x06, TILES = 12,
    };
    frame_enter(0x24);
    save_si_di();
    set_local_word(RESULT_SEGMENT, 0);
    set_local_word(RESULT, 0);
    set_local_word(COUNT, TILES);
    CF(memory_allocate_pages, TILES);
    FarPointer pages = far_pointer_result();
    set_local_word(PAGES_SEGMENT, pages.segment);
    if (far_pointer_is_null(pages)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_TILE_MEMORY);
        goto end;
    }
    AX = 0x4000;
    BX = frame_arg(0);
    CF0(sprite_sheet_load);
    FarPointer sheet = far_pointer_result();
    set_local_far(SHEET, SHEET_SEGMENT, sheet);
    if (far_pointer_is_null(sheet)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_TILE_SHEET);
        goto end;
    }
    set_local_word(PAGES, pages.offset);
    set_local_word(TILE_HEIGHT, 0x10);
    set_local_word(TILE_RECORD, 0x10);
    set_local_word(SEGMENT, pages.segment);
    CX = pages.offset;      /* (as the original's loop leaves it: memory_free passes it on to DOS) */
    for (uint16_t i = 0; i < TILES; i++) {
        set_local_word(TILE_PIXELS, U(pages.offset + i * 0x100));
        set_local_word(TILE_PIXELS_SEGMENT, pages.segment);
        AX = U(i + 1);
        BX = local_address(TILE_RECORD);
        DX = 0;
        call_far_function_popping(sprite_draw, 3, 0, sheet.offset, sheet.segment);
    }
    free_memory(sheet);
    set_local_word(RESULT, pages.offset);
    set_local_word(RESULT_SEGMENT, pages.segment);
end:;
    FarPointer result = local_far(RESULT, RESULT_SEGMENT);
    restore_si_di();
    frame_leave();
    start_return_far(result);
}

/* TERRAIN_SPRITES from "terrain": 0, or 1 when it could not be made. */
LIFTED_FAR(terrain_sprites_load) /* int (void) */
{
    PUSH(SI);
    CF(tile_sheet_load, TERRAIN_SHEET_NAME);
    set_data_word(TERRAIN_SPRITES, AX);
    set_data_word(U(TERRAIN_SPRITES + 2), DX);
    uint16_t failed = !(DX | data_word(TERRAIN_SPRITES));
    SI = POP();
    result_word(failed);
}

/* ---- the King ---- */

/* A sprite sheet (the sprite arena emptied first) drawn into the background surface, at its full
 * size, where its record says. */
static void draw_king_sheet(uint16_t name)
{
    enum { SHEET_SEGMENT = 0x02 };
    CF0(sprite_arena_reset);
    BX = name;
    AX = 0;
    CF0(sprite_arena_load_sheet);
    FarPointer sheet = far_pointer_result();
    set_local_word(SHEET_SEGMENT, sheet.segment);
    if (!far_pointer_is_null(sheet)) {
        AX = 1;
        DX = far_word(sheet, 0x46);
        BX = BACKGROUND_SURFACE;
        call_far_function_popping(sprite_draw_scaled, 4, 100, far_word(sheet, 0x48), sheet.offset, sheet.segment);
    }
}

/* The King in his throne room (the picture `background`, the country's sheet, the King's), with
 * a GAME.TXT section in his font: at the start (1, 1: "KING1", his music), or at the end of the
 * war of independence (1 and not 1: he has won; otherwise he has lost). The palette cycling and the
 * game's message style are off meanwhile. */
LIFTED_FAR_UNCHECKED(king_audience_show) /* int (int background, int won, char *section) */
{
    enum { SHEET_SEGMENT = 0x02, SAVED_COLOR_3 = 0x06, CYCLING = 0x08, FONT_SEGMENT = 0x0a, FONT = 0x0c, NAME = 0x20,
           PALETTE = 0x320 };
    frame_enter(0x320);
    save_si_di();
    set_local_word(FONT_SEGMENT, 0);
    set_local_word(FONT, 0);
    set_local_word(CYCLING, data_word(PALETTE_CYCLING));
    set_data_word(PALETTE_CYCLING, 0);
    set_data_word(MESSAGE_GAME_STYLE, 0);
    uint16_t name = local_address(NAME);
    uint16_t background = frame_arg(0);
    CF(crt_strcpy, name, KING_BACKGROUND_PICTURE);
    append_number(name, background);
    if (!CF(picture_load, name, SURFACE_ARGS(BACKGROUND_SURFACE), 0, local_address(PALETTE), SS)) {
        if (data_word(PLAYER_NATION) <= 3) {
            static const uint16_t countries[] = {0x22fa, 0x2301, 0x2308, 0x230e};
            CF(crt_strcpy, name, countries[data_word(PLAYER_NATION)]);
        }
        append_number(name, background);
        draw_king_sheet(name);
        if (background == 1) {
            if (frame_arg(1) == 1) {
                CF(crt_strcpy, name, KING_SHEET);
                CF(music_play_track, 0x3e);
            } else {
                CF(crt_strcpy, name, KING_LOSE_SHEET);
            }
        } else {
            CF(crt_strcpy, name, KING_WIN_SHEET);
        }
        draw_king_sheet(name);
        CF0(screen_clear);
        call_far_function_popping(palette_set, 2, local_address(PALETTE), SS);
        show_background();
        /* his words in his font (or the tiny one), in his colours */
        BX = KING_FONT_NAME;
        CF0(font_load);
        set_local_word(FONT, AX);
        set_local_word(FONT_SEGMENT, DX);
        FarPointer font = local_far(FONT, FONT_SEGMENT);
        if (far_pointer_is_null(font))
            font = data_far_pointer(TINY_FONT);
        set_data_word(MESSAGE_FONT, font.offset);
        set_data_word(U(MESSAGE_FONT + 2), font.segment);
        uint16_t color_0 = data_word(U(MESSAGE_STYLE_COLORS + 0xa)), color_3 = data_word(U(MESSAGE_STYLE_COLORS + 0x10));
        set_local_word(SAVED_COLOR_3, data_word(U(MESSAGE_STYLE_COLORS + 0x12)));
        set_data_word(U(MESSAGE_STYLE_COLORS + 0xa), 0xf2);
        set_data_word(U(MESSAGE_STYLE_COLORS + 0x10), 0x2f);
        set_data_word(U(MESSAGE_STYLE_COLORS + 0x12), 0);
        set_data_byte(MESSAGE_NEXT_FLAGS, data_byte(MESSAGE_NEXT_FLAGS) | 0x18);
        BX = frame_arg(2);
        CF0(message_show_game_text);
        set_data_word(U(MESSAGE_STYLE_COLORS + 0xa), color_0);
        set_data_word(U(MESSAGE_STYLE_COLORS + 0x10), color_3);
        set_data_word(U(MESSAGE_STYLE_COLORS + 0x12), local_word(SAVED_COLOR_3));
        CF0(screen_clear);
        set_game_palette();
    }
    if (local_word(FONT_SEGMENT) | local_word(FONT))
        free_memory(local_far(FONT, FONT_SEGMENT));
    set_data_word(MESSAGE_FONT, data_word(LARGE_FONT));
    set_data_word(U(MESSAGE_FONT + 2), data_word(U(LARGE_FONT + 2)));
    set_data_word(MESSAGE_GAME_STYLE, 1);
    uint16_t cycling = local_word(CYCLING);
    set_data_word(PALETTE_CYCLING, cycling);
    restore_si_di();
    frame_leave();
    result_word(cycling);
}

/* The new viceroy's audience with the King ("VICEROY"; the Dutch: "VICEROY2"). */
LIFTED_FAR_UNCHECKED(viceroy_audience_show) /* void (void) */
{
    enum { SECTION = 0x14 };
    frame_enter(0x14);
    uint16_t section = local_address(SECTION);
    CF(crt_strcpy, section, VICEROY_SECTION);
    if (data_word(PLAYER_NATION) == 3)
        append_number(section, 2);
    uint16_t result = CF(king_audience_show, 1, 1, section);
    frame_leave();
    result_word(result);
}

/* ---- the new game ---- */

/* The player's choices for a new game: the difficulty (the easiest: the tutorial's hints on), the
 * nation (or several: a multi-player game), the leader's name and the nation's introduction (the
 * GAME.TXT sections NATION<n>A and NATION<n>B). With QUIT_REQUESTED (the game runs by itself) a
 * nation at random at the third level. 0, or 1 when the player went back. */
LIFTED_FAR_UNCHECKED(new_game_choose_settings) /* int (void) */
{
    enum { HAS_PICTURE = 0x02, NEXT_PLAYER = 0x04, CHOICE = 0x0a, RESULT = 0x0c, MESSAGE_SEGMENT = 0x0e,
           MESSAGE = 0x10, SECTION = 0x60 };
    frame_enter(0x60);
    save_si_di();
    set_local_word(RESULT, 1);
    if (!data_byte(QUIT_REQUESTED)) {
        if (CF0(difficulty_choose))
            goto end;
    } else {
        set_data_byte(DIFFICULTY, 2);
    }
    if (!data_byte(DIFFICULTY))
        set_data_byte(HEADER_FLAGS, data_byte(HEADER_FLAGS) | HEADER_FLAG_TUTORIAL);
    if (!data_byte(QUIT_REQUESTED)) {
        if (CF0(player_nation_choose))
            goto end;
    } else {
        set_data_word(PLAYER_NATION, CF(random_between, 0, 3));
    }
    set_local_word(CHOICE, data_word(PLAYER_NATION));
    if (local_int(CHOICE) > 3)
        set_data_word(PLAYER_NATION, 0);
    if (!data_byte(QUIT_REQUESTED)) {
        /* the leader's name, then the nation's introduction in two parts */
        set_local_word(HAS_PICTURE, CF(picture_load_into_surface, WOOD_PANEL_PICTURE_3, SURFACE_ARGS(BACKGROUND_SURFACE), 0) == 0);
        if (local_word(HAS_PICTURE))
            show_background_for_message();
        AX = LEADER_NAME_SECTION;
        BX = GAME_TEXT_FILE;
        DX = U(PLAYERS + data_word(PLAYER_NATION) * PLAYER_SIZE);
        if (call_far_function_popping(message_show_text_input, 1, 0x17))
            goto end;
        uint16_t section = local_address(SECTION);
        CF(crt_strcpy, section, TEXT_INPUT);
        CF(crt_far_strcpy, U(PLAYERS + data_word(PLAYER_NATION) * PLAYER_SIZE), DS, section, SS);
        CF(crt_strcpy, section, NATION_INTRODUCTION_SECTION);
        WB(SS, U(section + 6), (uint8_t)(RB(SS, U(section + 6)) + data_byte(PLAYER_NATION)));
        if (local_word(HAS_PICTURE))
            show_background_for_message();
        BX = section;
        CF0(message_show_game_text);
        WB(SS, U(section + 7), (uint8_t)(RB(SS, U(section + 7)) + 1));
        if (local_word(HAS_PICTURE))
            show_background_for_message();
        BX = section;
        CF0(message_show_game_text);
    }
    /* every nation is the computer's, then the player's is not */
    for (int nation = 0; nation < 4; nation++) {
        uint16_t player = U(PLAYERS + nation * PLAYER_SIZE);
        set_data_byte(U(player + PLAYER_CONTROL), PLAYER_CONTROL_COMPUTER);
        set_data_word(U(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + 0x2c), 0);
        set_data_word(U(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + 0x2a), 0);
        set_data_byte(U(player + PLAYER_UNKNOWN_30), 0);
    }
    if (local_word(CHOICE) != NATION_CHOICE_MULTIPLAYER) {
        set_data_byte(U(PLAYERS + local_word(CHOICE) * PLAYER_SIZE + PLAYER_CONTROL), 0);
    } else {
        /* several players: the nations checked */
        FarPointer message = load_message(GAME_TEXT_FILE, MULTIPLAYER_SECTION);
        set_local_word(MESSAGE_SEGMENT, message.segment);
        if (far_pointer_is_null(message))
            goto end;
        set_local_word(MESSAGE, message.offset);
        for (uint16_t nation = 0; nation < 4; nation++) {
            CF(string_table_entry_far, CF(nation_original_people_name, nation));
            CF(message_add_checkbox, message.offset, message.segment, AX, DX, U(nation + 1), 1);
        }
        run_message(message);
        free_memory(message);
        int players = 0;
        set_local_word(HAS_PICTURE, 0);
        set_local_word(NEXT_PLAYER, U(PLAYERS + PLAYER_CONTROL));
        set_local_word(CHOICE, 0);
        for (uint16_t nation = 0; nation < 4; nation++)
            if (data_word(MESSAGE_FLAGS) & (1u << nation)) {
                players++;
                set_data_word(PLAYER_NATION, nation);
                set_data_byte(U(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL), 0);
            }
        if (!players) {
            set_data_word(PLAYER_NATION, 0);
            set_data_byte(U(PLAYERS + PLAYER_CONTROL), 0);
        }
        if (players > 1)
            set_data_byte(MULTIPLAYER_FLAGS, data_byte(MULTIPLAYER_FLAGS) | MULTIPLAYER_FLAG);
    }
    set_local_word(RESULT, 0);
end:;
    uint16_t result = local_word(RESULT);
    restore_si_di();
    frame_leave();
    result_word(result);
}

/* A nation's first unit (in Europe: at x = y = nation - 28), bound for its landing place. */
static int16_t create_first_unit(uint16_t nation, uint16_t type, uint8_t orders)
{
    uint16_t place = U(nation - 0x1c);
    int16_t unit = (int16_t)CF(unit_create, type, nation, place, place);
    uint16_t record = U(UNITS + unit * UNIT_SIZE);
    uint16_t european = U(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE);
    set_data_byte(U(record + UNIT_ORDERS), orders);
    set_data_byte(U(record + UNIT_GOTO_X), data_byte(U(european + EUROPEAN_NATION_LANDING_X)));
    set_data_byte(U(record + UNIT_GOTO_Y), data_byte(U(european + EUROPEAN_NATION_LANDING_Y)));
    return unit;
}

static void unhide_mouse_pointer(void)
{
    if (!data_byte(QUIT_REQUESTED) && data_word(MOUSE_PRESENT))
        CF0(mouse_pointer_unhide);
}

/* A new game: the header's defaults, the player's choices, the King's audience, then (the voyage
 * across the ocean shown meanwhile) the map, generated (the New World) or loaded and generated
 * from AMER2.MP (America: `america`), the nations, the first units (a caravel (the Dutch: a
 * merchantman), a soldier and a pioneer, the Spanish soldier a veteran, the pioneer a hardy one for
 * the Spanish or a human player at the easier levels), the villages. 0, or 1 when the player went
 * back, or another failure. */
LIFTED_FAR_UNCHECKED(new_game_create) /* int (int america) */
{
    enum { RESULT = 0x02, NATION = 0x06, HUMAN = 0x08, I = 0x0a, UNIT = 0x0c };
    frame_enter(0xe);
    PUSH(SI);
    uint16_t america = frame_arg(0);
    CF(crt_strcpy, MAP_FILE_NAME, AMERICA_MAP_NAME);
    set_data_word(U(GAME_HEADER + 8), america);
    set_data_word(HEADER_FLAGS, 0xc600);
    set_data_word(HEADER_TUTORIAL_SHOWN_3, 0xe);
    set_local_word(RESULT, 1);
    set_data_word(BACKGROUND_MUSIC_ON, 1);
    set_data_word(EVENT_MUSIC_ON, 1);
    set_data_word(SOUND_EFFECTS_ON, 1);
    static const uint16_t minus_one[] = {0x53a4, TORY_NATION, INTERVENTION_NATION, MERCENARY_NATION};
    for (unsigned i = 0; i < 4; i++)
        set_data_word(minus_one[i], 0xffff);
    static const uint16_t zero[] = {PLAYING_NATION, VIEWING_NATION, TRADE_ROUTE_COUNT, REVEAL_MAP, GAME_HEADER,
                                    REBEL_PERCENT, REBEL_PERCENT_ANNOUNCED};
    for (unsigned i = 0; i < sizeof zero / sizeof zero[0]; i++)
        set_data_word(zero[i], 0);
    for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1))
        set_data_word(U(WAR_DECLARED_TURNS + 2 * local_word(I)), 0xffff);
    for (set_local_word(I, 0); local_int(I) < 16; local_word_add(I, 1))
        set_data_word(U(MARKET_FOREIGN_VOLUME + 2 * local_word(I)), CF(random_between, 600, 1000));
    for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1)) {
        set_data_word(U(REF_UNIT_COUNTS + 2 * local_word(I)), 0);
        set_data_word(U(INTERVENTION_UNIT_COUNTS + 2 * local_word(I)), 0);
    }
    CF(crt_memset, FIRST_EVENTS, 0, 4);
    if (CF0(new_game_choose_settings))
        goto end;
    /* the Royal Expeditionary Force grows with the difficulty */
    uint16_t difficulty = data_byte(DIFFICULTY);
    set_data_word(REF_UNIT_COUNTS, U(difficulty * 8 + 15));
    set_data_word(U(REF_UNIT_COUNTS + 2), U((difficulty + 1) * 5));
    set_data_word(U(REF_UNIT_COUNTS + 6), U(difficulty * 6 + 2));
    set_data_word(U(REF_UNIT_COUNTS + 4), U(difficulty * 3 + 2));
    if (!data_byte(QUIT_REQUESTED))
        CF0(viceroy_audience_show);
    CF0(mouse_pointer_hide);
    AX = 0x39;
    CF0(sound_command);
    CF0(voyage_step);
    set_local_word(RESULT, 2);
    if (!america) {
        set_data_word(MAP_GENERATED, 1);
        set_data_word(MAP_WIDTH, NEW_WORLD_MAP_WIDTH);
        set_data_word(MAP_HEIGHT, NEW_WORLD_MAP_HEIGHT);
        set_data_word(MAP_TILE_COUNT, NEW_WORLD_MAP_WIDTH * NEW_WORLD_MAP_HEIGHT);
        set_data_word(U(MAP_TILE_COUNT + 2), 0);
    }
    AX = 0;
    if (CF0(map_load_size_and_allocate))
        goto end;
    CF0(voyage_step);
    if (america) {
        if (CF0(map_load)) {
            set_data_word(STARTUP_ERROR, data_word(MAP_ERROR));
            goto end;
        }
        /* the first and the last rows of the terrain layer's surface */
        AX = 0;
        DX = 0;
        BX = data_word(MAP_WIDTH);
        call_far_function_popping(fill_rectangle, 6, 0x18, 1, SURFACE_ARGS(TERRAIN_LAYER_SURFACE));
        DX = U(data_word(MAP_HEIGHT) - 1);
        AX = 0;
        BX = data_word(MAP_WIDTH);
        call_far_function_popping(fill_rectangle, 6, 0x18, 1, SURFACE_ARGS(TERRAIN_LAYER_SURFACE));
    }
    CF0(voyage_step);
    CF(random_reseed, data_word(GAME_RANDOM_SEED));
    CF(map_generate, america);
    CF0(voyage_step);
    CF0(map_clear_occupant_nations);
    CF0(european_nations_init);
    CF0(path_build_coarse_grid);
    CF0(map_compute_site_values);
    CF0(voyage_step);
    CF(crt_memset, FATHER_FIRST_NATION, 0xffff, 0x19);
    set_data_byte(KING_WIFE_ORDINAL, 0);
    set_data_byte(KING_WAR_COUNTRY, (uint8_t)CF(random_between, 1, 8));
    set_data_word(YEAR, 1492);
    set_data_word(TURN, 0);
    set_data_word(SEASON, 0);
    set_data_word(PLAYING_NATION, data_word(PLAYER_NATION));
    set_data_word(VIEWING_NATION, data_word(PLAYER_NATION));
    if ((int16_t)data_word(0x53a4) >= 0)
        set_data_word(VIEWING_NATION, data_word(0x53a4));
    CF(random_reseed, data_word(GAME_RANDOM_SEED));
    /* the nations in the game: their relations cleared, their first units */
    for (set_local_word(NATION, 0); local_int(NATION) < 4; local_word_add(NATION, 1)) {
        uint16_t nation = local_word(NATION);
        uint8_t control = data_byte(U(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL));
        if (control == PLAYER_CONTROL_WITHDRAWN)
            continue;
        set_local_word(HUMAN, control == 0);
        uint16_t european = U(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE);
        for (set_local_word(I, 0); local_int(I) < 12; local_word_add(I, 1))
            set_data_byte(U(european + EUROPEAN_NATION_RELATIONS + local_word(I)), 0);
        int16_t unit = create_first_unit(nation, 0xd, 0);
        set_local_word(UNIT, unit);
        if (nation == 3)
            set_data_byte(U(UNITS + unit * UNIT_SIZE + UNIT_TYPE), 0xe);
        unit = create_first_unit(nation, 2, 1);
        set_local_word(UNIT, unit);
        if (nation == 1)
            set_data_byte(U(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY), 0x14);
        unit = create_first_unit(nation, 1, 1);
        set_local_word(UNIT, unit);
        if ((local_word(HUMAN) && data_byte(DIFFICULTY) <= 1) || nation == 2)
            set_data_byte(U(UNITS + unit * UNIT_SIZE + UNIT_SPECIALTY), 0x15);
        uint16_t x = data_byte(U(european + EUROPEAN_NATION_LANDING_X));
        set_data_word(VIEW_CENTRE_X, x);
        set_data_word(CURSOR_X, x);
        uint16_t y = U((x & 0xff00) | data_byte(U(european + EUROPEAN_NATION_LANDING_Y)));
        set_data_word(VIEW_CENTRE_Y, y);
        set_data_word(CURSOR_Y, y);
        set_data_word(U(PLAYERS + nation * PLAYER_SIZE + PLAYER_COLONY_NAMES_USED), 0);
    }
    CF0(map_generate_villages);
    /* the voyage to its end */
    while (!CF0(voyage_step))
        ;
    CF0(sprite_arena_reload);
    CF0(screen_clear);
    set_game_palette();
    unhide_mouse_pointer();
    CF(music_play_track, 0x25);
    set_local_word(RESULT, 0);
end:
    unhide_mouse_pointer();
    uint16_t result = local_word(RESULT);
    SI = POP();
    frame_leave();
    result_word(result);
}

/* ---- the opening ---- */

/* The opening picture's colours 6, 9 and 14 made 7, 8 and 15 in the background surface. */
static void replace_opening_colors(void)
{
    static const uint16_t colors[][2] = {{6, 7}, {9, 8}, {0xe, 0xf}};
    for (int i = 0; i < 3; i++) {
        AX = 0;
        DX = 0;
        BX = 0x140;
        call_far_function_popping(surface_replace_color, 7, colors[i][0], colors[i][1], 0xc8,
                                  SURFACE_ARGS(BACKGROUND_SURFACE));
    }
}

/* Without the opening picture: the background surface black, the game's screen and its palette
 * kept for the next. */
static void opening_picture_missing(uint16_t palette)
{
    AX = 0;
    call_far_function_popping(surface_fill, 4, SURFACE_ARGS(BACKGROUND_SURFACE));
    CF0(screen_prepare_for_game);
    CF(crt_far_memcpy, palette, SS, 0xfc00, 0xa000, 0x300);
}

#ifdef RECOL_STANDALONE
/* The standalone build without Colonization may have no map of America (the pack has none;
 * FreeCol's, converted, comes with `make freecol-assets`: docs/ASSETS.md). Where the original,
 * which always has its map, would end the program after the voyage (map_load failing: its exit
 * value printed), the player is told and the opening menu comes back. 1 if the map is missing. */
static int america_map_missing(void)
{
    char name[16];
    for (int i = 0; i < 15; i++)
        name[i] = (char)data_byte((uint16_t)(AMERICA_MAP_NAME + i));
    name[15] = 0;
    FILE *f = plat_open_game_file(name, "rb");
    if (f) {
        fclose(f);
        return 0;
    }
    char text[200];
    snprintf(text, sizeof text,
             "There is no map of America (%s): give reCol your Colonization folder, or put FreeCol's files "
             "(make freecol-assets) next to it.", name);
    plat_message("reCol", text);
    return 1;
}
#endif

/* The opening menu: a new game in the New World (or customised), in America (or a map file), a
 * game loaded, the Hall of Fame. With OPTION_W, COLONY10.SAV is loaded at once; when
 * the game runs by itself (QUIT_REQUESTED), COLONY05.SAV if it is a game before 1700, otherwise a new
 * game. 0 when a game is ready, 1 to quit. */
LIFTED_FAR_UNCHECKED(opening_menu) /* int (void) */
{
    enum {
        NAME = 0xde, CHOICE = 0xe0, RESULT = 0xe2, AGAIN = 0xe4, ANSWER = 0xe6, HAS_PICTURE = 0xe8,
        RECTANGLE = 0xf0, NO_PICTURE = 0xf2, I = 0xf4, HEADER_READ = 0x8e, PALETTE = 0x3f4,
    };
    frame_enter(0x3f4);
    set_local_word(RESULT, 1);
    set_local_word(AGAIN, 1);
    set_local_word(RECTANGLE, 0xc8);
    set_local_word(RECTANGLE - 2, 0x140);
    set_local_word(RECTANGLE - 4, 0);
    set_local_word(RECTANGLE - 6, 0xa000);
    uint16_t name = local_address(NAME), palette = local_address(PALETTE);
    CF0(empty_function);     /* (an empty function in this version) */
    if (data_word(OPTION_W)) {
        CF(music_set_next_mood, 3);
        CF(save_file_name, name, CONTINUE_SLOT);
        if (!CF(game_load_file, name)) {
            if (data_word(MOUSE_PRESENT))
                CF0(mouse_pointer_unhide);
            goto loaded;
        }
    }
    if (data_byte(QUIT_REQUESTED)) {
        CF(save_file_name, name, DEMONSTRATION_SLOT);
        if (!CF(save_file_read_header, name, local_address(HEADER_READ), 0) &&
            local_int(U(HEADER_READ - (YEAR - GAME_HEADER))) < 1700 && !CF(game_load_file, name))
            goto loaded;
        if (CF(new_game_create, 0))
            goto leave;
        for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1))
            set_data_byte(U(PLAYERS + local_word(I) * PLAYER_SIZE + PLAYER_CONTROL), PLAYER_CONTROL_COMPUTER);
        goto ready;
    }
    if (CF(picture_load, OPENING_PICTURE, SURFACE_ARGS(BACKGROUND_SURFACE), 0, palette, SS)) {
        opening_picture_missing(palette);
        set_local_word(NO_PICTURE, 1);
    } else {
        if (data_byte(OPTION_O)) {
            AX = 0;
            DX = 0;
            BX = 0x140;
            call_far_function_popping(surface_copy_rectangle, 9, 0xb0, SURFACE_ARGS(BACKGROUND_SURFACE),
                                      local_word(RECTANGLE), local_word(RECTANGLE - 2), local_word(RECTANGLE - 4), local_word(RECTANGLE - 6));
        } else {
            call_far_function_popping(palette_set, 2, palette, SS);
        }
        replace_opening_colors();
        show_background();
        call_far_function_popping(palette_set, 2, palette, SS);
        set_local_word(NO_PICTURE, 0);
    }
    CF(sound_driver_command, 0x33);
    CF0(message_set_version_strings);
    unhide_mouse_pointer();
    do {
        if (!local_word(NO_PICTURE))
            CF0(message_style_set_opening);
        CF0(message_set_version_strings);
        set_local_word(AGAIN, 0);
        BX = BEGIN_MENU_SECTION;
        set_local_word(CHOICE, CF0(message_show_game_text));
        int16_t choice = local_int(CHOICE);
        if (choice < 1)
            goto leave;
        if (choice <= BEGIN_CUSTOM_WORLD) {
            /* a new game: the world's options at random (a custom world: the middle ones, then
             * chosen) */
            for (set_local_word(I, 0); local_int(I) < 5; local_word_add(I, 1))
                set_data_word(U(WORLD_OPTIONS + 2 * local_word(I)), choice == BEGIN_CUSTOM_WORLD ? 1 : CF(random_between, 0, 3));
            if (choice == BEGIN_CUSTOM_WORLD && CF0(world_options_choose))
                set_local_word(AGAIN, 1);
            CF0(screen_prepare_for_game);
            if (choice == BEGIN_AMERICA) {
                /* America, or another map file */
                BX = AMERICA_SECTION;
                set_local_word(ANSWER, CF0(message_show_game_text));
                if (local_int(ANSWER) < 1) {
                    set_local_word(AGAIN, 1);
                } else if (local_int(ANSWER) > 1) {
                    set_local_word(ANSWER, CF(file_choose_dialog, GAME_TEXT_FILE_2, MAP_TO_LOAD_SECTION, MAP_FILE_PATTERN, name));
                    if (local_int(ANSWER) < 0)
                        set_local_word(AGAIN, 1);
                    else if (CF(crt_strcmp, name, AMERICA_MAP_NAME)) {
                        set_data_word(MAP_FILE_CHOSEN, 1);
                        CF(crt_strcpy, AMERICA_MAP_NAME, name);
                    }
                }
            }
#ifdef RECOL_STANDALONE
            if (choice == BEGIN_AMERICA && !local_word(AGAIN) && america_map_missing())
                set_local_word(AGAIN, 1);
#endif
            if (!local_word(AGAIN)) {
                set_local_word(ANSWER, CF(new_game_create, choice == BEGIN_AMERICA ? 1 : 0));
                if (local_word(ANSWER) == 1)
                    set_local_word(AGAIN, 1);
                if (local_int(ANSWER) > 1)
                    goto leave;
            }
        } else if (choice == BEGIN_LOAD) {
            CF0(screen_prepare_for_game);
            set_local_word(HAS_PICTURE, CF(picture_load_into_surface, WOOD_PANEL_PICTURE_2, SURFACE_ARGS(BACKGROUND_SURFACE), 0) == 0);
            if (local_word(HAS_PICTURE))
                show_background_for_message();
            set_local_word(ANSWER, CF0(game_load_dialog));
            if (!local_word(ANSWER)) {
                set_data_byte(GAME_LOADED, 1);
                if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
                    CF(music_change_mood, 3);
                } else {
                    CF(music_change_mood, 1);
                    CF(music_set_mood_after, 2);
                }
            }
            if (local_word(ANSWER) == 1)
                set_local_word(AGAIN, 1);
            if (local_int(ANSWER) > 1)
                goto leave;
        } else if (choice == BEGIN_HALL_OF_FAME) {
            set_local_word(AGAIN, 1);
            CF0(screen_prepare_for_game);
            CF(hall_of_fame_show, 0);
        } else {
            goto leave;
        }
        if (local_word(AGAIN)) {
            /* back to the menu: the opening picture again */
            if (CF(picture_load, OPENING_PICTURE_2, SURFACE_ARGS(BACKGROUND_SURFACE), 0, palette, SS)) {
                opening_picture_missing(palette);
            } else {
                CF0(screen_prepare_for_opening);
                call_far_function_popping(palette_set, 2, palette, SS);
                replace_opening_colors();
                show_background();
            }
        }
    } while (local_word(AGAIN));
    goto ready;
loaded:
    set_data_byte(GAME_LOADED, 1);
ready:
    set_local_word(RESULT, 0);
leave:
    CF0(screen_prepare_for_game);
    uint16_t result = local_word(RESULT);
    frame_leave();
    result_word(result);
}

/* ---- the program ---- */

/* A surface record allocated (width, height): nonzero when it has its pixels. */
static int allocate_surface(uint16_t record, uint16_t width, uint16_t height)
{
    AX = width;
    DX = height;
    BX = record;
    CF0(surface_allocate);
    return (data_word(U(record + 4)) | data_word(U(record + 6))) != 0;
}

/* A sprite sheet's first sprite drawn into a surface record, the sheet freed: 0, or 1 when the
 * sheet could not be loaded. */
static int draw_sheet_into(uint16_t name, uint16_t record, uint16_t sheet_local, uint16_t sheet_segment_local)
{
    AX = 0x4000;
    BX = name;
    CF0(sprite_sheet_load);
    set_local_word(sheet_local, AX);
    set_local_word(sheet_segment_local, DX);
    FarPointer sheet = local_far(sheet_local, sheet_segment_local);
    if (far_pointer_is_null(sheet))
        return 1;
    AX = 1;
    BX = record;
    DX = 0;
    call_far_function_popping(sprite_draw, 3, 0, sheet.offset, sheet.segment);
    free_memory(sheet);
    return 0;
}

/* The program: the clock, the random seeds, the video mode, the mouse, the palette, the screen's
 * surfaces, the fonts, the names, the terrain, the mouse pointer, the message boxes' backgrounds,
 * the sound; then the opening menu and the game; then all undone again. STARTUP_ERROR says which
 * step failed. */
LIFTED_FAR_UNCHECKED(program_run) /* void (void) */
{
    enum { OLD_MODE = 0x02, SHEET_SEGMENT = 0x04, SHEET = 0x06, MODE = 0x08, WOOD_SEGMENT = 0x0a, WOOD = 0x0c };
    frame_enter(0xc);
    set_local_word(MODE, 0x13);
    CF0(palette_measure_speed);
    CF0(timer_install);
    /* three seeds (random_initial_seed: 0 in this version), the clock's seed after each */
    set_data_word(GAME_RANDOM_SEED, CF0(random_initial_seed));
    CF0(random_seed_from_clock);
    set_data_word(RANDOM_RESEED_VALUE, CF0(random_initial_seed));
    CF0(random_seed_from_clock);
    set_data_word(EXTRA_RANDOM_SEED, CF0(random_initial_seed));
    CF0(random_seed_from_clock);
    CF0(bios_timer_ticks);
    set_data_word(WORLD_RANDOM_SEED, AX);
    set_data_word(U(WORLD_RANDOM_SEED + 2), DX);
    AX = local_word(MODE);
    CF0(bios_set_display_adapter);
    if (!data_byte(OPTION_O))
        CF(video_set_mode, local_word(MODE), local_word(MODE) == 3 ? 0 : 1);
    else
        set_data_word(VIDEO_MODE, local_word(MODE));
    CF(mouse_initialize, 1, local_word(MODE));
    BX = PALETTE_FILE_NAME;
    if (call_far_function_popping(palette_load, 2, 0xfc00, 0xa000)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_PALETTE);
        goto shut_down;
    }
    if (!allocate_surface(UNIT_SLIDE_SAVE_SURFACE, 0x20, 0x20) || !allocate_surface(SCREEN_SURFACE, 0x140, 0xc8) ||
        !allocate_surface(BACKGROUND_SURFACE, 0x140, 0xc8)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_SURFACE);
        goto shut_down;
    }
    CF0(screen_show_init);
    AX = 0;
    call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    BX = LARGE_FONT_NAME;
    CF0(font_load);
    set_data_word(LARGE_FONT, AX);
    set_data_word(U(LARGE_FONT + 2), DX);
    if (!(DX | data_word(LARGE_FONT))) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_LARGE_FONT);
        goto shut_down;
    }
    BX = TINY_FONT_NAME;
    CF0(font_load);
    set_data_word(TINY_FONT, AX);
    set_data_word(U(TINY_FONT + 2), DX);
    if (!(DX | data_word(TINY_FONT))) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_TINY_FONT);
        goto shut_down;
    }
    CF0(names_load);
    CF0(buildings_init);
    /* the menus' colours from @COLORS */
    static const struct {
        uint16_t word, color;
    } menu_colors[] = {{0x0c, 5}, {0x08, 5}, {0x18, 0}, {0x12, 0}, {0x1a, 2}, {0x14, 2}, {0x1c, 1}, {0x16, 1}};
    for (unsigned i = 0; i < sizeof menu_colors / sizeof menu_colors[0]; i++)
        set_data_word(U(MENU_COLORS + menu_colors[i].word), data_byte(U(GAME_COLORS + menu_colors[i].color)));
    CF(message_set_font, data_word(LARGE_FONT), data_word(U(LARGE_FONT + 2)), 0x1000);
    if (CF0(terrain_sprites_load))
        goto shut_down;
    AX = 0x4000;
    BX = MOUSE_ARROW_SHEET_NAME;
    CF0(sprite_sheet_load);
    set_data_word(MOUSE_ARROW_SPRITES, AX);
    set_data_word(U(MOUSE_ARROW_SPRITES + 2), DX);
    if (!(DX | data_word(MOUSE_ARROW_SPRITES))) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_MOUSE_ARROW);
        goto shut_down;
    }
    if (CF0(sprite_arena_create)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_SPRITE_ARENA);
        goto shut_down;
    }
    if (CF0(sprite_arena_reload)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_SPRITES);
        goto shut_down;
    }
    /* the message boxes' backgrounds: wood, parchment (the second checked as the first: the
     * original's), the opening's tiles in the sliding unit's surface's pixels */
    if (!allocate_surface(GAME_MESSAGE_BACKGROUND, 0x20, 0x18)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_WOOD_TILE);
        goto shut_down;
    }
    allocate_surface(PARCHMENT_BACKGROUND, 0x20, 0x18);
    if (!(data_word(U(GAME_MESSAGE_BACKGROUND + 4)) | data_word(U(GAME_MESSAGE_BACKGROUND + 6)))) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_PARCHMENT);
        goto shut_down;
    }
    if (draw_sheet_into(WOOD_TILE_SHEET_NAME, GAME_MESSAGE_BACKGROUND, WOOD, WOOD_SEGMENT)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_WOOD_TILE_SHEET);
        goto shut_down;
    }
    if (draw_sheet_into(PARCHMENT_SHEET_NAME, PARCHMENT_BACKGROUND, SHEET, SHEET_SEGMENT)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_PARCHMENT_SHEET);
        goto shut_down;
    }
    AX = 0x4000;
    BX = OPENING_TILE_SHEET_NAME;
    CF0(sprite_sheet_load);
    set_local_word(SHEET, AX);
    set_local_word(SHEET_SEGMENT, DX);
    if (!(AX | DX)) {
        set_data_word(STARTUP_ERROR, STARTUP_NO_OPENING_TILE_SHEET);
        goto shut_down;
    }
    set_data_word(U(OPENING_MESSAGE_BACKGROUND + 2), 0x20);
    set_data_word(OPENING_MESSAGE_BACKGROUND, 0x18);
    set_data_word(U(OPENING_MESSAGE_BACKGROUND + 4), data_word(U(UNIT_SLIDE_SAVE_SURFACE + 4)));
    set_data_word(U(OPENING_MESSAGE_BACKGROUND + 6), data_word(U(UNIT_SLIDE_SAVE_SURFACE + 6)));
    {
        FarPointer sheet = local_far(SHEET, SHEET_SEGMENT);
        AX = 1;
        BX = OPENING_MESSAGE_BACKGROUND;
        DX = 0;
        call_far_function_popping(sprite_draw, 3, 0, sheet.offset, sheet.segment);
        free_memory(sheet);
    }
    set_data_word(MESSAGE_BOX_BACKGROUND, GAME_MESSAGE_BACKGROUND);
    set_data_word(STATUS_BACKGROUND, GAME_MESSAGE_BACKGROUND);
    set_data_word(BACKGROUND_PATTERN, GAME_MESSAGE_BACKGROUND);
    set_data_word(BACKGROUND_PATTERN_2, PARCHMENT_BACKGROUND);
    CF0(minimap_init_colors);
    BX = SOUND_DRIVER_FILE_NAME;
    AX = (uint16_t)((AX & 0xff00) | data_byte(SOUND_DRIVER_LETTER));
    DX = data_word(SOUND_CONFIG);
    call_far_function_popping(sound_initialize, 6, data_word(0x2616), data_word(0x2614), data_word(0x2612),
                              data_word(0x2610), data_word(0x260e), data_word(0x260c));
    if (CF0(opening_menu))
        goto shut_down;
    /* the game */
    set_game_palette();
    set_data_word(DEMONSTRATION_RUNNING, 1);
    CF0(palette_cycles_load);
    CF(palette_cycle_reset, !(data_byte(HEADER_FLAGS_HIGH) & 1));
    CF0(palette_cycle_install);
    CF0(game_loop);
shut_down:
    CF0(sound_shutdown);
    CF0(mouse_pointer_hide);
    set_local_word(OLD_MODE, data_word(VIDEO_MODE));
    CF(mouse_initialize, 0, 3);
    CF(video_set_mode, 3, local_word(OLD_MODE) == 3 ? 0 : 1);
    CF0(timer_uninstall);
    frame_leave();
    result_none();
}
