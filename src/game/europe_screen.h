/* Helpers shared by the Europe screen's files (europe_screen*.c, overlay 04). The generic drawing
 * helpers (show_rectangle, outline_rectangle, draw_sprite_on, icon_width, stack_reserve ...) are
 * the colony screen's. */
#ifndef RECOL_EUROPE_SCREEN_H
#define RECOL_EUROPE_SCREEN_H

#include "game.h"
#include "lift.h"
#include "colony_screen.h"
#include "helpers.h"

/* The European nation european_nation_select chose, and its record. */
static inline int16_t europe_nation(void) { return (int16_t)data_word(SELECTED_EUROPEAN_NATION); }
/* Where the nation's units in Europe are: x = y = this. */
static inline int16_t europe_position(void) { return (int16_t)(europe_nation() + EUROPE_POSITION); }

/* The first unit at the nation's place in Europe, and the next (unit_stack_at, unit_next_on_tile:
 * AX and DX in, as the originals call them). */
static inline int16_t europe_first_unit(void)
{
    AX = DX = (uint16_t)europe_position();
    return (int16_t)call_far_function(unit_stack_at, 0);
}

#endif
