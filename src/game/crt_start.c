/* The Microsoft C run-time library's start, end and run-time errors (segment 0d1d), in C for every
 * build: _astart (crt_start, the program's entry), its parts _setenvp, _setargv and _cinit; exit
 * and its three other entries (_exit, _cexit, _c_exit); the check for null pointer writes, the
 * vectors put back; _amsg_exit (crt_fatal_error) and the run-time error messages (R6000 ...).
 *
 * The start-up works on the emulated machine as the original does (the same stack, heap, argv and
 * environment in the data segment), so that the program finds everything where it expects it.
 * crt_start never returns (the program ends in crt_exit): not checked. _setenvp, _setargv and
 * _cinit are checked; _setargv only in the recompiled build: its original returns by a jump to
 * its return address, which the independent build's interpreter would follow into the rest of
 * the original start-up. */
#include "game.h"
#include "lift.h"
#include "dos/machine.h"

enum {
    CRT_SEGMENT_IMAGE = 0x0D1D,         /* the C library's code */
    START_STACK_FROM_ENTRY = 0xa8ae,    /* SP += this, with SS the data segment: the stack's top */
    START_MAX_PARAGRAPHS = 0x1000,      /* the data segment's size: 64 KB at most */
    START_TOP_OF_STACK = 0x2772,        /* word: _atopsp, the stack's top */
    START_EXIT_POINTER = 0x2774,        /* word: the near pointer _amsg_exit calls: _exit (0d1d:0314) */
    START_DATA_SIZE = 0x2776,           /* word: _asizds, the data segment's size - 1 */
    START_NEAR_HEAP = 0x2778,           /* the near heap's descriptor: its segment, +4 its end, +6 its
                                           start, +8 the rover, +10 its last block */
    START_FILE_INFO_NAME = 0x2790,      /* "_C_FILE_INFO=": the variable passing handles' flags on */
    START_PSP = 0x27b2,                 /* word: _psp */
    START_DOS_VERSION = 0x27b4,         /* word: _osversion (AL the major version) */
    START_ARGC = 0x27cf,                /* words: __argc, __argv, environ (CRT_ENVIRON) */
    START_ARGV = 0x27d1,
    START_PROGRAM_PATH = 0x27d5,        /* far pointer: argv[0] in the environment's segment */
    START_OTHER_VECTOR = 0x27dc,        /* byte: another vector to put back at the end, +1 its number,
                                           +2 the far pointer */
    START_ERROR_HOOK = 0x28f2,          /* far pointer: called between the banner's lines (none: 0) */
    START_ARGV_RETURN = 0x28f6,         /* far pointer: _setargv's return address (it moves the stack) */
    START_BSS = 0x2cc6,                 /* the data segment past the image's bytes: zeros, to */
    START_BSS_END = 0xa8b0,
    START_INIT_HOOK = 0x2b14,           /* word: a near procedure run first (none: 0) */
    START_HOOK_SIGNATURE = 0x2b16,      /* word: 0xd6d6 when the hooks at 2b18 (before writing), 2b1a
                                           (on a run-time error) and 2b1c (at the exit) are set */
    START_WRITE_HOOK = 0x2b18,
    START_ERROR_EXIT_HOOK = 0x2b1a,
    START_EXIT_HOOK = 0x2b1c,
    START_FLOAT_HOOK = 0x2b26,          /* far pointer: the floating-point emulator's (none: segment 0) */
    START_FLOAT_INIT = 0x2b2a,          /* far pointers: what the emulator is given at the start */
    START_FLOAT_INIT_2 = 0x2b2e,
    START_INIT_TABLE = 0x2b32,          /* the initialisers' table (2b32 to 2b32: empty) */
    START_EXIT_TABLE = 0x2b32,          /* the library's exit procedures: 2b32 to 2b36 (crt_flushall) */
    START_EXIT_TABLE_END = 0x2b36,
    START_LAST_TABLE = 0x2b36,          /* the last exit tables (2b36 to 2b36: empty) */
    START_ATEXIT_TABLE = 0x2d38,        /* atexit's table (2d38 to 2d38: empty) */
    START_MESSAGES = 0x2b42,            /* the run-time errors' messages: a number (word), the text,
                                           to the number 0xffff */
    NO_ROOM_FOR_ENVIRONMENT = 9,        /* R6009 */
    STACK_OVERFLOW = 0,                 /* R6000 */
    FLOAT_NOT_LOADED = 2,               /* R6002 */
    NULL_POINTER_ASSIGNMENT = 1,        /* R6001 */
    BANNER_BEFORE = 0xfc,               /* the banner's messages: "\r\n" and "run-time error " */
    BANNER_AFTER = 0xff,
};
#define CRT_SEGMENT (LOAD_SEG + CRT_SEGMENT_IMAGE)

