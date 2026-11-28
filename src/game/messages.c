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
LIFTED_FAR(message_set_country_name) /* char far *(int slot, int nation, int capitalized) */
{
    uint16_t slot = arg_far(0), nation = arg_far(1), capitalized = arg_far(2);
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
