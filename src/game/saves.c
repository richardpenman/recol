/* Saving and loading games (overlay 26, segments 00be and 011e): the save files COLONY00.SAV to
 * COLONY09.SAV, the list of slots shown when saving or loading (each with the game's difficulty,
 * leader, nation, season and year read from the file's header), and a list of files to choose
 * from.
 *
 * game_save_file and game_load_file write and read the same blocks in the same order (the format
 * is the original's, byte for byte). The dialogs wait for the player (LIFTED_FAR_UNCHECKED); the
 * file functions are checked against the originals, the verification replaying the original's
 * DOS calls for the replacement. */
#include "start.h"
#include "helpers.h"

/* The blocks of the data segment saved after the header, in order; a block of records has its
 * count's word (`count`, the size then per record; none saved when 0). */
static const struct {
    uint16_t address, size, count;
} SAVED_BLOCKS[] = {
    {MAP_WIDTH, 4, 0},          /* the width and the height */
    {GAME_HEADER, GAME_HEADER_SIZE, 0},
    {PLAYERS, PLAYERS_SIZE, 0},
    {NATION_VIEWS, 0x18, 0},
    {COLONIES, COLONY_SIZE, COLONY_COUNT},
    {UNITS, UNIT_SIZE, UNIT_COUNT},
    {EUROPEAN_NATIONS, 4 * EUROPEAN_NATION_SIZE, 0},
    {VILLAGES, VILLAGE_SIZE, VILLAGE_COUNT},
    {TRIBES, 8 * TRIBE_SIZE, 0},
    {LEADER_TRAITS, 0xc, 0},
    {EUROPEAN_UNIT_COUNTERS, 4, 0},
    {NATION_COLONY_COUNTS, 4, 0},
    {NATION_COLONIST_UNITS, 4, 0},
    {NATION_POPULATION, 4, 0},
    {NATION_PEOPLE, 4, 0},
    {NATION_STRENGTH, 4, 0},
    {NATION_SHIP_HOLDS, 4, 0},
    {NATION_SHIP_COUNT, 4, 0},
    {NATION_ATTACK, 8, 0},
    {NATION_WARSHIPS, 4, 0},
    {AI_VETERAN_CHANCES, 4, 0},
    {NATION_FIELD_STRENGTH, 4, 0},
    {NATION_UNIT_TYPE_COUNTS, 0x4c, 0},
    {REGION_VILLAGE_COUNTS, 0x10, 0},
    {REGION_FLAGS, 0x10, 0},
    {REGION_UNIT_COUNTS, 0x40, 0},
    {REGION_COLONY_COUNTS, 0x40, 0},
    {REGION_FIELD_STRENGTH, 0x40, 0},
    {REGION_PEOPLE, 0x40, 0},
    {NATION_REGION_STRENGTH, 0x40, 0},
    {REGION_ATTACK, 0x40, 0},
    {NATION_AVERAGE_COLONY_SIZE, 8, 0},
    {COLONY_SCREEN_SHOW_NUMBERS, 1, 0},
    {SAVED_AI_STATE, 8, 0},
    {TRIBE_POPULATIONS, 8, 0},
    {TRIBE_VILLAGE_COUNTS, 8, 0},
    {AI_REGION_PLANS, 0x80, 0},
    {CURSOR_X, 2, 0},
    {CURSOR_Y, 2, 0},
    {VIEW_ZOOM, 2, 0},
    {VIEW_CENTRE_X, 2, 0},
    {VIEW_CENTRE_Y, 2, 0},
};
/* Then, through file_write_far_block / file_read_far_block: the map's layers (MAP_LAYER_BYTES
 * bytes each), the path finding's grids and the regions' tiles. */
