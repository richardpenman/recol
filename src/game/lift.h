/* Hand-written C replacing recompiled functions, one at a time.
 *
 * A file in src/game declares a replacement with
 *
 *     LIFTED_FAR(crt_strlen)            // res_0d1d_0842, named in re/names.txt
 *     {
 *         AX = string_length(arg_far(0));
 *     }
 *
 * The recompiler then generates the original as orig_crt_strlen instead, and the macro
 * defines crt_strlen as the entry the rest of the program calls: the body runs with the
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
/* Change argument n in place, as some functions do (the caller's stack sees it). */
static inline void set_arg_far(int n, uint16_t v) { WW(SS, (uint16_t)(SP + 4 + 2 * n), v); }
static inline uint16_t arg_near(int n) { return RW(SS, (uint16_t)(SP + 2 + 2 * n)); }

/* Bytes of the data segment (DGROUP, where near pointers point). */
static inline uint8_t data_byte(uint16_t off) { return RB(DS, off); }
static inline void set_data_byte(uint16_t off, uint8_t v) { WB(DS, off, v); }
static inline uint16_t data_word(uint16_t off) { return RW(DS, off); }
static inline void set_data_word(uint16_t off, uint16_t v) { WW(DS, off, v); }

/* A far pointer (segment:offset) into the emulated memory. */
typedef struct {
    uint16_t segment, offset;
} FarPointer;

static inline FarPointer far_pointer(uint16_t segment, uint16_t offset)
{
    FarPointer pointer = {segment, offset};
    return pointer;
}
/* A near pointer: an offset in the data segment. */
static inline FarPointer data_pointer(uint16_t offset) { return far_pointer(DS, offset); }
/* A far pointer argument: offset, then segment. */
static inline FarPointer arg_far_pointer(int n) { return far_pointer(arg_far(n + 1), arg_far(n)); }
static inline FarPointer far_pointer_add(FarPointer pointer, uint16_t n)
{
    return far_pointer(pointer.segment, (uint16_t)(pointer.offset + n));
}
static inline uint8_t far_byte(FarPointer pointer, uint16_t index)
{
    return RB(pointer.segment, (uint16_t)(pointer.offset + index));
}
static inline void set_far_byte(FarPointer pointer, uint16_t index, uint8_t value)
{
    WB(pointer.segment, (uint16_t)(pointer.offset + index), value);
}
/* A far pointer stored in memory (offset, then segment). */
static inline FarPointer data_far_pointer(uint16_t offset)
{
    return far_pointer(data_word((uint16_t)(offset + 2)), data_word(offset));
}
/* Words, longs and far pointers in records reached by a far pointer. */
static inline uint16_t far_word(FarPointer pointer, uint16_t index)
{
    return RW(pointer.segment, (uint16_t)(pointer.offset + index));
}
static inline void set_far_word(FarPointer pointer, uint16_t index, uint16_t value)
{
    WW(pointer.segment, (uint16_t)(pointer.offset + index), value);
}
static inline uint32_t far_long(FarPointer pointer, uint16_t index)
{
    return far_word(pointer, index) | (uint32_t)far_word(pointer, (uint16_t)(index + 2)) << 16;
}
static inline void set_far_long(FarPointer pointer, uint16_t index, uint32_t value)
{
    set_far_word(pointer, index, (uint16_t)value);
    set_far_word(pointer, (uint16_t)(index + 2), (uint16_t)(value >> 16));
}
static inline FarPointer far_pointer_at(FarPointer pointer, uint16_t index)
{
    return far_pointer(far_word(pointer, (uint16_t)(index + 2)), far_word(pointer, index));
}
static inline void set_far_pointer_at(FarPointer pointer, uint16_t index, FarPointer value)
{
    set_far_word(pointer, index, value.offset);
    set_far_word(pointer, (uint16_t)(index + 2), value.segment);
}
static inline int far_pointer_is_null(FarPointer pointer) { return !(pointer.segment | pointer.offset); }
static inline FarPointer far_pointer_from_long(uint32_t value) { return far_pointer((uint16_t)(value >> 16), (uint16_t)value); }
/* The far pointer a function returned in DX:AX. */
static inline FarPointer far_pointer_result(void) { return far_pointer(DX, AX); }

