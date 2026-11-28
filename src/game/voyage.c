/* The voyage from Europe at the start of a game (segment 0262): ten pictures, one every
 * VOYAGE_FRAME_TICKS, until the last, a key or a click. */
#include "game.h"
#include "lift.h"

static uint32_t clock_now(void)
{
    uint16_t low = call_far_function(clock_ticks, 0);
    return low | (uint32_t)DX << 16;
}

static void quit_if_requested(void)
{
    if (!data_byte(QUIT_REQUESTED))
        return;
    call_far_function(program_shutdown, 0);
    call_far_function(crt_exit, 1, 3);
}

/* One step of the voyage: the next picture when its time has come, then the keyboard and the
 * mouse. Returns whether the voyage is over. Not checked against the original: showing a
 * picture shows messages, which wait for the player, and reads the clock, which does not move
 * while the check holds the interrupts. */
LIFTED_FAR_UNCHECKED(voyage_step) /* int (void) */
{
    uint32_t now = clock_now();
    int32_t shown = (int32_t)(data_word(VOYAGE_FRAME_TIME) | (uint32_t)data_word(VOYAGE_FRAME_TIME + 2) << 16);
    if (shown < 0 || (int32_t)(now - (uint32_t)shown) >= VOYAGE_FRAME_TICKS) {
        set_data_word(VOYAGE_FRAME_TIME, (uint16_t)now);
        set_data_word(VOYAGE_FRAME_TIME + 2, (uint16_t)(now >> 16));
        if ((int16_t)data_word(VOYAGE_FRAME) >= VOYAGE_FRAMES) {
            set_data_word(VOYAGE_DONE, 1);
        } else {
            set_data_word(VOYAGE_FRAME, (uint16_t)(data_word(VOYAGE_FRAME) + 1));
            call_far_function(voyage_show_frame, 1, data_word(VOYAGE_FRAME));
        }
    }
    if (call_far_function(key_available, 0)) {
        uint16_t key = call_far_function(key_read, 0);
        call_far_function(keyboard_flush, 0);
        set_data_word(VOYAGE_DONE, 1);
        if (key == KEY_ALT_X || key == KEY_ALT_Q)
            set_data_byte(QUIT_REQUESTED, 1);
        quit_if_requested();
    }
    SP = (uint16_t)(SP - 4);        /* the mouse position, which is not used */
    uint16_t position = SP;
    uint16_t buttons = call_far_function(mouse_state, 2, position, (uint16_t)(position + 2));
    SP = (uint16_t)(SP + 4);
    if (buttons) {
        set_data_word(VOYAGE_DONE, 1);
        quit_if_requested();
    }
    AX = data_word(VOYAGE_DONE);
}
