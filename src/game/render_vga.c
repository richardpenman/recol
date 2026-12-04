/* The 8-bit renderer (renderer.h, docs/RENDERER.md): colour numbers written into the game's
 * surfaces as the original's routines (segments 0a4e-0c56, 0101, 0d11) write them, and the HD
 * layer's shadows kept beside them (hd.h).
 *
 * All the knowledge of where a pixel lives is here. The surfaces in the emulated memory are
 * addressed exactly as the original addresses them, including its quirks: the routines keep 16-bit
 * offsets, so
 *  - a pixel's address (surface_pixel_address) wraps its offset at 64K,
 *  - the rectangle routines normalise the pointer and then keep the offset below 0x8000 by
 *    moving the segment after each row (Cursor: the same pixels as a linear address),
 *  - the sprite drawers do the same with 0x7000.
 * The host surfaces of the resizable screen (a record whose segment is HOST_SEGMENT) are clipped to
 * the size their record gives. */
#include "renderer.h"
#include "dos/machine.h"
#include "hd.h"

#include <string.h>

/* ---- host surfaces ---- */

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

/* ---- the emulated memory's surfaces ---- */

/* The offset of pixel (x, y), as surface_pixel_address computes it (in the pixels' segment). */
static uint16_t pixel_offset(const Surface *surface, int16_t x, int16_t y)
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
    uint16_t offset = pixel_offset(surface, x, y);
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

/* ---- rectangles and pixels ---- */

static void vga_fill(const Surface *surface, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    if (is_host(surface)) {
        host_fill(surface, x, y, width, height, colour);
        return;
    }
    Cursor row = surface_cursor(surface, x, y);
    uint16_t skip = (uint16_t)(surface->width - width);
    for (uint16_t rows = (uint16_t)height; rows; rows--) {
        fill_row(row, (uint16_t)width, colour);
        cursor_advance(&row, (uint16_t)(width + skip));
    }
}

static void vga_copy(const Surface *to, int16_t to_x, int16_t to_y, const Surface *from, int16_t from_x, int16_t from_y,
                     uint16_t width, uint16_t height)
{
    if (is_host(to) || is_host(from)) {
        host_blit(to, to_x, to_y, from, from_x, from_y, width, height);
        return;
    }
    Cursor source = surface_cursor(from, from_x, from_y), destination = surface_cursor(to, to_x, to_y);
    uint16_t source_skip = (uint16_t)(from->width - width), destination_skip = (uint16_t)(to->width - width);
    for (; height; height--) {
        copy_row(destination, source, width);
        cursor_advance(&source, (uint16_t)(width + source_skip));
        cursor_advance(&destination, (uint16_t)(width + destination_skip));
    }
}

static void vga_set_pixel(const Surface *surface, int16_t x, int16_t y, uint8_t colour)
{
    if (is_host(surface)) {
        host_put(surface, x, y, colour);
    } else {
        *memory_at(surface->segment, pixel_offset(surface, x, y)) = colour;
        hd_plain(memory_at(surface->segment, pixel_offset(surface, x, y)), 1);
    }
}

static void vga_put_pixel(const Surface *surface, int16_t x, int16_t y, uint8_t colour)
{
    if (is_host(surface))
        host_put(surface, x, y, colour);
    else if (x >= 0 && y >= 0 && x < surface->width && y < surface->height) {
        *any_pixel(surface, x, y) = colour;
        hd_plain(any_pixel(surface, x, y), 1);
    }
}