static const uint16_t MAP_LAYERS[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER, MAP_VISIBILITY_LAYER};
static const struct {
    uint16_t address, size;
} SAVED_GRIDS[] = {
    {PATH_SEA_GRID, 0x10e},
    {PATH_LAND_GRID, 0x10e},
    {REGION_FARMLAND_COUNTS, 0x20},
    {REGION_TILE_COUNTS, 0x20},
};
/* (then 4 bytes, the world's seed, the rumours' seed and the trade routes) */

/* The DOS file of a block: file_write_far_block / file_read_far_block (size in DX:AX, the FILE
 * in BX): nonzero when it went. */
static int far_block(RecompFn function, uint16_t stream, FarPointer buffer, uint32_t size)
{
    AX = (uint16_t)size;
    DX = (uint16_t)(size >> 16);
    BX = stream;
    call_far_function_popping(function, 4, 1, 0, buffer.offset, buffer.segment);
    return (AX | DX) != 0;
}

static uint16_t block_size(int i)
{
    uint16_t size = SAVED_BLOCKS[i].size;
    if (SAVED_BLOCKS[i].count)
        size = (uint16_t)(data_word(SAVED_BLOCKS[i].count) * size);
    return size;
}

/* ---- the file's name ---- */

/* "COLONYnn.SAV" for slot nn in the text given. */
LIFTED_FAR(save_file_name) /* char *(char *name, int slot) */
{
    PUSH(BP);
    BP = SP;
    uint16_t name = frame_arg(0);
    c_crt_strcpy(name, SAVE_FILE_PREFIX);
    AX = frame_arg(1);
    DX = 2;
    call_far_function_popping(text_append_zero_padded_number, 2, name, DS);
    c_crt_strcat(name, SAVE_FILE_SUFFIX);
    frame_leave();
    result_word(AX);
}

/* ---- the file ---- */

/* Saves the game into the file named: 0, or 1 when it could not be written (2 on a large map: the
 * message says there was not memory enough). A file half written is removed. */
LIFTED_FAR(game_save_file) /* int (char *name) */
{
    enum { VERSION = 0x02, SPARE = 0x06 };
    frame_enter(6);
    save_si_di();
    uint16_t name = frame_arg(0);
    uint16_t status = data_word(MAP_LARGE) ? SAVE_NO_MEMORY : SAVE_FAILED;
    uint16_t stream = CF(crt_fopen, name, FILE_MODE_WRITE);
    if (stream) {
        AX = stream;
        BX = SAVE_FILE_SIGNATURE;
        CF0(file_write_string);
        set_local_word(VERSION, data_word(SAVE_VERSION));
        if (!CF(crt_fwrite, local_address(VERSION), 2, 1, stream))
            goto close;
        for (int i = 0; i < (int)(sizeof SAVED_BLOCKS / sizeof SAVED_BLOCKS[0]); i++)
            if ((!SAVED_BLOCKS[i].count || data_word(SAVED_BLOCKS[i].count)) &&
                !CF(crt_fwrite, SAVED_BLOCKS[i].address, block_size(i), 1, stream))
                goto close;
        for (int i = 0; i < 4; i++)
            if (!far_block(file_write_far_block, stream, data_far_pointer(MAP_LAYERS[i]),
                           data_word(MAP_LAYER_BYTES) | (uint32_t)data_word(MAP_LAYER_BYTES + 2) << 16))
                goto close;
        for (int i = 0; i < 4; i++)
            if (!far_block(file_write_far_block, stream, data_pointer(SAVED_GRIDS[i].address), SAVED_GRIDS[i].size))
                goto close;
        c_random_reseed(data_word(GAME_RANDOM_SEED));
        /* four bytes of the frame that nothing sets (game_load_file skips them) */
        if (!far_block(file_write_far_block, stream, far_pointer(SS, local_address(SPARE)), 4) ||
            !far_block(file_write_far_block, stream, data_pointer(WORLD_RANDOM_SEED), 4) ||
            !far_block(file_write_far_block, stream, data_pointer(RUMOUR_SEED), 2) ||
            !far_block(file_write_far_block, stream, far_pointer(TRADE_ROUTES_SEGMENT, 0), TRADE_ROUTES_SIZE))
            goto close;
        status = SAVE_OK;
    close:
        CF(crt_fclose, stream);
        if (status)
            CF(crt_remove, name);
    }
    restore_si_di();
    frame_leave();
    result_word(status);
}

