/* Helpers for the replacements of the map's overlays (19, 20, 21): the original's stack frame,
 * the calls with their arguments in registers, the surfaces over the map's layers.
 *
 * The replacements open a frame of the original's size on the emulated stack (enter size, 0 and
 * the registers it saves), so that the callees' frames are where the original's calls put them.
 * The locals the original passes by address, or may read before setting them, stay in it (named
 * by their offsets below BP); the others are C variables. */
#ifndef RECOL_FRAME_H
#define RECOL_FRAME_H

#include "ai.h"

static inline void frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
}
static inline void frame_leave(void)
{
    SP = BP;
    BP = POP();
}
static inline uint16_t lea(uint16_t offset) { return (uint16_t)(BP - offset); }
static inline uint16_t lw(uint16_t offset) { return RW(SS, lea(offset)); }
static inline int16_t li(uint16_t offset) { return (int16_t)RW(SS, lea(offset)); }
static inline void slw(uint16_t offset, int value) { WW(SS, lea(offset), (uint16_t)value); }
static inline int8_t lb(uint16_t offset) { return (int8_t)RB(SS, lea(offset)); }
static inline void slb(uint16_t offset, int value) { WB(SS, lea(offset), (uint8_t)value); }
/* The far function's argument n, read through BP (a near function's: near_arg). */
static inline uint16_t frame_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline int16_t frame_int(int n) { return (int16_t)frame_arg(n); }
static inline int16_t near_int(int n) { return (int16_t)RW(SS, (uint16_t)(BP + 4 + 2 * n)); }

/* No result, or a word (the result flags nested replacements set are cleared). */
static inline void result_none(void)
{
    lift_result_long = 0;
    lift_result_byte = 0;
    return_nothing();
}
static inline void result_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}

static inline int16_t map_width(void) { return (int16_t)data_word(MAP_WIDTH); }
static inline int16_t map_height(void) { return (int16_t)data_word(MAP_HEIGHT); }
static inline int16_t random_range(int16_t low, int16_t high)
{
    return (int16_t)CALLF(random_between, U16(low), U16(high));
}
static inline void show_voyage(void) { CALLF0(voyage_step); }
static inline int inner_tile(int16_t x, int16_t y) { return CALLF(map_is_inner_tile, U16(x), U16(y)) != 0; }
static inline int water_tile(int16_t x, int16_t y) { return CALLF(map_is_water, U16(x), U16(y)) != 0; }
static inline int16_t terrain_type_at(int16_t x, int16_t y) { return (int16_t)CALLF(map_terrain_type, U16(x), U16(y)); }
static inline uint8_t region_at(int16_t x, int16_t y) { return (uint8_t)CALLF(map_region, U16(x), U16(y)); }
static inline uint8_t flags_at(int16_t x, int16_t y) { return (uint8_t)CALLF(map_flags, U16(x), U16(y)); }
/* The far pointer to a tile's byte in a layer (map_terrain_pointer ...). */
static inline FarPointer layer_byte(RecompFn function, int16_t x, int16_t y)
{
    call_far_function(function, 2, U16(x), U16(y));
    return far_pointer_result();
}

/* The surface records over the map's layers (8 bytes, passed by value: 4 words). */
#define SURFACE_WORDS(record) data_word(record), data_word((uint16_t)((record) + 2)), \
    data_word((uint16_t)((record) + 4)), data_word((uint16_t)((record) + 6))
static inline uint8_t surface_pixel(uint16_t surface, int16_t x, int16_t y)
{
    AX = U16(x);
    DX = U16(y);
    return (uint8_t)call_far_function_popping(surface_get_pixel, 4, SURFACE_WORDS(surface));
}
static inline void surface_put(uint16_t surface, int16_t x, int16_t y, uint16_t colour)
{
    AX = U16(x);
    DX = U16(y);
    BX = colour;
    call_far_function_popping(surface_set_pixel, 4, SURFACE_WORDS(surface));
}
static inline void surface_clear(uint16_t surface, uint8_t colour)
{
    AX = (uint16_t)((AX & 0xff00) | colour);
    call_far_function_popping(surface_fill, 4, SURFACE_WORDS(surface));
}
static inline void surface_fill_rectangle(uint16_t surface, int16_t x, int16_t y, int16_t width, int16_t height,
                                          uint8_t colour)
{
    AX = U16(x);
    DX = U16(y);
    BX = U16(width);
    call_far_function_popping(fill_rectangle, 6, colour, U16(height), SURFACE_WORDS(surface));
}
static inline void surface_outline(uint16_t surface, int16_t left, int16_t top, int16_t right, int16_t bottom,
                                   uint8_t colour)
{
    AX = U16(left);
    DX = U16(top);
    BX = U16(right);
    call_far_function_popping(draw_rectangle_outline, 6, colour, U16(bottom), SURFACE_WORDS(surface));
}

#endif
