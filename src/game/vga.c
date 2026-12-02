/* The VGA in the resident code (segments 0a0a, 0ade, 0b8b, 0c2e, 0d11, 0d1c): the video mode, the
 * palette written to the DAC a part at each vertical retrace, the palette's colour cycles (CYCLE.DAT:
 * the water and the fires, rotated by the timer's callback) and a pixel's address in mode 0x13.
 *
 * The port operations are the originals', in their order (the emulated ports answer from the
 * clock, and polling them lets the interrupts in). */
#include "frame.h"

enum {
    VGA_SEGMENT = 0xa000,
    DAC_WRITE_INDEX = 0x3c8,
    DAC_DATA = 0x3c9,
    INPUT_STATUS = 0x3da,           /* bit 3: in the vertical retrace */
    BIOS_DATA_SEGMENT = 0x0040,
    BIOS_EQUIPMENT = 0x0010,        /* byte: bits 4-5 the initial video mode (3 monochrome) */
};

/* Waits for the vertical retrace to end, then to start (AL, AH: 8 then). */
static void wait_retrace(void)
{
    DX = INPUT_STATUS;
    AH = 8;
    do
        AL = (uint8_t)(port_in8(DX) & AH);
    while (AL != 0);
    do
        AL = (uint8_t)(port_in8(DX) & AH);
    while (AL == 0);
}

/* `bytes` bytes of the palette from DS:SI to the DAC (its index set), at most `per_retrace` at each
 * retrace with the interrupts off; DI counts down. */
static void write_dac(uint16_t bytes, uint16_t per_retrace)
{
    DX = DAC_DATA;
    DI = bytes;
    do {
        PUSH(DX);
        wait_retrace();
        cpu.iflag = 0;
        DX = POP();
        CX = DI;
        if (CX > per_retrace)
            CX = per_retrace;
        PUSH(CX);
        uint32_t count = CX ? CX : 0x10000;     /* (loop: 0 is 65536) */
        for (uint32_t i = 0; i < count; i++) {
            port_out8(DX, RB(DS, SI));
            SI = (uint16_t)(SI + 1);
        }
        CX = 0;
        cpu.iflag = 1;
        CX = POP();
        DI = (uint16_t)(DI - CX);
    } while (DI != 0);
}

/* The whole palette (768 bytes) written to the DAC. */
LIFTED_FAR_POPPING(palette_set, 4) /* void (char far *palette) */
{
    PUSH(BP);
    BP = SP;
    PUSH(DI);
    PUSH(SI);
    set_data_word(PALETTE_READING, 1);
    BX = 0x300;     /* (PALETTE_COLORS_PER_RETRACE read, then replaced) */
    PUSH(DS);
    SI = frame_arg(0);
    DS = frame_arg(1);
    DX = DAC_WRITE_INDEX;
    AL = 0;
    port_out8(DX, AL);
    write_dac(0x300, BX);
    DS = POP();
    set_data_word(PALETTE_READING, 0);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}

/* `count` colours from `first` written to the DAC, PALETTE_COLORS_PER_RETRACE bytes at each
 * retrace. */
LIFTED_FAR_POPPING(palette_write_range, 4) /* void (int first in AX, int count in DX; char far *palette) */
{
    frame_enter(4);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    uint16_t first = AX, count = DX;
    set_local_word(2, first * 3);
    set_local_word(4, count * 3);
    CX = first;
    set_data_word(PALETTE_READING, 1);
    BX = data_word(PALETTE_COLORS_PER_RETRACE);
    PUSH(DS);
    SI = (uint16_t)(frame_arg(0) + local_word(2));
    DS = frame_arg(1);
    DX = DAC_WRITE_INDEX;
    AX = local_word(8);
    port_out8(DX, AL);
    write_dac(local_word(4), BX);
    DS = POP();
    set_data_word(PALETTE_READING, 0);
    SI = POP();
    DI = POP();
    frame_leave();
}

