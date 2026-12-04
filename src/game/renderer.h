/* The renderer interface (docs/RENDERER.md): every pixel the game's drawing primitives put on a
 * surface goes through one of these calls.
 *
 * A target is a surface record (game.h's Surface: the screen, the background, a save-under, the
 * pointer's image, a sprite buffer, a host surface of the resizable screen...). The calls take the
 * places and sizes as the primitives have them once their own argument handling is done (the
 * clipping that decides their results, the placement of a scaled sprite or tile): what is left is
 * the drawing itself.
 *
 * One implementation so far, `renderer_vga` (render_vga.c): the 8-bit colour numbers written into
 * the emulated memory (or a host surface) exactly as the original's routines write them, with
 * their 16-bit addressing and its quirks, and the HD layer (hd.h) keeping its shadows beside them.
 * It is the reference the call-by-call checks compare with the original.
 *
 * The primitives' calling conventions (the registers and results the original leaves, the
 * arguments changed in the call's frame) stay in draw.c: they are the game's side, not the
 * renderer's. */
#ifndef RECOL_RENDERER_H
#define RECOL_RENDERER_H

#include "game.h"
#include "lift.h"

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
    /* A picture (NAME.PIK; `name` without its extension) has been read into the rectangle of the
     * surface (the file's reader writes the colour numbers there): the 8-bit renderer has nothing
     * to draw, the HD layer puts the picture's art over them. */
    void (*picture)(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, const char *name);
    /* A sprite set (its file's name, e.g. "PHYS0.SS") loaded at `sheet`: what the sprite calls
     * will name by that address. */
    void (*sprite_set_loaded)(FarPointer sheet, const char *name);
    /* A rectangle of the surface shown on the display (the VGA's 320 x 200, or the map mode's). */
    void (*show)(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                 uint16_t height);
} Renderer;

extern const Renderer renderer_vga;
extern const Renderer *renderer;

/* ---- the sprites' geometry (the .SS format: docs/FORMATS.md), the game's side of drawing them ---- */

typedef struct {
    FarPointer rows;            /* the row data */
    int16_t width, height;
} SpriteFrame;

/* The frame of a sprite (its index's top bit, mirrored, left to the caller). */
SpriteFrame sprite_frame(FarPointer sheet, uint16_t index);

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
static inline void render_picture(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height,
                                  const char *name)
{
    renderer->picture(to, x, y, width, height, name);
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

#endif
