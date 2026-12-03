/* The Microsoft C run-time library's files, rewritten in C: the DOS handle level (read, write,
 * lseek, close with errno), the buffered streams (FILE records, _iob at DS:290e) over it, and
 * the near heap's malloc and free. All their state stays in the emulated memory where the
 * original keeps it, and they reach DOS through int 21h as the original does. */
#include "game.h"
#include "lift.h"
#include "dos/machine.h"
#include "helpers.h"
#include "native.h"

#include <stdint.h>

enum {
    DOS_MAJOR_VERSION = 0x27B4, /* byte: _osmajor */
    DOS_ERRNO = 0x27B7,         /* byte: _doserrno, the last DOS error code */
    HANDLE_COUNT = 0x27B9,      /* word: _nfile, the handles there is a CRT_HANDLE_FLAGS byte for */
    TEMP_DIRECTORY = 0x27E8,    /* "\\": a temporary file's directory (removed by fclose) */
    TEMP_SEPARATOR = 0x27EA,    /* "\\" */
    DOS_ERROR_TO_ERRNO = 0x28FA,/* bytes: errno for DOS error codes 0..0x13 */
    STREAM_EXTRA = 0x29AE,      /* the per-stream record parallel to _iob (StreamExtra) */
    LAST_STREAM = 0x2A4E,       /* word: the last FILE record */
    STDIO_BUFFERS = 0x2A50,     /* words: the temporary buffers of stdout, stderr, stdprn */
    OPEN_STREAM_COUNT = 0x2AC2, /* word: _cflush, counted by fopen and setvbuf */
    IO_HOOK_SIGNATURE = 0x2B16, /* word: 0xd6d6 if a hook (near pointer at 2b18) runs before I/O */
    IO_HOOK = 0x2B18,
    NULL_TEXT = 0x2AAF,         /* "(null)", printf's %s of a null pointer; its length at 2ab5 */
    NULL_TEXT_LENGTH = 0x2AB5,
    PRINTF_CLASSES = 0x2A56,    /* bytes: printf's character classes and state transitions */
    STRING_STREAM = 0x2D30,     /* the FILE record sprintf writes through */
    NEAR_HEAP = 0x2778,         /* the near heap's descriptor (start +6, rover +8, end +10) */
    CRT_PSP = 0x27B2,           /* word: _psp, the program's PSP segment */
    STACK_BOTTOM = 0x27E6,      /* word: the stack's limit (STACK_LIMIT in game.h) */
    STACK_OVERFLOW_HANDLER = 0x27E2, /* far pointer: where _chkstk jumps on a stack overflow (offset -1: none) */
    BLOCK_SIZE = 0x2AB8,        /* word: _amblksiz, the heap's growth from DOS */
    STDOUT = 0x2916,
    STDERR = 0x291E,
    STDPRN = 0x292E,
};

/* A FILE record: ptr, cnt, base, flag, file. */
enum { FILE_PTR = 0, FILE_COUNT = 2, FILE_BASE = 4, FILE_FLAGS = 6, FILE_HANDLE = 7 };
enum {
    STREAM_READ = 0x01, STREAM_WRITE = 0x02, STREAM_UNBUFFERED = 0x04, STREAM_MY_BUFFER = 0x08,
    STREAM_EOF = 0x10, STREAM_ERROR = 0x20, STREAM_STRING = 0x40, STREAM_READ_WRITE = 0x80,
};
/* The stream's extra record: flags, a one-character buffer, the buffer size, the number of a
 * temporary file (removed by fclose). */
enum { EXTRA_FLAGS = 0, EXTRA_CHARACTER = 1, EXTRA_BUFFER_SIZE = 2, EXTRA_TEMP_NUMBER = 4 };
enum { EXTRA_USER_BUFFER = 0x01, EXTRA_TEMP_BUFFER = 0x10, EXTRA_CR_AT_END = 0x20 };
/* CRT_HANDLE_FLAGS: per DOS handle */
enum { HANDLE_EOF = 0x02, HANDLE_CRLF = 0x04, HANDLE_APPEND = 0x20, HANDLE_DEVICE = 0x40, HANDLE_TEXT = 0x80 };

enum { EINVAL = 0x16, EBADF = 9, ENOSPC = 0x1C };

#define CRT_SEGMENT (LOAD_SEG + 0x0D1D)

static uint16_t stream_extra(uint16_t stream) { return (uint16_t)(stream - CRT_IOB + STREAM_EXTRA); }
static uint8_t stream_flags(uint16_t stream) { return data_byte((uint16_t)(stream + FILE_FLAGS)); }
static void set_stream_flags(uint16_t stream, uint8_t flags) { set_data_byte((uint16_t)(stream + FILE_FLAGS), flags); }
static uint8_t stream_handle(uint16_t stream) { return data_byte((uint16_t)(stream + FILE_HANDLE)); }
static uint16_t stream_word(uint16_t stream, int field) { return data_word((uint16_t)(stream + field)); }
static void set_stream_word(uint16_t stream, int field, uint16_t v) { set_data_word((uint16_t)(stream + field), v); }
static uint8_t extra_flags(uint16_t stream) { return data_byte(stream_extra(stream)); }
static uint16_t extra_buffer_size(uint16_t stream) { return data_word((uint16_t)(stream_extra(stream) + EXTRA_BUFFER_SIZE)); }
static uint8_t handle_flags(uint16_t handle) { return data_byte((uint16_t)(CRT_HANDLE_FLAGS + handle)); }
static void set_handle_flags(uint16_t handle, uint8_t v) { set_data_byte((uint16_t)(CRT_HANDLE_FLAGS + handle), v); }
/* The stream has a buffer (its own or the user's). */
static int stream_buffered(uint16_t stream)
{
    return (stream_flags(stream) & (STREAM_UNBUFFERED | STREAM_MY_BUFFER)) || (extra_flags(stream) & EXTRA_USER_BUFFER);
}

/* The replacements work below the stack pointer of their entry, out of the way of the stack
 * the originals would use: what they keep on the stack is where the originals keep it. */
#define RESERVED_STACK 0x100
static struct {
    uint16_t si, di;
} saved_registers[32];
static int saved_count;
/* At a replacement's entry: SI and DI kept (the originals preserve them; the code they call may
 * not), the stack pointer moved down; leave() undoes both. */
static uint16_t enter(void)
{
    uint16_t entry = SP;
    if (saved_count < 32) {
        saved_registers[saved_count].si = SI;
        saved_registers[saved_count].di = DI;
    }
    saved_count++;
    SP = (uint16_t)(entry - RESERVED_STACK);
    return entry;
}
static void leave(uint16_t entry)
{
    SP = entry;
    if (--saved_count < 32) {
        SI = saved_registers[saved_count].si;
        DI = saved_registers[saved_count].di;
    }
}

/* memcpy in the data segment as the original does it (crt_memcpy): a byte first if the
 * destination is odd, then words (both bytes read before they are written), then a byte. */
static void move_data(uint16_t dst, uint16_t src, uint16_t count)
{
    uint16_t i = 0;
    if ((dst & 1) && count) {
        set_data_byte(dst, data_byte(src));
        i = 1;
    }
    for (; (uint16_t)(count - i) >= 2; i = (uint16_t)(i + 2)) {
        uint8_t low = data_byte((uint16_t)(src + i)), high = data_byte((uint16_t)(src + i + 1));
        set_data_byte((uint16_t)(dst + i), low);
        set_data_byte((uint16_t)(dst + i + 1), high);
    }
    if (i != count)
        set_data_byte((uint16_t)(dst + i), data_byte((uint16_t)(src + i)));
}

/* ---- DOS ---- */

/* int 21h with the registers set: the carry flag (an error, its code in AX). */
static int dos_call(void)
{
    cpu_int(0x21);
    return CF();
}

/* The hook the original calls before reading or writing, if one is installed. */
static void io_hook(void)
{
    if (data_word(IO_HOOK_SIGNATURE) == 0xD6D6) {
        PUSH(0);
        cpu_call_near(CRT_SEGMENT, data_word(IO_HOOK));
    }
}

/* _dosmaperr: _doserrno and errno from a DOS error code (AL), or errno itself in AH. */
static uint16_t set_errno_from_dos(uint16_t error)
{
    uint8_t code = (uint8_t)error, errno_value = (uint8_t)(error >> 8);
    set_data_byte(DOS_ERRNO, code);
    if (!errno_value) {
        if (data_byte(DOS_MAJOR_VERSION) >= 3 && code >= 0x20)
            code = code >= 0x22 ? 0x13 : 5;
        else if (code > 0x13)
            code = 0x13;
        errno_value = data_byte((uint16_t)(DOS_ERROR_TO_ERRNO + code));
    }
    uint16_t result = (uint16_t)(int16_t)(int8_t)errno_value;
    set_data_word(CRT_ERRNO, result);
    return result;
}

NATIVE_NEAR_REGISTERS(AX) uint16_t crt_dos_map_error_native(uint16_t error)
{
    return set_errno_from_dos(error);
}

/* The library's common endings: -1 (DX too) with errno set, or the result. */
static uint16_t io_fail(uint16_t error)
{
    set_errno_from_dos(error);
    DX = 0xFFFF;
    return 0xFFFF;
}

static uint16_t io_close(uint16_t handle)
{
    if (handle >= data_word(HANDLE_COUNT))
        return io_fail(0x0900);
    AH = 0x3E;
    BX = handle;
    if (dos_call())
        return io_fail(AX);
    set_handle_flags(handle, 0);
    return 0;
}

/* (the results: words, -1 (0xffff) for an error; the buffers and names: near pointers) */
NATIVE_FAR uint16_t crt_close_native(uint16_t handle)
{
    return io_close(handle);
}

static uint32_t io_long_fail(uint16_t error)
{
    io_fail(error);
    return 0xFFFFFFFFu;
}

/* DOS's lseek (42h): the position, or -1 with the carry flag in *failed */
static uint32_t dos_seek(uint16_t handle, uint32_t offset, uint8_t origin, int *failed)
{
    AH = 0x42;
    AL = origin;
    BX = handle;
    CX = (uint16_t)(offset >> 16);
    DX = (uint16_t)offset;
    *failed = dos_call();
    return (uint32_t)DX << 16 | AX;
}

static uint32_t io_seek(uint16_t handle, uint32_t offset, uint16_t origin)
{
    int failed;
    if (handle >= data_word(HANDLE_COUNT))
        return io_long_fail(0x0900);
    if ((int32_t)offset < 0) {
        /* a negative offset: only if the position it leads to is not before the start */
        if (origin == 0)
            return io_long_fail(EINVAL << 8);
        uint32_t current = dos_seek(handle, 0, 1, &failed);
        if (failed)
            return io_long_fail(AX);
        if (origin & 2) {
            uint32_t end = dos_seek(handle, 0, 2, &failed);
            if ((int32_t)(end + offset) < 0) {
                dos_seek(handle, current, 0, &failed);
                return io_long_fail(EINVAL << 8);
            }
        } else if ((int32_t)(current + offset) < 0) {
            return io_long_fail(EINVAL << 8);
        }
    }
    uint32_t position = dos_seek(handle, offset, (uint8_t)origin, &failed);
    if (failed)
        return io_long_fail(AX);
    set_handle_flags(handle, handle_flags(handle) & (uint8_t)~HANDLE_EOF);
    return position;
}

NATIVE_FAR uint32_t crt_lseek_native(uint16_t handle, uint32_t offset, uint16_t origin)
{
    return io_seek(handle, offset, origin);
}

/* DOS's read (3fh) into DS:buffer. */
static int dos_read(uint16_t handle, uint16_t buffer, uint16_t count)
{
    AH = 0x3F;
    BX = handle;
    CX = count;
    DX = buffer;
    return dos_call();
}

/* read(): in text mode CR LF becomes LF and ^Z ends the file. `entry`: the stack pointer at the
 * original's entry (its one-byte look-ahead is read into its frame). */