LIFTED_FAR(wait_vertical_retrace) /* void (void) */
{
    PUSH(BP);
    BP = SP;
    wait_retrace();
    BP = POP();
}

/* The colour cycles' clocks set to now (the cycles to their start) and their colours counted;
 * whether palette_cycle_step rotates them (with more than 16 colours, every third call only). */
LIFTED_FAR(palette_cycle_reset) /* void (int cycling) */
{
    frame_enter(6);
    uint32_t now = call_far_function(clock_ticks, 0) | (uint32_t)DX << 16;
    int16_t i;
    for (i = 0; i < 8; i++) {
        BX = (uint16_t)(i << 2);
        set_data_word((uint16_t)(PALETTE_CYCLE_TIMES + BX), (uint16_t)now);
        set_data_word((uint16_t)(PALETTE_CYCLE_TIMES + BX + 2), (uint16_t)(now >> 16));
    }
    set_data_word(PALETTE_CYCLE_COLORS, 0);
    for (i = 0; (int16_t)data_word(PALETTE_CYCLES) > i; i++) {
        BX = (uint16_t)(i << 2);
        set_data_word(PALETTE_CYCLE_COLORS,
                      (uint16_t)(data_word(PALETTE_CYCLE_COLORS) + data_byte((uint16_t)(PALETTE_CYCLE_RECORDS + BX))));
        set_data_byte((uint16_t)(PALETTE_CYCLE_RECORDS + BX + PALETTE_CYCLE_POSITION), 0);
    }
    set_data_word(PALETTE_CYCLE_DIVIDER, 3);
    if ((int16_t)data_word(PALETTE_CYCLE_COLORS) <= 0x10)
        set_data_word(PALETTE_CYCLE_DIVIDER, 0);
    AX = frame_arg(0);
    DX = (uint16_t)(now >> 16);
    set_data_word(PALETTE_CYCLING, AX);
    frame_leave();
}

/* The timer's callback: each cycle whose time has come (its delay in clock ticks) rotated by one
 * colour, then the cycled colours written to the DAC; not while the DAC is being read, and with
 * many colours only every PALETTE_CYCLE_DIVIDER calls. */
static void cycle_step_body(void)
{
    if (!data_word(PALETTE_CYCLING))
        return;
    uint16_t divider = data_word(PALETTE_CYCLE_DIVIDER);
    set_data_word(PALETTE_CYCLE_CALLS, (uint16_t)(data_word(PALETTE_CYCLE_CALLS) + 1));
    if ((int16_t)data_word(PALETTE_CYCLE_CALLS) < (int16_t)divider)
        return;
    if (data_word(PALETTE_READING))
        return;
    uint32_t now = call_far_function(clock_ticks, 0) | (uint32_t)DX << 16;
    int changed = 0;
    FarPointer palette = data_far_pointer(PALETTE_CYCLE_PALETTE);
    for (int16_t i = 0; (int16_t)data_word(PALETTE_CYCLES) > i; i++) {
        uint16_t cycle = (uint16_t)(i << 2), record = (uint16_t)(PALETTE_CYCLE_RECORDS + cycle);
        uint32_t last = data_word((uint16_t)(PALETTE_CYCLE_TIMES + cycle)) |
                        (uint32_t)data_word((uint16_t)(PALETTE_CYCLE_TIMES + cycle + 2)) << 16;
        uint32_t due = last + data_byte((uint16_t)(record + PALETTE_CYCLE_DELAY));
        if ((int32_t)due > (int32_t)now)
            continue;
        set_data_word((uint16_t)(PALETTE_CYCLE_TIMES + cycle), (uint16_t)now);
        set_data_word((uint16_t)(PALETTE_CYCLE_TIMES + cycle + 2), (uint16_t)(now >> 16));
        uint16_t count = data_byte(record), first = data_byte((uint16_t)(record + PALETTE_CYCLE_FIRST));
        uint16_t position = data_byte((uint16_t)(record + PALETTE_CYCLE_POSITION));
        changed = 1;
        if ((int16_t)count > 1) {
            /* the last colour kept, the others moved up one, the last put first (backwards
             * copies, as the original's) */
            uint16_t last_byte = (uint16_t)(palette.offset + 3 * (count + first) - 1);
            for (int k = 0; k < 3; k++)
                set_data_byte((uint16_t)(PALETTE_CYCLE_SAVED + 2 - k), RB(palette.segment, (uint16_t)(last_byte - k)));
            uint16_t to = last_byte, from = (uint16_t)(last_byte - 3);
            for (uint16_t k = 0; k < (uint16_t)(count * 3 - 3); k++)
                WB(palette.segment, (uint16_t)(to - k), RB(palette.segment, (uint16_t)(from - k)));
            to = (uint16_t)(to - (uint16_t)(count * 3 - 3));
            for (int k = 0; k < 3; k++)
                WB(palette.segment, (uint16_t)(to - k), data_byte((uint16_t)(PALETTE_CYCLE_SAVED + 2 - k)));
            if (++position >= count)
                position = 0;
        }
        set_data_byte((uint16_t)(record + PALETTE_CYCLE_POSITION), (uint8_t)position);
    }
    if (changed) {
        AX = data_byte(PALETTE_CYCLE_RECORDS + PALETTE_CYCLE_FIRST);
        DX = data_word(PALETTE_CYCLE_COLORS);
        call_far_function_popping(palette_write_range, 2, palette.offset, palette.segment);
    }
    set_data_word(PALETTE_CYCLE_CALLS, 0);
}

