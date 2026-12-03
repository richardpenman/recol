/* The game's text files (overlay 24): GAME.TXT, NAMES.TXT and the others are read a section at a
 * time. A section starts with a line "@NAME"; text_file_open_section finds it, then each
 * text_file_read_line reads the next line into TEXT_FILE_LINE and text_file_read_field takes its
 * comma-separated fields one by one. One file is open at a time (TEXT_FILE). */
#include "game.h"
#include "lift.h"
#include "native.h"

enum {
    TEXT_FILE_EXTENSION = 0x2016,   /* ".TXT": added to a name without one */
    TEXT_FILE_MODE = 0x201a,        /* the mode game_file_open opens it with */
    TEXT_FILE_LINE_SIZE = 0x50,
};

static int data_strings_equal(uint16_t a, uint16_t b)
{
    for (uint16_t i = 0;; i++) {
        uint8_t c = data_byte((uint16_t)(a + i));
        if (c != data_byte((uint16_t)(b + i)))
            return 0;
        if (!c)
            return 1;
    }
}

/* The next line of the file into TEXT_FILE_LINE, its newline cut and the spaces around it
 * trimmed; 0 at the end of the file. */
static uint16_t read_raw_line(void)
{
    if (!call_far_function(crt_fgets, 3, TEXT_FILE_LINE, TEXT_FILE_LINE_SIZE, data_word(TEXT_FILE)))
        return 0;
    call_far_function_popping(string_cut_at_newline, 2, TEXT_FILE_LINE, DS);
    call_far_function_popping(string_trim, 2, TEXT_FILE_LINE, DS);
    return 1;
}

LIFTED_FAR(text_file_close) /* void (void) */
{
    uint16_t file = data_word(TEXT_FILE);
    if (file) {
        call_far_function(crt_fclose, 1, file);
        set_data_word(TEXT_FILE, 0);
    }
}

/* Opens the file (a name without an extension gets ".TXT"; 0: the file already open, read on from
 * where it is, an empty line taken once at its end) and reads up to the line "@SECTION"
 * (upper-cased). 0 when found (the line's end is then the field cursor),
 * otherwise 1 with the file closed. */
LIFTED_FAR(text_file_open_section) /* int (char *file, char *section) */
{
    uint16_t file = arg_far(0), section = arg_far(1);
    uint16_t saved_sp = SP;
    SP = (uint16_t)(SP - 2 * TEXT_FILE_LINE_SIZE - 4);
    uint16_t name = SP, heading = (uint16_t)(SP + TEXT_FILE_LINE_SIZE);
    WB(SS, heading, '@');
    WB(SS, (uint16_t)(heading + 1), 0);
    far_string_append(far_pointer(SS, heading), data_pointer(section));
    c_crt_strupr(heading);

    uint16_t failed = 1;
    int one_more_try = 0;
    if (file) {
        call_far_function(text_file_close, 0);
        far_string_copy(far_pointer(SS, name), data_pointer(file));
        call_far_function_popping(file_name_add_default_extension, 4, TEXT_FILE_EXTENSION, DS, name, SS);
        BX = TEXT_FILE_MODE;
        uint16_t handle = call_far_function_popping(game_file_open, 2, name, SS);
        set_data_word(TEXT_FILE, handle);
        if (!handle)
            goto done;
    } else {
        one_more_try = 1;
    }
    if (section) {
        do {
            if (!call_far_function(crt_fgets, 3, TEXT_FILE_LINE, TEXT_FILE_LINE_SIZE, data_word(TEXT_FILE))) {
                if (!one_more_try)
                    goto done;
                one_more_try = 0;
                set_data_byte(TEXT_FILE_LINE, 0);
            }
            call_far_function_popping(string_cut_at_newline, 2, TEXT_FILE_LINE, DS);
            call_far_function_popping(string_trim, 2, TEXT_FILE_LINE, DS);
        } while (!data_strings_equal(TEXT_FILE_LINE, heading));
        set_data_word(TEXT_FILE_CURSOR, (uint16_t)(TEXT_FILE_LINE + far_string_length(data_pointer(TEXT_FILE_LINE))));
    }
    failed = 0;
done:
    if (failed)
        call_far_function(text_file_close, 0);
    SP = saved_sp;
    AX = failed;
}

/* The next line, '_' read as ' ', its fields to be read from its start; 0 at the end of the file
 * (which is then closed). */
LIFTED_FAR(text_file_read_line) /* char *(void) */
{
    uint16_t line = 0;
    if (read_raw_line()) {
        for (uint16_t i = 0; data_byte((uint16_t)(TEXT_FILE_LINE + i)); i++)
            if (data_byte((uint16_t)(TEXT_FILE_LINE + i)) == '_')
                set_data_byte((uint16_t)(TEXT_FILE_LINE + i), ' ');
        line = TEXT_FILE_LINE;
        set_data_word(TEXT_FILE_CURSOR, line);
    }
    if (!line)
        call_far_function(text_file_close, 0);
    AX = line;
}

/* The line's next field (up to a comma, trimmed) into TEXT_FILE_FIELD. */
LIFTED_FAR(text_file_read_field) /* char *(void) */
{
    uint16_t from = data_word(TEXT_FILE_CURSOR), to = TEXT_FILE_FIELD;
    while (data_byte(from) && data_byte(from) != ',')
        set_data_byte(to++, data_byte(from++));
    if (data_byte(from))
        from++;
    set_data_word(TEXT_FILE_CURSOR, from);
    set_data_byte(to, 0);
    call_far_function_popping(string_trim, 2, TEXT_FILE_FIELD, DS);
    AX = TEXT_FILE_FIELD;
}

LIFTED_FAR(text_file_read_number) /* int (void) */
{
    BX = call_far_function(text_file_read_field, 0);
    call_far_function(string_parse_number, 0);
}

/* The next line or field added to the string table: its index. */
LIFTED_FAR(text_file_read_line_to_string_table) /* int (void) */
{
    call_far_function(text_file_read_line, 0);
    call_far_function(string_table_add, 2, TEXT_FILE_LINE, DS);
}

LIFTED_FAR(text_file_read_field_to_string_table) /* int (void) */
{
    call_far_function(text_file_read_field, 0);
    call_far_function(string_table_add, 2, TEXT_FILE_FIELD, DS);
}

/* A field of '0's and '1's ("01101") read as a binary number (a byte). */
LIFTED_FAR(text_file_read_binary_number) /* char (void) */
{
    uint8_t number = 0;
    call_far_function(text_file_read_field, 0);
    for (uint16_t digit = TEXT_FILE_FIELD; data_byte(digit) == '0' || data_byte(digit) == '1'; digit++)
        number = (uint8_t)(number << 1 | (data_byte(digit) == '1'));
    return_byte(number);
}

/* Opens a section and reads its line `line` (from 0) into TEXT_FILE_LINE, then closes the file:
 * 0, or 1 when the section was not found. */
LIFTED_FAR(text_file_read_section_line) /* int (char *file, char *section, int line) */
{
    uint16_t failed = 1;
    if (!call_far_function(text_file_open_section, 2, arg_far(0), arg_far(1))) {
        uint16_t line = arg_far(2);
        if ((int16_t)line >= 0) {
            uint16_t count = (uint16_t)(line + 1);
            do
                call_far_function(text_file_read_line, 0);
            while (--count);
        }
        failed = 0;
    }
    call_far_function(text_file_close, 0);
    AX = failed;
}