static uint16_t io_read(uint16_t handle, uint16_t buffer, uint16_t count, uint16_t entry)
{
    if (handle >= data_word(HANDLE_COUNT))
        return io_fail(0x0900);
    if (!count || (handle_flags(handle) & HANDLE_EOF))
        return 0;
    io_hook();
    if (dos_read(handle, buffer, count))
        return io_fail((uint16_t)(0x0900 | AL));
    uint16_t got = AX;
    if (!(handle_flags(handle) & HANDLE_TEXT))
        return got;
    set_handle_flags(handle, handle_flags(handle) & (uint8_t)~HANDLE_CRLF);
    if (!got)
        return 0;
    if (data_byte(buffer) == '\n')
        set_handle_flags(handle, handle_flags(handle) | HANDLE_CRLF);
    uint16_t in = buffer, out = buffer, left = got;
    uint16_t look_ahead = (uint16_t)(entry - 3);
    while (left) {
        uint8_t c = data_byte(in++);
        if (c == 0x1A) {
            set_handle_flags(handle, handle_flags(handle) | HANDLE_EOF);
            break;
        }
        if (c == '\r') {
            if (left != 1) {
                if (data_byte(in) == '\n') {   /* CR LF: the LF only */
                    left--;
                    continue;
                }
            } else if (handle_flags(handle) & HANDLE_DEVICE) {
                /* a CR last from a device: an LF, past the LF that follows (unless raw) */
                AX = 0x4400;
                BX = handle;
                dos_call();
                if (!(DX & 0x20)) {
                    if (dos_read(handle, look_ahead, 1))
                        return io_fail(AX);
                }
                c = '\n';
            } else {
                /* a CR last from a file: look at the next byte */
                set_data_byte(look_ahead, 0);
                if (dos_read(handle, look_ahead, 1))
                    return io_fail(AX);
                if (AX) {
                    uint8_t next = data_byte(look_ahead);
                    if (count == 1 && next == '\n') {
                        c = '\n';
                    } else {
                        int failed;
                        dos_seek(handle, 0xFFFFFFFFu, 1, &failed);
                        if (next == '\n') {   /* the LF is read next time; the CR is dropped */
                            left--;
                            continue;
                        }
                    }
                }
            }
        }
        set_data_byte(out++, c);
        left--;
    }
    return (uint16_t)(out - buffer);
}

NATIVE_FAR uint16_t crt_read_native(uint16_t handle, uint16_t buffer, uint16_t count)
{
    uint16_t entry = enter();
    uint16_t result = io_read(handle, buffer, count, entry);
    leave(entry);
    return result;
}

/* DOS's write (40h) from DS:buffer. */
static int dos_write(uint16_t handle, uint16_t buffer, uint16_t count)
{
    AH = 0x40;
    BX = handle;
    CX = count;
    DX = buffer;
    return dos_call();
}

/* Nothing was written: an error (no space), unless a device took a ^Z. `flags` is the
 * original's lahf value in AH when a ^Z is accepted. */
static uint16_t io_write_nothing(uint16_t handle, uint16_t buffer, uint16_t result)
{
    if ((handle_flags(handle) & HANDLE_DEVICE) && data_byte(buffer) == 0x1A)
        return result;
    return io_fail(ENOSPC << 8);
}

/* write()'s text mode with too little stack for its buffer (0xa8 bytes or less): the original
 * asks _chkstk for 0xfffc bytes, a stack overflow (run-time error R6000, the end of the program),
 * from its frame: BP, 8 bytes of locals (the counts of bytes written and of newlines at -2 and -4
 * cleared, at -8 the stack pointer after DI and SI), DI, SI. */
static void write_stack_overflow(uint16_t entry)
{
    uint16_t saved_sp = SP, bp = BP, frame = (uint16_t)(entry - 2);
    WW(SS, frame, BP);
    WW(SS, (uint16_t)(frame - 2), 0);
    WW(SS, (uint16_t)(frame - 4), 0);
    WW(SS, (uint16_t)(frame - 8), (uint16_t)(frame - 12));
    WW(SS, (uint16_t)(frame - 10), DI);
    WW(SS, (uint16_t)(frame - 12), SI);
    BP = frame;
    SP = (uint16_t)(frame - 12);
    AX = 0xFFFC;
    PUSH(CRT_SEGMENT);
    PUSH(0x20B2);
    crt_chkstk();
    /* (a stack overflow handler that returns: on as with room) */
    SP = saved_sp;
    BP = bp;
}

/* write(): in text mode LF becomes CR LF, through a buffer on the stack. `entry`: the stack
 * pointer at the original's entry. */
static uint16_t io_write(uint16_t handle, uint16_t buffer, uint16_t count, uint16_t entry)
{
    if (handle >= data_word(HANDLE_COUNT))
        return io_fail(0x0900);
    io_hook();
    if (handle_flags(handle) & HANDLE_APPEND) {
        int failed;
        dos_seek(handle, 0, 2, &failed);
        if (failed)
            return io_fail(AX);
    }
    int has_newline = 0;
    if (handle_flags(handle) & HANDLE_TEXT)
        for (uint16_t i = 0; i < count && !has_newline; i++)
            has_newline = data_byte((uint16_t)(buffer + i)) == '\n';
    if (!has_newline) {
        if (!count)
            return 0;
        if (dos_write(handle, buffer, count))
            return io_fail((uint16_t)(0x0900 | AL));
        if (AX)
            return AX;
        return io_write_nothing(handle, buffer, 0);
    }
    /* the stack buffer: 512 bytes if there is room, else 128 (stackavail at the original's
     * check, after its frame of 8 bytes and two saved registers) */
    uint16_t check_sp = (uint16_t)(entry - 2 - 8 - 4);
    uint16_t available = data_word(STACK_LIMIT) < check_sp ? (uint16_t)(check_sp - data_word(STACK_LIMIT)) : 0;
    if (available <= 0xA8)
        write_stack_overflow(entry);
    uint16_t size = available >= 0x228 ? 0x200 : 0x80;
    uint16_t end = (uint16_t)(check_sp - 2), start = (uint16_t)(end - size), out = start;
    uint16_t saved_sp = SP;
    SP = (uint16_t)(start - 8);
    uint16_t written = 0, newlines = 0;
    int stopped = 0;
    uint16_t result = 0;
    /* write the stack buffer out; on an error or a short write, the ending */
    #define FLUSH()                                                                     \
        do {                                                                            \
            uint16_t n = (uint16_t)(out - start);                                       \
            if (n) {                                                                    \
                int failed = dos_write(handle, start, n);                               \
                if (!failed)                                                            \
                    written = (uint16_t)(written + AX);                                 \
                if (failed || n > AX) {                                                 \
                    stopped = 1;                                                        \
                    if (!written) {                                                     \
                        if (failed)                                                     \
                            result = io_fail((uint16_t)(0x0900 | AL));                  \
                        else {                                                          \
                            FLAGS(F_SUB16, n, AX, (uint32_t)n - AX);                    \
                            uint16_t ax = (uint16_t)((cpu_get_flags() & 0xFF) << 8 | AL); \
                            result = io_write_nothing(handle, buffer, ax);              \
                        }                                                               \
                    }                                                                   \
                    goto done;                                                          \
                }                                                                       \
            }                                                                           \
            out = start;                                                                \
        } while (0)
    for (uint16_t i = 0; i < count; i++) {
        uint8_t c = data_byte((uint16_t)(buffer + i));
        if (c == '\n') {
            if (out == end)
                FLUSH();
            set_data_byte(out++, '\r');
            newlines++;
        }
        if (out == end)
            FLUSH();
        set_data_byte(out++, c);
    }
    FLUSH();
done:
    #undef FLUSH
    SP = saved_sp;
    if (stopped && !written)
        return result;
    if (written < newlines)
        return io_fail((uint16_t)(written - newlines));
    return (uint16_t)(written - newlines);
}

/* write()'s text mode buffer (DS:DX to DI) written to the handle (at BP + 6, in write's frame: the
 * bytes written counted at BP - 2, the newlines at BP - 4); DI back at the buffer's start. A
 * failed or short write returns from write itself (0d1d:20b2): what was written, else the DOS
 * error, or ENOSPC (but for a ^Z on a device, accepted). */
LIFTED_NEAR(crt_write_flush)
{
    uint16_t ax = AX, bx = BX, cx = CX, count = (uint16_t)(DI - DX);
    if (count) {
        BX = RW(SS, (uint16_t)(BP + 6));
        CX = count;
        AH = 0x40;
        cpu_int(0x21);
        int failed = CF();
        if (!failed)
            WW(SS, (uint16_t)(BP - 2), (uint16_t)(RW(SS, (uint16_t)(BP - 2)) + AX));
        if (failed || count > AX) {
            uint16_t flags = cpu_get_flags();
            if (!failed)
                flags &= (uint16_t)~1u;    /* (the carry of the comparison: clear) */
            AH = (uint8_t)flags;
            if (RW(SS, (uint16_t)(BP - 2))) {
                AX = (uint16_t)(RW(SS, (uint16_t)(BP - 2)) - RW(SS, (uint16_t)(BP - 4)));
                cpu_set_cf(0);
            } else if (!failed) {
                if ((handle_flags(BX) & HANDLE_DEVICE) && data_byte(RW(SS, (uint16_t)(BP + 8))) == 0x1A) {
                    cpu_set_cf(0);
                } else {
                    cpu_set_cf(1);
                    AX = ENOSPC << 8;
                }
            } else {
                AH = 9;
                cpu_set_cf(1);
            }
            /* write's end (0d1d:2102): its stack, SI and DI back, DOS's error mapped */
            SP = RW(SS, (uint16_t)(BP - 8));
            SI = POP();
            DI = POP();
            if (CF()) {
                uint16_t error = AX;
                c_crt_dos_map_error(error);
                AX = 0xFFFF;
                DX = 0xFFFF;
            }
            SP = BP;
            BP = POP();
            SP = (uint16_t)(SP + 4 - 2);    /* (write's far return; the macro's near return adds 2) */
            return;
        }
    }
    AX = ax;
    BX = bx;
    CX = cx;
    DI = DX;
}

NATIVE_FAR uint16_t crt_write_native(uint16_t handle, uint16_t buffer, uint16_t count)
{
    uint16_t entry = SP;
    enter();
    uint16_t result = io_write(handle, buffer, count, entry);
    leave(entry);
    return result;
}

/* _dos_read / _dos_write (handle, far buffer, count, unsigned *done): 0 or the DOS error. */
static uint16_t dos_transfer(uint8_t function, uint16_t handle, FarPointer buffer, uint16_t count, uint16_t done)
{
    io_hook();
    uint16_t ds = DS;
    AH = function;
    BX = handle;
    CX = count;
    DS = buffer.segment;
    DX = buffer.offset;
    int failed = dos_call();
    DS = ds;
    if (failed) {
        uint16_t error = AX;
        set_errno_from_dos(error);
        return error & 0xFF;
    }
    set_data_word(done, AX);
    return 0;
}

/* _dos_read / _dos_write (done: a near pointer to the count transferred) */
NATIVE_FAR uint16_t crt_dos_read_native(uint16_t handle, FarPointer buffer, uint16_t count, uint16_t done)
{
    return dos_transfer(0x3F, handle, buffer, count, done);
}

NATIVE_FAR uint16_t crt_dos_write_native(uint16_t handle, FarPointer buffer, uint16_t count, uint16_t done)
{
    return dos_transfer(0x40, handle, buffer, count, done);
}

NATIVE_FAR uint16_t crt_remove_native(uint16_t name)
{
    AH = 0x41;
    DX = name;
    return dos_call() ? io_fail(AX) : 0;
}

/* _dos_findfirst / _dos_findnext: through the caller's find_t as the DTA, the DTA restored after. */
static void dos_find(uint8_t function, uint16_t name, uint16_t attributes, uint16_t find)
{
    uint16_t ds = DS;
    AH = 0x2F;
    dos_call();
    uint16_t dta_segment = ES, dta_offset = BX;
    AH = 0x1A;
    DX = find;
    dos_call();
    AH = function;
    if (function == 0x4E) {
        DX = name;
        CX = attributes;
    }
    int failed = dos_call();
    uint16_t result = AX;
    DS = dta_segment;
    DX = dta_offset;
    AH = 0x1A;
    dos_call();
    DS = ds;
    if (failed) {
        set_errno_from_dos(result);
        AX = result & 0xFF;
    } else {
        AX = 0;
    }
}

NATIVE_FAR uint16_t crt_dos_findfirst_native(uint16_t name, uint16_t attributes, uint16_t find)
{
    dos_find(0x4E, name, attributes, find);
    return AX;
}

NATIVE_FAR uint16_t crt_dos_findnext_native(uint16_t find)
{
    dos_find(0x4F, 0, 0, find);
    return AX;
}

/* ---- the near heap ---- */

/* The search of _nmalloc (0d1d:2922, registers: BX the heap, CX the size, rounded up to even):
 * first fit from the rover, joining free blocks on the way, up to the end, then from the start up
 * to the rover. A block is a word (its size, bit 0 set if free) and the data. Found: the block's
 * data in AX and SI, DX the data segment, DI past the block (the new rover). Not found (the carry
 * flag): the rover back at the start (also in AX), DI the last free block looked at in the last
 * pass (or 0), which the heap's growing uses. */
