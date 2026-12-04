/* The 8-bit renderer (renderer.h, docs/RENDERER.md): colour numbers written into the game's
 * surfaces in the emulated memory, as the original's routines write them (render_core.c), and
 * nothing else. The reference of the call-by-call checks: only in the builds that run the
 * original's code (RECOL_RENDER_8BIT). */
#include "render_core.h"

#ifdef RECOL_RENDER_8BIT

#include "dos/machine.h"
#include "platform/platform.h"

static inline void use(void)
{
    core_memory = mem;
    core_hd = 0;
}

static void vga_fill(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    use();
    core_fill(to, x, y, width, height, colour);
}

static void vga_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x, int16_t from_y,
                     uint16_t width, uint16_t height)
{
    use();
    core_copy(to, to_x, to_y, from, from_x, from_y, width, height);
}

static void vga_set_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    use();
    core_set_pixel(to, x, y, colour);
}

static void vga_put_pixel(const Surface *to, int16_t x, int16_t y, uint8_t colour)
{
    use();
    core_put_pixel(to, x, y, colour);
}

static uint8_t vga_get_pixel(const Surface *from, int16_t x, int16_t y)
{
    use();
    return core_get_pixel(from, x, y);
}

static void vga_horizontal_line(const Surface *to, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    use();
    core_horizontal_line(to, left, right, y, colour);
}

static void vga_vertical_line(const Surface *to, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    use();
    core_vertical_line(to, x, top, bottom, colour);
}

static void vga_sprite(const Surface *to, const RenderSprite *sprite)
{
    use();
    core_sprite(to, sprite);
}

static void vga_terrain_tile(const Surface *to, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                             uint8_t zoom, int behind)
{
    use();
    core_terrain_tile(to, sheet, tile, x, y, scaled, zoom, behind);
}

static void vga_glyph(const Surface *to, FarPointer font, uint8_t character, int16_t x, int16_t y,
                      uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4])
{
    use();
    core_glyph(to, font, character, x, y, skipped_rows, rows, colours);
}

static void vga_sprite_set_loaded(FarPointer sheet, const char *name) {}

static void vga_show(const Surface *from, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                     uint16_t height)
{
    use();
    core_show(from, x, y, to_x, to_y, width, height);
}

static int vga_recolour(const Surface *target, int16_t x, int16_t y, uint16_t width, uint16_t rows, uint8_t from,
                        uint8_t to)
{
    use();
    return core_recolour(target, x, y, width, rows, from, to);
}

static void vga_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset)
{
    use();
    core_copy_pixel(to, to_offset, from, from_offset);
}

static void vga_copy_offset_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height)
{
    use();
    core_copy_rows(to, from, width, height);
}

static uint8_t vga_pointer_compose(const Surface *composed, const Surface *under, const Surface *image)
{
    use();
    return core_pointer_compose(composed, under, image);
}

/* (for the 320 x 200 picture's edges in a wider window: the platform's) */
static void vga_pointer_cover(int x, int y, int w, int h, const Surface *under)
{
    use();
    plat_set_pointer_cover(x, y, w, h, under ? core_first_pixel(under) : NULL, 16);
}

/* (read at the original's address of (x, y), whatever the surface) */
static int vga_picture_read(const Surface *to, int16_t x, int16_t y, int16_t width, int16_t height, const char *name,
                            int (*read)(FarPointer to, void *context), void *context)
{
    return read(far_pointer(to->segment, (uint16_t)(to->offset + to->width * y + x)), context);
}

static void vga_reduce_pixel(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y,
                             int x0, int y0, int x1, int y1)
{
    use();
    core_reduce_pixel(to, x, y, from, pick_x, pick_y, x0, y0, x1, y1);
}

static void vga_reduce_sprite_pixel(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                    const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1)
{
    use();
    core_reduce_sprite_pixel(to, x, y, on_black, on_white, pick_x, pick_y, x0, y0, x1, y1);
}

/* (the file's code moves the pixels themselves) */
static void vga_area_row_saved(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows, int bytes) {}
static void vga_area_row_restored(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes) {}

static void vga_host_target(uint8_t *pixels, size_t size) {}
static void vga_host_target_gone(uint8_t *pixels) {}
static void vga_target_created(const Surface *target) {}
static void vga_target_freed(const Surface *target) {}
static const uint8_t *vga_pixels_of(const uint8_t *memory) { return memory; }

static void vga_display_write(int x, int y, const uint8_t *pixels, int count)
{
    use();
    core_display_write(x, y, pixels, count);
}

static void vga_display_cleared(void)
{
    use();
    core_display_cleared();
}

static void vga_init(void) {}
static int vga_presents(void) { return 0; }

static int vga_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                       int py, const uint8_t dac[768])
{
    return 0;
}

const Renderer renderer_vga = {
    .name = "vga",
    .fill = vga_fill,
    .copy = vga_copy,
    .set_pixel = vga_set_pixel,
    .put_pixel = vga_put_pixel,
    .get_pixel = vga_get_pixel,
    .horizontal_line = vga_horizontal_line,
    .vertical_line = vga_vertical_line,
    .sprite = vga_sprite,
    .terrain_tile = vga_terrain_tile,
    .glyph = vga_glyph,
    .sprite_set_loaded = vga_sprite_set_loaded,
    .show = vga_show,
    .recolour = vga_recolour,
    .copy_pixel = vga_copy_pixel,
    .copy_rows = vga_copy_offset_rows,
    .pointer_compose = vga_pointer_compose,
    .pointer_cover = vga_pointer_cover,
    .picture_read = vga_picture_read,
    .reduce_pixel = vga_reduce_pixel,
    .reduce_sprite_pixel = vga_reduce_sprite_pixel,
    .area_row_saved = vga_area_row_saved,
    .area_row_restored = vga_area_row_restored,
    .host_target = vga_host_target,
    .host_target_gone = vga_host_target_gone,
    .target_created = vga_target_created,
    .target_freed = vga_target_freed,
    .pixels_of = vga_pixels_of,
    .display_write = vga_display_write,
    .display_cleared = vga_display_cleared,
    .palette_write_index = core_palette_write_index,
    .palette_write = core_palette_write,
    .palette_read_index = core_palette_read_index,
    .palette_read = core_palette_read,
    .palette_load = core_palette_load,
    .init = vga_init,
    .presents = vga_presents,
    .present = vga_present,
};

#endif
