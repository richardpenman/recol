/* The resident drawing primitives (segments 0a4e-0c56, 0101, 0d11): rectangles, lines, copies
 * between surfaces, sprites (.SS), terrain tiles and text, on the game's surfaces.
 *
 * Every primitive works through the Surface helpers below, which hold all the knowledge of where
 * a pixel lives. For now the surfaces are in the emulated memory and the helpers reproduce the
 * original's addressing exactly, including its quirks: the routines keep 16-bit offsets, so
 *  - surface_pixel_address (and what uses it) wraps its offset at 64K,
 *  - the rectangle routines normalise the pointer and then keep the offset below 0x8000 by
 *    moving the segment after each row (Cursor: the same pixels as a linear address),
 *  - the sprite drawers do the same with 0x7000.
 * The assembly routines' unusual register conventions are documented at each entry. */
#include "game.h"
#include "hd.h"
#include "lift.h"

#include <string.h>

/* ---- surfaces ---- */

Surface surface_record(uint16_t segment, uint16_t offset)
{
    Surface surface;
    surface.height = (int16_t)RW(segment, offset);
    surface.width = (int16_t)RW(segment, (uint16_t)(offset + 2));
    surface.offset = RW(segment, (uint16_t)(offset + 4));
    surface.segment = RW(segment, (uint16_t)(offset + 6));
    surface.host = NULL;
    surface.stride = surface.width;
    if (surface.segment == HOST_SEGMENT) {
        int origin_x, origin_y;
        surface.host = host_surface_pixels(surface.offset, &surface.stride, &origin_x, &origin_y);
    }
    return surface;
}

/* ---- host surfaces: clipped to the size their record gives ---- */

static int is_host(const Surface *surface) { return surface->segment == HOST_SEGMENT; }

static inline uint8_t *host_pixel(const Surface *surface, int x, int y)
{
    return surface->host + (int32_t)y * surface->stride + x;
}

static int host_inside(const Surface *surface, int x, int y)
{
    return surface->host && x >= 0 && y >= 0 && x < surface->width && y < surface->height;
}

static void host_put(const Surface *surface, int x, int y, uint8_t colour)
{
    if (host_inside(surface, x, y)) {
        *host_pixel(surface, x, y) = colour;
        hd_plain(host_pixel(surface, x, y), 1);
    }
}

static void host_fill(const Surface *surface, int x, int y, int width, int height, uint8_t colour)
{
    if (!surface->host)
        return;
    if (x < 0) width += x, x = 0;
    if (y < 0) height += y, y = 0;
    if (x + width > surface->width) width = surface->width - x;
    if (y + height > surface->height) height = surface->height - y;
    for (int row = 0; row < height && width > 0; row++) {
        memset(host_pixel(surface, x, y + row), colour, (size_t)width);
        hd_plain(host_pixel(surface, x, y + row), (size_t)width);
    }
}

/* A pixel of either kind of surface, inside it (an emulated one's as a linear address: they are
 * at most 64K). */
static uint8_t *any_pixel(const Surface *surface, int x, int y)
{
    if (is_host(surface))
        return host_pixel(surface, x, y);
    return &mem[(LIN(surface->segment, surface->offset) + (uint32_t)(y * surface->width + x)) % (MEM_SIZE + 0x10000)];
}

void surface_put_pixel(const Surface *surface, int16_t x, int16_t y, uint8_t colour)
{
    if (is_host(surface))
        host_put(surface, x, y, colour);
    else if (x >= 0 && y >= 0 && x < surface->width && y < surface->height) {
        *any_pixel(surface, x, y) = colour;
        hd_plain(any_pixel(surface, x, y), 1);
    }
}

/* A copy between surfaces of which one or both are on the host: clipped to both. */
static void host_blit(const Surface *to, int to_x, int to_y, const Surface *from, int from_x, int from_y, int width,
                      int height)
{
    if ((is_host(to) && !to->host) || (is_host(from) && !from->host))
        return;
    if (from_x < 0) width += from_x, to_x -= from_x, from_x = 0;
    if (from_y < 0) height += from_y, to_y -= from_y, from_y = 0;
    if (to_x < 0) width += to_x, from_x -= to_x, to_x = 0;
    if (to_y < 0) height += to_y, from_y -= to_y, to_y = 0;
    if (from_x + width > from->width) width = from->width - from_x;
    if (to_x + width > to->width) width = to->width - to_x;
    if (from_y + height > from->height) height = from->height - from_y;
    if (to_y + height > to->height) height = to->height - to_y;
    if (width <= 0 || height <= 0)
        return;
    int same = to->host && to->host == from->host;
    if (same && to_y > from_y)      /* overlapping, moving down: from the bottom */
        for (int row = height - 1; row >= 0; row--) {
            hd_copy(any_pixel(to, to_x, to_y + row), any_pixel(from, from_x, from_y + row), (size_t)width);
            memmove(any_pixel(to, to_x, to_y + row), any_pixel(from, from_x, from_y + row), (size_t)width);
        }
    else
        for (int row = 0; row < height; row++) {
            hd_copy(any_pixel(to, to_x, to_y + row), any_pixel(from, from_x, from_y + row), (size_t)width);
            memmove(any_pixel(to, to_x, to_y + row), any_pixel(from, from_x, from_y + row), (size_t)width);
        }
}

/* A surface record passed by value: stack argument n onwards. */
static Surface surface_argument(int n) { return surface_record(SS, (uint16_t)(SP + 4 + 2 * n)); }

