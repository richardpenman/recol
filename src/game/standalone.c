/* The standalone build's C run-time start and end (docs/STANDALONE.md): what the Microsoft C
 * start-up of VICEROY.EXE does before main (segment 0d1d: _astart at 0150, _setenvp at 1420,
 * _setargv at 128e, _cinit at 0248), and the three functions of its library the program calls
 * that the other builds leave to the original: exit (0d1d:030d), execv (0d1d:0e2c, chaining to
 * another program: the game's own in C, src/dos/programs.c) and the run-time error's end (_amsg_exit, 0d1d:0223).
 *
 * The start-up works on the emulated machine as the original does (the same stack, heap, argv and
 * environment in the data segment), so that the program finds everything where it expects it.
 * Only the standalone build has this file (it runs the original start-up otherwise). */
#ifdef RECOL_STANDALONE
#include <stdio.h>

#include "dos/machine.h"
#include "game.h"
#include "lift.h"

enum {
    CRT0_SEGMENT = LOAD_SEG + 0x0D1D,   /* the C library's code */
    CRT0_STACK_FROM_ENTRY = 0xa8ae,     /* SP += this, with SS the data segment: the stack's top */
    CRT0_MAX_PARAGRAPHS = 0x1000,       /* the data segment's size: 64 KB at most */
    CRT0_TOP_OF_STACK = 0x2772,         /* word: _atopsp, the stack's top */
    CRT0_DATA_SIZE = 0x2776,            /* word: _asizds, the data segment's size - 1 */
    CRT0_NEAR_HEAP = 0x2778,            /* the near heap's descriptor: its segment, +4 its end, +6 its
                                           start, +8 the rover, +10 its last block */
    CRT0_FILE_INFO_NAME = 0x2790,       /* "_C_FILE_INFO=": the variable passing handles' flags on */
    CRT0_DIVIDE_ERROR_HANDLER = 0x0213, /* the divide error's handler (crt_divide_error_handler) */
    CRT0_SAVED_INT0 = 0x279e,           /* far pointer: the divide error's vector before (CRT_SAVED_INT0) */
    CRT0_PSP = 0x27b2,                  /* word: _psp */
    CRT0_DOS_VERSION = 0x27b4,          /* word: _osversion */
    CRT0_HANDLE_FLAGS = 0x27bb,         /* bytes: _osfile, a byte per DOS handle (CRT_HANDLE_FLAGS) */
    CRT0_ARGC = 0x27cf,                 /* words: __argc, __argv, environ (CRT_ENVIRON) */
    CRT0_ARGV = 0x27d1,
    CRT0_ENVP = 0x27d3,
    CRT0_PROGRAM_PATH = 0x27d5,         /* far pointer: argv[0] in the environment's segment */
    CRT0_BSS = 0x2cc6,                  /* the data segment past the image's bytes: zeros, to */
    CRT0_BSS_END = 0xa8b0,
    CRT0_INIT_HOOK = 0x2b14,            /* word: a near procedure run first (none: 0) */
    CRT0_IO_HOOK_SIGNATURE = 0x2b16,    /* word: 0xd6d6 when the hook at 2b1c is set (none) */
    CRT0_FLOAT_HOOK_SEGMENT = 0x2b28,   /* word: the floating-point emulator's (none: 0) */
    CRT0_INIT_TABLE = 0x2b32,           /* the initialisers' table: empty (2b32 to 2b32) */
    CRT0_EXIT_TABLE = 0x2b32,           /* the exit's far procedures: 2b32 to 2b36 (crt_flushall) */
    CRT0_EXIT_TABLE_END = 0x2b36,
    CRT0_ATEXIT_TABLE = 0x2d38,         /* atexit's table: empty (2d38 to 2d38) */
    CRT0_MESSAGES = 0x2b42,             /* the run-time errors' messages: a number (word), the text */
    CRT0_MESSAGES_END = 0x2cc6,
    CRT0_NO_ROOM_FOR_ENVIRONMENT = 9,   /* R6009 */
    CRT0_STACK_OVERFLOW = 0,            /* R6000 */
};

