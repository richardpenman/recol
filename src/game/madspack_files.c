/* MADSPACK files (overlay 28): the game's packed files (fonts, sprite sheets, pictures) are read
 * through a record describing the open file and its current entry; the data goes from an input to
 * an output through a work buffer, by procedures chosen for the entry's compression (0 stored,
 * 1 the FAB compression) and the direction. */
#include "game.h"
#include "lift.h"

/* A MADSPACK file's record. */
enum {
    MADSPACK_OPEN = 0x00,           /* word: the file is open */
    MADSPACK_READ_ONLY = 0x02,      /* word: the header is not written back when closed */
    MADSPACK_IN_MEMORY = 0x04,      /* byte: 1 or 2: the "file" is in memory */
    MADSPACK_FILE = 0x06,           /* word: its FILE */
    MADSPACK_POSITION = 0x0c,       /* long: (in memory) */
    MADSPACK_REMAINING = 0x10,      /* long: (in memory: 0x4000ffff) */
    MADSPACK_HEADER = 0x1a,         /* the header written back (0xb0 bytes) */
    MADSPACK_HEADER_SIZE = 0xb0,
    MADSPACK_ENTRY_COMPRESSION = 0x2b,  /* byte */
};

enum {
    MADSPACK_WORK_BUFFER = 0x245a,  /* far pointer: a buffer the caller lends (0: allocate one) */
    MADSPACK_BUFFER = 0xa622,       /* far pointer: the work buffer in use */
    MADSPACK_BUFFER_SIZE = 0xa626,  /* word */
    MADSPACK_WRITE_PROC = 0xa63a,   /* far pointers: the procedures moving the data out, */
    MADSPACK_READ_PROC = 0xa644,    /*   in */
    MADSPACK_FAB_STATE = 0x26c6,    /* the FAB coder's state */
    /* far pointers to the coders' entries: compressing (stored, FAB), decompressing (stored, FAB
       to a file, to memory from a file, from memory) */
    MADSPACK_COMPRESS_STORED = 0x26cc,
    MADSPACK_DECOMPRESS_STORED = 0x26d0,
    MADSPACK_COMPRESS_FAB = 0x26d4,
    MADSPACK_DECOMPRESS_FAB = 0x26d8,
    MADSPACK_DECOMPRESS_FAB_TO_FILE = 0x26dc,
    MADSPACK_DECOMPRESS_FAB_FROM_MEMORY = 0x26e0,
    MADSPACK_COPY_FAILED = 4,
};

/* Calls the procedure at the far pointer stored at `at` with the arguments, as the original's
 * `lcall [at]`: what it pops (if anything) stays popped, the caller restores SP. */
static uint16_t call_stored_procedure(uint16_t at, int count, const uint16_t *arguments)
{
    for (int i = count - 1; i >= 0; i--)
        PUSH(arguments[i]);
    PUSH(0);    /* the return address: nothing looks at it */
    PUSH(0);
    cpu_call_far(data_word((uint16_t)(at + 2)), data_word(at));
    return AX;
}

LIFTED_FAR_POPPING(madspack_set_compression, 4) /* void (int compression in AX, MadspackFile far *file) */
{
    set_far_byte(arg_far_pointer(0), MADSPACK_ENTRY_COMPRESSION, (uint8_t)AX);
}

/* Closes the file (a file opened for writing gets its header written first): 0, or 1 when that
 * failed. */
LIFTED_FAR_POPPING(madspack_close, 4) /* int (MadspackFile far *file) */
{
    FarPointer file = arg_far_pointer(0);
    uint16_t failed = 0;
    if (far_word(file, MADSPACK_OPEN)) {
        uint8_t in_memory = far_byte(file, MADSPACK_IN_MEMORY);
        if (in_memory == 1 || in_memory == 2) {
            set_far_long(file, MADSPACK_REMAINING, 0x4000ffff);
            set_far_long(file, MADSPACK_POSITION, 0);
        } else {
            if (!far_word(file, MADSPACK_READ_ONLY)) {
                call_far_function(crt_rewind, 1, far_word(file, MADSPACK_FILE));
                AX = MADSPACK_HEADER_SIZE;
                DX = 0;
                BX = far_word(file, MADSPACK_FILE);
                call_far_function_popping(file_write_far_block, 4, 1, 0, (uint16_t)(file.offset + MADSPACK_HEADER),
                                          file.segment);
                failed = !(AX | DX);
            }
            call_far_function(crt_fclose, 1, far_word(file, MADSPACK_FILE));
        }
    }
    set_far_word(file, MADSPACK_OPEN, 0);
    AX = failed;
}

