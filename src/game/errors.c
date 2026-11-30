/* The fatal errors (overlay 29): an error's description and module looked up in ERRORS.DB and
 * MODULES.DB (a line each), the program shut down (the sound driver, the timer, the mouse, text
 * mode), the error printed on the console with the memory and DOS figures, a warning file shown
 * (*WARN0.DAT, *WARN6.DAT when out of memory), and the program left (exit code 3).
 *
 * error_report and error_print_message end the program: not checked (the original would end it
 * first). The others are checked where reached. */
#include "game.h"
#include "lift.h"

enum {
    ERROR_REPORT_THRESHOLD = 0x2476,    /* word: the least severity that ends the program */
    ERROR_DATABASE_MODE = 0x246a,       /* "rt" */
    ERROR_WARNING_MODE = 0x24c8,        /* "rt" */
    ERROR_WARNING_END = 0x24cb,         /* "***": a warning file's last line */
    ERROR_TEXT_ERROR = 0x24cf,          /* 'Error "' ... '" in module "' ... '" data: ' ... */
    ERROR_TEXT_IN_MODULE = 0x24d7,
    ERROR_TEXT_DATA = 0x24e5,
    ERROR_TEXT_SPACE = 0x24ee,
    ERROR_TEXT_TRIED = 0x24f0,          /* "Tried to allocate " ... " bytes when only " ... */
    ERROR_TEXT_WHEN_ONLY = 0x2503,
    ERROR_TEXT_WERE_FREE = 0x2515,
    ERROR_TEXT_BLANK = 0x2527,
    ERROR_TEXT_MEMORY_CHECK = 0x2529,   /* "Most recent memory check: " */
    ERROR_TEXT_DOS_ERROR = 0x2544,      /* "Most recent DOS error:    " */
    ERROR_TEXT_STACK_USE = 0x255f,      /* "Stack use indicator:      " */
    ERROR_TEXT_BLANK_2 = 0x257a,
    ERROR_WARNING_FILE = 0x257c,        /* "*warn0.dat" */
    ERROR_WARNING_MEMORY_FILE = 0x2587, /* "*warn6.dat": with the code -20 (out of memory) */
    ERROR_DATABASE_ERRORS = 0x2592,     /* "*ERRORS.DB" */
    ERROR_DATABASE_MODULES = 0x259d,    /* "*MODULES.DB" */
    ERROR_EXIT_HOOK = 0x2472,           /* far pointers: called before leaving, if set */
    ERROR_EXIT_HOOK_2 = 0x246e,
    ERROR_MEMORY_FAILED = 0x264f,       /* byte: the last allocation failed (memory.c), */
    ERROR_MEMORY_REQUEST = 0x2652,      /* longs: its size, and the bytes free then */
    ERROR_MEMORY_FREE = 0x2656,
    ERROR_CODE_OUT_OF_MEMORY = 0xffec,
    FILE_FLAG_EOF = 0x10,               /* a FILE's flags (+6) */
};

static void frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
}
static void frame_leave(void)
{
    SP = BP;
    BP = POP();
}
static uint16_t local(uint16_t offset) { return (uint16_t)(BP - offset); }

/* The control characters of a line cut off (a NUL put at each). */
static void cut_control_characters(uint16_t line)
{
    for (uint16_t i = 0; call_far_function(crt_strlen, 1, line) > i; i++)
        if ((int8_t)RB(SS, (uint16_t)(line + i)) < 0x20)
            WB(SS, (uint16_t)(line + i), 0);
}

/* Line `number` (from 1) of a database file into the buffer: 0, or 1 when there is none. */
LIFTED_NEAR(error_database_line) /* int (char *file in AX, int number in DX, char *buffer in BX) */
{
    enum { LINE = 0x28 };
    uint16_t file = AX, buffer = BX;
    int16_t number = (int16_t)DX;
    frame_enter(0x2e);
    PUSH(DX);
    PUSH(AX);
    PUSH(BX);
    PUSH(SI);
    uint16_t failed = 1;
    BX = ERROR_DATABASE_MODE;
    uint16_t stream = call_far_function_popping(game_file_open, 2, file, DS);
    if (stream) {
        int read = 1;
        for (int16_t i = 1; i <= number; i++)
            if ((data_byte((uint16_t)(stream + 6)) & FILE_FLAG_EOF) ||
                !call_far_function(crt_fgets, 3, local(LINE), 0x24, stream)) {
                read = 0;
                break;
            }
        if (read) {
            cut_control_characters(local(LINE));
            call_far_function(crt_strcpy, 2, buffer, local(LINE));
            failed = 0;
        }
        call_far_function(crt_fclose, 1, stream);
    }
    SI = POP();
    frame_leave();
    AX = failed;
}

