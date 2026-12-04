/* The drawing shared by the renderers (render_core.c): colour numbers written as the original's
 * routines write them, into the memory the renderer in use draws in (`core_memory`: the emulated
 * memory itself for the 8-bit renderer, render_vga.c; the HD renderer's plane of it, render_hd.c,
 * which also keeps its HD blocks as it goes, `core_hd`). The host surfaces' records name the
 * memory to draw in (the HD renderer gives its planes' in their place).
 *
 * Each renderer sets core_memory and core_hd before calling these (render_use_*). */
#ifndef RECOL_RENDER_CORE_H
#define RECOL_RENDER_CORE_H

#include "renderer.h"

extern uint8_t *core_memory;    /* where the emulated memory's surfaces' pixels are drawn */
extern int core_hd;             /* the HD renderer's blocks kept (hd.h) */

void core_fill(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour);
void core_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x, int16_t from_y,
               uint16_t width, uint16_t height);
void core_set_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour);
void core_put_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour);
uint8_t core_get_pixel(const Surface *from, int16_t x, int16_t y);
void core_horizontal_line(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour);
void core_vertical_line(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour);
void core_sprite(const Surface *to, const RenderSprite *sprite);
void core_terrain_tile(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                       uint8_t zoom, int behind);
void core_glyph(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y, uint16_t skipped_rows,
                uint8_t rows, const uint8_t colours[4]);
void core_show(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
               uint16_t height);
int core_recolour(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows, uint8_t from,
                  uint8_t to);
void core_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset);
void core_copy_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height);
uint8_t core_pointer_compose(const Surface *composed, const Surface *under, const Surface *image);
void core_reduce_pixel(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y, int x0,
                       int y0, int x1, int y1);
void core_reduce_sprite_pixel(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                              const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1);
void core_display_write(int x, int y, const uint8_t *pixels, int count);
void core_display_cleared(void);
/* The pixel at the original's address of (x, y) of an emulated surface (in core_memory), and the
 * pixels of a surface (its first, either kind). */
uint8_t *core_address(const Surface *surface, int16_t x, int16_t y);
uint8_t *core_first_pixel(const Surface *surface);

/* The DAC's ports (the emulated machine's palette: the same for every renderer). */
void core_palette_write_index(uint8_t first);
void core_palette_write(uint8_t value);
void core_palette_read_index(uint8_t first);
uint8_t core_palette_read(void);
void core_palette_load(const uint8_t palette[768]);

enum { CORE_VGA_MEMORY = 0xa0000, CORE_VGA_WIDTH = 320 };

#endif