/* NUL-terminated strings in the emulated memory (lift.c). */
uint16_t far_string_length(FarPointer string);
void far_string_copy(FarPointer destination, FarPointer source);
void far_string_append(FarPointer destination, FarPointer source);
void far_string_append_text(FarPointer destination, const char *text);
/* The string table's entry (text.c). */
FarPointer string_table_entry(uint16_t index);

/* Call a function of the program (recompiled or lifted) as its callers do: with `count` 16-bit
 * arguments on the stack (Microsoft C's cdecl: the first argument pushed last) and a far or
 * near return address. The result is in AX (DX:AX for 32-bit results). */
uint16_t call_far_function(RecompFn function, int count, ...);
/* The same for a function that removes its arguments itself (ret n), as the program's assembly
 * routines do; they take more arguments in registers, set before the call. */
uint16_t call_far_function_popping(RecompFn function, int count, ...);
/* The same for a near function of the same segment (a near return address). */
uint16_t call_near_function(RecompFn function, int count, ...);
uint16_t call_near_function_popping(RecompFn function, int count, ...);

void lift_verify_call(const char *name, RecompFn original, RecompFn replacement, int far);

/* Set by a replacement whose result is 32-bit (DX:AX): the verification compares DX too. */
extern int lift_result_long;
static inline void return_long(uint32_t v)
{
    AX = (uint16_t)v;
    DX = (uint16_t)(v >> 16);
    lift_result_long = 1;
}
/* Set by a replacement whose result is a byte (char): the verification compares AL only (the
 * originals leave whatever was in AH). */
extern int lift_result_byte;
static inline void return_byte(uint8_t v)
{
    AX = v;
    lift_result_byte = 1;
}
/* Set by a replacement of a function without a result (void): AX is not compared. */
extern int lift_result_void;
static inline void return_nothing(void) { lift_result_void = 1; }
/* Set by a replacement of a register routine whose result is the carry flag: the verification
 * compares it too. */
extern int lift_result_carry;
static inline void return_carry(int carry)
{
    cpu_set_cf(carry);
    lift_result_carry = 1;
}
/* A far pointer result (DX:AX). */
static inline void return_far(FarPointer pointer) { return_long((uint32_t)pointer.segment << 16 | pointer.offset); }
int lift_verifying(const char *name);
/* With RECOL_ORIGINAL (a comma-separated list of names), the replacements named (any kind) run the original
 * instead: two runs of a scripted game, with and without, can be compared; and the original of a
 * checked replacement calls the functions it calls, which are then checked on their own calls
 * (a replacement may not call the parts its original calls). */
int lift_running_original(const char *name);

/* Each call of a replacement counts down to a look at the host's clock (machine_host_poll): the
 * window's events and the screen, when due, in the long stretches of the program that are all C
 * (the computer players' turns), which the interpreter's polls do not reach. */
extern int lift_poll_countdown;
void lift_poll(void);
#define LIFT_POLL() (--lift_poll_countdown < 0 ? lift_poll() : (void)0)

/* A replacement run without its check: what it says of its result (lift_result_long...) is its
 * own, not its caller's (a caller being checked compares its own result as it says). */
static inline void lift_run_unchecked(RecompFn replacement)
{
    int result_long = lift_result_long, result_byte = lift_result_byte, result_void = lift_result_void;
    replacement();
    lift_result_long = result_long;
    lift_result_byte = result_byte;
    lift_result_void = result_void;
}
#ifdef RECOL_STANDALONE
/* The standalone build (docs/STANDALONE.md): no original to run or to check against. Each entry
 * runs its replacement and returns as the original did; the checks' conditions are not used. */
