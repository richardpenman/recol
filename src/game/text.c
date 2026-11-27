/* Building the texts the game shows (segment 004b and the string table at segment 0000): a
 * buffer in the data segment, or anywhere for the far variants, gets separators, numbers and
 * strings of the game's string table appended. In the texts, "{" and "}" switch the
 * highlighting colour on and off, and "$" is the gold coin. */
#include <stdio.h>

#include "lift.h"

enum {
    STRING_TABLE_POINTER = 0x2d42,  /* far pointer to the table: NUL-separated strings */
};

/* The index-th string of the string table. */
static FarPointer string_table_entry(uint16_t index)
{
    FarPointer entry = data_far_pointer(STRING_TABLE_POINTER);
    for (; index; index--)
        entry = far_pointer_add(entry, (uint16_t)(far_string_length(entry) + 1));
    return entry;
}

LIFTED_FAR(string_table_entry_far) /* char far *string_table_entry(int index) */
{
    FarPointer entry = string_table_entry(arg_far(0));
    AX = entry.offset;
    DX = entry.segment;
    lift_result_long = 1;
}

/* The appending functions return the buffer, as strcat does. */
static void append_to_data_buffer(const char *text)
{
    uint16_t buffer = arg_far(0);
    far_string_append_text(data_pointer(buffer), text);
    AX = buffer;
}

LIFTED_FAR(text_append_space) { append_to_data_buffer(" "); }
LIFTED_FAR(text_append_comma) { append_to_data_buffer(", "); }
LIFTED_FAR(text_append_colon) { append_to_data_buffer(": "); }
LIFTED_FAR(text_append_full_stop) { append_to_data_buffer(".  "); }
LIFTED_FAR(text_append_percent) { append_to_data_buffer("%"); }
LIFTED_FAR(text_append_open_parenthesis) { append_to_data_buffer("("); }
LIFTED_FAR(text_append_close_parenthesis) { append_to_data_buffer(")"); }
LIFTED_FAR(text_append_highlight_on) { append_to_data_buffer("{"); }
LIFTED_FAR(text_append_highlight_off) { append_to_data_buffer("}"); }
LIFTED_FAR(text_append_plus) { append_to_data_buffer("+"); }
LIFTED_FAR(text_append_minus) { append_to_data_buffer("-"); }
LIFTED_FAR(text_append_times) { append_to_data_buffer("x"); }

/* The far appending functions return the buffer as a far pointer (DX:AX). */
static void return_far_pointer(FarPointer pointer)
{
    AX = pointer.offset;
    DX = pointer.segment;
    lift_result_long = 1;
}

LIFTED_FAR(text_append_table_string) /* (char *buffer, int string_index) */
{
    FarPointer buffer = data_pointer(arg_far(0));
    far_string_append(buffer, string_table_entry(arg_far(1)));
    return_far_pointer(buffer);
}

LIFTED_FAR(text_append_highlighted_table_string) /* (char *buffer, int string_index) */
{
    FarPointer buffer = data_pointer(arg_far(0));
    far_string_append_text(buffer, "{");
    far_string_append(buffer, string_table_entry(arg_far(1)));
    far_string_append_text(buffer, "}");
    AX = buffer.offset;
}

LIFTED_FAR(text_append_number) /* (char far *buffer, int value) */
{
    FarPointer buffer = arg_far_pointer(0);
    char digits[8];
    snprintf(digits, sizeof digits, "%d", (int16_t)arg_far(2));
    far_string_append_text(buffer, digits);
    return_far_pointer(buffer);
}

LIFTED_FAR(text_append_binary_byte) /* (char far *buffer, int value): 8 binary digits at least */
{
    FarPointer buffer = arg_far_pointer(0);
    uint16_t value = arg_far(2);
    char digits[17];
    int length = 0;
    do {    /* itoa(value, digits, 2): the bits of the 16-bit value, without leading zeros */
        digits[length++] = (char)('0' + (value & 1));
        value >>= 1;
    } while (value);
    for (int i = length; i < 8; i++)
        far_string_append_text(buffer, "0");
    for (int i = length - 1; i >= 0; i--) {
        char digit[2] = {digits[i], 0};
        far_string_append_text(buffer, digit);
    }
    return_far_pointer(buffer);
}

LIFTED_FAR(text_append_long_number) /* (char far *buffer, long value) */
{
    FarPointer buffer = arg_far_pointer(0);
    int32_t value = (int32_t)((uint32_t)arg_far(3) << 16 | arg_far(2));
    char digits[16];
    snprintf(digits, sizeof digits, "%ld", (long)value);
    far_string_append_text(buffer, digits);
    return_far_pointer(buffer);
}

LIFTED_FAR(text_append_gold) /* (char far *buffer, long amount): the amount and the coin */
{
    FarPointer buffer = arg_far_pointer(0);
    int32_t amount = (int32_t)((uint32_t)arg_far(3) << 16 | arg_far(2));
    char digits[16];
    snprintf(digits, sizeof digits, "%ld$", (long)amount);
    far_string_append_text(buffer, digits);
    return_far_pointer(buffer);
}
