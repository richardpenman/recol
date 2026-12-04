/* The renderer interface (docs/RENDERER.md): every pixel the game's drawing primitives put on a
 * surface goes through one of these calls.
 *
 * A target is a surface record (game.h's Surface: the screen, the background, a save-under, the
 * pointer's image, a sprite buffer, a host surface of the resizable screen...). The calls take the
 * places and sizes as the primitives have them once their own argument handling is done (the
 * clipping that decides their results, the placement of a scaled sprite or tile): what is left is
 * the drawing itself.
 *
 * The implementations (render_core.c holds the drawing they share):
 *  - `renderer_vga` (render_vga.c): the 8-bit colour numbers written into the emulated memory (or a
 *    host surface) exactly as the original's routines write them, with their 16-bit addressing and
 *    its quirks. It is the reference the call-by-call checks compare with the original; only the
 *    builds that run the original's code have it (RECOL_RENDER_8BIT, below);
 *  - `renderer_hd` (render_hd.c): the HD renderer, its colour numbers and full-colour blocks in
 *    host memory of its own (hd.h), nothing written into the emulated memory's surfaces;
 *  - `renderer_tee` (render_tee.c): each call to both, the HD renderer's frames checked against
 *    the 8-bit renderer's as they are presented (the test builds' HD).
 * render_select (draw.c) chooses one at the start: docs/RENDERER.md, section 4.
 *
 * The primitives' calling conventions (the registers and results the original leaves, the
 * arguments changed in the call's frame) stay in draw.c: they are the game's side, not the
 * renderer's. */
#ifndef RECOL_RENDERER_H
#define RECOL_RENDERER_H

#include <stddef.h>

#include "game.h"
#include "lift.h"
#include "render_display.h"

/* A sprite of a sprite set (.SS) as drawn. */
typedef struct {
    FarPointer sheet;           /* the sprite set in memory */
    uint16_t index;             /* its sprite (from 1); the top bit mirrors it (left to right) */
    int16_t x, y;               /* the top left of the sprite as drawn (scaled: of its scaled size) */
    int scaled;                 /* 0: full size; else reduced to `scale` percent (sprite_scale_keep) */
    int16_t scale;
    int silhouette;             /* -1, or the one colour of all its opaque pixels */
    int behind;                 /* only over pixels of colour 0 */
} RenderSprite;

