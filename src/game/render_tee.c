/* The tee (renderer.h, docs/RENDERER.md section 4): each call to the 8-bit renderer and to the HD
 * renderer, and the HD renderer checked against the 8-bit one as each frame is presented: its
 * colour numbers must be the 8-bit frame's, and its HD frame, sampled at the middle of each N x N
 * block, the 8-bit frame's colours (exactly so without HD art). What the calls return (the last
 * pixel recoloured or composed) is the 8-bit renderer's, the HD renderer's compared with it.
 *
 * The counts are reported at exit (RECOL_HD_CHECK, RECOL_HD_DEBUG or RECOL_HD_REPORT);
 * RECOL_HD_DEBUG=1 logs each frame that differs. The test builds' HD (tests/hd_test.py). */
#include "render_core.h"

#ifdef RECOL_RENDER_8BIT

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/machine.h"
#include "hd.h"

static const Renderer *const A = &renderer_vga, *const B = &renderer_hd;

static struct {
    int debug;
    unsigned long frames, number_frames, number_pixels, colour_frames, colour_pixels, results;
} T;

static void result_differs(const char *what, int a, int b)
{
    if (T.results++ < 20 && T.debug)
        fprintf(stderr, "render check: %s: the 8-bit renderer's %d, the HD renderer's %d\n", what, a, b);
}

static void tee_fill(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    A->fill(to, x, y, width, height, colour);
    B->fill(to, x, y, width, height, colour);
}

static void tee_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x,
                     int16_t from_y, uint16_t width, uint16_t height)
{
    A->copy(to, to_x, to_y, from, from_x, from_y, width, height);
    B->copy(to, to_x, to_y, from, from_x, from_y, width, height);
}

static void tee_set_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    A->set_pixel(to, x, y, colour);
    B->set_pixel(to, x, y, colour);
}

static void tee_put_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    A->put_pixel(to, x, y, colour);
    B->put_pixel(to, x, y, colour);
}

/* (only the map generator reads pixels, of the map's layers: data the game also writes as data,
 * which only the emulated memory has; the standalone build keeps them in byte grids of its own,
 * map_layers.c. Not compared.) */
static uint8_t tee_get_pixel(const Surface *from, int16_t x, int16_t y) { return A->get_pixel(from, x, y); }

static void tee_horizontal_line(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    A->horizontal_line(to, left, right, y, colour);
    B->horizontal_line(to, left, right, y, colour);
}

static void tee_vertical_line(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    A->vertical_line(to, x, top, bottom, colour);
    B->vertical_line(to, x, top, bottom, colour);
}

static void tee_sprite(const Surface *to, const RenderSprite *sprite)
{
    A->sprite(to, sprite);
    B->sprite(to, sprite);
}

static void tee_terrain_tile(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                             uint8_t zoom, int behind)
{
    A->terrain_tile(to, sheet, tile, x, y, scaled, zoom, behind);
    B->terrain_tile(to, sheet, tile, x, y, scaled, zoom, behind);
}

static void tee_glyph(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y,
                      uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4])
{
    A->glyph(to, font, character, x, y, skipped_rows, rows, colours);
    B->glyph(to, font, character, x, y, skipped_rows, rows, colours);
}

static void tee_sprite_set_loaded(FarPointer sheet, const char *name)
{
    A->sprite_set_loaded(sheet, name);
    B->sprite_set_loaded(sheet, name);
}

/* (a host surface's is wide_show's copy to the display: made once, through the tee) */
static void tee_show(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                     uint16_t height)
{
    if (from->segment == HOST_SEGMENT) {
        wide_show(from, (int16_t)x, (int16_t)y, (int16_t)to_x, (int16_t)to_y, (int16_t)width, (int16_t)height);
        return;
    }
    A->show(from, x, y, to_x, to_y, width, height);
    B->show(from, x, y, to_x, to_y, width, height);
}

