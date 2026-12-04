/* The resident drawing primitives (segments 0a4e-0c56, 0101, 0d11): rectangles, lines, copies
 * between surfaces, sprites (.SS), terrain tiles and text, on the game's surfaces.
 *
 * This is the game's side of them: their arguments and results as the original's routines take and
 * leave them (the clipping that decides a result, the arguments changed in the call's frame, the
 * registers left), the placement of scaled sprites and tiles, the layout of a string. The drawing
 * itself goes through the renderer (renderer.h: render_core.c draws the 8-bit pixels as the
 * original does). The assembly routines' unusual register conventions are documented at each
 * entry. */
#include "game.h"
#include "native.h"
#include "renderer.h"
#include "hd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the renderer's calls for the machine's side (render_display.h) ---- */

void render_display_write(int x, int y, const uint8_t *pixels, int count) { renderer->display_write(x, y, pixels, count); }
void render_display_cleared(void) { renderer->display_cleared(); }
void render_palette_load(const uint8_t palette[768]) { renderer->palette_load(palette); }
const uint8_t *render_pixels_of(const uint8_t *memory) { return renderer->pixels_of(memory); }
void render_init(void)
{
    render_select();
    renderer->init();
}
int render_presents(void) { return renderer->presents(); }
int render_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                   int py, const uint8_t dac[768])
{
    return renderer->present(pixels, width, height, stride, pointer, px, py, dac);
}

/* ---- the renderer chosen (docs/RENDERER.md, section 4) ----
 * The builds that run the original's code: the 8-bit renderer, with the HD renderer beside it (the
 * tee) unless RECOL_HD=0; RECOL_VERIFY, RECOL_ORIGINAL and RECOL_DOS_PROGRAM (the original's code
 * writing pixels in the emulated memory itself) keep the 8-bit renderer on: the HD renderer alone
 * then is the tee. The standalone builds: the HD renderer alone (RECOL_HD=0: at the game's
 * resolution), or (built with RECOL_RENDER_8BIT, for debugging) RECOL_RENDERER=vga or tee. */
#ifdef RECOL_RENDER_8BIT
const Renderer *renderer = &renderer_vga;
#else
const Renderer *renderer = &renderer_hd;
#endif

void render_select(void)
{
#ifdef RECOL_RENDER_8BIT
    const char *which = getenv("RECOL_RENDERER");
    int original = getenv("RECOL_VERIFY") || getenv("RECOL_ORIGINAL") || getenv("RECOL_DOS_PROGRAM");
#ifdef RECOL_STANDALONE
    const Renderer *chosen = &renderer_hd;
#else
    const Renderer *chosen = hd_wanted() ? &renderer_tee : &renderer_vga;
#endif
    if (which && !strcmp(which, "vga"))
        chosen = &renderer_vga;
    else if (which && !strcmp(which, "tee"))
        chosen = &renderer_tee;
    else if (which && !strcmp(which, "hd"))
        chosen = &renderer_hd;
    else if (which)
        fprintf(stderr, "recol: RECOL_RENDERER=%s: vga, tee or hd\n", which);
    if (chosen == &renderer_hd && original)
        chosen = &renderer_tee;     /* (the 8-bit pixels are the original's too) */
    renderer = chosen;
#else
    if (getenv("RECOL_RENDERER") && strcmp(getenv("RECOL_RENDERER"), "hd"))
        fprintf(stderr, "recol: RECOL_RENDERER=%s: only the HD renderer is in this build (make it with "
                        "RENDER_8BIT=1 for the others)\n", getenv("RECOL_RENDERER"));
    renderer = &renderer_hd;
#endif
}

/* ---- surfaces ---- */

Surface surface_record(uint16_t segment, uint16_t offset)
{
    return surface_words(RW(segment, offset), RW(segment, (uint16_t)(offset + 2)), RW(segment, (uint16_t)(offset + 4)),
                         RW(segment, (uint16_t)(offset + 6)));
}

