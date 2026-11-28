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
