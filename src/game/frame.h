/* Helpers for the replacements of the map's overlays (19, 20, 21): the original's stack frame,
 * the calls with their arguments in registers, the surfaces over the map's layers.
 *
 * The replacements open a frame of the original's size on the emulated stack (enter size, 0 and
 * the registers it saves), so that the callees' frames are where the original's calls put them.
 * The locals the original passes by address, or may read before setting them, stay in it (named
 * by their offsets below BP); the others are C variables. */
#ifndef RECOL_FRAME_H
#define RECOL_FRAME_H

#include "helpers.h"

static inline int8_t local_signed_byte(uint16_t offset) { return (int8_t)RB(SS, local_address(offset)); }
static inline int16_t near_int(int n) { return (int16_t)RW(SS, (uint16_t)(BP + 4 + 2 * n)); }

static inline void show_voyage(void) { CALLF0(voyage_step); }
static inline int inner_tile(int16_t x, int16_t y) { return CALLF(map_is_inner_tile, U16(x), U16(y)) != 0; }
static inline int16_t terrain_type_at(int16_t x, int16_t y) { return (int16_t)CALLF(map_terrain_type, U16(x), U16(y)); }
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
