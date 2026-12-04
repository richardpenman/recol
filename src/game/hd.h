/* The HD renderer's pixels (docs/HD.md, docs/RENDERER.md): a full-colour picture at N times the
 * game's resolution.
 *
 * The HD renderer (render_hd.c) draws every call of the renderer interface into pixels of its own,
 * in host memory, never into the emulated memory: for every render target (the emulated memory's
 * surfaces, addressed as the original addresses them, and the host surfaces of the resizable
 * screen) a *plane* of colour numbers, one per game pixel, drawn exactly as the 8-bit renderer
 * draws the emulated memory (render_core.c), and an N x N block of HD pixels where art was drawn
 * (a "rich" pixel; the others are "plain": shown as their colour enlarged). An HD pixel is a
 * premultiplied colour over a colour number: shown as
 *     colour * fade + palette[number] * (1 - alpha),
 * so art that covers its pixel is full colour, and what shows through it (and every plain pixel)
 * still follows the palette (cycling, the pictures' palettes, fades).
 *
 * The hooks below are called by render_core.c as it draws into a plane (their pointers are into
 * the planes): what it writes in colour numbers they mark plain, what it copies they copy the
 * blocks of, and the sprites, pictures and pointer that have HD art (assets/hd, custom/hd:
 * hd_art.c) leave rich blocks.
 *
 * N: RECOL_HD (2, 3, 4: the default, 6 or 8); 1 is the HD renderer at the game's resolution (no
 * art: the 8-bit picture exactly, RECOL_HD=0 in a normal build). */
#ifndef RECOL_HD_H
#define RECOL_HD_H

#include <stddef.h>
#include <stdint.h>

extern int hd_n;                /* N, 0 when the HD renderer is not in use */
extern uint8_t *hd_memory;      /* the plane of the emulated memory (as large as it: MEM_SIZE + 64K) */

/* RECOL_HD's N (0, 2, 3, 4, 6, 8; 4 when not set, 0 then with RECOL_VERIFY). */
int hd_wanted(void);
/* Started at N (1 to 8): the emulated memory's plane made (a copy of the memory as it is). */
void hd_init(int n);

/* Host memory that is a render target (the resizable screen's surfaces...): a plane of its own from
 * now on, a copy of what it holds (a new registration of the same start replaces the old); and no
 * more. */
void hd_register(uint8_t *data, size_t size);
void hd_unregister(uint8_t *data);
/* The plane's byte standing for a byte of the game's memory (the emulated memory, a registered host
 * target), or NULL. */
uint8_t *hd_plane_of(const uint8_t *memory);
/* A target freed (surface_free): the blocks of the n pixels of the plane from p dropped (their
 * memory given back where a page of them has none left). */
void hd_forget(uint8_t *p, size_t n);

/* ---- the hooks (pointers into the planes) ---- */

/* `n` pixels from p were just written with colour numbers: plain. */
void hd_plain_run(uint8_t *p, size_t n);
/* `n` pixels copied from `from` to `to` (as memmove): their blocks copied with them (the colour
 * numbers are the caller's to copy). */
void hd_copy_run(uint8_t *to, const uint8_t *from, size_t n);

/* A surface's rows saved to a temporary file (files.c: the screen under a dialog) and read back:
 * row `row` of `rows`, n pixels at p, of the slot: kept with their blocks, and given back. */
void hd_stash(int slot, int row, int rows, const uint8_t *p, int n);
void hd_unstash(int slot, int row, uint8_t *p, int n);

/* A pixel whose colour was changed from `from` to `to` in place (surface_replace_color): a rich
 * one is tinted by the change of its colour. */
void hd_recolour(uint8_t *p, uint8_t from, uint8_t to);

/* After p's block is what is under it: `top` (a pixel of a picture drawn over a background of
 * colour `see_through`, the pointer's image) put over it: see-through where top is that colour. */
void hd_overlay(uint8_t *p, const uint8_t *top, uint8_t see_through);

/* HD art: (w * N) x (h * N) premultiplied colours (0xAARRGGBB) for a w x h picture or sprite. */
typedef struct {
    int w, h;
    uint32_t *px;
} HdArt;

