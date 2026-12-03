/* The status line (segment 0009): words appended to STATUS_TEXT, each followed by a space. */
#include <stdio.h>

#include "game.h"
#include "lift.h"
#include "native.h"

static FarPointer append(FarPointer word)
{
    FarPointer text = data_pointer(STATUS_TEXT);
    far_string_append(text, word);
    far_string_append(text, data_pointer(STATUS_SEPARATOR));
    return text;
}

static FarPointer append_text(const char *word)
{
    FarPointer text = data_pointer(STATUS_TEXT);
    far_string_append_text(text, word);
    far_string_append(text, data_pointer(STATUS_SEPARATOR));
    return text;
}

NATIVE_FAR FarPointer status_append_native(FarPointer word)
{
    return append(word);
}

NATIVE_FAR FarPointer status_append_table_string_native(uint16_t string_index)
{
    return append(string_table_entry(string_index));
}

NATIVE_FAR FarPointer status_append_number_native(int16_t value)
{
    char number[8];
    snprintf(number, sizeof number, "%d", value);
    return append_text(number);
}

NATIVE_FAR FarPointer status_append_long_native(int32_t value)
{
    char number[16];
    snprintf(number, sizeof number, "%ld", (long)value);
    return append_text(number);
}

/* Removes the last character (the space after the last word). */
NATIVE_FAR uint16_t status_remove_last_character_native(void)
{
    uint16_t length = far_string_length(data_pointer(STATUS_TEXT));
    if (length)
        set_data_byte((uint16_t)(STATUS_TEXT + length - 1), 0);
    return length;
}

/* Shows the status line for `duration` clock ticks (or, if shown while a mouse button is down,
 * until it is released). Not checked: status_wait waits for the clock, which does not move
 * while the check holds the interrupts. */
/* (Leaves the time in DX:AX, as the original.) */
NATIVE_FAR_UNCHECKED void status_show_native(uint16_t kind, int32_t duration)
{
    c_status_wait();
    set_data_byte(STATUS_VISIBLE, 1);
    set_data_byte(STATUS_WAIT_FOR_BUTTONS, data_byte(MOUSE_PREVIOUS_BUTTONS));
    set_data_byte(STATUS_KIND, (uint8_t)kind);
    uint32_t hide = c_clock_ticks() + (uint32_t)duration;
    set_data_word(STATUS_HIDE_TIME, (uint16_t)hide);
    set_data_word(STATUS_HIDE_TIME + 2, (uint16_t)(hide >> 16));
    AX = (uint16_t)hide;
    DX = (uint16_t)(hide >> 16);
}

/* Takes the status line away once its time has come; returns whether it did. */
NATIVE_FAR uint16_t status_expire_native(void)
{
    int expired = 0;
    if (data_byte(STATUS_VISIBLE) && (!data_byte(STATUS_WAIT_FOR_BUTTONS) || !data_word(MOUSE_ACTIVE))) {
        set_data_byte(STATUS_WAIT_FOR_BUTTONS, 0);
        int32_t now = (int32_t)c_clock_ticks();
        int32_t hide = (int32_t)(data_word(STATUS_HIDE_TIME) | (uint32_t)data_word(STATUS_HIDE_TIME + 2) << 16);
        if (now >= hide) {
            c_status_hide(0);
            expired = 1;
        }
    }
    return (uint16_t)expired;
}

/* (Leaves the height in AX, as the original.) */
NATIVE_FAR void status_set_area_native(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    set_data_word(STATUS_AREA_X, x);
    set_data_word(STATUS_AREA_Y, y);
    /* (the resizable screen's map mode: across the screen) */
    set_data_word(STATUS_AREA_WIDTH, wide_map_mode() && x == 0 && width == 320 ? (uint16_t)wide_width() : width);
    set_data_word(STATUS_AREA_HEIGHT, height);
    AX = height;
}

/* ---- showing and hiding the status line ---- */

#include "frame.h"

static int32_t status_hide_time(void)
{
    return (int32_t)(data_word(STATUS_HIDE_TIME) | (uint32_t)data_word(STATUS_HIDE_TIME + 2) << 16);
}
static void show_status_area(void)
{
    c_screen_show_rectangle(data_word(STATUS_AREA_X), data_word(STATUS_AREA_Y), data_word(STATUS_AREA_X),
                            data_word(STATUS_AREA_HEIGHT), data_word(STATUS_AREA_WIDTH), data_word(STATUS_AREA_Y));
}
/* The status line's area filled with the colour, or with STATUS_BACKGROUND's pattern when there
 * is one and the colour is the usual background (0x22). */