static int heap_search_registers(void)
{
    uint16_t heap = BX, size = (uint16_t)((CX + 1) & ~1u), word, joined;
    uint16_t at = data_word((uint16_t)(heap + 8)), limit = data_word((uint16_t)(heap + 10)), last_free = 0;
    CX = size;
    for (;;) {
        word = data_word(at);
        at = (uint16_t)(at + 2);
        if (word & 1) {
            /* free: joined with the free blocks after it while it is too small */
            last_free = at;
            for (;;) {
                word--;
                if (word >= size)
                    goto found;
                uint32_t next = (uint32_t)at + word;
                at = (uint16_t)next;
                if (next > 0xFFFF)
                    goto fail;
                joined = word;
                word = data_word(at);
                at = (uint16_t)(at + 2);
                if (!(word & 1))
                    break;
                word = (uint16_t)(joined + word + 2);
                at = last_free;
                set_data_word((uint16_t)(at - 2), word);
            }
        }
        /* in use (or the end's marker): past it, or to the second pass at the limit */
        DX = (uint16_t)(at - 2);
        if (DX >= limit) {
            if (limit & 1)
                goto fail;
            at = data_word((uint16_t)(heap + 6));
            limit = data_word((uint16_t)(heap + 8));
            if (limit == at)
                goto fail;
            limit--;
            last_free = 0;
            continue;
        }
        uint32_t next = (uint32_t)at + word;
        at = (uint16_t)next;
        if (next > 0xFFFF)
            goto fail;
    }
found:
    set_data_word((uint16_t)(at - 2), size);
    if (word != size)
        set_data_word((uint16_t)(last_free + size), (uint16_t)(word - size - 1));
    DI = (uint16_t)(last_free + size);
    set_data_word((uint16_t)(heap + 8), DI);
    SI = at;
    AX = at;
    DX = DS;
    return 0;
fail:
    AX = data_word((uint16_t)(heap + 6));
    set_data_word((uint16_t)(heap + 8), AX);
    SI = at;
    DI = last_free;
    return 1;
}

LIFTED_NEAR(crt_heap_search) /* registers: BX the heap, CX the size; carry: no room */
{
    return_carry(heap_search_registers());
}

/* The search from C: the block, or 0; *last_free as the search leaves DI. The registers kept. */
static uint16_t heap_search(uint16_t heap, uint16_t size, uint16_t *last_free)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, si = SI, di = DI;
    BX = heap;
    CX = size;
    uint16_t block = heap_search_registers() ? 0 : AX;
    *last_free = DI;
    AX = ax;
    BX = bx;
    CX = cx;
    DX = dx;
    SI = si;
    DI = di;
    return block;
}

/* The heap's last block before its end marker (0xfffe), from the rover (or the start if the rover
 * is at the end): its header (the original's register routine at 0d1d:221b leaves it in SI). */
static uint16_t heap_last_block(uint16_t heap)
{
    uint16_t at = data_word((uint16_t)(heap + 8)), data = DI;
    if (at == data_word((uint16_t)(heap + 10)))
        at = data_word((uint16_t)(heap + 6));
    for (;;) {
        uint16_t word = data_word(at);
        at = (uint16_t)(at + 2);
        if (word == 0xFFFE)
            break;
        data = at;
        at = (uint16_t)(at + (word & 0xFFFE));
    }
    AX = 0xFFFE;
    return (uint16_t)(data - 2);
}

LIFTED_NEAR(crt_heap_last_block) /* registers: BX the heap; the block's header in SI */
{
    SI = heap_last_block(BX);
}

/* DOS's setblock (4ah) to make the heap end at AX (0d1d:21ca); DX is left at the new end (less
 * one where the heap is in the data segment, whose top it records). The carry flag: no room. */
static int heap_set_end(uint16_t heap)
{
    int in_data = data_byte((uint16_t)(heap + 2)) & 4;
    DX = AX;
    if (in_data) {
        DX--;
        SI = (uint16_t)(data_word((uint16_t)(heap + 4)) - 1);
        if (DX >= SI && data_word((uint16_t)(heap - 2)) >= DX)
            return 0;   /* the data segment's block is already that large */
        DX++;
    }
    uint16_t cx = CX;
    SI = DS;
    ES = SI;
    CL = 4;
    AX = (uint16_t)(AX >> 4);
    if (!AX)
        AX = 0x1000;
    if (in_data) {
        AX = (uint16_t)(AX + SI);
        BX = data_word(CRT_PSP);
        AX = (uint16_t)(AX - BX);
        ES = BX;
    }
    BX = AX;
    AH = 0x4A;
    int failed = dos_call();
    CX = cx;
    BX = heap;
    if (failed)
        return 1;
    AX = DX;
    if (in_data) {
        DX--;
        set_data_word((uint16_t)(heap - 2), DX);
    }
    return 0;
}

LIFTED_NEAR(crt_heap_grow_dos_block) /* registers: BX the heap, AX its new end; carry: no room */
{
    return_carry(heap_set_end(BX));
}

/* The heap grown from DOS for a block of CX bytes (0d1d:213e): BX the heap's descriptor, DI the
 * last free block the search saw. The end moves up by a multiple of _amblksiz (or of 16 bytes if
 * DOS has not that much), a free block and the end's marker are put there. The carry flag: no
 * room. CX and DI are kept. */
static int heap_grow(void)
{
    uint16_t heap = BX, cx = CX, di = DI;
    int failed = 1;
    if (!(data_byte((uint16_t)(heap + 2)) & 1))
        goto done;
    SI = heap_last_block(heap);
    DI = SI;
    AX = data_word(SI);
    if (AX & 1)
        CX = (uint16_t)(CX - AX - 1);
    CX = (uint16_t)(CX + 2);
    SI = data_word((uint16_t)(heap + 4));
    if (!SI)
        goto done;
    uint32_t end = (uint32_t)CX + SI;
    CX = (uint16_t)end;
    if (end > 0xFFFF) {
        AX = 0;
        DX = 0xFFF0;
        if (CX)
            goto done;
        goto set_end;
    }
    ES = SS;
    AX = data_word(BLOCK_SIZE);
    if (AX != 0x2000) {
        /* the largest power of two below _amblksiz, doubled (at least 16) */
        DX = 0x8000;
        while (DX >= AX && (DX >>= 1))
            ;
        if (DX && DX >= 8) {
            DX = (uint16_t)(DX << 1);
            AX = DX;
        } else {
            AX = 0x10;
        }
    }
    for (;;) {
        AX--;
        DX = AX;
        end = (uint32_t)AX + CX;
        AX = end > 0xFFFF ? 0 : (uint16_t)end;
        DX = (uint16_t)~DX;
        AX &= DX;
    set_end:
        {
            uint16_t dx = DX;
            int no_room = heap_set_end(heap);
            DX = dx;
            if (!no_room)
                break;
        }
        if (DX == 0xFFF0)
            goto done;
        AX = 0x10;
    }
    DX = (uint16_t)(AX - data_word((uint16_t)(heap + 4)));
    set_data_word((uint16_t)(heap + 4), AX);
    set_data_word((uint16_t)(heap + 8), DI);
    SI = data_word((uint16_t)(heap + 10));
    set_data_word(SI, (uint16_t)(DX - 1));
    SI = (uint16_t)(SI + DX);
    set_data_word(SI, 0xFFFE);
    set_data_word((uint16_t)(heap + 10), SI);
    failed = 0;
done:
    DI = di;
    CX = cx;
    return failed;
}

LIFTED_NEAR(crt_heap_grow) /* registers: BX the heap, CX the size, DI the last free block; carry: no room */
{
    return_carry(heap_grow());
    return_nothing();
}

/* The heap's free bytes (0d1d:24c6, registers: BX the heap, AX a block size or -1), its free blocks
 * joined first: their total in DX, the largest in CX, and in AX (and DI) how many blocks of the
 * size (with their headers) they could give. */
NATIVE_NEAR_REGISTERS(BX, AX) uint16_t crt_heap_free_total_native(uint16_t heap, uint16_t per)
{
    CX = 0xFFFE;
    call_near_function(crt_heap_search, 0);
    uint16_t at = data_word((uint16_t)(heap + 6)), largest = 0, total = 0, count = 0;
    if (per != 0xFFFF)
        per = (uint16_t)((per + 3) & ~1u);
    cpu.df = 0;
    for (;;) {
        uint16_t word = data_word(at);
        at = (uint16_t)(at + 2);
        if (word & 1) {
            word--;
            total = (uint16_t)(total + word);
            if (word >= largest)
                largest = word;
            if (per != 0xFFFF) {
                if (!per) {
                    cpu_int(0);     /* (div by 0: the divide error) */
                    return AX;
                }
                count = (uint16_t)(count + word / per);
            }
        }
        if (word == 0xFFFE)
            break;
        at = (uint16_t)(at + word);
    }
    BX = heap;      /* (the registers left as the original leaves them) */
    CX = largest;
    DX = total;
    SI = at;
    DI = count;
    return count;
}

/* The room above the heap's end in the data segment's block (0d1d:2510, BX the heap); the
 * heap's end - 1 left in DX. */
NATIVE_NEAR_REGISTERS(BX) uint16_t crt_heap_room_to_grow_native(uint16_t heap)
{
    uint16_t above = (uint16_t)(data_word((uint16_t)(heap - 2)) - 2);
    DX = (uint16_t)(data_word((uint16_t)(heap + 4)) - 1);
    return above > DX ? (uint16_t)(above - DX) : 0;
}

/* _memmax: the largest block malloc could give, the heap's free blocks joined first (a search
 * for 0xfffe bytes, which fails), or the room left above the heap's end (with the free block
 * before it) if larger. */
/* (the registers left as the original leaves them) */
NATIVE_FAR uint16_t crt_memmax_native(void)
{
    uint16_t si = SI, di = DI, last_free;
    heap_search(NEAR_HEAP, 0xFFFE, &last_free);
    uint16_t at = data_word(NEAR_HEAP + 6), largest = 0, total = 0;
    for (;;) {
        uint16_t word = data_word(at);
        at = (uint16_t)(at + 2);
        if (word & 1) {
            word--;
            total = (uint16_t)(total + word);
            if (word >= largest)
                largest = word;
        }
        if (word == 0xFFFE)
            break;
        at = (uint16_t)(at + word);
    }
    uint16_t above = (uint16_t)(data_word(NEAR_HEAP - 2) - 2), end = (uint16_t)(data_word(NEAR_HEAP + 4) - 1);
    uint16_t result = above > end ? (uint16_t)(above - end) : 0;
    if (result) {
        DI = 0;
        uint16_t last = heap_last_block(NEAR_HEAP);
        uint16_t word = data_word(last);
        if (word & 1)
            result = (uint16_t)(result + word - 1 + 2);
    }
    if (result <= largest)
        result = largest;
    BX = NEAR_HEAP;
    CX = largest;
    DX = total;
    SI = si;
    DI = di;
    return result;
}

static uint16_t heap_allocate(uint16_t size)
{
    if (size > 0xFFE8)
        return 0;
    uint16_t rounded = (uint16_t)((size + 1) & ~1);
    uint16_t last_free;
    uint16_t block = heap_search(NEAR_HEAP, rounded, &last_free);
    if (block)
        return block;
    /* more memory for the heap from DOS (the original's register routine) */
    BX = NEAR_HEAP;
    CX = rounded;
    DI = last_free;
    PUSH(0);
    crt_heap_grow();
    if (CF())
        return 0;
    return heap_search(NEAR_HEAP, rounded, &last_free);
}

static void heap_free(uint16_t block)
{
    if (data_word(NEAR_HEAP + 6) >= block)
        return;
    uint16_t header = (uint16_t)(block - 2);
    set_data_byte(header, data_byte(header) | 1);
    if (data_word(NEAR_HEAP + 8) > header)
        set_data_word(NEAR_HEAP + 8, header);
}

NATIVE_FAR uint16_t crt_nmalloc_native(uint16_t size)
{
    uint16_t si = SI, di = DI;
    uint16_t block = heap_allocate(size);
    SI = si;
    DI = di;
    return block;
}

NATIVE_FAR void crt_nfree_native(uint16_t block)
{
    heap_free(block);
}

/* ---- streams ----
 * The helpers take `entry`, the stack pointer at the original's entry, and give the functions
 * they call theirs as the original's pushes leave it. */

/* The stream gets a buffer of 512 bytes, or its one-character buffer. */
static void stream_get_buffer(uint16_t stream)
{
    uint16_t buffer = heap_allocate(0x200);
    uint16_t extra = stream_extra(stream);
    if (buffer) {
        set_stream_flags(stream, stream_flags(stream) | STREAM_MY_BUFFER);
        set_data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE), 0x200);
    } else {
        set_stream_flags(stream, stream_flags(stream) | STREAM_UNBUFFERED);
        set_data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE), 1);
        buffer = (uint16_t)(extra + EXTRA_CHARACTER);
    }
    set_stream_word(stream, FILE_PTR, buffer);
    set_stream_word(stream, FILE_BASE, buffer);
    set_stream_word(stream, FILE_COUNT, 0);
}

/* Returns the stream's buffer pointer (_getbuf is void; the original leaves it in AX). */
NATIVE_NEAR uint16_t crt_getbuf_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t si = SI, di = DI;
    stream_get_buffer(stream);
    SI = si;
    DI = di;
    leave(entry);
    return stream_word(stream, FILE_PTR);
}