Surface surface_words(uint16_t height, uint16_t width, uint16_t offset, uint16_t segment)
{
    Surface surface;
    surface.height = (int16_t)height;
    surface.width = (int16_t)width;
    surface.offset = offset;
    surface.segment = segment;
    surface.host = NULL;
    surface.stride = surface.width;
    if (surface.segment == HOST_SEGMENT) {
        int origin_x, origin_y;
        surface.host = host_surface_pixels(surface.offset, &surface.stride, &origin_x, &origin_y);
    }
    return surface;
}

static int is_host(const Surface *surface) { return surface->segment == HOST_SEGMENT; }

static int surface_has_pixels(const Surface *surface) { return (surface->segment | surface->offset) != 0; }

void surface_put_pixel(const Surface *surface, int16_t x, int16_t y, uint8_t colour)
{
    render_put_pixel(surface, x, y, colour);
}

/* The offset of pixel (x, y), as surface_pixel_address computes it (in the pixels' segment). */
static uint16_t surface_pixel_offset(const Surface *surface, int16_t x, int16_t y)
{
    return (uint16_t)(y * surface->width + surface->offset + x);
}

/* surface_clip_rectangle (res_0a4e_001c): the part of the rectangle on the surface. Returns 1
 * when nothing is left (the coordinates are changed anyway). */
static int surface_clip(const Surface *surface, int16_t *x, int16_t *y, int16_t *width, int16_t *height)
{
    if (*x < 0) {
        *width = (int16_t)(*width + *x);
        *x = 0;
    }
    if (*y < 0) {
        *height = (int16_t)(*height + *y);
        *y = 0;
    }
    int16_t right = (int16_t)(*width + *x - 1), bottom = (int16_t)(*height + *y - 1);
    if (right > (int16_t)(surface->width - 1))
        right = (int16_t)(surface->width - 1);
    if (bottom > (int16_t)(surface->height - 1))
        bottom = (int16_t)(surface->height - 1);
    *width = (int16_t)(right - *x + 1);
    *height = (int16_t)(bottom - *y + 1);
    return *width <= 0 || *height <= 0;
}

/* (the near pointers: to the coordinates, changed in place, and to the surface record) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_clip_rectangle_native(uint16_t x_at, uint16_t y_at, uint16_t surface_at, uint16_t height_at, uint16_t width_at)
{
    Surface surface = surface_record(DS, surface_at);
    int16_t x = (int16_t)data_word(x_at), y = (int16_t)data_word(y_at);
    int16_t width = (int16_t)data_word(width_at), height = (int16_t)data_word(height_at);
    uint16_t nothing_left = (uint16_t)surface_clip(&surface, &x, &y, &width, &height);
    set_data_word(x_at, (uint16_t)x);
    set_data_word(y_at, (uint16_t)y);
    set_data_word(width_at, (uint16_t)width);
    set_data_word(height_at, (uint16_t)height);
    return nothing_left;
}

/* ---- rectangles ---- */

/* Fills the rectangle, clipped to the surface. Returns whether the surface has pixels, or
 * `nothing_left` (the original's uninitialised variable) when the clipping leaves nothing. The
 * height is clipped in place (the original changes its argument). */
static uint16_t draw_fill_rectangle(const Surface *surface, int16_t x, int16_t y, int16_t width, int16_t *height,
                                    uint8_t colour, uint16_t nothing_left)
{
    if (surface_clip(surface, &x, &y, &width, height))
        return nothing_left;
    if (!surface_has_pixels(surface))
        return 0;
    render_fill(surface, x, y, width, *height, colour);
    return 1;
}

/* (colour: a char) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t fill_rectangle_native(int16_t x, int16_t y, int16_t width, uint16_t colour, int16_t height, Surface surface)
{
    /* (enter 8: the result variable at bp - 8, in the stack below the call's frame, is not set
       when nothing is left) */
    uint16_t result = draw_fill_rectangle(&surface, x, y, width, &height, (uint8_t)colour, RW(SS, (uint16_t)(SP - 10)));
    set_arg_far(1, (uint16_t)height);   /* (the clipped height in its argument, as the original) */
    return result;
}

