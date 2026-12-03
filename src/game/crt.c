/* The Microsoft C run-time library functions the game uses (medium model: near data pointers
 * into the data segment), rewritten in C. Strings and buffers live in the emulated memory. */
#include "game.h"
#include "lift.h"
#include "helpers.h"
#include "native.h"

#include <stdint.h>

/* ---- strings ---- */

static uint16_t string_length(uint16_t s)
{
    uint16_t n = 0;
    while (data_byte((uint16_t)(s + n)))
        n++;
    return n;
}

static void copy_bytes(uint16_t dst, uint16_t src, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        set_data_byte((uint16_t)(dst + i), data_byte((uint16_t)(src + i)));
}

/* Copy count bytes as the original's string moves do: a byte first if the pointer deciding the
 * alignment is odd, then words (both bytes read before they are written), then a last byte. */
static void move_bytes(FarPointer dst, FarPointer src, uint16_t count, uint16_t alignment)
{
    uint16_t i = 0;
    if ((alignment & 1) && count) {
        set_far_byte(dst, 0, far_byte(src, 0));
        i = 1;
    }
    for (; (uint16_t)(count - i) >= 2; i = (uint16_t)(i + 2)) {
        uint8_t low = far_byte(src, i), high = far_byte(src, (uint16_t)(i + 1));
        set_far_byte(dst, i, low);
        set_far_byte(dst, (uint16_t)(i + 1), high);
    }
    if (i != count)
        set_far_byte(dst, i, far_byte(src, i));
}

static uint8_t to_lower(uint8_t c) { return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32) : c; }
static uint8_t to_upper(uint8_t c) { return (c >= 'a' && c <= 'z') ? (uint8_t)(c - 32) : c; }

/* (the strings: near pointers, in the data segment) */
NATIVE_FAR uint16_t crt_strlen_native(uint16_t s)
{
    return string_length(s);
}

NATIVE_FAR uint16_t crt_strcpy_native(uint16_t dst, uint16_t src)
{
    move_bytes(data_pointer(dst), data_pointer(src), (uint16_t)(string_length(src) + 1), dst);
    return dst;
}

NATIVE_FAR uint16_t crt_strcat_native(uint16_t dst, uint16_t src)
{
    move_bytes(data_pointer((uint16_t)(dst + string_length(dst))), data_pointer(src),
               (uint16_t)(string_length(src) + 1), src);
    return dst;
}

NATIVE_FAR int16_t crt_strcmp_native(uint16_t a, uint16_t b)
{
    int result = 0;
    for (;; a++, b++) {
        uint8_t ca = data_byte(a), cb = data_byte(b);
        if (ca != cb) {
            result = ca < cb ? -1 : 1;
            break;
        }
        if (!ca)
            break;
    }
    return (int16_t)result;
}

NATIVE_FAR int16_t crt_stricmp_native(uint16_t a, uint16_t b)
{
    int result = 0;
    for (;; a++, b++) {
        uint8_t ca = to_lower(data_byte(a)), cb = to_lower(data_byte(b));
        if (ca != cb) {
            result = ca < cb ? -1 : 1;
            break;
        }
        if (!ca)
            break;
    }
    return (int16_t)result;
}

NATIVE_FAR int16_t crt_strnicmp_native(uint16_t a, uint16_t b, uint16_t n)
{
    int result = 0;
    for (; n; n--, a++, b++) {
        uint8_t ca = to_lower(data_byte(a)), cb = to_lower(data_byte(b));
        if (ca != cb) {
            result = ca < cb ? -1 : 1;
            break;
        }
        if (!ca)
            break;
    }
    return (int16_t)result;
}

/* (c: a char) */
NATIVE_FAR uint16_t crt_strchr_native(uint16_t s, uint16_t c)
{
    for (;; s++) {
        uint8_t ch = data_byte(s);
        if (ch == (uint8_t)c)
            return s;
        if (!ch)
            break;
    }
    return 0;
}

NATIVE_FAR uint16_t crt_strrchr_native(uint16_t s, uint16_t c)
{
    uint16_t found = 0;
    for (uint16_t n = string_length(s), i = 0; i <= n; i++)
        if (data_byte((uint16_t)(s + i)) == (uint8_t)c)
            found = (uint16_t)(s + i);
    return found;
}

NATIVE_FAR uint16_t crt_strlwr_native(uint16_t s)
{
    for (uint16_t p = s; data_byte(p); p++)
        set_data_byte(p, to_lower(data_byte(p)));
    return s;
}

NATIVE_FAR uint16_t crt_strupr_native(uint16_t s)
{
    for (uint16_t p = s; data_byte(p); p++)
        set_data_byte(p, to_upper(data_byte(p)));
    return s;
}

/* ---- memory ---- */