typedef struct Renderer {
    const char *name;
    /* The rectangle in the colour (already clipped to the surface). */
    void (*fill)(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour);
    /* A width x height rectangle from one surface to another (or the same: overlapping moves),
     * unclipped on the emulated surfaces (as the original), clipped to both on host ones. */
    void (*copy)(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x,
                 int16_t from_y, uint16_t width, uint16_t height);
    /* A pixel at the original's address (y * width + x, unclipped; a host surface's clipped). */
    void (*set_pixel)(const Surface *to, int16_t x, int16_t y, uint8_t colour);
    /* A pixel inside the surface, or nothing. */
    void (*put_pixel)(const Surface *to, int16_t x, int16_t y, uint8_t colour);
    /* The colour number at the original's address (a host surface's: 0 outside it). Only the map
     * generator reads pixels back, from the map's layers (data, not pictures: RENDERER.md). */
    uint8_t (*get_pixel)(const Surface *from, int16_t x, int16_t y);
    /* Lines from the first to the last pixel, already clipped to the surface (ends backwards on an
     * emulated surface draw the original's long run). */
    void (*horizontal_line)(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour);
    void (*vertical_line)(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour);
    /* A sprite, clipped to the surface. */
    void (*sprite)(const Surface *to, const RenderSprite *sprite);
    /* A terrain tile (TERRAIN.SS's 16 x 16 tiles, `tile` the tile's number in the sheet) with its top
     * left at (x, y): full size, or at zoom `zoom` (16 >> zoom pixels, the middle of each square of
     * pixels), only over colour 0 with `behind`. Unclipped on emulated surfaces, as the original. */
    void (*terrain_tile)(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                         uint8_t zoom, int behind);
    /* A character of a font (.FF) with its top left at (x, y), from its row `skipped_rows`, `rows`
     * rows; its pixel values 0 to 3 in `colours` (0xff: transparent). */
    void (*glyph)(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y,
                  uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4]);
    /* A sprite set (its file's name, e.g. "PHYS0.SS") loaded at `sheet`: what the sprite calls
     * will name by that address. */
    void (*sprite_set_loaded)(FarPointer sheet, const char *name);
    /* A rectangle of the surface shown on the display (the VGA's 320 x 200, or the map mode's). */
    void (*show)(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                 uint16_t height);

    /* In the rectangle (x, y, `width` x `rows`: 0 is 65536 pixels a row, the offsets kept within
     * the segment along a row and below 0x8000 from row to row, as surface_replace_color's), the
     * pixels of colour `from` made `to`. Returns the last pixel compared (what the original leaves
     * in BL), or -1 when there were no rows. */
    int (*recolour)(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows, uint8_t from,
                    uint8_t to);
    /* A pixel copied from one surface to another at offsets in their pixels (16-bit, wrapping in
     * the segment, as the dissolve's). */
    void (*copy_pixel)(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset);
    /* A width x height rectangle from the top left of one surface to the top left of another, the
     * offsets of each row wrapping in its segment (the mouse pointer's vga_copy_rows: between the
     * VGA's memory, its save-under past the screen and screen_show's source). */
    void (*copy_rows)(const Surface *to, const Surface *from, uint16_t width, uint16_t height);
    /* The mouse pointer's 16 x 16 image (colour 0xff: see-through) composed over what is under it
     * into `composed` (all three 16 x 16 surfaces). Returns the last pixel composed (the original's
     * AL). */
    uint8_t (*pointer_compose)(const Surface *composed, const Surface *under, const Surface *image);
    /* Where the game drew its pointer on the VGA's 320 x 200 picture (w x h from x, y) and the
     * save-under it keeps (`under`: its first pixel, rows 16 apart; NULL: no pointer drawn). */
    void (*pointer_cover)(int x, int y, int w, int h, const Surface *under);
    /* A picture's pixels read into the rectangle of the surface: `read` (the file's reader) is
     * given where to put them (the rows contiguous); then the HD renderer's art for NAME.PIK (`name`
     * without its extension) is put over them. Returns what `read` returned (0: not read). */
    int (*picture_read)(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, const char *name,
                        int (*read)(FarPointer to, void *context), void *context);
    /* The pixels of a full-size picture of the map mode (a host surface) reduced to one pixel of a
     * surface: (x, y) of `to` (inside it, else nothing) shows the pixel (pick_x, pick_y) of `from`,
     * standing for its pixels x0..x1, y0..y1 (end exclusive; the HD renderer resamples their art). */
    void (*reduce_pixel)(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y,
                         int x0, int y0, int x1, int y1);
    /* The same for a sprite drawn at full size twice, on colour 0 (`on_black`) and on colour 255
     * (`on_white`, as large): drawn where both agree at the picked pixel, see-through elsewhere. */
    void (*reduce_sprite_pixel)(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1);
    /* A row of a rectangle kept under a dialog in a temporary file (files.c): row `row` of `rows`,
     * `bytes` pixels from (x, y) of the surface, written to the slot's file; and read back into the
     * surface. (The 8-bit renderer's pixels go to the file as they are, by the file's code: the
     * HD renderer keeps its own meanwhile.) */
    void (*area_row_saved)(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows, int bytes);
    void (*area_row_restored)(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes);
    /* Host memory that is a render target from now on (the map mode's surfaces, the zoom's full-size
     * pictures, scratch tiles), or no more. */
    void (*host_target)(uint8_t *pixels, size_t size);
    void (*host_target_gone)(uint8_t *pixels);
    /* A surface of the emulated memory allocated (surface_allocate*: what it holds is what was in
     * its memory), and freed (surface_free: what it held is gone). */
    void (*target_created)(const Surface *target);
    void (*target_freed)(const Surface *target);
    /* The renderer's colour numbers for pixels the game addresses in its memory (the VGA's picture
     * and the pointer's save-under at A000, the pointer's image, the map mode's display: a host
     * target): the memory itself for the 8-bit renderer, the HD renderer's plane of it (the
     * memory itself when it is no render target). For presenting the picture as 8 bits, the
     * screenshots, the frames' hashes (src/dos). */
    const uint8_t *(*pixels_of)(const uint8_t *memory);
    /* `count` pixels written straight to the VGA's picture from (x, y) (the cinematics' frames). */
    void (*display_write)(int x, int y, const uint8_t *pixels, int count);
    /* The video mode set: the display's memory cleared (the 320 x 200 picture and the pointer's
     * save-under after it, A000:0000-FBFF; the palette kept past them is memory, not the
     * renderer's). */
    void (*display_cleared)(void);
    /* The DAC (the palette): its write index set, a byte written (red, green, blue, 6 bits each,
     * the index moving on after each colour), its read index set and a byte read; a whole palette
     * of 768 bytes put at once (the cinematics'). */
    void (*palette_write_index)(uint8_t first);
    void (*palette_write)(uint8_t value);
    void (*palette_read_index)(uint8_t first);
    uint8_t (*palette_read)(void);
    void (*palette_load)(const uint8_t palette[768]);
    /* Started (before anything is drawn), and the frame presented: `pixels` (width x height, rows
     * `stride` apart: the VGA's memory or the map mode's display) with the pointer's 16 x 16 image
     * (NULL: none) at px, py over it, `dac` the palette. Returns 0 when the renderer has nothing to
     * present that way (the platform shows the 8-bit picture: pixels_of's). */
    void (*init)(void);
    int (*presents)(void);      /* whether present does (else the platform shows the 8-bit picture, pixels_of's) */
    int (*present)(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                   int py, const uint8_t dac[768]);
} Renderer;

