/* The computer players (overlays 13 and 14): helpers shared by the src/game/ai*.c files. */
#ifndef RECOL_AI_H
#define RECOL_AI_H

#include "game.h"
#include "lift.h"

/* Calls a function of the program with its arguments on the stack (cdecl, far). */
#define AI_ARGC_(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, n, ...) n
#define AI_ARGC(...) AI_ARGC_(__VA_ARGS__, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define CALLF(function, ...) call_far_function(function, AI_ARGC(__VA_ARGS__), __VA_ARGS__)
#define CALLF0(function) call_far_function(function, 0)
#define S16(value) ((int16_t)(value))
#define U16(value) ((uint16_t)(value))

/* Units. */
static inline uint16_t ai_unit(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }
static inline uint8_t unit_byte(int16_t unit, uint16_t field) { return data_byte((uint16_t)(ai_unit(unit) + field)); }
static inline void set_unit_byte(int16_t unit, uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(ai_unit(unit) + field), value);
}
static inline uint8_t unit_type_of(int16_t unit) { return unit_byte(unit, UNIT_TYPE); }
static inline uint8_t unit_type_byte(uint8_t type, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}
static inline int unit_nation_of(int16_t unit) { return unit_byte(unit, UNIT_NATION) & 0x0f; }
static inline int is_ship_type(uint8_t type) { return type >= CARAVEL && type <= MAN_O_WAR; }

/* The functions taking their arguments in registers. */
static inline int16_t ai_stack_at(int16_t x, int16_t y)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    return (int16_t)CALLF0(unit_stack_at);
}
static inline int16_t ai_next_on_tile(int16_t unit)
{
    AX = (uint16_t)unit;
    return (int16_t)CALLF0(unit_next_on_tile);
}

static inline int8_t direction_dx(int d) { return (int8_t)data_byte((uint16_t)(DIRECTION_DX + d)); }
static inline int8_t direction_dy(int d) { return (int8_t)data_byte((uint16_t)(DIRECTION_DY + d)); }

static inline uint16_t nation_record(int16_t nation)
{
    return (uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE);
}
static inline int is_human_player(int16_t nation)
{
    return data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}

static inline int32_t ai_data_long(uint16_t offset)
{
    return (int32_t)(data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16);
}
static inline void ai_set_data_long(uint16_t offset, int32_t value)
{
    set_data_word(offset, (uint16_t)value);
    set_data_word((uint16_t)(offset + 2), (uint16_t)((uint32_t)value >> 16));
}

#endif