static int tee_recolour(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows, uint8_t from,
                        uint8_t to)
{
    int a = A->recolour(target, x, y, width, rows, from, to), b = B->recolour(target, x, y, width, rows, from, to);
    if (a != b)
        result_differs("the last pixel recoloured", a, b);
    return a;
}

static void tee_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset)
{
    A->copy_pixel(to, to_offset, from, from_offset);
    B->copy_pixel(to, to_offset, from, from_offset);
}

static void tee_copy_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height)
{
    A->copy_rows(to, from, width, height);
    B->copy_rows(to, from, width, height);
}

static uint8_t tee_pointer_compose(const Surface *composed, const Surface *under, const Surface *image)
{
    uint8_t a = A->pointer_compose(composed, under, image), b = B->pointer_compose(composed, under, image);
    if (a != b)
        result_differs("the pointer's last pixel composed", a, b);
    return a;
}

static void tee_pointer_cover(int x, int y, int w, int h, const Surface *under)
{
    A->pointer_cover(x, y, w, h, under);
    B->pointer_cover(x, y, w, h, under);
}

/* The 8-bit renderer's reading puts the pixels in the emulated memory: the HD renderer's finds
 * them there. */
static int tee_read_result;
static int already_read(FarPointer to, void *context) { return tee_read_result; }

static int tee_picture_read(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, const char *name,
                            int (*read)(FarPointer to, void *context), void *context)
{
    tee_read_result = A->picture_read(to, x, y, width, height, name, read, context);
    B->picture_read(to, x, y, width, height, name, already_read, NULL);
    return tee_read_result;
}

static void tee_reduce_pixel(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y,
                             int x0, int y0, int x1, int y1)
{
    A->reduce_pixel(to, x, y, from, pick_x, pick_y, x0, y0, x1, y1);
    B->reduce_pixel(to, x, y, from, pick_x, pick_y, x0, y0, x1, y1);
}

static void tee_reduce_sprite_pixel(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                    const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1)
{
    A->reduce_sprite_pixel(to, x, y, on_black, on_white, pick_x, pick_y, x0, y0, x1, y1);
    B->reduce_sprite_pixel(to, x, y, on_black, on_white, pick_x, pick_y, x0, y0, x1, y1);
}

static void tee_area_row_saved(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows, int bytes)
{
    A->area_row_saved(from, x, y, slot, row, rows, bytes);
    B->area_row_saved(from, x, y, slot, row, rows, bytes);
}

static void tee_area_row_restored(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes)
{
    A->area_row_restored(to, x, y, slot, row, bytes);
    B->area_row_restored(to, x, y, slot, row, bytes);
}

static void tee_host_target(uint8_t *pixels, size_t size)
{
    A->host_target(pixels, size);
    B->host_target(pixels, size);
}

static void tee_host_target_gone(uint8_t *pixels)
{
    A->host_target_gone(pixels);
    B->host_target_gone(pixels);
}

static void tee_target_created(const Surface *target)
{
    A->target_created(target);
    B->target_created(target);
}

static void tee_target_freed(const Surface *target)
{
    A->target_freed(target);
    B->target_freed(target);
}

/* (the 8-bit picture's: the HD renderer's is checked as it is presented) */
static const uint8_t *tee_pixels_of(const uint8_t *memory) { return A->pixels_of(memory); }

static void tee_display_write(int x, int y, const uint8_t *pixels, int count)
{
    A->display_write(x, y, pixels, count);
    B->display_write(x, y, pixels, count);
}

static void tee_display_cleared(void)
{
    A->display_cleared();
    B->display_cleared();
}

static void tee_report(void)
{
    if (!(T.debug || getenv("RECOL_HD_CHECK") || getenv("RECOL_HD_REPORT")))
        return;
    fprintf(stderr,
            "render check: %lu frames checked, %lu with colour numbers differing from the 8-bit renderer's (%lu "
            "pixels), %lu whose HD frame downscaled differs (%lu pixels), %lu results differing\n",
            T.frames, T.number_frames, T.number_pixels, T.colour_frames, T.colour_pixels, T.results);
}