#define LIFTED_(name, far, ret)                                \
    static void lifted_##name(void);                           \
    void name(void) { LIFT_POLL(); lifted_##name(); ret; }     \
    static void lifted_##name(void)
#define LIFTED_FAR(name) LIFTED_(name, 1, RET_FAR(0))
#define LIFTED_FAR_POPPING(name, bytes) LIFTED_(name, 1, RET_FAR(bytes))
#define LIFTED_FAR_UNCHECKED(name) LIFTED_(name, 1, RET_FAR(0))
#define LIFTED_FAR_UNCHECKED_POPPING(name, bytes) LIFTED_(name, 1, RET_FAR(bytes))
#define LIFTED_FAR_CHECKED_WHEN(name, condition) LIFTED_FAR_CHECKED_WHEN_POPPING(name, 0, condition)
#define LIFTED_FAR_CHECKED_WHEN_POPPING(name, bytes, condition)                            \
    static void lifted_##name(void);                                                       \
    static int lifted_when_##name(void) { return (condition); }                            \
    void name(void) { (void)lifted_when_##name; LIFT_POLL(); lifted_##name(); RET_FAR(bytes); } \
    static void lifted_##name(void)
#define LIFTED_NEAR(name) LIFTED_(name, 0, RET_NEAR(0))
#define LIFTED_INTERRUPT(name) LIFTED_(name, 1, (void)0)
#define LIFTED_NEAR_UNCHECKED(name) LIFTED_(name, 0, RET_NEAR(0))
#define LIFTED_NEAR_POPPING(name, bytes) LIFTED_(name, 0, RET_NEAR(bytes))
#define LIFTED_NEAR_UNCHECKED_POPPING(name, bytes) LIFTED_(name, 0, RET_NEAR(bytes))
/* There is no original to run: the program ends with the name. */
void lift_no_original(const char *name);
#define RUN_ORIGINAL(name, popped) lift_no_original(#name)
#else
#define LIFTED_(name, far, ret)                                                  \
    static void lifted_##name(void);                                             \
    static void lifted_ret_##name(void) { lifted_##name(); ret; }                \
    void name(void)                                                              \
    {                                                                            \
        static int verify = -1, original = -1;                                   \
        if (original < 0) original = lift_running_original(#name);               \
        if (original) { orig_##name(); return; }                                 \
        LIFT_POLL();                                                             \
        if (verify < 0) verify = lift_verifying(#name);                          \
        if (verify) lift_verify_call(#name, orig_##name, lifted_ret_##name, far); \
        else lifted_ret_##name();                                                \
    }                                                                            \
    static void lifted_##name(void)

#define LIFTED_FAR(name) LIFTED_(name, 1, RET_FAR(0))
/* A far function that removes its `bytes` of stack arguments itself (retf n). */
#define LIFTED_FAR_POPPING(name, bytes) LIFTED_(name, 1, RET_FAR(bytes))
/* A replacement that is never checked against the original: for functions that wait for the
 * player (running both would show a message twice and take the next key) or for the clock (the
 * check holds the hardware interrupts, so the clock does not move). */
#define LIFTED_FAR_UNCHECKED(name)                                 \
    static void lifted_##name(void);                               \
    void name(void)                                                \
    {                                                              \
        static int original = -1;                                  \
        if (original < 0) original = lift_running_original(#name); \
        if (original) { orig_##name(); return; }                   \
        LIFT_POLL();                                               \
        lifted_##name();                                           \
        RET_FAR(0);                                                \
    }                                                              \
    static void lifted_##name(void)
/* The same for one that removes its `bytes` of stack arguments itself (retf n). */
#define LIFTED_FAR_UNCHECKED_POPPING(name, bytes)                  \
    static void lifted_##name(void);                               \
    void name(void)                                                \
    {                                                              \
        static int original = -1;                                  \
        if (original < 0) original = lift_running_original(#name); \
        if (original) { orig_##name(); return; }                   \
        LIFT_POLL();                                               \
        lifted_##name();                                           \
        RET_FAR(bytes);                                            \
    }                                                              \
    static void lifted_##name(void)
/* A far replacement checked only on the calls where `condition` holds at the entry (it may look at
 * the arguments, arg_far): for functions that wait for the player only in some cases (a battle or
 * a message shown to a human player), checked in the others. */
#define LIFTED_FAR_CHECKED_WHEN(name, condition) LIFTED_FAR_CHECKED_WHEN_POPPING(name, 0, condition)
/* The same for one that removes its `bytes` of stack arguments itself (retf n). */
#define LIFTED_FAR_CHECKED_WHEN_POPPING(name, bytes, condition)                    \
    static void lifted_##name(void);                                               \
    static int lifted_when_##name(void) { return (condition); }                    \
    static void lifted_ret_##name(void) { lifted_##name(); RET_FAR(bytes); }       \
    void name(void)                                                                \
    {                                                                              \
        static int verify = -1, original = -1;                                     \
        if (verify < 0) verify = lift_verifying(#name);                            \
        if (original < 0) original = lift_running_original(#name);                 \
        if (original) { orig_##name(); return; }                                   \
        LIFT_POLL();                                                               \
        if (verify && lifted_when_##name())                                        \
            lift_verify_call(#name, orig_##name, lifted_ret_##name, 1);            \
        else lift_run_unchecked(lifted_ret_##name);                                \
    }                                                                              \
    static void lifted_##name(void)
#define LIFTED_NEAR(name) LIFTED_(name, 0, RET_NEAR(0))
/* An interrupt handler (or a routine reached by a jump that returns for its caller): the body
 * itself returns as the original does (RET_IRET, or a jump on to the previous handler). */
#define LIFTED_INTERRUPT(name) LIFTED_(name, 1, (void)0)
/* A near replacement that is never checked (as LIFTED_FAR_UNCHECKED). */
#define LIFTED_NEAR_UNCHECKED(name)                                    \
    static void lifted_##name(void);                                   \
    void name(void) { LIFT_POLL(); lifted_##name(); RET_NEAR(0); }     \
    static void lifted_##name(void)
/* The same for one that removes its `bytes` of stack arguments itself (ret n). */
#define LIFTED_NEAR_UNCHECKED_POPPING(name, bytes)                     \
    static void lifted_##name(void);                                   \
    void name(void) { LIFT_POLL(); lifted_##name(); RET_NEAR(bytes); } \
    static void lifted_##name(void)
/* A near function that removes its `bytes` of stack arguments itself (ret n). */
#define LIFTED_NEAR_POPPING(name, bytes) LIFTED_(name, 0, RET_NEAR(bytes))

/* In a far replacement, run the original in place (with the stack as at the entry), for a case
 * the replacement leaves to it: the original returns, the macro returns again, so the original's
 * return is undone (`popped`: its ret n). */
#define RUN_ORIGINAL(name, popped)                                         \
    do {                                                                   \
        orig_##name();                                                     \
        SP = (uint16_t)(SP - 4 - (popped)); /* (popped by the original) */ \
    } while (0)

#endif /* RECOL_STANDALONE */

/* ---- Native signatures (docs/NATIVE_SIGNATURES.md) ----
 *
 * A converted function is written with its C signature, marked with the kind of entry it has:
 *
 *     NATIVE_FAR uint8_t map_terrain_native(int16_t x, int16_t y)
 *
 * tools/native_glue.py makes from these its entry (src/game/native_adapters.c: the LIFTED_ macro
 * of that kind, reading the arguments from the emulated stack) and c_map_terrain, what C callers
 * call (src/game/native.h). */
#define NATIVE_FAR
#define NATIVE_NEAR
#define NATIVE_FAR_UNCHECKED
#define NATIVE_NEAR_UNCHECKED
/* A function whose first arguments are in registers (NATIVE_FAR_REGISTERS(AX, DX, BX): the first
 * three, in that order; the others on the stack), and one that also removes its stack arguments
 * itself (retf n: NATIVE_FAR_POPPING(AX, DX), the registers it takes, none or more). */
#define NATIVE_FAR_REGISTERS(...)
#define NATIVE_FAR_POPPING(...)
#define NATIVE_FAR_UNCHECKED_REGISTERS(...)
#define NATIVE_FAR_UNCHECKED_POPPING(...)
#define NATIVE_NEAR_REGISTERS(...)
#define NATIVE_NEAR_POPPING(...)
#define NATIVE_NEAR_UNCHECKED_REGISTERS(...)
#define NATIVE_NEAR_UNCHECKED_POPPING(...)
/* A far function checked only on the calls where `when` (int when(void), in its file) says so
 * (LIFTED_FAR_CHECKED_WHEN): NATIVE_FAR_CHECKED_WHEN(clock_ticks_checked); the registers of its
 * first arguments after it (NATIVE_FAR_CHECKED_WHEN(path_local_search_checked, AX, DX, BX)), and
 * _POPPING for one that removes its stack arguments itself. */
#define NATIVE_FAR_CHECKED_WHEN(...)
#define NATIVE_FAR_CHECKED_WHEN_POPPING(...)
/* A FarPointer result left in ES:DI, not in DX:AX (after the kind: NATIVE_FAR_REGISTERS(CX, DX)
 * NATIVE_RESULT(ES, DI) FarPointer ...). */
#define NATIVE_RESULT(segment, offset)
/* A function that returns its result on some paths only, as the original (which leaves AX as it
 * was on the others): after the kind, NATIVE_RESULT_SOMETIMES int16_t ...; on the paths without a
 * result it returns native_no_result(AX), and the check compares no result for that call. */
#define NATIVE_RESULT_SOMETIMES
extern int native_result_omitted;
static inline uint16_t native_no_result(uint16_t ax)
{
    native_result_omitted = 1;
    return ax;
}

/* The return address the original's call pushed (nothing looks at it: zeros, as
 * call_far_function's). */
#define NATIVE_RETURN_ADDRESS_FAR() (PUSH(0), PUSH(0))
#define NATIVE_RETURN_ADDRESS_NEAR() PUSH(0)

/* Whether c_NAME calls through the entry NAME: when the function is checked (RECOL_VERIFY) or its
 * original runs (RECOL_ORIGINAL), as the calls through the emulated machine did. Never in the
 * standalone build. (`routed`: the caller's static int, -1 until known.) */
#ifdef RECOL_STANDALONE
#define NATIVE_ROUTED(routed, name) ((void)(routed), 0)
#define NATIVE_ROUTED_UNCHECKED(routed, name) ((void)(routed), 0)
#else
static inline int native_routed(int *routed, const char *name, int checked)
{
    if (*routed < 0)
        *routed = (checked && lift_verifying(name)) || lift_running_original(name);
    return *routed;
}
#define NATIVE_ROUTED(routed, name) native_routed(routed, #name, 1)
#define NATIVE_ROUTED_UNCHECKED(routed, name) native_routed(routed, #name, 0)
#endif

/* The entry's result (native_adapters.c): in AX, AL or DX:AX, and what the check compares (only
 * that: what nested calls said of their own results is cleared). */
static inline void native_result_word(uint16_t value)
{
    AX = value;
    lift_result_long = lift_result_byte = lift_result_void = 0;
}
static inline void native_result_byte(uint8_t value)
{
    AX = value;
    lift_result_long = lift_result_void = 0;
    lift_result_byte = 1;
}
static inline void native_result_long(uint32_t value)
{
    AX = (uint16_t)value;
    DX = (uint16_t)(value >> 16);
    lift_result_byte = lift_result_void = 0;
    lift_result_long = 1;
}
/* A far pointer result in other registers (NATIVE_RESULT(ES, DI)): AX is compared, as the entry
 * leaves it (the original does not change it), and DI, as always. */
static inline void native_result_far_in(uint16_t *segment, uint16_t *offset, FarPointer value)
{
    *segment = value.segment;
    *offset = value.offset;
    lift_result_long = lift_result_byte = lift_result_void = 0;
}
static inline void native_result_far(FarPointer value) { native_result_long((uint32_t)value.segment << 16 | value.offset); }
static inline void native_result_void(void)
{
    lift_result_long = lift_result_byte = 0;
    lift_result_void = 1;
}

#endif