/* ---- the end ---- */

/* The run-time error's message (R6000 ...) to stderr, and the end of the program (255). */
static void runtime_error(uint16_t number)
{
    char text[128];
    size_t length = 0;
    uint16_t at = CRT0_MESSAGES;
    while (at < CRT0_MESSAGES_END && data_word(at) != 0xffff && data_word(at) != number) {
        at = (uint16_t)(at + 2);
        while (at < CRT0_MESSAGES_END && data_byte(at))
            at++;
        at++;
    }
    if (at < CRT0_MESSAGES_END && data_word(at) == number)
        for (at = (uint16_t)(at + 2); at < CRT0_MESSAGES_END && data_byte(at) && length + 1 < sizeof text; at++) {
            char c = (char)data_byte(at);
            if (c == '\n')
                c = ' ';
            if (c != '\r')
                text[length++] = c;
        }
    text[length] = 0;
    if (length)
        fprintf(stderr, "recol: run-time error %s\n", text);
    else
        fprintf(stderr, "recol: run-time error R60%02u\n", (unsigned)number);
    machine_exit(255);
}

/* _amsg_exit: the run-time error AX ends the program. */
STANDALONE_FAR(crt_fatal_error) /* registers: AX the run-time error */
{
    runtime_error(AX);
}

/* exit: the exit's tables run as the original runs them (atexit's, then the library's: the
 * streams flushed), then the end with the status. The original's last steps (its check of the
 * data segment's start for null pointer writes, the vectors it took put back) concern DOS, which
 * goes with the program here. */
STANDALONE_FAR(crt_exit) /* void exit(int status) */
{
    uint16_t status = arg_far(0);
    DS = DATA_SEGMENT;
    SI = CRT0_ATEXIT_TABLE;
    DI = CRT0_ATEXIT_TABLE;
    call_near_function(crt_call_far_pointer_table, 0);
    SI = CRT0_EXIT_TABLE;
    DI = CRT0_EXIT_TABLE_END;
    call_near_function(crt_call_far_pointer_table, 0);
    machine_exit(status & 0xff);
}

/* execv: another program in place of this one (program_chain: OPENING.EXE at the end of a
 * demonstration, CLOSING.EXE when the game is won): the game's own run in C; any other is not
 * possible without DOS: the program ends instead. */
STANDALONE_FAR(crt_execv) /* int execv(const char *path, char **argv) */
{
    char path[80];
    size_t length = 0;
    for (uint16_t at = arg_far(0); data_byte(at) && length + 1 < sizeof path; at++)
        path[length++] = (char)data_byte(at);
    path[length] = 0;
    /* the game's own programs (OPENING.EXE, CLOSING.EXE: in C, src/game/opening.c, closing.c)
     * run in its place (src/dos/programs.c: does not return) */
    char command[160];
    size_t n = 0;
    for (uint16_t argv = arg_far(1); data_word(argv) && n + 2 < sizeof command; argv = (uint16_t)(argv + 2)) {
        if (n)
            command[n++] = ' ';
        for (uint16_t at = data_word(argv); data_byte(at) && n + 1 < sizeof command; at++)
            command[n++] = (char)data_byte(at);
    }
    command[n] = 0;
    machine_chain(command);
    fprintf(stderr, "recol: the program chains to %s, which the standalone build does not do: it ends\n", path);
    machine_exit(0);
}

/* ---- the start ---- */

/* malloc for the start-up: the block, or run-time error `error` (_myalloc, crt_malloc_or_exit). */
static uint16_t startup_allocate(uint16_t size, uint16_t error)
{
    AX = size;
    CX = error;
    call_near_function(crt_malloc_or_exit, 0);
    return AX;
}

