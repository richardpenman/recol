/* The game's clock (segments 0a29, 0c0c, 0c10): its own timer interrupt, installed over the BIOS's.
 *
 * timer_install sets the PIT to 1960 (about 609 interrupts a second). The handler does nothing on
 * every other interrupt; on the others it runs on a stack of its own (DS:0484), lets the sound
 * driver play (sound_driver_service while the driver asked for it), and every fifth time counts
 * the game's clock (TIMER_CLOCK, about 61 a second: clock_ticks reads it once installed), lets the
 * sound driver tick, and calls the callback (palette_cycle_step) on another stack (DS:0384),
 * unless it is still running. The BIOS's handler gets every third of those (its clock and the
 * diskette motor), the keyboard's insert state cleared before.
 *
 * The handler and the routines it calls run with the registers the original pushes and pops
 * (where the pushes land on its own stacks, compared by the verification). */
#include "game.h"
#include "lift.h"
#include "native.h"

enum {
    TIMER_SEGMENT = 0x0b39,         /* this code's segment: the BIOS's vector kept at its offset 0 */
    TIMER_HANDLER_OFFSET = 0x0004,
    PIT_DIVISOR = 0x07a8,
    TIMER_STACK_TOP = 0x0484 + 0xfe,
    TIMER_CALLBACK_STACK_TOP = 0x0384 + 0xfe,
    BIOS_DATA_SEGMENT = 0x0040,
    BIOS_KEYBOARD_FLAGS = 0x0017,   /* byte: 0x20 num lock... cleared: 0xdf */
    BIOS_CLOCK = 0x006c,            /* long: the BIOS's ticks (18.2 a second) */
};

/* A far call to a routine of the program with the original's return address on the stack. */
static void far_call_at(RecompFn routine, uint16_t return_segment, uint16_t return_offset)
{
    PUSH(return_segment);
    PUSH(return_offset);
    routine();
}

static void push_registers_service(void)
{
    PUSH(BX); PUSH(CX); PUSH(DX); PUSH(SI); PUSH(DI); PUSH(BP); PUSH(DS); PUSH(ES);
}
static void pop_registers_service(void)
{
    ES = POP(); DS = POP(); BP = POP(); DI = POP(); SI = POP(); DX = POP(); CX = POP(); BX = POP();
}

/* The interrupted program's stack back, the interrupt acknowledged, the registers popped. */
static void timer_return(void)
{
    AX = DATA_SEGMENT;
    DS = AX;
    cpu.iflag = 0;
    SS = data_word(TIMER_SAVED_SS);
    SP = data_word(TIMER_SAVED_SP);
}
static void timer_acknowledge_and_return(void)
{
    AL = 0x20;
    port_out8(0x20, AL);
    DS = POP();
    AX = POP();
    RET_IRET();
}

/* On to the BIOS's handler (its clock): the keyboard's insert state cleared first. */
static void timer_chain_to_bios(void)
{
    set_data_byte(TIMER_BIOS_COUNTDOWN, 3);
    PUSH(BX);
    AX = BIOS_DATA_SEGMENT;
    DS = AX;
    BX = BIOS_KEYBOARD_FLAGS;
    WB(DS, BX, (uint8_t)(RB(DS, BX) & 0xdf));
    BX = POP();
    AX = DATA_SEGMENT;
    DS = AX;
    cpu.iflag = 0;
    SS = data_word(TIMER_SAVED_SS);
    SP = data_word(TIMER_SAVED_SP);
    DS = POP();
    AX = POP();
    cpu_call_far(RW(TIMER_SEGMENT, 2), RW(TIMER_SEGMENT, 0));
}