/* A warning file printed on the console, up to its "***" line. */
LIFTED_FAR(error_print_file) /* void (char *file in BX) */
{
    enum { LINE = 0x50 };
    uint16_t file = BX;
    frame_enter(0x58);
    PUSH(BX);
    PUSH(SI);
    BX = ERROR_WARNING_MODE;
    uint16_t stream = call_far_function_popping(game_file_open, 2, file, DS);
    if (stream) {
        for (;;) {
            if ((data_byte((uint16_t)(stream + 6)) & FILE_FLAG_EOF) ||
                !call_far_function(crt_fgets, 3, local(LINE), 0x4f, stream))
                break;
            cut_control_characters(local(LINE));
            if (call_far_function(crt_strncmp, 3, local(LINE), ERROR_WARNING_END, 3) == 0)
                break;
            AX = 1;
            call_far_function_popping(console_write_line, 2, local(LINE), SS);
        }
        call_far_function(crt_fclose, 1, stream);
    }
    SI = POP();
    frame_leave();
    return_nothing();
}

/* The sound stopped, the timer and the mouse uninstalled, the screen back in text mode. */
LIFTED_FAR(program_shutdown) /* void (void) */
{
    PUSH(BP);
    BP = SP;
    if (call_far_function(sound_driver_linked, 0)) {
        call_far_function(sound_driver_command, 1, 0);
        call_far_function(sound_driver_shutdown, 0);
    }
    call_far_function(timer_uninstall, 0);
    call_far_function(mouse_initialize, 2, 0, 3);
    AX = 3;
    cpu_int(0x10);
    BP = POP();
    return_nothing();
}

static void console_line(uint16_t text, uint16_t segment)
{
    AX = 1;
    call_far_function_popping(console_write_line, 2, text, segment);
}
static void call_exit_hook(uint16_t at)
{
    if (!(data_word(at) | data_word((uint16_t)(at + 2))))
        return;
    PUSH(0);    /* the return address: nothing looks at it */
    PUSH(0);
    cpu_call_far(data_word((uint16_t)(at + 2)), data_word(at));
}

/* The error printed (its description, module and data, the memory, the DOS error and the stack),
 * the warning file shown, the program left. */
