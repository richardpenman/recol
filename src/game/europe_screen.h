/* Helpers shared by the Europe screen's files (europe_screen*.c, overlay 04). The generic drawing
 * helpers (show_rectangle, outline_rectangle, draw_sprite_on, icon_width, stack_reserve ...) are
 * the colony screen's. */
#ifndef RECOL_EUROPE_SCREEN_H
#define RECOL_EUROPE_SCREEN_H

#include "game.h"
#include "lift.h"
#include "colony_screen.h"

/* The European nation european_nation_select chose, and its record. */
static inline int16_t europe_nation(void) { return (int16_t)data_word(SELECTED_EUROPEAN_NATION); }
static inline uint16_t europe_nation_record(void) { return data_word(SELECTED_EUROPEAN_NATION_RECORD); }
static inline uint8_t europe_nation_byte(uint16_t field) { return data_byte((uint16_t)(europe_nation_record() + field)); }
/* Where the nation's units in Europe are: x = y = this. */
static inline int16_t europe_position(void) { return (int16_t)(europe_nation() + EUROPE_POSITION); }

/* A unit's record and its fields. */
static inline uint16_t unit_record(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }
static inline uint8_t unit_byte(int16_t unit, uint16_t field) { return data_byte((uint16_t)(unit_record(unit) + field)); }
static inline void set_unit_byte(int16_t unit, uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(unit_record(unit) + field), value);
}
static inline uint8_t unit_type_byte(int type, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}

/* The first unit at the nation's place in Europe, and the next (unit_stack_at, unit_next_on_tile:
 * AX and DX in, as the originals call them). */
static inline int16_t europe_first_unit(void)
{
    AX = DX = (uint16_t)europe_position();
    return (int16_t)call_far_function(unit_stack_at, 0);
}
static inline int16_t europe_next_unit(int16_t unit)
{
    AX = (uint16_t)unit;
    return (int16_t)call_far_function(unit_next_on_tile, 0);
}

/* What is under a part of the screen: the picture (europe_screen_restore_background). */
static inline void europe_restore_background(int16_t x, int16_t y, int16_t width, int16_t height)
{
    call_far_function(europe_screen_restore_background, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height);
}

#endif