static void stream_free_buffer(uint16_t stream)
{
    uint8_t flags = stream_flags(stream);
    if ((flags & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE)) && (flags & STREAM_MY_BUFFER)) {
        heap_free(stream_word(stream, FILE_BASE));
        set_stream_flags(stream, stream_flags(stream) & (uint8_t)~STREAM_MY_BUFFER);
        set_stream_word(stream, FILE_BASE, 0);
        set_stream_word(stream, FILE_PTR, 0);
        set_stream_word(stream, FILE_COUNT, 0);
    }
}

NATIVE_NEAR void crt_freebuf_native(uint16_t stream)
{
    stream_free_buffer(stream);
}

/* _filbuf: the buffer filled from the file; its first character, or -1 (EOF or error). */
static uint16_t stream_fill(uint16_t stream, uint16_t entry)
{
    uint8_t flags = stream_flags(stream);
    if (!(flags & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE)) || (flags & STREAM_STRING))
        return 0xFFFF;
    if (flags & STREAM_WRITE) {
        set_stream_flags(stream, flags | STREAM_ERROR);
        return 0xFFFF;
    }
    flags |= STREAM_READ;
    set_stream_flags(stream, flags);
    if (!(flags & (STREAM_UNBUFFERED | STREAM_MY_BUFFER)) && !(extra_flags(stream) & EXTRA_USER_BUFFER))
        stream_get_buffer(stream);
    uint16_t base = stream_word(stream, FILE_BASE);
    set_stream_word(stream, FILE_PTR, base);
    uint16_t handle = stream_handle(stream);
    uint16_t got = io_read(handle, base, extra_buffer_size(stream), (uint16_t)(entry - 16));
    if (got == 0 || got == 0xFFFF) {
        set_stream_flags(stream, stream_flags(stream) | (got ? STREAM_ERROR : STREAM_EOF));
        set_stream_word(stream, FILE_COUNT, 0);
        return 0xFFFF;
    }
    if ((handle_flags(handle) & (HANDLE_TEXT | HANDLE_EOF)) == (HANDLE_TEXT | HANDLE_EOF) &&
        !(stream_flags(stream) & (STREAM_READ_WRITE | STREAM_WRITE)))
        set_data_byte(stream_extra(stream), extra_flags(stream) | EXTRA_CR_AT_END);
    set_stream_word(stream, FILE_COUNT, (uint16_t)(got - 1));
    uint16_t p = stream_word(stream, FILE_PTR);
    set_stream_word(stream, FILE_PTR, (uint16_t)(p + 1));
    return data_byte(p);
}

NATIVE_FAR uint16_t crt_filbuf_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = stream_fill(stream, entry);
    leave(entry);
    return result;
}

/* _flsbuf: the buffer written out and the character (its argument, on the stack) put in it;
 * the character, or -1. */
static uint16_t stream_flush_put(uint16_t stream, uint16_t entry)
{
    uint16_t character = (uint16_t)(entry + 4);
    uint8_t flags = stream_flags(stream);
    if (!(flags & (STREAM_WRITE | STREAM_READ_WRITE)) || (flags & STREAM_STRING))
        goto fail;
    set_stream_word(stream, FILE_COUNT, 0);
    if (flags & STREAM_READ) {
        if (!(flags & STREAM_EOF))
            goto fail;
        set_stream_word(stream, FILE_PTR, stream_word(stream, FILE_BASE));
        flags &= (uint8_t)~STREAM_READ;
    }
    flags = (uint8_t)((flags | STREAM_WRITE) & ~STREAM_EOF);
    set_stream_flags(stream, flags);
    uint16_t handle = stream_handle(stream);
    int buffered;
    if (flags & STREAM_MY_BUFFER)
        buffered = 1;
    else if (flags & STREAM_UNBUFFERED)
        buffered = 0;
    else if (extra_flags(stream) & EXTRA_USER_BUFFER)
        buffered = 1;
    else if ((stream == STDOUT || stream == STDERR || stream == STDPRN) && (handle_flags(handle) & HANDLE_DEVICE))
        buffered = 0;
    else {
        stream_get_buffer(stream);
        buffered = (stream_flags(stream) & STREAM_MY_BUFFER) != 0;
    }
    uint16_t written, wanted;
    if (!buffered) {
        written = io_write(handle, character, 1, (uint16_t)(entry - 16));
        wanted = 1;
    } else {
        uint16_t base = stream_word(stream, FILE_BASE);
        wanted = (uint16_t)(stream_word(stream, FILE_PTR) - base);
        set_stream_word(stream, FILE_PTR, (uint16_t)(base + 1));
        set_stream_word(stream, FILE_COUNT, (uint16_t)(extra_buffer_size(stream) - 1));
        if (wanted) {
            written = io_write(handle, base, wanted, (uint16_t)(entry - 18));
        } else {
            written = 0;
            if (handle_flags(handle) & HANDLE_APPEND)
                io_seek(handle, 0, 2);
        }
        set_data_byte(stream_word(stream, FILE_BASE), data_byte(character));
    }
    if (written != wanted)
        goto fail;
    return data_byte(character);
fail:
    set_stream_flags(stream, stream_flags(stream) | STREAM_ERROR);
    return 0xFFFF;
}

/* _flsbuf called with the stack pointer `entry` and the character c pushed as its argument. */
static uint16_t stream_flush_put_value(uint16_t c, uint16_t stream, uint16_t entry)
{
    WW(SS, (uint16_t)(entry + 4), c);
    WW(SS, (uint16_t)(entry + 6), stream);
    return stream_flush_put(stream, entry);
}

/* (stream_flush_put reads c in the call's frame) */
NATIVE_FAR uint16_t crt_flsbuf_native(uint16_t c, uint16_t stream)
{
    (void)c;
    uint16_t entry = enter();
    uint16_t result = stream_flush_put(stream, entry);
    leave(entry);
    return result;
}

static uint16_t stream_flush(uint16_t stream, uint16_t entry);

/* _flsall: every open stream flushed; their count (count_them == 1) or 0 / -1 on an error. */
static uint16_t flush_all(uint16_t count_them, uint16_t entry)
{
    uint16_t count = 0, result = 0;
    for (uint16_t stream = CRT_IOB; stream <= data_word(LAST_STREAM); stream = (uint16_t)(stream + 8))
        if (stream_flags(stream) & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE)) {
            if (stream_flush(stream, (uint16_t)(entry - 14)) == 0xFFFF)
                result = 0xFFFF;
            else
                count++;
        }
    return count_them == 1 ? count : result;
}

NATIVE_NEAR_POPPING() uint16_t crt_flush_all_native(uint16_t count_them)
{
    uint16_t entry = enter();
    uint16_t result = flush_all(count_them, (uint16_t)(entry - 2));   /* (as a far entry: the return address is 2 bytes) */
    leave(entry);
    return result;
}

/* fflush: 0, or -1 if the buffer could not be written. */
static uint16_t stream_flush(uint16_t stream, uint16_t entry)
{
    if (!stream)
        return flush_all(0, (uint16_t)(entry - 12 - 2));
    uint16_t result = 0;
    uint8_t flags = stream_flags(stream);
    if ((flags & (STREAM_READ | STREAM_WRITE)) == STREAM_WRITE &&
        ((flags & STREAM_MY_BUFFER) || (extra_flags(stream) & EXTRA_USER_BUFFER))) {
        int16_t n = (int16_t)(stream_word(stream, FILE_PTR) - stream_word(stream, FILE_BASE));
        if (n > 0) {
            uint16_t written = io_write(stream_handle(stream), stream_word(stream, FILE_BASE), (uint16_t)n,
                                        (uint16_t)(entry - 18));
            if (written != (uint16_t)n) {
                set_stream_flags(stream, stream_flags(stream) | STREAM_ERROR);
                result = 0xFFFF;
            }
        }
    }
    set_stream_word(stream, FILE_PTR, stream_word(stream, FILE_BASE));
    set_stream_word(stream, FILE_COUNT, 0);
    return result;
}

NATIVE_FAR uint16_t crt_fflush_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = stream_flush(stream, entry);
    leave(entry);
    return result;
}

/* _stbuf: a temporary buffer for stdout, stderr or stdprn during printf; 1 if given. */
static uint16_t stream_temp_buffer(uint16_t stream)
{
    uint16_t slot;
    if (stream == STDOUT)
        slot = STDIO_BUFFERS;
    else if (stream == STDERR)
        slot = STDIO_BUFFERS + 2;
    else if (stream == STDPRN)
        slot = STDIO_BUFFERS + 4;
    else
        return 0;
    if ((stream_flags(stream) & (STREAM_UNBUFFERED | STREAM_MY_BUFFER)) || (extra_flags(stream) & EXTRA_USER_BUFFER))
        return 0;
    uint16_t buffer = data_word(slot);
    if (!buffer) {
        buffer = heap_allocate(0x200);
        if (!buffer)
            return 0;
        set_data_word(slot, buffer);
    }
    uint16_t extra = stream_extra(stream);
    set_stream_word(stream, FILE_BASE, buffer);
    set_stream_word(stream, FILE_PTR, buffer);
    set_stream_word(stream, FILE_COUNT, 0x200);
    set_data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE), 0x200);
    set_stream_flags(stream, stream_flags(stream) | STREAM_WRITE);
    set_data_byte(extra, EXTRA_TEMP_BUFFER | EXTRA_USER_BUFFER);
    return 1;
}

NATIVE_NEAR uint16_t crt_stbuf_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t si = SI, di = DI;
    uint16_t result = stream_temp_buffer(stream);
    SI = si;
    DI = di;
    leave(entry);
    return result;
}

/* _ftbuf: the temporary buffer written out and, if `release`, given back. */
static void stream_end_temp_buffer(uint16_t release, uint16_t stream, uint16_t entry)
{
    uint16_t extra = stream_extra(stream);
    if ((data_byte(extra) & EXTRA_TEMP_BUFFER) && (handle_flags(stream_handle(stream)) & HANDLE_DEVICE)) {
        stream_flush(stream, (uint16_t)(entry - 10));
        if (release) {
            set_data_byte(extra, 0);
            set_data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE), 0);
            set_stream_word(stream, FILE_PTR, 0);
            set_stream_word(stream, FILE_BASE, 0);
        }
    }
}

NATIVE_NEAR void crt_ftbuf_native(uint16_t release, uint16_t stream)
{
    uint16_t entry = enter();
    stream_end_temp_buffer(release, stream, (uint16_t)(entry - 2));
    leave(entry);
}

static uint16_t get_stream(void)
{
    for (uint16_t stream = CRT_IOB; stream <= data_word(LAST_STREAM); stream = (uint16_t)(stream + 8))
        if (!(stream_flags(stream) & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE))) {
            set_stream_word(stream, FILE_COUNT, 0);
            set_stream_flags(stream, 0);
            set_stream_word(stream, FILE_BASE, 0);
            set_stream_word(stream, FILE_PTR, 0);
            set_data_byte((uint16_t)(stream + FILE_HANDLE), 0xFF);
            return stream;
        }
    return 0;
}

/* A free FILE record, cleared. */
NATIVE_FAR uint16_t crt_getstream_native(void)
{
    return get_stream();
}

/* ---- sopen ----
 * sopen(name, oflag, shflag, pmode) at 0d1d:2746: DOS's open (3dh) with the access and sharing
 * modes, or its create (3ch) for O_CREAT, then the handle's flags in _osfile. It works on the
 * registers as the original does (a create's attribute and AL, the length of a zero-byte write
 * come from the DOS call before), so the DOS calls it makes are the original's. */
enum {
    O_RDWR = 0x0002, O_APPEND = 0x0008, O_CREAT = 0x0100, O_TRUNC = 0x0200, O_EXCL = 0x0400,
    O_TEXT = 0x4000, O_BINARY = 0x8000,
    FILE_MODE_HIGH = 0x2B01,    /* byte: _fmode's high byte (0x80: binary by default) */
    UMASK = 0x27AE,             /* word: _umask */
    HANDLE_OPEN = 0x01, HANDLE_READ_ONLY = 0x10,
    EEXIST = 0x11, EMFILE = 0x18,
};

/* _umask applied to the permission mode (CX): DOS's attribute in CX, read-only unless writable
 * (0d1d:28f1). */
LIFTED_NEAR(crt_sopen_attribute) /* registers: CX the permission mode */
{
    AX = (uint16_t)(~data_word(UMASK) & CX);
    CX = 0;
    if (!(AL & 0x80))
        CL |= 1;
}

