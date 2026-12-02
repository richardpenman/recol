/* The palette, the sound driver and the debug log (overlay 30): the VGA's palette read and written
 * through its ports (timed against the vertical retrace, to tell how much can be written in one),
 * palettes read from files and faded out, the sound driver loaded and initialised, numbers drawn on
 * the map's tiles (the debug displays), lines added to VICEROY.LOG.
 *
 * The port operations are those of the originals, in their order (the emulated ports answer from
 * the clock and the DAC). palette_fade_out waits for the clock: not checked. */
#include "frame.h"


static void timer_latch(void) { port_out8(0x43, 0); }
static uint16_t timer_read(void)
{
    uint8_t low = port_in8(0x40);
    return (uint16_t)(low | port_in8(0x40) << 8);
}
static void wait_retrace_end(void)
{
    while (port_in8(0x3da) & 8)
        ;
}
static void wait_retrace_start(void)
{
    while (!(port_in8(0x3da) & 8))
        ;
}

/* `count` colours from `first` written to the DAC from the palette (3 bytes a colour), the
 * interrupts off; the PIT ticks it took. */
LIFTED_FAR_POPPING(palette_write_timed, 4) /* int (int first in AX, int count in DX; char far *palette) */
{
    uint16_t first = AX, count = DX;
    frame_enter(4);
    PUSH(DX);
    PUSH(AX);
    PUSH(SI);
    FarPointer palette = far_pointer_add(far_pointer(frame_arg(1), frame_arg(0)), (uint16_t)(first * 3));
    uint16_t bytes = (uint16_t)(count * 3);
    cpu.iflag = 0;
    timer_latch();
    uint16_t start = timer_read();
    port_out8(0x3c8, (uint8_t)first);
    for (uint16_t i = 0; i < bytes; i++)
        port_out8(0x3c9, far_byte(palette, i));
    timer_latch();
    uint16_t end = timer_read();
    cpu.iflag = 1;
    SI = POP();
    frame_leave();
    result_word((uint16_t)(start - end));
}

/* The vertical retrace timed (32 of them), then how many colours can be written in one, by
 * halving steps from 128 (PALETTE_COLOURS_PER_RETRACE x 14 ...; 32 when not even one fits). */
static void measure_speed_body(void)
{
    enum { PALETTE = 0x300 };
    set_data_word(PALETTE_FAST_WRITES, 0);
    uint16_t total = 0;
    for (int i = 0; i < 0x20; i++) {
        cpu.iflag = 0;
        wait_retrace_end();
        wait_retrace_start();
        timer_latch();
        uint16_t start = timer_read();
        wait_retrace_end();
        timer_latch();
        uint16_t end = timer_read();
        cpu.iflag = 1;
        total = (uint16_t)(total + (uint16_t)(start - end));
    }
    set_data_word(RETRACE_TICKS, (uint16_t)(total >> 5));
    call_far_function_popping(palette_read_vga, 2, local_address(PALETTE), SS);
    int16_t step = 0x40, count = 0x80, fits = 0;
    for (int16_t tries = 0; (step > 2 || fits == 0) && tries < 0x40; tries++) {
        AX = 0;
        DX = U16(count);
        uint16_t ticks = call_far_function_popping(palette_write_timed, 2, local_address(PALETTE), SS);
        if (data_word(RETRACE_TICKS) >= ticks) {
            count = (int16_t)(count + step > 0x100 ? 0x100 : count + step);
            fits = 1;
        } else {
            count = (int16_t)(count - step < 1 ? 1 : count - step);
            fits = 0;
        }
        if (step > 2)
            step >>= 1;
    }
    set_data_word(PALETTE_COLOURS_PER_RETRACE, fits == 0 ? 0x20 : U16(count * 14));
    set_data_word(PALETTE_BYTES_PER_RETRACE, (uint16_t)(data_word(PALETTE_COLOURS_PER_RETRACE) * 3));
    set_data_word(PALETTE_SPEED_MEASURED, 1);
}