static int surface_has_pixels(const Surface *surface) { return (surface->segment | surface->offset) != 0; }
static int is_host(const Surface *surface);

/* The offset of pixel (x, y), as surface_pixel_address computes it (in the pixels' segment). */
static uint16_t surface_pixel_offset(const Surface *surface, int16_t x, int16_t y)
{
    return (uint16_t)(y * surface->width + surface->offset + x);
}

/* A byte of the emulated memory. */
static inline uint8_t *memory_at(uint16_t segment, uint16_t offset) { return &mem[LIN(segment, offset)]; }

/* A pointer as the rectangle routines step it: normalised (offset below 16), then after each row
 * moved by the row's length, the offset brought back below 0x8000 by adding 0x800 to the segment. */
typedef struct {
    uint16_t segment, offset;
} Cursor;

static Cursor surface_cursor(const Surface *surface, int16_t x, int16_t y)
{
    uint16_t offset = surface_pixel_offset(surface, x, y);
    Cursor cursor = {(uint16_t)(surface->segment + (offset >> 4)), (uint16_t)(offset & 15)};
    return cursor;
}

static void cursor_advance(Cursor *cursor, uint16_t bytes)
{
    cursor->offset = (uint16_t)(cursor->offset + bytes);
    if (cursor->offset & 0x8000) {
        cursor->offset -= 0x8000;
        cursor->segment += 0x800;
    }
}

static inline uint8_t *cursor_memory(Cursor cursor) { return memory_at(cursor.segment, cursor.offset); }

/* rep stosw / rep movsw (+ movsb) over n bytes: within a row the offset never wraps (rows start
 * below 0x8000). A copy is made a word at a time, which matters only when the two overlap. */
static void fill_row(Cursor to, uint16_t n, uint8_t colour)
{
    memset(cursor_memory(to), colour, n);
    hd_plain(cursor_memory(to), n);
}

