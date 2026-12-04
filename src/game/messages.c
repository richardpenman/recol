/* Messages (overlay 23): message_show shows a section of a text file (AX: the section's name,
 * BX: the file's) in a box and waits for the player; these variants choose the portrait beside
 * it and use GAME.TXT. They are not checked against the originals (LIFTED_FAR_UNCHECKED). */
#include "game.h"
#include "lift.h"
#include "native.h"

static uint16_t show_game_text(uint16_t section)
{
    return c_message_show(section, GAME_TEXT_FILE, 0);
}

NATIVE_FAR_UNCHECKED_REGISTERS(BX) uint16_t message_show_game_text_native(uint16_t section)
{
    return show_game_text(section);
}

NATIVE_FAR_UNCHECKED uint16_t message_show_with_tribe_leader_native(uint16_t section, uint16_t tribe)
{
    set_data_word(MESSAGE_TRIBE, tribe);
    return show_game_text(section);
}

NATIVE_FAR_UNCHECKED uint16_t message_show_with_king_native(uint16_t section)
{
    set_data_word(MESSAGE_TRIBE, MESSAGE_KING);
    return show_game_text(section);
}

NATIVE_FAR_UNCHECKED uint16_t message_show_with_advisor_native(uint16_t section, uint16_t advisor)
{
    set_data_word(MESSAGE_ADVISOR, advisor);
    return show_game_text(section);
}

NATIVE_FAR_UNCHECKED uint16_t message_show_with_european_native(uint16_t section, uint16_t nation)
{
    set_data_word(MESSAGE_EUROPEAN, nation);
    return show_game_text(section);
}

/* The bit of flag n: the 8086 shifts by (n - 1) mod 32, which leaves nothing from 17 on. */
static uint16_t flag_bit(uint16_t n) { return (uint16_t)(1u << ((n - 1) & 31)); }

/* Sixteen flags, numbered from 1 (what they record is not known yet). */
NATIVE_FAR void message_clear_flags_native(void)
{
    set_data_word(MESSAGE_FLAGS, 0);
}

NATIVE_FAR_REGISTERS(AX, DX) void message_set_flag_native(uint16_t flag, uint16_t on)
{
    uint16_t bit = flag_bit(flag);
    set_data_word(MESSAGE_FLAGS, on ? data_word(MESSAGE_FLAGS) | bit : data_word(MESSAGE_FLAGS) & (uint16_t)~bit);
}

/* Its bit, not 0 or 1. */
NATIVE_FAR_REGISTERS(AX) uint16_t message_flag_native(uint16_t flag)
{
    return (uint16_t)(flag_bit(flag) & data_word(MESSAGE_FLAGS));
}

static FarPointer message_string(uint16_t slot)
{
    return data_pointer((uint16_t)(MESSAGE_STRINGS + slot * MESSAGE_STRING_SIZE));
}

static FarPointer set_string(uint16_t slot, FarPointer text)
{
    FarPointer destination = message_string(slot);
    far_string_copy(destination, text);
    return destination;
}

NATIVE_FAR FarPointer message_set_string_native(uint16_t slot, FarPointer text)
{
    return set_string(slot, text);
}

NATIVE_FAR FarPointer message_set_table_string_native(uint16_t slot, uint16_t index)
{
    return set_string(slot, string_table_entry(index));
}

/* The country's name ("England", "the Netherlands"), made in a buffer on the stack as the
 * original does. */
NATIVE_FAR FarPointer message_set_country_name_native(uint16_t slot, uint16_t capitalized, uint16_t nation)
{
    SP = (uint16_t)(SP - 0x50);
    uint16_t buffer = SP;
    WB(SS, buffer, 0);
    c_text_append_country_name(nation, capitalized, buffer);
    FarPointer string = set_string(slot, far_pointer(SS, buffer));
    SP = (uint16_t)(SP + 0x50);
    return string;
}

NATIVE_FAR void message_set_number_native(uint16_t slot, int32_t number)
{
    uint16_t entry = (uint16_t)(MESSAGE_NUMBERS + slot * 4);
    set_data_word(entry, (uint16_t)number);
    set_data_word((uint16_t)(entry + 2), (uint16_t)((uint32_t)number >> 16));
}

/* A warning from DEBUG.TXT ("DANGER, WILL ROBINSON! Warning! ...") with a text and three
 * numbers. Not checked: it waits for the player. */
NATIVE_FAR_UNCHECKED uint16_t debug_warning_native(uint16_t text, int16_t a, int16_t b, int16_t c)
{
    set_string(0, data_pointer(text));
    int16_t numbers[3] = {a, b, c};
    for (int i = 0; i < 3; i++) {
        int32_t number = numbers[i];
        set_data_word((uint16_t)(MESSAGE_NUMBERS + i * 4), (uint16_t)number);
        set_data_word((uint16_t)(MESSAGE_NUMBERS + i * 4 + 2), (uint16_t)((uint32_t)number >> 16));
    }
    return c_message_show(DEBUG_WARNING_SECTION, DEBUG_TEXT_FILE, 0);
}

/* Loads the message (message_load: the section, the file, the default choice), runs it (the
 * player's answer) and frees it; 0 if it could not be loaded. Not checked: it waits for the player. */
