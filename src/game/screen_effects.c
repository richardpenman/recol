/* Small resident routines (segments 0101, 0262, 029f, 02d6, 02dd, 02e9, 02fd): memory by the
 * page, the voyage's pictures, the choice of the music, showing the screen, the patterned
 * backgrounds, the enlarged dithered copy (the colony screen's land map), the game's "firsts". */
#include "frame.h"
#include "hd.h"
#include "dos/machine.h"

/* ---- memory (segment 0101) ---- */

/* Allocates `pages` of 256 bytes. */
LIFTED_FAR(memory_allocate_pages) /* void far *(int pages) */
{
    frame_enter(8);
    int32_t size = (int32_t)(int16_t)frame_arg(0) * 256;
    AX = (uint16_t)size;
    DX = (uint16_t)((uint32_t)size >> 16);
    call_far_function(memory_allocate, 0);
    frame_leave();
    lift_result_byte = 0;
    lift_result_void = 0;
    lift_result_long = 1;
}

/* ---- the voyage's pictures (segment 0262) ---- */

/* The palette cycling runs on the timer from now on. */
LIFTED_FAR(palette_cycle_install) /* void (void) */
{
    call_far_function(timer_set_callback, 2, 0x7a, LOAD_SEG + 0x0a0a);  /* palette_cycle_step */
    return_nothing();
}

/* One picture of the voyage from Europe (LEVN0001 ... LEVN0010, the screen cleared before the
 * first), copied to the background, with its text (BUILD1 ... BUILD10 in GAME.TXT; the second
 * names the difficulty and the player's nation, the third the home port, the fourth the country
 * and its leader) shown in the voyage's colours; the first sets the palette. Not checked: the
 * screen is shown dissolving, which waits for the clock. */