static void copy_row(Cursor to, Cursor from, uint16_t n)
{
    uint8_t *destination = cursor_memory(to), *source = cursor_memory(from);
    hd_copy(destination, source, n);
    if (destination <= source || destination >= source + n) {
        memmove(destination, source, n);
        return;
    }
    uint16_t i = 0;
    for (; i + 1 < n; i += 2) {
        uint8_t low = source[i], high = source[i + 1];
        destination[i] = low;
        destination[i + 1] = high;
    }
    if (i < n)
        destination[i] = source[i];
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

LIFTED_FAR_POPPING(surface_clip_rectangle, 4) /* int (int *x in AX, int *y in DX, Surface *surface in BX,
                                                 int *height, int *width) */
{
    Surface surface = surface_record(DS, BX);
    uint16_t x_at = AX, y_at = DX, height_at = arg_far(0), width_at = arg_far(1);
    int16_t x = (int16_t)data_word(x_at), y = (int16_t)data_word(y_at);
    int16_t width = (int16_t)data_word(width_at), height = (int16_t)data_word(height_at);
    AX = (uint16_t)surface_clip(&surface, &x, &y, &width, &height);
    set_data_word(x_at, (uint16_t)x);
    set_data_word(y_at, (uint16_t)y);
    set_data_word(width_at, (uint16_t)width);
    set_data_word(height_at, (uint16_t)height);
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
    if (is_host(surface)) {
        host_fill(surface, x, y, width, *height, colour);
        return 1;
    }
    Cursor row = surface_cursor(surface, x, y);
    uint16_t skip = (uint16_t)(surface->width - width);
    for (uint16_t rows = (uint16_t)*height; rows; rows--) {
        fill_row(row, (uint16_t)width, colour);
        cursor_advance(&row, (uint16_t)(width + skip));
    }
    return 1;
}

LIFTED_FAR_POPPING(fill_rectangle, 12) /* int (int x in AX, int y in DX, int width in BX, char colour,
                                          int height, Surface) */
{
    Surface surface = surface_argument(2);
    int16_t height = (int16_t)arg_far(1);
    /* (enter 8: the result variable at bp - 8 is not set when nothing is left) */
    AX = draw_fill_rectangle(&surface, (int16_t)AX, (int16_t)DX, (int16_t)BX, &height, (uint8_t)arg_far(0),
                             RW(SS, (uint16_t)(SP - 10)));
    set_arg_far(1, (uint16_t)height);
}

LIFTED_FAR_POPPING(surface_fill, 8) /* int (char colour in AX, Surface) */
{
    Surface surface = surface_argument(0);
    int16_t height = surface.height;
    /* (fill_rectangle's frame starts 20 bytes below this one's) */
    AX = draw_fill_rectangle(&surface, 0, 0, surface.width, &height, (uint8_t)AX, RW(SS, (uint16_t)(SP - 28)));
}

/* Copies a width x height rectangle from one surface to another, unclipped. Returns 0, copying
 * nothing, when either has no pixels. */
static uint16_t draw_blit(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x,
                          int16_t from_y, uint16_t width, uint16_t height)
{
    if (!surface_has_pixels(from) || !surface_has_pixels(to))
        return 0;
    if (is_host(to) || is_host(from)) {
        host_blit(to, to_x, to_y, from, from_x, from_y, width, height);
        return 1;
    }
    Cursor source = surface_cursor(from, from_x, from_y), destination = surface_cursor(to, to_x, to_y);
    uint16_t source_skip = (uint16_t)(from->width - width), destination_skip = (uint16_t)(to->width - width);
    for (; height; height--) {
        copy_row(destination, source, width);
        cursor_advance(&source, (uint16_t)(width + source_skip));
        cursor_advance(&destination, (uint16_t)(width + destination_skip));
    }
    return 1;
}

LIFTED_FAR_POPPING(surface_blit, 22) /* int (int from_x in AX, int from_y in DX, int to_x in BX, int height,
                                        int width, int to_y, Surface to, Surface from) */
{
    Surface to = surface_argument(3), from = surface_argument(7);
    AX = draw_blit(&to, (int16_t)BX, (int16_t)arg_far(2), &from, (int16_t)AX, (int16_t)DX, arg_far(1), arg_far(0));
}

/* The same place in both. */
LIFTED_FAR_POPPING(surface_copy_rectangle, 18) /* int (int x in AX, int y in DX, int width in BX, int height,
                                                  Surface to, Surface from) */
{
    Surface to = surface_argument(1), from = surface_argument(5);
    AX = draw_blit(&to, (int16_t)AX, (int16_t)DX, &from, (int16_t)AX, (int16_t)DX, BX, arg_far(0));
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

LIFTED_FAR(surface_blit_tiled) /* (Surface to, Surface tile, int x, int y, int width, int height, int origin_x,
                                  int origin_y) */
{
    Surface to = surface_argument(0), tile = surface_argument(4);
    AX = draw_blit_tiled(&to, &tile, (int16_t)arg_far(8), (int16_t)arg_far(9), (int16_t)arg_far(10),
                         (int16_t)arg_far(11), (int16_t)arg_far(12), (int16_t)arg_far(13));
}

/* ---- pixels and lines ---- */

LIFTED_FAR(surface_pixel_address) /* char far *(int x in AX, int y in DX, Surface *surface in BX) */
{
    Surface surface = surface_record(DS, BX);
    uint16_t offset = surface_pixel_offset(&surface, (int16_t)AX, (int16_t)DX);
    CX = AX;
    return_long((uint32_t)surface.segment << 16 | offset);
}

LIFTED_FAR_POPPING(surface_set_pixel, 8) /* void (int x in AX, int y in DX, int colour in BX, Surface) */
{
    Surface surface = surface_argument(0);
    if (is_host(&surface)) {
        host_put(&surface, (int16_t)AX, (int16_t)DX, (uint8_t)BX);
    } else {
        *memory_at(surface.segment, surface_pixel_offset(&surface, (int16_t)AX, (int16_t)DX)) = (uint8_t)BX;
        hd_plain(memory_at(surface.segment, surface_pixel_offset(&surface, (int16_t)AX, (int16_t)DX)), 1);
    }
    AX = BX;
}

LIFTED_FAR_POPPING(surface_get_pixel, 8) /* char (int x in AX, int y in DX, Surface) */
{
    Surface surface = surface_argument(0);
    if (is_host(&surface)) {
        int16_t x = (int16_t)AX, y = (int16_t)DX;
        return_byte(host_inside(&surface, x, y) ? *host_pixel(&surface, x, y) : 0);
        return;
    }
    return_byte(*memory_at(surface.segment, surface_pixel_offset(&surface, (int16_t)AX, (int16_t)DX)));
}

/* A line of `count` pixels from `offset` (16-bit) in the segment, `step` apart. As loopne after
 * the step: a count of 0 is 65536, and the line stops where the offset wraps to 0. */
static void draw_run(uint16_t segment, uint16_t offset, uint16_t step, uint16_t count, uint8_t colour)
{
    do {
        *memory_at(segment, offset) = colour;
        hd_plain(memory_at(segment, offset), 1);
        offset = (uint16_t)(offset + step);
    } while (--count && offset);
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
    if (is_host(surface)) {
        if (right >= left)
            host_fill(surface, left, y, right - left + 1, 1, colour);
        return colour;
    }
    uint16_t start = (uint16_t)(surface->width * y + left);
    draw_run(surface->segment, (uint16_t)(start + surface->offset), 1, (uint16_t)(right - left + 1), colour);
    return (uint16_t)((start & 0xff00) | colour);
}

/* (the original forgets the pixels' offset, 0 for the game's surfaces) */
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
    if (is_host(surface)) {
        if (bottom >= top)
            host_fill(surface, x, top, 1, bottom - top + 1, colour);
        return colour;
    }
    uint16_t start = (uint16_t)(surface->width * top + x);
    draw_run(surface->segment, start, (uint16_t)surface->width, (uint16_t)(bottom - top + 1), colour);
    return (uint16_t)((start & 0xff00) | colour);
}

LIFTED_FAR_POPPING(surface_draw_horizontal_line, 10) /* (int left in AX, int right in DX, int y in BX,
                                                        char colour, Surface) */
{
    Surface surface = surface_argument(1);
    AX = draw_horizontal_line(&surface, (int16_t)AX, (int16_t)DX, (int16_t)BX, (uint8_t)arg_far(0));
}

LIFTED_FAR_POPPING(surface_draw_vertical_line, 10) /* (int x in AX, int top in DX, int bottom in BX,
                                                      char colour, Surface) */
{
    Surface surface = surface_argument(1);
    AX = draw_vertical_line(&surface, (int16_t)AX, (int16_t)DX, (int16_t)BX, (uint8_t)arg_far(0));
}

/* The corners in either order (the bottom put back in order in its argument). */
LIFTED_FAR_POPPING(draw_rectangle_outline, 12) /* (int left in AX, int top in DX, int right in BX, char colour,
                                                  int bottom, Surface) */
{
    Surface surface = surface_argument(2);
    int16_t left = (int16_t)AX, top = (int16_t)DX, right = (int16_t)BX, bottom = (int16_t)arg_far(1);
    uint8_t colour = (uint8_t)arg_far(0);
    if (right < left) {
        int16_t swap = left;
        left = right;
        right = swap;
    }
    if (bottom < top) {
        int16_t swap = top;
        top = bottom;
        bottom = swap;
        set_arg_far(1, (uint16_t)bottom);
    }
    draw_horizontal_line(&surface, left, right, top, colour);
    draw_horizontal_line(&surface, left, right, bottom, colour);
    draw_vertical_line(&surface, left, top, bottom, colour);
    AX = draw_vertical_line(&surface, right, top, bottom, colour);
}

/* ---- sprites (.SS: docs/FORMATS.md) ---- */

/* A sprite set in memory: after a 0x36-byte header, 12 bytes per frame: a far pointer to its
 * rows, then at +8 its width and at +10 its height. */
enum { SPRITE_FRAMES = 0x36, SPRITE_FRAME_SIZE = 12, SPRITE_FRAME_WIDTH = 8, SPRITE_FRAME_HEIGHT = 10 };
enum { SPRITE_END_OF_ROW = 0xff, SPRITE_RUN = 0xfe, SPRITE_PAIRS = 0xfd, SPRITE_TRANSPARENT = 0xfd };

typedef struct {
    FarPointer rows;            /* the row data */
    int16_t width, height;
} SpriteFrame;

/* The frame (its index's top bit: mirrored, which the caller handles). */
static SpriteFrame sprite_frame(FarPointer sheet, uint16_t index)
{
    uint16_t record = (uint16_t)(sheet.offset + (index & 0x7fff) * SPRITE_FRAME_SIZE + SPRITE_FRAMES);
    SpriteFrame frame;
    frame.rows = far_pointer(RW(sheet.segment, (uint16_t)(record + 2)), RW(sheet.segment, record));
    frame.width = (int16_t)RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_WIDTH));
    frame.height = (int16_t)RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_HEIGHT));
    return frame;
}

