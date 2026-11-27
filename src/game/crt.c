/* The Microsoft C run-time library functions the game uses (medium model: near data pointers
 * into the data segment), rewritten in C. Strings and buffers live in the emulated memory. */
#include "lift.h"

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

static uint8_t to_lower(uint8_t c) { return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32) : c; }
static uint8_t to_upper(uint8_t c) { return (c >= 'a' && c <= 'z') ? (uint8_t)(c - 32) : c; }

LIFTED_FAR(res_0d1d_0842) /* size_t strlen(const char *s) */
{
    AX = string_length(arg_far(0));
}

LIFTED_FAR(res_0d1d_07e4) /* char *strcpy(char *dst, const char *src) */
{
    uint16_t dst = arg_far(0), src = arg_far(1);
    copy_bytes(dst, src, (uint16_t)(string_length(src) + 1));
    AX = dst;
}

LIFTED_FAR(res_0d1d_07a4) /* char *strcat(char *dst, const char *src) */
{
    uint16_t dst = arg_far(0), src = arg_far(1);
    copy_bytes((uint16_t)(dst + string_length(dst)), src, (uint16_t)(string_length(src) + 1));
    AX = dst;
}

LIFTED_FAR(res_0d1d_0816) /* int strcmp(const char *a, const char *b) */
{
    uint16_t a = arg_far(0), b = arg_far(1);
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
    AX = (uint16_t)result;
}

LIFTED_FAR(res_0d1d_0c80) /* int stricmp(const char *a, const char *b) */
{
    uint16_t a = arg_far(0), b = arg_far(1);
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
    AX = (uint16_t)result;
}

LIFTED_FAR(res_0d1d_0cc2) /* int strnicmp(const char *a, const char *b, size_t n) */
{
    uint16_t a = arg_far(0), b = arg_far(1), n = arg_far(2);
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
    AX = (uint16_t)result;
}

LIFTED_FAR(res_0d1d_0c56) /* char *strchr(const char *s, int c) */
{
    uint16_t s = arg_far(0);
    uint8_t c = (uint8_t)arg_far(1);
    for (;; s++) {
        uint8_t ch = data_byte(s);
        if (ch == c) {
            AX = s;
            return;
        }
        if (!ch)
            break;
    }
    AX = 0;
}

LIFTED_FAR(res_0d1d_0d1a) /* char *strrchr(const char *s, int c) */
{
    uint16_t s = arg_far(0);
    uint8_t c = (uint8_t)arg_far(1);
    uint16_t found = 0;
    for (uint16_t n = string_length(s), i = 0; i <= n; i++)
        if (data_byte((uint16_t)(s + i)) == c)
            found = (uint16_t)(s + i);
    AX = found;
}

LIFTED_FAR(res_0d1d_0d46) /* char *strlwr(char *s) */
{
    uint16_t s = arg_far(0);
    for (uint16_t p = s; data_byte(p); p++)
        set_data_byte(p, to_lower(data_byte(p)));
    AX = s;
}

LIFTED_FAR(res_0d1d_0d64) /* char *strupr(char *s) */
{
    uint16_t s = arg_far(0);
    for (uint16_t p = s; data_byte(p); p++)
        set_data_byte(p, to_upper(data_byte(p)));
    AX = s;
}

/* ---- memory ---- */

LIFTED_FAR(res_0d1d_0d82) /* void *memcpy(void *dst, const void *src, size_t n) */
{
    uint16_t dst = arg_far(0);
    copy_bytes(dst, arg_far(1), arg_far(2));
    AX = dst;
}

LIFTED_FAR(res_0d1d_0dae) /* void *memset(void *dst, int c, size_t n) */
{
    uint16_t dst = arg_far(0), n = arg_far(2);
    uint8_t c = (uint8_t)arg_far(1);
    for (uint16_t i = 0; i < n; i++)
        set_data_byte((uint16_t)(dst + i), c);
    AX = dst;
}

/* ---- random numbers: Microsoft C's linear congruential generator ---- */

#define RAND_STATE 0x28EE   /* the 32-bit state in the data segment */

LIFTED_FAR(res_0d1d_0df2) /* void srand(unsigned seed) */
{
    set_data_word(RAND_STATE, arg_far(0));
    set_data_word(RAND_STATE + 2, 0);
}

LIFTED_FAR(res_0d1d_0e04) /* int rand(void) */
{
    uint32_t state = data_word(RAND_STATE) | (uint32_t)data_word(RAND_STATE + 2) << 16;
    state = state * 214013u + 2531011u;
    set_data_word(RAND_STATE, (uint16_t)state);
    set_data_word(RAND_STATE + 2, (uint16_t)(state >> 16));
    DX = (uint16_t)(state >> 16);   /* as the original leaves it (callers use only AX) */
    AX = DX & 0x7FFF;
}
