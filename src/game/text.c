/* Building the texts the game shows (segment 004b and the string table at segment 0000): a
 * buffer in the data segment, or anywhere for the far variants, gets separators, numbers and
 * strings of the game's string table appended. In the texts, "{" and "}" switch the
 * highlighting colour on and off, and "$" is the gold coin. */
#include <stdio.h>

#include "game.h"
#include "lift.h"

enum {
    STRING_TABLE_POINTER = 0x2d42,  /* far pointer to the table: NUL-separated strings */
};

/* The index-th string of the string table. */
FarPointer string_table_entry(uint16_t index)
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

/* Makes the string table: an arena ("$STRING", 9) on the block given, into STRING_TABLE_ARENA. */
LIFTED_FAR(string_table_create) /* (void far *block) */
{
    AX = 9;
    call_far_function_popping(arena_create, 6, 0x42, DS, arg_far(0), arg_far(1), STRING_TABLE_ARENA, DS);
    set_data_word(STRING_TABLE_USED, 0);
}

/* Adds a copy of a string to the table; returns its index. */
LIFTED_FAR(string_table_add) /* int (char far *string) */
{
    uint16_t offset = arg_far(0), segment = arg_far(1);
    uint16_t size = (uint16_t)(call_far_function(crt_far_strlen, 2, offset, segment) + 1);
    AX = size;
    DX = (int16_t)size < 0 ? 0xffff : 0;
    call_far_function_popping(arena_allocate, 2, STRING_TABLE_ARENA, DS);
    call_far_function(crt_far_strcpy, 4, AX, DX, offset, segment);
    AX = data_word(STRING_TABLE_USED);
    set_data_word(STRING_TABLE_USED, (uint16_t)(AX + 1));
}

/* Appends `count` spaces. */
LIFTED_FAR(text_append_spaces) /* char *(char *buffer, int count) */
{
    for (int16_t count = (int16_t)arg_far(1); count > 0; count--)
        call_far_function(text_append_space, 1, arg_far(0));
}