NATIVE_FAR uint16_t crt_memcpy_native(uint16_t dst, uint16_t src, uint16_t n)
{
    move_bytes(data_pointer(dst), data_pointer(src), n, dst);
    return dst;
}

/* (c: a char) */
NATIVE_FAR uint16_t crt_memset_native(uint16_t dst, uint16_t c, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        set_data_byte((uint16_t)(dst + i), (uint8_t)c);
    return dst;
}

/* ---- random numbers: Microsoft C's linear congruential generator ---- */

#define RAND_STATE 0x28EE   /* the 32-bit state in the data segment */

/* Returns the seed (srand is void; the original leaves it in AX). */
NATIVE_FAR uint16_t crt_srand_native(uint16_t seed)
{
    set_data_word(RAND_STATE, seed);
    set_data_word(RAND_STATE + 2, 0);
    return seed;
}

NATIVE_FAR int16_t crt_rand_native(void)
{
    uint32_t state = data_word(RAND_STATE) | (uint32_t)data_word(RAND_STATE + 2) << 16;
    state = state * 214013u + 2531011u;
    set_data_word(RAND_STATE, (uint16_t)state);
    set_data_word(RAND_STATE + 2, (uint16_t)(state >> 16));
    DX = (uint16_t)(state >> 16);   /* as the original leaves it (callers use only AX) */
    return (int16_t)(DX & 0x7FFF);
}

/* ---- more strings ---- */

NATIVE_FAR uint16_t crt_strncat_native(uint16_t dst, uint16_t src, uint16_t n)
{
    uint16_t end = (uint16_t)(dst + string_length(dst));
    uint16_t count;
    if (n) {
        uint16_t i = 0;
        while (i < n && data_byte((uint16_t)(src + i)))
            i++;
        count = i;   /* the characters before the NUL, at most n */
    } else {
        /* the original's scan does not run: its count comes from the flags of the dst scan */
        count = end ? 0 : 0xFFFF;
    }
    copy_bytes(end, src, count);
    set_data_byte((uint16_t)(end + count), 0);
    return dst;
}

NATIVE_FAR uint16_t crt_strncpy_native(uint16_t dst, uint16_t src, uint16_t n)
{
    uint16_t i = 0;
    for (; i < n; i++) {
        uint8_t c = data_byte((uint16_t)(src + i));
        if (!c)
            break;
        set_data_byte((uint16_t)(dst + i), c);
    }
    for (; i < n; i++)
        set_data_byte((uint16_t)(dst + i), 0);
    return dst;
}

/* strncmp over two far strings: the bytes compared are those of a up to its NUL, at most n. */
static int16_t compare_far_strings(FarPointer a, FarPointer b, uint16_t n)
{
    if (!n)
        return 0;
    uint16_t length = 0;
    while (length < n) {
        if (!far_byte(a, length++))
            break;
    }
    uint16_t i = 0;
    while (i + 1 < length && far_byte(a, i) == far_byte(b, i))
        i++;
    uint8_t ca = far_byte(a, i), cb = far_byte(b, i);
    return ca == cb ? 0 : ca < cb ? -1 : 1;
}

NATIVE_FAR int16_t crt_strncmp_native(uint16_t a, uint16_t b, uint16_t n)
{
    return compare_far_strings(data_pointer(a), data_pointer(b), n);
}

NATIVE_FAR int16_t crt_far_strncmp_native(FarPointer a, FarPointer b, uint16_t n)
{
    return compare_far_strings(a, b, n);
}

NATIVE_FAR int16_t crt_far_strcmp_native(FarPointer a, FarPointer b)
{
    int16_t result = 0;
    for (uint16_t i = 0;; i++) {
        uint8_t ca = far_byte(a, i), cb = far_byte(b, i);
        if (ca != cb) {
            result = ca < cb ? -1 : 1;
            break;
        }
        if (!cb)
            break;
    }
    return result;
}

NATIVE_FAR int16_t crt_far_stricmp_native(FarPointer a, FarPointer b)
{
    int16_t result = 0;
    for (uint16_t i = 0;; i++) {
        uint8_t ca = far_byte(a, i), cb = far_byte(b, i);
        if (ca != cb) {
            ca = to_lower(ca);
            cb = to_lower(cb);
            if (ca != cb) {
                result = ca < cb ? -1 : 1;
                break;
            }
        }
        if (!ca)
            break;
    }
    return result;
}

NATIVE_FAR uint16_t crt_far_strlen_native(FarPointer s)
{
    return far_string_length(s);
}

NATIVE_FAR FarPointer crt_far_strcpy_native(FarPointer dst, FarPointer src)
{
    move_bytes(dst, src, (uint16_t)(far_string_length(src) + 1), dst.offset);
    return dst;
}

NATIVE_FAR FarPointer crt_far_strcat_native(FarPointer dst, FarPointer src)
{
    FarPointer end = far_pointer_add(dst, far_string_length(dst));
    move_bytes(end, src, (uint16_t)(far_string_length(src) + 1), src.offset);
    return dst;
}