NATIVE_FAR_POPPING(AX) uint16_t surface_fill_native(uint8_t colour, Surface surface)
{
    int16_t height = surface.height;
    /* (fill_rectangle's frame starts 20 bytes below this one's) */
    return draw_fill_rectangle(&surface, 0, 0, surface.width, &height, colour, RW(SS, (uint16_t)(SP - 28)));
}

/* Copies a width x height rectangle from one surface to another, unclipped. Returns 0, copying
 * nothing, when either has no pixels. */
static uint16_t draw_blit(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x,
                          int16_t from_y, uint16_t width, uint16_t height)
{
    if (!surface_has_pixels(from) || !surface_has_pixels(to))
        return 0;
    render_copy(to, to_x, to_y, from, from_x, from_y, width, height);
    return 1;
}

NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_blit_native(int16_t from_x, int16_t from_y, int16_t to_x, uint16_t height, uint16_t width, int16_t to_y, Surface to, Surface from)
{
    return draw_blit(&to, to_x, to_y, &from, from_x, from_y, width, height);
}

/* The same place in both. */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_copy_rectangle_native(int16_t x, int16_t y, uint16_t width, uint16_t height, Surface to, Surface from)
{
    return draw_blit(&to, x, y, &from, x, y, width, height);
}

/* Fills the rectangle with copies of the tile, the tile's origin at (origin_x, origin_y) (the
 * offset into the tile is the distance's remainder, in either direction). Returns what the
 * original leaves in AX. */
static uint16_t draw_blit_tiled(const Surface *to, const Surface *tile, int16_t x, int16_t y, int16_t width,
                                int16_t height, int16_t origin_x, int16_t origin_y)
{
    int16_t tile_height = tile->height, tile_width = tile->width;
    if (tile_width == 0)
        return 0;
    if (tile_height == 0)
        return (uint16_t)tile_width;
    int16_t distance = (int16_t)(x - origin_x);
    if (distance <= 0)
        distance = (int16_t)-distance;
    int16_t first_tile_x = (int16_t)(distance % tile_width);
    distance = (int16_t)(y - origin_y);
    if (distance <= 0)
        distance = (int16_t)-distance;
    int16_t tile_y = (int16_t)(distance % tile_height);
    int16_t right = (int16_t)(x + width), bottom = (int16_t)(y + height);
    if (bottom <= y)
        return (uint16_t)y;
    for (int16_t row = y; row < bottom;) {
        int16_t tile_x = first_tile_x;
        for (int16_t column = x; column < right;) {
            int16_t next = (int16_t)(column - tile_x + tile_width);
            int16_t end_x = next > right ? right : next;
            int16_t end_y = (int16_t)(row - tile_y + tile_height);
            if (end_y > bottom)
                end_y = bottom;
            draw_blit(to, column, row, tile, tile_x, tile_y, (uint16_t)(end_x - column), (uint16_t)(end_y - row));
            column = next;
            tile_x = 0;
        }
        row = (int16_t)(row + tile_height - tile_y);
        tile_y = 0;
    }
    return (uint16_t)bottom;
}

NATIVE_FAR uint16_t surface_blit_tiled_native(Surface to, Surface tile, int16_t x, int16_t y, int16_t width, int16_t height, int16_t origin_x, int16_t origin_y)
{
    return draw_blit_tiled(&to, &tile, x, y, width, height, origin_x, origin_y);
}

/* ---- pixels and lines ---- */

/* (the surface record's near pointer) */
NATIVE_FAR_REGISTERS(AX, DX, BX) FarPointer surface_pixel_address_native(int16_t x, int16_t y, uint16_t surface_at)
{
    Surface surface = surface_record(DS, surface_at);
    uint16_t offset = surface_pixel_offset(&surface, x, y);
    CX = (uint16_t)x;   /* (as the original leaves it) */
    return far_pointer(surface.segment, offset);
}

/* Returns the colour (the original leaves it in AX). */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_set_pixel_native(int16_t x, int16_t y, uint16_t colour, Surface surface)
{
    render_set_pixel(&surface, x, y, (uint8_t)colour);
    return colour;
}