LIFTED_FAR(palette_measure_speed) /* void (void) */
{
    frame_enter(0x30a);
    PUSH(DI);
    measure_speed_body();
    DI = POP();
    frame_leave();
    result_none();
}

/* The DAC's 256 colours read into the palette, 64 at a time, each after a retrace starts. */
LIFTED_FAR_POPPING(palette_read_vga, 4) /* void (char far *palette) */
{
    PUSH(BP);
    BP = SP;
    FarPointer palette = far_pointer(frame_arg(1), frame_arg(0));
    set_data_word(PALETTE_READING, 1);
    uint16_t left = 0x300, done = 0;
    port_out8(0x3c7, 0);
    do {
        wait_retrace_end();
        wait_retrace_start();
        cpu.iflag = 0;
        uint16_t count = left > 0x40 ? 0x40 : left;
        for (uint16_t i = 0; i < count; i++)
            set_far_byte(palette, done++, port_in8(0x3c9));
        cpu.iflag = 1;
        left = (uint16_t)(left - count);
    } while (left != 0);
    ES = palette.segment;
    set_data_word(PALETTE_READING, 0);
    frame_leave();
    result_none();
}

/* A number drawn on a tile in view, near its centre (TINY_FONT; on a black box at zoom 0). */
static void draw_number_body(void)
{
    enum { TEXT = 0x50, PIXEL_X = 0x52, PIXEL_Y = 0x54 };
    int16_t x = frame_int(0), y = frame_int(1);
    uint16_t number = frame_arg(2), colour = frame_arg(3);
    if (!CALLF(map_tile_in_view, U16(x), U16(y)))
        return;
    int16_t px = (int16_t)(((int16_t)data_word(VIEW_MARGIN_X) - (int16_t)data_word(VIEW_LEFT) + x) *
                           (int16_t)data_word(VIEW_TILE_PIXELS_COPY));
    int16_t py = (int16_t)(((int16_t)data_word(VIEW_MARGIN_Y) - (int16_t)data_word(VIEW_TOP) + y) *
                               (int16_t)data_word(VIEW_TILE_PIXELS) + 8);
    set_local_byte(TEXT, 0);
    CALLF(text_append_number, local_address(TEXT), SS, number);
    AX = 0;
    int16_t width = (int16_t)(call_far_function_popping(font_text_width, 4, local_address(TEXT), SS, data_word(TINY_FONT),
                                                        data_word(TINY_FONT + 2)) + 1);
    int zoom = (int16_t)data_word(VIEW_ZOOM);
    px = (int16_t)(px + (7 >> zoom));
    py = (int16_t)(py + (6 >> zoom));
    if (zoom == 0) {
        AX = U16(px - 1);
        DX = U16(py - 1);
        BX = U16(width);
        call_far_function_popping(fill_rectangle, 6, 0, 7, SURFACE_WORDS(MAP_NUMBER_SURFACE));
    }
    AX = 0xffff;
    DX = colour;
    BX = colour;
    call_far_function_popping(font_set_colors, 1, colour);
    AX = U16(px);
    DX = U16(py);
    BX = MAP_NUMBER_SURFACE;
    call_far_function_popping(font_draw_text, 5, 0, local_address(TEXT), SS, data_word(TINY_FONT), data_word(TINY_FONT + 2));
}

LIFTED_FAR(map_tile_draw_number) /* void (int x, int y, int number, int colour) */
{
    frame_enter(0x56);
    draw_number_body();
    frame_leave();
    result_none();
}

