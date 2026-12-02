/* Files in the resident code (segments 0c11, 0c32, 0c3c, 0ced, 1198): far blocks read through a
 * FILE (its buffer first, then DOS directly, or through fread in pieces of 256 bytes), whether a
 * game file can be opened (DOS's critical error handler replaced meanwhile), strings read and
 * written NUL-terminated, rectangles of a surface kept in temporary files ($MPOP.$0 to 9), lines
 * written to the console. */
#include "frame.h"
#include "hd.h"

enum {
    FILE_READ_THROUGH_FREAD = 0x2624,   /* word: file_read_far_block reads through crt_fread */
    TEMP_FILE_SLOT = 0x263c,            /* byte: the last slot tried (0 to 9) */
    TEMP_FILE_SLOTS_USED = 0x263e,      /* bytes[10]: the slots in use */
    TEMP_FILE_WRITE_MODE = 0x2630,      /* "wb" */
    TEMP_FILE_READ_MODE = 0x2648,       /* "rb" */
    CRITICAL_ERROR_SEGMENT = 0x0c32,    /* game_file_test_open's segment: the previous int 24h vector
                                           kept at its offset 6, its own handler at 0xc */
    CRITICAL_ERROR_HANDLER = 0x000c,
    FILE_PTR = 0, FILE_COUNT = 2, FILE_FLAGS = 6, FILE_HANDLE = 7,     /* a FILE's fields */
};

static void set_frame_long(uint16_t offset, uint32_t value)
{
    set_local_word(offset, (uint16_t)value);
    set_local_word((uint16_t)(offset - 2), (uint16_t)(value >> 16));
}

/* The far destination (arguments 2, 3) moved on by `count` bytes: past 64K, to the next 64K
 * (its segment + 0x1000). */
static void destination_advance(uint16_t count)
{
    uint16_t offset = frame_arg(2);
    uint16_t carry = (uint16_t)(offset + count) < offset;
    WW(SS, (uint16_t)(BP + 0xa), (uint16_t)(offset + count));
    WW(SS, (uint16_t)(BP + 0xc), (uint16_t)(frame_arg(3) + (carry << 12)));
}

/* `count` items of `size` bytes into far memory from the FILE: what its buffer holds, then
 * (FILE_READ_THROUGH_FREAD clear) DOS reads of up to 0xf000 bytes, the FILE left unbuffered once
 * empty; or crt_fread in pieces of 256 bytes through the stack. The items read: 1 if the bytes
 * read are `size`, else bytes / size. */