/* The visible part of `size` pixels from `position` on a surface of `limit` (the sprite
 * drawers' clipping): the first visible one, and the end. Returns the count visible. */
static int16_t clip_span(int16_t position, int16_t size, int16_t limit, int16_t *first, int16_t *end)
{
    int16_t visible = size, start = 0;
    int16_t last = (int16_t)(position + size - 1);
    if (position < 0) {
        visible = (int16_t)(visible + position);
        start = (int16_t)-position;
    }
    if (last > (int16_t)(limit - 1))
        visible = (int16_t)(visible - (int16_t)(last - (int16_t)(limit - 1)));
    *first = start;
    *end = (int16_t)(start + visible);
    return visible;
}

/* How a sprite is drawn on the surface, once placed and clipped. */
enum { KEEP_SIZE = 0x400 };     /* (sprite_draw_scaled's table: larger than any sprite) */

typedef struct {
    uint16_t segment, offset;       /* the first visible row's first visible pixel */
    uint16_t row_length;
    int16_t step;                   /* 1, or -1 mirrored */
    int16_t first_column, end_column;   /* the visible columns (in the drawn sprite) */
    int16_t first_row, end_row;         /* the visible rows */
    int one_colour;                 /* all the opaque pixels in `colour` */
    uint8_t colour;
    int behind;                     /* only over pixels of colour 0 (sprite_draw_behind) */
    const uint8_t *keep;            /* scaled: per source column and row, 0 if left out */
    int16_t source_rows;            /* scaled: the source's height */
    uint8_t *host_row;              /* on a host surface: the first visible row (offset: the column) */
    int32_t host_stride;
    int plain_shadows;              /* the HD layer on and no HD art: the pixels drawn are plain */
    const HdArt *art;               /* its HD art (at the size drawn), drawn after */
} SpriteDrawing;

/* The pixel data, read a byte at a time (lodsb: the offset wraps in its segment). */
typedef struct {
    uint32_t base;
    uint16_t offset;
} Reader;

static inline uint8_t read_byte(Reader *reader) { return mem[reader->base + reader->offset++]; }

static void skip_row(Reader *reader)
{
    while (read_byte(reader) != SPRITE_END_OF_ROW) {}
}

/* Draws one row; returns whether its end (FF) was read. */
static int draw_sprite_row(const SpriteDrawing *drawing, Reader *reader, uint8_t *base, uint16_t offset)
{
    int16_t column = 0, source = 0;     /* drawn column, source column */
    const uint8_t *keep = drawing->keep;
    int16_t first = drawing->first_column, end = drawing->end_column;
#define PIXEL(value)                                                                          \
    do {                                                                                      \
        if (!keep || ((uint16_t)source < KEEP_SIZE && keep[(uint16_t)source])) {              \
            if (column >= first && column < end) {                                            \
                if ((value) != SPRITE_TRANSPARENT && (!drawing->behind || base[offset] == 0)) { \
                    base[offset] = drawing->one_colour ? drawing->colour : (value);           \
                    if (drawing->plain_shadows)                                               \
                        hd_plain_run(&base[offset], 1);                                       \
                }                                                                             \
                offset = (uint16_t)(offset + drawing->step);                                  \
            }                                                                                 \
            column++;                                                                         \
        }                                                                                     \
        source++;                                                                             \
    } while (0)
    uint8_t mode = read_byte(reader);
    if (mode == SPRITE_END_OF_ROW)
        return 1;
    if (mode == SPRITE_PAIRS) {
        while (column < end) {
            uint8_t count = read_byte(reader);
            if (count == SPRITE_END_OF_ROW)
                return 1;
            uint8_t value = read_byte(reader);
            do
                PIXEL(value);
            while (--count);
        }
        return 0;
    }
    while (column < end) {
        uint8_t value = read_byte(reader);
        if (value == SPRITE_END_OF_ROW)
            return 1;
        if (value == SPRITE_RUN) {
            uint8_t count = read_byte(reader);
            value = read_byte(reader);
            do
                PIXEL(value);
            while (--count);
        } else
            PIXEL(value);
    }
    return 0;
#undef PIXEL
}

