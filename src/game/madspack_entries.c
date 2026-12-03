/* MADSPACK files (overlay 28), continued (madspack_files.c): opening a file (its header and the
 * records of its entries), reading an entry (into a buffer: the packed data read whole into
 * memory when it fits, otherwise streamed from the file) and moving an entry's data between a
 * buffer or a FILE and another through the coders. */
#include "game.h"
#include "lift.h"
#include "helpers.h"

static int far_pointer_stored(uint16_t at) { return (data_word(at) | data_word((uint16_t)(at + 2))) != 0; }

static void report_error(uint16_t code, uint16_t a, uint16_t b)
{
    c_error_report(code, 3, 0x18, (int16_t)a, (int16_t)b);
}

/* The offset of a far pointer (a FILE's near pointer passed as one, madspack_transfer's). */
NATIVE_FAR uint16_t madspack_stream_handle_native(FarPointer stream)
{
    PUSH(BP);   /* (the original's frame) */
    BP = SP;
    ES = stream.segment;    /* (as the original leaves them) */
    BX = stream.offset;
    BP = POP();
    return stream.offset;
}

/* ---- opening ---- */

/* Opens a MADSPACK file (its name kept at MADSPACK_LAST_NAME): for reading ("r" in the mode), its
 * header read (the signature checked, the entries' records) and the entries' total size; for
 * writing, a new header with the compression written. 0 when open, 1 when it failed (closed). */
static uint16_t madspack_open_body(FarPointer name, FarPointer file)
{
    enum { MODE = 0x12, COMPRESSION = 0x10, NAME_COPY = 0xe, POSITION = 0xa };
    uint16_t failed = 1;
    c_crt_far_strncpy(far_pointer(DS, MADSPACK_LAST_NAME), name, 0xd);
    set_far_word(file, MADSPACK_OPEN, 0);
    uint16_t lower = c_crt_strlwr(local_word(MODE));
    uint16_t reading = c_crt_strchr(lower, 'r') != 0;
    set_far_byte(file, MADSPACK_IN_MEMORY, 0);
    set_far_word(file, MADSPACK_UNKNOWN_08, 0xffff);
    uint16_t stream = c_game_file_open(local_word(MODE), name);
    set_far_word(file, MADSPACK_FILE, stream);
    if (stream) {
        set_far_word(file, MADSPACK_NEXT_ENTRY, 0);
        set_far_word(file, MADSPACK_READ_ONLY, reading);
        int ok;
        if (reading) {
            uint16_t position = (uint16_t)(BP - POSITION);
            c_crt_fgetpos(stream, position);
            ok = c_file_read_far_block(MADSPACK_HEADER_FIRST_BYTES, 0, stream, 1,
                                       far_pointer(file.segment, (uint16_t)(file.offset + MADSPACK_HEADER))) != 0 &&
                 c_crt_far_strncmp(far_pointer(file.segment, (uint16_t)(file.offset + MADSPACK_HEADER)), far_pointer(DS, MADSPACK_SIGNATURE), MADSPACK_SIGNATURE_LENGTH) == 0;
            if (ok) {
                ok = c_file_read_far_block((uint16_t)(far_word(file, MADSPACK_ENTRY_COUNT) * MADSPACK_ENTRY_RECORD), 0,
                                           far_word(file, MADSPACK_FILE), 1,
                                           far_pointer(file.segment, (uint16_t)(file.offset + MADSPACK_ENTRIES))) != 0;
            }
            if (ok) {
                uint32_t at = RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16;
                at += MADSPACK_HEADER_SIZE;
                WW(SS, position, (uint16_t)at);
                WW(SS, (uint16_t)(position + 2), (uint16_t)(at >> 16));
                c_crt_fsetpos(far_word(file, MADSPACK_FILE), position);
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
            c_crt_far_strcpy(far_pointer(file.segment, (uint16_t)(file.offset + MADSPACK_HEADER)), far_pointer(DS, MADSPACK_NEW_SIGNATURE));
            WW(SS, (uint16_t)(BP - NAME_COPY), (uint16_t)(file.offset + MADSPACK_HEADER));
            WW(SS, (uint16_t)(BP - NAME_COPY + 2), file.segment);
            ok = c_file_write_far_block(MADSPACK_HEADER_SIZE, 0, far_word(file, MADSPACK_FILE), 1,
                                        far_pointer(file.segment, (uint16_t)(file.offset + MADSPACK_HEADER))) != 0;
            if (ok)
                set_far_long(file, MADSPACK_TOTAL_SIZE, 0);
        }
        if (ok) {
            set_data_long(MADSPACK_FILES_OPENED, data_unsigned_long(MADSPACK_FILES_OPENED) + 1);
            set_far_word(file, MADSPACK_OPEN, 1);
            failed = 0;
        }
    }
    if (failed && far_word(file, MADSPACK_FILE))
        c_crt_fclose(far_word(file, MADSPACK_FILE));
    return failed;
}

NATIVE_FAR_POPPING(AX, BX) uint16_t madspack_open_native(uint16_t compression, uint16_t mode, FarPointer name, FarPointer file)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0xe);
    PUSH(compression);
    PUSH(mode);
    PUSH(DI);
    PUSH(SI);
    uint16_t failed = madspack_open_body(name, file);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return failed;
}