NATIVE_FAR_POPPING(AX, DX) uint8_t surface_get_pixel_native(int16_t x, int16_t y, Surface surface)
{
    return render_get_pixel(&surface, x, y);
}

/* Lines clipped to the surface (but drawn backwards ends make a run of 65535 or so, as in the
 * original). They return what the original leaves in AX. */
static uint16_t draw_horizontal_line(const Surface *surface, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    if (y < 0)
        return (uint16_t)left;
    if (y >= surface->height)
        return (uint16_t)surface->height;
    if (left < 0)
        left = 0;
    if (right > (int16_t)(surface->width - 1))
        right = (int16_t)(surface->width - 1);
    render_horizontal_line(surface, left, right, y, colour);
    if (is_host(surface))
        return colour;
    uint16_t start = (uint16_t)(surface->width * y + left);
    return (uint16_t)((start & 0xff00) | colour);
}

static uint16_t draw_vertical_line(const Surface *surface, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    if (x < 0)
        return (uint16_t)x;
    if (x >= surface->width)
        return (uint16_t)surface->width;
    if (top < 0)
        top = 0;
    if (bottom > (int16_t)(surface->height - 1))
        bottom = (int16_t)(surface->height - 1);
    render_vertical_line(surface, x, top, bottom, colour);
    if (is_host(surface))
        return colour;
    uint16_t start = (uint16_t)(surface->width * top + x);
    return (uint16_t)((start & 0xff00) | colour);
}

/* (colour: a char) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_draw_horizontal_line_native(int16_t left, int16_t right, int16_t y, uint16_t colour, Surface surface)
{
    return draw_horizontal_line(&surface, left, right, y, (uint8_t)colour);
}

NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_draw_vertical_line_native(int16_t x, int16_t top, int16_t bottom, uint16_t colour, Surface surface)
{
    return draw_vertical_line(&surface, x, top, bottom, (uint8_t)colour);
}

/* The corners in either order (the bottom put back in order in its argument). */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t draw_rectangle_outline_native(int16_t left, int16_t top, int16_t right, uint16_t colour_word, int16_t bottom, Surface surface)
{
    uint8_t colour = (uint8_t)colour_word;
    if (right < left) {
        int16_t swap = left;
        left = right;
        right = swap;
    }
    if (bottom < top) {
        int16_t swap = top;
        top = bottom;
        bottom = swap;
        set_arg_far(1, (uint16_t)bottom);   /* (in the call's frame, as the original) */
    }
    draw_horizontal_line(&surface, left, right, top, colour);
    draw_horizontal_line(&surface, left, right, bottom, colour);
    draw_vertical_line(&surface, left, top, bottom, colour);
    return draw_vertical_line(&surface, right, top, bottom, colour);
}

/* ---- sprites (.SS: docs/FORMATS.md) ---- */

/* A sprite set in memory: after a 0x36-byte header, 12 bytes per frame: a far pointer to its
 * rows, then at +8 its width and at +10 its height. */
enum { SPRITE_FRAMES = 0x36, SPRITE_FRAME_SIZE = 12, SPRITE_FRAME_WIDTH = 8, SPRITE_FRAME_HEIGHT = 10 };

SpriteFrame sprite_frame(FarPointer sheet, uint16_t index)
{
    uint16_t record = (uint16_t)(sheet.offset + (index & 0x7fff) * SPRITE_FRAME_SIZE + SPRITE_FRAMES);
    SpriteFrame frame;
    frame.rows = far_pointer(RW(sheet.segment, (uint16_t)(record + 2)), RW(sheet.segment, record));
    frame.width = (int16_t)RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_WIDTH));
    frame.height = (int16_t)RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_HEIGHT));
    return frame;
}

/* (The drawers' reading of the rows, render_core.c's draw_sprite_row: a byte at a time, the offset
 * wrapping in its segment; a row read up to the last column drawn, then skipped to its end.) */
typedef struct {
    uint32_t base;
    uint16_t offset;
} SpriteReader;

