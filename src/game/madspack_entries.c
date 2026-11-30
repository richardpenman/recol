/* MADSPACK files (overlay 28), continued (madspack_files.c): opening a file (its header and the
 * records of its entries), reading an entry (into a buffer: the packed data read whole into
 * memory when it fits, otherwise streamed from the file) and moving an entry's data between a
 * buffer or a FILE and another through the coders. */
#include "game.h"
#include "lift.h"

static uint32_t data_long_at(uint16_t at) { return data_word(at) | (uint32_t)data_word((uint16_t)(at + 2)) << 16; }
static void set_data_long_at(uint16_t at, uint32_t value)
{
    set_data_word(at, (uint16_t)value);
    set_data_word((uint16_t)(at + 2), (uint16_t)(value >> 16));
}
static int far_pointer_stored(uint16_t at) { return (data_word(at) | data_word((uint16_t)(at + 2))) != 0; }
static uint16_t frame_word(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static uint16_t local_word(uint16_t offset) { return RW(SS, (uint16_t)(BP - offset)); }

static void report_error(uint16_t code, uint16_t a, uint16_t b)
{
    AX = code;
    DX = 3;
    BX = 0x18;
    call_far_function_popping(error_report, 4, a, (uint16_t)((int16_t)a >> 15), b, (uint16_t)((int16_t)b >> 15));
}

/* The offset of a far pointer (a FILE's near pointer passed as one, madspack_transfer's). */
LIFTED_FAR(madspack_stream_handle) /* int (void far *stream) */
{
    PUSH(BP);
    BP = SP;
    ES = frame_word(1);
    BX = frame_word(0);
    AX = BX;
    BP = POP();
}

/* ---- opening ---- */

/* Opens a MADSPACK file (its name kept at MADSPACK_LAST_NAME): for reading ("r" in the mode), its
 * header read (the signature checked, the entries' records) and the entries' total size; for
 * writing, a new header with the compression written. 0 when open, 1 when it failed (closed). */
static void madspack_open_body(void)
{
    enum { MODE = 0x12, COMPRESSION = 0x10, NAME_COPY = 0xe, POSITION = 0xa };
    FarPointer name = far_pointer(frame_word(1), frame_word(0));
    FarPointer file = far_pointer(frame_word(3), frame_word(2));
    uint16_t failed = 1;
    call_far_function(crt_far_strncpy, 5, MADSPACK_LAST_NAME, DS, name.offset, name.segment, 0xd);
    set_far_word(file, MADSPACK_OPEN, 0);
    uint16_t lower = call_far_function(crt_strlwr, 1, local_word(MODE));
    uint16_t reading = call_far_function(crt_strchr, 2, lower, 'r') != 0;
    set_far_byte(file, MADSPACK_IN_MEMORY, 0);
    set_far_word(file, MADSPACK_UNKNOWN_08, 0xffff);
    BX = local_word(MODE);
    uint16_t stream = call_far_function_popping(game_file_open, 2, name.offset, name.segment);
    set_far_word(file, MADSPACK_FILE, stream);
    if (stream) {
        set_far_word(file, MADSPACK_NEXT_ENTRY, 0);
        set_far_word(file, MADSPACK_READ_ONLY, reading);
        int ok;
        if (reading) {
            uint16_t position = (uint16_t)(BP - POSITION);
            call_far_function(crt_fgetpos, 2, stream, position);
            AX = MADSPACK_HEADER_FIRST_BYTES;
            DX = 0;
            BX = stream;
            call_far_function_popping(file_read_far_block, 4, 1, 0, (uint16_t)(file.offset + MADSPACK_HEADER),
                                      file.segment);
            ok = (DX | AX) != 0 &&
                 call_far_function(crt_far_strncmp, 5, (uint16_t)(file.offset + MADSPACK_HEADER), file.segment,
                                   MADSPACK_SIGNATURE, DS, MADSPACK_SIGNATURE_LENGTH) == 0;
            if (ok) {
                AX = (uint16_t)(far_word(file, MADSPACK_ENTRY_COUNT) * MADSPACK_ENTRY_RECORD);
                DX = 0;
                BX = far_word(file, MADSPACK_FILE);
                call_far_function_popping(file_read_far_block, 4, 1, 0, (uint16_t)(file.offset + MADSPACK_ENTRIES),
                                          file.segment);
                ok = (DX | AX) != 0;
            }
            if (ok) {
                uint32_t at = RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16;
                at += MADSPACK_HEADER_SIZE;
                WW(SS, position, (uint16_t)at);
                WW(SS, (uint16_t)(position + 2), (uint16_t)(at >> 16));
                call_far_function(crt_fsetpos, 2, far_word(file, MADSPACK_FILE), position);
                set_far_long(file, MADSPACK_TOTAL_SIZE, 0);
                int16_t count = (int16_t)far_word(file, MADSPACK_ENTRY_COUNT);
                for (int16_t i = 0; i < count; i++)
                    set_far_long(file, MADSPACK_TOTAL_SIZE,
                                 far_long(file, MADSPACK_TOTAL_SIZE) +
                                     far_long(file, (uint16_t)(MADSPACK_ENTRIES + i * MADSPACK_ENTRY_RECORD +
                                                               MADSPACK_ENTRY_SIZE)));
            }
        } else {
            set_far_word(file, MADSPACK_ENTRY_COUNT, 0);
            set_far_byte(file, MADSPACK_ENTRIES + MADSPACK_ENTRY_KIND, RB(SS, (uint16_t)(BP - COMPRESSION)));
            call_far_function(crt_far_strcpy, 4, (uint16_t)(file.offset + MADSPACK_HEADER), file.segment,
                              MADSPACK_NEW_SIGNATURE, DS);
            WW(SS, (uint16_t)(BP - NAME_COPY), (uint16_t)(file.offset + MADSPACK_HEADER));
            WW(SS, (uint16_t)(BP - NAME_COPY + 2), file.segment);
            AX = MADSPACK_HEADER_SIZE;
            DX = 0;
            BX = far_word(file, MADSPACK_FILE);
            call_far_function_popping(file_write_far_block, 4, 1, 0, (uint16_t)(file.offset + MADSPACK_HEADER),
                                      file.segment);
            ok = (DX | AX) != 0;
            if (ok)
                set_far_long(file, MADSPACK_TOTAL_SIZE, 0);
        }
        if (ok) {
            set_data_long_at(MADSPACK_FILES_OPENED, data_long_at(MADSPACK_FILES_OPENED) + 1);
            set_far_word(file, MADSPACK_OPEN, 1);
            failed = 0;
        }
    }
    if (failed && far_word(file, MADSPACK_FILE))
        call_far_function(crt_fclose, 1, far_word(file, MADSPACK_FILE));
    AX = failed;
}

LIFTED_FAR_POPPING(madspack_open, 8) /* int (int compression in AX, char *mode in BX; char far *name,
                                       MadspackFile far *file) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0xe);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    madspack_open_body();
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}

/* ---- moving an entry ---- */

/* Moves `limit` bytes of an entry from the input to the output (a far buffer, or a FILE passed as
 * a far pointer: `from_file`, `to_file`, 2: the output already set) with the coder for its
 * compression (AX: 0 compressing, 1 decompressing, above: a stored copy), through a work buffer
 * (MADSPACK_WORK_BUFFER, or one allocated). The bytes moved, 0 when it failed (error_report). */
static void madspack_transfer_body(void)
{
    enum { TO_FILE = 8, FROM_FILE = 0xa, METHOD = 0xc };
    int16_t method = (int16_t)local_word(METHOD);
    uint16_t from_file = local_word(FROM_FILE), to_file = local_word(TO_FILE);
    uint16_t target = 0;
    if (from_file == 0) {
        set_data_word(MADSPACK_READ_PROC, MADSPACK_READ_MEMORY_PROC);
        set_data_word(MADSPACK_READ_PROC + 2, MADSPACK_PROC_SEGMENT);
        set_data_word(MADSPACK_INPUT_POINTER, frame_word(2));
        set_data_word(MADSPACK_INPUT_POINTER + 2, frame_word(3));
    } else {
        set_data_word(MADSPACK_READ_PROC, MADSPACK_READ_FILE_PROC);
        set_data_word(MADSPACK_READ_PROC + 2, MADSPACK_PROC_SEGMENT);
        set_data_word(MADSPACK_INPUT_FILE, call_far_function(madspack_stream_handle, 2, frame_word(2), frame_word(3)));
    }
    if (to_file != 2) {
        if (to_file == 0) {
            set_data_word(MADSPACK_WRITE_PROC, MADSPACK_WRITE_MEMORY_PROC);
            set_data_word(MADSPACK_WRITE_PROC + 2, MADSPACK_PROC_SEGMENT);
            set_data_word(MADSPACK_OUTPUT_POINTER, frame_word(0));
            set_data_word(MADSPACK_OUTPUT_POINTER + 2, frame_word(1));
        } else {
            set_data_word(MADSPACK_WRITE_PROC, MADSPACK_WRITE_FILE_PROC);
            set_data_word(MADSPACK_WRITE_PROC + 2, MADSPACK_PROC_SEGMENT);
            set_data_word(MADSPACK_OUTPUT_FILE, call_far_function(madspack_stream_handle, 2, frame_word(0), frame_word(1)));
        }
    }
    set_data_long_at(MADSPACK_OUTPUT_COUNT, 0);
    set_data_long_at(MADSPACK_INPUT_COUNT, 0);
    uint32_t limit = frame_word(4) | (uint32_t)frame_word(5) << 16;
    uint16_t limit_left, result;    /* the longs counted down, and returned */
    int fab = data_word(MADSPACK_COMPRESSION) == 1;
    if (method == 0) {
        set_data_word(MADSPACK_BUFFER_SIZE, fab ? 0x71be : 0x89b8);
        if (!far_pointer_stored(fab ? MADSPACK_COMPRESS_FAB : MADSPACK_COMPRESS_STORED))
            report_error(MADSPACK_ERROR_CODER_MISSING, data_word(MADSPACK_COMPRESSION), (uint16_t)method);
        set_data_long_at(MADSPACK_INPUT_LIMIT, limit);
        set_data_long_at(MADSPACK_OUTPUT_LIMIT, 0xffffffff);
        limit_left = MADSPACK_INPUT_LIMIT;
        result = MADSPACK_INPUT_COUNT;
    } else if (method == 1) {
        set_data_long_at(MADSPACK_INPUT_LIMIT, 0xffffffff);
        set_data_long_at(MADSPACK_OUTPUT_LIMIT, limit);
        limit_left = MADSPACK_OUTPUT_LIMIT;
        uint16_t coder = 0;
        if (!fab) {
            result = MADSPACK_OUTPUT_COUNT;
            set_data_word(MADSPACK_BUFFER_SIZE, 0x311e);
            coder = MADSPACK_DECOMPRESS_STORED;
        } else if (from_file == 0 && to_file == 0 && far_pointer_stored(MADSPACK_DECOMPRESS_FAB_FROM_MEMORY)) {
            /* (the limit argument, counted down) */
            result = (uint16_t)(BP + 6 + 2 * 4);
            set_data_word(MADSPACK_BUFFER_SIZE, 4);
            target = 2;
        } else if (to_file != 1 && to_file != 2) {
            result = (uint16_t)(BP + 6 + 2 * 4);
            set_data_word(MADSPACK_BUFFER_SIZE, 0x820);
            target = 1;
            coder = MADSPACK_DECOMPRESS_FAB_TO_FILE;
        } else {
            result = MADSPACK_OUTPUT_COUNT;
            set_data_word(MADSPACK_BUFFER_SIZE, 0x382c);
            target = 0;
            coder = MADSPACK_DECOMPRESS_FAB;
        }
        if (coder && !far_pointer_stored(coder))
            report_error(MADSPACK_ERROR_CODER_MISSING, data_word(MADSPACK_COMPRESSION), (uint16_t)method);
    } else {
        set_data_word(MADSPACK_BUFFER_SIZE, 0x1000);
        set_data_long_at(MADSPACK_INPUT_LIMIT, limit);
        set_data_long_at(MADSPACK_OUTPUT_LIMIT, limit);
        limit_left = MADSPACK_INPUT_LIMIT;
        result = MADSPACK_OUTPUT_COUNT;
    }
    set_data_long_at(MADSPACK_BUFFER, 0);
    int moved = 1;
    if (!far_pointer_stored(MADSPACK_WORK_BUFFER)) {
        AX = data_word(MADSPACK_BUFFER_SIZE);
        DX = 0;
        call_far_function_popping(memory_allocate_named, 2, MADSPACK_BUFFER_NAME, DS);
        set_data_word(MADSPACK_BUFFER, AX);
        set_data_word(MADSPACK_BUFFER + 2, DX);
        if (!far_pointer_stored(MADSPACK_BUFFER)) {
            set_data_long_at(result, 0);
            moved = 0;
        }
    } else
        set_data_long_at(MADSPACK_BUFFER, data_long_at(MADSPACK_WORK_BUFFER));
    if (moved) {
        if (method == 1 && to_file == 0) {
            AX = (uint16_t)method;
            DX = target;
            uint16_t error = call_far_function(madspack_run_method, 0);
            if (error) {
                set_data_long_at(result, 0);
                report_error(MADSPACK_ERROR_CODER_FAILED, error, (uint16_t)(method * 1000 + target));
            }
        } else {
            while ((int32_t)data_long_at(limit_left) > 0) {
                AX = (uint16_t)method;
                DX = 0;
                if (call_far_function(madspack_run_method, 0)) {
                    set_data_long_at(result, 0);
                    report_error(MADSPACK_ERROR_CODER_FAILED, to_file, (uint16_t)method);
                    break;
                }
            }
        }
    }
    if (!far_pointer_stored(MADSPACK_WORK_BUFFER)) {
        if (far_pointer_stored(MADSPACK_BUFFER))
            call_far_function_popping(memory_free, 2, data_word(MADSPACK_BUFFER),
                                      data_word(MADSPACK_BUFFER + 2));
    } else
        call_far_function(madspack_release_work_buffer, 0);
    AX = data_word(result);
    DX = data_word((uint16_t)(result + 2));
}

LIFTED_FAR_POPPING(madspack_transfer, 0xc) /* long (int method in AX, int from_file in DX, int to_file in BX;
                                             void far *output, void far *input, long limit) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 6);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    madspack_transfer_body();
    lift_result_long = 1;
    lift_result_byte = 0;
    lift_result_void = 0;
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}

/* ---- reading an entry ---- */

/* The next entry read into the buffer, decompressed: `count` items of `size` bytes (DX:AX). The
 * packed data is read whole when memory for it can be had, otherwise the coder reads it from the
 * file (then left after the entry). The items read. */
static void madspack_read_body(void)
{
    enum { SIZE = 0x24, POSITION = 0x1c, FILE_COPY = 0x20 };
    uint32_t size = local_word(SIZE) | (uint32_t)local_word(SIZE - 2) << 16;
    FarPointer file = far_pointer(frame_word(1), frame_word(0));
    uint32_t count = frame_word(2) | (uint32_t)frame_word(3) << 16;
    uint32_t read = 0;
    FarPointer packed = far_pointer(0, 0);
    int done = 0;
    if (size == 0) {
        AX = 0;
        DX = 0;
        return;
    }
    uint32_t total;
    if (count == 1)
        total = size;
    else {
        call_far_function_popping(crt_long_multiply, 4, (uint16_t)count, (uint16_t)(count >> 16), (uint16_t)size,
                                  (uint16_t)(size >> 16));
        total = AX | (uint32_t)DX << 16;
    }
    uint16_t entry = far_word(file, MADSPACK_NEXT_ENTRY);
    set_far_word(file, MADSPACK_NEXT_ENTRY, (uint16_t)(entry + 1));
    uint8_t in_memory = far_byte(file, MADSPACK_IN_MEMORY);
    if (in_memory != 1 && in_memory != 2) {
        uint16_t record = (uint16_t)(MADSPACK_ENTRIES + entry * MADSPACK_ENTRY_RECORD);
        set_data_word(MADSPACK_COMPRESSION, far_byte(file, (uint16_t)(record + MADSPACK_ENTRY_KIND)));
        uint32_t packed_size = far_long(file, (uint16_t)(record + MADSPACK_ENTRY_PACKED_SIZE));
        uint16_t method = data_word(MADSPACK_COMPRESSION) == 0 ? 2 : 1;
        if (method == 1) {
            AX = (uint16_t)packed_size;
            DX = (uint16_t)(packed_size >> 16);
            call_far_function(memory_allocate, 0);
            packed = far_pointer_result();
            if (!far_pointer_is_null(packed)) {
                AX = (uint16_t)packed_size;
                DX = (uint16_t)(packed_size >> 16);
                BX = far_word(file, MADSPACK_FILE);
                call_far_function_popping(file_read_far_block, 4, 1, 0, packed.offset, packed.segment);
                if (!(DX | AX))
                    goto finish;
                AX = method;
                DX = 0;
                BX = 0;
                call_far_function_popping(madspack_transfer, 6, frame_word(4), frame_word(5), packed.offset, packed.segment,
                                          (uint16_t)total, (uint16_t)(total >> 16));
                read = AX | (uint32_t)DX << 16;
                done = 1;
            }
        }
        if (!done) {
            uint16_t position = (uint16_t)(BP - POSITION);
            WW(SS, (uint16_t)(BP - FILE_COPY), file.offset);
            WW(SS, (uint16_t)(BP - FILE_COPY + 2), file.segment);
            call_far_function(crt_fgetpos, 2, far_word(file, MADSPACK_FILE), position);
            AX = method;
            DX = 1;
            BX = 0;
            call_far_function_popping(madspack_transfer, 6, frame_word(4), frame_word(5), far_word(file, MADSPACK_FILE),
                                      DS, (uint16_t)total, (uint16_t)(total >> 16));
            read = AX | (uint32_t)DX << 16;
            if (method == 1) {
                uint32_t after = packed_size + (RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16);
                call_far_function(crt_fseek, 4, far_word(file, MADSPACK_FILE), (uint16_t)after, (uint16_t)(after >> 16), 0);
            }
        }
    }
finish:
    if (!far_pointer_is_null(packed))
        call_far_function_popping(memory_free, 2, packed.offset, packed.segment);
    if (read == size) {
        AX = 1;
        DX = 0;
        return;
    }
    call_far_function_popping(crt_long_divide, 4, (uint16_t)read, (uint16_t)(read >> 16), (uint16_t)size,
                              (uint16_t)(size >> 16));
}

LIFTED_FAR_POPPING(madspack_read, 0xc) /* long (long size in DX:AX; MadspackFile far *file, long count,
                                         void far *buffer) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x20);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    madspack_read_body();
    lift_result_long = 1;
    lift_result_byte = 0;
    lift_result_void = 0;
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}
