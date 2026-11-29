/* Messages (overlay 23): message_show shows a section of a text file (AX: the section's name,
 * BX: the file's) in a box and waits for the player; these variants choose the portrait beside
 * it and use GAME.TXT. They are not checked against the originals (LIFTED_FAR_UNCHECKED). */
#include "game.h"
#include "lift.h"

static void show_game_text(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_show, 0);     /* the answer stays in AX */
}

LIFTED_FAR_UNCHECKED(message_show_game_text) /* int (char *section in BX) */
{
    show_game_text(BX);
}

LIFTED_FAR_UNCHECKED(message_show_with_tribe_leader) /* int (char *section, int tribe) */
{
    set_data_word(MESSAGE_TRIBE, arg_far(1));
    show_game_text(arg_far(0));
}

LIFTED_FAR_UNCHECKED(message_show_with_king) /* int (char *section) */
{
    set_data_word(MESSAGE_TRIBE, MESSAGE_KING);
    show_game_text(arg_far(0));
}

LIFTED_FAR_UNCHECKED(message_show_with_advisor) /* int (char *section, int advisor) */
{
    set_data_word(MESSAGE_ADVISOR, arg_far(1));
    show_game_text(arg_far(0));
}

LIFTED_FAR_UNCHECKED(message_show_with_european) /* int (char *section, int nation) */
{
    set_data_word(MESSAGE_EUROPEAN, arg_far(1));
    show_game_text(arg_far(0));
}

/* The bit of flag n: the 8086 shifts by (n - 1) mod 32, which leaves nothing from 17 on. */
static uint16_t flag_bit(uint16_t n) { return (uint16_t)(1u << ((n - 1) & 31)); }

/* Sixteen flags, numbered from 1 (what they record is not known yet). */
LIFTED_FAR(message_clear_flags) /* void (void) */
{
    set_data_word(MESSAGE_FLAGS, 0);
    return_nothing();
}

LIFTED_FAR(message_set_flag) /* void (int flag in AX, int on in DX) */
{
    uint16_t bit = flag_bit(AX);
    set_data_word(MESSAGE_FLAGS, DX ? data_word(MESSAGE_FLAGS) | bit : data_word(MESSAGE_FLAGS) & (uint16_t)~bit);
    return_nothing();
}

LIFTED_FAR(message_flag) /* int (int flag in AX): its bit, not 0 or 1 */
{
    AX = (uint16_t)(flag_bit(AX) & data_word(MESSAGE_FLAGS));
}

static FarPointer message_string(uint16_t slot)
{
    return data_pointer((uint16_t)(MESSAGE_STRINGS + slot * MESSAGE_STRING_SIZE));
}

static void set_string(uint16_t slot, FarPointer text)
{
    FarPointer destination = message_string(slot);
    far_string_copy(destination, text);
    return_long((uint32_t)destination.segment << 16 | destination.offset);
}

LIFTED_FAR(message_set_string) /* char far *(int slot, char far *text) */
{
    set_string(arg_far(0), arg_far_pointer(1));
}

LIFTED_FAR(message_set_table_string) /* char far *(int slot, int string_index) */
{
    set_string(arg_far(0), string_table_entry(arg_far(1)));
}

/* The country's name ("England", "the Netherlands"), made in a buffer on the stack as the
 * original does. */
LIFTED_FAR(message_set_country_name) /* char far *(int slot, int capitalized, int nation) */
{
    uint16_t slot = arg_far(0), capitalized = arg_far(1), nation = arg_far(2);
    SP = (uint16_t)(SP - 0x50);
    uint16_t buffer = SP;
    WB(SS, buffer, 0);
    call_far_function(text_append_country_name, 3, nation, capitalized, buffer);
    set_string(slot, far_pointer(SS, buffer));
    SP = (uint16_t)(SP + 0x50);
}