/* ---- moving an entry ---- */

/* Moves `limit` bytes of an entry from the input to the output (a far buffer, or a FILE passed as
 * a far pointer: `from_file`, `to_file`, 2: the output already set) with the coder for its
 * compression (AX: 0 compressing, 1 decompressing, above: a stored copy), through a work buffer
 * (MADSPACK_WORK_BUFFER, or one allocated). The bytes moved, 0 when it failed (error_report).
 * (A decompression from memory to memory, or to a buffer through the work buffer, counts the
 * limit down in place, in the call's frame, and returns it from there, as the original.) */
static uint32_t madspack_transfer_body(FarPointer output, FarPointer input, uint32_t limit)
{
    enum { TO_FILE = 8, FROM_FILE = 0xa, METHOD = 0xc };
    int16_t method = (int16_t)local_word(METHOD);
    uint16_t from_file = local_word(FROM_FILE), to_file = local_word(TO_FILE);
    uint16_t target = 0;
    if (from_file == 0) {
        set_data_word(MADSPACK_READ_PROC, MADSPACK_READ_MEMORY_PROC);
        set_data_word(MADSPACK_READ_PROC + 2, MADSPACK_PROC_SEGMENT);
        set_data_word(MADSPACK_INPUT_POINTER, input.offset);
        set_data_word(MADSPACK_INPUT_POINTER + 2, input.segment);
    } else {
        set_data_word(MADSPACK_READ_PROC, MADSPACK_READ_FILE_PROC);
        set_data_word(MADSPACK_READ_PROC + 2, MADSPACK_PROC_SEGMENT);
        set_data_word(MADSPACK_INPUT_FILE, c_madspack_stream_handle(input));
    }
    if (to_file != 2) {
        if (to_file == 0) {
            set_data_word(MADSPACK_WRITE_PROC, MADSPACK_WRITE_MEMORY_PROC);
            set_data_word(MADSPACK_WRITE_PROC + 2, MADSPACK_PROC_SEGMENT);
            set_data_word(MADSPACK_OUTPUT_POINTER, output.offset);
            set_data_word(MADSPACK_OUTPUT_POINTER + 2, output.segment);
        } else {
            set_data_word(MADSPACK_WRITE_PROC, MADSPACK_WRITE_FILE_PROC);
            set_data_word(MADSPACK_WRITE_PROC + 2, MADSPACK_PROC_SEGMENT);
            set_data_word(MADSPACK_OUTPUT_FILE, c_madspack_stream_handle(output));
        }
    }
    set_data_long(MADSPACK_OUTPUT_COUNT, 0);
    set_data_long(MADSPACK_INPUT_COUNT, 0);
    uint16_t limit_left, result;    /* the longs counted down, and returned */
    int fab = data_word(MADSPACK_COMPRESSION) == 1;
    if (method == 0) {
        set_data_word(MADSPACK_BUFFER_SIZE, fab ? 0x71be : 0x89b8);
        if (!far_pointer_stored(fab ? MADSPACK_COMPRESS_FAB : MADSPACK_COMPRESS_STORED))
            report_error(MADSPACK_ERROR_CODER_MISSING, data_word(MADSPACK_COMPRESSION), (uint16_t)method);
        set_data_long(MADSPACK_INPUT_LIMIT, limit);
        set_data_long(MADSPACK_OUTPUT_LIMIT, 0xffffffff);
        limit_left = MADSPACK_INPUT_LIMIT;
        result = MADSPACK_INPUT_COUNT;
    } else if (method == 1) {
        set_data_long(MADSPACK_INPUT_LIMIT, 0xffffffff);
        set_data_long(MADSPACK_OUTPUT_LIMIT, limit);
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
        set_data_long(MADSPACK_INPUT_LIMIT, limit);
        set_data_long(MADSPACK_OUTPUT_LIMIT, limit);
        limit_left = MADSPACK_INPUT_LIMIT;
        result = MADSPACK_OUTPUT_COUNT;
    }
    set_data_long(MADSPACK_BUFFER, 0);
    int moved = 1;
    if (!far_pointer_stored(MADSPACK_WORK_BUFFER)) {
        FarPointer buffer = c_memory_allocate_named(data_word(MADSPACK_BUFFER_SIZE), 0, far_pointer(DS, MADSPACK_BUFFER_NAME));
        set_data_word(MADSPACK_BUFFER, buffer.offset);
        set_data_word(MADSPACK_BUFFER + 2, buffer.segment);
        if (!far_pointer_stored(MADSPACK_BUFFER)) {
            set_data_long(result, 0);
            moved = 0;
        }
    } else
        set_data_long(MADSPACK_BUFFER, data_unsigned_long(MADSPACK_WORK_BUFFER));
    if (moved) {
        if (method == 1 && to_file == 0) {
            uint16_t error = c_madspack_run_method(method, target);
            if (error) {
                set_data_long(result, 0);
                report_error(MADSPACK_ERROR_CODER_FAILED, error, (uint16_t)(method * 1000 + target));
            }
        } else {
            while ((int32_t)data_unsigned_long(limit_left) > 0) {
                if (c_madspack_run_method((uint16_t)method, 0)) {
                    set_data_long(result, 0);
                    report_error(MADSPACK_ERROR_CODER_FAILED, to_file, (uint16_t)method);
                    break;
                }
            }
        }
    }
    if (!far_pointer_stored(MADSPACK_WORK_BUFFER)) {
        if (far_pointer_stored(MADSPACK_BUFFER))
            c_memory_free(data_far_pointer(MADSPACK_BUFFER));
    } else
        c_madspack_release_work_buffer();
    return data_unsigned_long(result);
}