/* _astart's part: the stack in the data segment (at most 64 KB), the program's memory block cut
 * to the data segment's end, the near heap above the stack, the data segment's zeros. */
static void startup_memory(void)
{
    uint16_t psp = DS;
    uint16_t paragraphs = (uint16_t)(RW(psp, 2) - DATA_SEGMENT);
    if (paragraphs >= CRT0_MAX_PARAGRAPHS)
        paragraphs = CRT0_MAX_PARAGRAPHS;
    cpu.iflag = 0;
    SS = DATA_SEGMENT;
    uint32_t top = (uint32_t)SP + CRT0_STACK_FROM_ENTRY;
    cpu.iflag = 1;
    if (top > 0xffff) {     /* (the stack does not fit: never, VICEROY.EXE's is fixed) */
        DS = SS;
        runtime_error(CRT0_STACK_OVERFLOW);
    }
    SP = (uint16_t)top;
    WW(SS, CRT0_DATA_SIZE, (uint16_t)((uint16_t)(paragraphs << 4) - 1));
    WW(SS, CRT0_NEAR_HEAP, SS);
    SP &= 0xfffe;
    WW(SS, CRT0_NEAR_HEAP + 4, SP);
    PUSH(0xfffe);           /* the heap's end mark */
    WW(SS, CRT0_NEAR_HEAP + 10, SP);
    PUSH(0x0001);           /* its first block: free, empty */
    WW(SS, CRT0_NEAR_HEAP + 6, SP);
    WW(SS, CRT0_NEAR_HEAP + 8, SP);
    WW(SS, CRT0_TOP_OF_STACK, SP);
    uint16_t end = (uint16_t)(paragraphs + DATA_SEGMENT);
    WW(psp, 2, end);
    ES = psp;
    BX = (uint16_t)(end - psp);
    AH = 0x4a;
    cpu_int(0x21);
    WW(SS, CRT0_PSP, psp);
    ES = SS;
    cpu.df = 0;
    for (uint16_t at = CRT0_BSS; at < CRT0_BSS_END; at++)
        WB(ES, at, 0);
    DI = CRT0_BSS_END;
    CX = 0;
    AX = 0;
    DS = SS;
}

/* _setenvp: environ, a null-terminated array of copies of the environment's strings (but for
 * _C_FILE_INFO, copied without a pointer to it), both from the heap. */
static void startup_environment(void)
{
    uint16_t env = RW(data_word(CRT0_PSP), 0x2c);
    uint16_t count = 0, bytes = 0;
    if (env && RB(env, 0)) {
        uint16_t at = 0;
        do {
            while (RB(env, at++))
                ;
            count++;
        } while (RB(env, at++));
        bytes = at;
    }
    count++;    /* (with the null pointer) */
    uint16_t strings = startup_allocate((uint16_t)((bytes + 1) & ~1u), CRT0_NO_ROOM_FOR_ENVIRONMENT);
    uint16_t array = startup_allocate((uint16_t)(count * 2), CRT0_NO_ROOM_FOR_ENVIRONMENT);
    set_data_word(CRT0_ENVP, array);
    uint16_t from = 0, to = strings, slot = array;
    for (uint16_t left = (uint16_t)(count - 1); left; left--) {
        int file_info = 1;
        for (int i = 0; i < 12 && file_info; i++)
            file_info = RB(env, (uint16_t)(from + i)) == data_byte((uint16_t)(CRT0_FILE_INFO_NAME + i));
        if (!file_info) {
            set_data_word(slot, to);
            slot = (uint16_t)(slot + 2);
        }
        uint8_t c;
        do {
            c = RB(env, from++);
            set_data_byte(to++, c);
        } while (c);
    }
    set_data_word(slot, 0);
}

static int blank(uint8_t c) { return c == ' ' || c == '\t'; }
static int line_end(uint8_t c) { return c == '\r' || c == 0; }

/* The command line's characters (the PSP's tail) the arguments need, as _setargv counts them
 * (backslashes before a quote halved, the quotes not counted); *count gets argc. */
