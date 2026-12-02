/* execv and its spawning code from the Microsoft C run-time library (segment 0d1d), which
 * program_chain uses to run OPENING.EXE or CLOSING.EXE in this program's place: the PATH searched,
 * the extensions tried (.com, .exe, .bat), the file's header read, the command tail and the
 * environment block built, and DOS's exec (_doexec): every block of memory given back, a loader
 * copied to the top of memory (the library's own bytes, from its code segment) with the stack
 * moved there, DOS's "load overlay" (int 21h 4B03h) over this program, and the new program
 * started. The emulated DOS loads no other program: the exec fails, the library's message is
 * printed and the program ends with 255, as the original ends in reCol.
 *
 * execv's spawning never returns when the exec happens (the program is gone), and it does not
 * come back at all here, so all but crt_spawn_build_blocks are not checked. */
#include "frame.h"
#include "dos/machine.h"

enum {
    CRT_SEGMENT = LOAD_SEG + 0x0D1D,
    SPAWN_DOS_ERRNO = 0x27b7,               /* word: _doserrno */
    SPAWN_PSP = 0x27b2,                     /* word: _psp */
    SPAWN_DOS_VERSION = 0x27b4,             /* word: _osversion (AL the major version, AH the minor) */
    SPAWN_HANDLE_COUNT = 0x27b9,            /* word: _nfile */
    SPAWN_FILE_INFO_NAME = 0x2790,          /* "_C_FILE_INFO=" */
    SPAWN_BLOCK_SIZE = 0x2ab8,              /* word: _amblksiz */
    SPAWN_PATH_NAME = 0x2aba,               /* "PATH" */
    SPAWN_BACKSLASH = 0x2abf,               /* "\\" */
    SPAWN_COMSPEC_NAME = 0x2ae2,            /* "COMSPEC" */
    SPAWN_EXTENSIONS = 0x2afa,              /* words: ".bat", ".exe", ".com" */
    SPAWN_COMMAND_SWITCH = 0x2b02,          /* "/c " */
    SPAWN_FREE_BLOCK = 0x2b08,              /* word: the last free block before this program's end */
    SPAWN_MESSAGES = 0x2b0a,                /* word: the exec's messages (run-time error 5's text, and
                                               the two after it), +2 their length */
    SPAWN_LOADER = 0x2b0e,                  /* far pointer: the loader's copy (offset 0) */
    SPAWN_PASS_FILE_INFO = 0x2b12,          /* word: the handles' flags passed in _C_FILE_INFO */
    SPAWN_BREAK_VECTOR = 0x2adc,            /* the int 23h vector to put back (segment, offset) */
    SPAWN_EXEC_ERROR_TEXT = 5,              /* run-time error 5: the exec's messages */
    LOADER_EXE = 0x31bf, LOADER_EXE_SIZE = 0x5c,    /* the loaders in the library's code */
    LOADER_COM = 0x321b, LOADER_COM_SIZE = 0x6f,
    ENOENT = 2, ENOEXEC = 8, E2BIG = 7, ENOMEM = 0xc,
};

static uint16_t spawn_errno(void) { return data_word(CRT_ERRNO); }
static void spawn_fail(uint16_t error, uint16_t dos_error)
{
    set_data_word(CRT_ERRNO, error);
    set_data_word(SPAWN_DOS_ERRNO, dos_error);
}

/* The original's frame with _chkstk's check of `locals` bytes (called from `back`). */
static void enter_checked(uint16_t locals, uint16_t back)
{
    PUSH(BP);
    BP = SP;
    AX = locals;
    PUSH(CRT_SEGMENT);
    PUSH(back);
    crt_chkstk();
}

static int is_slash(uint8_t c) { return c == '\\' || c == '/'; }
/* strcpy(to, from), then the end of what it copied (strchr(to, 0)), as the original chains them. */
static uint16_t copy_to_end(uint16_t to, uint16_t from)
{
    return CALLF(crt_strchr, CALLF(crt_strcpy, to, from), 0);
}