static uint16_t file_open_shared(uint16_t entry)
{
    uint16_t frame = (uint16_t)(entry - 2);   /* the original's BP */
    uint16_t name = arg_far_at(entry, 0), oflag = arg_far_at(entry, 1);
    uint8_t share = 0, text = 0, existed;
    if (data_byte(DOS_MAJOR_VERSION) >= 3)
        share = (uint8_t)arg_far_at(entry, 2);
    set_arg_far_at(entry, 2, arg_far_at(entry, 3));   /* pmode, where the original keeps it */
    BH = share;
    AX = CX = oflag;
    if (!(oflag & O_BINARY) && ((oflag & O_TEXT) || !(data_byte(FILE_MODE_HIGH) & 0x80)))
        text = HANDLE_TEXT;
    DX = name;
    AL = (uint8_t)((AL & 3) | share);
    AH = 0x3D;
    if (dos_call()) {
        if (AX != 2 || !(CX & O_CREAT))
            return io_fail(AX);
        /* not there: created */
        existed = 0;
        CX = arg_far_at(entry, 2);
        call_near_function(crt_sopen_attribute, 0);
        set_arg_far_at(entry, 2, CX);
        if (share || !(oflag & O_RDWR))
            CL &= 0xFE;
        goto create;
    }
    {
        uint16_t handle = AX;
        AX = BX;
        BX = handle;
    }
    if ((CX & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL)) {
        AH = 0x3E;
        dos_call();
        return io_fail(EEXIST << 8);
    }
    existed = 1;
    AX = 0x4400;
    dos_call();
    if (DL & 0x80)
        text |= HANDLE_DEVICE;
    if (!(text & HANDLE_DEVICE)) {
        if (oflag & O_TRUNC) {
            if (oflag & 3) {
                CX = 0;
                AH = 0x40;
                dos_call();
                goto opened;
            }
            AH = 0x3E;
            dos_call();
            DX = name;
            AX = 0x4300;
            dos_call();
            goto create;
        }
        if ((text & HANDLE_TEXT) && (oflag & O_RDWR)) {
            /* a ^Z at the end of a text file opened for update is removed */
            uint16_t last = (uint16_t)(frame - 1);
            CX = DX = 0xFFFF;
            AX = 0x4202;
            dos_call();
            CX = (uint16_t)-CX;
            DX = last;
            AH = 0x3F;
            dos_call();
            if (AX && data_byte(last) == 0x1A) {
                CX = (uint16_t)-CX;
                DX = CX;
                AX = 0x4202;
                dos_call();
                CX = 0;
                AH = 0x40;
                dos_call();
            }
            CX = DX = 0;
            AX = 0x4200;
            dos_call();
        }
    }
    goto opened;
create:
    DX = name;
    AH = 0x3C;
    if (dos_call())
        return io_fail(AX);
    {
        uint16_t handle = AX;
        AX = BX;
        BX = handle;
    }
    if (share || !(oflag & O_RDWR)) {
        /* created read-only or shared: opened again with the modes asked for */
        AH = 0x3E;
        dos_call();
        AL = (uint8_t)((oflag & 3) | share);
        DX = name;
        AH = 0x3D;
        if (dos_call())
            return io_fail(AX);
        {
            uint16_t handle = AX;
            AX = BX;
            BX = handle;
        }
        if (!existed && (arg_far_at(entry, 2) & 1)) {
            CL |= 1;
            DX = name;
            AX = 0x4301;
            if (dos_call())
                return io_fail(AX);
        }
    }
opened:
    if (text & HANDLE_DEVICE) {
        CL = 0;
    } else {
        DX = name;
        AX = 0x4300;
        dos_call();
        AX = CX & 1;
        CL = AX ? HANDLE_READ_ONLY : 0;
        if (oflag & O_APPEND)
            CL |= HANDLE_APPEND;
    }
    if (BX >= data_word(HANDLE_COUNT)) {
        AH = 0x3E;
        dos_call();
        return io_fail(EMFILE << 8);
    }
    CL = (uint8_t)(CL | text | HANDLE_OPEN);
    set_handle_flags(BX, CL);
    return BX;
}

/* (file_open_shared reads the arguments in the call's frame) */
NATIVE_FAR uint16_t crt_sopen_native(uint16_t name, uint16_t oflag, uint16_t shflag, uint16_t pmode)
{
    (void)name, (void)oflag, (void)shflag, (void)pmode;
    uint16_t entry = enter();
    uint16_t result = file_open_shared(entry);
    leave(entry);
    return result;
}

/* _openfile: the stream opened on the file (sopen) with the mode string's flags; 0 on failure.
 * The mode pointer is left past what was read of it (the original advances its argument). */
static uint16_t stream_open(uint16_t name, uint16_t *mode, uint16_t share, uint16_t stream)
{
    uint16_t open_flags;
    uint8_t flags;
    switch (data_byte(*mode)) {
    case 'r': open_flags = 0; flags = STREAM_READ; break;
    case 'w': open_flags = 0x301; flags = STREAM_WRITE; break;
    case 'a': open_flags = 0x109; flags = STREAM_WRITE; break;
    default: return 0;
    }
    for (int more = 1;;) {
        (*mode)++;
        uint8_t c = data_byte(*mode);
        if (!c || !more)
            break;
        if (c == '+' && !(open_flags & 2)) {
            open_flags = (uint16_t)((open_flags | 2) & ~1);
            flags = STREAM_READ_WRITE;
        } else if ((c == 't' || c == 'b') && !(open_flags & 0xC000)) {
            open_flags |= c == 't' ? 0x4000 : 0x8000;
        } else {
            more = 0;
        }
    }
    int16_t handle = (int16_t)c_crt_sopen(name, open_flags, share, 0x1A4);
    if (handle < 0)
        return 0;
    set_data_word(OPEN_STREAM_COUNT, (uint16_t)(data_word(OPEN_STREAM_COUNT) + 1));
    uint16_t extra = stream_extra(stream);
    set_stream_flags(stream, flags);
    set_data_byte(extra, 0);
    set_stream_word(stream, FILE_COUNT, 0);
    set_data_word((uint16_t)(extra + EXTRA_TEMP_NUMBER), 0);
    set_stream_word(stream, FILE_PTR, 0);
    set_stream_word(stream, FILE_BASE, 0);
    set_data_byte((uint16_t)(stream + FILE_HANDLE), (uint8_t)handle);
    return stream;
}

/* (the mode pointer moved on in its argument, in the call's frame, as the original) */
NATIVE_FAR uint16_t crt_openfile_native(uint16_t name, uint16_t mode, uint16_t share, uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = stream_open(name, &mode, share, stream);
    set_arg_far_at(entry, 1, mode);
    leave(entry);
    return result;
}

static uint16_t stream_share_open(uint16_t name, uint16_t mode, uint16_t share)
{
    uint16_t stream = get_stream();
    if (!stream)
        return 0;
    return stream_open(name, &mode, share, stream);
}

NATIVE_FAR uint16_t crt_fsopen_native(uint16_t name, uint16_t mode, uint16_t share)
{
    uint16_t entry = enter();
    uint16_t stream = stream_share_open(name, mode, share);
    leave(entry);
    return stream;
}

NATIVE_FAR uint16_t crt_fopen_native(uint16_t name, uint16_t mode)
{
    uint16_t entry = enter();
    uint16_t stream = stream_share_open(name, mode, 0);
    leave(entry);
    return stream;
}

NATIVE_FAR uint16_t crt_fclose_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = 0xFFFF;
    uint8_t flags = stream_flags(stream);
    /* the original's frame: the name of a temporary file is built in it */
    uint16_t name = (uint16_t)(entry - 2 - 0x0E);
    if (!(flags & STREAM_STRING) && (flags & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE))) {
        result = stream_flush(stream, (uint16_t)(entry - 0x1A));
        uint16_t temp_number = data_word((uint16_t)(stream_extra(stream) + EXTRA_TEMP_NUMBER));
        stream_free_buffer(stream);
        if ((int16_t)io_close(stream_handle(stream)) < 0) {
            result = 0xFFFF;
        } else if (temp_number) {
            uint16_t i = 0, digits;
            do
                set_data_byte((uint16_t)(name + i), data_byte((uint16_t)(TEMP_DIRECTORY + i)));
            while (data_byte((uint16_t)(TEMP_DIRECTORY + i++)));
            digits = (uint16_t)(name + 2);
            if (data_byte(name) != '\\') {
                uint16_t end = (uint16_t)(name + i - 1);
                i = 0;
                do
                    set_data_byte((uint16_t)(end + i), data_byte((uint16_t)(TEMP_SEPARATOR + i)));
                while (data_byte((uint16_t)(TEMP_SEPARATOR + i++)));
            } else {
                digits--;
            }
            c_crt_itoa(temp_number, digits, 10);
            AH = 0x41;
            DX = name;
            if (dos_call()) {
                io_fail(AX);
                result = 0xFFFF;
            }
        }
    }
    set_stream_flags(stream, 0);
    leave(entry);
    return result;
}

/* fread: from the buffer, whole buffers straight from the file, the rest through _filbuf. */
NATIVE_FAR uint16_t crt_fread_native(uint16_t buffer, uint16_t size, uint16_t count, uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t total = (uint16_t)(size * count), left = total;
    if (!total) {
        leave(entry);
        return 0;
    }
    uint16_t chunk = stream_buffered(stream) ? extra_buffer_size(stream) : 0x200;
    while (left) {
        uint16_t buffered = stream_word(stream, FILE_COUNT);
        if (stream_buffered(stream) && buffered) {
            uint16_t n = buffered > left ? left : buffered;
            uint16_t p = stream_word(stream, FILE_PTR);
            move_data(buffer, p, n);
            left = (uint16_t)(left - n);
            set_stream_word(stream, FILE_COUNT, (uint16_t)(buffered - n));
            buffer = (uint16_t)(buffer + n);
            set_stream_word(stream, FILE_PTR, (uint16_t)(p + n));
        } else if (left >= chunk) {
            uint16_t got = io_read(stream_handle(stream), buffer, (uint16_t)(left - left % chunk), (uint16_t)(entry - 24));
            if (!got) {
                set_stream_flags(stream, stream_flags(stream) | STREAM_EOF);
                break;
            }
            if (got == 0xFFFF) {
                set_stream_flags(stream, stream_flags(stream) | STREAM_ERROR);
                break;
            }
            left = (uint16_t)(left - got);
            buffer = (uint16_t)(buffer + got);
        } else {
            uint16_t c = stream_fill(stream, (uint16_t)(entry - 20));
            if (c == 0xFFFF)
                break;
            set_data_byte(buffer++, (uint8_t)c);
            left--;
            chunk = extra_buffer_size(stream);
        }
    }
    leave(entry);
    return left ? (uint16_t)((uint16_t)(total - left) / size) : count;
}

/* fwrite: into the buffer, whole buffers straight to the file, the rest through _flsbuf. */
NATIVE_FAR uint16_t crt_fwrite_native(uint16_t buffer, uint16_t size, uint16_t count, uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t total = (uint16_t)(size * count), left = total;
    if (!total) {
        leave(entry);
        return 0;
    }
    uint16_t chunk = stream_buffered(stream) ? extra_buffer_size(stream) : 0x200;
    while (left) {
        uint16_t room = stream_word(stream, FILE_COUNT);
        int own = (stream_flags(stream) & STREAM_MY_BUFFER) || (extra_flags(stream) & EXTRA_USER_BUFFER);
        if (own && room) {
            uint16_t n = room > left ? left : room;
            uint16_t p = stream_word(stream, FILE_PTR);
            move_data(p, buffer, n);
            left = (uint16_t)(left - n);
            set_stream_word(stream, FILE_COUNT, (uint16_t)(room - n));
            buffer = (uint16_t)(buffer + n);
            set_stream_word(stream, FILE_PTR, (uint16_t)(p + n));
        } else if (left >= chunk) {
            if (own && stream_flush(stream, (uint16_t)(entry - 20)))
                break;
            uint16_t n = (uint16_t)(left - left % chunk);
            uint16_t written = io_write(stream_handle(stream), buffer, n, (uint16_t)(entry - 26));
            if (written == 0xFFFF) {
                set_stream_flags(stream, stream_flags(stream) | STREAM_ERROR);
                break;
            }
            left = (uint16_t)(left - written);
            if (written != n) {
                set_stream_flags(stream, stream_flags(stream) | STREAM_ERROR);
                break;
            }
            buffer = (uint16_t)(buffer + written);
        } else {
            if (stream_flush_put_value(data_byte(buffer), stream, (uint16_t)(entry - 22)) == 0xFFFF)
                break;
            buffer++;
            left--;
            chunk = extra_buffer_size(stream);
            if (!chunk)
                chunk = 1;
        }
    }
    leave(entry);
    return left ? (uint16_t)((uint16_t)(total - left) / size) : count;
}