/* A near call of the library's code through a pointer, from its offset `from`. */
static void call_library_near(uint16_t offset, uint16_t from)
{
    PUSH(from);
    cpu_call_near(CRT_SEGMENT, offset);
}

/* The exit's tables of far procedures (SI to DI), through crt_call_far_pointer_table. */
static void call_table(uint16_t start, uint16_t end)
{
    SI = start;
    DI = end;
    call_near_function(crt_call_far_pointer_table, 0);
}

/* ---- the run-time errors ---- */

/* The text of run-time error `number` (its message's number word, then the text), or 0. */
LIFTED_FAR_POPPING(crt_runtime_message_text, 2) /* char *(int number) */
{
    uint16_t number = arg_far(0), at = START_MESSAGES;
    ES = DS;
    DX = number;
    for (;;) {
        uint16_t word = data_word(at);
        at = (uint16_t)(at + 2);
        if (word == number)
            break;
        if (word == 0xffff) {
            at = 0;
            break;
        }
        while (data_byte(at++))
            ;
        CX = 0;
    }
    AX = at;
}

/* Run-time error `number`'s text to stderr (the write hook first, if set): DOS's result, or 0
 * without a text. */
LIFTED_FAR_POPPING(crt_runtime_message_write, 2) /* int (int number) */
{
    uint16_t text = call_far_function_popping(crt_runtime_message_text, 1, arg_far(0));
    if (!text) {
        AX = 0;
        return;
    }
    uint16_t length = 0;
    while (data_byte((uint16_t)(text + length)))
        length++;
    DX = text;
    CX = length;
    BX = 2;
    if (data_word(START_HOOK_SIGNATURE) == 0xd6d6)
        call_library_near(data_word(START_WRITE_HOOK), 0x14f4);
    AH = 0x40;
    cpu_int(0x21);
}

/* The start of a run-time error's message: "\r\n", the hook (if set), "run-time error ". */
LIFTED_FAR(crt_runtime_error_banner) /* void (void) */
{
    call_far_function_popping(crt_runtime_message_write, 1, BANNER_BEFORE);
    if (data_word((uint16_t)(START_ERROR_HOOK + 2))) {
        PUSH(CRT_SEGMENT);
        PUSH(0x1258);
        cpu_call_far(data_word((uint16_t)(START_ERROR_HOOK + 2)), data_word(START_ERROR_HOOK));
    }
    call_far_function_popping(crt_runtime_message_write, 1, BANNER_AFTER);
}

/* _amsg_exit (reached by jumps, AX the run-time error): its message, the error hook (if set), then
 * _exit(255) through START_EXIT_POINTER. Not checked: it ends the program. */
LIFTED_FAR_UNCHECKED(crt_fatal_error) /* registers: AX the run-time error */
{
    uint16_t error = AX;
    PUSH(error);
    call_far_function(crt_runtime_error_banner, 0);
    PUSH(CRT_SEGMENT);
    PUSH(0x022c);
    crt_runtime_message_write();    /* (it takes the error pushed above) */
    if (RW(SS, START_HOOK_SIGNATURE) == 0xd6d6) {
        AX = RW(SS, SP);
        call_library_near(RW(SS, START_ERROR_EXIT_HOOK), 0x023c);
    }
    AX = 0xff;
    PUSH(AX);
    PUSH(CRT_SEGMENT);
    call_library_near(data_word(START_EXIT_POINTER), 0x0245);
}

/* ---- the end ---- */

/* 0 if the data segment's first 0x42 bytes are as at the start (their checksum 0x55), else run-time
 * error R6001's message ("null pointer assignment") and 1. */