/* The 8-bit renderer is in the builds that run the original's code (build/recol,
 * build/recol-independent: their checks compare its pixels with the original's); the standalone
 * builds have the HD renderer alone, unless built with -DRECOL_RENDER_8BIT (make ... RENDER_8BIT=1:
 * RECOL_RENDERER=vga or tee then, for debugging). */
#if !defined(RECOL_STANDALONE) && !defined(RECOL_RENDER_8BIT)
#define RECOL_RENDER_8BIT 1
#endif

#ifdef RECOL_RENDER_8BIT
extern const Renderer renderer_vga, renderer_tee;
#endif
extern const Renderer renderer_hd;
extern const Renderer *renderer;
/* The renderer chosen (render_init: before anything is drawn). */
void render_select(void);

/* ---- the sprites' geometry (the .SS format: docs/FORMATS.md), the game's side of drawing them ---- */

typedef struct {
    FarPointer rows;            /* the row data */
    int16_t width, height;
} SpriteFrame;

/* A row's bytes: its first says how it is coded (SPRITE_PAIRS: count and colour pairs; else each
 * byte a pixel, SPRITE_RUN followed by a count and a colour), SPRITE_END_OF_ROW ends it. */
enum { SPRITE_END_OF_ROW = 0xff, SPRITE_RUN = 0xfe, SPRITE_PAIRS = 0xfd, SPRITE_TRANSPARENT = 0xfd };

/* The frame of a sprite (its index's top bit, mirrored, left to the caller). */
SpriteFrame sprite_frame(FarPointer sheet, uint16_t index);

/* The pixels sprite `index` (its top bit: mirrored) draws with its top left at (0, 0) on a width x
 * height surface of colour 0xff, as the drawers decode and clip it, into `pixels` (width x height
 * bytes): data, read from the sprite set, not drawn (the mouse pointer's hot spot). */
void sprite_unpack(FarPointer sheet, uint16_t index, int16_t width, int16_t height, uint8_t *pixels);

/* A sprite reduced to `scale` percent (at most 100): which source columns and rows are drawn
 * (keep[i] 0xff, from the error carried from one to the next; `keep` SPRITE_KEEP_SIZE bytes), and
 * the size drawn. */
