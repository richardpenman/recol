/* The renderer's calls for the machine's side (src/dos: the BIOS's mode set, presenting) and the
 * cinematics (OPENING.EXE's and CLOSING.EXE's in C), which do not use the game's headers: the
 * same calls as renderer.h's, as plain functions (draw.c). */
#ifndef RECOL_RENDER_DISPLAY_H
#define RECOL_RENDER_DISPLAY_H

#include <stdint.h>

/* `count` pixels written straight to the VGA's picture from (x, y) (the cinematics' frames). */
void render_display_write(int x, int y, const uint8_t *pixels, int count);
/* The video mode set: the display's memory cleared (the 320 x 200 picture and the pointer's
 * save-under after it, A000:0000-FBFF; the palette kept past them is memory, not the
 * renderer's: game.h). */
void render_display_cleared(void);
enum { RENDER_DISPLAY_MEMORY = 0xfc00 };    /* (game.h's VGA_RENDERED) */
/* A whole palette (768 bytes, 6 bits a colour) put in the DAC at once (the cinematics'). */
void render_palette_load(const uint8_t palette[768]);
/* Started (before anything is drawn); whether it presents the frames itself (else the platform
 * shows the 8-bit picture); the frame presented: `pixels` (width x height, rows `stride` apart:
 * the VGA's memory or the map mode's display) with the pointer's 16 x 16 image (NULL: none) at
 * px, py over it, `dac` the palette. */
void render_init(void);
int render_presents(void);
int render_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                   int py, const uint8_t dac[768]);

#endif
