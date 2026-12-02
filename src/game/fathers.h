/* The founding fathers, the liberty bells and independence (overlay 06): helpers shared by
 * src/game/fathers.c and src/game/independence.c.
 *
 * As the reports do (reports.h), the replacements keep their local variables where the
 * originals do: in a frame of the same size on the emulated stack, BP pointing at it
 * (frame_enter, frame_leave), so that the callees' frames are where the original's calls put them
 * and the texts built in a local are where the original builds them. Locals are named by their
 * offsets below BP. */
#ifndef RECOL_FATHERS_H
#define RECOL_FATHERS_H

#include "helpers.h"
#include "colony_screen.h"   /* (SURFACE_ARGS) */

static inline uint16_t selected_nation_field(uint16_t field)
{
    return (uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + field);
}

/* A founding father's record (FATHERS): his name (a string table index), his category, his
 * weight in an era (founding_father_era). */
static inline uint16_t father_name(int16_t father) { return data_word((uint16_t)(FATHERS + father * FATHER_SIZE)); }
static inline uint8_t father_category(int16_t father)
{
    return data_byte((uint16_t)(FATHERS + father * FATHER_SIZE + FATHER_CATEGORY));
}
static inline uint8_t father_weight(int16_t father, int16_t era)
{
    return data_byte((uint16_t)(FATHERS + father * FATHER_SIZE + FATHER_WEIGHTS + era));
}

/* A GAME.TXT message (message_show) or menu (message_load: its record, a far pointer). */
static inline uint16_t show_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    return call_far_function(message_show, 0);
}

#endif
