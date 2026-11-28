/* The status line (segment 0009): words appended to STATUS_TEXT, each followed by a space. */
#include <stdio.h>

#include "game.h"
#include "lift.h"

static void append(FarPointer word)
{
    FarPointer text = data_pointer(STATUS_TEXT);
    far_string_append(text, word);
    far_string_append(text, data_pointer(STATUS_SEPARATOR));
    return_long((uint32_t)text.segment << 16 | text.offset);
}

static void append_text(const char *word)
{
    FarPointer text = data_pointer(STATUS_TEXT);
    far_string_append_text(text, word);
    far_string_append(text, data_pointer(STATUS_SEPARATOR));
    return_long((uint32_t)text.segment << 16 | text.offset);
}

LIFTED_FAR(status_append) /* char far *(char far *word) */
{
    append(arg_far_pointer(0));
}

LIFTED_FAR(status_append_table_string) /* char far *(int string_index) */
{
    append(string_table_entry(arg_far(0)));
}

LIFTED_FAR(status_append_number) /* char far *(int number) */
{
    char number[8];
    snprintf(number, sizeof number, "%d", (int16_t)arg_far(0));
    append_text(number);
}

LIFTED_FAR(status_append_long) /* char far *(long number) */
{
    char number[16];
    snprintf(number, sizeof number, "%ld", (long)(int32_t)(arg_far(0) | (uint32_t)arg_far(1) << 16));
    append_text(number);
}

/* Removes the last character (the space after the last word). */
LIFTED_FAR(status_remove_last_character) /* int (void) */
{
    uint16_t length = far_string_length(data_pointer(STATUS_TEXT));
    if (length)
        set_data_byte((uint16_t)(STATUS_TEXT + length - 1), 0);
    AX = length;
}

/* Shows the status line for `duration` clock ticks (or, if shown while a mouse button is down,
 * until it is released). Not checked: status_wait waits for the clock, which does not move
 * while the check holds the interrupts. */
LIFTED_FAR_UNCHECKED(status_show) /* void (int kind, long duration) */
{
    call_far_function(status_wait, 0);
    set_data_byte(STATUS_VISIBLE, 1);
    set_data_byte(STATUS_WAIT_FOR_BUTTONS, data_byte(MOUSE_PREVIOUS_BUTTONS));
    set_data_byte(STATUS_KIND, (uint8_t)arg_far(0));
    uint16_t low = call_far_function(clock_ticks, 0);
    uint32_t hide = (low | (uint32_t)DX << 16) + (arg_far(1) | (uint32_t)arg_far(2) << 16);
    set_data_word(STATUS_HIDE_TIME, (uint16_t)hide);
    set_data_word(STATUS_HIDE_TIME + 2, (uint16_t)(hide >> 16));
    AX = (uint16_t)hide;
    DX = (uint16_t)(hide >> 16);
    return_nothing();
}

/* Takes the status line away once its time has come; returns whether it did. */
LIFTED_FAR(status_expire) /* int (void) */
{
    int expired = 0;
    if (data_byte(STATUS_VISIBLE) && (!data_byte(STATUS_WAIT_FOR_BUTTONS) || !data_word(MOUSE_ACTIVE))) {
        set_data_byte(STATUS_WAIT_FOR_BUTTONS, 0);
        uint16_t low = call_far_function(clock_ticks, 0);
        int32_t now = (int32_t)(low | (uint32_t)DX << 16);
        int32_t hide = (int32_t)(data_word(STATUS_HIDE_TIME) | (uint32_t)data_word(STATUS_HIDE_TIME + 2) << 16);
        if (now >= hide) {
            call_far_function(status_hide, 1, 0);
            expired = 1;
        }
    }
    AX = (uint16_t)expired;
}

LIFTED_FAR(status_set_area) /* void (int x, int y, int width, int height) */
{
    set_data_word(STATUS_AREA_X, arg_far(0));
    set_data_word(STATUS_AREA_Y, arg_far(1));
    /* (the resizable screen's map mode: across the screen) */
    set_data_word(STATUS_AREA_WIDTH, wide_map_mode() && arg_far(0) == 0 && arg_far(2) == 320 ? (uint16_t)wide_width()
                                                                                             : arg_far(2));
    set_data_word(STATUS_AREA_HEIGHT, arg_far(3));
    AX = arg_far(3);
    return_nothing();
}