/* The checks game_load_file and save_file_read_header make before reading the game: the
 * signature and the version. 0 when they pass, otherwise the result (or -1: the file ended); the
 * map's size is read to `size` (width, height). */
static int check_save_file(uint16_t stream, uint16_t signature, uint16_t version, uint16_t size)
{
    AX = stream;
    BX = signature;
    if (!CF0(file_read_string))
        return -1;
    if (c_crt_strcmp(SAVE_FILE_SIGNATURE, signature))
        return LOAD_NOT_A_SAVE;
    if (!CF(crt_fread, version, 2, 1, stream))
        return -1;
    if ((int16_t)RW(SS, version) > (int16_t)data_word(SAVE_VERSION))
        return LOAD_NOT_A_SAVE;
    if ((int16_t)RW(SS, version) < (int16_t)data_word(SAVE_VERSION))
        return LOAD_OLD_VERSION;
    if (!CF(crt_fread, size, 4, 1, stream))
        return -1;
    return 0;
}

/* Reads a save file's game header and (if `players` is not 0) its players into the buffers given:
 * 0, or game_load_file's results. */
LIFTED_FAR(save_file_read_header) /* int (char *name, char *header, char *players) */
{
    enum { SIGNATURE = 0x5a, SIZE = 0x0a, VERSION = 0x06, TILES = 0x04 };
    frame_enter(0x5a);
    save_si_di();
    uint16_t status = data_word(MAP_LARGE) ? LOAD_NO_MEMORY : LOAD_FAILED;
    uint16_t stream = CF(crt_fopen, frame_arg(0), FILE_MODE_READ);
    if (stream) {
        int checked = check_save_file(stream, local_address(SIGNATURE), local_address(VERSION), local_address(SIZE));
        if (checked > 0)
            status = (uint16_t)checked;
        if (checked)
            goto close;
        int32_t tiles = (int32_t)local_int(SIZE - 2) * local_int(SIZE);
        set_local_word(TILES, (uint16_t)tiles);
        set_local_word(TILES - 2, (uint16_t)(tiles >> 16));
        uint32_t allocated = data_word(MAP_LAYER_BYTES) | (uint32_t)data_word(MAP_LAYER_BYTES + 2) << 16;
        if (allocated && allocated != (uint32_t)tiles) {
            status = LOAD_WRONG_SIZE;
            goto close;
        }
        if (!CF(crt_fread, frame_arg(1), GAME_HEADER_SIZE, 1, stream))
            goto close;
        if (frame_arg(2) && !CF(crt_fread, frame_arg(2), PLAYERS_SIZE, 1, stream))
            goto close;
        status = 0;
    close:
        CF(crt_fclose, stream);
    }
    restore_si_di();
    frame_leave();
    result_word(status);
}

/* Loads the game saved in the file named: LOAD_OK, or why not (the messages of game_load_dialog).
 * Without a map yet, the layers are allocated for the file's (and freed again if the game cannot
 * be read). */