LIFTED_NEAR_UNCHECKED(error_print_message) /* void (char *description in AX, char *data in DX, char *module in BX;
                                              int code, long memory, char *number) */
{
    enum { TEXT = 0x50 };
    uint16_t description = AX, data = DX, module = BX;
    frame_enter(0x52);
    PUSH(DX);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    WW(SS, local(0x52), module);
    uint16_t number = RW(SS, (uint16_t)(BP + 0xa));
    uint16_t text = local(TEXT);
    call_far_function(program_shutdown, 0);
    uint16_t warning = ERROR_WARNING_MEMORY_FILE;
    if (RW(SS, (uint16_t)(BP + 4)) != ERROR_CODE_OUT_OF_MEMORY) {
        call_far_function(crt_strcpy, 2, text, ERROR_TEXT_ERROR);
        call_far_function(crt_strcat, 2, text, module);
        call_far_function(crt_strcat, 2, text, ERROR_TEXT_IN_MODULE);
        call_far_function(crt_strcat, 2, text, description);
        call_far_function(crt_strcat, 2, text, ERROR_TEXT_DATA);
        call_far_function(crt_strcat, 2, text, data);
        call_far_function(crt_strcat, 2, text, ERROR_TEXT_SPACE);
        call_far_function(crt_strcat, 2, text, number);
        console_line(text, SS);
        if (call_far_function(crt_strlen, 1, MESSAGE_SECTION_LOADED))
            console_line(MESSAGE_SECTION_LOADED, DS);
        if (data_byte(ERROR_MEMORY_FAILED)) {
            call_far_function(crt_ltoa, 4, data_word(ERROR_MEMORY_REQUEST), data_word(ERROR_MEMORY_REQUEST + 2), data, 10);
            call_far_function(crt_ltoa, 4, data_word(ERROR_MEMORY_FREE), data_word(ERROR_MEMORY_FREE + 2), number, 10);
            call_far_function(crt_strcpy, 2, text, ERROR_TEXT_TRIED);
            call_far_function(crt_strcat, 2, text, data);
            call_far_function(crt_strcat, 2, text, ERROR_TEXT_WHEN_ONLY);
            call_far_function(crt_strcat, 2, text, number);
            call_far_function(crt_strcat, 2, text, ERROR_TEXT_WERE_FREE);
            console_line(text, SS);
        }
        console_line(ERROR_TEXT_BLANK, DS);
        call_far_function(crt_strcpy, 2, text, ERROR_TEXT_MEMORY_CHECK);
        call_far_function(crt_ltoa, 4, RW(SS, (uint16_t)(BP + 6)), RW(SS, (uint16_t)(BP + 8)), data, 10);
        call_far_function(crt_strcat, 2, text, data);
        console_line(text, SS);
        call_far_function(crt_strcpy, 2, text, ERROR_TEXT_DOS_ERROR);
        call_far_function(crt_itoa, 3, data_word(CRT_ERRNO), data, 10);
        call_far_function(crt_strcat, 2, text, data);
        console_line(text, SS);
        call_far_function(crt_strcpy, 2, text, ERROR_TEXT_STACK_USE);
        /* (its arguments: what the original left pushed for itoa) */
        uint16_t used = call_far_function(unit_stack_total, 2, data, 10);
        call_far_function(crt_itoa, 3, used, data, 10);
        call_far_function(crt_strcat, 2, text, data);
        console_line(text, SS);
        console_line(ERROR_TEXT_BLANK_2, DS);
        warning = ERROR_WARNING_FILE;
    }
    BX = warning;
    call_far_function(error_print_file, 0);
    call_exit_hook(ERROR_EXIT_HOOK);
    call_exit_hook(ERROR_EXIT_HOOK_2);
    call_far_function(crt_exit, 1, 3);
    SI = POP();
    DI = POP();
    frame_leave();
    /* (ret 8: the macro's return adds the near return address) */
    SP = (uint16_t)(SP + 8);
}

/* An error: when its severity reaches ERROR_REPORT_THRESHOLD, its description (ERRORS.DB, line
 * -code) and module (MODULES.DB) looked up and the program ended (error_print_message). */
LIFTED_FAR_UNCHECKED_POPPING(error_report, 8) /* void (int code in AX, int severity in DX, int module in BX; long a,
                                      long b) */
{
    enum { CODE_TEXT = 0x42, MODULE_TEXT = 0x6a, B_TEXT = 0xe, A_TEXT = 0x1a };
    int16_t code = (int16_t)AX, severity = (int16_t)DX, module = (int16_t)BX;
    frame_enter(0x6a);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    if (severity >= (int16_t)data_word(ERROR_REPORT_THRESHOLD)) {
        call_far_function(crt_itoa, 3, (uint16_t)code, local(CODE_TEXT), 10);
        call_far_function(crt_itoa, 3, (uint16_t)module, local(MODULE_TEXT), 10);
        call_far_function(crt_ltoa, 4, RW(SS, (uint16_t)(BP + 0xa)), RW(SS, (uint16_t)(BP + 0xc)), local(B_TEXT), 10);
        call_far_function(crt_ltoa, 4, RW(SS, (uint16_t)(BP + 6)), RW(SS, (uint16_t)(BP + 8)), local(A_TEXT), 10);
        AX = ERROR_DATABASE_ERRORS;
        DX = (uint16_t)-code;
        BX = local(CODE_TEXT);
        call_near_function(error_database_line, 0);
        AX = ERROR_DATABASE_MODULES;
        DX = (uint16_t)module;
        BX = local(MODULE_TEXT);
        call_near_function(error_database_line, 0);
        PUSH(local(A_TEXT));
        PUSH(0);
        PUSH(0);
        memory_largest_free();
        PUSH(DX);
        PUSH(AX);
        PUSH((uint16_t)code);
        AX = local(MODULE_TEXT);
        DX = local(B_TEXT);
        BX = local(CODE_TEXT);
        PUSH(0);
        error_print_message();
    }
    SI = POP();
    DI = POP();
    frame_leave();
}
