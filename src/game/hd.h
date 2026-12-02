/* The HD layer (docs/HD.md): a full-colour picture at N times the game's resolution, drawn alongside
 * the 8-bit one, which stays the authority.
 *
 * Every byte of memory the game draws pixels into (the emulated memory, the resizable screen's host
 * surfaces) has a *shadow*: the colour number the HD layer believes is there, and either nothing
 * more (a "plain" pixel: shown as that colour, scaled up) or an N x N block of HD pixels (a "rich"
 * pixel). An HD pixel is a premultiplied colour over a colour number: shown as
 *     colour * fade + palette[number] * (1 - alpha),
 * so art that covers its pixel is full colour, and what shows through it (and every plain pixel)
 * still follows the palette (cycling, the pictures' palettes, fades).
 *
 * The drawing primitives (draw.c and the others) keep the shadows: what they write in 8 bits they
 * mark plain, what they copy they copy with its shadow, and the sprites, pictures and pointer that
 * have HD art (assets/hd, custom/hd: hd_art.c) leave rich blocks. When a frame is presented, each of
 * its pixels whose real colour number is not the believed one was written by code the HD layer does
 * not know: it falls back to the plain pixel (counted, RECOL_HD_DEBUG says where), so the HD layer
 * never shows what the game did not draw.
 *
 * RECOL_HD=0 (off: the output is today's exactly), 2, 3, 4 (the default), 6 or 8. */
#ifndef RECOL_HD_H
#define RECOL_HD_H

#include <stddef.h>
#include <stdint.h>

extern int hd_n;                /* N, 0 when off */

void hd_init(void);

/* Host memory that holds pixels (the resizable screen's surfaces): shadowed from now on (a new
 * registration of the same start replaces the old). */
void hd_register(uint8_t *data, size_t size);
void hd_unregister(uint8_t *data);

/* ---- the primitives' side ---- */

/* `n` bytes from p were just written with colour numbers: plain pixels of what they now hold. */
void hd_plain_run(uint8_t *p, size_t n);
static inline void hd_plain(uint8_t *p, size_t n)
{
    if (hd_n)
        hd_plain_run(p, n);
}
/* `n` bytes copied from `from` to `to` (as memmove): their shadows copied with them. */
void hd_copy_run(uint8_t *to, const uint8_t *from, size_t n);
static inline void hd_copy(uint8_t *to, const uint8_t *from, size_t n)
{
    if (hd_n)
        hd_copy_run(to, from, n);
}
/* A rectangle (rows `stride` bytes apart) copied: as hd_copy for each row. */
void hd_copy_rect(uint8_t *to, int32_t to_stride, const uint8_t *from, int32_t from_stride, int width, int height);

/* A surface's rows saved to a temporary file (files.c: the screen under a dialog) and read back:
 * row `row` of `rows`, n bytes at p, of the slot: their shadows kept and given back. */
void hd_stash(int slot, int row, int rows, const uint8_t *p, int n);
void hd_unstash(int slot, int row, uint8_t *p, int n);

/* Pixels whose colour was changed from `from` to `to` in place (surface_replace_color): a rich
 * one is tinted by the change of its colour. */
void hd_recolour(uint8_t *p, uint8_t from, uint8_t to);

/* After p's shadow is what is under it: `top` (a pixel of a picture drawn over a background of
 * colour `see_through`, the pointer's image) put over it: see-through where top is that colour. */
void hd_overlay(uint8_t *p, const uint8_t *top, uint8_t see_through);

/* HD art: (w * N) x (h * N) premultiplied colours (0xAARRGGBB) for a w x h picture or sprite. */
typedef struct {
    int w, h;
    uint32_t *px;
} HdArt;

/* The art's pixel (x, y) (in its w x h) put over the 8-bit pixel p, just drawn (or left as it was
 * where the 8-bit art is transparent): `mirrored` flips it, `behind` puts it only where the pixel
 * believed there was colour 0 (sprite_draw_behind), `silhouette` >= 0 draws its shape in that
 * colour. The pixel's believed colour becomes what p holds. */
void hd_art_pixel(uint8_t *p, const HdArt *art, int x, int y, int behind, int silhouette);

/* A sprite set loaded at the linear address (its name, e.g. "PHYS0.SS"), and the art of its sprite
 * `index` as the drawing calls number them (from 1: its art is nnn.png, nnn = index - 1; w x h as
 * drawn at full size; NULL: none). `scaled` gives it at another size (the scaled
 * sprites), made once and kept. */
void hd_sheet_loaded(uint32_t sheet, const char *name);
const HdArt *hd_sprite_art(uint32_t sheet, uint16_t index, int w, int h);
const HdArt *hd_art_scaled(const HdArt *art, int w, int h);
/* A picture (NAME.PIK, the name without its extension) read into the w x h pixels at p (rows
 * contiguous): its pixels plain, then its HD art over them if it has some. */
void hd_picture_loaded(const char *name, uint8_t *p, int w, int h);

/* The zoomed map's reductions: the pixel p shows the full-size pixels (x0..x1) x (y0..y1) (end
 * exclusive) of a surface whose pixel (x, y) is from + y * stride + x: its HD block resampled from
 * theirs (`pick` is the 8-bit one shown, whose colour number it keeps). */
void hd_reduce_pixel(uint8_t *p, const uint8_t *from, int32_t stride, int x0, int y0, int x1, int y1, const uint8_t *pick);

/* The same for a sprite drawn at full size twice, on colour 0 (on_black) and on colour 255
 * (on_white): what it did not draw is see-through; `drawn` whether p was set from it. */
void hd_reduce_sprite_pixel(uint8_t *p, const uint8_t *on_black, const uint8_t *on_white, int32_t stride, int x0,
                            int y0, int x1, int y1, int drawn);

/* ---- presenting (src/dos/bios.c) ---- */

/* The frame shown: `pixels` (width x height, rows `stride` apart: the VGA's memory or the map mode's
 * display) composed at N x into the HD frame, with the pointer's 16 x 16 image (`pointer`: NULL
 * none; colour 0xff transparent) at px, py over it; then given to the platform. `dac` the VGA's
 * 6-bit palette. Returns 0 when off. */
int hd_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
               int py, const uint8_t dac[768]);
/* Where the game drew its pointer into the 320 x 200 picture and the save-under it keeps (as
 * plat_set_pointer_cover; under NULL: none): hd_present composes the save-under's HD pixels too,
 * for the platform to show the frame without the pointer (plat_set_hd_pointer_cover). */
void hd_pointer_cover(int x, int y, int w, int h, const uint8_t *under, int stride);
void hd_report(void);       /* at exit: the counts (RECOL_HD_DEBUG, RECOL_HD_CHECK) */

#endif