static void clear_status_area(uint8_t colour)
{
    uint16_t background = data_word(STATUS_BACKGROUND);
    if (colour == STATUS_BACKGROUND_COLOUR && background)
        c_surface_blit_tiled(surface_record(DS, SCREEN_SURFACE), surface_record(DS, background), data_word(STATUS_AREA_X), data_word(STATUS_AREA_Y), data_word(STATUS_AREA_WIDTH), data_word(STATUS_AREA_HEIGHT), 0, 0);
    else
        surface_fill_rectangle(SCREEN_SURFACE, (int16_t)data_word(STATUS_AREA_X), (int16_t)data_word(STATUS_AREA_Y),
                               (int16_t)data_word(STATUS_AREA_WIDTH), (int16_t)data_word(STATUS_AREA_HEIGHT), colour);
}

/* The colours of a kind of status line: the text's (kinds 1 and 2: 0x95, 3: 0x0c, others 0x44)
 * and the background's (always 0x22), stored through the two near pointers. */
NATIVE_FAR void status_kind_position_native(uint16_t kind, uint16_t text_colour, uint16_t background_colour)
{
    WW(DS, text_colour, kind == 1 || kind == 2 ? 0x95 : kind == 3 ? 0x0c : 0x44);
    WW(DS, background_colour, STATUS_BACKGROUND_COLOUR);
}

/* Before the status line changes: one shown (unless kept while a button is held) stays at least
 * until its time is up or 30 ticks have passed, whichever is first; a key or a click cuts it
 * short. Then the keys typed ahead are thrown away. Checked when it does not wait (the clock does
 * not move while the check holds the interrupts). */
int status_wait_checked(void) { return !data_byte(STATUS_VISIBLE) || data_word(MOUSE_PREVIOUS_BUTTONS); }
NATIVE_FAR_CHECKED_WHEN(status_wait_checked) void status_wait_native(void)
{
    frame_enter(8);
    if (status_visible() && !data_word(MOUSE_PREVIOUS_BUTTONS)) {
        int32_t now = clock_now();
        int32_t until = now + 30 > status_hide_time() ? status_hide_time() : now;
        set_local_word(4, (uint16_t)until);
        set_local_word(2, (uint16_t)(until >> 16));
        for (;;) {
            IRQ_POLL();
            if (c_key_available() || c_mouse_state(local_address(8), local_address(6)))
                break;
            if (clock_now() >= until)
                break;
        }
    }
    c_keyboard_flush();
    frame_leave();
}

/* Takes the status line away (after status_wait); with `redraw`, a status line shown is cleared
 * on the screen and the clock is let tick once. Checked when none is shown. */
int status_hide_checked(void) { return !data_byte(STATUS_VISIBLE); }
NATIVE_FAR_CHECKED_WHEN(status_hide_checked) void status_hide_native(uint16_t redraw)
{
    frame_enter(4);
    c_status_wait();
    if (status_visible() && redraw) {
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
}

/* Appends the amount of gold ("1,234") as a word; returns the text. */
NATIVE_FAR FarPointer status_append_gold_native(int32_t gold)
{
    frame_enter(0x14);
    set_local_byte(0x14, 0);
    c_text_append_gold(far_pointer(SS, local_address(0x14)), gold);
    FarPointer text = c_status_append(far_pointer(SS, local_address(0x14)));
    frame_leave();
    return text;
}

/* Draws the status line: STATUS_TEXT when one is shown, else the text given (if any), centred in
 * its area with a black frame round it, in the kind's colours; with `show`, onto the screen. */
NATIVE_FAR void status_draw_native(uint16_t show, FarPointer text)
{
    enum { TEXT = 0x54, TEXT_COLOUR = 4, BACKGROUND_COLOUR = 2 };
    frame_enter(0x54);
    if (status_visible() || text.offset || text.segment) {
        int16_t x = (int16_t)data_word(STATUS_AREA_X), y = (int16_t)data_word(STATUS_AREA_Y);
        surface_outline(SCREEN_SURFACE, (int16_t)(x - 1), (int16_t)(y - 1), (int16_t)(x + data_word(STATUS_AREA_WIDTH)),
                        (int16_t)(y + data_word(STATUS_AREA_HEIGHT)), 0);
        c_status_kind_position(data_byte(STATUS_KIND), local_address(TEXT_COLOUR), local_address(BACKGROUND_COLOUR));
        clear_status_area((uint8_t)local_word(BACKGROUND_COLOUR));
        if (status_visible())
            far_string_copy(far_pointer(SS, local_address(TEXT)), data_pointer(STATUS_TEXT));
        else
            far_string_copy(far_pointer(SS, local_address(TEXT)), text);
        c_tiny_text_draw_centered(far_pointer(SS, local_address(TEXT)), data_word(STATUS_AREA_X), data_word(STATUS_AREA_WIDTH), (uint16_t)(data_word(STATUS_AREA_Y) + 1), local_word(TEXT_COLOUR));
        if (show)
            show_status_area();
    }
    frame_leave();
}

/* Shows the status line (status_show) and draws it at once. */
NATIVE_FAR_CHECKED_WHEN(status_wait_checked) void status_show_now_native(uint16_t kind, int32_t duration)
{
    c_status_show(kind, duration);
    c_status_draw(1, far_pointer(0, 0));
}