static uint16_t stream_get(uint16_t stream, uint16_t entry)
{
    uint16_t count = (uint16_t)(stream_word(stream, FILE_COUNT) - 1);
    set_stream_word(stream, FILE_COUNT, count);
    if ((int16_t)count < 0)
        return stream_fill(stream, (uint16_t)(entry - 8));
    uint16_t p = stream_word(stream, FILE_PTR);
    set_stream_word(stream, FILE_PTR, (uint16_t)(p + 1));
    return data_byte(p);
}

NATIVE_FAR uint16_t crt_getc_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t c = stream_get(stream, entry);
    leave(entry);
    return c;
}

static uint16_t stream_put(uint16_t c, uint16_t stream, uint16_t entry)
{
    uint16_t count = (uint16_t)(stream_word(stream, FILE_COUNT) - 1);
    set_stream_word(stream, FILE_COUNT, count);
    if ((int16_t)count < 0)
        return stream_flush_put_value(c, stream, (uint16_t)(entry - 10));
    uint16_t p = stream_word(stream, FILE_PTR);
    set_stream_word(stream, FILE_PTR, (uint16_t)(p + 1));
    set_data_byte(p, (uint8_t)c);
    return (uint8_t)c;
}

NATIVE_FAR uint16_t crt_putc_native(uint16_t c, uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = stream_put(c, stream, entry);
    leave(entry);
    return result;
}

NATIVE_FAR uint16_t crt_putchar_native(uint16_t c)
{
    uint16_t entry = enter();
    uint16_t result = stream_put(c, STDOUT, entry);
    leave(entry);
    return result;
}

NATIVE_FAR uint16_t crt_fgets_native(uint16_t buffer, int16_t n, uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t result = 0;
    if (n > 0) {
        uint16_t left = (uint16_t)(n - 1), out = buffer;
        result = buffer;
        while (left) {
            uint16_t buffered = stream_word(stream, FILE_COUNT);
            if (!buffered) {
                uint16_t c = stream_fill(stream, (uint16_t)(entry - 18));
                if (c == 0xFFFF) {
                    if (out == buffer || (stream_flags(stream) & STREAM_ERROR))
                        result = 0;
                    break;
                }
                set_data_byte(out++, (uint8_t)c);
                if (c == '\n')
                    break;
                left--;
                continue;
            }
            uint16_t most = buffered > left ? left : buffered;
            uint16_t p = stream_word(stream, FILE_PTR), i = 0;
            int newline = 0;
            while (i < most) {
                uint8_t c = data_byte((uint16_t)(p + i++));
                set_data_byte(out++, c);
                if (c == '\n') {
                    newline = 1;
                    break;
                }
            }
            set_stream_word(stream, FILE_PTR, (uint16_t)(p + i));
            set_stream_word(stream, FILE_COUNT, (uint16_t)(buffered - i));
            if (newline)
                break;
            left = (uint16_t)(left - most);
        }
        if (result)
            set_data_byte(out, 0);
    }
    leave(entry);
    return result;
}

/* ftell: the file's position less what is still in the buffer (in text mode counting the
 * CRs dropped from it). */
static uint32_t stream_tell(uint16_t stream)
{
    uint16_t handle = stream_handle(stream), extra = stream_extra(stream);
    if ((int16_t)stream_word(stream, FILE_COUNT) < 0)
        set_stream_word(stream, FILE_COUNT, 0);
    uint32_t position = io_seek(handle, 0, 1);
    if ((int32_t)position < 0)
        return 0xFFFFFFFFu;
    if (!(stream_flags(stream) & STREAM_MY_BUFFER) && !(data_byte(extra) & EXTRA_USER_BUFFER))
        return position - (uint32_t)(int32_t)(int16_t)stream_word(stream, FILE_COUNT);
    uint16_t base = stream_word(stream, FILE_BASE);
    uint16_t offset = (uint16_t)(stream_word(stream, FILE_PTR) - base);
    if (stream_flags(stream) & (STREAM_READ | STREAM_WRITE)) {
        if (handle_flags(handle) & HANDLE_TEXT)
            for (uint16_t p = base; p < stream_word(stream, FILE_PTR); p++)
                if (data_byte(p) == '\n')
                    offset++;
    } else if (!(stream_flags(stream) & STREAM_READ_WRITE)) {
        set_data_word(CRT_ERRNO, EINVAL);
        return 0xFFFFFFFFu;
    }
    if (!position)
        return offset;
    if (stream_flags(stream) & STREAM_READ) {
        if (!stream_word(stream, FILE_COUNT)) {
            offset = 0;
        } else {
            uint16_t in_buffer = (uint16_t)(stream_word(stream, FILE_PTR) - base + stream_word(stream, FILE_COUNT));
            if (handle_flags(handle) & HANDLE_TEXT) {
                if (io_seek(handle, 0, 2) == position) {
                    uint16_t end = (uint16_t)(in_buffer + base);
                    for (uint16_t p = base; p < end; p++)
                        if (data_byte(p) == '\n')
                            in_buffer++;
                    if (data_byte(extra) & EXTRA_CR_AT_END)
                        in_buffer++;
                } else {
                    io_seek(handle, position, 0);
                    in_buffer = data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE));
                    if (handle_flags(handle) & HANDLE_CRLF)
                        in_buffer++;
                }
            }
            position -= in_buffer;
        }
    }
    return position + offset;
}

NATIVE_FAR uint32_t crt_ftell_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint32_t position = stream_tell(stream);
    leave(entry);
    return position;
}

/* fseek; `arguments` (nonzero): the stack pointer at the entry of an fseek whose arguments are
 * updated for SEEK_CUR, as the original's are. */
static uint16_t stream_seek(uint16_t stream, uint32_t offset, uint16_t origin, uint16_t entry, int update_arguments)
{
    if (!(stream_flags(stream) & (STREAM_READ | STREAM_WRITE | STREAM_READ_WRITE)) || (int16_t)origin > 2 ||
        (int16_t)origin < 0) {
        set_data_word(CRT_ERRNO, EINVAL);
        return 0xFFFF;
    }
    set_stream_flags(stream, stream_flags(stream) & (uint8_t)~STREAM_EOF);
    if (origin == 1) {
        offset += stream_tell(stream);
        origin = 0;
        if (update_arguments) {
            set_arg_far_at(entry, 1, (uint16_t)offset);
            set_arg_far_at(entry, 2, (uint16_t)(offset >> 16));
            set_arg_far_at(entry, 3, 0);
        }
    }
    stream_flush(stream, (uint16_t)(entry - 10));
    if (stream_flags(stream) & STREAM_READ_WRITE)
        set_stream_flags(stream, stream_flags(stream) & (uint8_t)~(STREAM_READ | STREAM_WRITE));
    return io_seek(stream_handle(stream), offset, origin) == 0xFFFFFFFFu ? 0xFFFF : 0;
}

NATIVE_FAR uint16_t crt_fseek_native(uint16_t stream, uint32_t offset, uint16_t origin)
{
    uint16_t entry = enter();
    uint16_t result = stream_seek(stream, offset, origin, entry, 1);
    leave(entry);
    return result;
}

NATIVE_FAR uint16_t crt_fsetpos_native(uint16_t stream, uint16_t position)
{
    uint16_t entry = enter();
    uint16_t result = stream_seek(stream, (uint32_t)data_word((uint16_t)(position + 2)) << 16 | data_word(position), 0,
                                  (uint16_t)(entry - 2 - 8 - 4), 0);
    leave(entry);
    return result;
}

NATIVE_FAR uint16_t crt_fgetpos_native(uint16_t stream, uint16_t position)
{
    uint16_t entry = enter();
    uint32_t value = stream_tell(stream);
    leave(entry);
    set_data_word(position, (uint16_t)value);
    set_data_word((uint16_t)(position + 2), (uint16_t)(value >> 16));
    return value == 0xFFFFFFFFu ? 0xFFFF : 0;
}

/* Returns the position's low word (rewind is void; the original leaves it in AX). */
NATIVE_FAR uint16_t crt_rewind_native(uint16_t stream)
{
    uint16_t entry = enter();
    uint16_t handle = stream_handle(stream);
    stream_flush(stream, (uint16_t)(entry - 12));
    set_handle_flags(handle, handle_flags(handle) & (uint8_t)~HANDLE_EOF);
    set_stream_flags(stream, stream_flags(stream) & (uint8_t)~(STREAM_EOF | STREAM_ERROR));
    if (stream_flags(stream) & STREAM_READ_WRITE)
        set_stream_flags(stream, stream_flags(stream) & (uint8_t)~(STREAM_READ | STREAM_WRITE));
    uint32_t position = io_seek(handle, 0, 0);
    leave(entry);
    return (uint16_t)position;
}

/* setvbuf; with `update_arguments` its buffer and size arguments are updated as the original's. */
static uint16_t stream_set_buffer(uint16_t stream, uint16_t buffer, uint16_t mode, uint16_t size, uint16_t entry,
                                  int update_arguments)
{
    if (mode != 4 && (!size || size > 0x7FFF || (mode != 0 && mode != 0x40)))
        return 0xFFFF;
    uint16_t extra = stream_extra(stream);
    stream_flush(stream, (uint16_t)(entry - 14));
    stream_free_buffer(stream);
    if (mode & 4) {
        set_stream_flags(stream, stream_flags(stream) | STREAM_UNBUFFERED);
        set_data_byte(extra, 0);
        buffer = (uint16_t)(extra + EXTRA_CHARACTER);
        size = 1;
    } else if (!buffer) {
        buffer = heap_allocate(size);
        if (update_arguments)
            set_arg_far_at(entry, 1, buffer);
        if (!buffer)
            return 0xFFFF;
        set_stream_flags(stream, (stream_flags(stream) & (uint8_t)~STREAM_UNBUFFERED) | STREAM_MY_BUFFER);
        set_data_byte(extra, 0);
    } else {
        set_data_word(OPEN_STREAM_COUNT, (uint16_t)(data_word(OPEN_STREAM_COUNT) + 1));
        set_stream_flags(stream, stream_flags(stream) & (uint8_t)~(STREAM_UNBUFFERED | STREAM_MY_BUFFER));
        set_data_byte(extra, EXTRA_USER_BUFFER);
    }
    if (update_arguments) {
        set_arg_far_at(entry, 1, buffer);
        set_arg_far_at(entry, 3, size);
    }
    set_data_word((uint16_t)(extra + EXTRA_BUFFER_SIZE), size);
    set_stream_word(stream, FILE_BASE, buffer);
    set_stream_word(stream, FILE_PTR, buffer);
    set_stream_word(stream, FILE_COUNT, 0);
    return 0;
}

NATIVE_FAR uint16_t crt_setvbuf_native(uint16_t stream, uint16_t buffer, uint16_t mode, uint16_t size)
{
    uint16_t entry = enter();
    uint16_t si = SI, di = DI;
    uint16_t result = stream_set_buffer(stream, buffer, mode, size, entry, 1);
    SI = si;
    DI = di;
    leave(entry);
    return result;
}

/* Returns what the original leaves in AX (setbuf is void). */
NATIVE_FAR uint16_t crt_setbuf_native(uint16_t stream, uint16_t buffer)
{
    uint16_t entry = enter();
    uint16_t si = SI, di = DI;
    uint16_t result = buffer ? stream_set_buffer(stream, buffer, 0, 0x200, (uint16_t)(entry - 14), 0)
                             : stream_set_buffer(stream, 0, 4, 0, (uint16_t)(entry - 14), 0);
    SI = si;
    DI = di;
    leave(entry);
    return result;
}

/* ---- printf ----
 * _output (0d1d:196e), the formatter of printf, fprintf and sprintf: a state machine over the
 * format's characters (their classes and the transitions in a table of the data segment), its
 * work areas in its stack frame as the original has them. Floating-point conversions go through
 * the far pointers the floating-point library sets. */

typedef struct {
    uint16_t stream, arguments, frame;      /* frame: the original's bp */
    int16_t count;
    uint16_t flags, width, precision, prefix_length;
    uint8_t radix, letter_offset, capitals;
} Output;

enum {
    FORMAT_PLUS = 0x01, FORMAT_SPACE = 0x02, FORMAT_LEFT = 0x04, FORMAT_ZEROS = 0x08, FORMAT_LONG = 0x10,
    FORMAT_FAR = 0x20, FORMAT_SIGNED = 0x40, FORMAT_ALTERNATE = 0x80, FORMAT_NEGATIVE = 0x100,
    FORMAT_OCTAL_ZERO = 0x200, FORMAT_LONG_DOUBLE = 0x400, FORMAT_SHORT = 0x800, FORMAT_NEAR = 0x1000,
};
enum {
    FLOAT_CONVERT = 0x2AC4, FLOAT_CONVERT_LONG_DOUBLE = 0x2AD8, FLOAT_FORCE_POINT = 0x2AD0,
    FLOAT_STRIP_ZEROS = 0x2AC8,
};