LIFTED_FAR(crt_null_check) /* int (void) */
{
    uint8_t sum = 0, last = 0;
    for (uint16_t at = 0; at < 0x42; at++) {
        last = data_byte(at);
        sum ^= last;
    }
    cpu.df = 0;
    CX = 0;
    if (!(sum ^ 0x55)) {
        AX = last;
        return;
    }
    call_far_function(crt_runtime_error_banner, 0);
    call_far_function_popping(crt_runtime_message_write, 1, NULL_POINTER_ASSIGNMENT);
    AX = 1;
}

/* The vectors the library took put back: the floating-point emulator's (if any) told, the divide
 * error's, and another one if recorded. */
LIFTED_NEAR(crt_restore_vectors) /* void (void) */
{
    if (data_word((uint16_t)(START_FLOAT_HOOK + 2))) {
        BX = 2;
        PUSH(CRT_SEGMENT);
        PUSH(0x039d);
        cpu_call_far(data_word((uint16_t)(START_FLOAT_HOOK + 2)), data_word(START_FLOAT_HOOK));
    }
    uint16_t ds = DS;
    DX = data_word(CRT_SAVED_INT0);
    DS = data_word((uint16_t)(CRT_SAVED_INT0 + 2));
    AX = 0x2500;
    cpu_int(0x21);
    DS = ds;
    if (data_byte(START_OTHER_VECTOR)) {
        AL = data_byte((uint16_t)(START_OTHER_VECTOR + 1));
        DX = data_word((uint16_t)(START_OTHER_VECTOR + 2));
        DS = data_word((uint16_t)(START_OTHER_VECTOR + 4));
        AH = 0x25;
        cpu_int(0x21);
        DS = ds;
    }
    return_nothing();
}

/* The four entries of the exit (0d1d:032e), with their flags in CX: CL set, the tables of atexit
 * and of the library (and the exit hook) skipped; CH set, back to the caller instead of DOS's
 * exit. The status is the argument at BP + 6; a null pointer write (crt_null_check) makes a
 * status of 0 into 255. */
static void exit_common(uint16_t flags)
{
    PUSH(flags);
    if (!(flags & 0xff)) {
        call_table(START_ATEXIT_TABLE, START_ATEXIT_TABLE);
        call_table(START_EXIT_TABLE, START_EXIT_TABLE_END);
        if (data_word(START_HOOK_SIGNATURE) == 0xd6d6)
            call_library_near(data_word(START_EXIT_HOOK), 0x0351);
    }
    call_table(START_LAST_TABLE, START_LAST_TABLE);
    call_table(START_LAST_TABLE, START_LAST_TABLE);
    if (call_far_function(crt_null_check, 0) && !(flags >> 8) && !RW(SS, (uint16_t)(BP + 6)))
        WW(SS, (uint16_t)(BP + 6), 0xff);
    call_near_function(crt_restore_vectors, 0);
    flags = POP();
    if (!(flags >> 8)) {
        AX = RW(SS, (uint16_t)(BP + 6));
        AH = 0x4c;
        cpu_int(0x21);
    }
    DI = POP();
    SI = POP();
    BP = POP();
}

/* exit: atexit's procedures, the streams flushed, and the end with the status. Not checked: the
 * program ends. */
LIFTED_FAR_UNCHECKED(crt_exit) /* void exit(int status) */
{
    PUSH(BP);
    BP = SP;
    CX = 0;
    exit_common(CX);
}

/* _exit: the end with the status, without atexit's procedures or the flushing. Not checked. */
LIFTED_FAR_UNCHECKED(crt_exit_quick) /* void _exit(int status) */
{
    PUSH(BP);
    BP = SP;
    CX = 1;
    exit_common(CX);
}

/* _cexit: what exit does but the end: back to the caller. Nothing in the program calls it. */
LIFTED_FAR(crt_cexit) /* void _cexit(void) */
{
    PUSH(BP);
    BP = SP;
    PUSH(SI);
    PUSH(DI);
    CX = 0x100;
    exit_common(CX);
    return_nothing();
}

/* _c_exit: what _exit does but the end. Nothing in the program calls it. */
LIFTED_FAR(crt_cexit_quick) /* void _c_exit(void) */
{
    PUSH(BP);
    BP = SP;
    PUSH(SI);
    PUSH(DI);
    CX = 0x101;
    exit_common(CX);
    return_nothing();
}