static uint8_t vga_get_pixel(const Surface *surface, int16_t x, int16_t y)
{
    if (is_host(surface))
        return host_inside(surface, x, y) ? *host_pixel(surface, x, y) : 0;
    return *memory_at(surface->segment, pixel_offset(surface, x, y));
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

static void vga_horizontal_line(const Surface *surface, int16_t left, int16_t right, int16_t y, uint8_t colour)
{
    if (is_host(surface)) {
        if (right >= left)
            host_fill(surface, left, y, right - left + 1, 1, colour);
        return;
    }
    uint16_t start = (uint16_t)(surface->width * y + left);
    draw_run(surface->segment, (uint16_t)(start + surface->offset), 1, (uint16_t)(right - left + 1), colour);
}

/* (the original forgets the pixels' offset, 0 for the game's surfaces) */
static void vga_vertical_line(const Surface *surface, int16_t x, int16_t top, int16_t bottom, uint8_t colour)
{
    if (is_host(surface)) {
        if (bottom >= top)
            host_fill(surface, x, top, 1, bottom - top + 1, colour);
        return;
    }
    uint16_t start = (uint16_t)(surface->width * top + x);
    draw_run(surface->segment, start, (uint16_t)surface->width, (uint16_t)(bottom - top + 1), colour);
}

/* ---- sprites (.SS: docs/FORMATS.md) ---- */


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
        if (!keep || ((uint16_t)source < SPRITE_KEEP_SIZE && keep[(uint16_t)source])) {       \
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
            if ((uint16_t)source >= SPRITE_KEEP_SIZE || !drawing->keep[(uint16_t)source]) {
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

static void vga_sprite(const Surface *surface, const RenderSprite *sprite)
{
    SpriteFrame frame = sprite_frame(sprite->sheet, sprite->index);
    SpriteDrawing drawing = {0};
    drawing.one_colour = sprite->silhouette >= 0;
    drawing.colour = (uint8_t)(sprite->silhouette >= 0 ? sprite->silhouette : 0);
    drawing.behind = sprite->behind;
    int16_t width = frame.width, height = frame.height;
    uint8_t keep[SPRITE_KEEP_SIZE];
    if (sprite->scaled) {
        sprite_scale_keep(frame, sprite->scale, keep, &width, &height);
        drawing.keep = keep;
        drawing.source_rows = frame.height;
    }
    hd_sprite_setup(&drawing, sprite->sheet, sprite->index, frame, width, height);
    draw_sprite_at(&drawing, surface, frame.rows, sprite->index & 0x8000, sprite->x, sprite->y, width, height);
}

/* ---- terrain tiles (TERRAIN.SS in memory: 16x16 pixels a tile, 256 bytes each) ---- */

/* Nothing is clipped on an emulated surface: the offsets are 16-bit, as in the original. */
static void vga_terrain_tile(const Surface *surface, FarPointer sheet, uint16_t tile, int16_t x, int16_t y, int scaled,
                             uint8_t zoom, int behind)
{
    int16_t size = 16;
    uint16_t step = 1, row_step = 16;
    uint16_t source = (uint16_t)(((tile & 0xff) << 8) + sheet.offset);
    if (scaled) {
        size = (int16_t)(16 >> (zoom & 31));
        step = (uint16_t)(1u << (zoom & 31));
        row_step = (uint16_t)(16u << (zoom & 31));
        uint16_t middle = (uint16_t)((int16_t)step >> 1);
        source = (uint16_t)(source + middle + (uint16_t)(middle << 4));
    }
    if (is_host(surface)) {
        uint32_t from = (uint32_t)sheet.segment << 4;
        for (int row = 0; row < size; row++, source = (uint16_t)(source + row_step)) {
            uint16_t pixel = source;
            int column_x = x;
            for (int column = 0; column < size; column++) {
                int inside = host_inside(surface, column_x, y + row);
                if (!behind || (inside && *host_pixel(surface, column_x, y + row) == 0)) {
                    if (inside) {
                        hd_copy(host_pixel(surface, column_x, y + row), &mem[from + pixel], 1);
                        *host_pixel(surface, column_x, y + row) = mem[from + pixel];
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
    uint16_t destination = pixel_offset(surface, x, y);
    uint16_t skip = (uint16_t)(surface->width - size);
    uint32_t to = (uint32_t)surface->segment << 4, from = (uint32_t)sheet.segment << 4;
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

/* ---- text (.FF fonts: docs/FORMATS.md) ---- */

enum {
    FONT_WIDTHS = 2,        /* in a font: the width of each character from 1 */
    FONT_GLYPHS = 0x82,     /* the offsets (in the font's segment) of their glyphs */
};

/* (On an emulated surface the rows are 16-bit offsets from the glyph's first pixel, as the
 * original steps them.) */
static void vga_glyph(const Surface *surface, FarPointer font, uint8_t character, int16_t x, int16_t y,
                      uint16_t skipped_rows, uint8_t rows, const uint8_t colours[4])
{
    uint8_t width = far_byte(font, (uint16_t)(FONT_WIDTHS + character));
    uint16_t glyph = RW(font.segment, (uint16_t)(font.offset + FONT_GLYPHS + 2 * character));
    if (skipped_rows)
        glyph = (uint16_t)(glyph + skipped_rows * (((width - 1) >> 2) + 1));
    uint32_t to = (uint32_t)surface->segment << 4, glyphs = (uint32_t)font.segment << 4;
    uint16_t row_length = (uint16_t)surface->width;
    int host = is_host(surface);
    uint16_t row = pixel_offset(surface, x, y);
    int host_y = y;
    for (;;) {
        uint16_t pixel = row;
        int column_x = x;
        uint8_t bits = mem[glyphs + glyph++], in_byte = 4, columns = width;
        for (;;) {
            uint8_t color = colours[bits >> 6];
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
        if (--rows == 0)
            break;
        row = (uint16_t)(row + row_length);
        host_y++;
    }
}

/* ---- pictures and sprite sets ---- */

/* (read at the original's address of (x, y), whatever the surface) */
static int vga_picture_read(const Surface *surface, int16_t x, int16_t y, int16_t width, int16_t height,
                            const char *name, int (*read)(FarPointer to, void *context), void *context)
{
    FarPointer at = far_pointer(surface->segment, pixel_offset(surface, x, y));
    int result = read(at, context);
    if (result)
        hd_picture_loaded(name, &mem[LIN(at.segment, at.offset)], width, height);
    return result;
}

static void vga_sprite_set_loaded(FarPointer sheet, const char *name)
{
    hd_sheet_loaded(LIN(sheet.segment, sheet.offset), name);
}

/* ---- the display ---- */

enum { VGA_SEGMENT = 0xa000, VGA_WIDTH = 320 };

/* An emulated surface's rectangle to the VGA memory (mode 13h: 320 bytes a row); a host one's to
 * the map mode's display. */
static void vga_show(const Surface *surface, uint16_t x, uint16_t y, uint16_t to_x, uint16_t to_y, uint16_t width,
                     uint16_t height)
{
    if (is_host(surface)) {
        wide_show(surface, (int16_t)x, (int16_t)y, (int16_t)to_x, (int16_t)to_y, (int16_t)width, (int16_t)height);
        return;
    }
    uint32_t first_row = (uint32_t)y * (uint16_t)surface->width;
    Cursor source = {(uint16_t)(surface->segment + (uint16_t)(first_row >> 4)),
                     (uint16_t)(surface->offset + (first_row & 15) + x)};
    Cursor destination = {VGA_SEGMENT, (uint16_t)(to_x + VGA_WIDTH * to_y)};
    uint16_t source_skip = (uint16_t)(surface->width - width), destination_skip = (uint16_t)(VGA_WIDTH - width);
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
}

/* ---- recolouring (surface_replace_color) ---- */

static int vga_recolour(const Surface *surface, int16_t x, int16_t y, uint16_t width, uint16_t rows, uint8_t from,
                        uint8_t to)
{
    Cursor row = surface_cursor(surface, x, y);
    uint16_t skip = (uint16_t)(surface->width - width);
    uint32_t count = width ? width : 0x10000;
    int last = -1;
    for (; rows; rows--) {
        for (uint32_t i = 0; i < count; i++) {
            uint8_t *pixel = memory_at(row.segment, (uint16_t)(row.offset + i));
            last = *pixel;
            if (*pixel == from) {
                *pixel = to;
                hd_recolour(pixel, from, to);
            }
        }
        cursor_advance(&row, (uint16_t)(width + skip));
    }
    return last;
}

/* ---- copies at the original's offsets ---- */

static void vga_copy_pixel(const Surface *to, uint16_t to_offset, const Surface *from, uint16_t from_offset)
{
    uint8_t *destination = memory_at(to->segment, (uint16_t)(to->offset + to_offset));
    const uint8_t *source = memory_at(from->segment, (uint16_t)(from->offset + from_offset));
    hd_copy(destination, source, 1);
    *destination = *source;
}

static void vga_copy_offset_rows(const Surface *to, const Surface *from, uint16_t width, uint16_t height)
{
    uint16_t to_offset = to->offset, from_offset = from->offset;
    for (; height; height--) {
        for (uint16_t i = 0; i < width; i++) {
            uint8_t *destination = memory_at(to->segment, (uint16_t)(to_offset + i));
            const uint8_t *source = memory_at(from->segment, (uint16_t)(from_offset + i));
            hd_copy(destination, source, 1);
            *destination = *source;
        }
        from_offset = (uint16_t)(from_offset + from->width);
        to_offset = (uint16_t)(to_offset + to->width);
    }
}

/* ---- the mouse pointer ---- */

static uint8_t vga_pointer_compose(const Surface *composed, const Surface *under, const Surface *image)
{
    uint8_t value = 0;
    for (uint16_t i = 0; i < 0x100; i++) {
        const uint8_t *top = memory_at(image->segment, (uint16_t)(image->offset + i));
        const uint8_t *below = memory_at(under->segment, (uint16_t)(under->offset + i));
        uint8_t *out = memory_at(composed->segment, (uint16_t)(composed->offset + i));
        value = *top;
        if (value == 0xff)
            value = *below;
        *out = value;
        if (hd_n) {     /* (the HD layer: the image's HD pixels over what is under it) */
            hd_copy(out, below, 1);
            hd_overlay(out, top, 0xff);
        }
    }
    return value;
}

static void vga_pointer_cover(int x, int y, int w, int h, const Surface *under)
{
    hd_pointer_cover(x, y, w, h, under ? &mem[LIN(under->segment, under->offset)] : NULL, 16);
}

/* ---- the map mode's reductions ---- */

/* A pixel of either kind of surface inside it, or NULL. */
static uint8_t *pixel_inside(const Surface *surface, int x, int y)
{
    if (x < 0 || y < 0 || y >= surface->height || x >= surface->width)
        return NULL;
    if (surface->host)
        return surface->host + (int32_t)y * surface->stride + x;
    if (surface->segment != HOST_SEGMENT)
        return &mem[(LIN(surface->segment, surface->offset) + (uint32_t)(y * surface->width + x)) %
                    (MEM_SIZE + 0x10000)];
    return NULL;
}

static void vga_reduce_pixel(const Surface *to, int16_t x, int16_t y, const Surface *from, int pick_x, int pick_y,
                             int x0, int y0, int x1, int y1)
{
    uint8_t *p = pixel_inside(to, x, y);
    if (!p)
        return;
    const uint8_t *pick = from->host + (int32_t)pick_y * from->stride + pick_x;
    *p = *pick;
    if (hd_n)       /* (its HD block from the full-size pixels it stands for) */
        hd_reduce_pixel(p, from->host, from->stride, x0, y0, x1, y1, pick);
}

static void vga_reduce_sprite_pixel(const Surface *to, int16_t x, int16_t y, const Surface *on_black,
                                    const Surface *on_white, int pick_x, int pick_y, int x0, int y0, int x1, int y1)
{
    int32_t at = (int32_t)pick_y * on_black->stride + pick_x;
    int drawn = on_black->host[at] == on_white->host[at];
    if (drawn)
        vga_put_pixel(to, x, y, on_black->host[at]);
    uint8_t *p = hd_n ? pixel_inside(to, x, y) : NULL;
    if (p)
        hd_reduce_sprite_pixel(p, on_black->host, on_white->host, on_black->stride, x0, y0, x1, y1, drawn);
}

/* ---- the saves under dialogs in temporary files ---- */

static void vga_area_row_saved(const Surface *from, int16_t x, int16_t y, int slot, int row, int rows, int bytes)
{
    hd_stash(slot, row, rows, memory_at(from->segment, pixel_offset(from, x, y)), bytes);
}

static void vga_area_row_restored(const Surface *to, int16_t x, int16_t y, int slot, int row, int bytes)
{
    hd_unstash(slot, row, memory_at(to->segment, pixel_offset(to, x, y)), bytes);
}

/* ---- targets ---- */

static void vga_host_target(uint8_t *pixels, size_t size) { hd_register(pixels, size); }
static void vga_host_target_gone(uint8_t *pixels) { hd_unregister(pixels); }

/* ---- the display and the palette ---- */

enum { VGA_MEMORY = 0xa0000 };

static void vga_display_write(int x, int y, const uint8_t *pixels, int count)
{
    uint8_t *to = &mem[VGA_MEMORY + y * VGA_WIDTH + x];
    memcpy(to, pixels, (size_t)count);
    hd_plain(to, (size_t)count);
}

static void vga_display_cleared(void)
{
    memset(&mem[VGA_MEMORY], 0, VGA_RENDERED);     /* (the screen and the pointer's save-under) */
    hd_plain(&mem[VGA_MEMORY], VGA_RENDERED);
}

enum { DAC_READ_INDEX = 0x3c7, DAC_WRITE_INDEX = 0x3c8, DAC_DATA = 0x3c9 };

static void vga_palette_write_index(uint8_t first) { port_out8(DAC_WRITE_INDEX, first); }
static void vga_palette_write(uint8_t value) { port_out8(DAC_DATA, value); }
static void vga_palette_read_index(uint8_t first) { port_out8(DAC_READ_INDEX, first); }
static uint8_t vga_palette_read(void) { return port_in8(DAC_DATA); }

static void vga_palette_load(const uint8_t palette[768])
{
    for (int i = 0; i < 768; i++)
        vga_dac[i] = palette[i] & 63;
    vga_dac_dirty = 1;
}

static void vga_init(void) { hd_init(); }
static int vga_presents(void) { return hd_n != 0; }

static int vga_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px,
                       int py, const uint8_t dac[768])
{
    return hd_present(pixels, width, height, stride, pointer, px, py, dac);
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
    .display_write = vga_display_write,
    .display_cleared = vga_display_cleared,
    .palette_write_index = vga_palette_write_index,
    .palette_write = vga_palette_write,
    .palette_read_index = vga_palette_read_index,
    .palette_read = vga_palette_read,
    .palette_load = vga_palette_load,
    .init = vga_init,
    .presents = vga_presents,
    .present = vga_present,
};

const Renderer *renderer = &renderer_vga;
