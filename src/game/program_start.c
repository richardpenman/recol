/* The start of the program (overlay 25): program_main (the C runtime's main) reads CONFIG.COL and
 * the command line's options, then runs the game (program_run, overlay 26) and prints its exit
 * value if it failed.
 *
 * program_main never comes back while the game runs: LIFTED_FAR_UNCHECKED. The others are checked
 * (config_load with its DOS file calls replayed). The *_alias names are the same code reached
 * through segment 0. */
#include "reports.h"

/* ---- the command line ---- */

/* Moves the string pointer at BX past the next character AL (0: to the end), or to the end when
 * there is none; then back onto the last character if it reached the end. Returns 1 when it
 * found AL (not 0). */
static void skip_past(void)
{
    uint8_t wanted = AL;
    uint16_t cursor = BX, found = 0;
    while (data_byte(data_word(cursor)) != 0 && data_byte(data_word(cursor)) != wanted)
        set_data_word(cursor, U(data_word(cursor) + 1));
    if (wanted != 0 && data_byte(data_word(cursor)) == wanted) {
        set_data_word(cursor, U(data_word(cursor) + 1));
        found = 1;
    }
    if (data_byte(data_word(cursor)) == 0)
        set_data_word(cursor, U(data_word(cursor) - 1));
    AX = found;
}

LIFTED_FAR(argument_skip_past) /* int (char wanted in AL, char **cursor in BX) */
{
    skip_past();
}

LIFTED_FAR(argument_skip_past_alias) /* int (char wanted in AL, char **cursor in BX) */
{
    skip_past();
}

/* argument_skip_past from the C side (the original's call: AL, BX). */
static uint16_t skip_argument_past(uint16_t cursor, uint8_t wanted)
{
    AX = (uint16_t)((AX & 0xff00) | wanted);
    BX = cursor;
    return call_far_function(argument_skip_past, 0);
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
LIFTED_FAR(command_line_option) /* void (char **cursor, char *program) */
{
    uint16_t cursor = arg_far(0), program = arg_far(1);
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
            CF(crt_strcpy, MAP_FILE_NAME, data_word(cursor));
            skip_argument_past(cursor, 0);
        }
        set_data_word(OPTION_MAP_GIVEN, 1);
        break;
    case 'O':
        set_data_byte(OPTION_O, 1);
        break;
    case 'P':
        if (skip_argument_past(cursor, ':')) {
            CF(crt_strcpy, GAME_FOLDER, data_word(cursor));
            skip_argument_past(cursor, 0);
        } else {
            call_far_function_popping(file_path_directory, 4, program, DS, GAME_FOLDER, DS);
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
    return_nothing();
}

/* ---- CONFIG.COL ---- */

/* The sound settings the install program wrote (SOUND_CONFIG: as many words as can be read), then
 * the sound card's driver letter. */
static void load_config(void)
{
    uint16_t file = CF(crt_fopen, CONFIG_FILE_NAME, CONFIG_READ_MODE);
    if (file)
        for (int i = 0; i < SOUND_CONFIG_WORDS; i++)
            if (!CF(crt_fread, U(SOUND_CONFIG + 2 * i), 2, 1, file))
                break;
    if (file)
        CF(crt_fclose, file);
    AX = data_word(SOUND_CONFIG_CARD);
    call_far_function(sound_card_driver_letter, 0);
    set_data_byte(SOUND_DRIVER_LETTER, AL);
}

LIFTED_FAR(config_load) /* void (void) */
{
    load_config();
}

LIFTED_FAR(config_load_alias) /* void (void) */
{
    load_config();
}

/* ---- main ---- */

/* XMS left unused, COLONIZE=MULTI looked for, CONFIG.COL read, every argument starting with '-'
 * or '/' read as option letters (several may follow one another: "-dz"), the map named "viceroy";
 * then the game, and its exit value printed when it failed (STARTUP_ERROR). */
static void run_program(void)
{
    enum { CURSOR = 2, ARGUMENT = 4, ZERO = 6, THREE = 8 };
    frame_enter(8);
    uint16_t argc = frame_arg(0), argv = frame_arg(1);
    slw(THREE, 3);  /* (never read) */
    set_data_word(XMS_DISABLED, 1);
    CF0(stack_clear_unused);
    CF0(madspack_init_methods);
    slw(ZERO, 0);
    set_data_word(UNKNOWN_081C, 0);
    slw(CURSOR, CF(crt_getenv, ENVIRONMENT_NAME));
    if (!CF(crt_stricmp, lw(CURSOR), ENVIRONMENT_MULTI))
        set_data_word(MULTI_ENVIRONMENT, 1);
    /* (the original first calls a lone retf in this overlay: nothing) */
    CF0(config_load);
    for (slw(ARGUMENT, 1); li(ARGUMENT) < (int16_t)argc; lw_add(ARGUMENT, 1)) {
        uint16_t argument = data_word(U(argv + 2 * lw(ARGUMENT)));
        if (!CF(crt_strchr, OPTION_PREFIXES, U((int8_t)data_byte(argument))))
            continue;
        for (slw(CURSOR, argument); data_byte(lw(CURSOR)); lw_add(CURSOR, 1))
            CF(command_line_option, lea(CURSOR), data_word(argv));
    }
    CF(crt_strcpy, MAP_FILE_NAME, PROGRAM_MAP_NAME);
    CF0(program_run);
    if (data_word(STARTUP_ERROR))
        CF(crt_printf, EXIT_VALUE_FORMAT, data_word(STARTUP_ERROR));
    frame_leave();
}

LIFTED_FAR_UNCHECKED(program_main) /* void (int argc, char **argv) */
{
    run_program();
}

LIFTED_FAR_UNCHECKED(program_main_alias) /* void (int argc, char **argv) */
{
    run_program();
}