static uint8_t sprite_read(SpriteReader *reader) { return mem[reader->base + reader->offset++]; }

/* A row's pixels for the columns first..end - 1 (the others read past); whether its end was read. */
static int sprite_unpack_row(SpriteReader *reader, int16_t first, int16_t end, uint8_t *row, int mirrored,
                             int16_t width)
{
    int16_t column = 0;
#define UNPACK(value)                                                                         \
    do {                                                                                      \
        if (column >= first && column < end && (value) != SPRITE_TRANSPARENT)                 \
            row[mirrored ? width - 1 - column : column] = (value);                            \
        column++;                                                                             \
    } while (0)
    uint8_t mode = sprite_read(reader);
    if (mode == SPRITE_END_OF_ROW)
        return 1;
    if (mode == SPRITE_PAIRS) {
        while (column < end) {
            uint8_t count = sprite_read(reader);
            if (count == SPRITE_END_OF_ROW)
                return 1;
            uint8_t value = sprite_read(reader);
            do
                UNPACK(value);
            while (--count);
        }
        return 0;
    }
    while (column < end) {
        uint8_t value = sprite_read(reader);
        if (value == SPRITE_END_OF_ROW)
            return 1;
        if (value == SPRITE_RUN) {
            uint8_t count = sprite_read(reader);
            value = sprite_read(reader);
            do
                UNPACK(value);
            while (--count);
        } else
            UNPACK(value);
    }
    return 0;
#undef UNPACK
}

void sprite_unpack(FarPointer sheet, uint16_t index, int16_t width, int16_t height, uint8_t *pixels)
{
    memset(pixels, 0xff, (size_t)width * (size_t)height);
    SpriteFrame frame = sprite_frame(sheet, index);
    /* clipped to the surface as the drawers clip it: from the top left, the columns and rows that
     * fit (mirrored: the sprite's last ones) */
    int16_t columns = frame.width > width ? width : frame.width;
    int16_t rows = frame.height > height ? height : frame.height;
    if (columns <= 0 || rows <= 0)
        return;
    int mirrored = (index & 0x8000) != 0;
    int16_t first = mirrored ? (int16_t)(frame.width - columns) : 0, end = mirrored ? frame.width : columns;
    SpriteReader reader = {(uint32_t)frame.rows.segment << 4, frame.rows.offset};
    for (int16_t row = 0; row < rows; row++)
        if (!sprite_unpack_row(&reader, first, end, pixels + (size_t)row * width, mirrored, frame.width))
            while (sprite_read(&reader) != SPRITE_END_OF_ROW) {}
}

void sprite_scale_keep(SpriteFrame frame, int16_t scale, uint8_t *keep, int16_t *width_drawn, int16_t *height_drawn)
{
    memset(keep, 0, SPRITE_KEEP_SIZE);
    int16_t size = frame.width >= frame.height ? frame.width : frame.height;
    int16_t width = 0, height = 0;
    int16_t error = 50;
    int16_t i = 0;
    do {
        error = (int16_t)(error + scale);
        if (error >= 100) {
            if ((uint16_t)i < SPRITE_KEEP_SIZE)
                keep[i] = 0xff;
            error -= 100;
            if (i < frame.width)
                width++;
            if (i < frame.height)
                height++;
        }
        i++;
    } while (i < size);
    *width_drawn = width;
    *height_drawn = height;
}

/* The sprite with its top left at (x, y), clipped to the surface; the index's top bit mirrors it
 * (left to right). With one_colour, its opaque pixels all in that colour. */
static void draw_sprite(const Surface *surface, FarPointer sheet, uint16_t index, int16_t x, int16_t y,
                        int one_colour, uint8_t colour, int behind)
{
    RenderSprite sprite = {sheet, index, x, y, 0, 0, one_colour ? colour : -1, behind};
    render_sprite(surface, &sprite);
}

/* (surface_at: the surface record's near pointer) */
NATIVE_FAR_POPPING(AX, DX, BX) void sprite_draw_native(uint16_t index, int16_t x, uint16_t surface_at, int16_t y, FarPointer sheet)
{
    Surface surface = surface_record(DS, surface_at);
    draw_sprite(&surface, sheet, index, x, y, 0, 0, 0);
}