/* A character into the stream (putc; _flsbuf when the buffer is full): 0, or -1. */
static uint16_t output_put(Output *o, uint8_t c)
{
    uint16_t stream = o->stream;
    uint16_t count = (uint16_t)(stream_word(stream, FILE_COUNT) - 1);
    set_stream_word(stream, FILE_COUNT, count);
    if ((int16_t)count >= 0) {
        uint16_t p = stream_word(stream, FILE_PTR);
        set_stream_word(stream, FILE_PTR, (uint16_t)(p + 1));
        set_data_byte(p, c);
        return 0;
    }
    uint16_t result = stream_flush_put_value((uint16_t)(int16_t)(int8_t)c, stream, (uint16_t)(o->frame - 0x18F));
    return result == 0xFFFF ? 0xFFFF : 0;
}

static void output_repeat(Output *o, uint8_t c, uint16_t n)
{
    if (!n)
        return;
    o->count = (int16_t)(o->count + n);
    uint16_t failed = 0;
    while (n--)
        failed |= output_put(o, c);
    if (failed)
        o->count = -1;
}

static void output_bytes(Output *o, FarPointer text, uint16_t n)
{
    if (!n)
        return;
    o->count = (int16_t)(o->count + n);
    uint16_t failed = 0;
    for (uint16_t i = 0; i < n; i++)
        failed |= output_put(o, far_byte(text, i));
    if (failed)
        o->count = -1;
}

static uint16_t output_argument(Output *o)
{
    uint16_t v = data_word(o->arguments);
    o->arguments = (uint16_t)(o->arguments + 2);
    return v;
}

static uint32_t output_long_argument(Output *o)
{
    uint32_t v = (uint32_t)data_word((uint16_t)(o->arguments + 2)) << 16 | data_word(o->arguments);
    o->arguments = (uint16_t)(o->arguments + 4);
    return v;
}

/* A pointer argument: far with F, else near (a null one with a null segment). */
static FarPointer output_pointer_argument(Output *o)
{
    if (o->flags & FORMAT_FAR) {
        uint32_t v = output_long_argument(o);
        return far_pointer((uint16_t)(v >> 16), (uint16_t)v);
    }
    uint16_t offset = output_argument(o);
    return far_pointer(offset ? DS : 0, offset);
}

/* The digits of value, written backwards on the stack ending at `end`, at least `precision` of
 * them; *first is set to the first. Their count. */
static uint16_t output_digits(Output *o, uint32_t value, uint16_t radix, int16_t precision, uint16_t end, uint16_t *first)
{
    uint16_t at = end;
    while (precision > 0 || value) {
        uint8_t digit = (uint8_t)(value % radix + '0');
        value /= radix;
        if (digit > '9')
            digit = (uint8_t)(digit + o->letter_offset);
        WB(SS, at, digit);
        at--;
        precision--;
    }
    *first = (uint16_t)(at + 1);
    return (uint16_t)(end - at);
}

/* The converted text with its sign or prefix and its padding to the width. */
static void output_field(Output *o, FarPointer text, uint16_t length)
{
    uint16_t prefix = (uint16_t)(o->frame - 0x0E);
    if (o->flags & FORMAT_SIGNED) {
        uint8_t sign = (o->flags & FORMAT_NEGATIVE) ? '-' : (o->flags & FORMAT_PLUS) ? '+' : (o->flags & FORMAT_SPACE) ? ' ' : 0;
        if (sign) {
            WB(SS, prefix, sign);
            o->prefix_length = 1;
        }
    }
    int16_t padding = (int16_t)(o->width - length - o->prefix_length);
    if (padding < 0)
        padding = 0;
    if (!(o->flags & (FORMAT_LEFT | FORMAT_ZEROS)))
        output_repeat(o, ' ', (uint16_t)padding);
    output_bytes(o, far_pointer(SS, prefix), o->prefix_length);
    if ((o->flags & FORMAT_ZEROS) && !(o->flags & FORMAT_LEFT))
        output_repeat(o, '0', (uint16_t)padding);
    output_bytes(o, text, length);
    if (o->flags & FORMAT_LEFT)
        output_repeat(o, ' ', (uint16_t)padding);
}

/* A far function of the floating-point library through its pointer in the data segment. */
static void call_far_pointer(uint16_t pointer, int count, const uint16_t *arguments)
{
    for (int i = count - 1; i >= 0; i--)
        PUSH(arguments[i]);
    PUSH(0);    /* the return address: nothing looks at it */
    PUSH(0);
    cpu_call_far(data_word((uint16_t)(pointer + 2)), data_word(pointer));
    SP = (uint16_t)(SP + 2 * count);
}

static void output_conversion(Output *o, uint8_t c)
{
    uint16_t buffer = (uint16_t)(o->frame - 0x171);
    uint16_t number_end = (uint16_t)(o->frame - 0x15);
    switch (c) {
    case 'd': case 'i':
        o->flags |= FORMAT_SIGNED;
        /* fall through */
    case 'u':
        o->radix = 10;
        break;
    case 'X': case 'x':
        o->letter_offset = c == 'X' ? 7 : 0x27;
        if (o->flags & FORMAT_ALTERNATE) {
            o->prefix_length = 2;
            WB(SS, (uint16_t)(o->frame - 0x0E), '0');
            WB(SS, (uint16_t)(o->frame - 0x0D), (uint8_t)(0x51 + o->letter_offset));
        }
        o->radix = 16;
        break;
    case 'o':
        if (o->flags & FORMAT_ALTERNATE)
            o->flags |= FORMAT_OCTAL_ZERO;
        o->radix = 8;
        break;
    case 'c':
        WB(SS, buffer, (uint8_t)output_argument(o));
        output_field(o, far_pointer(SS, buffer), 1);
        return;
    case 's': {
        FarPointer text = output_pointer_argument(o);
        if (!text.offset && !text.segment) {
            output_field(o, data_pointer(NULL_TEXT), data_word(NULL_TEXT_LENGTH));
            return;
        }
        uint16_t length = 0;
        while (length < o->precision && far_byte(text, length))
            length++;
        output_field(o, text, length);
        return;
    }
    case 'n': {
        FarPointer target = output_pointer_argument(o);
        WW(target.segment, target.offset, (uint16_t)o->count);
        if (o->flags & FORMAT_LONG)
            WW(target.segment, (uint16_t)(target.offset + 2), 0);
        return;
    }
    case 'p': {
        uint16_t first;
        o->letter_offset = 7;
        if (o->flags & (FORMAT_LONG | FORMAT_FAR)) {
            uint32_t pointer = output_long_argument(o);
            if (!(o->flags & (FORMAT_SHORT | FORMAT_NEAR))) {
                output_digits(o, (uint16_t)pointer, 16, 4, (uint16_t)(o->frame - 0x169), &first);
                output_digits(o, pointer >> 16, 16, 4, (uint16_t)(o->frame - 0x16E), &first);
                WB(SS, (uint16_t)(o->frame - 0x16D), ':');
                output_field(o, far_pointer(SS, buffer), 9);
                return;
            }
            output_digits(o, (uint16_t)pointer, 16, 4, (uint16_t)(o->frame - 0x16E), &first);
        } else {
            output_digits(o, output_argument(o), 16, 4, (uint16_t)(o->frame - 0x16E), &first);
        }
        output_field(o, far_pointer(SS, buffer), 4);
        return;
    }
    default: {
        /* e, f, g, E, G and the rest of the class: floating point */
        if (c == 'E' || c == 'G')
            o->capitals++;
        o->flags |= FORMAT_SIGNED;
        uint8_t conversion = c | 0x20;
        if ((int16_t)o->precision <= 0)
            o->precision = (int16_t)o->precision < 0 ? 6 : conversion == 'g' ? 1 : 0;
        uint16_t arguments[5] = {o->arguments, buffer, conversion, o->precision, o->capitals};
        if (o->flags & FORMAT_LONG_DOUBLE) {
            call_far_pointer(FLOAT_CONVERT_LONG_DOUBLE, 5, arguments);
            o->arguments = (uint16_t)(o->arguments + 10);
        } else {
            call_far_pointer(FLOAT_CONVERT, 5, arguments);
            o->arguments = (uint16_t)(o->arguments + 8);
        }
        if ((o->flags & FORMAT_ALTERNATE) && !o->precision)
            call_far_pointer(FLOAT_FORCE_POINT, 1, &buffer);
        if (conversion == 'g' && !(o->flags & FORMAT_ALTERNATE))
            call_far_pointer(FLOAT_STRIP_ZEROS, 1, &buffer);
        uint16_t text = buffer;
        if (RB(SS, text) == '-') {
            text++;
            o->flags |= FORMAT_NEGATIVE;
        }
        output_field(o, far_pointer(SS, text), far_string_length(far_pointer(SS, text)));
        return;
    }
    }
    /* the integers */
    uint32_t value;
    if (o->flags & FORMAT_LONG)
        value = output_long_argument(o);
    else if (o->flags & FORMAT_SIGNED)
        value = (uint32_t)(int32_t)(int16_t)output_argument(o);
    else
        value = output_argument(o);
    if ((o->flags & FORMAT_SIGNED) && (int32_t)value < 0) {
        o->flags |= FORMAT_NEGATIVE;
        value = (uint32_t)-value;
    }
    if ((int16_t)o->precision < 0)
        o->precision = 1;
    else
        o->flags &= (uint16_t)~FORMAT_ZEROS;
    if (!value)
        o->prefix_length = 0;
    uint16_t first;
    uint16_t length = output_digits(o, value, o->radix, (int16_t)o->precision, number_end, &first);
    if ((o->flags & FORMAT_OCTAL_ZERO) && (!length || RB(SS, first) != '0')) {
        first--;
        WB(SS, first, '0');
        length++;
    }
    output_field(o, far_pointer(SS, first), length);
}

/* The formatter: the count of characters written, or -1 on an error. *format and *arguments are
 * left where the original leaves its arguments. */
static int16_t output(uint16_t stream, uint16_t *format, uint16_t *arguments, uint16_t entry)
{
    Output o = {.stream = stream, .arguments = *arguments, .frame = (uint16_t)(entry - 2)};
    uint8_t state = 0;
    uint16_t saved_sp = SP;
    SP = (uint16_t)(entry - 0x1A0);
    for (;;) {
        uint8_t c = data_byte((*format)++);
        if (!c || o.count < 0)
            break;
        uint8_t class = (uint8_t)(c - 0x20) <= 0x58 ? data_byte((uint16_t)(PRINTF_CLASSES + (uint8_t)(c - 0x20))) & 0x0F : 0;
        state = data_byte((uint16_t)(PRINTF_CLASSES + (uint8_t)((class << 3) + state))) >> 4;
        switch (state) {
        case 0:
            output_repeat(&o, c, 1);
            break;
        case 1:     /* % */
            o.prefix_length = 0;
            o.width = 0;
            o.capitals = 0;
            o.flags = 0;
            o.precision = 0xFFFF;
            break;
        case 2:     /* flags */
            o.flags |= c == '-' ? FORMAT_LEFT : c == '+' ? FORMAT_PLUS : c == ' ' ? FORMAT_SPACE
                     : c == '#' ? FORMAT_ALTERNATE : FORMAT_ZEROS;
            break;
        case 3:     /* width */
            if (c == '*') {
                uint16_t v = output_argument(&o);
                if ((int16_t)v < 0) {
                    v = (uint16_t)-v;
                    o.flags |= FORMAT_LEFT;
                }
                o.width = v;
            } else {
                o.width = (uint16_t)(o.width * 10 + (uint8_t)(c - '0'));
            }
            break;
        case 4:     /* . */
            o.precision = 0;
            break;
        case 5:     /* precision */
            if (c == '*') {
                uint16_t v = output_argument(&o);
                o.precision = (int16_t)v < 0 ? 0xFFFF : v;
            } else {
                o.precision = (uint16_t)(o.precision * 10 + (uint8_t)(c - '0'));
            }
            break;
        case 6:     /* size */
            o.flags |= c == 'l' ? FORMAT_LONG : c == 'F' ? FORMAT_FAR : c == 'N' ? FORMAT_NEAR
                     : c == 'L' ? FORMAT_LONG_DOUBLE : FORMAT_SHORT;
            break;
        default:    /* the conversion */
            output_conversion(&o, c);
            break;
        }
    }
    SP = saved_sp;
    *arguments = o.arguments;
    return o.count;
}

/* ---- _output's register routines (0d1d:1d79 to 1e3e), which its original calls in its frame (BP):
 * the arguments' pointer at BP + 0xa, the stream at BP + 6, the count of characters written at
 * BP - 8, the flags at BP - 4, the letters' offset at BP - 1. The C of crt_output does their work
 * itself. ---- */

/* The next argument, a word (SI past it). */
LIFTED_NEAR(crt_output_next_word)
{
    uint16_t at = RW(SS, (uint16_t)(BP + 0xa));
    AX = data_word(at);
    SI = (uint16_t)(at + 2);
    WW(SS, (uint16_t)(BP + 0xa), SI);
}

