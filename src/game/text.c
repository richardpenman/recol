/* Building the texts the game shows (segment 004b and the string table at segment 0000): a
 * buffer in the data segment, or anywhere for the far variants, gets separators, numbers and
 * strings of the game's string table appended. In the texts, "{" and "}" switch the
 * highlighting colour on and off, and "$" is the gold coin. */
#include <stdio.h>

#include "game.h"
#include "lift.h"
#include "native.h"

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

NATIVE_FAR FarPointer string_table_entry_far_native(uint16_t index)
{
    return string_table_entry(index);
}

/* The appending functions return the buffer, as strcat does. */
static uint16_t append_to_data_buffer(uint16_t buffer, const char *text)
{
    far_string_append_text(data_pointer(buffer), text);
    return buffer;
}

NATIVE_FAR uint16_t text_append_space_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, " ");
}

NATIVE_FAR uint16_t text_append_comma_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, ", ");
}

NATIVE_FAR uint16_t text_append_colon_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, ": ");
}

NATIVE_FAR uint16_t text_append_full_stop_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, ".  ");
}

NATIVE_FAR uint16_t text_append_percent_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "%");
}

NATIVE_FAR uint16_t text_append_open_parenthesis_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "(");
}

NATIVE_FAR uint16_t text_append_close_parenthesis_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, ")");
}

NATIVE_FAR uint16_t text_append_highlight_on_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "{");
}

NATIVE_FAR uint16_t text_append_highlight_off_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "}");
}

NATIVE_FAR uint16_t text_append_plus_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "+");
}

NATIVE_FAR uint16_t text_append_minus_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "-");
}

NATIVE_FAR uint16_t text_append_times_native(uint16_t buffer)
{
    return append_to_data_buffer(buffer, "x");
}


/* Makes the string table: an arena ("$STRING", 9) on the block given, into STRING_TABLE_ARENA.
 * Returns what the original leaves in AX (arena_create's result). */
NATIVE_FAR uint16_t string_table_create_native(FarPointer block)
{
    AX = 9;
    uint16_t failed = call_far_function_popping(arena_create, 6, 0x42, DS, block.offset, block.segment, STRING_TABLE_ARENA, DS);
    set_data_word(STRING_TABLE_USED, 0);
    return failed;
}

/* Adds a copy of a string to the table; returns its index. */
NATIVE_FAR uint16_t string_table_add_native(FarPointer string)
{
    uint16_t offset = string.offset, segment = string.segment;
    uint16_t size = (uint16_t)(c_crt_far_strlen(far_pointer(segment, offset)) + 1);
    AX = size;
    DX = (int16_t)size < 0 ? 0xffff : 0;
    call_far_function_popping(arena_allocate, 2, STRING_TABLE_ARENA, DS);
    c_crt_far_strcpy(far_pointer(DX, AX), far_pointer(segment, offset));
    uint16_t index = data_word(STRING_TABLE_USED);
    set_data_word(STRING_TABLE_USED, (uint16_t)(index + 1));
    return index;
}

/* Appends `count` spaces. Returns the buffer (or, with no spaces, AX as the call found it, as
 * the original). */
NATIVE_FAR uint16_t text_append_spaces_native(uint16_t buffer, int16_t count)
{
    uint16_t result = AX;
    for (; count > 0; count--)
        result = c_text_append_space(buffer);
    return result;
}

/* Appends the terrain type's name (-1: "Lake"), with "Forest" after a forest type. */
NATIVE_FAR FarPointer text_append_terrain_name_native(uint16_t buffer, int16_t type)
{
    uint16_t name = type >= 0 ? data_word((uint16_t)(TERRAIN_TYPES + type * 16)) : data_word(LABEL_LAKE);
    FarPointer result = c_text_append_table_string(buffer, name);
    if (type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC) {
        c_text_append_space(buffer);
        result = c_text_append_table_string(buffer, data_word(OTHER_NAMES));
    }
    return result;
}

NATIVE_FAR FarPointer text_append_table_string_native(uint16_t buffer, uint16_t index)
{
    FarPointer text = data_pointer(buffer);
    far_string_append(text, string_table_entry(index));
    return text;
}

NATIVE_FAR uint16_t text_append_highlighted_table_string_native(uint16_t buffer, uint16_t index)
{
    FarPointer text = data_pointer(buffer);
    far_string_append_text(text, "{");
    far_string_append(text, string_table_entry(index));
    far_string_append_text(text, "}");
    return buffer;
}

NATIVE_FAR FarPointer text_append_number_native(FarPointer buffer, int16_t value)
{
    char digits[8];
    snprintf(digits, sizeof digits, "%d", value);
    far_string_append_text(buffer, digits);
    return buffer;
}

