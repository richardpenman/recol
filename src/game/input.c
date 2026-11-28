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