/* A buffer for the transfers (0: they allocate one), and the procedure giving it back. */
LIFTED_FAR(madspack_set_work_buffer) /* void (void far *buffer, void (far *release)(void)) */
{
    set_data_word(MADSPACK_WORK_BUFFER, arg_far(0));
    set_data_word(MADSPACK_WORK_BUFFER + 2, arg_far(1));
    set_data_word(MADSPACK_WORK_BUFFER_RELEASE, arg_far(2));
    set_data_word(MADSPACK_WORK_BUFFER_RELEASE + 2, arg_far(3));
    AX = arg_far(2);
    DX = arg_far(3);
}

static void release_work_buffer(void)
{
    uint16_t offset = data_word(MADSPACK_WORK_BUFFER_RELEASE), segment = data_word(MADSPACK_WORK_BUFFER_RELEASE + 2);
    AX = (uint16_t)(segment | offset);
    if (!AX)
        return;
    uint16_t entry = SP;
    PUSH(BP);       /* (the original's frame) */
    PUSH(DI);
    call_stored_procedure(MADSPACK_WORK_BUFFER_RELEASE, 0, 0);
    SP = entry;
}
LIFTED_FAR(madspack_release_work_buffer) /* void (void) */ { release_work_buffer(); }
LIFTED_FAR(madspack_release_work_buffer_alias) { release_work_buffer(); }

/* A stored entry: the input copied to the output a buffer at a time while the input limit is
 * positive: 0, or 4 when a read came short. */
static void copy_stored(void)
{
    uint16_t entry = SP;
    uint16_t count = (uint16_t)(entry - 4);    /* the original's [bp - 2] */
    uint16_t si = SI, di = DI;
    SP = count;
    PUSH(DI);
    PUSH(SI);
    uint16_t failed = 0;
    int32_t limit = (int32_t)(data_word(MADSPACK_INPUT_LIMIT) | (uint32_t)data_word(MADSPACK_INPUT_LIMIT + 2) << 16);
    while (limit > 0 && !failed) {
        int32_t chunk = data_word(MADSPACK_BUFFER_SIZE);
        if (chunk > limit)
            chunk = limit;
        WW(SS, count, (uint16_t)chunk);
        uint16_t arguments[4] = {count, SS, data_word(MADSPACK_BUFFER), data_word(MADSPACK_BUFFER + 2)};
        uint16_t read = call_stored_procedure(MADSPACK_READ_PROC, 4, arguments);
        if (read != RW(SS, count)) {
            failed = MADSPACK_COPY_FAILED;
        } else {
            uint16_t again[4] = {count, SS, data_word(MADSPACK_BUFFER), data_word(MADSPACK_BUFFER + 2)};
            call_stored_procedure(MADSPACK_WRITE_PROC, 4, again);
        }
        limit = (int32_t)(data_word(MADSPACK_INPUT_LIMIT) | (uint32_t)data_word(MADSPACK_INPUT_LIMIT + 2) << 16);
    }
    SP = entry;
    SI = si;
    DI = di;
    AX = failed;
}
LIFTED_FAR(madspack_copy_stored) /* int (void) */ { copy_stored(); }
LIFTED_FAR(madspack_copy_stored_alias) { copy_stored(); }

/* Moves the entry's data with the coder for its compression: AX 0 compressing, 1 decompressing
 * (DX: 0 to the output procedure, 1 to a file, 2 from memory), above: a stored copy. The coder's
 * result. */