LIFTED_INTERRUPT(timer_interrupt) /* the PIT's interrupt (int 8) */
{
    PUSH(AX);
    PUSH(DS);
    AX = DATA_SEGMENT;
    DS = AX;
    uint32_t ticks = (uint32_t)(data_word(TIMER_TICKS) | data_word(TIMER_TICKS + 2) << 16) + 1;
    set_data_word(TIMER_TICKS, (uint16_t)ticks);
    set_data_word(TIMER_TICKS + 2, (uint16_t)(ticks >> 16));
    if (ticks & 1) {
        timer_acknowledge_and_return();
        return;
    }
    set_data_word(TIMER_SAVED_SS, SS);
    set_data_word(TIMER_SAVED_SP, SP);
    SS = AX;
    SP = TIMER_STACK_TOP;
    if (data_byte(TIMER_SOUND_SERVICE)) {
        push_registers_service();
        far_call_at(sound_driver_service, TIMER_SEGMENT, 0x005d);
        pop_registers_service();
    }
    uint8_t countdown = (uint8_t)(data_byte(TIMER_SOUND_COUNTDOWN) - 1);
    set_data_byte(TIMER_SOUND_COUNTDOWN, countdown);
    if (countdown != 0) {
        if (data_word(TIMER_CHAIN_PENDING) == 0) {
            timer_return();
            timer_acknowledge_and_return();
            return;
        }
        set_data_word(TIMER_CHAIN_PENDING, 0);
        timer_chain_to_bios();
        return;
    }
    set_data_byte(TIMER_SOUND_COUNTDOWN, 5);
    if (data_word(TIMER_SOUND_DRIVER)) {
        PUSH(BX); PUSH(CX); PUSH(DX); PUSH(SI); PUSH(DI); PUSH(ES); PUSH(DS); PUSH(BP);
        far_call_at(sound_driver_tick, TIMER_SEGMENT, 0x0094);
        BP = POP(); DS = POP(); ES = POP(); DI = POP(); SI = POP(); DX = POP(); CX = POP(); BX = POP();
        if (AX)
            set_data_word(TIMER_SOUND_SERVICE, (int16_t)AX < 0 ? 0 : 0xffff);
    }
    uint32_t clock = (uint32_t)(data_word(TIMER_CLOCK) | data_word(TIMER_CLOCK + 2) << 16) + 1;
    set_data_word(TIMER_CLOCK, (uint16_t)clock);
    set_data_word(TIMER_CLOCK + 2, (uint16_t)(clock >> 16));
    if (data_word(TIMER_CALLBACK_SET)) {
        if (data_word(TIMER_CALLBACK_RUNNING)) {
            set_data_word(TIMER_CALLBACK_MISSED, (uint16_t)(data_word(TIMER_CALLBACK_MISSED) + 1));
        } else {
            uint8_t chain = (uint8_t)(data_byte(TIMER_BIOS_COUNTDOWN) - 1);
            set_data_byte(TIMER_BIOS_COUNTDOWN, chain);
            if (chain == 0)
                set_data_word(TIMER_CHAIN_PENDING, 0xffff);
            /* the callback, interruptible, on its own stack */
            cpu.iflag = 0;
            set_data_word(TIMER_CALLBACK_RUNNING, 1);
            AL = 0x20;
            port_out8(0x20, AL);
            AX = data_word(TIMER_SAVED_SS);
            set_data_word(TIMER_CALLBACK_SAVED_SS, AX);
            AX = data_word(TIMER_SAVED_SP);
            set_data_word(TIMER_CALLBACK_SAVED_SP, AX);
            AX = DATA_SEGMENT;
            SS = AX;
            SP = TIMER_CALLBACK_STACK_TOP;
            cpu.iflag = 1;
            PUSH(BX); PUSH(CX); PUSH(DX); PUSH(ES);
            cpu.df = 0;
            PUSH(TIMER_SEGMENT);
            PUSH(0x0109);
            cpu_call_far(data_word(TIMER_CALLBACK + 2), data_word(TIMER_CALLBACK));
            ES = POP(); DX = POP(); CX = POP(); BX = POP();
            cpu.iflag = 0;
            SS = data_word(TIMER_CALLBACK_SAVED_SS);
            SP = data_word(TIMER_CALLBACK_SAVED_SP);
            set_data_word(TIMER_CALLBACK_RUNNING, 0);
            DS = POP();
            AX = POP();
            RET_IRET();
            return;
        }
    }
    uint8_t chain = (uint8_t)(data_byte(TIMER_BIOS_COUNTDOWN) - 1);
    set_data_byte(TIMER_BIOS_COUNTDOWN, chain);
    if (chain != 0) {
        timer_return();
        timer_acknowledge_and_return();
        return;
    }
    timer_chain_to_bios();
}

/* The handler installed (the BIOS's kept), the PIT sped up, the clock read from TIMER_CLOCK. */
/* Returns what the original leaves in AX. */
NATIVE_FAR uint16_t timer_install_native(void)
{
    set_data_word(TIMER_SOUND_DRIVER, 0);
    set_data_word(TIMER_SOUND_SERVICE, 0);
    set_data_byte(TIMER_SOUND_COUNTDOWN, 1);
    set_data_byte(TIMER_BIOS_COUNTDOWN, 1);
    set_data_byte(TIMER_UNUSED_COUNTDOWN, 1);
    set_data_word(TIMER_CLOCK, 0);
    set_data_word(TIMER_CLOCK + 2, 0);
    set_data_word(TIMER_TICKS, 0);
    set_data_word(TIMER_TICKS + 2, 0);
    set_data_word(TIMER_CALLBACK_RUNNING, 0);
    AX = 0x3508;
    cpu_int(0x21);
    WW(TIMER_SEGMENT, 0, BX);
    BX = ES;
    WW(TIMER_SEGMENT, 2, BX);
    PUSH(DS);
    DX = TIMER_HANDLER_OFFSET;
    DS = TIMER_SEGMENT;
    AX = 0x2508;
    cpu_int(0x21);
    DS = POP();
    c_timer_set_divisor(PIT_DIVISOR);
    AX = DATA_SEGMENT;
    set_data_word(CLOCK_SOURCE + 2, AX);
    AX = TIMER_CLOCK;
    set_data_word(CLOCK_SOURCE, AX);
    set_data_word(TIMER_INSTALLED, 0xffff);
    return AX;
}