static uint16_t count_arguments(uint16_t psp, uint16_t *count)
{
    uint16_t at = 0x81, chars = 0, arguments = 1;
    for (;;) {
        uint8_t c;
        while (blank(c = RB(psp, at++)))
            ;
        if (line_end(c))
            break;
        arguments++;
        at--;
        int quoted = 0, done = 0;
        while (!done) {
            c = RB(psp, at++);
            if (!quoted && blank(c))
                break;
            if (line_end(c)) {
                done = 1;
                break;
            }
            if (c == '"') {
                quoted = !quoted;
            } else if (c == '\\') {
                uint16_t backslashes = 0;
                do {
                    backslashes++;
                    c = RB(psp, at++);
                } while (c == '\\');
                if (c == '"') {
                    chars = (uint16_t)(chars + backslashes / 2 + (backslashes & 1));
                    if (!(backslashes & 1))
                        quoted = !quoted;
                } else {
                    chars = (uint16_t)(chars + backslashes);
                    at--;
                }
            } else {
                chars++;
            }
        }
        if (done)
            break;
    }
    *count = arguments;
    return chars;
}

/* The arguments themselves, written from `to` in the data segment, their pointers from `slot`
 * (as _setargv splits them: blanks between, quotes grouping, 2n backslashes and a quote giving n
 * backslashes and a quote's effect, 2n + 1 giving n and a quote). The next slot. */
static uint16_t write_arguments(uint16_t psp, uint16_t to, uint16_t slot)
{
    uint16_t at = 0x81;
    for (;;) {
        uint8_t c;
        while (blank(c = RB(psp, at++)))
            ;
        if (line_end(c))
            return slot;
        set_data_word(slot, to);
        slot = (uint16_t)(slot + 2);
        at--;
        int quoted = 0;
        for (;;) {
            c = RB(psp, at++);
            if (!quoted && blank(c))
                break;
            if (line_end(c)) {
                set_data_byte(to++, 0);
                return slot;
            }
            if (c == '"') {
                quoted = !quoted;
            } else if (c == '\\') {
                uint16_t backslashes = 0;
                do {
                    backslashes++;
                    c = RB(psp, at++);
                } while (c == '\\');
                if (c == '"') {
                    for (uint16_t i = 0; i < backslashes / 2; i++)
                        set_data_byte(to++, '\\');
                    if (backslashes & 1)
                        set_data_byte(to++, '"');
                    else
                        quoted = !quoted;
                } else {
                    for (uint16_t i = 0; i < backslashes; i++)
                        set_data_byte(to++, '\\');
                    at--;
                }
            } else {
                set_data_byte(to++, c);
            }
        }
        set_data_byte(to++, 0);
    }
}

/* _setargv: argc and argv, the strings and the array below the stack's top: argv[0] the program's
 * path (after the environment, DOS 3 and later), then the command line's arguments. */
static void startup_arguments(void)
{
    AH = 0x30;
    cpu_int(0x21);
    set_data_word(CRT0_DOS_VERSION, AX);
    uint16_t psp = data_word(CRT0_PSP), path_bytes = 1;
    if (AL != 2) {
        uint16_t env = RW(psp, 0x2c), at = 0;
        set_data_word((uint16_t)(CRT0_PROGRAM_PATH + 2), env);
        do {
            while (RB(env, at++))
                ;
        } while (RB(env, at++));
        at = (uint16_t)(at + 2);    /* (the strings' count) */
        set_data_word(CRT0_PROGRAM_PATH, at);
        path_bytes = 1;
        while (RB(env, (uint16_t)(at + path_bytes - 1)))
            path_bytes++;
    }
    uint16_t argc;
    uint16_t chars = (uint16_t)(path_bytes + count_arguments(psp, &argc));
    set_data_word(CRT0_ARGC, argc);
    uint16_t array_bytes = (uint16_t)((argc + 1) * 2);
    uint16_t size = (uint16_t)((chars + argc + array_bytes + 1) & ~1u);
    SP = (uint16_t)(SP - size);
    uint16_t argv = SP;
    set_data_word(CRT0_ARGV, argv);
    uint16_t to = (uint16_t)(argv + array_bytes), slot = argv;
    set_data_word(slot, to);
    slot = (uint16_t)(slot + 2);
    uint16_t path_segment = data_word((uint16_t)(CRT0_PROGRAM_PATH + 2));
    uint16_t from = data_word(CRT0_PROGRAM_PATH);
    uint8_t c;
    do {
        c = RB(path_segment, from++);
        set_data_byte(to++, c);
    } while (c);
    slot = write_arguments(psp, to, slot);
    set_data_word(slot, 0);
}