/* ---- the start ---- */

/* _setenvp: environ, a null-terminated array of copies of the environment's strings (but for
 * _C_FILE_INFO, copied without a pointer to it), both from the heap (crt_malloc_or_exit, run-time
 * error R6009 if there is no room). */
LIFTED_FAR(crt_setenvp) /* void (void) */
{
    uint16_t ds = DS;
    uint16_t env = RW(data_word(START_PSP), 0x2c);
    uint16_t count = 0, bytes = 0;
    if (env && RB(env, 0)) {
        do {
            while (RB(env, bytes++))
                ;
            count++;
        } while (RB(env, bytes++));
    }
    ES = env;
    count++;    /* (with the null pointer) */
    AX = (uint16_t)((bytes + 1) & ~1u);
    CX = NO_ROOM_FOR_ENVIRONMENT;
    call_near_function(crt_malloc_or_exit, 0);
    uint16_t strings = AX;
    AX = (uint16_t)(count * 2);
    call_near_function(crt_malloc_or_exit, 0);
    uint16_t array = AX;
    set_data_word(CRT_ENVIRON, array);
    uint16_t from = 0, to = strings, slot = array;
    for (uint16_t left = (uint16_t)(count - 1); left; left--) {
        int file_info = 1;
        for (int i = 0; i < 12 && file_info; i++)
            file_info = RB(env, (uint16_t)(from + i)) == RB(ds, (uint16_t)(START_FILE_INFO_NAME + i));
        if (!file_info) {
            WW(ds, slot, to);
            slot = (uint16_t)(slot + 2);
        }
        uint8_t c;
        do {
            c = RB(env, from++);
            WB(ds, to++, c);
        } while (c);
    }
    WW(ds, slot, 0);
    SI = from;
    DI = to;
    ES = ds;
    DS = ds;
    return_nothing();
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

/* The arguments themselves, written from *to in the data segment, their pointers from `slot`
 * (as _setargv splits them: blanks between, quotes grouping, 2n backslashes and a quote giving n
 * backslashes and a quote's effect, 2n + 1 giving n and a quote). The next slot; *to and *at are
 * left where the original leaves DI and SI. */
static uint16_t write_arguments(uint16_t psp, uint16_t *to_at, uint16_t slot, uint16_t *at_at)
{
    uint16_t at = 0x81, to = *to_at;
    for (;;) {
        uint8_t c;
        while (blank(c = RB(psp, at++)))
            ;
        if (line_end(c))
            break;
        set_data_word(slot, to);
        slot = (uint16_t)(slot + 2);
        at--;
        int quoted = 0, ended = 0;
        for (;;) {
            c = RB(psp, at++);
            if (!quoted && blank(c))
                break;
            if (line_end(c)) {
                ended = 1;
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
        if (ended)
            break;
    }
    *to_at = to;
    *at_at = at;
    return slot;
}

#ifdef RECOL_INDEPENDENT
#define SETARGV_CHECKED 0
#else
#define SETARGV_CHECKED 1
#endif
/* _setargv: argc and argv, the strings and the array below the stack's top: argv[0] the program's
 * path (after the environment, DOS 3 and later), then the command line's arguments. The original
 * pops its return address (into START_ARGV_RETURN), moves the stack pointer down and jumps back. */
LIFTED_FAR_CHECKED_WHEN(crt_setargv, SETARGV_CHECKED) /* void (void) */
{
    set_data_word(START_ARGV_RETURN, RW(SS, SP));
    set_data_word((uint16_t)(START_ARGV_RETURN + 2), RW(SS, (uint16_t)(SP + 2)));
    uint16_t top = (uint16_t)(SP + 4);
    SP = top;   /* (popped: DOS's call below uses the stack from there, as the original's does) */
    AH = 0x30;
    cpu_int(0x21);
    set_data_word(START_DOS_VERSION, AX);
    uint16_t psp = data_word(START_PSP), path_bytes = 1;
    if (AL != 2) {
        uint16_t env = RW(psp, 0x2c), at = 0;
        set_data_word((uint16_t)(START_PROGRAM_PATH + 2), env);
        do {
            while (RB(env, at++))
                ;
        } while (RB(env, at++));
        at = (uint16_t)(at + 2);    /* (the strings' count) */
        set_data_word(START_PROGRAM_PATH, at);
        path_bytes = 1;
        while (RB(env, (uint16_t)(at + path_bytes - 1)))
            path_bytes++;
    }
    uint16_t argc;
    uint16_t chars = (uint16_t)(path_bytes + count_arguments(psp, &argc));
    PUSH(SS);   /* (the original's push ss / pop ds, where its return address was) */
    DS = POP();
    set_data_word(START_ARGC, argc);
    uint16_t array_bytes = (uint16_t)((argc + 1) * 2);
    uint16_t size = (uint16_t)((chars + argc + array_bytes + 1) & ~1u);
    uint16_t argv = (uint16_t)(top - size);
    SP = argv;
    set_data_word(START_ARGV, argv);
    PUSH(SS);   /* (push ss / pop es) */
    ES = POP();
    uint16_t to = (uint16_t)(argv + array_bytes), slot = argv;
    set_data_word(slot, to);
    slot = (uint16_t)(slot + 2);
    uint16_t path_segment = data_word((uint16_t)(START_PROGRAM_PATH + 2));
    uint16_t from = data_word(START_PROGRAM_PATH);
    uint8_t c;
    do {
        c = RB(path_segment, from++);
        set_data_byte(to++, c);
    } while (c);
    uint16_t at;
    slot = write_arguments(psp, &to, slot, &at);
    PUSH(SS);   /* (push ss / pop ds) */
    DS = POP();
    set_data_word(slot, 0);
    SI = at;
    DI = to;
    SP = (uint16_t)(argv - 4);  /* (the macro's return adds the 4 bytes the original popped) */
    return_nothing();
}

/* _cinit: the divide error's vector kept and pointed at the library's handler (R6003, 0d1d:0213:
 * crt_divide_error_handler); the floating-point emulator started if there is one (run-time error
 * R6002 if it fails); _C_FILE_INFO's handle flags taken; the first five handles' device flags asked
 * of DOS; the initialisers' tables run. */
LIFTED_FAR(crt_cinit) /* void (void) */
{
    AX = 0x3500;
    cpu_int(0x21);
    set_data_word(CRT_SAVED_INT0, BX);
    set_data_word((uint16_t)(CRT_SAVED_INT0 + 2), ES);
    uint16_t ds = DS;
    DS = CRT_SEGMENT;
    AX = 0x2500;
    DX = 0x0213;
    cpu_int(0x21);
    DS = SS;
    if (data_word((uint16_t)(START_FLOAT_HOOK + 2))) {
        SI = RW(data_word(START_PSP), 0x2c);
        AX = data_word(START_FLOAT_INIT);
        DX = data_word((uint16_t)(START_FLOAT_INIT + 2));
        DS = DX;
        BX = 0;
        PUSH(CRT_SEGMENT);
        PUSH(0x027d);
        cpu_call_far(RW(SS, (uint16_t)(START_FLOAT_HOOK + 2)), RW(SS, START_FLOAT_HOOK));
        if (CF()) {
            DS = SS;
            AX = FLOAT_NOT_LOADED;
            crt_fatal_error();
            return;
        }
        AX = RW(SS, START_FLOAT_INIT_2);
        DX = RW(SS, (uint16_t)(START_FLOAT_INIT_2 + 2));
        DS = DX;
        BX = 3;
        PUSH(CRT_SEGMENT);
        PUSH(0x0293);
        cpu_call_far(RW(SS, (uint16_t)(START_FLOAT_HOOK + 2)), RW(SS, START_FLOAT_HOOK));
        DS = SS;
    }
    (void)ds;
    uint16_t env = RW(data_word(START_PSP), 0x2c);
    if (env) {
        uint16_t at = 0;
        while (RB(env, at)) {
            int compared = 0, equal = 1;
            while (compared < 13 && equal) {
                equal = RB(env, (uint16_t)(at + compared)) == data_byte((uint16_t)(START_FILE_INFO_NAME + compared));
                compared++;
            }
            at = (uint16_t)(at + compared);
            if (equal) {
                uint16_t flags = CRT_HANDLE_FLAGS;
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
        uint16_t flags = (uint16_t)(CRT_HANDLE_FLAGS + handle);
        set_data_byte(flags, data_byte(flags) & 0xbf);
        AX = 0x4400;
        BX = (uint16_t)handle;
        cpu_int(0x21);
        if (!CF() && (DL & 0x80))
            set_data_byte(flags, data_byte(flags) | 0x40);
    }
    call_table(START_INIT_TABLE, START_INIT_TABLE);
    call_table(START_INIT_TABLE, START_INIT_TABLE);
    return_nothing();
}

/* The stack in the data segment (at most 64 KB), the program's memory block cut to the data
 * segment's end, the near heap above the stack, the data segment's zeros (_astart's part). */
static void start_memory(void)
{
    uint16_t psp = DS;
    uint16_t paragraphs = (uint16_t)(RW(psp, 2) - DATA_SEGMENT);
    if (paragraphs >= START_MAX_PARAGRAPHS)
        paragraphs = START_MAX_PARAGRAPHS;
    cpu.iflag = 0;
    SS = DATA_SEGMENT;
    uint32_t top = (uint32_t)SP + START_STACK_FROM_ENTRY;
    cpu.iflag = 1;
    if (top > 0xffff) {     /* (the stack does not fit: R6000; never, VICEROY.EXE's is fixed) */
        DS = SS;
        call_far_function(crt_runtime_error_banner, 0);
        call_far_function_popping(crt_runtime_message_write, 1, STACK_OVERFLOW);
        AX = 0x4cff;
        cpu_int(0x21);
        return;
    }
    SP = (uint16_t)top;
    WW(SS, START_DATA_SIZE, (uint16_t)((uint16_t)(paragraphs << 4) - 1));
    WW(SS, START_NEAR_HEAP, SS);
    SP &= 0xfffe;
    WW(SS, START_NEAR_HEAP + 4, SP);
    PUSH(0xfffe);           /* the heap's end mark */
    WW(SS, START_NEAR_HEAP + 10, SP);
    PUSH(0x0001);           /* its first block: free, empty */
    WW(SS, START_NEAR_HEAP + 6, SP);
    WW(SS, START_NEAR_HEAP + 8, SP);
    WW(SS, START_TOP_OF_STACK, SP);
    uint16_t end = (uint16_t)(paragraphs + DATA_SEGMENT);
    WW(psp, 2, end);
    ES = psp;
    BX = (uint16_t)(end - psp);
    AH = 0x4a;
    cpu_int(0x21);
    WW(SS, START_PSP, psp);
    ES = SS;
    cpu.df = 0;
    for (uint16_t at = START_BSS; at < START_BSS_END; at++)
        WB(ES, at, 0);
    DI = START_BSS_END;
    CX = 0;
    AX = 0;
    DS = SS;
}

/* _astart, the program's entry: DOS 2 or later (DOS 1 ends it at once), the memory, the init hook
 * (if set), the environment, the arguments, the library; then main(argc, argv, envp) and exit with
 * what it returns. Not checked: it never returns. */
LIFTED_FAR_UNCHECKED(crt_start) /* the program's entry */
{
    AH = 0x30;
    cpu_int(0x21);
    if (AL < 2) {
        machine_exit(0);    /* (the original returns to the PSP's int 20h) */
        return;
    }
    start_memory();
    if (data_word(START_INIT_HOOK))
        call_library_near(data_word(START_INIT_HOOK), 0x01e9);
    PUSH(CRT_SEGMENT);
    PUSH(0x01ee);
    CALL(CRT_SEGMENT, 0x01ee, crt_setenvp());
    PUSH(CRT_SEGMENT);
    PUSH(0x01f3);
    CALL(CRT_SEGMENT, 0x01f3, crt_setargv());
    BP = 0;
    PUSH(CRT_SEGMENT);
    PUSH(0x01fa);
    CALL(CRT_SEGMENT, 0x01fa, crt_cinit());
    DS = SS;
    PUSH(data_word(CRT_ENVIRON));
    PUSH(data_word(START_ARGV));
    PUSH(data_word(START_ARGC));
    PUSH(CRT_SEGMENT);
    PUSH(0x020d);
    CALL(CRT_SEGMENT, 0x020d, program_main());
    PUSH(AX);
    PUSH(CRT_SEGMENT);
    PUSH(0x0212);
    CALL(CRT_SEGMENT, 0x0212, crt_exit());
}