/* The BIOS's handler back, the PIT at its usual rate, the clock read from the BIOS's. Returns
 * what the original leaves in AX. */
NATIVE_FAR uint16_t timer_uninstall_native(void)
{
    if (data_word(TIMER_INSTALLED)) {
        PUSH(DS);
        DX = RW(TIMER_SEGMENT, 2);
        DS = DX;
        DX = RW(TIMER_SEGMENT, 0);
        AX = 0x2508;
        cpu_int(0x21);
        DS = POP();
        c_timer_set_divisor(0);
        AX = BIOS_DATA_SEGMENT;
        set_data_word(CLOCK_SOURCE + 2, AX);
        AX = BIOS_CLOCK;
        set_data_word(CLOCK_SOURCE, AX);
    }
    set_data_word(TIMER_INSTALLED, 0);
    return AX;
}

/* Returns the driver (the original leaves it in AX). */
NATIVE_FAR uint16_t timer_set_sound_driver_native(uint16_t driver)
{
    set_data_word(TIMER_SOUND_DRIVER, driver);
    set_data_word(TIMER_SOUND_SERVICE, 0);
    return driver;
}

/* The function the interrupt calls (none: a null pointer), set with the interrupts off. Returns
 * whether there is one (what the original leaves in AX: its words or'ed). */
NATIVE_FAR uint16_t timer_set_callback_native(FarPointer callback)
{
    uint8_t interrupts = cpu.iflag;
    cpu.iflag = 0;
    set_data_word(TIMER_CALLBACK, callback.offset);
    set_data_word(TIMER_CALLBACK + 2, callback.segment);
    AX = callback.segment | callback.offset;
    set_data_word(TIMER_CALLBACK_RUNNING, 0);
    set_data_word(TIMER_CALLBACK_MISSED, 0);
    set_data_word(TIMER_CHAIN_PENDING, 0);
    set_data_word(TIMER_CALLBACK_SET, AX);
    cpu.iflag = interrupts;
    return AX;
}

/* The clock: the game's (TIMER_CLOCK) once the timer is installed, else the BIOS's. Checked on
 * its first 4000 calls only: the game waits by calling it in loops (millions of calls), and a
 * checked call costs copies of the whole memory. */
static long clock_ticks_calls;
int clock_ticks_checked(void) { return ++clock_ticks_calls <= 4000; }
NATIVE_FAR_CHECKED_WHEN(clock_ticks_checked) uint32_t clock_ticks_native(void)
{
    FarPointer clock = data_far_pointer(CLOCK_SOURCE);
    ES = clock.segment;   /* (left in ES:BX, as the original leaves it) */
    BX = clock.offset;
    return far_long(clock, 0);
}

static long bios_timer_ticks_calls;
int bios_timer_ticks_checked(void) { return ++bios_timer_ticks_calls <= 4000; }
NATIVE_FAR_CHECKED_WHEN(bios_timer_ticks_checked) uint32_t bios_timer_ticks_native(void)
{
    ES = BIOS_DATA_SEGMENT;   /* (left in ES:BX, as the original leaves it) */
    BX = BIOS_CLOCK;
    return RW(ES, BX) | (uint32_t)RW(ES, (uint16_t)(BX + 2)) << 16;
}

/* The interrupts counted (about 609 a second). Checked on its first 4000 calls only (as
 * clock_ticks: waited on in loops). */
static long timer_ticks_calls;
int timer_ticks_checked(void) { return ++timer_ticks_calls <= 4000; }
NATIVE_FAR_CHECKED_WHEN(timer_ticks_checked) uint32_t timer_ticks_native(void)
{
    return data_word(TIMER_TICKS) | (uint32_t)data_word(TIMER_TICKS + 2) << 16;
}

/* The PIT's channel 0 divisor (0: 65536, the BIOS's 18.2 a second). */
/* Returns what the original leaves in AX. */
NATIVE_FAR uint16_t timer_set_divisor_native(uint16_t divisor)
{
    cpu.iflag = 0;
    port_out8(0x43, 0x36);
    AX = divisor;
    port_out8(0x40, AL);
    AL = AH;
    port_out8(0x40, AL);
    cpu.iflag = 1;
    return AX;
}