/* A palette file (0x300 bytes) read into the palette: 0 when read, 1 otherwise. */
LIFTED_FAR_POPPING(palette_load, 4) /* int (char *name in BX; char far *palette) */
{
    enum { BUFFER = 0x302 };
    uint16_t name = BX;
    frame_enter(0x302);
    PUSH(BX);
    PUSH(SI);
    int16_t failed = 1;
    BX = READ_BINARY_MODE;
    uint16_t file = call_far_function_popping(game_file_open, 2, name, DS);
    if (file && CALLF(crt_fread, local_address(BUFFER), 0x300, 1, file)) {
        CALLF(crt_far_memcpy, frame_arg(0), frame_arg(1), local_address(BUFFER), SS, 0x300);
        failed = 0;
    }
    if (file)
        CALLF(crt_fclose, file);
    SI = POP();
    frame_leave();
    result_word(U16(failed));
}

/* The palette's 768 bytes shifted right (rounded, at least 1) into another: the steps of a fade. */
LIFTED_FAR(palette_scale_down) /* void (char far *from, char far *to, int shift) */
{
    PUSH(BP);
    BP = SP;
    FarPointer from = far_pointer(frame_arg(1), frame_arg(0)), to = far_pointer(frame_arg(3), frame_arg(2));
    uint16_t shift = frame_arg(4) & 0xff;
    for (uint16_t i = 0; i < 0x300; i++) {
        uint8_t value = far_byte(from, i);
        uint8_t carry = shift && shift <= 8 ? (uint8_t)(value >> (shift - 1) & 1) : 0;
        value = (uint8_t)((shift < 8 ? value >> shift : 0) + carry);
        if (value == 0)
            value = 1;
        set_far_byte(to, i, value);
    }
    ES = to.segment;
    frame_leave();
    result_none();
}

/* The palette faded to black: an eighth of each colour (palette_scale_down) taken off each step,
 * a step every `ticks` (the clock), until all are 0. */
static void fade_out_body(void)
{
    enum { TICKS = 0x314, STEP = 0x30a };
    FarPointer palette = far_pointer(frame_arg(1), frame_arg(0));
    set_data_word(TIMER_TICKS + 2, 0);
    set_data_word(TIMER_TICKS, 0);
    CALLF(palette_scale_down, palette.offset, palette.segment, local_address(STEP), SS, 3);
    int changed;
    do {
        changed = 0;
        CALLF0(timer_ticks);
        int32_t until = (int32_t)((uint32_t)DX << 16 | AX) + (int16_t)local_word(TICKS);
        for (uint16_t i = 0; i < 0x300; i++) {
            uint8_t value = far_byte(palette, i), step = RB(SS, (uint16_t)(local_address(STEP) + i));
            value = value >= step ? (uint8_t)(value - step) : 0;
            set_far_byte(palette, i, value);
            if (value)
                changed = 1;
        }
        call_far_function_popping(palette_set, 2, palette.offset, palette.segment);
        int32_t now;
        do {
            IRQ_POLL();
            CALLF0(timer_ticks);
            now = (int32_t)((uint32_t)DX << 16 | AX);
        } while ((int16_t)(now >> 16) < (int16_t)(until >> 16) ||
                 ((int16_t)(now >> 16) == (int16_t)(until >> 16) && (uint16_t)now < (uint16_t)until));
    } while (changed);
}

LIFTED_FAR_UNCHECKED_POPPING(palette_fade_out, 4) /* void (int ticks in AX; char far *palette) */
{
    frame_enter(0x312);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    fade_out_body();
    SI = POP();
    DI = POP();
    frame_leave();
}

/* CYCLE.DAT read into PALETTE_CYCLES (none: the count 0). */
LIFTED_FAR(palette_cycles_load) /* void (void) */
{
    frame_enter(2);
    set_data_word(PALETTE_CYCLES, 0);
    BX = CYCLES_FILE_MODE;
    uint16_t file = call_far_function_popping(game_file_open, 2, CYCLES_FILE_NAME, DS);
    if (file)
        CALLF(crt_fread, PALETTE_CYCLES, 0x22, 1, file);
    if (file)
        CALLF(crt_fclose, file);
    frame_leave();
    result_none();
}

