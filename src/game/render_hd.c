/* The HD renderer (renderer.h, docs/RENDERER.md, docs/HD.md): every call drawn into pixels of its
 * own in host memory (hd.h): a plane of colour numbers for the emulated memory, addressed as the
 * original addresses it (render_core.c draws into it exactly as the 8-bit renderer draws into the
 * emulated memory), one for each host target, and the HD blocks beside them; presented at N x
 * (hd_present), or at N = 1 as the 8-bit picture by the platform (render_pixels_of). It writes
 * nothing into the emulated memory's surfaces, but for the pictures' pixels, which the file's
 * reader puts at the surface's address before they are taken into the plane. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/machine.h"
#include "hd.h"
#include "platform/platform.h"
#include "render_core.h"

static inline void use(void)
{
    core_memory = hd_memory;
    core_hd = 1;
}

/* A surface record with a host surface's pixels in their plane. (Host memory no target was made
 * of is drawn in as it is: none is known.) */
static Surface on_plane(const Surface *surface)
{
    Surface s = *surface;
    if (s.segment == HOST_SEGMENT && s.host) {
        uint8_t *plane = hd_plane_of(s.host);
        if (plane) {
            s.host = plane;
        } else {
            static int told;
            if (!told++)
                fprintf(stderr, "recol: HD renderer: a host surface that is no target (drawn as it is)\n");
        }
    }
    return s;
}

static void hd_fill(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    use();
    Surface t = on_plane(to);
    core_fill(&t, x, y, width, height, colour);
}

static void hd_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x, int16_t from_y,
                    uint16_t width, uint16_t height)
{
    use();
    Surface t = on_plane(to), f = on_plane(from);
    core_copy(&t, to_x, to_y, &f, from_x, from_y, width, height);
}

static void hd_set_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    use();
    Surface t = on_plane(to);
    core_set_pixel(&t, x, y, colour);
}

static void hd_put_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    use();
    Surface t = on_plane(to);
    core_put_pixel(&t, x, y, colour);
}

static uint8_t hd_get_pixel(const Surface *from, int16_t x, int16_t y)
{
    use();
    Surface f = on_plane(from);
    return core_get_pixel(&f, x, y);
}

static void hd_horizontal_line(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    use();
    Surface t = on_plane(to);
    core_horizontal_line(&t, left, right, y, colour);
}

static void hd_vertical_line(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    use();
    Surface t = on_plane(to);
    core_vertical_line(&t, x, top, bottom, colour);
}

static void hd_sprite(const Surface *to, const RenderSprite *sprite)
{
    use();
    Surface t = on_plane(to);
    core_sprite(&t, sprite);
}

static void hd_terrain_tile(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                            uint8_t zoom, int behind)
{
    use();
    Surface t = on_plane(to);
    core_terrain_tile(&t, sheet, tile, x, y, scaled, zoom, behind);
}

static void hd_glyph(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y,
                     uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4])
{
    use();
    Surface t = on_plane(to);
    core_glyph(&t, font, character, x, y, skipped_rows, rows, colours);
}

static void hd_sprite_set_loaded(FarPointer sheet, const char *name)
{
    hd_sheet_loaded(LIN(sheet.segment, sheet.offset), name);
}

/* (a host surface's: wide_show, which copies to the display through the renderer) */
static void hd_show(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                    uint16_t height)
{
    use();
    core_show(from, x, y, to_x, to_y, width, height);
}

static int hd_recolour_rectangle(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows,
                                 uint8_t from, uint8_t to)
{
    use();
    Surface t = on_plane(target);
    return core_recolour(&t, x, y, width, rows, from, to);
}

static void hd_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset)
{
    use();
    core_copy_pixel(to, to_offset, from, from_offset);
}

static void hd_copy_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height)
{
    use();
    core_copy_rows(to, from, width, height);
}

static uint8_t hd_pointer_compose(const Surface *composed, const Surface *under, const Surface *image)
{
    use();
    return core_pointer_compose(composed, under, image);
}

static void hd_pointer_drawn(int x, int y, int w, int h, const Surface *under)
{
    use();
    const uint8_t *pixels = under ? core_first_pixel(under) : NULL;
    hd_pointer_cover(x, y, w, h, pixels, 16);
    plat_set_pointer_cover(x, y, w, h, pixels, 16);
}

/* The file's reader puts the pixels at the original's address of (x, y) in the emulated memory
 * (where the surface's are), whence they are the plane's. */