static void read_far_block_body(void)
{
    enum { SIZE = 0x114, STREAM = 0x110, BUFFER = 0x10e, GOT = 0xe, READ = 0xc, DONE = 8, TOTAL = 4 };
    DI = BX;
    set_frame_long(READ, 0);
    set_frame_long(DONE, 0);
    AX = local_word(SIZE);
    if (!(DX | AX)) {
        AX = 0;
        return_long(0);
        return;
    }
    if (frame_arg(0) == 1 && frame_arg(1) == 0)
        AX = local_word(SIZE);
    else
        call_far_function_popping(crt_long_multiply, 4, frame_arg(0), frame_arg(1), local_word(SIZE), DX);
    set_local_word(TOTAL, AX);
    set_local_word(TOTAL - 2, DX);
    int32_t total = (int32_t)local_long(TOTAL);
    if (!data_word(FILE_READ_THROUGH_FREAD)) {
        if ((int16_t)data_word((uint16_t)(DI + FILE_COUNT)) > 0) {
            int32_t buffered = (int16_t)data_word((uint16_t)(DI + FILE_COUNT));
            SI = (uint16_t)(buffered > total ? (uint16_t)total : (uint16_t)buffered);
            call_far_function(crt_far_memcpy, 5, frame_arg(2), frame_arg(3), data_word((uint16_t)(DI + FILE_PTR)), DS,
                              SI);
            set_data_word((uint16_t)(DI + FILE_PTR), (uint16_t)(data_word((uint16_t)(DI + FILE_PTR)) + SI));
            set_data_word((uint16_t)(DI + FILE_COUNT), (uint16_t)(data_word((uint16_t)(DI + FILE_COUNT)) - SI));
            CX = 0;
            set_frame_long(READ, SI);
            set_frame_long(DONE, SI);
            destination_advance(SI);
        }
        if (data_word((uint16_t)(DI + FILE_COUNT)) == 0 && !(data_byte((uint16_t)(DI + FILE_FLAGS)) & 4))
            call_far_function(crt_setbuf, 2, DI, 0);
        while ((int32_t)local_long(DONE) < total) {
            set_local_word(STREAM, DI);
            int32_t left = total - (int32_t)local_long(READ);
            SI = left < 0 ? (uint16_t)left : left > 0xf000 ? 0xf000 : (uint16_t)left;
            uint16_t handle = (uint16_t)(int8_t)data_byte((uint16_t)(DI + FILE_HANDLE));
            if (call_far_function(crt_dos_read, 5, handle, frame_arg(2), frame_arg(3), SI, local_address(GOT)))
                break;
            uint16_t got = local_word(GOT);
            set_frame_long(READ, local_long(READ) + got);
            destination_advance(got);
            set_frame_long(DONE, local_long(DONE) + SI);
        }
    } else if (total > 0) {
        do {
            set_local_word(STREAM, DI);
            int32_t left = total - (int32_t)local_long(READ);
            SI = left < 0 ? (uint16_t)left : left > 0x100 ? 0x100 : (uint16_t)left;
            if (!call_far_function(crt_fread, 4, local_address(BUFFER), SI, 1, DI))
                break;
            call_far_function(crt_far_memcpy, 5, frame_arg(2), frame_arg(3), local_address(BUFFER), SS, SI);
            set_frame_long(READ, local_long(READ) + SI);
            destination_advance(SI);
            set_frame_long(DONE, local_long(DONE) + SI);
        } while ((int32_t)local_long(DONE) < total);
    }
    if (local_long(READ) == local_long(SIZE)) {
        return_long(1);
        return;
    }
    call_far_function_popping(crt_long_divide, 4, local_word(READ), local_word(READ - 2), local_word(SIZE), local_word(SIZE - 2));
    return_long(AX | (uint32_t)DX << 16);
}