/* execv(path, argv): spawned with the environment. -1 if it fails. */
LIFTED_FAR_UNCHECKED(crt_execv) /* int execv(const char *path, char **argv) */
{
    enter_checked(0, 0x0e36);
    AX = CALLF(crt_spawn_search_path, frame_arg(0), frame_arg(1), data_word(CRT_ENVIRON));
    frame_leave();
}

/* The file spawned as named, or, when it is not found and its name has no directory or drive, in
 * each directory of PATH in turn (a \\ added if needed; a network path's tried too). -1 if
 * it fails. */
LIFTED_FAR_UNCHECKED(crt_spawn_search_path) /* int (char *path, char **argv, char **envp) */
{
    enum { BUFFER = 4, LAST = 2, LENGTH = 6, BUFFER_SIZE = 0x104 };
    frame_enter(6);
    PUSH(DI);
    PUSH(SI);
    uint16_t path = frame_arg(0), argv = frame_arg(1), envp = frame_arg(2);
    set_local_word(BUFFER, 0);
    CALLF(crt_spawn_try_extensions, path, argv, envp);
    if (spawn_errno() == ENOENT && !CALLF(crt_strchr, path, '\\') && !CALLF(crt_strchr, path, '/') &&
        !(data_byte(path) && data_byte((uint16_t)(path + 1)) == ':')) {
        uint16_t from = CALLF(crt_getenv, SPAWN_PATH_NAME);
        if (from) {
            uint16_t to = CALLF(crt_nmalloc, BUFFER_SIZE);
            set_local_word(BUFFER, to);
            if (to) {
                for (;;) {
                    while (data_byte(from) && data_byte(from) != ';' && (uint16_t)(local_word(BUFFER) + 0x102) > to)
                        set_data_byte(to++, data_byte(from++));
                    set_data_byte(to, 0);
                    set_local_word(LAST, (uint16_t)(to - 1));
                    to = local_word(BUFFER);
                    if (!is_slash(data_byte(local_word(LAST))))
                        CALLF(crt_strcat, to, SPAWN_BACKSLASH);
                    set_local_word(LENGTH, CALLF(crt_strlen, to));
                    if ((uint16_t)(CALLF(crt_strlen, path) + local_word(LENGTH)) >= BUFFER_SIZE)
                        break;
                    CALLF(crt_strcat, to, path);
                    CALLF(crt_spawn_try_extensions, to, argv, envp);
                    if (spawn_errno() != ENOENT &&
                        !(is_slash(data_byte(to)) && is_slash(data_byte((uint16_t)(to + 1)))))
                        break;
                    if (!data_byte(from))
                        break;
                    set_local_word(LENGTH, from);
                    from++;
                }
            }
        }
    }
    if (local_word(BUFFER))
        CALLF(crt_nfree, local_word(BUFFER));
    AX = 0xffff;
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The file spawned with the extension of its name (after its last \\ or /); without one, the
 * first of name.com, name.exe and name.bat that exists. -1 if it fails. */
LIFTED_FAR_UNCHECKED(crt_spawn_try_extensions) /* int (char *path, char **argv, char **envp) */
{
    enum { END = 2, RESULT = 6, INDEX = 8 };
    enter_checked(8, 0x2b3d);
    PUSH(DI);
    PUSH(SI);
    uint16_t path = frame_arg(0), argv = frame_arg(1), envp = frame_arg(2);
    uint16_t name = CALLF(crt_strrchr, path, '\\');
    uint16_t slash = CALLF(crt_strrchr, path, '/');
    if (!slash) {
        if (!name)
            name = path;
    } else if (!name || slash > name) {
        name = slash;
    }
    uint16_t dot = CALLF(crt_strchr, name, '.');
    set_local_word(END, dot);
    if (dot) {
        uint16_t kind = CALLF(crt_stricmp, dot, data_word(SPAWN_EXTENSIONS));
        set_local_word(RESULT, CALLF(crt_spawn_file, path, argv, envp, kind));
        AX = local_word(RESULT);
    } else {
        uint16_t copy = CALLF(crt_nmalloc, (uint16_t)(CALLF(crt_strlen, path) + 5));
        if (!copy) {
            AX = 0xffff;
        } else {
            CALLF(crt_strcpy, copy, path);
            set_local_word(END, (uint16_t)(CALLF(crt_strlen, path) + copy));
            set_local_word(RESULT, 0xffff);
            for (set_local_word(INDEX, 2); local_int(INDEX) >= 0; set_local_word(INDEX, local_int(INDEX) - 1)) {
                CALLF(crt_strcpy, local_word(END), data_word((uint16_t)(SPAWN_EXTENSIONS + 2 * local_word(INDEX))));
                if (CALLF(crt_access, copy, 0) != 0xffff) {
                    set_local_word(RESULT, CALLF(crt_spawn_file, copy, argv, envp, local_word(INDEX)));
                    break;
                }
            }
            CALLF(crt_nfree, copy);
            AX = local_word(RESULT);
        }
    }
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The file executed: a batch file (kind 0) through COMSPEC /c; the file's header read (an EXE's
 * "MZ"), its size taken; the command tail and the environment block built; DOS's exec. -1 if it
 * fails (it does not come back otherwise). */
LIFTED_FAR_UNCHECKED(crt_spawn_file) /* int (char *path, char **argv, char **envp, int kind) */
{
    enum {
        TAIL = 0xae, ALLOCATED = 0x2e, PARAGRAPHS = 0x2c, IS_COM = 0x28, HANDLE = 0x26, PATH = 0x24,
        BLOCKS_SIZE = 0x22, ENVIRONMENT = 0x20, HEADER = 0x1e,
    };
    enter_checked(0xae, 0x29a9);
    PUSH(SI);
    uint16_t file = frame_arg(0), argv = frame_arg(1), envp = frame_arg(2), kind = frame_arg(3);
    set_local_word(IS_COM, 1);
    set_local_word(ALLOCATED, 0);
    if (!kind) {
        set_local_word(PATH, file);
        file = CALLF(crt_getenv, SPAWN_COMSPEC_NAME);
        if (!file) {
            set_data_word(CRT_ERRNO, ENOEXEC);
            goto fail;
        }
        set_local_word(BLOCKS_SIZE, CALLF(crt_spawn_build_blocks, argv, envp, local_address(ALLOCATED), local_address(ENVIRONMENT), local_address(TAIL), file,
                               local_word(PATH)));
        if (local_word(BLOCKS_SIZE) == 0xffff)
            goto fail;
    }
    set_local_word(HANDLE, CALLF(crt_sopen, file, 0x8000, 0x20));
    if (local_word(HANDLE) == 0xffff)
        goto free_fail;
    if (CALLF(crt_read, local_word(HANDLE), local_address(HEADER), 0x18) == 0xffff) {
        CALLF(crt_close, local_word(HANDLE));
        if (local_word(ALLOCATED))
            CALLF(crt_nfree, local_word(ALLOCATED));
        spawn_fail(ENOEXEC, 0xb);
        goto fail;
    }
    CALLF(crt_lseek, local_word(HANDLE), 0, 0, 2);
    int32_t size = (int32_t)((uint32_t)DX << 16 | AX);
    uint32_t paragraphs = (uint32_t)((size + 0xf) >> 4);
    set_local_word(PARAGRAPHS, (uint16_t)paragraphs);
    set_local_word(PARAGRAPHS - 2, (uint16_t)(paragraphs >> 16));
    CALLF(crt_close, local_word(HANDLE));
    if (local_word(HEADER) == 0x4d5a || local_word(HEADER) == 0x5a4d)
        set_local_word(IS_COM, local_int(IS_COM) - 1);
    if (kind) {
        set_local_word(BLOCKS_SIZE, CALLF(crt_spawn_build_blocks, argv, envp, local_address(ALLOCATED), local_address(ENVIRONMENT), local_address(TAIL), file, 0));
        if (local_word(BLOCKS_SIZE) == 0xffff)
            goto fail;
    }
    {
        /* the EXE header's fields: its pages, header paragraphs, minimum allocation, SS, SP, IP, CS */
        uint16_t load = (uint16_t)((local_word(HEADER - 4) << 5) - local_word(HEADER - 8) + local_word(HEADER - 0xa));
        uint16_t length = (uint16_t)(CALLF(crt_strlen, file) + 1);
        call_far_function(crt_dos_exec, 12, local_word(IS_COM), file, length, local_address(TAIL), local_word(ENVIRONMENT), local_word(BLOCKS_SIZE), load,
                          local_word(HEADER - 0xe), local_word(HEADER - 0x10), local_word(HEADER - 0x16), local_word(HEADER - 0x14), local_word(PARAGRAPHS));
    }
free_fail:
    if (local_word(ALLOCATED))
        CALLF(crt_nfree, local_word(ALLOCATED));
fail:
    AX = 0xffff;
    SI = POP();
    frame_leave();
}

/* The environment block (envp's strings, or environ's; then _C_FILE_INFO= with the handles' flags
 * as letters if they are passed; a 1 word and the program's name) in a block of the heap
 * (*allocated, the block itself at the next paragraph: *environment), and the command tail (its
 * length byte, " /c " and the batch file's name without its extension if there is one, the
 * arguments after argv[0] separated by spaces, a CR). The environment's size, or -1 (E2BIG, or
 * ENOMEM). */
LIFTED_FAR(crt_spawn_build_blocks) /* int (char **argv, char **envp, char **allocated, char **environment, char *tail,
                                         char *program, char *batch) */
{
    enum { HANDLES = 2, AT = 6, SIZE = 8, LENGTH = 0xa };
    frame_enter(0xc);
    PUSH(DI);
    PUSH(SI);
    uint16_t argv = frame_arg(0), allocated = frame_arg(2), environment = frame_arg(3), tail = frame_arg(4);
    uint16_t program = frame_arg(5), batch = frame_arg(6);
    uint16_t size = 0, to;
    if (!frame_arg(1))
        WW(SS, (uint16_t)(BP + 8), data_word(CRT_ENVIRON));
    uint16_t envp = frame_arg(1);
    if (envp) {
        set_local_word(AT, envp);
        while (data_word(local_word(AT)) && size <= 0x7fff) {
            uint16_t at = local_word(AT);
            set_local_word(AT, (uint16_t)(at + 2));
            size = (uint16_t)(size + CALLF(crt_strlen, data_word(at)) + 1);
        }
    }
    if (data_word(SPAWN_PASS_FILE_INFO)) {
        set_local_word(HANDLES, data_word(SPAWN_HANDLE_COUNT));
        while (local_word(HANDLES) && !data_byte((uint16_t)(CRT_HANDLE_FLAGS - 1 + local_word(HANDLES))))
            set_local_word(HANDLES, local_word(HANDLES) - 1);
    } else {
        set_local_word(HANDLES, 0);
    }
    if (local_word(HANDLES))
        size = (uint16_t)(size + (local_word(HANDLES) + 7) * 2);
    if (program)
        size = (uint16_t)(size + CALLF(crt_strlen, program) + 3);
    size++;
    set_local_word(SIZE, size);
    if (size > 0x7fff) {
        spawn_fail(E2BIG, 0xa);
        AX = 0xffff;
        goto out;
    }
    {
        uint16_t growth = data_word(SPAWN_BLOCK_SIZE);
        set_data_word(SPAWN_BLOCK_SIZE, 0x10);
        uint16_t block = CALLF(crt_nmalloc, (uint16_t)(local_word(SIZE) + 0xf));
        if (!block) {
            spawn_fail(ENOMEM, 8);
            set_data_word(SPAWN_BLOCK_SIZE, growth);
            AX = 0xffff;
            goto out;
        }
        set_data_word(SPAWN_BLOCK_SIZE, growth);
        set_data_word(allocated, block);
        to = (uint16_t)((block + 0xf) & 0xfff0);
        set_data_word(environment, to);
    }
    if (envp)
        for (set_local_word(AT, envp); data_word(local_word(AT)); set_local_word(AT, local_word(AT) + 2))
            to = (uint16_t)(copy_to_end(to, data_word(local_word(AT))) + 1);
    if (local_word(HANDLES)) {
        to = copy_to_end(to, SPAWN_FILE_INFO_NAME);
        uint16_t handle = 0;
        for (;;) {
            uint16_t left = local_word(HANDLES);
            set_local_word(HANDLES, left - 1);
            if (!left)
                break;
            uint8_t flags = data_byte((uint16_t)(CRT_HANDLE_FLAGS + handle++));
            set_data_byte(to++, (uint8_t)((((int8_t)flags >> 4) & 0xf) + 'A'));
            set_data_byte(to++, (uint8_t)((flags & 0xf) + 'A'));
        }
        set_data_byte(to++, 0);
    }
    set_data_byte(to++, 0);
    if (program) {
        set_data_byte(to++, 1);
        set_data_byte(to++, 0);
        CALLF(crt_strcpy, to, program);
    }
    uint16_t length = 0;
    to = (uint16_t)(tail + 1);
    if (batch) {
        to = copy_to_end(to, SPAWN_COMMAND_SWITCH);
        to = (uint16_t)(copy_to_end(to, batch) - 4);    /* (its extension left out) */
        length = (uint16_t)(to - tail - 1);
    }
    if (data_word(argv)) {
        if (data_word((uint16_t)(argv + 2))) {
            set_data_byte(to++, ' ');
            length++;
        }
        set_local_word(AT, (uint16_t)(argv + 2));
        while (data_word(local_word(AT))) {
            set_local_word(LENGTH, CALLF(crt_strlen, data_word(local_word(AT))));
            if ((uint16_t)(local_word(LENGTH) + length) > 0x7d) {
                spawn_fail(E2BIG, 0xa);
                CALLF(crt_nfree, data_word(allocated));
                AX = 0xffff;
                goto out;
            }
            length = (uint16_t)(length + local_word(LENGTH));
            uint16_t at = local_word(AT);
            set_local_word(AT, (uint16_t)(at + 2));
            to = copy_to_end(to, data_word(at));
            if (data_word(local_word(AT))) {
                set_data_byte(to++, ' ');
                length++;
            }
        }
    }
    set_data_byte(to, '\r');
    set_data_byte(tail, (uint8_t)length);
    AX = local_word(SIZE);
out:
    SI = POP();
    DI = POP();
    frame_leave();
}

/* ---- _doexec ---- */

/* DOS's free memory is gone: every block taken (chained by their first word, the last in *last
 * with its size), until DOS has none. */
static void take_free_blocks(uint16_t *last, uint16_t *size)
{
    for (;;) {
        BX = 1;
        AH = 0x48;
        cpu_int(0x21);
        if (CF())
            return;
        ES = AX;
        BX = 0xffff;
        do {
            AH = 0x4a;
            cpu_int(0x21);
        } while (CF());
        WW(ES, 0, *last);
        *last = ES;
        *size = BX;
    }
}

/* The blocks taken given back (from the last). */
static void give_back_blocks(uint16_t last)
{
    while (last) {
        ES = last;
        last = RW(ES, 0);
        AH = 0x49;
        cpu_int(0x21);
        if (CF())
            return;
    }
}

/* The exec's message for DOS's error (AL), from the loader's copy at stub:start, and the end. */
static void loader_failed(uint16_t stub, uint16_t start)
{
    uint16_t skip = AL == 1 ? 1 : AL == 0xa ? 2 : AL == 0xb ? 1 : 0;
    ES = stub;
    uint16_t at = start;
    for (; skip; skip--) {
        while (RB(stub, at++))
            ;
        at = (uint16_t)(at + 2);
    }
    DS = stub;
    DX = at;
    AH = 9;
    cpu_int(0x21);
    AX = 0x4cff;
    cpu_int(0x21);
}

/* _doexec: the program at `path` (an EXE with its header's fields, or a COM) loaded over this one
 * and started. Without the memory for it: ENOMEM, -1 (the original leaves SI and DI as they are
 * then). Once the memory is given back, it does not return: the loader's message and the end if
 * DOS fails to load the program. */
LIFTED_FAR_UNCHECKED(crt_dos_exec) /* int (int com, char *path, int path_size, char *tail, char *environment,
                                         int environment_size, int load_paragraphs, int ss, int sp, int cs, int ip,
                                         int file_paragraphs) */
{
    PUSH(BP);
    BP = SP;
    PUSH(SI);
    PUSH(DI);
    int com = frame_arg(0) != 0;
    uint16_t psp, available;
    for (;;) {
        BX = 0xffff;
        AH = 0x48;
        cpu_int(0x21);
        if (AL == 7)
            goto fail;
        psp = data_word(SPAWN_PSP);
        uint16_t mcb = (uint16_t)(psp - 1), free_block = 0;
        int again = 0;
        for (;;) {
            uint16_t owner = RW(mcb, 1);
            if (owner != psp && owner)
                break;
            if (!owner)
                free_block = mcb;
            uint32_t next = (uint32_t)mcb + 1 + RW(mcb, 3);
            uint8_t type = RB(mcb, 0);
            mcb = (uint16_t)next;
            if (next > 0xffff || (type != 'M' && type != 'Z')) {
                again = 1;
                break;
            }
            if (type == 'Z')
                break;
        }
        if (again)
            continue;
        available = (uint16_t)(mcb - psp);
        set_data_word(SPAWN_FREE_BLOCK, free_block);
        break;
    }
    if (data_byte(SPAWN_DOS_VERSION) <= 2) {
        if (available < 0x281)
            goto no_memory;
        available = (uint16_t)(available - 0x281);
    }
    uint16_t messages = call_far_function_popping(crt_runtime_message_text, 1, SPAWN_EXEC_ERROR_TEXT);
    set_data_word(SPAWN_MESSAGES, messages);
    uint16_t end = messages;
    for (int i = 0; i < 3; i++) {
        while (data_byte(end++))
            ;
        if (i < 2)
            end = (uint16_t)(end + 2);
    }
    uint16_t messages_size = (uint16_t)(end - messages);
    set_data_word((uint16_t)(SPAWN_MESSAGES + 2), messages_size);
    uint16_t loader_size = com ? LOADER_COM_SIZE : LOADER_EXE_SIZE;
    uint16_t loader_paragraphs =
        (uint16_t)((uint16_t)(messages_size + 0xfc + (com ? 0x13 : 0) + frame_arg(2) + 0xf) >> 4);
    uint16_t environment_paragraphs = (uint16_t)((uint16_t)(frame_arg(5) + 0xf) >> 4);
    if (available <= environment_paragraphs)
        goto no_memory;
    uint16_t room = (uint16_t)(available - environment_paragraphs);
    if (room < 2)
        goto no_memory;
    room = (uint16_t)(room - 2);
    uint32_t needed = frame_arg(6);
    if (com) {
        needed = (uint16_t)(frame_arg(11) + 1);
        if (!needed)
            goto no_memory;
    }
    needed += 0x10;
    if (needed > 0xffff || room < needed)
        goto no_memory;
    /* the free memory taken, then a block big enough for the environment and the loader */
    uint16_t last = 0, size = environment_paragraphs;
    take_free_blocks(&last, &size);
    uint16_t want = size, block = ES;
    if (data_byte(SPAWN_DOS_VERSION) == 2) {
        if (want < 0x281)
            goto give_back;
        BX = (uint16_t)(want - 0x281);
        AH = 0x4a;
        cpu_int(0x21);
        if (CF())
            goto give_back;
        want = BX;
    }
    {
        uint16_t enough = (uint16_t)(environment_paragraphs + 2);
        if (want >= enough) {
            want = (uint16_t)(want - enough);
        } else {
            int found = 0;
            if (data_word(SPAWN_FREE_BLOCK)) {
                block = (uint16_t)(data_word(SPAWN_FREE_BLOCK) + 1);
                ES = block;
                BX = 0xffff;
                AH = 0x4a;
                cpu_int(0x21);
                if (AL != 8)
                    goto give_back;
                if (BX >= enough) {
                    want = (uint16_t)(BX - enough);
                    found = 1;
                }
            }
            if (!found) {
                if (!last)
                    goto no_memory;
                for (uint16_t at = last;;) {
                    uint16_t paragraphs = RW((uint16_t)(at - 1), 3);
                    block = at;
                    if (paragraphs >= enough) {
                        want = (uint16_t)(paragraphs - enough);
                        break;
                    }
                    at = RW(at, 0);
                    if (!at)
                        goto give_back;
                }
            }
        }
        ES = block;
        BX = want;
        AH = 0x4a;
        cpu_int(0x21);
        if (CF())
            goto give_back;
    }
    BX = environment_paragraphs;
    AH = 0x48;
    cpu_int(0x21);
    if (CF())
        goto give_back;
    /* the environment copied into its block, the PSP pointed at it */
    uint16_t environment = AX;
    psp = data_word(SPAWN_PSP);
    WW(psp, 0x2c, environment);
    for (uint16_t i = 0; i < frame_arg(5); i++)
        WB(environment, i, data_byte((uint16_t)(frame_arg(4) + i)));
    if (data_word(SPAWN_BREAK_VECTOR)) {
        uint16_t ds = DS;
        DX = data_word((uint16_t)(SPAWN_BREAK_VECTOR + 2));
        DS = data_word(SPAWN_BREAK_VECTOR);
        AX = 0x2523;
        cpu_int(0x21);
        DS = ds;
    }
    call_near_function(crt_restore_vectors, 0);
    uint16_t version = data_word(SPAWN_DOS_VERSION);
    if ((uint16_t)(version << 8 | version >> 8) >= 0x31e) {
        BX = 0x14;
        AH = 0x67;
        cpu_int(0x21);
    }
    /* every other block of this program's given back */
    for (int freed = 1; freed;) {
        freed = 0;
        AH = 0x52;
        cpu_int(0x21);
        uint16_t at = RW(ES, (uint16_t)(BX - 2));
        for (;;) {
            uint16_t mcb = at;
            at++;
            if (at != psp && at != environment && RW(mcb, 1) == psp) {
                ES = at;
                AH = 0x49;
                cpu_int(0x21);
                freed = 1;
                break;
            }
            uint32_t next = (uint32_t)at + RW(mcb, 3);
            if (next > 0xffff) {
                freed = 1;
                break;
            }
            at = (uint16_t)next;
            if (RB(mcb, 0) == 'Z')
                break;
        }
    }
    /* this program's block as large as it can be: the loader at its top */
    ES = psp;
    BX = 0xffff;
    AH = 0x4a;
    cpu_int(0x21);
    AH = 0x4a;
    cpu_int(0x21);
    if (CF() || BX < loader_paragraphs) {
        DX = data_word(SPAWN_MESSAGES);
        AH = 9;
        cpu_int(0x21);
        AX = 0x4cff;
        cpu_int(0x21);
        return;
    }
    uint16_t top = (uint16_t)(psp + BX);
    WW(psp, 2, top);
    uint16_t stub = (uint16_t)(top - loader_paragraphs);
    set_data_word((uint16_t)(SPAWN_LOADER + 2), stub);
    uint16_t to = 0, from = com ? LOADER_COM : LOADER_EXE;
    for (uint16_t i = 0; i < loader_size; i++)
        WB(stub, to++, RB(CRT_SEGMENT, (uint16_t)(from + i)));
    for (uint16_t i = 0; i < messages_size; i++)
        WB(stub, to++, data_byte((uint16_t)(messages + i)));
    uint16_t registers = to;
    if (!com)
        for (int i = 7; i <= 10; i++) {
            WW(stub, to, frame_arg(i));
            to = (uint16_t)(to + 2);
        }
    uint16_t path = to;
    for (uint16_t i = 0; i < frame_arg(2); i++)
        WB(stub, to++, data_byte((uint16_t)(frame_arg(1) + i)));
    /* the PSP: the DTA, the command tail, the two FCBs from its first two names */
    uint16_t ds = DS;
    ES = psp;
    DS = psp;
    DX = 0x80;
    AH = 0x1a;
    cpu_int(0x21);
    DS = ds;
    uint16_t tail = frame_arg(3);
    for (uint16_t i = 0; i < (uint16_t)(data_byte(tail) + 2); i++)
        WB(psp, (uint16_t)(0x80 + i), data_byte((uint16_t)(tail + i)));
    for (uint16_t i = 0; i < 0x20; i++)
        WB(psp, (uint16_t)(0x5c + i), 0);
    DI = 0x5c;
    SI = (uint16_t)(tail + 1);
    AX = 0x2901;
    cpu_int(0x21);
    uint16_t fcbs = AL == 0xff ? 0xff : 0;
    DI = 0x6c;
    AX = 0x2901;
    cpu_int(0x21);
    fcbs |= (uint16_t)((AL == 0xff ? 0xff : 0) << 8);
    /* the loader's stack, and what it does (DOS's load overlay at the PSP's paragraph after) */
    BP = fcbs;
    cpu.iflag = 0;
    SS = stub;
    SP = (uint16_t)(registers + 0xa0);
    cpu.iflag = 1;
    if (!com)
        PUSH(registers);
    uint16_t load = (uint16_t)(psp + 0x10);
    WW(psp, 0x100, load);
    WW(psp, 0x102, load);
    PUSH(load);
    DS = stub;
    DX = path;
    ES = psp;
    BX = 0x100;
    AX = 0x4b03;
    cpu_int(0x21);
    if (CF()) {
        loader_failed(stub, loader_size);
        return;
    }
    /* the program started: an EXE at its CS:IP with its stack, a COM at PSP:100 */
    load = POP();
    if (!com) {
        uint16_t at = POP();
        uint16_t ss = (uint16_t)(RW(stub, at) + load), sp = RW(stub, (uint16_t)(at + 2));
        uint16_t cs = (uint16_t)(load + RW(stub, (uint16_t)(at + 4))), ip = RW(stub, (uint16_t)(at + 6));
        SS = ss;
        SP = sp;
        PUSH(cs);
        PUSH(ip);
        DS = psp;
        AX = BP;
        cpu_call_far(cs, ip);
    } else {
        uint16_t paragraphs = (uint16_t)(stub - psp);
        if (paragraphs & 0xf000)
            paragraphs = 0x1000;
        uint16_t sp = (uint16_t)((paragraphs << 4) - 2);
        SS = psp;
        SP = sp;
        WW(SS, sp, 0);
        PUSH(psp);
        PUSH(0x100);
        DS = psp;
        AX = BP;
        cpu_call_far(psp, 0x100);
    }
    machine_exit(0);
    return;
give_back:
    give_back_blocks(last);
no_memory:
    AX = 8;
fail:
    cpu_set_cf(1);
    call_near_function(crt_dos_map_error, 0);
    AX = 0xffff;
    DX = 0xffff;
    SP = BP;
    BP = POP();
}