/* Appends the terrain type's name (-1: "Lake"), with "Forest" after a forest type. */
LIFTED_FAR(text_append_terrain_name) /* char far *(char *buffer, int terrain_type) */
{
    int16_t type = (int16_t)arg_far(1);
    uint16_t name = type >= 0 ? data_word((uint16_t)(TERRAIN_TYPES + type * 16)) : data_word(LABEL_LAKE);
    call_far_function(text_append_table_string, 2, arg_far(0), name);
    if (type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC) {
        call_far_function(text_append_space, 1, arg_far(0));
        call_far_function(text_append_table_string, 2, arg_far(0), data_word(OTHER_NAMES));
    }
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

/* ---- drawing text on the screen in the two fonts ---- */

enum {
    DEFAULT_TEXT_COLOR = 0x830,     /* bytes */
    DEFAULT_SHADOW_COLOR = 0x833,
};

/* font_set_colors(AX, DX, BX, one argument on the stack) */
static void set_colors(uint16_t a, uint16_t d, uint16_t b, uint16_t stacked)
{
    AX = a;
    DX = d;
    BX = b;
    call_far_function_popping(font_set_colors, 1, stacked);
}

/* The width of the string in the font, with no spacing between the letters. */
static int16_t text_width(FarPointer string, uint16_t font)
{
    FarPointer font_pointer = data_far_pointer(font);
    AX = 0;
    return (int16_t)call_far_function_popping(font_text_width, 4, string.offset, string.segment, font_pointer.offset,
                                              font_pointer.segment);
}

static uint16_t draw(FarPointer string, uint16_t font, int16_t x, int16_t y)
{
    FarPointer font_pointer = data_far_pointer(font);
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    BX = SCREEN_SURFACE;
    return call_far_function_popping(font_draw_text, 5, 0, string.offset, string.segment, font_pointer.offset,
                                     font_pointer.segment);
}

LIFTED_FAR(tiny_text_width) /* int (char far *string) */
{
    AX = (uint16_t)(text_width(arg_far_pointer(0), TINY_FONT) - 1);
}

LIFTED_FAR(large_text_width) /* int (char far *string) */
{
    AX = (uint16_t)(text_width(arg_far_pointer(0), LARGE_FONT) - 1);
}

LIFTED_FAR(tiny_text_draw) /* (char far *string, int x, int y) in the default colour */
{
    set_colors(0xffff, data_byte(DEFAULT_TEXT_COLOR), 0, 0);
    draw(arg_far_pointer(0), TINY_FONT, (int16_t)arg_far(2), (int16_t)arg_far(3));
}

LIFTED_FAR(tiny_text_draw_colored) /* (char far *string, int x, int y, int color) */
{
    uint16_t color = arg_far(4);
    set_colors(0xffff, color, color, color);
    draw(arg_far_pointer(0), TINY_FONT, (int16_t)arg_far(2), (int16_t)arg_far(3));
}

LIFTED_FAR(tiny_text_draw_right_aligned) /* int (char far *string, int right, int y, int color): x */
{
    uint16_t color = arg_far(4);
    set_colors(0xffff, color, color, color);
    int16_t x = (int16_t)(arg_far(2) - text_width(arg_far_pointer(0), TINY_FONT));
    draw(arg_far_pointer(0), TINY_FONT, x, (int16_t)arg_far(3));
    AX = (uint16_t)x;
}

LIFTED_FAR(tiny_text_draw_centered) /* (char far *string, int left, int width, int y, int color) */
{
    FarPointer string = arg_far_pointer(0);
    int16_t text = (int16_t)call_far_function(tiny_text_width, 2, string.offset, string.segment);
    int16_t x = (int16_t)(((int16_t)arg_far(3) >> 1) - (text >> 1) + (int16_t)arg_far(2));
    if (x < 0)
        x = 0;
    call_far_function(tiny_text_draw_colored, 5, string.offset, string.segment, (uint16_t)x, arg_far(4), arg_far(5));
}

LIFTED_FAR(large_text_draw) /* (char far *string, int x, int y) in the default colours */
{
    set_colors(0xffff, data_byte(DEFAULT_TEXT_COLOR), data_byte(DEFAULT_SHADOW_COLOR), 0);
    draw(arg_far_pointer(0), LARGE_FONT, (int16_t)arg_far(2), (int16_t)arg_far(3));
}

LIFTED_FAR(large_text_draw_colored) /* (char far *string, int x, int y, int color, int shadow) */
{
    set_colors(0xffff, arg_far(4), arg_far(5), 0);
    draw(arg_far_pointer(0), LARGE_FONT, (int16_t)arg_far(2), (int16_t)arg_far(3));
}

LIFTED_FAR(large_text_draw_right_aligned) /* int (char far *string, int right, int y, int color, int shadow): x */
{
    set_colors(0xffff, arg_far(4), arg_far(5), 0);
    int16_t x = (int16_t)(arg_far(2) - text_width(arg_far_pointer(0), LARGE_FONT));
    draw(arg_far_pointer(0), LARGE_FONT, x, (int16_t)arg_far(3));
    AX = (uint16_t)x;
}

LIFTED_FAR(large_text_draw_centered) /* (char far *string, int left, int width, int y, int color, int shadow) */
{
    FarPointer string = arg_far_pointer(0);
    int16_t text = (int16_t)call_far_function(large_text_width, 2, string.offset, string.segment);
    int16_t x = (int16_t)(((int16_t)arg_far(3) >> 1) - (text >> 1) + (int16_t)arg_far(2));
    if (x < 0)
        x = 0;
    call_far_function(large_text_draw_colored, 6, string.offset, string.segment, (uint16_t)x, arg_far(4), arg_far(5),
                      arg_far(6));
}
