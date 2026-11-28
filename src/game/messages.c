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