LIFTED_FAR(message_set_number) /* void (int slot, long number) */
{
    uint16_t entry = (uint16_t)(MESSAGE_NUMBERS + arg_far(0) * 4);
    set_data_word(entry, arg_far(1));
    set_data_word((uint16_t)(entry + 2), arg_far(2));
    return_nothing();
}

/* A warning from DEBUG.TXT ("DANGER, WILL ROBINSON! Warning! ...") with a text and three
 * numbers. Not checked: it waits for the player. */
LIFTED_FAR_UNCHECKED(debug_warning) /* int (char *text, int a, int b, int c) */
{
    set_string(0, data_pointer(arg_far(0)));
    for (int i = 0; i < 3; i++) {
        int32_t number = (int16_t)arg_far(1 + i);
        set_data_word((uint16_t)(MESSAGE_NUMBERS + i * 4), (uint16_t)number);
        set_data_word((uint16_t)(MESSAGE_NUMBERS + i * 4 + 2), (uint16_t)((uint32_t)number >> 16));
    }
    AX = DEBUG_WARNING_SECTION;
    BX = DEBUG_TEXT_FILE;
    DX = 0;
    call_far_function(message_show, 0);
}

/* Loads the message (message_load: AX the section, BX the file, DX ...), runs it (the player's
 * answer) and frees it; 0 if it could not be loaded. Not checked: it waits for the player. */
static uint16_t load_and_run(void)
{
    uint16_t answer = 0;
    uint16_t entry = SP;
    SP = (uint16_t)(entry - 8);
    call_far_function(message_load, 0);
    FarPointer message = far_pointer_result();
    if (!far_pointer_is_null(message)) {
        answer = call_far_function(message_run, 2, message.offset, message.segment);
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
    }
    SP = entry;
    return answer;
}

LIFTED_FAR_UNCHECKED(message_show) /* int (char *section in AX, char *file in BX, ... in DX) */
{
    AX = load_and_run();
}

/* A message with a text field: `default_text` (DX) shown in it, at most `length` characters; the
 * text typed is left at MESSAGE_INPUT_TEXT. */
LIFTED_FAR_UNCHECKED_POPPING(message_show_text_input, 2) /* int (char *section in AX, char *file in BX,
                                                            char *default_text in DX, int length) */
{
    set_data_word(MESSAGE_INPUT_MODE, 1);
    set_data_word(MESSAGE_INPUT_LENGTH, arg_far(0));
    set_data_word(MESSAGE_INPUT_DEFAULT, DX);
    DX = 0;
    uint16_t answer = load_and_run();
    set_data_word(MESSAGE_INPUT_MODE, 0);
    AX = answer;
}

/* The same for a number (DX the one first shown, 5 digits at most): the number typed in
 * MESSAGE_INPUT_NUMBER. */
LIFTED_FAR_UNCHECKED(message_show_number_input) /* int (char *section in AX, char *file in BX, int number in DX) */
{
    uint16_t section = AX, file = BX, entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x14);    /* where the original has it */
    SP = (uint16_t)(entry - 2 - 0x16 - 10);
    call_far_function(crt_itoa, 3, DX, buffer, 10);
    AX = section;
    BX = file;
    DX = buffer;
    uint16_t answer = call_far_function_popping(message_show_text_input, 1, 5);
    set_data_word(MESSAGE_INPUT_NUMBER, call_far_function(crt_atoi, 1, MESSAGE_INPUT_TEXT));
    SP = entry;
    AX = answer;
}

/* The message's parameters put into a text: %STRINGn (MESSAGE_STRINGS), %NUMBERn, %HEXn (the
 * number in 4 hex digits), the player's country, %YEAR and %% (the source's '%' are overwritten
 * as it goes, and the source argument advanced, as the original does). */
