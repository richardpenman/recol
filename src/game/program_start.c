/* The start of the program (overlay 25): program_main (the C runtime's main) reads CONFIG.COL and
 * the command line's options, then runs the game (program_run, overlay 26) and prints its exit
 * value if it failed.
 *
 * program_main never comes back while the game runs: LIFTED_FAR_UNCHECKED. The others are checked
 * (config_load with its DOS file calls replayed). */
#include "ai_trial.h"
#include "reports.h"
#include "helpers.h"

/* ---- the command line ---- */

/* Moves the string pointer at BX past the next character AL (0: to the end), or to the end when
 * there is none; then back onto the last character if it reached the end. Returns 1 when it
 * found AL (not 0). */
NATIVE_FAR_REGISTERS(AX, BX) uint16_t argument_skip_past_native(uint8_t wanted, uint16_t cursor)
{
    uint16_t found = 0;
    while (data_byte(data_word(cursor)) != 0 && data_byte(data_word(cursor)) != wanted)
        set_data_word(cursor, U(data_word(cursor) + 1));
    if (wanted != 0 && data_byte(data_word(cursor)) == wanted) {
        set_data_word(cursor, U(data_word(cursor) + 1));
        found = 1;
    }
    if (data_byte(data_word(cursor)) == 0)
        set_data_word(cursor, U(data_word(cursor) - 1));
    return found;
}

/* argument_skip_past from the C side (the original's call: AL, BX). */
static uint16_t skip_argument_past(uint16_t cursor, uint8_t wanted)
{
    return c_argument_skip_past(wanted, cursor);
}

/* The option letter at *cursor (upper or lower case):
 *   C       with ":..." after it: SOUND_DRIVER_LETTER 'N' (no sound card's driver), the rest skipped
 *   D       QUIT_REQUESTED's byte and WAIT_TIMES_OUT set
 *   K       MULTI_ENVIRONMENT
 *   L       OPTION_L
 *   M[:map] OPTION_MAP_GIVEN, the map's name into MAP_FILE_NAME
 *   O       OPTION_O
 *   P[:dir] the game's folder: the one given, else the program's own (from argv[0]); GAME_FOLDER_SET
 *   W       OPTION_W
 *   Z       AI_DEMONSTRATION_KEEP_GOING
 * The other letters are ignored. A name given ends the argument (the cursor is left on its last
 * character). */
NATIVE_FAR void command_line_option_native(uint16_t cursor, uint16_t program)
{
    int16_t letter = (int8_t)data_byte(data_word(cursor));
    if (data_byte(U(CTYPE_CLASSES + letter)) & 2)   /* lower case */
        letter = (int16_t)(letter - 0x20);
    switch (letter) {
    case 'C':
        if (skip_argument_past(cursor, ':')) {
            set_data_byte(SOUND_DRIVER_LETTER, 'N');
            skip_argument_past(cursor, 0);
        }
        break;
    case 'D':
        set_data_byte(QUIT_REQUESTED, 1);
        set_data_word(WAIT_TIMES_OUT, 1);
        break;
    case 'K':
        set_data_word(MULTI_ENVIRONMENT, 1);
        break;
    case 'L':
        set_data_word(OPTION_L, 1);
        break;
    case 'M':
        if (skip_argument_past(cursor, ':')) {
            c_crt_strcpy(MAP_FILE_NAME, data_word(cursor));
            skip_argument_past(cursor, 0);
        }
        set_data_word(OPTION_MAP_GIVEN, 1);
        break;
    case 'O':
        set_data_byte(OPTION_O, 1);
        break;
    case 'P':
        if (skip_argument_past(cursor, ':')) {
            c_crt_strcpy(GAME_FOLDER, data_word(cursor));
            skip_argument_past(cursor, 0);
        } else {
            c_file_path_directory(far_pointer(DS, program), far_pointer(DS, GAME_FOLDER));
        }
        set_data_word(GAME_FOLDER_SET, 1);
        break;
    case 'W':
        set_data_word(OPTION_W, 1);
        break;
    case 'Z':
        set_data_byte(AI_DEMONSTRATION_KEEP_GOING, 1);
        break;
    }
}

/* ---- CONFIG.COL ---- */

/* The sound settings the install program wrote (SOUND_CONFIG: as many words as can be read), then
 * the sound card's driver letter. */
NATIVE_FAR void config_load_native(void)
{
    uint16_t file = c_crt_fopen(CONFIG_FILE_NAME, CONFIG_READ_MODE);
    if (file)
        for (int i = 0; i < SOUND_CONFIG_WORDS; i++)
            if (!c_crt_fread(U(SOUND_CONFIG + 2 * i), 2, 1, file))
                break;
    if (file)
        c_crt_fclose(file);
    set_data_byte(SOUND_DRIVER_LETTER, c_sound_card_driver_letter(data_word(SOUND_CONFIG_CARD)));
}

/* ---- main ---- */

/* XMS left unused, COLONIZE=MULTI looked for, CONFIG.COL read, every argument starting with '-'
 * or '/' read as option letters (several may follow one another: "-dz"), the map named "viceroy";
 * then the game, and its exit value printed when it failed (STARTUP_ERROR). */
NATIVE_FAR_UNCHECKED void program_main_native(uint16_t argc, uint16_t argv)
{
    enum { CURSOR = 2, ARGUMENT = 4, ZERO = 6, THREE = 8 };
    frame_enter(8);
    set_local_word(THREE, 3);  /* (never read) */
    set_data_word(XMS_DISABLED, 1);
    c_stack_clear_unused();
    c_madspack_init_methods();
    set_local_word(ZERO, 0);
    set_data_word(UNKNOWN_081C, 0);
    set_local_word(CURSOR, c_crt_getenv(ENVIRONMENT_NAME));
    if (!c_crt_stricmp(local_word(CURSOR), ENVIRONMENT_MULTI))
        set_data_word(MULTI_ENVIRONMENT, 1);
    /* (the original first calls a lone retf in this overlay: nothing) */
    c_config_load();
    for (set_local_word(ARGUMENT, 1); local_int(ARGUMENT) < (int16_t)argc; local_word_add(ARGUMENT, 1)) {
        uint16_t argument = data_word(U(argv + 2 * local_word(ARGUMENT)));
        if (!c_crt_strchr(OPTION_PREFIXES, U((int8_t)data_byte(argument))))
            continue;
        for (set_local_word(CURSOR, argument); data_byte(local_word(CURSOR)); local_word_add(CURSOR, 1))
            c_command_line_option(local_address(CURSOR), data_word(argv));
    }
    if (ai_trial_active())      /* (an all-AI trial runs by itself: ai_trial.h) */
        ai_trial_program_start();
    c_crt_strcpy(MAP_FILE_NAME, PROGRAM_MAP_NAME);
    c_program_run();
    if (data_word(STARTUP_ERROR))
        CF(crt_printf, EXIT_VALUE_FORMAT, data_word(STARTUP_ERROR));
    frame_leave();
}