/* The art's pixel (x, y) (in its w x h) put over the pixel p, which held `old` before the 8-bit
 * sprite was drawn and holds its pixel now (or `old` where it is transparent): `behind` puts it only
 * where `old` was colour 0 (sprite_draw_behind), `silhouette` >= 0 draws its shape in that colour. */
void hd_art_pixel(uint8_t *p, uint8_t old, const HdArt *art, int x, int y, int behind, int silhouette);

/* A sprite set loaded at the linear address (its name, e.g. "PHYS0.SS"), and the art of its sprite
 * `index` as the drawing calls number them (from 1: its art is nnn.png, nnn = index - 1; w x h as
 * drawn at full size; NULL: none, and always at N = 1). `scaled` gives it at another size (the scaled
 * sprites), made once and kept. */
void hd_sheet_loaded(uint32_t sheet, const char *name);
const HdArt *hd_sprite_art(uint32_t sheet, uint16_t index, int w, int h);
const HdArt *hd_art_scaled(const HdArt *art, int w, int h);
/* A picture (NAME.PIK, the name without its extension) read into the w x h pixels at p (rows
 * contiguous): its pixels plain, then its HD art over them if it has some. */
void hd_picture_loaded(const char *name, uint8_t *p, int w, int h);

/* The zoomed map's reductions: the pixel p shows the full-size pixels (x0..x1) x (y0..y1) (end
 * exclusive) of a surface whose pixel (x, y) is from + y * stride + x: its HD block resampled from
 * theirs (`pick` is the one shown, whose colour number it has). */
void hd_reduce_pixel(uint8_t *p, const uint8_t *from, int32_t stride, int x0, int y0, int x1, int y1, const uint8_t *pick);

/* The same for a sprite drawn at full size twice, on colour 0 (on_black) and on colour 255
 * (on_white): what it did not draw is see-through; `drawn` whether p was set from it. */
void hd_reduce_sprite_pixel(uint8_t *p, const uint8_t *on_black, const uint8_t *on_white, int32_t stride, int x0,
                            int y0, int x1, int y1, int drawn);

/* ---- presenting ---- */

/* The frame shown: `pixels` (a plane's: width x height, rows `stride` apart: the VGA's picture or
 * the map mode's display) composed at N x into the HD frame, with the pointer's 16 x 16 image (a
 * plane's, `pointer`: NULL none; colour 0xff transparent) at px, py over it; then given to the
 * platform. `dac` the VGA's 6-bit palette. Returns 0 when it is not shown that way (N < 2). */
int hd_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
               int py, const uint8_t dac[768]);
/* The last frame presented: the HD pixels (width * N x height * N), the colour numbers they stand
 * for (width x height) and the palette's colours (0xAARRGGBB): the tee's check (render_tee.c). */
void hd_last_frame(const uint32_t **rgba, const uint8_t **indexed, int *width, int *height, const uint32_t **palette);
/* Where the game drew its pointer into the 320 x 200 picture and the save-under it keeps (a plane's;
 * as plat_set_pointer_cover; under NULL: none): hd_present composes the save-under's HD pixels too,
 * for the platform to show the frame without the pointer (plat_set_hd_pointer_cover). */
void hd_pointer_cover(int x, int y, int w, int h, const uint8_t *under, int stride);
/* The pointer's 16 x 16 image (a plane's colour numbers, 0xff transparent, `image`) in full colour
 * for the system's pointer (src/game/system_pointer.c): (16 N) x (16 N) colours 0xAARRGGBB with
 * straight alpha (0: transparent) into `out`, its art where it has some; `dac` the VGA's 6-bit
 * palette. Returns N, or 0 when the HD layer is not presenting (N < 2). */
int hd_pointer_image(const uint8_t *image, const uint8_t dac[768], uint32_t *out);
/* A full-colour picture shown in place of the game's 320 x 200 screen, fitted to the window as it
 * is (a video's frame, src/game/video.c: width x height colours 0xAARRGGBB, any size; at its own
 * N when it is 320 N x 200 N, else resampled to the nearest such size); the next hd_present then
 * composes its frame whole again. At any N, the HD renderer's or not (RECOL_HD=0). */
void hd_present_picture(const uint32_t *rgba, int width, int height);

#endif
