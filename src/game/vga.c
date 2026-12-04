/* The VGA in the resident code (segments 0a0a, 0ade, 0b8b, 0c2e, 0d11, 0d1c): the video mode, the
 * palette written to the DAC a part at each vertical retrace, the palette's colour cycles (CYCLE.DAT:
 * the water and the fires, rotated by the timer's callback) and a pixel's address in mode 0x13.
 *
 * The port operations are the originals', in their order (the emulated ports answer from the
 * clock, and polling them lets the interrupts in); the DAC's are the renderer's (renderer.h). */
#include "frame.h"
#include "renderer.h"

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
            render_palette_write(RB(DS, SI));     /* (DX: the DAC's data port) */
            SI = (uint16_t)(SI + 1);
        }
        CX = 0;
        cpu.iflag = 1;
        CX = POP();
        DI = (uint16_t)(DI - CX);
    } while (DI != 0);
}

/* The whole palette (768 bytes) written to the DAC. */
NATIVE_FAR_POPPING() void palette_set_native(FarPointer palette)
{
    PUSH(BP);
    BP = SP;
    PUSH(DI);
    PUSH(SI);
    set_data_word(PALETTE_READING, 1);
    BX = 0x300;     /* (PALETTE_COLORS_PER_RETRACE read, then replaced) */
    PUSH(DS);
    SI = palette.offset;
    DS = palette.segment;
    DX = DAC_WRITE_INDEX;
    AL = 0;
    render_palette_write_index(AL);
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
NATIVE_FAR_POPPING(AX, DX) void palette_write_range_native(uint16_t first, uint16_t count, FarPointer palette)
{
    frame_enter(4);
    PUSH(count);
    PUSH(first);
    PUSH(DI);
    PUSH(SI);
    set_local_word(2, first * 3);
    set_local_word(4, count * 3);
    CX = first;
    set_data_word(PALETTE_READING, 1);
    BX = data_word(PALETTE_COLORS_PER_RETRACE);
    PUSH(DS);
    SI = (uint16_t)(palette.offset + local_word(2));
    DS = palette.segment;
    DX = DAC_WRITE_INDEX;
    AX = local_word(8);
    render_palette_write_index(AL);
    write_dac(local_word(4), BX);
    DS = POP();
    set_data_word(PALETTE_READING, 0);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* Returns what the original leaves in AX. */
NATIVE_FAR uint16_t wait_vertical_retrace_native(void)
{
    PUSH(BP);
    BP = SP;
    wait_retrace();
    BP = POP();
    return AX;
}

/* The colour cycles' clocks set to now (the cycles to their start) and their colours counted;
 * whether palette_cycle_step rotates them (with more than 16 colours, every third call only). */
/* Returns the argument (the original leaves it in AX, the clock's high word in DX). */
NATIVE_FAR uint16_t palette_cycle_reset_native(uint16_t cycling)
{
    frame_enter(6);
    uint32_t now = c_clock_ticks();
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
    DX = (uint16_t)(now >> 16);
    set_data_word(PALETTE_CYCLING, cycling);
    frame_leave();
    return cycling;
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
    uint32_t now = c_clock_ticks();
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
        c_palette_write_range(data_byte(PALETTE_CYCLE_RECORDS + PALETTE_CYCLE_FIRST), data_word(PALETTE_CYCLE_COLORS),
                              palette);
    }
    set_data_word(PALETTE_CYCLE_CALLS, 0);
}

NATIVE_FAR void palette_cycle_step_native(void)
{
    frame_enter(0xe);
    PUSH(DI);
    PUSH(SI);
    cycle_step_body();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The 96 bytes at A000:FF00 (past the screen: data, game.h) kept at A000:FD50 (save), or put
 * back. */
/* Returns what the original leaves in AX (the copy's destination offset). */
NATIVE_FAR uint16_t palette_area_save_native(uint16_t restore)
{
    frame_enter(0xa);
    set_local_word(0xa, KEPT_PALETTE_AREA);
    set_local_word(8, VGA_SEGMENT);
    set_local_word(6, KEPT_PALETTE_AREA_SAVED);
    set_local_word(4, VGA_SEGMENT);
    set_local_word(2, 0x60);
    FarPointer copied;
    if (restore)
        copied = c_crt_far_memcpy(far_pointer(VGA_SEGMENT, KEPT_PALETTE_AREA),
                                  far_pointer(VGA_SEGMENT, KEPT_PALETTE_AREA_SAVED), 0x60);
    else
        copied = c_crt_far_memcpy(far_pointer(VGA_SEGMENT, KEPT_PALETTE_AREA_SAVED),
                                  far_pointer(VGA_SEGMENT, KEPT_PALETTE_AREA), 0x60);
    frame_leave();
    return copied.offset;
}

/* The mode remembered (VIDEO_MODE), and set through the BIOS if asked. */
/* Returns what the original leaves in AX. */
NATIVE_FAR uint16_t video_set_mode_native(uint16_t mode, uint16_t set)
{
    PUSH(BP);
    BP = SP;
    AX = mode;
    set_data_word(VIDEO_MODE, AX);
    if (set) {
        AX = mode;
        AH = 0;
        cpu_int(0x10);
    }
    BP = POP();
    return AX;
}

/* The address of pixel (x, y) in mode 0x13, in ES:DI. */
NATIVE_FAR_REGISTERS(CX, DX) NATIVE_RESULT(ES, DI) FarPointer vga_pixel_address_native(uint16_t x, uint16_t y)
{
    DX = (uint16_t)(y << 8);   /* (left in DX, y * 256, as the original leaves it) */
    return far_pointer(VGA_SEGMENT, (uint16_t)((y << 6) + (y << 8) + x));
}

/* The BIOS's equipment word told of a colour (0x20: 80 columns) or monochrome (mode 7) display. */
/* Returns what the original leaves in AX. */
NATIVE_FAR_REGISTERS(AX) uint16_t bios_set_display_adapter_native(uint16_t mode)
{
    CX = mode;
    BX = BIOS_DATA_SEGMENT;
    ES = BX;
    BX = BIOS_EQUIPMENT;
    WB(ES, BX, (uint8_t)(RB(ES, BX) & 0xcf));
    AL = CX == 7 ? 0x30 : 0x20;
    WB(ES, BX, (uint8_t)(RB(ES, BX) | AL));
    return AX;
}