/* The next argument, a long (DX:AX; SI past it). */
LIFTED_NEAR(crt_output_next_long)
{
    uint16_t at = RW(SS, (uint16_t)(BP + 0xa));
    SI = (uint16_t)(at + 4);
    WW(SS, (uint16_t)(BP + 0xa), SI);
    return_long((uint32_t)data_word((uint16_t)(at + 2)) << 16 | data_word(at));
}

/* The next argument, a pointer: far with the flag 0x20 (ES:DI), else near (DI, ES the data segment,
 * or 0 for a null pointer). */
LIFTED_NEAR(crt_output_next_pointer)
{
    if (RB(SS, (uint16_t)(BP - 4)) & 0x20) {
        call_near_function(crt_output_next_long, 0);
        ES = DX;
        DI = AX;
        return_long((uint32_t)DX << 16 | AX);
        return;
    }
    call_near_function(crt_output_next_word, 0);
    DI = AX;
    ES = AX ? DS : AX;
}

/* A character (AL) to the stream (_flsbuf when its buffer is full): 0, or -1 if that fails. */
LIFTED_NEAR(crt_output_put_char)
{
    AX = (uint16_t)(int16_t)(int8_t)AL;
    uint16_t stream = RW(SS, (uint16_t)(BP + 6));
    uint16_t count = (uint16_t)(data_word((uint16_t)(stream + FILE_COUNT)) - 1);
    set_data_word((uint16_t)(stream + FILE_COUNT), count);
    BX = stream;
    if (!(count & 0x8000)) {
        uint16_t at = data_word((uint16_t)(stream + FILE_PTR));
        set_data_word((uint16_t)(stream + FILE_PTR), (uint16_t)(at + 1));
        set_data_byte(at, AL);
        AX = 0;
        return;
    }
    uint16_t es = ES, cx = CX, dx = DX;
    c_crt_flsbuf(AX, stream);
    DX = dx;
    CX = cx;
    ES = es;
    if (AX != 0xFFFF)
        AX = 0;
}

/* CX characters from ES:DI (SI past them) to the stream; the count at BP - 8 grows by CX, or is
 * -1 if a character could not be written. */
LIFTED_NEAR(crt_output_put_chars)
{
    if (!CX)
        return;
    SI = DI;
    WW(SS, (uint16_t)(BP - 8), (uint16_t)(RW(SS, (uint16_t)(BP - 8)) + CX));
    uint16_t failed = 0;
    do {
        AL = RB(ES, SI);
        SI++;
        call_near_function(crt_output_put_char, 0);
        failed |= AX;
    } while (--CX);
    if (failed)
        WW(SS, (uint16_t)(BP - 8), 0xFFFF);
}

/* The character DL CX times (padding), as crt_output_put_chars counts them. */
LIFTED_NEAR(crt_output_put_repeated)
{
    if (!CX)
        return;
    WW(SS, (uint16_t)(BP - 8), (uint16_t)(RW(SS, (uint16_t)(BP - 8)) + CX));
    uint16_t failed = 0;
    do {
        AL = DL;
        call_near_function(crt_output_put_char, 0);
        failed |= AX;
    } while (--CX);
    if (failed)
        WW(SS, (uint16_t)(BP - 8), 0xFFFF);
}

/* The digits of DX:AX in radix CX, written backwards from ES:DI (at least SI digits; letters past
 * 9 offset by the byte at BP - 1): DI at the first, CX their count. */
LIFTED_NEAR(crt_output_convert_number)
{
    uint16_t start = DI, low = AX, high = DX, result = BX;
    cpu.df = 1;
    while ((int16_t)SI > 0 || low || high) {
        uint16_t new_high = (uint16_t)(high / CX), remainder = (uint16_t)(high % CX);
        uint32_t rest = (uint32_t)remainder << 16 | low;
        uint16_t new_low = (uint16_t)(rest / CX), digit = (uint16_t)(rest % CX);
        uint8_t c = (uint8_t)(digit + '0');
        if (c > '9')
            c = (uint8_t)(c + RB(SS, (uint16_t)(BP - 1)));
        WB(ES, DI, c);
        DI--;
        low = new_low;
        high = new_high;
        result = high;
        SI--;
    }
    BX = low;
    DX = high;
    AX = result;
    CX = (uint16_t)(start - DI);
    DI++;
    cpu.df = 0;
}

/* The original's stack check of its 0x171 bytes of locals: a stack overflow ends the program. */
static int output_stack_overflows(uint16_t entry)
{
    uint16_t sp = (uint16_t)(entry - 2);
    return sp < 0x171 || (uint16_t)(sp - 0x171) < data_word(STACK_LIMIT);
}

LIFTED_FAR(crt_output) /* int _output(FILE *stream, const char *format, va_list arguments) */
{
    uint16_t entry = SP;
    if (output_stack_overflows(entry)) {
        /* the original's push bp / mov bp, sp / mov ax, 171h / call _chkstk: run-time error R6000
         * and the end of the program */
        uint16_t bp = BP;
        PUSH(BP);
        BP = SP;
        AX = 0x171;
        PUSH(CRT_SEGMENT);
        PUSH(0x1978);
        crt_chkstk();
        /* (a stack overflow handler that returns: on as with room) */
        SP = entry;
        BP = bp;
    }
    uint16_t format = arg_far(1), arguments = arg_far(2);
    uint16_t si = SI, di = DI;
    AX = (uint16_t)output(arg_far(0), &format, &arguments, entry);
    SI = si;
    DI = di;
    set_arg_far(1, format);
    set_arg_far(2, arguments);
}

/* _output called from a function entered with `entry`, its arguments pushed at `at`. */
static uint16_t call_output(uint16_t stream, uint16_t format, uint16_t arguments, uint16_t at)
{
    uint16_t saved_sp = SP;
    SP = at;
    uint16_t result = call_far_function(crt_output, 3, stream, format, arguments);
    SP = saved_sp;
    return result;
}

LIFTED_FAR(crt_sprintf) /* int sprintf(char *buffer, const char *format, ...) */
{
    uint16_t entry = enter();
    uint16_t buffer = arg_far_at(entry, 0);
    set_stream_flags(STRING_STREAM, STREAM_STRING | STREAM_WRITE);
    set_stream_word(STRING_STREAM, FILE_BASE, buffer);
    set_stream_word(STRING_STREAM, FILE_PTR, buffer);
    set_stream_word(STRING_STREAM, FILE_COUNT, 0x7FFF);
    uint16_t si = SI, di = DI;
    uint16_t result = call_output(STRING_STREAM, arg_far_at(entry, 1), (uint16_t)(entry + 8), (uint16_t)(entry - 8));
    SI = si;
    DI = di;
    stream_put(0, STRING_STREAM, (uint16_t)(entry - 6));
    leave(entry);
    AX = result;
}

/* printf / fprintf: with a temporary buffer for stdout, stderr or stdprn. */
static uint16_t print_to(uint16_t stream, uint16_t format, uint16_t arguments, uint16_t entry)
{
    uint16_t si = SI, di = DI;
    uint16_t temporary = stream_temp_buffer(stream);
    uint16_t result = call_output(stream, format, arguments, (uint16_t)(entry - 10));
    stream_end_temp_buffer(temporary, stream, (uint16_t)(entry - 18));
    SI = si;
    DI = di;
    return result;
}

LIFTED_FAR(crt_printf) /* int printf(const char *format, ...) */
{
    uint16_t entry = enter();
    AX = print_to(STDOUT, arg_far_at(entry, 0), (uint16_t)(entry + 6), entry);
    leave(entry);
}

LIFTED_FAR(crt_fprintf) /* int fprintf(FILE *stream, const char *format, ...) */
{
    uint16_t entry = enter();
    AX = print_to(arg_far_at(entry, 0), arg_far_at(entry, 1), (uint16_t)(entry + 8), entry);
    leave(entry);
}

/* ---- the rest of the library's small functions ---- */

/* _myalloc (0d1d:26dc, registers: AX the size, CX the run-time error if there is no room): malloc
 * with _amblksiz at 1 KB for the while; the block in AX, DS in DX. The start-up's argv and
 * environment tables come from it. */
NATIVE_NEAR_REGISTERS(AX, CX) uint16_t crt_malloc_or_exit_native(uint16_t size, uint16_t error)
{
    uint16_t bx = BX, es = ES;
    uint16_t growth = data_word(BLOCK_SIZE);
    set_data_word(BLOCK_SIZE, 0x400);
    uint16_t block = c_crt_nmalloc(size);
    set_data_word(BLOCK_SIZE, growth);
    CX = error;     /* (CX and DX, DS, left as the original leaves them) */
    DX = DS;
    if (!block) {
        /* the run-time error's message and the end of the program (_amsg_exit) */
        AX = error;
        BX = size;
        crt_fatal_error();   /* _amsg_exit: does not return */
        return AX;
    }
    BX = bx;
    ES = es;
    return block;
}

/* The start-up's and the exit's tables of far functions (SI to DI, a far pointer each), called
 * from the last to the first, the null ones skipped (0d1d:03bd). */
/* (SI and DI kept as the loop's cursors, as the original: the procedures keep them.) */
NATIVE_NEAR_REGISTERS(SI, DI) void crt_call_far_pointer_table_native(uint16_t table, uint16_t end)
{
    SI = table;
    DI = end;
    while (SI < DI) {
        DI = (uint16_t)(DI - 4);
        AX = data_word(DI) | data_word((uint16_t)(DI + 2));
        if (AX) {
            PUSH(CRT_SEGMENT);
            PUSH(0x03CD);
            cpu_call_far(data_word((uint16_t)(DI + 2)), data_word(DI));
        }
    }
}

/* _chkstk (register AX: the bytes of locals): the stack pointer moved down by AX past the return
 * address, unless that goes below the stack's limit. CX:DX the return address, BX the new stack
 * pointer. A stack overflow jumps, the return address left on the stack, to the handler at
 * STACK_OVERFLOW_HANDLER (AX its offset + 1), or with none (offset -1) to run-time error R6000
 * (_amsg_exit with AX 0: the message and the end of the program). */
LIFTED_FAR(crt_chkstk)
{
    uint16_t offset = RW(SS, SP), segment = RW(SS, (uint16_t)(SP + 2));
    uint16_t top = (uint16_t)(SP + 4);
    int overflow = top < AX || (uint16_t)(top - AX) < data_word(STACK_BOTTOM);
    BX = (uint16_t)(top - AX);
    CX = offset;
    DX = segment;
    if (overflow) {
        AX = (uint16_t)(data_word(STACK_OVERFLOW_HANDLER) + 1);
        if (!AX) {
            crt_fatal_error(); /* does not return */
            return;
        }
        cpu_call_far(data_word((uint16_t)(STACK_OVERFLOW_HANDLER + 2)), data_word(STACK_OVERFLOW_HANDLER));
        /* (the handler's retf took the return address: the macro's return takes it again) */
        SP = (uint16_t)(SP - 4);
        return;
    }
    SP = (uint16_t)(BX - 4);
    WW(SS, SP, offset);
    WW(SS, (uint16_t)(SP + 2), segment);
}

/* (CX:DX: the return address, as the original leaves them) */
NATIVE_FAR uint16_t crt_stackavail_native(void)
{
    uint16_t top = (uint16_t)(SP + 4), limit = data_word(STACK_BOTTOM);
    CX = RW(SS, SP);
    DX = RW(SS, (uint16_t)(SP + 2));
    return limit < top ? (uint16_t)(top - limit) : 0;
}

NATIVE_FAR uint32_t crt_filelength_native(uint16_t handle)
{
    uint16_t entry = enter();
    uint32_t result;
    if ((int16_t)handle < 0 || (int16_t)handle >= (int16_t)data_word(HANDLE_COUNT)) {
        set_data_word(CRT_ERRNO, EBADF);
        result = 0xFFFFFFFFu;
    } else {
        uint32_t current = io_seek(handle, 0, 1);
        if (current == 0xFFFFFFFFu) {
            result = current;
        } else {
            result = io_seek(handle, 0, 2);
            if (result != current)
                io_seek(handle, current, 0);
        }
    }
    leave(entry);
    return result;
}

/* The streams flushed: their count. */
NATIVE_FAR uint16_t crt_flushall_native(void)
{
    uint16_t entry = enter();
    uint16_t count = flush_all(1, (uint16_t)(entry - 4 - 2));
    leave(entry);
    return count;
}

NATIVE_FAR uint16_t crt_access_native(uint16_t name, uint16_t mode)
{
    DX = name;
    AX = 0x4300;
    int failed = dos_call();
    if (!failed && (mode & 2) && (CL & 1)) {
        AX = 0x0D00;   /* EACCES: read-only */
        failed = 1;
    }
    return failed ? io_fail(AX) : 0;
}