LIFTED_FAR(game_load_file) /* int (char *name) */
{
    enum {
        SIGNATURE = 0x50, TILES = 0x54, STATUS = 0x56, SIZE = 0x5a, ALLOCATED = 0x5c, VERSION = 0x5e,
        SPARE = 0x62, STREAM = 0x64,
    };
    frame_enter(0x64);
    set_local_word(STATUS, LOAD_FAILED);
    set_local_word(STREAM, 0);
    set_local_word(ALLOCATED, 0);
    if (data_word(MAP_LARGE))
        set_local_word(STATUS, LOAD_NO_MEMORY);
    set_local_word(STREAM, CF(crt_fopen, frame_arg(0), FILE_MODE_READ_2));
    uint16_t stream = local_word(STREAM);
    if (!stream)
        goto end;
    int checked = check_save_file(stream, local_address(SIGNATURE), local_address(VERSION), local_address(SIZE));
    if (checked > 0)
        set_local_word(STATUS, checked);
    if (checked)
        goto end;
    int32_t tiles = (int32_t)local_int(SIZE - 2) * local_int(SIZE);
    set_local_word(TILES, (uint16_t)tiles);
    set_local_word(TILES - 2, (uint16_t)(tiles >> 16));
    if (data_word(MAP_LAYER_BYTES) | data_word(MAP_LAYER_BYTES + 2)) {
        if (data_word(MAP_LAYER_BYTES) != (uint16_t)tiles || data_word(MAP_LAYER_BYTES + 2) != (uint16_t)(tiles >> 16)) {
            set_local_word(STATUS, LOAD_WRONG_SIZE);
            goto end;
        }
    } else {
        /* no map yet: one of the file's size */
        c_crt_memcpy(MAP_WIDTH, local_address(SIZE), 4);
        AX = 0;
        if (CF0(map_allocate_layers)) {
            set_local_word(STATUS, LOAD_FAILED);
            goto end;
        }
        set_local_word(ALLOCATED, 1);
    }
    c_crt_memcpy(MAP_WIDTH, local_address(SIZE), 4);
    for (int i = 1; i < (int)(sizeof SAVED_BLOCKS / sizeof SAVED_BLOCKS[0]); i++)     /* (the size: read) */
        if ((!SAVED_BLOCKS[i].count || data_word(SAVED_BLOCKS[i].count)) &&
            !CF(crt_fread, SAVED_BLOCKS[i].address, block_size(i), 1, stream))
            goto end;
    for (int i = 0; i < 4; i++)
        if (!far_block(file_read_far_block, stream, data_far_pointer(MAP_LAYERS[i]),
                       data_word(MAP_LAYER_BYTES) | (uint32_t)data_word(MAP_LAYER_BYTES + 2) << 16))
            goto end;
    for (int i = 0; i < 4; i++)
        if (!far_block(file_read_far_block, stream, data_pointer(SAVED_GRIDS[i].address), SAVED_GRIDS[i].size))
            goto end;
    if (!far_block(file_read_far_block, stream, far_pointer(SS, local_address(SPARE)), 4) ||
        !far_block(file_read_far_block, stream, data_pointer(WORLD_RANDOM_SEED), 4) ||
        !far_block(file_read_far_block, stream, data_pointer(RUMOUR_SEED), 2) ||
        !far_block(file_read_far_block, stream, far_pointer(TRADE_ROUTES_SEGMENT, 0), TRADE_ROUTES_SIZE))
        goto end;

    /* the sound options are kept in the header */
    {
        uint8_t options = data_byte(HEADER_TUTORIAL_SHOWN_3);
        uint16_t background = options & 2, events = options & 4, effects = options & 8;
        set_data_word(BACKGROUND_MUSIC_ON, background);
        set_data_word(EVENT_MUSIC_ON, events);
        set_data_word(SOUND_EFFECTS_ON, effects);
        if (!events || !background || !effects)
            c_sound_driver_command(SOUND_NEXT_TRACK);
    }
    c_random_reseed(data_word(GAME_RANDOM_SEED));
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        CF0(tory_nation_set_color);
    CF0(nation_colors_reset);
    /* the cheats' menu shown in cheat mode */
    if (data_word(CURRENT_FORM) | data_word(CURRENT_FORM + 2))
        CF(form_item_set_hidden, data_word(CURRENT_FORM), data_word(CURRENT_FORM + 2), 6,
           !(data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE));
    set_local_word(STATUS, LOAD_OK);
end:
    if (local_word(STREAM))
        CF(crt_fclose, local_word(STREAM));
    if (local_word(ALLOCATED) && local_word(STATUS)) {
        free_memory(data_far_pointer(MAP_TERRAIN_LAYER));
        free_memory(data_far_pointer(MAP_FLAGS_LAYER));
        free_memory(data_far_pointer(MAP_OCCUPATION_LAYER));
        set_data_word(MAP_LAYER_BYTES + 2, 0);
        set_data_word(MAP_LAYER_BYTES, 0);
    }
    uint16_t status = local_word(STATUS);
    frame_leave();
    result_word(status);
}