/* A sprite's shape in one colour (a char). */
NATIVE_FAR_POPPING(AX, DX, BX) void sprite_draw_silhouette_native(uint16_t index, int16_t x, uint16_t surface_at, uint16_t colour, int16_t y, FarPointer sheet)
{
    Surface surface = surface_record(DS, surface_at);
    draw_sprite(&surface, sheet, index, x, y, 1, (uint8_t)colour, 0);
}

/* The sprite scaled to `scale` percent (at most 100: pixels are left out), centred on x with its
 * bottom row at y. Returns the top row (the original keeps it in its argument). */
static int16_t draw_sprite_scaled(const Surface *surface, FarPointer sheet, uint16_t index, int16_t x, int16_t y,
                                  int16_t scale, int behind)
{
    SpriteFrame frame = sprite_frame(sheet, index);
    uint8_t keep[SPRITE_KEEP_SIZE];
    int16_t width, height;
    sprite_scale_keep(frame, scale, keep, &width, &height);
    x = (int16_t)(x - (int16_t)((uint16_t)width >> 1));
    y = (int16_t)(y - height + 1);
    RenderSprite sprite = {sheet, index, x, y, 1, scale, -1, behind};
    render_sprite(surface, &sprite);
    return y;
}

/* (the top row in the y argument, in the call's frame, as the original keeps it) */
NATIVE_FAR_POPPING(AX, DX, BX) void sprite_draw_scaled_native(uint16_t index, int16_t x, uint16_t surface_at, int16_t scale, int16_t y, FarPointer sheet)
{
    Surface surface = surface_record(DS, surface_at);
    set_arg_far(1, (uint16_t)draw_sprite_scaled(&surface, sheet, index, x, y, scale, 0));
}

/* The same two drawn behind what is on the surface: only over its pixels of colour 0 (segments
 * 0d99 and 0dba). */
NATIVE_FAR_POPPING(AX, DX, BX) void sprite_draw_behind_native(uint16_t index, int16_t x, uint16_t surface_at, int16_t y, FarPointer sheet)
{
    Surface surface = surface_record(DS, surface_at);
    draw_sprite(&surface, sheet, index, x, y, 0, 0, 1);
}

NATIVE_FAR_POPPING(AX, DX, BX) void sprite_draw_scaled_behind_native(uint16_t index, int16_t x, uint16_t surface_at, int16_t scale, int16_t y, FarPointer sheet)
{
    Surface surface = surface_record(DS, surface_at);
    set_arg_far(1, (uint16_t)draw_sprite_scaled(&surface, sheet, index, x, y, scale, 1));
}

/* The rectangle a sprite scaled to `scale` percent covers, centred on x with its bottom row at y
 * (as sprite_draw_scaled places it): x, y, width and height into the record (+4 to +10). Returns
 * the top row; the registers left as the original leaves them (DX, CX, BX, ES, DS). */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t sprite_scaled_rectangle_native(uint16_t index, int16_t x, int16_t y, FarPointer rectangle, uint16_t scale, FarPointer sheet)
{
    PUSH(BP);
    BP = SP;
    PUSH((uint16_t)y);
    PUSH((uint16_t)x);
    PUSH(DI);
    PUSH(SI);
    uint16_t record = (uint16_t)(index * SPRITE_FRAME_SIZE + sheet.offset + SPRITE_FRAMES);
    /* (the products' high words dropped, as the original's) */
    uint16_t width = (uint16_t)((uint16_t)(RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_WIDTH)) * scale) + 50);
    width /= 100;
    set_far_word(rectangle, 8, width);
    uint16_t product = (uint16_t)((uint16_t)(RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_HEIGHT)) * scale) + 50);
    uint16_t height = product / 100;
    set_far_word(rectangle, 10, height);
    set_far_word(rectangle, 4, (uint16_t)(x - (int16_t)(width >> 1)));
    uint16_t top = (uint16_t)(y - height + 1);
    set_far_word(rectangle, 6, top);
    DX = product % 100;
    CX = 100;
    BX = rectangle.offset;
    ES = rectangle.segment;
    DS = DATA_SEGMENT;
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return top;
}

