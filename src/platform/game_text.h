/* reCol's own GAME.TXT, built in (game_text.c): the game's messages written afresh for reCol. */
#ifndef RECOL_GAME_TEXT_H
#define RECOL_GAME_TEXT_H

#include <stddef.h>

/* The text as a GAME.TXT file (CR LF lines), allocated (to be freed), its size in *size; NULL
 * when out of memory. */
char *game_text_file(size_t *size);

#endif