static uint16_t load_and_run(uint16_t section, uint16_t file, uint16_t default_choice)
{
    uint16_t answer = 0;
    uint16_t entry = SP;
    SP = (uint16_t)(entry - 8);
    FarPointer message = c_message_load(section, file, default_choice);
    if (!far_pointer_is_null(message)) {
        answer = c_message_run(message);
        c_memory_free(message);
    }
    SP = entry;
    return answer;
}

/* (`extra`: message_load's default choice.) */
NATIVE_FAR_UNCHECKED_REGISTERS(AX, BX, DX) uint16_t message_show_native(uint16_t section, uint16_t file, uint16_t extra)
{
    return load_and_run(section, file, extra);
}

/* A message with a text field: `default_text` shown in it, at most `length` characters; the
 * text typed is left at MESSAGE_INPUT_TEXT. */
NATIVE_FAR_UNCHECKED_POPPING(AX, BX, DX) uint16_t message_show_text_input_native(uint16_t section, uint16_t file, uint16_t default_text, uint16_t length)
{
    set_data_word(MESSAGE_INPUT_MODE, 1);
    set_data_word(MESSAGE_INPUT_LENGTH, length);
    set_data_word(MESSAGE_INPUT_DEFAULT, default_text);
    uint16_t answer = load_and_run(section, file, 0);
    set_data_word(MESSAGE_INPUT_MODE, 0);
    return answer;
}

/* The same for a number (the one first shown, 5 digits at most): the number typed in
 * MESSAGE_INPUT_NUMBER. */
NATIVE_FAR_UNCHECKED_REGISTERS(AX, BX, DX) uint16_t message_show_number_input_native(uint16_t section, uint16_t file, uint16_t number)
{
    uint16_t entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x14);    /* where the original has it */
    SP = (uint16_t)(entry - 2 - 0x16 - 10);
    c_crt_itoa(number, buffer, 10);
    uint16_t answer = c_message_show_text_input(section, file, buffer, 5);
    set_data_word(MESSAGE_INPUT_NUMBER, c_crt_atoi(MESSAGE_INPUT_TEXT));
    SP = entry;
    return answer;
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
    return (uint16_t)c_crt_atoi(at);
}

/* The text at source (a near pointer) copied to destination with its parameters (%STRING0,
 * %NUMBER0, %HEX0, %COUNTRY, %YEAR, %%) expanded. The source argument advances in the call's frame
 * as the original's (its buffer is below it, where the original has it); the '%' marks of the
 * source are cleared. Returns what the original leaves in AX: the destination when the text's
 * last part was not empty, 0 otherwise. */
NATIVE_FAR uint16_t message_expand_text_native(uint16_t source_text, uint16_t destination)
{
    (void)source_text;      /* (read in the frame, where it advances) */
    uint16_t result = 0;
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
        result = 0;
        if (data_byte(source)) {
            data_string_append(destination, data_pointer(source));
            result = destination;
        }
        if (!percent)
            break;
        uint16_t name = (uint16_t)(percent + 1);
        uint16_t next = name;
        WW(SS, (uint16_t)(entry + 4), name);
        if (!c_crt_strnicmp(name, PARAMETER_STRING, 6)) {
            uint16_t n = parameter_number((uint16_t)(name + 6));
            data_string_append(destination, data_pointer((uint16_t)(MESSAGE_STRINGS + n * MESSAGE_STRING_SIZE)));
            next = (uint16_t)(name + 7);
        } else if (!c_crt_strncmp(name, PARAMETER_NUMBER, 6)) {
            uint16_t at = (uint16_t)(MESSAGE_NUMBERS + 4 * parameter_number((uint16_t)(name + 6)));
            c_crt_ltoa((uint32_t)data_word((uint16_t)(at + 2)) << 16 | data_word(at), buffer, 10);
            data_string_append(destination, data_pointer(buffer));
            next = (uint16_t)(name + 7);
        } else if (!c_crt_strncmp(name, PARAMETER_HEX, 3)) {
            uint16_t at = (uint16_t)(MESSAGE_NUMBERS + 4 * parameter_number((uint16_t)(name + 3)));
            c_crt_ltoa((uint32_t)data_word((uint16_t)(at + 2)) << 16 | data_word(at), buffer, 16);
            for (uint16_t i = 0; (uint16_t)(4 - far_string_length(data_pointer(buffer))) > i; i++)
                data_string_append(destination, data_pointer(PARAMETER_HEX_PAD));
            data_string_append(destination, data_pointer(buffer));
            next = (uint16_t)(name + 4);
        } else if (!c_crt_strncmp(name, PARAMETER_COUNTRY, 7)) {
            set_data_byte(buffer, 0);
            c_text_append_country_name(data_word(PLAYER_NATION), 0, buffer);
            data_string_append(destination, far_pointer(SS, buffer));
            next = (uint16_t)(name + 7);
        } else if (!c_crt_strncmp(name, PARAMETER_YEAR, 4)) {
            c_crt_itoa(data_word(YEAR), buffer, 10);
            data_string_append(destination, far_pointer(SS, buffer));
            next = (uint16_t)(name + 4);
        } else if (data_byte(name) == '%') {
            data_string_append(destination, data_pointer(PARAMETER_PERCENT));
            next = (uint16_t)(name + 1);
        }
        WW(SS, (uint16_t)(entry + 4), next);
    } while (percent);
    SP = entry;
    return result;
}
