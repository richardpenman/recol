/* Input (segment 0262): the keyboard (BIOS), the mouse position, waiting for the player. */
#include "game.h"
#include "lift.h"

/* The BIOS keyboard flags' shift keys (bit 0: right, bit 1: left). */
LIFTED_FAR(keyboard_shift_state) /* int (void) */
{
    AX = RB(0x40, 0x17) & 3;
}

static int key_waiting(void) { return call_far_function(key_available, 0) != 0; }

/* Waits for a key, keeping the music going; returns it (as key_read does). */
LIFTED_FAR_UNCHECKED(wait_for_key) /* int (void) */
{
    uint16_t key = 0;
    while (key == 0) {
        IRQ_POLL();
        call_far_function(music_update, 0);
        if (key_waiting())
            key = call_far_function(key_read, 0);
    }
    AX = key;
}

/* Throws away the keys typed ahead (not checked: keys reach the BIOS buffer through interrupts
 * while it runs, so the original and the replacement could see different keys). */
LIFTED_FAR_UNCHECKED(keyboard_flush) /* void (void) */
{
    while (key_waiting())
        call_far_function(key_read, 0);
    return_nothing();
}

LIFTED_FAR(mouse_in_rectangle) /* int (int x, int y, int width, int height) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t width = (int16_t)arg_far(2), height = (int16_t)arg_far(3);
    int16_t mouse_x = (int16_t)data_word(MOUSE_X), mouse_y = (int16_t)data_word(MOUSE_Y);
    AX = x <= mouse_x && (int16_t)(x + width - 1) >= mouse_x && y <= mouse_y && (int16_t)(y + height - 1) >= mouse_y;
}

/* An index moved past either end of 0..count-1 comes back at the other. */
LIFTED_FAR(wrap_index) /* int (int index, int count) */
{
    int16_t index = (int16_t)arg_far(0), count = (int16_t)arg_far(1);
    if (index < 0)
        index = (int16_t)(count - 1);
    if (count <= index)
        index = 0;
    AX = (uint16_t)index;
}

/* Clears the screen surface and shows it. */
LIFTED_FAR(screen_clear) /* void (void) */
{
    AX &= 0xff00;   /* the colour, in AL */
    call_far_function_popping(surface_fill, 4, data_word(SCREEN_SURFACE), data_word(SCREEN_SURFACE + 2),
                              data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6));
    AX = DX = BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 200, 320, 0);
    return_nothing();
}

static uint16_t read_mouse(void)
{
    uint16_t buttons = call_far_function(mouse_state, 2, MOUSE_X, MOUSE_Y);
    set_data_word(MOUSE_BUTTONS, buttons);
    return buttons;
}

/* Starts following the mouse afresh: no previous position, no press. */
LIFTED_FAR(mouse_reset_events) /* void (void) */
{
    set_data_word(MOUSE_PREVIOUS_X, 0xffff);
    set_data_word(MOUSE_PREVIOUS_Y, 0xffff);
    set_data_word(MOUSE_PREVIOUS_BUTTONS, read_mouse());
    set_data_word(MOUSE_HELD, 0);
    set_data_word(MOUSE_PRESSED, 0);
    AX = 0;
}

/* Reads the mouse and works out what happened since the last poll. */
LIFTED_FAR(mouse_poll) /* void (void) */
{
    zoom_mouse_restore();   /* (zoom.c: given as at an original zoom level to map_view_handle_click) */
    set_data_word(MOUSE_PREVIOUS_X, data_word(MOUSE_X));
    set_data_word(MOUSE_PREVIOUS_Y, data_word(MOUSE_Y));
    uint16_t buttons = read_mouse();
    uint16_t time = call_far_function(clock_ticks, 0);
    set_data_word(MOUSE_POLL_TIME, time);
    set_data_word(MOUSE_POLL_TIME + 2, DX);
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
    return_nothing();
}

/* With DX set, waits until the clock has moved on from the last mouse poll (not checked: the
 * check holds the timer interrupt, so the clock would never move). */
LIFTED_FAR_UNCHECKED(wait_for_next_tick) /* void (int wait in DX) */
{
    if (DX)
        for (;;) {
            IRQ_POLL();     /* let the timer interrupt run, as the recompiled loops do */
            uint16_t low = call_far_function(clock_ticks, 0);
            if (low != data_word(MOUSE_POLL_TIME) || DX != data_word(MOUSE_POLL_TIME + 2))
                break;
        }
    return_nothing();
}

/* Waits for a key or a click (a button released), or for WAIT_TICKS when WAIT_TIMES_OUT is
 * set, keeping the music going. Returns the key, or 0. */
LIFTED_FAR_UNCHECKED(wait_for_key_or_click) /* int (void) */
{
    int waiting = 1;
    uint16_t key = 0;
    uint16_t start_low = call_far_function(clock_ticks, 0), start_high = DX;
    uint32_t start = start_low | (uint32_t)start_high << 16;
    call_far_function(mouse_reset_events, 0);
    while (waiting) {
        IRQ_POLL();
        call_far_function(music_update, 0);
        AX = 0;
        call_far_function(mouse_poll, 0);
        if (call_far_function(key_available, 0)) {
            key = call_far_function(key_read, 0);
            waiting = 0;
        }
        if (data_word(MOUSE_RELEASED))
            waiting = 0;
        AX = 0;
        DX = (uint16_t)waiting;
        call_far_function(wait_for_next_tick, 0);
        if (data_word(WAIT_TIMES_OUT)) {
            uint16_t low = call_far_function(clock_ticks, 0);
            if ((int32_t)(low | (uint32_t)DX << 16) >= (int32_t)(start + WAIT_TICKS))
                waiting = 0;
        }
    }
    AX = key;
}