NATIVE_FAR FarPointer crt_far_strncpy_native(FarPointer dst, FarPointer src, uint16_t n)
{
    uint16_t i = 0;
    for (; i < n; i++) {
        uint8_t c = far_byte(src, i);
        if (!c)
            break;
        set_far_byte(dst, i, c);
    }
    for (; i < n; i++)
        set_far_byte(dst, i, 0);
    return dst;
}

/* (c: a char) */
NATIVE_FAR FarPointer crt_far_strchr_native(FarPointer s, uint16_t c)
{
    uint16_t length = (uint16_t)(far_string_length(s) + 1);
    for (uint16_t i = 0; i < length; i++)
        if (far_byte(s, i) == (uint8_t)c)
            return far_pointer_add(s, i);
    return far_pointer(0, 0);
}

NATIVE_FAR FarPointer crt_far_strrchr_native(FarPointer s, uint16_t c)
{
    for (uint16_t i = (uint16_t)(far_string_length(s) + 1); i--;)
        if (far_byte(s, i) == (uint8_t)c)
            return far_pointer_add(s, i);
    return far_pointer(0, 0);
}

NATIVE_FAR FarPointer crt_far_strupr_native(FarPointer s)
{
    for (uint16_t i = 0; far_byte(s, i); i++)
        set_far_byte(s, i, to_upper(far_byte(s, i)));
    return s;
}

/* ---- far memory (huge pointers: crossing the end of a segment goes on 64 KB further) ---- */

/* (c: a char) */
NATIVE_FAR FarPointer crt_far_memset_native(FarPointer dst, uint16_t c, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) {
        uint32_t offset = (uint32_t)dst.offset + i;
        WB((uint16_t)(dst.segment + (offset >> 16) * 0x1000), (uint16_t)offset, (uint8_t)c);
    }
    return dst;
}

NATIVE_FAR FarPointer crt_far_memcpy_native(FarPointer dst, FarPointer src, uint16_t n)
{
    uint16_t left = n;
    FarPointer d = dst, s = src;
    while (left) {
        /* a piece that crosses the end of neither segment */
        uint32_t piece = left;
        if (piece > 0x10000u - d.offset)
            piece = 0x10000u - d.offset;
        if (piece > 0x10000u - s.offset)
            piece = 0x10000u - s.offset;
        move_bytes(d, s, (uint16_t)piece, 0);
        left = (uint16_t)(left - piece);
        d.offset = (uint16_t)(d.offset + piece);
        s.offset = (uint16_t)(s.offset + piece);
        if (!left)
            break;
        if (!s.offset)
            s.segment = (uint16_t)(s.segment + 0x1000);
        if (!d.offset)
            d.segment = (uint16_t)(d.segment + 0x1000);
    }
    return dst;
}

/* ---- numbers ---- */


NATIVE_FAR int16_t crt_toupper_native(int16_t c)
{
    return (data_byte((uint16_t)(c + CTYPE_CLASSES)) & CTYPE_LOWER) ? (int16_t)(c - 0x20) : c;
}

NATIVE_FAR int32_t crt_labs_native(int32_t x)
{
    return x < 0 ? (int32_t)-(uint32_t)x : x;
}

/* atol: blanks (spaces, tabs), a sign, digits; the value wraps around as the original's does. */
static uint32_t parse_long(uint16_t s)
{
    uint8_t c;
    do
        c = data_byte(s++);
    while (c == ' ' || c == '\t');
    uint8_t sign = c;
    if (c == '-' || c == '+')
        c = data_byte(s++);
    uint32_t value = 0;
    while (c >= '0' && c <= '9') {
        value = value * 10 + (uint32_t)(c - '0');
        c = data_byte(s++);
    }
    return sign == '-' ? (uint32_t)-value : value;
}

NATIVE_FAR int16_t crt_atoi_native(uint16_t s)
{
    return (int16_t)parse_long(s);
}

NATIVE_FAR int32_t crt_atol_native(uint16_t s)
{
    return (int32_t)parse_long(s);
}

/* The divide error's handler (interrupt 0, which _cinit points here): the run-time error R6003
 * ("integer divide by 0"), its message and the end of the program, with exit's flushing of the
 * streams (the procedure _amsg_exit ends through set to exit, 0d1d:030d). It goes on into
 * _amsg_exit (crt_fatal_error, 0d1d:0223), which does not return. */
enum {
    CRT_EXIT_PROCEDURE = 0x2774,    /* word (SS): the near procedure _amsg_exit ends through */
    CRT_EXIT_OFFSET = 0x030d,       /* exit's */
};
LIFTED_INTERRUPT(crt_divide_error_handler) /* interrupt 0 */
{
    DS = DATA_SEGMENT;      /* (the word at 0d1d:0245: DGROUP) */
    AX = 3;
    WW(SS, CRT_EXIT_PROCEDURE, CRT_EXIT_OFFSET);
    crt_fatal_error();      /* does not return */
}