static void draw_sprite_rows(const SpriteDrawing *drawing, FarPointer rows)
{
    Reader reader = {(uint32_t)rows.segment << 4, rows.offset};
    uint16_t segment = drawing->segment, offset = drawing->offset;
    int16_t row = -1;
    for (int16_t source = 0;; source++) {
        if (drawing->keep) {
            if (source >= drawing->source_rows)
                return;
            if ((uint16_t)source >= KEEP_SIZE || !drawing->keep[(uint16_t)source]) {
                skip_row(&reader);
                continue;
            }
        }
        row++;
        if (row >= drawing->end_row)
            return;
        if (row < drawing->first_row) {
            skip_row(&reader);
            continue;
        }
        if (drawing->host_row) {
            if (!draw_sprite_row(drawing, &reader, drawing->host_row + (int32_t)(row - drawing->first_row) *
                                                       drawing->host_stride, offset))
                skip_row(&reader);
            continue;
        }
        if (!draw_sprite_row(drawing, &reader, &mem[(uint32_t)segment << 4], offset))
            skip_row(&reader);
        offset = (uint16_t)(offset + drawing->row_length);
        if (offset & 0x8000) {
            offset -= 0x7000;
            segment += 0x700;
        }
    }
}

/* The HD layer: the sprite's art over the pixels it covers (once the 8-bit sprite is drawn). */
static void hd_sprite_pass(const SpriteDrawing *drawing, const Surface *surface, int mirrored, int16_t x, int16_t y,
                           int16_t width)
{
    if (!drawing->art)
        return;
    for (int row = drawing->first_row; row < drawing->end_row; row++)
        for (int column = drawing->first_column; column < drawing->end_column; column++) {
            int at_x = mirrored ? x + width - 1 - column : x + column;
            hd_art_pixel(any_pixel(surface, at_x, y + row), drawing->art, column, row, drawing->behind,
                         drawing->one_colour ? drawing->colour : -1);
        }
}

/* The drawing's HD side: the sprite's art at the size drawn, else its pixels plain. */
static void hd_sprite_setup(SpriteDrawing *drawing, FarPointer sheet, uint16_t index, SpriteFrame frame, int16_t width,
                            int16_t height)
{
    if (!hd_n)
        return;
    const HdArt *art = hd_sprite_art(LIN(sheet.segment, sheet.offset), index, frame.width, frame.height);
    drawing->art = art ? hd_art_scaled(art, width, height) : NULL;
    drawing->plain_shadows = drawing->art == NULL;
}

/* Places the sprite (width x height as drawn) with its top left at (x, y), clips it and draws
 * it. */
static void draw_sprite_at(SpriteDrawing *drawing, const Surface *surface, FarPointer rows, int mirrored, int16_t x,
                           int16_t y, int16_t width, int16_t height)
{
    int16_t first, end;
    if (clip_span(x, width, surface->width, &first, &end) <= 0)
        return;
    int16_t start_x = (int16_t)(x + first);
    drawing->step = 1;
    drawing->first_column = first;
    drawing->end_column = end;
    if (mirrored) {
        drawing->step = -1;
        start_x = (int16_t)(x + width - 1 + end - width);
        drawing->first_column = (int16_t)(width - end);
        drawing->end_column = (int16_t)(width - first);
    }
    if (clip_span(y, height, surface->height, &drawing->first_row, &drawing->end_row) <= 0)
        return;
    if (is_host(surface)) {
        if (!surface->host)
            return;
        drawing->host_row = host_pixel(surface, 0, drawing->first_row + y);
        drawing->host_stride = surface->stride;
        drawing->offset = (uint16_t)start_x;
        draw_sprite_rows(drawing, rows);
        hd_sprite_pass(drawing, surface, mirrored, x, y, width);
        return;
    }
    /* down to the first visible row, a row at a time */
    uint16_t segment = surface->segment, offset = surface->offset, row_length = (uint16_t)surface->width;
    for (uint16_t rows_down = (uint16_t)(drawing->first_row + y); rows_down; rows_down--) {
        offset = (uint16_t)(offset + row_length);
        if (offset & 0x8000) {
            offset -= 0x7000;
            segment += 0x700;
        }
    }
    drawing->segment = segment;
    drawing->offset = (uint16_t)(offset + start_x);
    drawing->row_length = row_length;
    draw_sprite_rows(drawing, rows);
    hd_sprite_pass(drawing, surface, mirrored, x, y, width);
}

/* The sprite with its top left at (x, y), clipped to the surface; the index's top bit mirrors it
 * (left to right). With one_colour, its opaque pixels all in that colour. */