/* 8 binary digits at least. */
NATIVE_FAR FarPointer text_append_binary_byte_native(FarPointer buffer, uint16_t value)
{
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
    return buffer;
}

NATIVE_FAR FarPointer text_append_long_number_native(FarPointer buffer, int32_t value)
{
    char digits[16];
    snprintf(digits, sizeof digits, "%ld", (long)value);
    far_string_append_text(buffer, digits);
    return buffer;
}

/* The amount and the coin. */
NATIVE_FAR FarPointer text_append_gold_native(FarPointer buffer, int32_t amount)
{
    char digits[16];
    snprintf(digits, sizeof digits, "%ld$", (long)amount);
    far_string_append_text(buffer, digits);
    return buffer;
}

/* ---- drawing text on the screen in the two fonts ---- */

enum {
    DEFAULT_TEXT_COLOR = 0x830,     /* bytes */
    DEFAULT_SHADOW_COLOR = 0x833,
};

/* font_set_colors(AX, DX, BX, one argument on the stack) */
static void set_colors(uint16_t a, uint16_t d, uint16_t b, uint16_t stacked)
{
    c_font_set_colors(a, d, b, stacked);
}

/* The width of the string in the font, with no spacing between the letters. */
static int16_t text_width(FarPointer string, uint16_t font)
{
    FarPointer font_pointer = data_far_pointer(font);
    return (int16_t)c_font_text_width(0, string, font_pointer);
}

static uint16_t draw(FarPointer string, uint16_t font, int16_t x, int16_t y)
{
    FarPointer font_pointer = data_far_pointer(font);
    return c_font_draw_text(x, y, SCREEN_SURFACE, 0, string, font_pointer);
}

NATIVE_FAR int16_t tiny_text_width_native(FarPointer string)
{
    return (int16_t)(text_width(string, TINY_FONT) - 1);
}

NATIVE_FAR int16_t large_text_width_native(FarPointer string)
{
    return (int16_t)(text_width(string, LARGE_FONT) - 1);
}

/* The drawing functions without a result return what the original leaves in AX (font_draw_text's
 * result). */

/* In the default colour. */
NATIVE_FAR uint16_t tiny_text_draw_native(FarPointer string, int16_t x, int16_t y)
{
    set_colors(0xffff, data_byte(DEFAULT_TEXT_COLOR), 0, 0);
    return draw(string, TINY_FONT, x, y);
}

NATIVE_FAR uint16_t tiny_text_draw_colored_native(FarPointer string, int16_t x, int16_t y, uint16_t color)
{
    set_colors(0xffff, color, color, color);
    return draw(string, TINY_FONT, x, y);
}

/* Returns x. */
NATIVE_FAR int16_t tiny_text_draw_right_aligned_native(FarPointer string, int16_t right, int16_t y, uint16_t color)
{
    set_colors(0xffff, color, color, color);
    int16_t x = (int16_t)(right - text_width(string, TINY_FONT));
    draw(string, TINY_FONT, x, y);
    return x;
}

NATIVE_FAR uint16_t tiny_text_draw_centered_native(FarPointer string, int16_t left, int16_t width, int16_t y, uint16_t color)
{
    int16_t text = c_tiny_text_width(string);
    int16_t x = (int16_t)((width >> 1) - (text >> 1) + left);
    if (x < 0)
        x = 0;
    return c_tiny_text_draw_colored(string, x, y, color);
}

/* In the default colours. */
NATIVE_FAR uint16_t large_text_draw_native(FarPointer string, int16_t x, int16_t y)
{
    set_colors(0xffff, data_byte(DEFAULT_TEXT_COLOR), data_byte(DEFAULT_SHADOW_COLOR), 0);
    return draw(string, LARGE_FONT, x, y);
}

NATIVE_FAR uint16_t large_text_draw_colored_native(FarPointer string, int16_t x, int16_t y, uint16_t color, uint16_t shadow)
{
    set_colors(0xffff, color, shadow, 0);
    return draw(string, LARGE_FONT, x, y);
}

/* Returns x. */
NATIVE_FAR int16_t large_text_draw_right_aligned_native(FarPointer string, int16_t right, int16_t y, uint16_t color, uint16_t shadow)
{
    set_colors(0xffff, color, shadow, 0);
    int16_t x = (int16_t)(right - text_width(string, LARGE_FONT));
    draw(string, LARGE_FONT, x, y);
    return x;
}

NATIVE_FAR uint16_t large_text_draw_centered_native(FarPointer string, int16_t left, int16_t width, int16_t y, uint16_t color, uint16_t shadow)
{
    int16_t text = c_large_text_width(string);
    int16_t x = (int16_t)((width >> 1) - (text >> 1) + left);
    if (x < 0)
        x = 0;
    return c_large_text_draw_colored(string, x, y, color, shadow);
}