/* ---- the slots ---- */

/* Saves the game into slot n (the autosaves): game_save_file's result. */
LIFTED_FAR(game_save_slot) /* int (int slot) */
{
    enum { NAME = 0x50 };
    frame_enter(0x50);
    CF(save_file_name, local_address(NAME), frame_arg(0));
    uint16_t status = CF(game_save_file, local_address(NAME));
    frame_leave();
    result_word(status);
}

/* The message listing the slots (a GAME.TXT section, `count` slots), each "Conquistador Walter
 * Raleigh of the English, Spring 1600" or "(EMPTY)"; SAVE_SLOT_FILLED says which hold a game. The
 * leader's name is cut to 100 pixels; a list too wide for the message's box is made again (once).
 * The message, or a null pointer. */
LIFTED_FAR(save_slots_message_create) /* Message far *(char *section, int count) */
{
    enum {
        MESSAGE_SEGMENT = 0x114, MESSAGE = 0x116, TEXT = 0x112, I = 0x118, NATION = 0x11a, SLOT = 0x11c,
        ATTEMPTS = 0x11e, TOO_WIDE = 0x120, NAME = 0x1a4, PLAYERS_READ = 0x274, HEADER_READ = 0x8e,
    };
    frame_enter(0x276);
    PUSH(SI);
    set_local_word(ATTEMPTS, 0);
    set_local_word(MESSAGE_SEGMENT, 0);
    set_local_word(MESSAGE, 0);
    CF(message_set_font, data_word(TINY_FONT), data_word(TINY_FONT + 2), data_word(MESSAGE_ARENA_SIZE));
    uint16_t text = local_address(TEXT), name = local_address(NAME);
    for (;;) {
        set_local_word(TOO_WIDE, 0);
        FarPointer message = load_message(GAME_TEXT_FILE, frame_arg(0));
        set_local_far(MESSAGE, MESSAGE_SEGMENT, message);
        if (far_pointer_is_null(message))
            break;
        set_far_byte(message, 0xa, far_byte(message, 0xa) | 1);
        for (set_local_word(SLOT, 0); !local_word(TOO_WIDE) && local_int(SLOT) < (int16_t)frame_arg(1); local_word_add(SLOT, 1)) {
            uint16_t slot = local_word(SLOT);
            CF(save_file_name, name, slot);
            if (CF(save_file_read_header, name, local_address(HEADER_READ), local_address(PLAYERS_READ)) == 0) {
                set_data_byte(U(SAVE_SLOT_FILLED + slot), 1);
                /* the first human player's */
                set_local_word(NATION, -1);
                for (set_local_word(I, 0); local_int(NATION) < 0 && local_int(I) < 4; local_word_add(I, 1))
                    if (!local_byte(U(PLAYERS_READ - local_word(I) * PLAYER_SIZE - PLAYER_CONTROL)))
                        set_local_word(NATION, local_word(I));
                if (local_int(NATION) < 0)
                    set_local_word(NATION, 0);
                uint16_t nation = local_word(NATION);
                text_clear(text);
                append_table_string(text, data_word(U(DIFFICULTY_NAMES + 2 * local_byte(U(HEADER_READ - (DIFFICULTY - GAME_HEADER))))));
                append_space(text);
                c_crt_strcpy(name, local_address(U(PLAYERS_READ - nation * PLAYER_SIZE)));
                while (c_crt_strlen(name) && text_width_in(name, TINY_FONT, 0) > 100)
                    WB(SS, U(name + c_crt_strlen(name) - 1), 0);
                c_crt_strcat(text, name);
                append_space(text);
                append_table_string(text, data_word(LABEL_OF_THE));
                append_space(text);
                append_table_string(text, data_word(U(NATIONALITY_NAMES + 2 * nation)));
                CF(text_append_comma, text);
                append_far_table_string(text, data_word(U(SEASON_NAMES + 2 * local_word(U(HEADER_READ - (SEASON - GAME_HEADER))))));
                append_space(text);
                append_number(text, local_word(U(HEADER_READ - (YEAR - GAME_HEADER))));
            } else {
                c_crt_strcpy(text, SAVE_SLOT_EMPTY);
                set_data_byte(U(SAVE_SLOT_FILLED + slot), 0);
            }
            CF(message_add_element, message.offset, message.segment, text, SS, U(slot + 1));
            if (text_width_in(text, MESSAGE_FONT, 1) > 0x130)
                set_local_word(TOO_WIDE, 1);
        }
        if (local_word(TOO_WIDE)) {
            free_memory(message);
            set_local_word(MESSAGE_SEGMENT, 0);
            set_local_word(MESSAGE, 0);
        }
        local_word_add(ATTEMPTS, 1);
        if (!local_word(TOO_WIDE) || local_int(ATTEMPTS) > 1)
            break;
    }
    CF(message_set_font, data_word(LARGE_FONT), data_word(LARGE_FONT + 2), data_word(MESSAGE_ARENA_SIZE));
    FarPointer message = local_far(MESSAGE, MESSAGE_SEGMENT);
    SI = POP();
    frame_leave();
    start_return_far(message);
}

