/* A function of the overlays reached only through the overlay manager's table, which nothing in
 * the program calls: the king's welcome (overlay 04). */
#include "frame.h"

enum {
    KING_WELCOME_SECTION = 0x10bc,      /* "KINGWELCOME0" */
};

/* The king welcomes the player: GAME.TXT's KINGWELCOME0 with the difficulty level's name and the
 * selected European nation's leader. Not checked: the message waits for the player. */
LIFTED_FAR_UNCHECKED(king_welcome_show) /* void (void) */
{
    c_message_set_table_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
    c_message_set_string(1, far_pointer(DS, (uint16_t)(PLAYERS + data_word(SELECTED_EUROPEAN_NATION) * PLAYER_SIZE + PLAYER_LEADER_NAME)));
    c_message_show(KING_WELCOME_SECTION, GAME_TEXT_FILE, 0);
}