/* A division by zero (a DIV by 0): the processor's divide error, interrupt 0, whose handler (the
 * run-time library's, "divide error") ends the program. */
static void divide_error(void)
{
    cpu_int(0);
}

/* itoa / ltoa: negative numbers with a sign in radix 10 only; digits past 9 are lower-case.
 * Radix 0 is a division by zero. Radix 1 ends only for 0 ("0"); any other number never ends in
 * the original either (it writes '0's on through the data segment). */
static uint16_t format_number(uint32_t value, int is_signed, uint16_t radix, uint16_t buffer)
{
    uint16_t p = buffer;
    if (is_signed && radix == 10 && (int32_t)value < 0) {
        set_data_byte(p++, '-');
        value = (uint32_t)-value;
    }
    if (!radix) {
        divide_error();
        return buffer;
    }
    uint16_t first = p;
    do {
        uint8_t digit = (uint8_t)(value % radix + '0');
        value /= radix;
        if (digit > '9')
            digit = (uint8_t)(digit + 0x27);
        set_data_byte(p++, digit);
    } while (value);
    set_data_byte(p, 0);
    for (uint16_t a = first, b = (uint16_t)(p - 1); a < b; a++, b--) {
        uint8_t t = data_byte(a);
        set_data_byte(a, data_byte(b));
        set_data_byte(b, t);
    }
    return buffer;
}

NATIVE_FAR uint16_t crt_itoa_native(uint16_t value, uint16_t buffer, uint16_t radix)
{
    return format_number(radix == 10 ? (uint32_t)(int32_t)(int16_t)value : value, 1, radix, buffer);
}

NATIVE_FAR uint16_t crt_ltoa_native(uint32_t value, uint16_t buffer, uint16_t radix)
{
    return format_number(value, 1, radix, buffer);
}

/* ---- the compiler's 32-bit arithmetic helpers (they remove their arguments: retf 8) ---- */

/* Signed division as the helper does it: on the magnitudes, which it writes back into its
 * arguments (in the call's frame on the emulated stack, as the original). A divisor of 0 is a
 * division by zero (after the magnitudes are written back, as in the original). */
static uint32_t long_divide(int dividend_arg, uint32_t dividend, uint32_t divisor)
{
    int negative = 0;
    if ((int32_t)dividend < 0) {
        negative ^= 1;
        dividend = (uint32_t)-dividend;
        if (dividend_arg >= 0) {
            set_arg_far(dividend_arg, (uint16_t)dividend);
            set_arg_far(dividend_arg + 1, (uint16_t)(dividend >> 16));
        }
    }
    if ((int32_t)divisor < 0) {
        negative ^= 1;
        divisor = (uint32_t)-divisor;
        if (dividend_arg >= 0) {
            set_arg_far(dividend_arg + 2, (uint16_t)divisor);
            set_arg_far(dividend_arg + 3, (uint16_t)(divisor >> 16));
        }
    }
    if (!divisor) {
        divide_error();
        return 0;
    }
    uint32_t quotient = dividend / divisor;
    return negative ? (uint32_t)-quotient : quotient;
}

NATIVE_FAR_POPPING() int32_t crt_long_divide_native(int32_t dividend, int32_t divisor)
{
    return (int32_t)long_divide(0, (uint32_t)dividend, (uint32_t)divisor);
}

NATIVE_FAR_POPPING() int32_t crt_long_multiply_native(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

/* *value /= divisor (value: a near pointer to a long) */
NATIVE_FAR_POPPING() int32_t crt_long_divide_assign_native(uint16_t value, int32_t divisor)
{
    uint32_t quotient = long_divide(-1, (uint32_t)data_word((uint16_t)(value + 2)) << 16 | data_word(value),
                                    (uint32_t)divisor);
    set_data_word(value, (uint16_t)quotient);
    set_data_word((uint16_t)(value + 2), (uint16_t)(quotient >> 16));
    return (int32_t)quotient;
}

/* ---- the environment ---- */

NATIVE_FAR uint16_t crt_getenv_native(uint16_t name)
{
    uint16_t entry = data_word(CRT_ENVIRON);
    if (!entry || !name)
        return 0;
    int16_t length = (int16_t)string_length(name);
    for (; data_word(entry); entry = (uint16_t)(entry + 2)) {
        uint16_t text = data_word(entry);
        if ((int16_t)string_length(text) > length && data_byte((uint16_t)(text + length)) == '=' &&
            !compare_far_strings(data_pointer(text), data_pointer(name), (uint16_t)length))
            return (uint16_t)(text + length + 1);
    }
    return 0;
}