/* Saves the game into the slot the player chooses, and says how it went ("SAVEGOOD": the game
 * named as in the list). */
LIFTED_FAR_UNCHECKED(game_save_dialog) /* void (void) */
{
    enum { TEXT = 0x50, SLOT = 0x52, MESSAGE_SEGMENT = 0x54, MESSAGE = 0x56, I = 0x58, STATUS = 0x5a, NATION = 0x5c };
    frame_enter(0x5c);
    CF(save_slots_message_create, SAVE_GAME_SECTION, SAVE_SLOTS);
    FarPointer message = far_pointer_result();
    set_local_far(MESSAGE, MESSAGE_SEGMENT, message);
    if (!far_pointer_is_null(message)) {
        set_local_word(SLOT, run_message(message) - 1);
        if (local_int(SLOT) >= 0) {
            free_memory(message);
            set_local_word(MESSAGE_SEGMENT, 0);
            set_local_word(MESSAGE, 0);
            uint16_t text = local_address(TEXT);
            CF(save_file_name, text, local_word(SLOT));
            set_local_word(STATUS, CF(game_save_file, text));
            c_crt_far_strcpy(far_pointer(DS, MESSAGE_STRINGS), far_pointer(SS, text));
            uint16_t section;
            if (local_word(STATUS) == SAVE_OK) {
                set_local_word(NATION, -1);
                for (set_local_word(I, 0); local_int(NATION) < 0 && local_int(I) < 4; local_word_add(I, 1))
                    if (!data_byte(U(PLAYERS + local_word(I) * PLAYER_SIZE + PLAYER_CONTROL)))
                        set_local_word(NATION, local_word(I));
                if (local_int(NATION) < 0)
                    set_local_word(NATION, 0);
                uint16_t nation = local_word(NATION);
                text_clear(text);
                append_table_string(text, data_word(U(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
                append_space(text);
                c_crt_far_strcat(far_pointer(SS, text), far_pointer(DS, U(PLAYERS + nation * PLAYER_SIZE)));
                append_space(text);
                append_table_string(text, data_word(LABEL_OF_THE));
                append_space(text);
                append_table_string(text, data_word(U(NATIONALITY_NAMES + 2 * nation)));
                append_space(text);
                CF(text_append_open_parenthesis, text);
                append_far_table_string(text, data_word(U(SEASON_NAMES + 2 * data_word(SEASON))));
                append_space(text);
                append_number(text, data_word(YEAR));
                CF(text_append_close_parenthesis, text);
                CF(message_set_string, 1, text, SS);
                section = SAVE_GOOD_SECTION;
            } else if (local_word(STATUS) == SAVE_NO_MEMORY) {
                section = SAVE_MEMORY_SECTION;
            } else {
                section = SAVE_ERROR_SECTION;
            }
            show_message(GAME_TEXT_FILE, section);
        }
    }
    message = local_far(MESSAGE, MESSAGE_SEGMENT);
    if (!far_pointer_is_null(message))
        free_memory(message);
    frame_leave();
    result_none();
}

/* Loads the game of the slot the player chooses (an empty slot: nothing): 0 when loaded, 2 when
 * the file could not be read (the game in memory may be spoiled), 1 otherwise; the messages say
 * why. */
LIFTED_FAR_UNCHECKED(game_load_dialog) /* int (void) */
{
    enum { NAME = 0x50, SLOT = 0x52, RESULT = 0x54, MESSAGE_SEGMENT = 0x56, MESSAGE = 0x58, STATUS = 0x5a };
    frame_enter(0x5a);
    set_local_word(RESULT, 1);
    CF(save_slots_message_create, LOAD_GAME_SECTION, LOAD_SLOTS);
    FarPointer message = far_pointer_result();
    set_local_far(MESSAGE, MESSAGE_SEGMENT, message);
    if (!far_pointer_is_null(message)) {
        set_local_word(SLOT, run_message(message) - 1);
        if (local_int(SLOT) >= 0 && data_byte(U(SAVE_SLOT_FILLED + local_word(SLOT)))) {
            free_memory(message);
            set_local_word(MESSAGE_SEGMENT, 0);
            set_local_word(MESSAGE, 0);
            uint16_t name = local_address(NAME);
            CF(save_file_name, name, local_word(SLOT));
            set_local_word(STATUS, CF(game_load_file, name));
            c_crt_far_strcpy(far_pointer(DS, MESSAGE_STRINGS), far_pointer(SS, name));
            switch (local_word(STATUS)) {
            case LOAD_OK:
                show_message(GAME_TEXT_FILE, LOAD_GOOD_SECTION);
                set_local_word(RESULT, 0);
                break;
            case LOAD_NOT_A_SAVE: show_message(GAME_TEXT_FILE, LOAD_NOT_SECTION); break;
            case LOAD_OLD_VERSION: show_message(GAME_TEXT_FILE, LOAD_OLD_SECTION); break;
            case LOAD_WRONG_SIZE: show_message(GAME_TEXT_FILE, LOAD_SIZE_SECTION); break;
            case LOAD_NO_MEMORY: show_message(GAME_TEXT_FILE, LOAD_MEMORY_SECTION); break;
            default:
                show_message(GAME_TEXT_FILE, LOAD_ERROR_SECTION);
                set_local_word(RESULT, 2);
                break;
            }
        }
    }
    message = local_far(MESSAGE, MESSAGE_SEGMENT);
    if (!far_pointer_is_null(message))
        free_memory(message);
    uint16_t result = local_word(RESULT);
    frame_leave();
    result_word(result);
}

/* ---- a list of files ---- */

/* The files matching a pattern, ten to a page ("(More)" before and after for the others), in a
 * message of a text file's section; the name chosen is copied to `chosen`. The choice (from 0), or
 * -1. */
LIFTED_FAR_UNCHECKED(file_choose_dialog) /* int (char *file, char *section, char *pattern, char *chosen) */
{
    enum {
        REPEAT = 0x02, LAST = 0x04, COUNT = 0x06, FIRST = 0x08, PAGE = 0x0a, CHOICE = 0x10, PAGES = 0x12,
        MESSAGE_SEGMENT = 0x14, MESSAGE = 0x16, FOUND_NAME = 0x24, FOUND = 0x42, NAMES = 0xc4,
        NAME_SIZE = 13, PER_PAGE = 10, PREVIOUS = 0x62, NEXT = 0x63,
    };
    frame_enter(0xc4);
    save_si_di();
    uint16_t pattern = frame_arg(2);
    set_local_word(CHOICE, -1);
    set_local_word(MESSAGE_SEGMENT, 0);
    set_local_word(MESSAGE, 0);
    set_local_word(PAGE, 0);
    set_local_word(REPEAT, 0);
    /* the files */
    int16_t files = 0;
    if (!CF(crt_dos_findfirst, pattern, 0, local_address(FOUND)))
        do
            files++;
        while (!CF(crt_dos_findnext, local_address(FOUND)));
    if (files) {
        set_local_word(PAGES, (files + 9) / 10);
        do {
            set_local_word(REPEAT, -1);
            set_local_word(COUNT, 0);
            int16_t first = (int16_t)(local_int(PAGE) * PER_PAGE);
            set_local_word(LAST, first + 9);
            int16_t count = 0;
            if (!CF(crt_dos_findfirst, pattern, 0, local_address(FOUND))) {
                set_local_word(FIRST, first);
                int16_t index = -1;
                do {
                    index++;
                    if (first <= index && index <= local_int(LAST)) {
                        c_crt_strcpy(U(local_address(NAMES) + count * NAME_SIZE), local_address(FOUND_NAME));
                        count++;
                    }
                } while (!CF(crt_dos_findnext, local_address(FOUND)) && count < PER_PAGE);
            }
            if (!count) {
                set_local_word(REPEAT, 0);
                break;
            }
            FarPointer message = load_message(frame_arg(0), frame_arg(1));
            set_local_word(MESSAGE_SEGMENT, message.segment);
            if (far_pointer_is_null(message)) {
                set_local_word(MESSAGE, message.offset);
                goto end;
            }
            if (local_word(PAGE))
                CF(message_add_element, message.offset, message.segment, FILE_LIST_PREVIOUS, DS, PREVIOUS);
            if (count > 0) {
                set_local_word(COUNT, count);
                set_local_word(MESSAGE, message.offset);
                set_local_word(REPEAT, local_address(NAMES));
                set_local_word(LAST, 0);
                for (int16_t i = 0; i < count; i++)
                    CF(message_add_element, message.offset, message.segment, U(local_address(NAMES) + i * NAME_SIZE), SS, U(i + 1));
            }
            if (local_int(PAGES) - 1 > local_int(PAGE))
                CF(message_add_element, message.offset, message.segment, FILE_LIST_NEXT, DS, NEXT);
            set_local_word(REPEAT, 0);
            set_local_word(CHOICE, run_message(message) - 1);
            if (local_int(CHOICE) == PREVIOUS - 1) {
                local_word_add(PAGE, -1);
                set_local_word(REPEAT, 1);
            } else if (local_int(CHOICE) == NEXT - 1) {
                local_word_add(PAGE, 1);
                set_local_word(REPEAT, 1);
            }
            free_memory(message);
            set_local_word(MESSAGE_SEGMENT, 0);
            set_local_word(MESSAGE, 0);
        } while (local_word(REPEAT));
        if (local_int(CHOICE) >= 0)
            c_crt_strcpy(frame_arg(3), U(local_address(NAMES) + local_int(CHOICE) * NAME_SIZE));
    }
end:
    if (local_word(MESSAGE_SEGMENT) | local_word(MESSAGE))
        free_memory(local_far(MESSAGE, MESSAGE_SEGMENT));
    uint16_t choice = local_word(CHOICE);
    restore_si_di();
    frame_leave();
    result_word(choice);
}
