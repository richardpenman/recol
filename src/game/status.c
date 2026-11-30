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

/* ---- showing and hiding the status line ---- */

#include "frame.h"

static int status_visible(void) { return data_byte(STATUS_VISIBLE) != 0; }
static int32_t status_hide_time(void)
{
    return (int32_t)(data_word(STATUS_HIDE_TIME) | (uint32_t)data_word(STATUS_HIDE_TIME + 2) << 16);
}
static int32_t clock_now(void)
{
    uint16_t low = call_far_function(clock_ticks, 0);
    return (int32_t)(low | (uint32_t)DX << 16);
}
static void show_status_area(void)
{
    AX = data_word(STATUS_AREA_X);
    DX = data_word(STATUS_AREA_Y);
    BX = AX;
    call_far_function_popping(screen_show_rectangle, 3, data_word(STATUS_AREA_HEIGHT), data_word(STATUS_AREA_WIDTH),
                              data_word(STATUS_AREA_Y));
}
/* The status line's area filled with the colour, or with STATUS_BACKGROUND's pattern when there
 * is one and the colour is the usual background (0x22). */
static void clear_status_area(uint8_t colour)
{
    uint16_t background = data_word(STATUS_BACKGROUND);
    if (colour == STATUS_BACKGROUND_COLOUR && background)
        call_far_function(surface_blit_tiled, 14, SURFACE_WORDS(SCREEN_SURFACE), SURFACE_WORDS(background),
                          data_word(STATUS_AREA_X), data_word(STATUS_AREA_Y), data_word(STATUS_AREA_WIDTH),
                          data_word(STATUS_AREA_HEIGHT), 0, 0);
    else
        surface_fill_rectangle(SCREEN_SURFACE, (int16_t)data_word(STATUS_AREA_X), (int16_t)data_word(STATUS_AREA_Y),
                               (int16_t)data_word(STATUS_AREA_WIDTH), (int16_t)data_word(STATUS_AREA_HEIGHT), colour);
}

/* The colours of a kind of status line: the text's (kinds 1 and 2: 0x95, 3: 0x0c, others 0x44)
 * and the background's (always 0x22), stored through the two near pointers. */
LIFTED_FAR(status_kind_position) /* void (int kind, int *text_colour, int *background_colour) */
{
    uint16_t kind = arg_far(0);
    WW(DS, arg_far(1), kind == 1 || kind == 2 ? 0x95 : kind == 3 ? 0x0c : 0x44);
    WW(DS, arg_far(2), STATUS_BACKGROUND_COLOUR);
    result_none();
}

/* Before the status line changes: one shown (unless kept while a button is held) stays at least
 * until its time is up or 30 ticks have passed, whichever is first; a key or a click cuts it
 * short. Then the keys typed ahead are thrown away. Checked when it does not wait (the clock does
 * not move while the check holds the interrupts). */
LIFTED_FAR_CHECKED_WHEN(status_wait, !data_byte(STATUS_VISIBLE) || data_word(MOUSE_PREVIOUS_BUTTONS))
{
    frame_enter(8);
    if (status_visible() && !data_word(MOUSE_PREVIOUS_BUTTONS)) {
        int32_t now = clock_now();
        int32_t until = now + 30 > status_hide_time() ? status_hide_time() : now;
        slw(4, (uint16_t)until);
        slw(2, (uint16_t)(until >> 16));
        for (;;) {
            IRQ_POLL();
            if (call_far_function(key_available, 0) || call_far_function(mouse_state, 2, lea(8), lea(6)))
                break;
            if (clock_now() >= until)
                break;
        }
    }
    call_far_function(keyboard_flush, 0);
    frame_leave();
    result_none();
}

/* Takes the status line away (after status_wait); with `redraw`, a status line shown is cleared
 * on the screen and the clock is let tick once. Checked when none is shown. */
LIFTED_FAR_CHECKED_WHEN(status_hide, !data_byte(STATUS_VISIBLE)) /* void (int redraw) */
{
    frame_enter(4);
    call_far_function(status_wait, 0);
    if (status_visible() && frame_arg(0)) {
        clear_status_area(STATUS_BACKGROUND_COLOUR);
        show_status_area();
        int32_t start = clock_now();
        while (clock_now() == start)
            IRQ_POLL();
    }
    set_data_byte(STATUS_VISIBLE, 0);
    set_data_byte(STATUS_WAIT_FOR_BUTTONS, 0);
    set_data_byte(STATUS_KIND, 0);
    set_data_byte(STATUS_TEXT, 0);
    frame_leave();
    result_none();
}

/* Appends the amount of gold ("1,234") as a word; returns the text. */
LIFTED_FAR(status_append_gold) /* char far *(long gold) */
{
    frame_enter(0x14);
    slb(0x14, 0);
    call_far_function(text_append_gold, 4, lea(0x14), SS, frame_arg(0), frame_arg(1));
    call_far_function(status_append, 2, lea(0x14), SS);
    uint32_t text = AX | (uint32_t)DX << 16;
    frame_leave();
    result_none();
    return_long(text);
}

/* Draws the status line: STATUS_TEXT when one is shown, else the text given (if any), centred in
 * its area with a black frame round it, in the kind's colours; with `show`, onto the screen. */
LIFTED_FAR(status_draw) /* void (int show, char far *text) */
{
    enum { TEXT = 0x54, TEXT_COLOUR = 4, BACKGROUND_COLOUR = 2 };
    frame_enter(0x54);
    if (status_visible() || frame_arg(1) || frame_arg(2)) {
        int16_t x = (int16_t)data_word(STATUS_AREA_X), y = (int16_t)data_word(STATUS_AREA_Y);
        surface_outline(SCREEN_SURFACE, (int16_t)(x - 1), (int16_t)(y - 1), (int16_t)(x + data_word(STATUS_AREA_WIDTH)),
                        (int16_t)(y + data_word(STATUS_AREA_HEIGHT)), 0);
        call_far_function(status_kind_position, 3, data_byte(STATUS_KIND), lea(TEXT_COLOUR), lea(BACKGROUND_COLOUR));
        clear_status_area((uint8_t)lw(BACKGROUND_COLOUR));
        if (status_visible())
            far_string_copy(far_pointer(SS, lea(TEXT)), data_pointer(STATUS_TEXT));
        else
            far_string_copy(far_pointer(SS, lea(TEXT)), far_pointer(frame_arg(2), frame_arg(1)));
        call_far_function(tiny_text_draw_centered, 6, lea(TEXT), SS, data_word(STATUS_AREA_X),
                          data_word(STATUS_AREA_WIDTH), (uint16_t)(data_word(STATUS_AREA_Y) + 1), lw(TEXT_COLOUR));
        if (frame_arg(0))
            show_status_area();
    }
    frame_leave();
    result_none();
}

/* Shows the status line (status_show) and draws it at once. */
LIFTED_FAR_CHECKED_WHEN(status_show_now, !data_byte(STATUS_VISIBLE) || data_word(MOUSE_PREVIOUS_BUTTONS)) /* void (int kind, long duration) */
{
    call_far_function(status_show, 3, arg_far(0), arg_far(1), arg_far(2));
    call_far_function(status_draw, 3, 1, 0, 0);
    return_nothing();
}