LIFTED_FAR(palette_cycle_step) /* void (void) */
{
    frame_enter(0xe);
    PUSH(DI);
    PUSH(SI);
    cycle_step_body();
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* The 96 bytes at A000:FF00 (past the screen) kept at A000:FD50 (save), or put back. */
LIFTED_FAR(palette_area_save) /* void (int restore) */
{
    frame_enter(0xa);
    set_local_word(0xa, 0xff00);
    set_local_word(8, VGA_SEGMENT);
    set_local_word(6, 0xfd50);
    set_local_word(4, VGA_SEGMENT);
    set_local_word(2, 0x60);
    if (frame_arg(0))
        call_far_function(crt_far_memcpy, 5, 0xff00, VGA_SEGMENT, 0xfd50, VGA_SEGMENT, 0x60);
    else
        call_far_function(crt_far_memcpy, 5, 0xfd50, VGA_SEGMENT, 0xff00, VGA_SEGMENT, 0x60);
    frame_leave();
}

/* The mode remembered (VIDEO_MODE), and set through the BIOS if asked. */
LIFTED_FAR(video_set_mode) /* void (int mode, int set) */
{
    PUSH(BP);
    BP = SP;
    AX = frame_arg(0);
    set_data_word(VIDEO_MODE, AX);
    if (frame_arg(1)) {
        AX = frame_arg(0);
        AH = 0;
        cpu_int(0x10);
    }
    BP = POP();
}

/* ES:DI the address of pixel (CX, DX) in mode 0x13 (DX: y * 256). */
LIFTED_FAR(vga_pixel_address) /* char far *(int x in CX, int y in DX) in ES:DI */
{
    DI = VGA_SEGMENT;
    ES = DI;
    DX = (uint16_t)(DX << 6);
    DI = DX;
    DX = (uint16_t)(DX << 2);
    DI = (uint16_t)(DI + DX + CX);
}

/* The BIOS's equipment word told of a colour (0x20: 80 columns) or monochrome (mode 7) display. */
LIFTED_FAR(bios_set_display_adapter) /* void (int mode in AX) */
{
    CX = AX;
    BX = BIOS_DATA_SEGMENT;
    ES = BX;
    BX = BIOS_EQUIPMENT;
    WB(ES, BX, (uint8_t)(RB(ES, BX) & 0xcf));
    AL = CX == 7 ? 0x30 : 0x20;
    WB(ES, BX, (uint8_t)(RB(ES, BX) | AL));
}
