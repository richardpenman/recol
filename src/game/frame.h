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

static inline void show_voyage(void) { c_voyage_step(); }
static inline int inner_tile(int16_t x, int16_t y) { return c_map_is_inner_tile(x, y) != 0; }
static inline int16_t terrain_type_at(int16_t x, int16_t y) { return (int16_t)c_map_terrain_type(x, y); }
static inline uint8_t flags_at(int16_t x, int16_t y) { return (uint8_t)c_map_flags(x, y); }

/* The surface records over the map's layers (8 bytes, passed by value: 4 words). */
#define SURFACE_WORDS(record) data_word(record), data_word((uint16_t)((record) + 2)), \
    data_word((uint16_t)((record) + 4)), data_word((uint16_t)((record) + 6))
static inline uint8_t surface_pixel(uint16_t surface, int16_t x, int16_t y)
{
    return c_surface_get_pixel(x, y, surface_record(DS, surface));
}
static inline void surface_put(uint16_t surface, int16_t x, int16_t y, uint16_t colour)
{
    c_surface_set_pixel(x, y, colour, surface_record(DS, surface));
}
static inline void surface_clear(uint16_t surface, uint8_t colour)
{
    c_surface_fill(colour, surface_record(DS, surface));
}
static inline void surface_fill_rectangle(uint16_t surface, int16_t x, int16_t y, int16_t width, int16_t height,
                                          uint8_t colour)
{
    c_fill_rectangle(x, y, width, colour, height, surface_record(DS, surface));
}
static inline void surface_outline(uint16_t surface, int16_t left, int16_t top, int16_t right, int16_t bottom,
                                   uint8_t colour)
{
    c_draw_rectangle_outline(left, top, right, colour, bottom, surface_record(DS, surface));
}

/* The map's layers (terrain, flags, occupation, and the map generator's scratch layer over the
 * visibility layer: map_layers.c) are data, not pictures, though the original reaches them through
 * surface records and the drawing primitives (docs/RENDERER.md). The builds that check against the
 * original call the primitives as its calls did (each call checked); the standalone build reads
 * and writes them as byte grids (map_layers.c), never through the renderer. Both give the same
 * bytes: the primitives' arithmetic (16-bit offsets, the clipping, the vertical line's forgotten
 * offset) is the grids'. */
#ifdef RECOL_STANDALONE
uint8_t map_layer_get(uint16_t surface, int16_t x, int16_t y);
void map_layer_set(uint16_t surface, int16_t x, int16_t y, uint8_t value);
void map_layer_fill(uint16_t surface, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t value);
void map_layer_outline(uint16_t surface, int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t value);
static inline uint8_t layer_pixel(uint16_t surface, int16_t x, int16_t y) { return map_layer_get(surface, x, y); }
static inline void layer_put(uint16_t surface, int16_t x, int16_t y, uint16_t value)
{
    map_layer_set(surface, x, y, (uint8_t)value);
}
static inline void layer_clear(uint16_t surface, uint8_t value)
{
    map_layer_fill(surface, 0, 0, (int16_t)data_word((uint16_t)(surface + 2)), (int16_t)data_word(surface), value);
}
static inline void layer_fill_rectangle(uint16_t surface, int16_t x, int16_t y, int16_t width, int16_t height,
                                        uint8_t value)
{
    map_layer_fill(surface, x, y, width, height, value);
}
static inline void layer_outline(uint16_t surface, int16_t left, int16_t top, int16_t right, int16_t bottom,
                                 uint8_t value)
{
    map_layer_outline(surface, left, top, right, bottom, value);
}
#else
#define layer_pixel surface_pixel
#define layer_put surface_put
#define layer_clear surface_clear
#define layer_fill_rectangle surface_fill_rectangle
#define layer_outline surface_outline
#endif

#endif