LIFTED_FAR_POPPING(file_read_far_block, 8) /* long (long size in DX:AX, FILE *stream in BX, long count,
                                              void far *to) */
{
    frame_enter(0x10e);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    read_far_block_body();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* DOS's critical error handler while game_file_test_open opens the file (interrupt 24h): a drive
 * not ready (error 2, in DI's low byte) fails the call at once when DOS allows it (AH's bit 3:
 * AL 3, fail); anything else goes to the handler before (kept at offset 6). */
LIFTED_INTERRUPT(critical_error_handler) /* interrupt 24h: AH the allowed answers, DI the error */
{
    if ((DI & 0xff) == 2 && (AH & 8)) {
        AL = 3;
        RET_IRET();
        return;
    }
    /* jmp far cs:[6]: the iret frame stays for the previous handler */
    cpu_call_far(RW(CRITICAL_ERROR_SEGMENT, 8), RW(CRITICAL_ERROR_SEGMENT, 6));
}

/* Whether the game file (game_file_path) can be opened: -1 or 0. DOS's critical error handler is
 * the game's meanwhile (a missing disk fails at once). */
LIFTED_FAR(game_file_test_open) /* int (char *name) */
{
    enum { NAME = 0x53, PATH = 0xa4, RESULT = 2 };
    frame_enter(PATH);
    AX = DS;
    ES = AX;
    uint16_t from = frame_arg(0), to = local_address(NAME);
    CX = 0x4f;
    uint8_t byte;
    do {
        byte = data_byte(from++);
        WB(ES, to++, byte);
        CX--;
    } while (byte && CX);
    AX = (uint16_t)((AX & 0xff00) | byte);
    BX = local_address(NAME);
    CX = local_address(PATH);
    call_far_function(game_file_path, 4, CX, DS, BX, DS);
    AX = 0x3524;
    cpu_int(0x21);
    AX = ES;
    WW(CRITICAL_ERROR_SEGMENT, 6, BX);
    WW(CRITICAL_ERROR_SEGMENT, 8, AX);
    PUSH(DS);
    DS = CRITICAL_ERROR_SEGMENT;
    DX = CRITICAL_ERROR_HANDLER;
    AX = 0x2524;
    cpu_int(0x21);
    DS = POP();
    BX = local_address(PATH);
    DX = BX;
    AX = 0x3d00;
    cpu_int(0x21);
    if (!CF()) {
        BX = AX;
        AH = 0x3e;
        cpu_int(0x21);
        set_local_word(RESULT, 0xffff);
    } else
        set_local_word(RESULT, 0);
    PUSH(DS);
    DX = RW(CRITICAL_ERROR_SEGMENT, 6);
    AX = RW(CRITICAL_ERROR_SEGMENT, 8);
    DS = AX;
    AX = 0x2524;
    cpu_int(0x21);
    DS = POP();
    AX = local_word(RESULT);
    frame_leave();
}

/* A NUL-terminated string (79 characters at most) read into the buffer, and one more character
 * skipped; the buffer. */
LIFTED_FAR(file_read_string) /* char *(FILE *stream in AX, char *buffer in BX) */
{
    enum { CURSOR = 2, BUFFER = 8 };
    frame_enter(6);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    set_local_word(CURSOR, BX);
    SI = 0;
    DI = AX;
    while ((int16_t)SI < 0x4f) {
        CX = call_far_function(crt_getc, 1, DI);
        BX = local_word(CURSOR);
        set_local_word(CURSOR, BX + 1);
        set_data_byte(BX, AL);
        SI++;
        if (!CX)
            break;
    }
    call_far_function(crt_getc, 1, DI);
    AX = local_word(BUFFER);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The string written with its NUL, then a ^Z. */
LIFTED_FAR(file_write_string) /* void (FILE *stream in AX, char *string in BX) */
{
    frame_enter(6);
    PUSH(DI);
    PUSH(SI);
    SI = BX;
    DI = AX;
    do {
        AX = (uint16_t)(int8_t)data_byte(SI++);
        set_local_word(6, AX);
        call_far_function(crt_putc, 2, AX, DI);
    } while (local_word(6));
    call_far_function(crt_putc, 2, 0x1a, DI);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The temporary file's name for a slot: "$MPOP.$" and the digit, on the stack. */
static void temp_file_name(uint16_t name, uint16_t slot)
{
    call_far_function(crt_strcpy, 2, local_address(name), TEMP_FILE_NAME);
    AX = slot;
    DX = 1;
    call_far_function_popping(text_append_zero_padded_number, 2, local_address(name), SS);
}

/* `rows` rows of `bytes` bytes of the surface from (x, y) written to a free temporary file: its
 * slot (0 to 9), or -1 (none free, or not written). */
static void write_temp_file_body(void)
{
    enum { NAME = 0x2c, Y = 0x2e, X = 0x30, SURFACE = 0x32, RESULT = 4, STREAM = 2 };
    set_local_word(RESULT, 0xffff);
    set_local_word(STREAM, 0);
    SI = 0;
    DI = 0;
    do {
        AX = (uint16_t)(data_byte(TEMP_FILE_SLOT) + 1);
        CX = 10;
        DX = (uint16_t)(AX % 10);
        AX = (uint16_t)(AX / 10);
        set_data_byte(TEMP_FILE_SLOT, DL);
        temp_file_name(NAME, data_byte(TEMP_FILE_SLOT));
        BX = data_byte(TEMP_FILE_SLOT);
        if (data_byte((uint16_t)(TEMP_FILE_SLOTS_USED + BX)) == BH)
            SI = 0xffff;
        else {
            DI++;
            if ((int16_t)DI > 10) {
                DI = local_word(STREAM);
                goto close;
            }
        }
    } while (!SI);
    BX = data_byte(TEMP_FILE_SLOT);
    set_data_byte((uint16_t)(TEMP_FILE_SLOTS_USED + BX), 0xff);
    DI = call_far_function(crt_fopen, 2, local_address(NAME), TEMP_FILE_WRITE_MODE);
    if (!DI)
        goto close;
    for (SI = 0; (int16_t)frame_arg(0) > (int16_t)SI; SI++) {
        set_local_word(STREAM, DI);
        DX = (uint16_t)(local_word(Y) + SI);
        BX = local_word(SURFACE);
        AX = local_word(X);
        call_far_function(surface_pixel_address, 0);
        uint16_t offset = AX, segment = DX;
        /* (the HD layer keeps the rows' shadows meanwhile) */
        hd_stash(data_byte(TEMP_FILE_SLOT), SI, (int16_t)frame_arg(0), &mem[LIN(segment, offset)],
                 (int16_t)frame_arg(1));
        AX = frame_arg(1);
        DX = (int16_t)AX < 0 ? 0xffff : 0;
        BX = DI;
        call_far_function_popping(file_write_far_block, 4, 1, 0, offset, segment);
        if (!(DX | AX))
            goto close;
    }
    set_local_word(RESULT, data_byte(TEMP_FILE_SLOT));
close:
    if (DI)
        call_far_function(crt_fclose, 1, DI);
    AX = local_word(RESULT);
}

LIFTED_FAR_POPPING(surface_area_write_temp_file, 4) /* int (int x in AX, int y in DX, Surface *surface in BX,
                                                       int rows, int bytes) */
{
    frame_enter(0x2c);
    PUSH(DX);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    write_temp_file_body();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The temporary file of a slot read back into `rows` rows of `bytes` bytes of the surface from
 * (x, y); unless `keep`, the slot freed and the file removed. */
static void read_temp_file_body(void)
{
    enum { NAME = 0x2a, KEEP = 0x2c, SLOT = 0x2e, SURFACE = 0x30, STREAM = 2 };
    temp_file_name(NAME, local_word(SLOT));
    DI = call_far_function(crt_fopen, 2, local_address(NAME), TEMP_FILE_READ_MODE);
    if (!DI)
        return;
    for (SI = 0; (int16_t)frame_arg(0) > (int16_t)SI; SI++) {
        set_local_word(STREAM, DI);
        DX = (uint16_t)(frame_arg(2) + SI);
        BX = local_word(SURFACE);
        AX = frame_arg(3);
        call_far_function(surface_pixel_address, 0);
        uint16_t offset = AX, segment = DX;
        AX = frame_arg(1);
        DX = (int16_t)AX < 0 ? 0xffff : 0;
        BX = DI;
        call_far_function_popping(file_read_far_block, 4, 1, 0, offset, segment);
        if (!(DX | AX))
            break;
        hd_unstash(local_word(SLOT), SI, &mem[LIN(segment, offset)], (int16_t)frame_arg(1));
    }
    call_far_function(crt_fclose, 1, DI);
    if (!local_word(KEEP)) {
        BX = local_word(SLOT);
        set_data_byte((uint16_t)(TEMP_FILE_SLOTS_USED + BX), 0);
        call_far_function(crt_remove, 1, local_address(NAME));
    }
}

LIFTED_FAR_POPPING(surface_area_read_temp_file, 8) /* void (int slot in AX, int keep in DX, Surface *surface in
                                                      BX, int rows, int bytes, int y, int x) */
{
    frame_enter(0x2a);
    PUSH(DX);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    read_temp_file_body();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The string written to the console (standard output), with a new line if asked. */
LIFTED_FAR_POPPING(console_write_line, 4) /* void (int new_line in AX, char far *text) */
{
    frame_enter(2);
    PUSH(AX);
    uint16_t length = call_far_function(crt_far_strlen, 2, frame_arg(0), frame_arg(1));
    set_local_word(2, length);
    PUSH(DS);
    CX = local_word(2);
    BX = 1;
    DX = frame_arg(0);
    DS = frame_arg(1);
    AH = 0x40;
    cpu_int(0x21);
    DS = POP();
    AX = local_word(4);
    if (AX) {
        DL = '\n';
        AH = 2;
        cpu_int(0x21);
        DL = '\r';
        AH = 2;
        cpu_int(0x21);
    }
    frame_leave();
}
