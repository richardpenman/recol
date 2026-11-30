/* Two functions of the overlays reached only through the overlay manager's table, which nothing
 * in the program calls: the king's welcome (overlay 04) and an empty function (overlay 25). */
#include "frame.h"

enum {
    KING_WELCOME_SECTION = 0x10bc,      /* "KINGWELCOME0" */
};

/* The king welcomes the player: GAME.TXT's KINGWELCOME0 with the difficulty level's name and the
 * selected European nation's leader. Not checked: the message waits for the player. */
LIFTED_FAR_UNCHECKED(king_welcome_show) /* void (void) */
{
    call_far_function(message_set_table_string, 2, 0,
                      data_word((uint16_t)(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
    call_far_function(message_set_string, 3, 1,
                      (uint16_t)(PLAYERS + data_word(SELECTED_EUROPEAN_NATION) * PLAYER_SIZE + PLAYER_LEADER_NAME), DS);
    BX = GAME_TEXT_FILE;
    AX = KING_WELCOME_SECTION;
    DX = 0;
    call_far_function(message_show, 0);
}

/* Does nothing. */
LIFTED_FAR(empty_function_25) /* void (void) */
{
    return_nothing();
}