static void draw_sprite(const Surface *surface, FarPointer sheet, uint16_t index, int16_t x, int16_t y,
                        int one_colour, uint8_t colour, int behind)
{
    SpriteFrame frame = sprite_frame(sheet, index);
    SpriteDrawing drawing = {0};
    drawing.one_colour = one_colour;
    drawing.behind = behind;
    drawing.colour = colour;
    hd_sprite_setup(&drawing, sheet, index, frame, frame.width, frame.height);
    draw_sprite_at(&drawing, surface, frame.rows, index & 0x8000, x, y, frame.width, frame.height);
}

LIFTED_FAR_POPPING(sprite_draw, 6) /* void (int index in AX, int x in DX, Surface *surface in BX, int y,
                                      SpriteSet far *sheet) */
{
    Surface surface = surface_record(DS, BX);
    draw_sprite(&surface, arg_far_pointer(1), AX, (int16_t)DX, (int16_t)arg_far(0), 0, 0, 0);
    return_nothing();
}

/* A sprite's shape in one colour. */
LIFTED_FAR_POPPING(sprite_draw_silhouette, 8) /* void (int index in AX, int x in DX, Surface *surface in BX,
                                                 char colour, int y, SpriteSet far *sheet) */
{
    Surface surface = surface_record(DS, BX);
    draw_sprite(&surface, arg_far_pointer(2), AX, (int16_t)DX, (int16_t)arg_far(1), 1, (uint8_t)arg_far(0), 0);
    return_nothing();
}

/* The sprite scaled to `scale` percent (at most 100: pixels are left out), centred on x with its
 * bottom row at y. Returns the top row (the original keeps it in its argument). */
static int16_t draw_sprite_scaled(const Surface *surface, FarPointer sheet, uint16_t index, int16_t x, int16_t y,
                                  int16_t scale, int behind)
{
    SpriteFrame frame = sprite_frame(sheet, index);
    /* per source column (and row): drawn or left out, the error carried from one to the next */
    uint8_t keep[KEEP_SIZE] = {0};
    int16_t size = frame.width >= frame.height ? frame.width : frame.height;
    int16_t width = 0, height = 0;
    int16_t error = 50;
    int16_t i = 0;
    do {
        error = (int16_t)(error + scale);
        if (error >= 100) {
            if ((uint16_t)i < KEEP_SIZE)
                keep[i] = 0xff;
            error -= 100;
            if (i < frame.width)
                width++;
            if (i < frame.height)
                height++;
        }
        i++;
    } while (i < size);
    x = (int16_t)(x - (int16_t)((uint16_t)width >> 1));
    y = (int16_t)(y - height + 1);
    SpriteDrawing drawing = {0};
    drawing.keep = keep;
    drawing.source_rows = frame.height;
    drawing.behind = behind;
    hd_sprite_setup(&drawing, sheet, index, frame, width, height);
    draw_sprite_at(&drawing, surface, frame.rows, index & 0x8000, x, y, width, height);
    return y;
}

LIFTED_FAR_POPPING(sprite_draw_scaled, 8) /* void (int index in AX, int x in DX, Surface *surface in BX,
                                             int scale, int y, SpriteSet far *sheet) */
{
    Surface surface = surface_record(DS, BX);
    set_arg_far(1, (uint16_t)draw_sprite_scaled(&surface, arg_far_pointer(2), AX, (int16_t)DX, (int16_t)arg_far(1),
                                                (int16_t)arg_far(0), 0));
    return_nothing();
}

/* The same two drawn behind what is on the surface: only over its pixels of colour 0 (segments
 * 0d99 and 0dba). */
LIFTED_FAR_POPPING(sprite_draw_behind, 6) /* void (int index in AX, int x in DX, Surface *surface in BX, int y,
                                             SpriteSet far *sheet) */
{
    Surface surface = surface_record(DS, BX);
    draw_sprite(&surface, arg_far_pointer(1), AX, (int16_t)DX, (int16_t)arg_far(0), 0, 0, 1);
    return_nothing();
}

LIFTED_FAR_POPPING(sprite_draw_scaled_behind, 8) /* void (int index in AX, int x in DX, Surface *surface in BX,
                                                    int scale, int y, SpriteSet far *sheet) */
{
    Surface surface = surface_record(DS, BX);
    set_arg_far(1, (uint16_t)draw_sprite_scaled(&surface, arg_far_pointer(2), AX, (int16_t)DX, (int16_t)arg_far(1),
                                                (int16_t)arg_far(0), 1));
    return_nothing();
}

/* The rectangle a sprite scaled to `scale` percent covers, centred on x with its bottom row at y
 * (as sprite_draw_scaled places it): x, y, width and height into the record (+4 to +10). */
LIFTED_FAR_POPPING(sprite_scaled_rectangle, 10) /* void (int index in AX, int x in DX, int y in BX,
                                                   Rectangle far *rectangle, int scale, SpriteSet far *sheet) */
{
    PUSH(BP);
    BP = SP;
    PUSH(BX);
    PUSH(DX);
    PUSH(DI);
    PUSH(SI);
    int16_t x = (int16_t)DX, y = (int16_t)BX;
    FarPointer sheet = arg_far_pointer(3), rectangle = arg_far_pointer(0);
    uint16_t scale = arg_far(2);
    uint16_t record = (uint16_t)(AX * SPRITE_FRAME_SIZE + sheet.offset + SPRITE_FRAMES);
    /* (the products' high words dropped, as the original's) */
    uint16_t width = (uint16_t)((uint16_t)(RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_WIDTH)) * scale) + 50);
    width /= 100;
    set_far_word(rectangle, 8, width);
    uint16_t product = (uint16_t)((uint16_t)(RW(sheet.segment, (uint16_t)(record + SPRITE_FRAME_HEIGHT)) * scale) + 50);
    uint16_t height = product / 100;
    set_far_word(rectangle, 10, height);
    set_far_word(rectangle, 4, (uint16_t)(x - (int16_t)(width >> 1)));
    AX = (uint16_t)(y - height + 1);
    set_far_word(rectangle, 6, AX);
    DX = product % 100;
    CX = 100;
    BX = rectangle.offset;
    ES = rectangle.segment;
    DS = DATA_SEGMENT;
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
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