enum { SPRITE_KEEP_SIZE = 0x400 };     /* (sprite_draw_scaled's table: larger than any sprite) */
void sprite_scale_keep(SpriteFrame frame, int16_t scale, uint8_t *keep, int16_t *width, int16_t *height);

/* ---- the calls ---- */

static inline void render_fill(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    renderer->fill(to, x, y, width, height, colour);
}
static inline void render_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x,
                               int16_t from_y, uint16_t width, uint16_t height)
{
    renderer->copy(to, to_x, to_y, from, from_x, from_y, width, height);
}
static inline void render_set_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    renderer->set_pixel(to, x, y, colour);
}
static inline void render_put_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    renderer->put_pixel(to, x, y, colour);
}
static inline uint8_t render_get_pixel(const Surface *from, int16_t x, int16_t y)
{
    return renderer->get_pixel(from, x, y);
}
static inline void render_horizontal_line(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    renderer->horizontal_line(to, left, right, y, colour);
}
static inline void render_vertical_line(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    renderer->vertical_line(to, x, top, bottom, colour);
}
static inline void render_sprite(const Surface *to, const RenderSprite *sprite) { renderer->sprite(to, sprite); }
static inline void render_terrain_tile(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y,
                                       int scaled, uint8_t zoom, int behind)
{
    renderer->terrain_tile(to, sheet, tile, x, y, scaled, zoom, behind);
}
static inline void render_glyph(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y,
                                uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4])
{
    renderer->glyph(to, font, character, x, y, skipped_rows, rows, colours);
}
static inline void render_sprite_set_loaded(FarPointer sheet, const char *name)
{
    renderer->sprite_set_loaded(sheet, name);
}
static inline void render_show(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y,
                               uint16_t width, uint16_t height)
{
    renderer->show(from, x, y, to_x, to_y, width, height);
}

static inline int render_recolour(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows,
                                  uint8_t from, uint8_t to)
{
    return renderer->recolour(target, x, y, width, rows, from, to);
}
static inline void render_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset)
{
    renderer->copy_pixel(to, to_offset, from, from_offset);
}
static inline void render_copy_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height)
{
    renderer->copy_rows(to, from, width, height);
}
static inline uint8_t render_pointer_compose(const Surface *composed, const Surface *under, const Surface *image)
{
    return renderer->pointer_compose(composed, under, image);
}
static inline void render_pointer_cover(int x, int y, int w, int h, const Surface *under)
{
    renderer->pointer_cover(x, y, w, h, under);
}
static inline int render_picture_read(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height,
                                      const char *name, int (*read)(FarPointer to, void *context), void *context)
{
    return renderer->picture_read(to, x, y, width, height, name, read, context);
}
static inline void render_reduce_pixel(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x,
                                       int pick_y, int x0, int y0, int x1, int y1)
{
    renderer->reduce_pixel(to, x, y, from, pick_x, pick_y, x0, y0, x1, y1);
}
static inline void render_reduce_sprite_pixel(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                              const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1,
                                              int y1)
{
    renderer->reduce_sprite_pixel(to, x, y, on_black, on_white, pick_x, pick_y, x0, y0, x1, y1);
}
static inline void render_area_row_saved(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows,
                                         int bytes)
{
    renderer->area_row_saved(from, x, y, slot, row, rows, bytes);
}
static inline void render_area_row_restored(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes)
{
    renderer->area_row_restored(to, x, y, slot, row, bytes);
}
static inline void render_host_target(uint8_t *pixels, size_t size) { renderer->host_target(pixels, size); }
static inline void render_host_target_gone(uint8_t *pixels) { renderer->host_target_gone(pixels); }
static inline void render_target_created(const Surface *target) { renderer->target_created(target); }
static inline void render_target_freed(const Surface *target) { renderer->target_freed(target); }
static inline void render_palette_write_index(uint8_t first) { renderer->palette_write_index(first); }
static inline void render_palette_write(uint8_t value) { renderer->palette_write(value); }
static inline void render_palette_read_index(uint8_t first) { renderer->palette_read_index(first); }
static inline uint8_t render_palette_read(void) { return renderer->palette_read(); }

#endif