static void run_method(void)
{
    uint16_t method = AX, target = DX;
    uint16_t entry = SP;
    uint16_t count = (uint16_t)(entry - 4);     /* the original's [bp - 2] */
    SP = (uint16_t)(entry - 8);
    int fab = data_word(MADSPACK_COMPRESSION) == 1;
    uint16_t buffer = data_word(MADSPACK_BUFFER), buffer_segment = data_word(MADSPACK_BUFFER + 2);
    if (method == 0) {
        WW(SS, count, 0x1000);
        uint16_t arguments[10] = {count, SS, MADSPACK_FAB_STATE, DS, buffer, buffer_segment,
                                  data_word(MADSPACK_WRITE_PROC), data_word(MADSPACK_WRITE_PROC + 2),
                                  data_word(MADSPACK_READ_PROC), data_word(MADSPACK_READ_PROC + 2)};
        call_stored_procedure(fab ? MADSPACK_COMPRESS_FAB : MADSPACK_COMPRESS_STORED, 10, arguments);
    } else if (method == 1) {
        uint16_t procedure = MADSPACK_DECOMPRESS_STORED;
        uint16_t output = MADSPACK_WRITE_PROC, input = MADSPACK_READ_PROC;
        if (fab) {
            procedure = MADSPACK_DECOMPRESS_FAB;
            if (target == 1) {
                procedure = MADSPACK_DECOMPRESS_FAB_TO_FILE;
                output = MADSPACK_OUTPUT_POINTER;
            } else if (target == 2) {
                procedure = MADSPACK_DECOMPRESS_FAB_FROM_MEMORY;
                output = MADSPACK_OUTPUT_POINTER;
                input = MADSPACK_INPUT_POINTER;
            }
        }
        uint16_t arguments[6] = {buffer, buffer_segment, data_word(output), data_word((uint16_t)(output + 2)),
                                 data_word(input), data_word((uint16_t)(input + 2))};
        call_stored_procedure(procedure, 6, arguments);
    } else {
        call_far_function(madspack_copy_stored, 0);
    }
    SP = entry;
}
LIFTED_FAR(madspack_run_method) /* int (int method in AX, int target in DX) */ { run_method(); }
LIFTED_FAR(madspack_run_method_alias) { run_method(); }

/* fwrite for a far buffer, in pieces of at most 0xf000 bytes (the buffer argument advanced in
 * place): `count` items of `size` bytes (DX:AX) to the stream at BX. The items written. */
LIFTED_FAR_POPPING(file_write_far_block, 8) /* long (long size in DX:AX, FILE *stream in BX, long count,
                                               void far *buffer) */
{
    enum { FILE_FLAGS = 6, FILE_HANDLE = 7, FILE_BUFFERED = 4, ARG_BUFFER = 2, PIECE = 0xf000 };
    uint32_t size = AX | (uint32_t)DX << 16;
    uint16_t stream = BX;
    if (!size) {
        AX = 0;
        lift_result_long = 1;
        return;
    }
    if (!(data_byte((uint16_t)(stream + FILE_FLAGS)) & FILE_BUFFERED))
        call_far_function(crt_setbuf, 2, stream, 0);
    uint32_t count = arg_far(0) | (uint32_t)arg_far(1) << 16;
    uint32_t total = size;
    if (count != 1) {
        call_far_function_popping(crt_long_multiply, 4, (uint16_t)size, (uint16_t)(size >> 16), (uint16_t)count,
                                  (uint16_t)(count >> 16));
        total = AX | (uint32_t)DX << 16;
    }
    uint32_t written = 0, requested = 0;
    uint16_t entry = SP;
    uint16_t done_at = (uint16_t)(entry - 2 - 0xe);     /* where the original has the count written */
    SP = (uint16_t)(entry - 2 - 0x18);
    if ((int32_t)total > 0) {
        do {
            int32_t left = (int32_t)(total - written);
            uint16_t piece = (uint16_t)left;
            if (left >> 16 > 0 || (left >> 16 == 0 && (uint16_t)left > PIECE))
                piece = PIECE;
            int8_t handle = (int8_t)data_byte((uint16_t)(stream + FILE_HANDLE));
            if (call_far_function(crt_dos_write, 5, (uint16_t)(int16_t)handle, RW(SS, (uint16_t)(entry + 4 + 2 * ARG_BUFFER)),
                                  RW(SS, (uint16_t)(entry + 6 + 2 * ARG_BUFFER)), piece, done_at))
                break;
            uint16_t done = RW(SS, done_at);
            written += done;
            uint32_t offset = (uint32_t)RW(SS, (uint16_t)(entry + 4 + 2 * ARG_BUFFER)) + done;
            WW(SS, (uint16_t)(entry + 4 + 2 * ARG_BUFFER), (uint16_t)offset);
            WW(SS, (uint16_t)(entry + 6 + 2 * ARG_BUFFER),
               (uint16_t)(RW(SS, (uint16_t)(entry + 6 + 2 * ARG_BUFFER)) + ((offset >> 16) << 12)));
            requested += piece;
        } while ((int32_t)requested < (int32_t)total);
    }
    SP = entry;
    if (written == size) {
        return_long(1);
        return;
    }
    call_far_function_popping(crt_long_divide, 4, (uint16_t)written, (uint16_t)(written >> 16), (uint16_t)size,
                              (uint16_t)(size >> 16));
    lift_result_long = 1;
}