NATIVE_FAR_POPPING(AX, DX, BX) uint32_t madspack_transfer_native(uint16_t method, uint16_t from_file, uint16_t to_file, FarPointer output, FarPointer input, uint32_t limit)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 6);
    PUSH(to_file);
    PUSH(from_file);
    PUSH(method);
    PUSH(DI);
    PUSH(SI);
    uint32_t moved = madspack_transfer_body(output, input, limit);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return moved;
}

/* ---- reading an entry ---- */

/* The next entry read into the buffer, decompressed: `count` items of `size` bytes (DX:AX). The
 * packed data is read whole when memory for it can be had, otherwise the coder reads it from the
 * file (then left after the entry). The items read. */
static uint32_t madspack_read_body(uint32_t size, FarPointer file, uint32_t count, FarPointer buffer)
{
    enum { POSITION = 0x1c, FILE_COPY = 0x20 };
    uint32_t read = 0;
    FarPointer packed = far_pointer(0, 0);
    int done = 0;
    if (size == 0)
        return 0;
    uint32_t total;
    if (count == 1)
        total = size;
    else {
        total = (uint32_t)c_crt_long_multiply((int32_t)count, (int32_t)size);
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
            packed = c_memory_allocate((uint16_t)packed_size, (uint16_t)(packed_size >> 16));
            if (!far_pointer_is_null(packed)) {
                if (!c_file_read_far_block((uint16_t)packed_size, (uint16_t)(packed_size >> 16), far_word(file, MADSPACK_FILE), 1,
                                           packed))
                    goto finish;
                read = c_madspack_transfer(method, 0, 0, buffer, packed, total);
                done = 1;
            }
        }
        if (!done) {
            uint16_t position = (uint16_t)(BP - POSITION);
            WW(SS, (uint16_t)(BP - FILE_COPY), file.offset);
            WW(SS, (uint16_t)(BP - FILE_COPY + 2), file.segment);
            c_crt_fgetpos(far_word(file, MADSPACK_FILE), position);
            read = c_madspack_transfer(method, 1, 0, buffer, far_pointer(DS, far_word(file, MADSPACK_FILE)), total);
            if (method == 1) {
                uint32_t after = packed_size + (RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16);
                c_crt_fseek(far_word(file, MADSPACK_FILE), after, 0);
            }
        }
    }
finish:
    if (!far_pointer_is_null(packed))
        c_memory_free(packed);
    if (read == size)
        return 1;
    return (uint32_t)c_crt_long_divide((int32_t)read, (int32_t)size);
}

NATIVE_FAR_POPPING(AX, DX) uint32_t madspack_read_native(uint16_t size_low, uint16_t size_high, FarPointer file, uint32_t count, FarPointer buffer)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x20);
    PUSH(size_high);
    PUSH(size_low);
    PUSH(DI);
    PUSH(SI);
    uint32_t items = madspack_read_body((uint32_t)size_high << 16 | size_low, file, count, buffer);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return items;
}