/* ---- terrain tiles (TERRAIN.SS in memory: 16x16 pixels a tile, 256 bytes each) ---- */

/* The tile shown for a terrain sprite number (the forests' and some others' are elsewhere). */
static uint16_t terrain_tile_index(uint16_t sprite)
{
    if (sprite == 0x11 || sprite == 9)
        return 8;
    if ((int16_t)sprite >= 8)
        return (uint16_t)(sprite - 15);
    return sprite;
}

NATIVE_FAR uint16_t terrain_tile_sheet_index_native(uint16_t sprite)
{
    uint16_t index = terrain_tile_index(sprite);
    set_arg_far(0, index);  /* (in its argument, in the call's frame, as the original) */
    return index;
}

/* A tile drawn at zoom (0 full size, each level half the size, sampling the middle of each
 * square of pixels left out). Full size: its top left at (x, y); scaled: centred on x with its
 * bottom row at y (the original moves its arguments there). With behind, only over pixels of
 * colour 0. The offsets are 16-bit, as in the original: nothing is clipped. */
static void draw_terrain_tile(FarPointer sheet, uint16_t tile, uint16_t surface_record_offset, int16_t *x, int16_t *y,
                              int scaled, uint8_t zoom, int behind)
{
    Surface surface = surface_record(DS, surface_record_offset);
    if (scaled) {
        int16_t size = (int16_t)(16 >> (zoom & 31));
        *y = (int16_t)(*y - (size - 1));
        *x = (int16_t)(*x - (size >> 1));
    }
    render_terrain_tile(&surface, sheet, tile, *x, *y, scaled, zoom, behind);
}

/* (surface_at: the surface record's near pointer; the tile number goes through
 * terrain_tile_sheet_index, in the argument; the scaled ones move x and y in theirs: in the call's
 * frame, as the original) */
static void terrain_tile(FarPointer sheet, uint16_t sprite, uint16_t surface_at, int16_t x, int16_t y, int scaled,
                         uint16_t zoom, int behind)
{
    uint16_t tile = terrain_tile_index(sprite);
    set_arg_far(2, tile);
    draw_terrain_tile(sheet, tile, surface_at, &x, &y, scaled, (uint8_t)zoom, behind);
    if (scaled) {
        set_arg_far(4, (uint16_t)x);
        set_arg_far(5, (uint16_t)y);
    }
}

NATIVE_FAR void terrain_tile_draw_native(FarPointer sheet, uint16_t tile, uint16_t surface_at, int16_t x, int16_t y)
{
    terrain_tile(sheet, tile, surface_at, x, y, 0, 0, 0);
}

NATIVE_FAR void terrain_tile_draw_behind_native(FarPointer sheet, uint16_t tile, uint16_t surface_at, int16_t x, int16_t y)
{
    terrain_tile(sheet, tile, surface_at, x, y, 0, 0, 1);
}

NATIVE_FAR void terrain_tile_draw_scaled_native(FarPointer sheet, uint16_t tile, uint16_t surface_at, int16_t x, int16_t y, uint16_t zoom)
{
    terrain_tile(sheet, tile, surface_at, x, y, 1, zoom, 0);
}

NATIVE_FAR void terrain_tile_draw_scaled_behind_native(FarPointer sheet, uint16_t tile, uint16_t surface_at, int16_t x, int16_t y, uint16_t zoom)
{
    terrain_tile(sheet, tile, surface_at, x, y, 1, zoom, 1);
}

/* ---- text (.FF fonts: docs/FORMATS.md) ---- */

enum {
    FONT_COLORS = 0x269e,   /* 4 bytes: the colours of a glyph's pixel values 0-3 (0xff: transparent) */
    FONT_WIDTHS = 2,        /* in a font: the width of each character from 1 */
};