/* _cinit: the divide error's vector kept and pointed at the library's handler (R6003, 0d1d:0213:
 * crt_divide_error_handler); _C_FILE_INFO's handle flags taken; the first five handles' device
 * flags asked of DOS. */
static void startup_library(void)
{
    AX = 0x3500;
    cpu_int(0x21);
    set_data_word(CRT0_SAVED_INT0, BX);
    set_data_word((uint16_t)(CRT0_SAVED_INT0 + 2), ES);
    DS = CRT0_SEGMENT;
    AX = 0x2500;
    DX = CRT0_DIVIDE_ERROR_HANDLER;
    cpu_int(0x21);
    DS = SS;
    if (data_word(CRT0_FLOAT_HOOK_SEGMENT)) {
        fprintf(stderr, "recol: a floating-point emulator hook, which the standalone build does not have\n");
        machine_fatal();
    }
    uint16_t env = RW(data_word(CRT0_PSP), 0x2c);
    if (env) {
        uint16_t at = 0;
        while (RB(env, at)) {
            int compared = 0, equal = 1;
            while (compared < 13 && equal) {
                equal = RB(env, (uint16_t)(at + compared)) == data_byte((uint16_t)(CRT0_FILE_INFO_NAME + compared));
                compared++;
            }
            at = (uint16_t)(at + compared);
            if (equal) {
                uint16_t flags = CRT0_HANDLE_FLAGS;
                for (;;) {
                    uint8_t high = RB(env, at++);
                    if (high < 'A')
                        break;
                    uint8_t low = RB(env, at++);
                    if (low < 'A')
                        break;
                    set_data_byte(flags++, (uint8_t)((high - 'A') << 4 | (low - 'A')));
                }
                break;
            }
            uint16_t left = 0x7fff;
            int found = 0;
            while (left && !found) {
                left--;
                found = RB(env, at++) == 0;
            }
            if (!found)
                break;
        }
    }
    for (int handle = 4; handle >= 0; handle--) {
        uint16_t flags = (uint16_t)(CRT0_HANDLE_FLAGS + handle);
        set_data_byte(flags, data_byte(flags) & 0xbf);
        AX = 0x4400;
        BX = (uint16_t)handle;
        cpu_int(0x21);
        if (!CF() && (DL & 0x80))
            set_data_byte(flags, data_byte(flags) | 0x40);
    }
    /* (the initialisers' table, CRT0_INIT_TABLE, is empty) */
}

void standalone_start(void)
{
    startup_memory();
    if (data_word(CRT0_INIT_HOOK)) {
        PUSH(0x01e9);
        cpu_call_near(CRT0_SEGMENT, data_word(CRT0_INIT_HOOK));
    }
    startup_environment();
    startup_arguments();
    BP = 0;
    startup_library();
    DS = SS;
    uint16_t status = call_far_function(program_main, 3, data_word(CRT0_ARGC), data_word(CRT0_ARGV),
                                        data_word(CRT0_ENVP));
    call_far_function(crt_exit, 1, status);
}
#else
typedef int standalone_unused;  /* (ISO C wants something in a file) */
#endif
