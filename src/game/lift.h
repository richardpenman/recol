/* Hand-written C replacing recompiled functions, one at a time.
 *
 * A file in src/game declares a replacement with
 *
 *     LIFTED_FAR(res_0d1d_0842)            // strlen
 *     {
 *         AX = c_strlen(arg_far(0));
 *     }
 *
 * The recompiler then generates the original as orig_res_0d1d_0842 instead, and the macro
 * defines res_0d1d_0842 as the entry the rest of the program calls: the body runs with the
 * machine state of the call (arguments on the emulated stack, Microsoft C's conventions: cdecl,
 * medium model, results in AX or DX:AX), and the macro returns as the original did.
 *
 * With RECOL_VERIFY=all (or a comma-separated list of names), every call runs both the
 * original and the replacement from the same state and reports any difference in the registers
 * the callers can see (AX; DX for 32-bit results; SI, DI, BP, SP, DS, SS) or in memory.
 */
#ifndef RECOL_LIFT_H
#define RECOL_LIFT_H

#include <stdint.h>

#include "dos/cpu.h"
#include "recomp.h"

/* The 16-bit argument n of a far / near call, at the function's entry. */
static inline uint16_t arg_far(int n) { return RW(SS, (uint16_t)(SP + 4 + 2 * n)); }
static inline uint16_t arg_near(int n) { return RW(SS, (uint16_t)(SP + 2 + 2 * n)); }

/* Bytes of the data segment (DGROUP, where near pointers point). */
static inline uint8_t data_byte(uint16_t off) { return RB(DS, off); }
static inline void set_data_byte(uint16_t off, uint8_t v) { WB(DS, off, v); }
static inline uint16_t data_word(uint16_t off) { return RW(DS, off); }
static inline void set_data_word(uint16_t off, uint16_t v) { WW(DS, off, v); }

void lift_verify_call(const char *name, RecompFn original, RecompFn replacement, int far);

/* Set by a replacement whose result is 32-bit (DX:AX): the verification compares DX too. */
extern int lift_result_long;
static inline void return_long(uint32_t v)
{
    AX = (uint16_t)v;
    DX = (uint16_t)(v >> 16);
    lift_result_long = 1;
}
int lift_verifying(const char *name);

#define LIFTED_(name, far, ret)                                                  \
    static void lifted_##name(void);                                             \
    static void lifted_ret_##name(void) { lifted_##name(); ret; }                \
    void name(void)                                                              \
    {                                                                            \
        static int verify = -1;                                                  \
        if (verify < 0) verify = lift_verifying(#name);                          \
        if (verify) lift_verify_call(#name, orig_##name, lifted_ret_##name, far); \
        else lifted_ret_##name();                                                \
    }                                                                            \
    static void lifted_##name(void)

#define LIFTED_FAR(name) LIFTED_(name, 1, RET_FAR(0))
#define LIFTED_NEAR(name) LIFTED_(name, 0, RET_NEAR(0))

#endif