enum {
    PARAMETER_STRING = 0x1fa4,      /* "STRING" (any case) */
    PARAMETER_NUMBER = 0x1fab,      /* "NUMBER" */
    PARAMETER_HEX = 0x1fb2,         /* "HEX" */
    PARAMETER_HEX_PAD = 0x1fb6,     /* "0" */
    PARAMETER_COUNTRY = 0x1fb8,     /* 7 letters: the player's country */
    PARAMETER_YEAR = 0x1fc0,        /* "YEAR" */
    PARAMETER_PERCENT = 0x1fc5,     /* "%" */
};

static void data_string_append(uint16_t destination, FarPointer source)
{
    far_string_append(data_pointer(destination), source);
}

static uint16_t parameter_number(uint16_t at)
{
    return call_far_function(crt_atoi, 1, at);
}

LIFTED_FAR(message_expand_text) /* void (char *source, char *destination) */
{
    uint16_t destination = arg_far(1);
    uint16_t entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x28);     /* where the original has it */
    SP = (uint16_t)(entry - 2 - 0x2e);
    set_data_byte(destination, 0);
    uint16_t percent;
    do {
        uint16_t source = RW(SS, (uint16_t)(entry + 4));
        percent = 0;
        for (uint16_t at = source; data_byte(at); at++)
            if (data_byte(at) == '%') {
                percent = at;
                break;
            }
        if (percent)
            set_data_byte(percent, 0);
        AX = 0;
        if (data_byte(source)) {
            data_string_append(destination, data_pointer(source));
            AX = destination;
        }
        if (!percent)
            break;
        uint16_t name = (uint16_t)(percent + 1);
        uint16_t next = name;
        WW(SS, (uint16_t)(entry + 4), name);
        if (!call_far_function(crt_strnicmp, 3, name, PARAMETER_STRING, 6)) {
            uint16_t n = parameter_number((uint16_t)(name + 6));
            data_string_append(destination, data_pointer((uint16_t)(MESSAGE_STRINGS + n * MESSAGE_STRING_SIZE)));
            next = (uint16_t)(name + 7);
        } else if (!call_far_function(crt_strncmp, 3, name, PARAMETER_NUMBER, 6)) {
            uint16_t at = (uint16_t)(MESSAGE_NUMBERS + 4 * parameter_number((uint16_t)(name + 6)));
            call_far_function(crt_ltoa, 4, data_word(at), data_word((uint16_t)(at + 2)), buffer, 10);
            data_string_append(destination, data_pointer(buffer));
            next = (uint16_t)(name + 7);
        } else if (!call_far_function(crt_strncmp, 3, name, PARAMETER_HEX, 3)) {
            uint16_t at = (uint16_t)(MESSAGE_NUMBERS + 4 * parameter_number((uint16_t)(name + 3)));
            call_far_function(crt_ltoa, 4, data_word(at), data_word((uint16_t)(at + 2)), buffer, 16);
            for (uint16_t i = 0; (uint16_t)(4 - far_string_length(data_pointer(buffer))) > i; i++)
                data_string_append(destination, data_pointer(PARAMETER_HEX_PAD));
            data_string_append(destination, data_pointer(buffer));
            next = (uint16_t)(name + 4);
        } else if (!call_far_function(crt_strncmp, 3, name, PARAMETER_COUNTRY, 7)) {
            set_data_byte(buffer, 0);
            call_far_function(text_append_country_name, 3, data_word(PLAYER_NATION), 0, buffer);
            data_string_append(destination, far_pointer(SS, buffer));
            next = (uint16_t)(name + 7);
        } else if (!call_far_function(crt_strncmp, 3, name, PARAMETER_YEAR, 4)) {
            call_far_function(crt_itoa, 3, data_word(YEAR), buffer, 10);
            data_string_append(destination, far_pointer(SS, buffer));
            next = (uint16_t)(name + 4);
        } else if (data_byte(name) == '%') {
            data_string_append(destination, data_pointer(PARAMETER_PERCENT));
            next = (uint16_t)(name + 1);
        }
        WW(SS, (uint16_t)(entry + 4), next);
    } while (percent);
    SP = entry;
}
