/* Input (segment 0262): the keyboard (BIOS), the mouse position, waiting for the player. */
#include "ai_trial.h"
#include "game.h"
#include "lift.h"
#include "native.h"

/* The BIOS keyboard flags' shift keys (bit 0: right, bit 1: left). */
NATIVE_FAR uint16_t keyboard_shift_state_native(void)
{
    return RB(0x40, 0x17) & 3;
}

static int key_waiting(void) { return c_key_available() != 0; }

/* Waits for a key, keeping the music going; returns it (as key_read does). */
NATIVE_FAR_UNCHECKED uint16_t wait_for_key_native(void)
{
    uint16_t key = 0;
    while (key == 0) {
        IRQ_POLL();
        c_music_update();
        if (key_waiting())
            key = c_key_read();
    }
    return key;
}

/* Throws away the keys typed ahead (not checked: keys reach the BIOS buffer through interrupts
 * while it runs, so the original and the replacement could see different keys). */
NATIVE_FAR_UNCHECKED void keyboard_flush_native(void)
{
    while (key_waiting())
        c_key_read();
}

NATIVE_FAR uint16_t mouse_in_rectangle_native(int16_t x, int16_t y, int16_t width, int16_t height)
{
    int16_t mouse_x = (int16_t)data_word(MOUSE_X), mouse_y = (int16_t)data_word(MOUSE_Y);
    return x <= mouse_x && (int16_t)(x + width - 1) >= mouse_x && y <= mouse_y && (int16_t)(y + height - 1) >= mouse_y;
}

/* An index moved past either end of 0..count-1 comes back at the other. */
NATIVE_FAR int16_t wrap_index_native(int16_t index, int16_t count)
{
    if (index < 0)
        index = (int16_t)(count - 1);
    if (count <= index)
        index = 0;
    return index;
}

/* Clears the screen surface and shows it. */
NATIVE_FAR void screen_clear_native(void)
{
    c_surface_fill(0, surface_record(DS, SCREEN_SURFACE));
    c_screen_show_rectangle(0, 0, 0, 200, 320, 0);
}

static uint16_t read_mouse(void)
{
    uint16_t buttons = c_mouse_state(MOUSE_X, MOUSE_Y);
    set_data_word(MOUSE_BUTTONS, buttons);
    return buttons;
}

/* Starts following the mouse afresh: no previous position, no press. */
/* (Leaves AX 0, as the original.) */
NATIVE_FAR void mouse_reset_events_native(void)
{
    set_data_word(MOUSE_PREVIOUS_X, 0xffff);
    set_data_word(MOUSE_PREVIOUS_Y, 0xffff);
    set_data_word(MOUSE_PREVIOUS_BUTTONS, read_mouse());
    set_data_word(MOUSE_HELD, 0);
    set_data_word(MOUSE_PRESSED, 0);
    AX = 0;
}

/* Reads the mouse and works out what happened since the last poll. */
NATIVE_FAR void mouse_poll_native(void)
{
    zoom_mouse_restore();   /* (zoom.c: given as at an original zoom level to map_view_handle_click) */
    set_data_word(MOUSE_PREVIOUS_X, data_word(MOUSE_X));
    set_data_word(MOUSE_PREVIOUS_Y, data_word(MOUSE_Y));
    uint16_t buttons = read_mouse();
    uint32_t time = c_clock_ticks();
    set_data_word(MOUSE_POLL_TIME, (uint16_t)time);
    set_data_word(MOUSE_POLL_TIME + 2, (uint16_t)(time >> 16));
    int released = data_word(MOUSE_HELD) && !buttons;
    int pressed = buttons && !data_word(MOUSE_PREVIOUS_BUTTONS);
    set_data_word(MOUSE_RELEASED, (uint16_t)released);
    set_data_word(MOUSE_PREVIOUS_BUTTONS, buttons);
    if (!buttons)
        set_data_word(MOUSE_HELD, 0);
    int moved = data_word(MOUSE_PREVIOUS_X) != data_word(MOUSE_X) || data_word(MOUSE_PREVIOUS_Y) != data_word(MOUSE_Y);
    set_data_word(MOUSE_CHANGED, (uint16_t)(moved || pressed || released));
    set_data_word(MOUSE_PRESSED, (uint16_t)pressed);
    if (pressed) {
        set_data_word(MOUSE_HELD, 1);
        set_data_word(MOUSE_RIGHT_PRESS, !(buttons & 1));
    }
    set_data_word(MOUSE_ACTIVE, (uint16_t)(buttons || released));
}

/* With `wait` (in DX) set, waits until the clock has moved on from the last mouse poll (not
 * checked: the check holds the timer interrupt, so the clock would never move). */
NATIVE_FAR_UNCHECKED_REGISTERS(DX) void wait_for_next_tick_native(uint16_t wait)
{
    if (wait)
        for (;;) {
            IRQ_POLL();     /* let the timer interrupt run, as the recompiled loops do */
            uint32_t now = c_clock_ticks();
            if ((uint16_t)now != data_word(MOUSE_POLL_TIME) || (uint16_t)(now >> 16) != data_word(MOUSE_POLL_TIME + 2))
                break;
        }
}

/* Waits for a key or a click (a button released), or for WAIT_TICKS when WAIT_TIMES_OUT is
 * set, keeping the music going. Returns the key, or 0. */
NATIVE_FAR_UNCHECKED uint16_t wait_for_key_or_click_native(void)
{
    int waiting = 1;
    uint16_t key = 0;
    uint32_t start = c_clock_ticks();
    c_mouse_reset_events();
    while (waiting) {
        IRQ_POLL();
        c_music_update();
        AX = 0;     /* (as the original's call has it) */
        c_mouse_poll();
        if (c_key_available()) {
            key = c_key_read();
            waiting = 0;
        }
        if (data_word(MOUSE_RELEASED))
            waiting = 0;
        AX = 0;     /* (as the original's call has it) */
        c_wait_for_next_tick((uint16_t)waiting);
        if (data_word(WAIT_TIMES_OUT)) {
            if ((int32_t)c_clock_ticks() >= (int32_t)(start + WAIT_TICKS))
                waiting = 0;
        }
        if (ai_trial_active())      /* (an all-AI trial waits for nobody) */
            waiting = 0;
    }
    return key;
}