LIFTED_FAR_UNCHECKED(voyage_show_frame) /* void (int frame) */
{
    enum { PALETTE = 0x350, NAME = 0x50 };
    frame_enter(0x350);
    PUSH(DI);
    PUSH(SI);
    int16_t frame = frame_int(0);
    call_far_function(crt_strcpy, 2, local_address(NAME), VOYAGE_PICTURE_PREFIX);
    if (frame < 10)
        call_far_function(crt_strcat, 2, local_address(NAME), VOYAGE_PICTURE_ZERO);
    call_far_function(text_append_number, 3, local_address(NAME), SS, U16(frame));
    if (frame == 1)
        call_far_function(screen_clear, 0);
    if (!call_far_function(picture_load, 8, local_address(NAME), SURFACE_WORDS(SCREEN_SURFACE), 0, local_address(PALETTE), SS)) {
        AX = 0;
        DX = 0;
        BX = 0x140;
        call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_WORDS(BACKGROUND_SURFACE),
                                  SURFACE_WORDS(SCREEN_SURFACE));
        uint16_t nation = data_word(PLAYER_NATION);
        switch (frame) {
        case 2:
            call_far_function(message_set_table_string, 2, 0,
                              data_word((uint16_t)(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
            call_far_function(message_set_string, 3, 1, (uint16_t)(PLAYERS + nation * PLAYER_SIZE), DS);
            break;
        case 3:
            call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
            break;
        case 4:
            WB(SS, local_address(NAME), 0);
            call_far_function(text_append_country_name, 3, nation, 0, local_address(NAME));
            call_far_function(message_set_string, 3, 0, local_address(NAME), SS);
            call_far_function(text_file_read_section_line, 3, GAME_TEXT_FILE, MY_LEADER_SECTION, data_word(PLAYER_NATION));
            call_far_function(message_set_string, 3, 1, TEXT_FILE_LINE, DS);
            break;
        }
        call_far_function(message_next_without_box, 0);
        set_data_word(MESSAGE_NEXT_FLAGS, (uint16_t)(data_word(MESSAGE_NEXT_FLAGS) | 0x20));
        set_data_word(MESSAGE_SHOW_LATER, 1);
        set_data_word(MESSAGE_GAME_STYLE, 0);
        call_far_function(crt_strcpy, 2, local_address(NAME), VOYAGE_TEXT_PREFIX);
        call_far_function(text_append_number, 3, local_address(NAME), SS, U16(frame));
        uint16_t colour = data_word(MESSAGE_TEXT_COLORS), colour_2 = data_word(MESSAGE_TEXT_COLORS + 6);
        set_data_word(MESSAGE_TEXT_COLORS, 0xe);
        set_data_word(MESSAGE_TEXT_COLORS + 6, 0x36);
        BX = local_address(NAME);
        call_far_function(message_show_game_text, 0);
        set_data_word(MESSAGE_TEXT_COLORS, colour);
        set_data_word(MESSAGE_TEXT_COLORS + 6, colour_2);
        if (frame == 1)
            call_far_function_popping(palette_set, 2, local_address(PALETTE), SS);
        call_far_function(screen_show_bytes, 1, 8);
    }
    set_data_word(MESSAGE_SHOW_LATER, 0);
    set_data_word(MESSAGE_GAME_STYLE, 1);
    SI = POP();
    DI = POP();
    frame_leave();
    result_none();
}

/* ---- the music (segment 029f) ---- */

/* The driver's track of a piece of music (1 to 26); 0x25 for the others. */
LIFTED_FAR(music_piece_track) /* int (int piece) */
{
    static const uint8_t tracks[26] = {0x20, 0x21, 0x22, 0x23, 0x3a, 0x3b, 0x38, 0x24, 0x25, 0x26, 0x27, 0x39, 0,
                                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x32, 0x35, 0x36};
    frame_enter(2);
    int16_t piece = frame_int(0);
    uint16_t track = 0x25;
    if (piece >= 1 && piece <= 26)
        track = tracks[piece - 1] ? tracks[piece - 1] : (uint16_t)(piece + 0x1b);
    set_local_word(2, track);
    frame_leave();
    result_word(track);
}

/* Keeps the music going: when the piece playing has ended (the driver says so), the next one: the
 * one asked for (MUSIC_REQUESTED_TRACK), or a piece of the mood (MUSIC_NEXT_MOOD), at random among
 * those of the time (before or after the declaration of independence; any in a demonstration),
 * never the one that just played. The random numbers have their own seed (EXTRA_RANDOM_SEED) and
 * the game's are put back. */
LIFTED_FAR(music_update) /* void (void) */
{
    enum { BASE = 2, RANGE = 4, PIECE = 6, TRACK = 8 };
    frame_enter(8);
    uint16_t on = data_word(BACKGROUND_MUSIC_ON);
    /* (the driver sees the flags of the original's test) */
    if (on)
        FLAGS(F_SUB16, on, 0, on);
    else
        FLAGS(F_SUB16, data_word(MUSIC_PLAY_ONCE), 0, data_word(MUSIC_PLAY_ONCE));
    if ((on || data_word(MUSIC_PLAY_ONCE)) && !call_far_function(sound_driver_command, 1, 8)) {
        set_data_word(MUSIC_PLAY_ONCE, 0);
        if ((int16_t)data_word(MUSIC_REQUESTED_TRACK) >= 0) {
            set_local_word(TRACK, data_word(MUSIC_REQUESTED_TRACK));
            set_data_word(MUSIC_REQUESTED_TRACK, 0xffff);
        } else {
            call_far_function(random_reseed, 1, data_word(EXTRA_RANDOM_SEED));
            if (!(data_byte(HEADER_FLAGS) & 1)) {
                set_local_word(BASE, 1);
                set_local_word(RANGE, 0xc);
                if (!call_far_function(random_between, 2, 0, 8)) {
                    set_local_word(BASE, 0xd);
                    set_local_word(RANGE, 0xb);
                }
            } else {
                set_local_word(BASE, 0xd);
                set_local_word(RANGE, 6);
                if (!call_far_function(random_between, 2, 0, 4)) {
                    set_local_word(BASE, 1);
                    set_local_word(RANGE, 0xc);
                }
            }
            if (data_byte(DEMONSTRATION_MODE)) {
                set_local_word(BASE, 1);
                set_local_word(RANGE, 0x18);
            }
            uint16_t playing = data_word(MUSIC_TRACK);
            switch (data_word(MUSIC_NEXT_MOOD)) {
            case 1: set_local_word(BASE, 1); set_local_word(RANGE, 7); break;
            case 2: set_local_word(BASE, 8); set_local_word(RANGE, 5); break;
            case 3: set_local_word(BASE, 0xd); set_local_word(RANGE, 6); break;
            case 4: set_local_word(BASE, 0x13); set_local_word(RANGE, 4); break;
            case 5: if (playing != 0x33) { set_local_word(BASE, 0x17); set_local_word(RANGE, 1); } break;
            case 6: if (playing != 0x35) { set_local_word(BASE, 0x19); set_local_word(RANGE, 1); } break;
            case 7: if (playing != 0x36) { set_local_word(BASE, 0x1a); set_local_word(RANGE, 1); } break;
            }
            do {
                set_local_word(PIECE, call_far_function(random_between, 2, 0, (uint16_t)(local_word(RANGE) - 1)) + local_word(BASE));
                set_local_word(TRACK, call_far_function(music_piece_track, 1, local_word(PIECE)));
            } while (data_word(MUSIC_TRACK) == local_word(TRACK));
            call_far_function(random_reseed, 1, data_word(GAME_RANDOM_SEED));
            if (data_word(MUSIC_NEXT_MOOD) == 0) {
                /* (the mood of the piece chosen) */
                static const struct { int16_t up_to; uint16_t mood; } moods[] = {
                    {6, 1}, {0xc, 2}, {0x12, 3}, {0x16, 4}, {0x18, 5}, {0x19, 6}};
                uint16_t mood = 7;
                for (int i = 5; i >= 0; i--)
                    if (local_int(PIECE) <= moods[i].up_to)
                        mood = moods[i].mood;
                set_data_word(MUSIC_NEXT_MOOD, mood);
            }
            set_data_word(MUSIC_MOOD, data_word(MUSIC_NEXT_MOOD));
            set_data_word(MUSIC_NEXT_MOOD, data_word(MUSIC_MOOD_AFTER));
            set_data_word(MUSIC_MOOD_AFTER, 0);
        }
        AX = local_word(TRACK);
        set_data_word(MUSIC_TRACK, AX);
        call_far_function(sound_command, 0);
    }
    frame_leave();
    result_none();
}

/* ---- the screen (segments 02d6, 02dd) ---- */

/* The screen surface onto the VGA, `step` bytes at a time in the dissolve's order (the mouse
 * pointer hidden meanwhile). Not checked: the dissolve waits for the clock. */
LIFTED_FAR_UNCHECKED(screen_show_bytes) /* void (int step) */
{
    call_far_function(mouse_pointer_hide, 0);
    call_far_function(screen_dissolve, 5, data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6), 0, 0xa000,
                      arg_far(0));
    if (data_word(MOUSE_PRESENT))
        call_far_function(mouse_pointer_unhide, 0);
    result_none();
}

/* A rectangle of the surface tiled with the pattern (a surface record), or filled with the colour
 * when there is none. */
static void fill_with_pattern(uint16_t pattern)
{
    uint16_t surface[4] = {arg_far(0), arg_far(1), arg_far(2), arg_far(3)};
    uint16_t x = arg_far(4), y = arg_far(5), width = arg_far(6), height = arg_far(7);
    if (pattern) {
        call_far_function(surface_blit_tiled, 14, surface[0], surface[1], surface[2], surface[3],
                          SURFACE_WORDS(pattern), x, y, width, height, 0, 0);
    } else {
        AX = x;
        DX = y;
        BX = width;
        call_far_function_popping(fill_rectangle, 6, (uint8_t)arg_far(8), height, surface[0], surface[1],
                                  surface[2], surface[3]);
    }
    result_none();
}

LIFTED_FAR(fill_with_colony_pattern) /* void (Surface, int x, int y, int width, int height, int colour) */
{
    fill_with_pattern(data_word(BACKGROUND_PATTERN_2));
}

LIFTED_FAR(fill_with_background_pattern) /* void (Surface, int x, int y, int width, int height, int colour) */
{
    fill_with_pattern(data_word(BACKGROUND_PATTERN));
}

/* ---- the enlarged dithered copy (segment 02e9) ---- */

/* A colour of the map's shades (0x10 to 0x87) moved by up to a few shades within its ramp of 8
 * (0x10-0x30: 32, 0x31-0x40: 16) by the ordered dither's value at the pixel (SI and DI, the low 2
 * bits of each) plus BL; the other colours as they are. */
static uint8_t dither(uint8_t colour, uint8_t offset, uint16_t si, uint16_t di)
{
    uint8_t shift = 2, mask = 7;
    uint8_t position = (uint8_t)((si & 3) + ((di & 3) << 2));
    if (colour < 0x10 || colour >= 0x88)
        return colour;
    if (colour <= 0x30) {
        shift = 0;
        mask = 0x1f;
    } else if (colour <= 0x40) {
        shift = 2;
        mask = 0xf;
    }
    uint8_t step = (uint8_t)((offset + position) & 0xf);
    if (step == 0 || step == 8)
        return colour;
    if (step < 8)
        step = (uint8_t)-(uint8_t)((uint8_t)(step + 1) >> shift);
    else
        step = (uint8_t)((uint8_t)(step - 7) >> shift);
    uint8_t shade = (uint8_t)(((colour - 0x10) & mask) + step);
    if (shade >= (uint8_t)(mask + 1))
        step = (uint8_t)-step;
    return (uint8_t)(colour + step);
}

LIFTED_FAR(pixel_dither) /* char (char colour in AL, int offset in BL, int x in SI, int y in DI) */
{
    AL = dither(AL, BL, SI, DI);
}

/* A rectangle of one surface onto another half as large again (each second pixel and each second
 * row twice), dithered. */
LIFTED_FAR(surface_copy_enlarged_dithered) /* void (Surface from, Surface to, int from_x, int from_y, int to_x,
                                              int to_y, int width, int rows) */
{
    enum { ROW_DITHER = 2, WRITTEN = 4 };
    frame_enter(0x10);
    uint16_t from_width = frame_arg(1), to_width = frame_arg(5);
    AX = frame_arg(8);
    DX = frame_arg(9);
    BX = (uint16_t)(BP + 6);
    call_far_function(surface_pixel_address, 0);
    FarPointer from = far_pointer(DX, AX);
    AX = frame_arg(10);
    DX = frame_arg(11);
    BX = (uint16_t)(BP + 0xe);
    call_far_function(surface_pixel_address, 0);
    FarPointer to = far_pointer(DX, AX);
    uint16_t si = from.offset, di = to.offset, width = frame_arg(12);
    uint16_t rows_argument = (uint16_t)(BP + 6 + 2 * 13);
    uint8_t al = 0, ah = 0, dl = 0, dh = 0;
    uint16_t bx = 0, cx = 0;
    for (;;) {
        cx = width;
        set_local_word(WRITTEN, 0);
        if ((RB(SS, rows_argument) & 3) == 0) {
            bx = (uint16_t)(bx + 0xd);
            set_local_word(ROW_DITHER, 0);
        }
        do {
            al = RB(from.segment, si++);
            if ((di & 3) == 0)
                bx = (uint16_t)(bx + 0x11);
            al = dither(al, (uint8_t)bx, RW(SS, rows_argument), di);
            WB(to.segment, di, al);
            hd_plain(&mem[LIN(to.segment, di)], 1);
            di++;
            set_local_word(WRITTEN, local_word(WRITTEN) + 1);
            dl = (uint8_t)~dl;
            if (dl) {
                if ((di & 3) == 0) {
                    bx = (uint16_t)(bx + 0x11);
                    set_local_word(ROW_DITHER, local_word(ROW_DITHER) + 0x11);
                }
                al = dither(al, (uint8_t)bx, RW(SS, rows_argument), di);
                WB(to.segment, di, al);
                hd_plain(&mem[LIN(to.segment, di)], 1);
                di++;
                set_local_word(WRITTEN, local_word(WRITTEN) + 1);
            }
        } while (--cx);
        bx = (uint16_t)(bx - local_word(ROW_DITHER));
        si = (uint16_t)(si - width);
        di = (uint16_t)(di - local_word(WRITTEN) + to_width);
        if (ah) {
            dh = (uint8_t)~dh;
            if (dh)
                continue;   /* the same row again */
        }
        ah = (uint8_t)~ah;
        si = (uint16_t)(si + from_width);
        WW(SS, rows_argument, (uint16_t)(RW(SS, rows_argument) - 1));
        if (!RW(SS, rows_argument))
            break;
    }
    AX = (uint16_t)(ah << 8 | al);
    BX = bx;
    CX = cx;
    DX = (uint16_t)(dh << 8 | dl);
    frame_leave();
    result_none();
}

/* ---- the "firsts" (segment 02fd) ---- */

static uint16_t first_event_byte(uint16_t index) { return (uint16_t)(FIRST_EVENTS + ((int16_t)index >> 3)); }

/* Marks the event (numbered from 1) shown, or not. */
LIFTED_FAR(first_event_set) /* void (int event, int shown) */
{
    uint16_t index = (uint16_t)(arg_far(0) - 1);
    set_arg_far(0, index);
    uint8_t bit = (uint8_t)(1 << (index & 7));
    uint16_t at = first_event_byte(index);
    if (arg_far(1))
        set_data_byte(at, (uint8_t)(data_byte(at) | bit));
    else
        set_data_byte(at, (uint8_t)(data_byte(at) & ~bit));
    return_nothing();
}

/* Whether the event (numbered from 1) was shown: its bit (not 0 or 1). */
LIFTED_FAR(first_event_seen) /* int (int event) */
{
    uint16_t index = (uint16_t)(arg_far(0) - 1);
    set_arg_far(0, index);
    result_word(data_byte(first_event_byte(index)) & (1 << (index & 7)));
}

static int first_event_was_seen(int16_t event)
{
    uint16_t index = (uint16_t)(event - 1);
    return event > 0 && (data_byte(first_event_byte(index)) & (1 << (index & 7)));
}

/* A "first" of the game (event 1 and up, once a game; 0 and below every time): its music and its
 * woodcut, which waits for the player. Returns 1 when it was shown before, else the woodcut's
 * answer. Checked when it was shown before. */
LIFTED_FAR_CHECKED_WHEN(first_event_show, first_event_was_seen((int16_t)arg_far(0))) /* int (int event) */
{
    frame_enter(2);
    int16_t event = frame_int(0);
    set_local_word(2, 1);
    if (event > 0) {
        if (call_far_function(first_event_seen, 1, U16(event))) {
            frame_leave();
            result_word(1);
            return;
        }
        call_far_function(first_event_set, 2, U16(event), 1);
    }
    switch (event) {
    case 0:
    case 1:
        if (data_word(EVENT_MUSIC_ON) && !data_word(BACKGROUND_MUSIC_ON))
            call_far_function(music_change_mood, 1, 2);
        break;
    case 2: call_far_function(music_event_mood, 1, 2); break;
    case 3: call_far_function(music_play_track, 1, 0x33); break;
    case 4: call_far_function(music_play_track, 1, 0x35); break;
    case 5: call_far_function(music_play_track, 1, 0x36); break;
    case 6: call_far_function(music_play_track, 1, 0x39); break;
    case 9: call_far_function(music_change_mood, 1, 2); break;
    }
    set_local_word(2, call_far_function(woodcut_show, 1, U16(event)));
    uint16_t shown = local_word(2);
    frame_leave();
    result_word(shown);
}

/* ---- the dissolve (segment 0d1d; widescreen.c lifts screen_dissolve for the map mode and runs
 * this) ----
 * A 320x200 picture copied onto another a pixel at a time, in the order of a 16-bit LFSR (taps
 * 0xb400, from 1: each of the 64000 offsets once), with a delay loop after each pixel for the
 * speed asked. How many pixels it can copy in a frame of the display is measured once (with the
 * interrupts off, between two vertical retraces), with delays of 1 and 17. The loops let the
 * interrupts in where the original's do (IRQ_POLL: the recompiled loops' polls). */
enum {
    DISSOLVE_SEGMENT = LOAD_SEG + 0x0d1d,   /* the measures are words in its code segment: */
    DISSOLVE_FRAME_PIXELS = 0x12,           /*   pixels copied in a frame with a delay of 1 (0: not measured) */
    DISSOLVE_DELAY_COST = 0x14,             /*   pixels a frame of them loses per step of delay, x 256 */
    DISSOLVE_PIXELS = 0xfa00,
    DISSOLVE_TAPS = 0xb400,
    DISSOLVE_SPEED_SCALE = 0x2260,          /* the delay asked: this / speed */
    BIOS_MOTOR_COUNTDOWN = 0x440,           /* byte at 0000:0440: counted down by the clock's interrupt */
    VGA_INPUT_STATUS = 0x3da,               /* bit 3: in the vertical retrace */
};

/* The LFSR's next state up to DISSOLVE_PIXELS (the next pixel's offset + 1). */
static uint16_t dissolve_next(uint16_t state)
{
    for (;;) {
        int carry = state & 1;
        state >>= 1;
        if (carry)
            state ^= DISSOLVE_TAPS;
        if (state <= DISSOLVE_PIXELS)
            return state;
        IRQ_POLL();
    }
}

/* The delay loop (dec ax / jne: 0 is 65536 times). */
static void dissolve_delay(uint16_t count)
{
    for (;;) {
        count--;
        if (!count)
            return;
        IRQ_POLL();
    }
}

/* Pixels copied in a frame with the delay (each onto the last byte of the picture's segment:
 * nothing shown), counted from the end of a vertical retrace to the start of the next. */
static uint16_t dissolve_measure(uint16_t from, uint16_t to, uint16_t delay)
{
    cpu.iflag = 0;
    uint16_t count = 0, state = 1;
    while (!(port_in8(VGA_INPUT_STATUS) & 8))
        IRQ_POLL();
    while (port_in8(VGA_INPUT_STATUS) & 8)
        IRQ_POLL();
    for (;;) {
        state = dissolve_next(state);
        hd_copy(&mem[LIN(to, 0xffff)], &mem[LIN(from, state - 1)], 1);
        WB(to, 0xffff, RB(from, (uint16_t)(state - 1)));
        dissolve_delay(delay);
        count++;
        if (port_in8(VGA_INPUT_STATUS) & 8)
            break;
        IRQ_POLL();
    }
    cpu.iflag = 1;
    return count;
}

/* The pixels copied in a frame with the delay BX, from segment DS onto segment ES (0d1d:00ff): CX.
 * Not checked (it times the display). */
LIFTED_NEAR_UNCHECKED(screen_dissolve_frame_pixels)
{
    CX = dissolve_measure(DS, ES, BX);
}

static uint16_t frame_pixels(uint16_t delay)
{
    BX = delay;
    call_near_function(screen_dissolve_frame_pixels, 0);
    return CX;
}

/* The measures (0d1d:00ca): the pixels in a frame with a delay of 1, and what a step of delay
 * costs, from segment DS onto segment ES. Not checked. */
LIFTED_NEAR_UNCHECKED(screen_dissolve_calibrate)
{
    uint16_t fast = frame_pixels(1);
    WW(DISSOLVE_SEGMENT, DISSOLVE_FRAME_PIXELS, fast);
    uint16_t slow = frame_pixels(0x11);
    uint32_t scaled = (uint32_t)slow << 8;
    uint16_t lost = (uint16_t)(fast - slow);
    if (!lost)
        lost = 1;
    uint16_t cost = 0, remainder = 0;
    if (scaled / lost > 0xffff) {
        cpu_int(0);     /* (div's overflow: the divide error, which ends the program) */
    } else {
        cost = (uint16_t)(scaled / lost);
        remainder = (uint16_t)(scaled % lost);
    }
    cost = (uint16_t)(cost + ((lost >> 1) < remainder));    /* rounded */
    WW(DISSOLVE_SEGMENT, DISSOLVE_DELAY_COST, cost);
    AX = cost;
}

/* The original's routine (0d1d:0016): the picture in segment `from` onto segment `to` (both at
 * offset 0) at the speed (0: the fastest). */
static void dissolve(uint16_t from, uint16_t to, uint16_t speed)
{
    /* the next tick of the clock */
    WB(0, BIOS_MOTOR_COUNTDOWN, 1);
    while (RB(0, BIOS_MOTOR_COUNTDOWN) == 1)
        IRQ_POLL();
    if (!RW(DISSOLVE_SEGMENT, DISSOLVE_FRAME_PIXELS)) {
        uint16_t ds = DS, es = ES;
        DS = from;
        ES = to;
        call_near_function(screen_dissolve_calibrate, 0);
        DS = ds;
        ES = es;
    }
    /* the delay after each pixel: the frame's pixels at the speed's delay, scaled */
    uint16_t delay = 0;
    if (speed) {
        uint16_t asked = (uint16_t)(DISSOLVE_SPEED_SCALE / speed);
        if (!asked)
            asked = 1;
        uint16_t frame = RW(DISSOLVE_SEGMENT, DISSOLVE_FRAME_PIXELS);
        if (frame > asked) {
            uint32_t product = (uint32_t)(uint16_t)(frame - asked) * RW(DISSOLVE_SEGMENT, DISSOLVE_DELAY_COST);
            int8_t shift = 4;
            while ((uint16_t)(product >> 16) >= asked) {
                product >>= 1;
                shift--;
                IRQ_POLL();
            }
            delay = (uint16_t)(product / asked);
            if (shift < 0) {
                delay = (uint16_t)(((uint32_t)delay << ((uint8_t)shift & 0x1f)) + 1);
            } else {
                int carry = shift ? (delay >> (shift - 1)) & 1 : 0;
                delay = (uint16_t)((delay >> shift) + carry + 1);
            }
        }
    }
    uint16_t state = 1;
    for (uint16_t left = DISSOLVE_PIXELS;;) {
        state = dissolve_next(state);
        hd_copy(&mem[LIN(to, state - 1)], &mem[LIN(from, state - 1)], 1);
        WB(to, (uint16_t)(state - 1), RB(from, (uint16_t)(state - 1)));
        if (delay > 1)
            dissolve_delay(delay);
        if (!--left)
            break;
        IRQ_POLL();
    }
    IRQ_POLL();
    BX = delay;
    CX = 0;
}

/* The routine's entry (0d1d:0016): the picture in segment `from` onto segment `to` at the speed.
 * Not checked (its delays are timed). */
LIFTED_FAR_UNCHECKED(screen_dissolve_pixels) /* void (int speed, segment from, segment to) */
{
    uint16_t si = SI, di = DI, ds = DS;
    dissolve(arg_far(1), arg_far(2), arg_far(0));
    SI = si;
    DI = di;
    DS = ds;
    ES = arg_far(2);
    return_nothing();
}

/* screen_dissolve as the original: the pictures' segments (their offsets are taken as 0) and the
 * speed to the routine. */
void screen_dissolve_body(void) /* void (char far *from, char far *to, int speed) */
{
    PUSH(BP);
    BP = SP;
    call_far_function(screen_dissolve_pixels, 3, RW(SS, (uint16_t)(BP + 0xe)), RW(SS, (uint16_t)(BP + 8)),
                      RW(SS, (uint16_t)(BP + 0xc)));
    BP = POP();
}