static void tee_init(void)
{
    A->init();
    B->init();
    T.debug = getenv("RECOL_HD_DEBUG") ? atoi(getenv("RECOL_HD_DEBUG")) : 0;
    atexit(tee_report);
}

static int tee_presents(void) { return B->presents(); }

/* The frame presented by the HD renderer, then checked: the 8-bit frame (the 8-bit renderer's
 * pixels, the pointer's image over them as hd_present puts it) against the HD renderer's colour
 * numbers, and against its HD frame sampled at the middle of each block. */
static int tee_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                       int py, const uint8_t dac[768])
{
    int presented = B->present(pixels, width, height, stride, pointer, px, py, dac);
    if (!presented)
        return 0;
    const uint32_t *rgba, *palette;
    const uint8_t *colours;
    int w, h;
    hd_last_frame(&rgba, &colours, &w, &h, &palette);
    if (w != width || h != height || !rgba)
        return presented;
    unsigned long numbers = 0, colour_pixels = 0;
    int row = width * hd_n, left = width, top = height, right = -1, bottom = -1;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            uint8_t eight = pixels[(intptr_t)y * stride + x];
            if (pointer && x >= px && y >= py && x < px + 16 && y < py + 16 &&
                pointer[(y - py) * 16 + (x - px)] != 0xff)
                eight = pointer[(y - py) * 16 + (x - px)];
            int bad = 0;
            if (colours[(size_t)y * width + x] != eight)
                numbers++, bad = 1;
            if (rgba[(size_t)(y * hd_n + hd_n / 2) * row + (size_t)x * hd_n + hd_n / 2] != palette[eight])
                colour_pixels++, bad = 1;
            if (bad) {
                if (x < left) left = x;
                if (x > right) right = x;
                if (y < top) top = y;
                if (y > bottom) bottom = y;
            }
        }
    T.frames++;
    if (numbers)
        T.number_frames++, T.number_pixels += numbers;
    if (colour_pixels)
        T.colour_frames++, T.colour_pixels += colour_pixels;
    if ((numbers || (colour_pixels && T.debug > 1)) && T.debug)
        fprintf(stderr, "render check: frame %lu: %lu colour numbers, %lu colours differ, in (%d,%d)-(%d,%d)\n",
                T.frames, numbers, colour_pixels, left, top, right, bottom);
    return presented;
}

const Renderer renderer_tee = {
    .name = "tee",
    .fill = tee_fill,
    .copy = tee_copy,
    .set_pixel = tee_set_pixel,
    .put_pixel = tee_put_pixel,
    .get_pixel = tee_get_pixel,
    .horizontal_line = tee_horizontal_line,
    .vertical_line = tee_vertical_line,
    .sprite = tee_sprite,
    .terrain_tile = tee_terrain_tile,
    .glyph = tee_glyph,
    .sprite_set_loaded = tee_sprite_set_loaded,
    .show = tee_show,
    .recolour = tee_recolour,
    .copy_pixel = tee_copy_pixel,
    .copy_rows = tee_copy_rows,
    .pointer_compose = tee_pointer_compose,
    .pointer_cover = tee_pointer_cover,
    .picture_read = tee_picture_read,
    .reduce_pixel = tee_reduce_pixel,
    .reduce_sprite_pixel = tee_reduce_sprite_pixel,
    .area_row_saved = tee_area_row_saved,
    .area_row_restored = tee_area_row_restored,
    .host_target = tee_host_target,
    .host_target_gone = tee_host_target_gone,
    .target_created = tee_target_created,
    .target_freed = tee_target_freed,
    .pixels_of = tee_pixels_of,
    .display_write = tee_display_write,
    .display_cleared = tee_display_cleared,
    .palette_write_index = core_palette_write_index,
    .palette_write = core_palette_write,
    .palette_read_index = core_palette_read_index,
    .palette_read = core_palette_read,
    .palette_load = core_palette_load,
    .init = tee_init,
    .presents = tee_presents,
    .present = tee_present,
};

#endif
