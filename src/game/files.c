/* Files in the resident code (segments 0c11, 0c32, 0c3c, 0ced, 1198): far blocks read through a
 * FILE (its buffer first, then DOS directly, or through fread in pieces of 256 bytes), whether a
 * game file can be opened (DOS's critical error handler replaced meanwhile), strings read and
 * written NUL-terminated, rectangles of a surface kept in temporary files ($MPOP.$0 to 9), lines
 * written to the console. */
#include "frame.h"
#include "renderer.h"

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
        c_crt_long_multiply((int32_t)((uint32_t)frame_arg(1) << 16 | frame_arg(0)),
                            (int32_t)((uint32_t)DX << 16 | local_word(SIZE)));   /* (the result in DX:AX) */
    set_local_word(TOTAL, AX);
    set_local_word(TOTAL - 2, DX);
    int32_t total = (int32_t)local_long(TOTAL);
    if (!data_word(FILE_READ_THROUGH_FREAD)) {
        if ((int16_t)data_word((uint16_t)(DI + FILE_COUNT)) > 0) {
            int32_t buffered = (int16_t)data_word((uint16_t)(DI + FILE_COUNT));
            SI = (uint16_t)(buffered > total ? (uint16_t)total : (uint16_t)buffered);
            c_crt_far_memcpy(far_pointer(frame_arg(3), frame_arg(2)), far_pointer(DS, data_word((uint16_t)(DI + FILE_PTR))), SI);
            set_data_word((uint16_t)(DI + FILE_PTR), (uint16_t)(data_word((uint16_t)(DI + FILE_PTR)) + SI));
            set_data_word((uint16_t)(DI + FILE_COUNT), (uint16_t)(data_word((uint16_t)(DI + FILE_COUNT)) - SI));
            CX = 0;
            set_frame_long(READ, SI);
            set_frame_long(DONE, SI);
            destination_advance(SI);
        }
        if (data_word((uint16_t)(DI + FILE_COUNT)) == 0 && !(data_byte((uint16_t)(DI + FILE_FLAGS)) & 4))
            c_crt_setbuf(DI, 0);
        while ((int32_t)local_long(DONE) < total) {
            set_local_word(STREAM, DI);
            int32_t left = total - (int32_t)local_long(READ);
            SI = left < 0 ? (uint16_t)left : left > 0xf000 ? 0xf000 : (uint16_t)left;
            uint16_t handle = (uint16_t)(int8_t)data_byte((uint16_t)(DI + FILE_HANDLE));
            if (c_crt_dos_read(handle, far_pointer(frame_arg(3), frame_arg(2)), SI, local_address(GOT)))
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
            if (!c_crt_fread(local_address(BUFFER), SI, 1, DI))
                break;
            c_crt_far_memcpy(far_pointer(frame_arg(3), frame_arg(2)), far_pointer(SS, local_address(BUFFER)), SI);
            set_frame_long(READ, local_long(READ) + SI);
            destination_advance(SI);
            set_frame_long(DONE, local_long(DONE) + SI);
        } while ((int32_t)local_long(DONE) < total);
    }
    if (local_long(READ) == local_long(SIZE)) {
        return_long(1);
        return;
    }
    return_long((uint32_t)c_crt_long_divide((int32_t)local_long(READ), (int32_t)local_long(SIZE)));
}

/* (The body works in the call's frame, as the original: the count and the destination read
 * there, the destination advanced in place; the size's words and the stream also in DX, AX, BX.) */