/* The colours (chars) of a glyph's pixel values 0 to 3. Returns what the original leaves in AX. */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t font_set_colors_native(uint16_t background, uint16_t text, uint16_t colour2, uint16_t colour3)
{
    set_data_byte(FONT_COLORS, (uint8_t)background);
    set_data_byte(FONT_COLORS + 1, (uint8_t)text);
    set_data_byte(FONT_COLORS + 2, (uint8_t)colour2);
    set_data_byte(FONT_COLORS + 3, (uint8_t)colour3);
    CX = background;    /* (as the original leaves it) */
    return (uint16_t)((colour2 & 0xff00) | (colour3 & 0xff));
}

/* Draws the string with its top left at (x, y), `spacing` pixels between the characters, until
 * a character would go past the surface's right edge (or a character above 0x80). Rows above the
 * surface and below it are left out (not columns left of it). Returns the x after the last
 * character drawn. */
static uint16_t draw_text(const Surface *surface, FarPointer string, FarPointer font, int16_t x, int16_t y,
                          uint16_t spacing)
{
    /* the original copies the string to its stack frame (80 bytes, just below the colours) */
    uint8_t text[0x56 + 1];
    uint16_t length = 0;
    for (uint8_t c = 1; c && length < sizeof text - 1; length++)
        text[length] = c = far_byte(string, length);
    text[sizeof text - 1] = 0;
    uint8_t colors[4];
    for (int i = 0; i < 4; i++)
        colors[i] = length > 0x50 + i ? text[0x50 + i] : data_byte((uint16_t)(FONT_COLORS + i));
    uint16_t skipped_rows = 0;
    if (y < 0) {
        skipped_rows = (uint16_t)-y;
        y = 0;
    }
    int16_t rows_left = (int16_t)(far_byte(font, 0) - skipped_rows);
    if (rows_left < 0)
        rows_left = 0;
    uint8_t rows = (uint8_t)rows_left;
    int16_t all_rows = (int8_t)rows;
    int16_t last = (int16_t)(all_rows + y - 1);
    if (last > (int16_t)(surface->height - 1)) {
        int16_t below = (int16_t)(last - surface->height + 1);
        if (below > all_rows)
            below = all_rows;
        rows = (uint8_t)(rows - below);
    }
    if ((int8_t)rows <= 0)
        return 0;
    uint16_t start = surface_pixel_offset(surface, x, y);
    uint16_t row_length = (uint16_t)surface->width;
    if (length > 0x54)  /* (the row length goes in the frame over the copy's end) */
        text[0x54] = (uint8_t)row_length, text[0x55] = (uint8_t)(row_length >> 8);
    uint16_t position = start, right = (uint16_t)x;
    for (const uint8_t *c = text;; c++) {
        uint8_t character = (uint8_t)(*c - 1);
        if (character & 0x80)
            break;
        uint8_t width = far_byte(font, (uint16_t)(FONT_WIDTHS + character));
        if (width) {
            right = (uint16_t)(right + width);
            if (right > row_length)
                break;
            render_glyph(surface, font, character, (int16_t)(x + (int16_t)(uint16_t)(position - start)), y,
                         skipped_rows, rows, colors);
            int16_t advance = (int8_t)width;
            if (advance) {
                position = (uint16_t)(position + advance + spacing);
                right = (uint16_t)(right + spacing);
            }
        }
    }
    return (uint16_t)(x + (uint16_t)(position - start));
}

/* (surface_at: the surface record's near pointer) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t font_draw_text_native(int16_t x, int16_t y, uint16_t surface_at, uint16_t spacing, FarPointer string, FarPointer font)
{
    Surface surface = surface_record(DS, surface_at);
    return draw_text(&surface, string, font, x, y, spacing);
}

/* ---- the VGA ---- */

/* Copies a rectangle of the surface to the VGA memory (mode 13h: 320 bytes a row). */
NATIVE_FAR void surface_copy_to_vga_native(FarPointer record, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width, uint16_t height)
{
    Surface surface = surface_record(record.segment, record.offset);
    render_show(&surface, x, y, to_x, to_y, width, height);
}