LIFTED_FAR(terrain_tile_sheet_index) /* int (int sprite) */
{
    AX = terrain_tile_index(arg_far(0));
    set_arg_far(0, AX);     /* (in its argument) */
}

/* A tile drawn at zoom (0 full size, each level half the size, sampling the middle of each
 * square of pixels left out). Full size: its top left at (x, y); scaled: centred on x with its
 * bottom row at y (the original moves its arguments there). With behind, only over pixels of
 * colour 0. The offsets are 16-bit, as in the original: nothing is clipped. */
static void draw_terrain_tile(FarPointer sheet, uint16_t tile, uint16_t surface_record_offset, int16_t *x, int16_t *y,
                              int scaled, uint8_t zoom, int behind)
{
    Surface surface = surface_record(DS, surface_record_offset);
    int16_t size = 16;
    uint16_t step = 1, row_step = 16;
    uint16_t source = (uint16_t)(((tile & 0xff) << 8) + sheet.offset);
    if (scaled) {
        size = (int16_t)(16 >> (zoom & 31));
        step = (uint16_t)(1u << (zoom & 31));
        *y = (int16_t)(*y - (size - 1));
        *x = (int16_t)(*x - (size >> 1));
        row_step = (uint16_t)(16u << (zoom & 31));
        uint16_t middle = (uint16_t)((int16_t)step >> 1);
        source = (uint16_t)(source + middle + (uint16_t)(middle << 4));
    }
    if (is_host(&surface)) {
        uint32_t from = (uint32_t)sheet.segment << 4;
        for (int row = 0; row < size; row++, source = (uint16_t)(source + row_step)) {
            uint16_t pixel = source;
            int column_x = *x;
            for (int column = 0; column < size; column++) {
                int inside = host_inside(&surface, column_x, *y + row);
                if (!behind || (inside && *host_pixel(&surface, column_x, *y + row) == 0)) {
                    if (inside) {
                        hd_copy(host_pixel(&surface, column_x, *y + row), &mem[from + pixel], 1);
                        *host_pixel(&surface, column_x, *y + row) = mem[from + pixel];
                    }
                    column_x++;
                    pixel = (uint16_t)(pixel + step);
                } else if (scaled) {
                    pixel = (uint16_t)(pixel + 1 + step);   /* (as the original) */
                } else {
                    column_x++;
                    pixel++;
                }
            }
        }
        return;
    }
    uint16_t destination = surface_pixel_offset(&surface, *x, *y);
    uint16_t skip = (uint16_t)(surface.width - size);
    uint32_t to = (uint32_t)surface.segment << 4, from = (uint32_t)sheet.segment << 4;
    uint16_t rows = (uint16_t)size;
    do {
        uint16_t pixel = source, columns = (uint16_t)size;
        do {
            if (!behind || mem[to + destination] == 0) {
                hd_copy(&mem[to + destination], &mem[from + pixel], 1);
                mem[to + destination] = mem[from + pixel];
                destination++;
                pixel = (uint16_t)(pixel + step);
            } else if (scaled) {
                pixel = (uint16_t)(pixel + 1 + step);   /* (the original's slip: not the destination) */
            } else {
                destination++;
                pixel++;
            }
        } while (--columns);
        source = (uint16_t)(source + row_step);
        destination = (uint16_t)(destination + skip);
    } while (--rows);
}

/* (Surface *surface is a near pointer; the tile number goes through terrain_tile_sheet_index,
 * in the argument) */
static void lifted_terrain_tile(int scaled, int behind)
{
    uint16_t tile = terrain_tile_index(arg_far(2));
    set_arg_far(2, tile);
    int16_t x = (int16_t)arg_far(4), y = (int16_t)arg_far(5);
    draw_terrain_tile(arg_far_pointer(0), tile, arg_far(3), &x, &y, scaled, scaled ? (uint8_t)arg_far(6) : 0,
                      behind);
    if (scaled) {
        set_arg_far(4, (uint16_t)x);
        set_arg_far(5, (uint16_t)y);
    }
    return_nothing();
}

LIFTED_FAR(terrain_tile_draw) /* (SpriteSet far *sheet, int tile, Surface *, int x, int y) */
{
    lifted_terrain_tile(0, 0);
}

LIFTED_FAR(terrain_tile_draw_behind) { lifted_terrain_tile(0, 1); }
LIFTED_FAR(terrain_tile_draw_scaled) /* (SpriteSet far *sheet, int tile, Surface *, int x, int y, int zoom) */
{
    lifted_terrain_tile(1, 0);
}
LIFTED_FAR(terrain_tile_draw_scaled_behind) { lifted_terrain_tile(1, 1); }

/* ---- text (.FF fonts: docs/FORMATS.md) ---- */