NATIVE_FAR_POPPING(AX, DX, BX) uint32_t file_read_far_block_native(uint16_t size_low, uint16_t size_high, uint16_t stream, uint32_t count, FarPointer to)
{
    frame_enter(0x10e);
    PUSH(stream);
    PUSH(size_high);
    PUSH(size_low);
    PUSH(DI);
    PUSH(SI);
    read_far_block_body();
    uint32_t items = (uint32_t)DX << 16 | AX;
    SI = POP();
    DI = POP();
    frame_leave();
    return items;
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
NATIVE_FAR uint16_t game_file_test_open_native(uint16_t name)
{
    enum { NAME = 0x53, PATH = 0xa4, RESULT = 2 };
    frame_enter(PATH);
    AX = DS;
    ES = AX;
    uint16_t from = name, to = local_address(NAME);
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
    c_game_file_path(far_pointer(DS, CX), far_pointer(DS, BX));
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
    uint16_t result = local_word(RESULT);
    frame_leave();
    return result;
}

/* A NUL-terminated string (79 characters at most) read into the buffer, and one more character
 * skipped; the buffer. */
NATIVE_FAR_REGISTERS(AX, BX) uint16_t file_read_string_native(uint16_t stream, uint16_t buffer)
{
    enum { CURSOR = 2, BUFFER = 8 };
    frame_enter(6);
    PUSH(buffer);
    PUSH(DI);
    PUSH(SI);
    set_local_word(CURSOR, buffer);
    SI = 0;
    DI = stream;
    while ((int16_t)SI < 0x4f) {
        CX = c_crt_getc(DI);
        BX = local_word(CURSOR);
        set_local_word(CURSOR, BX + 1);
        set_data_byte(BX, AL);
        SI++;
        if (!CX)
            break;
    }
    c_crt_getc(DI);
    SI = POP();
    DI = POP();
    frame_leave();
    return buffer;
}

/* The string written with its NUL, then a ^Z. */
NATIVE_FAR_REGISTERS(AX, BX) void file_write_string_native(uint16_t stream, uint16_t string)
{
    frame_enter(6);
    PUSH(DI);
    PUSH(SI);
    SI = string;
    DI = stream;
    do {
        AX = (uint16_t)(int8_t)data_byte(SI++);
        set_local_word(6, AX);
        c_crt_putc(AX, DI);
    } while (local_word(6));
    c_crt_putc(0x1a, DI);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The temporary file's name for a slot: "$MPOP.$" and the digit, on the stack. */
static void temp_file_name(uint16_t name, uint16_t slot)
{
    c_crt_strcpy(local_address(name), TEMP_FILE_NAME);
    c_text_append_zero_padded_number(slot, 1, far_pointer(SS, local_address(name)));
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
    DI = c_crt_fopen(local_address(NAME), TEMP_FILE_WRITE_MODE);
    if (!DI)
        goto close;
    for (SI = 0; (int16_t)frame_arg(0) > (int16_t)SI; SI++) {
        set_local_word(STREAM, DI);
        FarPointer pixel = c_surface_pixel_address(local_int(X), (int16_t)(local_word(Y) + SI), local_word(SURFACE));
        uint16_t offset = pixel.offset, segment = pixel.segment;
        /* (the renderer told: the HD layer keeps the rows' shadows meanwhile) */
        Surface surface = surface_record(DS, local_word(SURFACE));
        render_area_row_saved(&surface, local_int(X), (int16_t)(local_word(Y) + SI), data_byte(TEMP_FILE_SLOT), SI,
                              (int16_t)frame_arg(0), (int16_t)frame_arg(1));
        if (!c_file_write_far_block(frame_arg(1), (int16_t)frame_arg(1) < 0 ? 0xffff : 0, DI, 1, far_pointer(segment, offset)))
            goto close;
    }
    set_local_word(RESULT, data_byte(TEMP_FILE_SLOT));
close:
    if (DI)
        c_crt_fclose(DI);
    AX = local_word(RESULT);
}

/* (The body works in the call's frame: the arguments read there.) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_area_write_temp_file_native(int16_t x, int16_t y, uint16_t surface, uint16_t rows, uint16_t bytes)
{
    frame_enter(0x2c);
    PUSH((uint16_t)y);
    PUSH((uint16_t)x);
    PUSH(surface);
    PUSH(DI);
    PUSH(SI);
    write_temp_file_body();
    uint16_t slot = AX;
    SI = POP();
    DI = POP();
    frame_leave();
    return slot;
}

/* The temporary file of a slot read back into `rows` rows of `bytes` bytes of the surface from
 * (x, y); unless `keep`, the slot freed and the file removed. */
static void read_temp_file_body(void)
{
    enum { NAME = 0x2a, KEEP = 0x2c, SLOT = 0x2e, SURFACE = 0x30, STREAM = 2 };
    temp_file_name(NAME, local_word(SLOT));
    DI = c_crt_fopen(local_address(NAME), TEMP_FILE_READ_MODE);
    if (!DI)
        return;
    for (SI = 0; (int16_t)frame_arg(0) > (int16_t)SI; SI++) {
        set_local_word(STREAM, DI);
        FarPointer pixel = c_surface_pixel_address(frame_int(3), (int16_t)(frame_arg(2) + SI), local_word(SURFACE));
        uint16_t offset = pixel.offset, segment = pixel.segment;
        if (!c_file_read_far_block(frame_arg(1), (int16_t)frame_arg(1) < 0 ? 0xffff : 0, DI, 1, far_pointer(segment, offset)))
            break;
        Surface surface = surface_record(DS, local_word(SURFACE));
        render_area_row_restored(&surface, frame_int(3), (int16_t)(frame_arg(2) + SI), local_word(SLOT), SI,
                                 (int16_t)frame_arg(1));
    }
    c_crt_fclose(DI);
    if (!local_word(KEEP)) {
        BX = local_word(SLOT);
        set_data_byte((uint16_t)(TEMP_FILE_SLOTS_USED + BX), 0);
        c_crt_remove(local_address(NAME));
    }
}

/* (The body works in the call's frame: the arguments read there.) Returns what the original leaves
 * in AX (surface_restore_area's result). */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_area_read_temp_file_native(uint16_t slot, uint16_t keep, uint16_t surface, uint16_t rows, uint16_t bytes, int16_t y, int16_t x)
{
    frame_enter(0x2a);
    PUSH(keep);
    PUSH(slot);
    PUSH(surface);
    PUSH(DI);
    PUSH(SI);
    read_temp_file_body();
    uint16_t ax = AX;
    SI = POP();
    DI = POP();
    frame_leave();
    return ax;
}

/* The string written to the console (standard output), with a new line if asked. */
NATIVE_FAR_POPPING(AX) void console_write_line_native(uint16_t new_line, FarPointer text)
{
    frame_enter(2);
    PUSH(new_line);
    uint16_t length = c_crt_far_strlen(text);
    set_local_word(2, length);
    PUSH(DS);
    CX = local_word(2);
    BX = 1;
    DX = text.offset;
    DS = text.segment;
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