/* The sound driver stopped and unloaded. */
LIFTED_FAR(sound_shutdown) /* void (void) */
{
    if (data_word(SOUND_DRIVER_SEGMENT)) {
        CALLF(sound_driver_command, 0);
        CALLF(timer_set_sound_driver, 0);
        CALLF0(sound_driver_shutdown);
        CALLF(sound_driver_unload, data_word(SOUND_DRIVER_SEGMENT));
        CALLF0(sound_driver_unlink);
    }
    set_data_word(SOUND_DRIVER_SEGMENT, 0);
    result_none();
}

/* The sound driver's file (its name's '#' replaced by the letter) loaded, linked and initialised
 * with the card's settings (tried again while it fails); the timer told. Its segment, or 0. */
static void sound_initialize_body(uint16_t letter, uint16_t settings, uint16_t name)
{
    enum { NAME = 0x50, PATH = 0xa0, SETTINGS = 0xa2 };
    CALLF(crt_strcpy, local_address(NAME), name);
    for (uint16_t at = local_address(NAME); RB(SS, at); at++) {
        set_local_word(SETTINGS, settings);
        if (RB(SS, at) == '#')
            WB(SS, at, (uint8_t)letter);
    }
    if (data_word(SOUND_DRIVER_PATH_GIVEN))
        CALLF(crt_strcpy, local_address(PATH), local_address(NAME));
    else
        CALLF(game_file_path, local_address(PATH), SS, local_address(NAME), SS);
    CALLF0(sound_shutdown);
    uint16_t driver = CALLF(sound_driver_load, local_address(PATH), SS);
    set_data_word(SOUND_DRIVER_SEGMENT, driver);
    if (driver) {
        SI = frame_arg(0);      /* (the registers as the original has them: the driver sees them) */
        CALLF(sound_driver_link, driver);
        if (CALLF(sound_driver_init, settings, frame_arg(5), frame_arg(4), frame_arg(3), frame_arg(2), frame_arg(1),
                  frame_arg(0))) {
            set_local_word(SETTINGS, settings);
            DI = frame_arg(1);
            while (CALLF(sound_driver_init, local_word(SETTINGS), frame_arg(5), frame_arg(4), frame_arg(3), frame_arg(2),
                         frame_arg(1), frame_arg(0)))
                ;
        }
    } else
        CALLF0(sound_driver_unlink);
    CALLF(timer_set_sound_driver, data_word(SOUND_DRIVER_SEGMENT));
    result_word(data_word(SOUND_DRIVER_SEGMENT));
}

LIFTED_FAR_UNCHECKED_POPPING(sound_initialize, 0xc) /* int (char letter in AX, int settings in DX, char *name in BX;
                                            6 words: the card's settings) */
{
    uint16_t letter = AX, settings = DX, name = BX;
    frame_enter(0xa0);
    PUSH(DX);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    DI = settings;      /* (as the original: the DOS calls made under it see these) */
    CX = name;
    sound_initialize_body(letter, settings, name);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* A line added to VICEROY.LOG (made anew by the first): three numbers and a string. */
LIFTED_FAR(debug_log) /* void (int a, int b, int c, char *text) */
{
    frame_enter(2);
    uint16_t file = data_byte(DEBUG_LOG_OPENED) == 0 ? CALLF(crt_fopen, DEBUG_LOG_NAME, DEBUG_LOG_CREATE_MODE)
                                                     : CALLF(crt_fopen, DEBUG_LOG_NAME_AGAIN, DEBUG_LOG_APPEND_MODE);
    if (file) {
        set_data_byte(DEBUG_LOG_OPENED, 1);
        CALLF(crt_fprintf, file, DEBUG_LOG_FORMAT, frame_arg(0), frame_arg(1), frame_arg(2), frame_arg(3));
    }
    if (file)
        CALLF(crt_fclose, file);
    frame_leave();
    result_none();
}
