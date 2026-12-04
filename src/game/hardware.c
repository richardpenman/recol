/* The palette, the sound driver and the debug log (overlay 30): the VGA's palette read and written
 * through its ports (timed against the vertical retrace, to tell how much can be written in one),
 * palettes read from files and faded out, the sound driver loaded and initialised, numbers drawn on
 * the map's tiles (the debug displays), lines added to VICEROY.LOG.
 *
 * The port operations are those of the originals, in their order (the emulated ports answer from
 * the clock and the DAC). palette_fade_out waits for the clock: not checked. */
#include "frame.h"
#include "renderer.h"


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
NATIVE_FAR_POPPING(AX, DX) uint16_t palette_write_timed_native(uint16_t first, uint16_t count, FarPointer colours)
{
    frame_enter(4);
    PUSH(count);
    PUSH(first);
    PUSH(SI);
    FarPointer palette = far_pointer_add(colours, (uint16_t)(first * 3));
    uint16_t bytes = (uint16_t)(count * 3);
    cpu.iflag = 0;
    timer_latch();
    uint16_t start = timer_read();
    render_palette_write_index((uint8_t)first);
    for (uint16_t i = 0; i < bytes; i++)
        render_palette_write(far_byte(palette, i));
    timer_latch();
    uint16_t end = timer_read();
    cpu.iflag = 1;
    SI = POP();
    frame_leave();
    return (uint16_t)(start - end);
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
    c_palette_read_vga(far_pointer(SS, local_address(PALETTE)));
    int16_t step = 0x40, count = 0x80, fits = 0;
    for (int16_t tries = 0; (step > 2 || fits == 0) && tries < 0x40; tries++) {
        uint16_t ticks = c_palette_write_timed(0, U16(count), far_pointer(SS, local_address(PALETTE)));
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

NATIVE_FAR void palette_measure_speed_native(void)
{
    frame_enter(0x30a);
    PUSH(DI);
    measure_speed_body();
    DI = POP();
    frame_leave();
}

/* The DAC's 256 colours read into the palette, 64 at a time, each after a retrace starts. */
NATIVE_FAR_POPPING() void palette_read_vga_native(FarPointer palette)
{
    PUSH(BP);       /* (the original's frame) */
    BP = SP;
    set_data_word(PALETTE_READING, 1);
    uint16_t left = 0x300, done = 0;
    render_palette_read_index(0);
    do {
        wait_retrace_end();
        wait_retrace_start();
        cpu.iflag = 0;
        uint16_t count = left > 0x40 ? 0x40 : left;
        for (uint16_t i = 0; i < count; i++)
            set_far_byte(palette, done++, render_palette_read());
        cpu.iflag = 1;
        left = (uint16_t)(left - count);
    } while (left != 0);
    ES = palette.segment;
    set_data_word(PALETTE_READING, 0);
    frame_leave();
}

/* A number drawn on a tile in view, near its centre (TINY_FONT; on a black box at zoom 0). */
static void draw_number_body(int16_t x, int16_t y, uint16_t number, uint16_t colour)
{
    enum { TEXT = 0x50, PIXEL_X = 0x52, PIXEL_Y = 0x54 };
    if (!c_map_tile_in_view(x, y))
        return;
    int16_t px = (int16_t)(((int16_t)data_word(VIEW_MARGIN_X) - (int16_t)data_word(VIEW_LEFT) + x) *
                           (int16_t)data_word(VIEW_TILE_PIXELS_COPY));
    int16_t py = (int16_t)(((int16_t)data_word(VIEW_MARGIN_Y) - (int16_t)data_word(VIEW_TOP) + y) *
                               (int16_t)data_word(VIEW_TILE_PIXELS) + 8);
    set_local_byte(TEXT, 0);
    c_text_append_number(far_pointer(SS, local_address(TEXT)), number);
    int16_t width = (int16_t)(c_font_text_width(0, far_pointer(SS, local_address(TEXT)), data_far_pointer(TINY_FONT)) + 1);
    int zoom = (int16_t)data_word(VIEW_ZOOM);
    px = (int16_t)(px + (7 >> zoom));
    py = (int16_t)(py + (6 >> zoom));
    if (zoom == 0) {
        c_fill_rectangle(px - 1, py - 1, width, 0, 7, surface_record(DS, MAP_NUMBER_SURFACE));
    }
    c_font_set_colors(0xffff, colour, colour, colour);
    c_font_draw_text(px, py, MAP_NUMBER_SURFACE, 0, far_pointer(SS, local_address(TEXT)), data_far_pointer(TINY_FONT));
}

NATIVE_FAR void map_tile_draw_number_native(int16_t x, int16_t y, uint16_t number, uint16_t colour)
{
    frame_enter(0x56);
    draw_number_body(x, y, number, colour);
    frame_leave();
}

/* A palette file (0x300 bytes) read into the palette: 0 when read, 1 otherwise. */
NATIVE_FAR_POPPING(BX) uint16_t palette_load_native(uint16_t name, FarPointer palette)
{
    enum { BUFFER = 0x302 };
    frame_enter(0x302);
    PUSH(name);
    PUSH(SI);
    int16_t failed = 1;
    uint16_t file = c_game_file_open(READ_BINARY_MODE, far_pointer(DS, name));
    if (file && c_crt_fread(local_address(BUFFER), 0x300, 1, file)) {
        c_crt_far_memcpy(palette, far_pointer(SS, local_address(BUFFER)), 0x300);
        failed = 0;
    }
    if (file)
        c_crt_fclose(file);
    SI = POP();
    frame_leave();
    return U16(failed);
}

/* The palette's 768 bytes shifted right (rounded, at least 1) into another: the steps of a fade. */
NATIVE_FAR void palette_scale_down_native(FarPointer from, FarPointer to, uint16_t shift_word)
{
    PUSH(BP);       /* (the original's frame) */
    BP = SP;
    uint16_t shift = shift_word & 0xff;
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
}

/* The palette faded to black: an eighth of each colour (palette_scale_down) taken off each step,
 * a step every `ticks` (the clock), until all are 0. */
static void fade_out_body(FarPointer palette)
{
    enum { TICKS = 0x314, STEP = 0x30a };
    set_data_word(TIMER_TICKS + 2, 0);
    set_data_word(TIMER_TICKS, 0);
    c_palette_scale_down(palette, far_pointer(SS, local_address(STEP)), 3);
    int changed;
    do {
        changed = 0;
        int32_t until = (int32_t)c_timer_ticks() + (int16_t)local_word(TICKS);
        for (uint16_t i = 0; i < 0x300; i++) {
            uint8_t value = far_byte(palette, i), step = RB(SS, (uint16_t)(local_address(STEP) + i));
            value = value >= step ? (uint8_t)(value - step) : 0;
            set_far_byte(palette, i, value);
            if (value)
                changed = 1;
        }
        c_palette_set(palette);
        int32_t now;
        do {
            IRQ_POLL();
            now = (int32_t)c_timer_ticks();
        } while ((int16_t)(now >> 16) < (int16_t)(until >> 16) ||
                 ((int16_t)(now >> 16) == (int16_t)(until >> 16) && (uint16_t)now < (uint16_t)until));
    } while (changed);
}

NATIVE_FAR_UNCHECKED_POPPING(AX) void palette_fade_out_native(uint16_t ticks, FarPointer palette)
{
    frame_enter(0x312);
    PUSH(ticks);    /* (the local TICKS) */
    PUSH(DI);
    PUSH(SI);
    fade_out_body(palette);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* CYCLE.DAT read into PALETTE_CYCLES (none: the count 0). */
NATIVE_FAR void palette_cycles_load_native(void)
{
    frame_enter(2);
    set_data_word(PALETTE_CYCLES, 0);
    uint16_t file = c_game_file_open(CYCLES_FILE_MODE, far_pointer(DS, CYCLES_FILE_NAME));
    if (file)
        c_crt_fread(PALETTE_CYCLES, 0x22, 1, file);
    if (file)
        c_crt_fclose(file);
    frame_leave();
}

/* The sound driver stopped and unloaded. */
NATIVE_FAR void sound_shutdown_native(void)
{
    if (data_word(SOUND_DRIVER_SEGMENT)) {
        c_sound_driver_command(0);
        c_timer_set_sound_driver(0);
        c_sound_driver_shutdown();
        c_sound_driver_unload(data_word(SOUND_DRIVER_SEGMENT));
        c_sound_driver_unlink();
    }
    set_data_word(SOUND_DRIVER_SEGMENT, 0);
}

/* The sound driver's file (its name's '#' replaced by the letter) loaded, linked and initialised
 * with the card's settings (tried again while it fails); the timer told. Its segment, or 0. */
static void sound_initialize_body(uint16_t letter, uint16_t settings, uint16_t name, const uint16_t card[6])
{
    enum { NAME = 0x50, PATH = 0xa0, SETTINGS = 0xa2 };
    c_crt_strcpy(local_address(NAME), name);
    for (uint16_t at = local_address(NAME); RB(SS, at); at++) {
        set_local_word(SETTINGS, settings);
        if (RB(SS, at) == '#')
            WB(SS, at, (uint8_t)letter);
    }
    if (data_word(SOUND_DRIVER_PATH_GIVEN))
        c_crt_strcpy(local_address(PATH), local_address(NAME));
    else
        c_game_file_path(far_pointer(SS, local_address(PATH)), far_pointer(SS, local_address(NAME)));
    c_sound_shutdown();
    uint16_t driver = c_sound_driver_load(far_pointer(SS, local_address(PATH)));
    set_data_word(SOUND_DRIVER_SEGMENT, driver);
    if (driver) {
        SI = card[0];      /* (the registers as the original has them: the driver sees them) */
        c_sound_driver_link(driver);
        if (c_sound_driver_init(settings, card[5], card[4], card[3], card[2], card[1], card[0])) {
            set_local_word(SETTINGS, settings);
            DI = card[1];
            while (c_sound_driver_init(local_word(SETTINGS), card[5], card[4], card[3], card[2], card[1], card[0]))
                ;
        }
    } else
        c_sound_driver_unlink();
    c_timer_set_sound_driver(data_word(SOUND_DRIVER_SEGMENT));
}

/* (card_0 ... card_5: the card's settings, as the sound driver's init takes them.) */
NATIVE_FAR_UNCHECKED_POPPING(AX, DX, BX) uint16_t sound_initialize_native(uint16_t letter, uint16_t settings, uint16_t name, uint16_t card_0, uint16_t card_1, uint16_t card_2, uint16_t card_3, uint16_t card_4, uint16_t card_5)
{
    const uint16_t card[6] = {card_0, card_1, card_2, card_3, card_4, card_5};
    frame_enter(0xa0);
    PUSH(settings);
    PUSH(letter);
    PUSH(name);
    PUSH(DI);
    PUSH(SI);
    DI = settings;      /* (as the original: the DOS calls made under it see these) */
    CX = name;
    sound_initialize_body(letter, settings, name, card);
    SI = POP();
    DI = POP();
    frame_leave();
    return data_word(SOUND_DRIVER_SEGMENT);
}

/* A line added to VICEROY.LOG (made anew by the first): three numbers and a string. */
NATIVE_FAR void debug_log_native(uint16_t a, uint16_t b, uint16_t c, uint16_t text)
{
    frame_enter(2);
    uint16_t file = data_byte(DEBUG_LOG_OPENED) == 0 ? c_crt_fopen(DEBUG_LOG_NAME, DEBUG_LOG_CREATE_MODE)
                                                     : c_crt_fopen(DEBUG_LOG_NAME_AGAIN, DEBUG_LOG_APPEND_MODE);
    if (file) {
        set_data_byte(DEBUG_LOG_OPENED, 1);
        CALLF(crt_fprintf, file, DEBUG_LOG_FORMAT, a, b, c, text);
    }
    if (file)
        c_crt_fclose(file);
    frame_leave();
}