enum {
    FONT_COLORS = 0x269e,   /* 4 bytes: the colours of a glyph's pixel values 0-3 (0xff: transparent) */
    FONT_WIDTHS = 2,        /* in a font: the width of each character from 1 */
    FONT_GLYPHS = 0x82,     /* the offsets (in the font's segment) of their glyphs */
};

LIFTED_FAR_POPPING(font_set_colors, 2) /* (char background in AX, char text in DX, char 2 in BX, char 3) */
{
    uint16_t stacked = arg_far(0);
    set_data_byte(FONT_COLORS, (uint8_t)AX);
    set_data_byte(FONT_COLORS + 1, (uint8_t)DX);
    set_data_byte(FONT_COLORS + 2, (uint8_t)BX);
    set_data_byte(FONT_COLORS + 3, (uint8_t)stacked);
    CX = AX;
    AX = (uint16_t)((BX & 0xff00) | (stacked & 0xff));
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
    uint32_t to = (uint32_t)surface->segment << 4, glyphs = (uint32_t)font.segment << 4;
    int host = is_host(surface);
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
            uint16_t glyph = RW(font.segment, (uint16_t)(font.offset + FONT_GLYPHS + 2 * character));
            if (skipped_rows)
                glyph = (uint16_t)(glyph + skipped_rows * (((width - 1) >> 2) + 1));
            uint16_t row = position;
            uint8_t rows_to_draw = rows;
            int host_x = x + (int16_t)(uint16_t)(position - start), host_y = y;
            for (;;) {
                uint16_t pixel = row;
                int column_x = host_x;
                uint8_t bits = mem[glyphs + glyph++], in_byte = 4, columns = width;
                for (;;) {
                    uint8_t color = colors[bits >> 6];
                    bits = (uint8_t)(bits << 2);
                    if (color != 0xff) {
                        if (host) {
                            host_put(surface, column_x, host_y, color);
                        } else {
                            mem[to + pixel] = color;
                            hd_plain(&mem[to + pixel], 1);
                        }
                    }
                    pixel++;
                    column_x++;
                    if (--columns == 0)
                        break;
                    if (--in_byte == 0) {
                        bits = mem[glyphs + glyph++];
                        in_byte = 4;
                    }
                }
                if (--rows_to_draw == 0)
                    break;
                row = (uint16_t)(row + row_length);
                host_y++;
            }
            int16_t advance = (int8_t)width;
            if (advance) {
                position = (uint16_t)(position + advance + spacing);
                right = (uint16_t)(right + spacing);
            }
        }
    }
    return (uint16_t)(x + (uint16_t)(position - start));
}

LIFTED_FAR_POPPING(font_draw_text, 10) /* int (int x in AX, int y in DX, Surface *surface in BX, int spacing,
                                          char far *string, Font far *font) */
{
    Surface surface = surface_record(DS, BX);
    AX = draw_text(&surface, arg_far_pointer(1), arg_far_pointer(3), (int16_t)AX, (int16_t)DX, arg_far(0));
}

/* ---- the VGA ---- */

enum { VGA_SEGMENT = 0xa000, VGA_WIDTH = 320 };

/* Copies a rectangle of the surface to the VGA memory (mode 13h: 320 bytes a row). */
LIFTED_FAR(surface_copy_to_vga) /* (Surface far *surface, int x, int y, int to_x, int to_y, int width,
                                   int height) */
{
    FarPointer record = arg_far_pointer(0);
    Surface surface = surface_record(record.segment, record.offset);
    uint16_t x = arg_far(2), y = arg_far(3), to_x = arg_far(4), to_y = arg_far(5);
    uint16_t width = arg_far(6), height = arg_far(7);
    if (is_host(&surface)) {
        wide_show(&surface, (int16_t)x, (int16_t)y, (int16_t)to_x, (int16_t)to_y, (int16_t)width, (int16_t)height);
        return_nothing();
        return;
    }
    uint32_t first_row = (uint32_t)y * (uint16_t)surface.width;
    Cursor source = {(uint16_t)(surface.segment + (uint16_t)(first_row >> 4)),
                     (uint16_t)(surface.offset + (first_row & 15) + x)};
    Cursor destination = {VGA_SEGMENT, (uint16_t)(to_x + VGA_WIDTH * to_y)};
    uint16_t source_skip = (uint16_t)(surface.width - width), destination_skip = (uint16_t)(VGA_WIDTH - width);
    for (; height && width; height--) {
        if ((uint32_t)source.offset + width <= 0x10000 && (uint32_t)destination.offset + width <= 0x10000) {
            hd_copy(cursor_memory(destination), cursor_memory(source), width);
            memcpy(cursor_memory(destination), cursor_memory(source), width);
        } else {    /* (the offsets wrap in their segments) */
            for (uint16_t i = 0; i < width; i++) {
                hd_copy(memory_at(destination.segment, (uint16_t)(destination.offset + i)),
                        memory_at(source.segment, (uint16_t)(source.offset + i)), 1);
                *memory_at(destination.segment, (uint16_t)(destination.offset + i)) =
                    *memory_at(source.segment, (uint16_t)(source.offset + i));
            }
        }
        if (width & 1)      /* (only the even widths' rows carry the segment) */
            source.offset = (uint16_t)(source.offset + width + source_skip);
        else
            cursor_advance(&source, (uint16_t)(width + source_skip));
        destination.offset = (uint16_t)(destination.offset + width + destination_skip);
    }
    return_nothing();
}