static int hd_picture_read(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, const char *name,
                           int (*read)(FarPointer to, void *context), void *context)
{
    FarPointer at = far_pointer(to->segment, (uint16_t)(to->offset + to->width * y + x));
    int result = read(at, context);
    if (result && width > 0 && height > 0) {
        uint32_t first = LIN(at.segment, at.offset), size = (uint32_t)width * (uint32_t)height;
        if (first + size <= MEM_SIZE + 0x10000) {
            memcpy(hd_memory + first, mem + first, size);
            hd_picture_loaded(name, hd_memory + first, width, height);
        }
    }
    return result;
}

static void hd_reduce_pixel_of(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y,
                               int x0, int y0, int x1, int y1)
{
    use();
    Surface t = on_plane(to), f = on_plane(from);
    core_reduce_pixel(&t, x, y, &f, pick_x, pick_y, x0, y0, x1, y1);
}

static void hd_reduce_sprite_pixel_of(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                      const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1)
{
    use();
    Surface t = on_plane(to), black = on_plane(on_black), white = on_plane(on_white);
    core_reduce_sprite_pixel(&t, x, y, &black, &white, pick_x, pick_y, x0, y0, x1, y1);
}

/* (the 8-bit pixels the file's code writes and reads back are the emulated memory's: the plane's
 * rows are kept here meanwhile) */
static void hd_area_row_saved(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows, int bytes)
{
    use();
    hd_stash(slot, row, rows, core_address(from, x, y), bytes);
}

static void hd_area_row_restored(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes)
{
    use();
    hd_unstash(slot, row, core_address(to, x, y), bytes);
}

static void hd_host_target(uint8_t *pixels, size_t size) { hd_register(pixels, size); }
static void hd_host_target_gone(uint8_t *pixels) { hd_unregister(pixels); }

/* A surface allocated or freed: whatever HD blocks its memory had are not its (its colour numbers,
 * what the memory held, stay: as the 8-bit renderer's). */
static void hd_target_lifetime(const Surface *target)
{
    if (target->segment == HOST_SEGMENT || target->width <= 0 || target->height <= 0)
        return;
    uint32_t first = LIN(target->segment, target->offset), size = (uint32_t)target->width * (uint32_t)target->height;
    if (first < MEM_SIZE + 0x10000)
        hd_forget(hd_memory + first, size);
}

static const uint8_t *hd_pixels_of(const uint8_t *memory)
{
    const uint8_t *plane = hd_plane_of(memory);
    return plane ? plane : memory;
}

static void hd_display_write(int x, int y, const uint8_t *pixels, int count)
{
    use();
    core_display_write(x, y, pixels, count);
}

static void hd_display_cleared(void)
{
    use();
    core_display_cleared();
}

/* N: RECOL_HD (render_select gives it to hd_init); 0 is the game's resolution here. */
static void hd_start(void)
{
    int n = hd_wanted();
    hd_init(n ? n : 1);
}

static int hd_presents(void) { return hd_n >= 2; }

static int hd_present_frame(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer,
                            int px, int py, const uint8_t dac[768])
{
    return hd_present(hd_pixels_of(pixels), width, height, stride, pointer ? hd_pixels_of(pointer) : NULL, px, py,
                      dac);
}

const Renderer renderer_hd = {
    .name = "hd",
    .fill = hd_fill,
    .copy = hd_copy,
    .set_pixel = hd_set_pixel,
    .put_pixel = hd_put_pixel,
    .get_pixel = hd_get_pixel,
    .horizontal_line = hd_horizontal_line,
    .vertical_line = hd_vertical_line,
    .sprite = hd_sprite,
    .terrain_tile = hd_terrain_tile,
    .glyph = hd_glyph,
    .sprite_set_loaded = hd_sprite_set_loaded,
    .show = hd_show,
    .recolour = hd_recolour_rectangle,
    .copy_pixel = hd_copy_pixel,
    .copy_rows = hd_copy_rows,
    .pointer_compose = hd_pointer_compose,
    .pointer_cover = hd_pointer_drawn,
    .picture_read = hd_picture_read,
    .reduce_pixel = hd_reduce_pixel_of,
    .reduce_sprite_pixel = hd_reduce_sprite_pixel_of,
    .area_row_saved = hd_area_row_saved,
    .area_row_restored = hd_area_row_restored,
    .host_target = hd_host_target,
    .host_target_gone = hd_host_target_gone,
    .target_created = hd_target_lifetime,
    .target_freed = hd_target_lifetime,
    .pixels_of = hd_pixels_of,
    .display_write = hd_display_write,
    .display_cleared = hd_display_cleared,
    .palette_write_index = core_palette_write_index,
    .palette_write = core_palette_write,
    .palette_read_index = core_palette_read_index,
    .palette_read = core_palette_read,
    .palette_load = core_palette_load,
    .init = hd_start,
    .presents = hd_presents,
    .present = hd_present_frame,
};
