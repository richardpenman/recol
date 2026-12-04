/* The HD renderer's pixels: the planes, the HD blocks and the HD frame (hd.h, docs/HD.md). The
 * drawing into the planes is render_core.c's, the renderer's table render_hd.c's, the art
 * hd_art.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/cpu.h"
#include "hd.h"
#include "platform/platform.h"

int hd_n;
static int NN;                  /* N * N: the HD pixels of a pixel */
uint8_t *hd_memory;

enum { PAGE_SHIFT = 12, PAGE = 1 << PAGE_SHIFT, MAX_REGIONS = 32 };

/* The planes: the emulated memory's (regions[0]: its surfaces addressed as the original addresses
 * them), the host targets' and the stashes'. The rich pixels' blocks are kept by pages of PAGE
 * pixels, made when one of their pixels becomes rich: a page holds PAGE * NN colours, then
 * PAGE * NN colour numbers. */
typedef struct {
    const uint8_t *key;     /* the game's memory it stands for (NULL: the renderer's own) */
    uint8_t *data;          /* the plane: a colour number per pixel */
    size_t size;
    uint8_t *rich;          /* 1: the pixel has an HD block */
    uint8_t **pages;
    size_t page_count;
    uint32_t *changes;      /* per page: counts the blocks' changes (the rows presented again) */
} Region;

static Region regions[MAX_REGIONS];
static int region_count;
static Region *last_region, *last_key_region;

static struct {
    int debug, smooth;
    unsigned long frames;
} S;

/* ---- regions ---- */

static void region_init(Region *r, const uint8_t *key, uint8_t *data, size_t size)
{
    r->key = key;
    r->data = data;
    r->size = size;
    r->rich = calloc(size, 1);
    r->page_count = (size + PAGE - 1) >> PAGE_SHIFT;
    r->pages = calloc(r->page_count, sizeof *r->pages);
    r->changes = calloc(r->page_count, sizeof *r->changes);
    if (!data || !r->rich || !r->pages || !r->changes) {
        fprintf(stderr, "recol: no memory for the HD renderer\n");
        exit(1);
    }
}

static void region_free(Region *r)
{
    for (size_t i = 0; i < r->page_count; i++)
        free(r->pages[i]);
    free(r->pages);
    free(r->changes);
    free(r->rich);
    if (r->data != hd_memory)
        free(r->data);
    memset(r, 0, sizeof *r);
}

/* A plane of `size` pixels for the memory at `key` (NULL: the renderer's own: a stash's), a copy of
 * what that memory holds (zeros without one). */
static uint8_t *region_add(const uint8_t *key, size_t size)
{
    if (region_count == MAX_REGIONS) {
        fprintf(stderr, "recol: HD renderer: too many targets\n");
        return NULL;
    }
    uint8_t *data = key ? malloc(size) : calloc(size, 1);
    if (data && key)
        memcpy(data, key, size);
    region_init(&regions[region_count++], key, data, size);
    return data;
}

static void region_remove(int i)
{
    region_free(&regions[i]);
    regions[i] = regions[--region_count];
    memset(&regions[region_count], 0, sizeof regions[region_count]);
    last_region = last_key_region = NULL;
}

void hd_register(uint8_t *data, size_t size)
{
    if (!hd_n || !data)
        return;
    hd_unregister(data);
    region_add(data, size);
}

void hd_unregister(uint8_t *data)
{
    for (int i = 1; i < region_count; i++)
        if (regions[i].key && regions[i].key == data) {
            region_remove(i);
            return;
        }
}

/* The region of a plane's pixel. */
static inline Region *region_of(const uint8_t *p)
{
    uintptr_t at = (uintptr_t)p;
    if (last_region && at - (uintptr_t)last_region->data < last_region->size)
        return last_region;
    for (int i = 0; i < region_count; i++)
        if (at - (uintptr_t)regions[i].data < regions[i].size)
            return last_region = &regions[i];
    return NULL;
}

uint8_t *hd_plane_of(const uint8_t *memory)
{
    uintptr_t at = (uintptr_t)memory;
    Region *r = last_key_region;
    if (!r || at - (uintptr_t)r->key >= r->size) {
        r = NULL;
        for (int i = 0; i < region_count; i++)
            if (regions[i].key && at - (uintptr_t)regions[i].key < regions[i].size) {
                r = last_key_region = &regions[i];
                break;
            }
    }
    return r ? r->data + (memory - r->key) : NULL;
}

static inline void touch(Region *r, size_t offset) { r->changes[offset >> PAGE_SHIFT]++; }

static inline void touch_range(Region *r, size_t offset, size_t n)
{
    if (!n)
        return;
    for (size_t page = offset >> PAGE_SHIFT; page <= (offset + n - 1) >> PAGE_SHIFT; page++)
        r->changes[page]++;
}

static uint8_t *page_of(Region *r, size_t offset)
{
    uint8_t **page = &r->pages[offset >> PAGE_SHIFT];
    if (!*page) {
        *page = malloc((size_t)PAGE * NN * 5);
        if (!*page) {
            fprintf(stderr, "recol: no memory for the HD renderer\n");
            exit(1);
        }
    }
    return *page;
}

static inline uint32_t *block_over(Region *r, size_t offset)
{
    return (uint32_t *)page_of(r, offset) + (offset & (PAGE - 1)) * NN;
}

static inline uint8_t *block_under(Region *r, size_t offset)
{
    return page_of(r, offset) + (size_t)PAGE * NN * 4 + (offset & (PAGE - 1)) * NN;
}

/* A pixel's block, plain or rich, into over/under. */
static void block_get(Region *r, size_t offset, uint32_t *over, uint8_t *under)
{
    if (r->rich[offset]) {
        memcpy(over, block_over(r, offset), (size_t)NN * 4);
        memcpy(under, block_under(r, offset), (size_t)NN);
    } else {
        memset(over, 0, (size_t)NN * 4);
        memset(under, r->data[offset], (size_t)NN);
    }
}

static void block_put(Region *r, size_t offset, const uint32_t *over, const uint8_t *under)
{
    memcpy(block_over(r, offset), over, (size_t)NN * 4);
    memcpy(block_under(r, offset), under, (size_t)NN);
    r->rich[offset] = 1;
    touch(r, offset);
}

void hd_forget(uint8_t *p, size_t n)
{
    Region *r = region_of(p);
    if (!r || !n)
        return;
    size_t offset = (size_t)(p - r->data);
    if (n > r->size - offset)
        n = r->size - offset;
    if (!memchr(r->rich + offset, 1, n))
        return;
    memset(r->rich + offset, 0, n);
    touch_range(r, offset, n);
    for (size_t page = offset >> PAGE_SHIFT; page <= (offset + n - 1) >> PAGE_SHIFT; page++) {
        size_t first = page << PAGE_SHIFT, length = r->size - first < PAGE ? r->size - first : PAGE;
        if (r->pages[page] && !memchr(r->rich + first, 1, length)) {
            free(r->pages[page]);
            r->pages[page] = NULL;
        }
    }
}

/* ---- the reference palette: what the art's colours are mixed with, and the fade ---- */

static uint32_t current_palette[256];   /* the DAC's colours, 0xAARRGGBB */
static uint8_t reference_dac[768];      /* the last palette not a dimmed copy of the one before */
static uint32_t reference_palette[256];
static int fade = 256;                  /* the DAC's brightness against the reference (256: full) */

static uint32_t dac_colour(const uint8_t *dac)
{
    uint32_t c = 0xff000000u;
    for (int k = 0; k < 3; k++) {
        uint32_t v = dac[k] & 63;
        c |= ((v << 2) | (v >> 4)) << (16 - 8 * k);
    }
    return c;
}

/* A DAC that is the reference dimmed (a fade: every colour scaled alike) gives the fade; any other
 * becomes the reference. */
static void palette_update(const uint8_t dac[768])
{
    static int known;
    long total = 0, reference_total = 0;
    for (int i = 0; i < 768; i++) {
        total += dac[i] & 63;
        reference_total += reference_dac[i] & 63;
    }
    int dimmed = 0;
    if (known && reference_total > 0 && total <= reference_total) {
        dimmed = 1;
        for (int i = 0; i < 768 && dimmed; i++) {
            long expected = (long)(reference_dac[i] & 63) * total, got = (long)(dac[i] & 63) * reference_total;
            long slack = reference_total * 3 + (long)(reference_dac[i] & 63) * total / 6;
            if (labs(expected - got) > slack)
                dimmed = 0;
        }
    }
    if (dimmed) {
        fade = (int)(total * 256 / reference_total);
    } else {
        memcpy(reference_dac, dac, 768);
        for (int i = 0; i < 256; i++)
            reference_palette[i] = dac_colour(dac + 3 * i);
        fade = 256;
        known = 1;
    }
    for (int i = 0; i < 256; i++)
        current_palette[i] = dac_colour(dac + 3 * i);
}

uint32_t hd_reference_colour(uint8_t index) { return reference_palette[index]; }

/* ---- the hooks ---- */

void hd_plain_run(uint8_t *p, size_t n)
{
    Region *r = region_of(p);
    if (!r)
        return;
    size_t offset = (size_t)(p - r->data);
    if (n > r->size - offset)
        n = r->size - offset;
    memset(r->rich + offset, 0, n);
    touch_range(r, offset, n);
}

void hd_copy_run(uint8_t *to, const uint8_t *from, size_t n)
{
    Region *rt = region_of(to);
    if (!rt)
        return;
    size_t to_offset = (size_t)(to - rt->data);
    if (n > rt->size - to_offset)
        n = rt->size - to_offset;
    Region *rf = region_of(from);
    size_t from_offset = rf ? (size_t)(from - rf->data) : 0;
    if (rf && n > rf->size - from_offset)
        n = rf->size - from_offset;
    if (!rf || !memchr(rf->rich + from_offset, 1, n)) {     /* (plain pixels copied) */
        memset(rt->rich + to_offset, 0, n);
        touch_range(rt, to_offset, n);
        return;
    }
    /* (in the order that keeps an overlapping copy right) */
    int backwards = rt == rf && to_offset > from_offset;
    for (size_t k = 0; k < n; k++) {
        size_t i = backwards ? n - 1 - k : k;
        if (rf->rich[from_offset + i]) {
            memmove(block_over(rt, to_offset + i), block_over(rf, from_offset + i), (size_t)NN * 4);
            memmove(block_under(rt, to_offset + i), block_under(rf, from_offset + i), (size_t)NN);
            rt->rich[to_offset + i] = 1;
        } else {
            rt->rich[to_offset + i] = 0;
        }
        touch(rt, to_offset + i);
    }
}

enum { STASH_SLOTS = 10 };
static struct {
    uint8_t *data;
    size_t size;
    int row_bytes;
} stash[STASH_SLOTS];

void hd_stash(int slot, int row, int rows, const uint8_t *p, int n)
{
    if (!hd_n || slot < 0 || slot >= STASH_SLOTS || n <= 0 || rows <= 0 || row < 0 || row >= rows)
        return;
    if (row == 0) {
        size_t size = (size_t)rows * n;
        if (size > stash[slot].size) {
            for (int i = 1; i < region_count; i++)
                if (stash[slot].data && regions[i].data == stash[slot].data) {
                    region_remove(i);
                    break;
                }
            stash[slot].data = region_add(NULL, size);
            stash[slot].size = stash[slot].data ? size : 0;
        }
        stash[slot].row_bytes = n;
    }
    if (!stash[slot].data || n != stash[slot].row_bytes || (size_t)(row + 1) * n > stash[slot].size)
        return;
    uint8_t *to = stash[slot].data + (size_t)row * n;
    hd_copy_run(to, p, (size_t)n);
    memcpy(to, p, (size_t)n);
}

void hd_unstash(int slot, int row, uint8_t *p, int n)
{
    if (!hd_n || slot < 0 || slot >= STASH_SLOTS || !stash[slot].data || n != stash[slot].row_bytes ||
        row < 0 || (size_t)(row + 1) * n > stash[slot].size)
        return;
    hd_copy_run(p, stash[slot].data + (size_t)row * n, (size_t)n);
    memcpy(p, stash[slot].data + (size_t)row * n, (size_t)n);
}

static inline uint32_t over(uint32_t top, uint32_t bottom)
{
    uint32_t a = top >> 24;
    if (a == 255 || !bottom)
        return top;
    if (a == 0)
        return bottom;
    uint32_t keep = 255 - a, result = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        uint32_t t = (top >> shift) & 255, b = (bottom >> shift) & 255;
        uint32_t v = t + (b * keep + 127) / 255;
        result |= (v > 255 ? 255 : v) << shift;
    }
    return result;
}

void hd_recolour(uint8_t *p, uint8_t from, uint8_t to)
{
    Region *r = region_of(p);
    if (!r)
        return;
    size_t offset = (size_t)(p - r->data);
    if (!r->rich[offset])
        return;     /* (a plain pixel: its colour number is all there is) */
    uint32_t a = reference_palette[from], b = reference_palette[to];
    uint32_t *o = block_over(r, offset);
    uint8_t *u = block_under(r, offset);
    for (int k = 0; k < NN; k++) {
        uint32_t c = o[k], result = c & 0xff000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            uint32_t ca = (a >> shift) & 255, cb = (b >> shift) & 255, v = (c >> shift) & 255;
            uint32_t scaled = ca ? v * cb / ca : cb * (c >> 24) / 255;
            if (scaled > (c >> 24))
                scaled = c >> 24;
            result |= scaled << shift;
        }
        o[k] = result;
        if (u[k] == from)
            u[k] = to;
    }
    touch(r, offset);
}

void hd_overlay(uint8_t *p, const uint8_t *top, uint8_t see_through)
{
    Region *r = region_of(p), *rt = region_of(top);
    if (!r)
        return;
    size_t offset = (size_t)(p - r->data);
    if (!rt || !rt->rich[top - rt->data]) {
        if (*top != see_through) {
            r->rich[offset] = 0;
            touch(r, offset);
        }
        return;
    }
    size_t top_offset = (size_t)(top - rt->data);
    uint32_t block[64], below[64];
    uint8_t under[64], below_under[64];
    block_get(rt, top_offset, block, under);
    block_get(r, offset, below, below_under);
    for (int k = 0; k < NN; k++)
        if (under[k] == see_through) {
            block[k] = over(block[k], below[k]);
            under[k] = below_under[k];
        }
    block_put(r, offset, block, under);
}

void hd_art_pixel(uint8_t *p, uint8_t old, const HdArt *art, int x, int y, int behind, int silhouette)
{
    Region *r = region_of(p);
    if (!r || !art || x < 0 || y < 0 || x >= art->w || y >= art->h)
        return;
    size_t offset = (size_t)(p - r->data);
    uint8_t now = *p;
    int row_length = art->w * hd_n;
    const uint32_t *source = art->px + (size_t)y * hd_n * row_length + (size_t)x * hd_n;
    int covered = 0;
    for (int j = 0; j < hd_n && !covered; j++)
        for (int i = 0; i < hd_n; i++)
            if (source[(size_t)j * row_length + i] >> 24) {
                covered = 1;
                break;
            }
    if (!covered || (behind && old != 0)) {
        if (now != old) {
            r->rich[offset] = 0;
            touch(r, offset);
        }
        return;
    }
    uint32_t block[64];
    uint8_t under[64];
    if (r->rich[offset]) {
        block_get(r, offset, block, under);
    } else {    /* (what was there: the pixel's colour before the 8-bit sprite) */
        memset(block, 0, (size_t)NN * 4);
        memset(under, old, (size_t)NN);
    }
    uint32_t tint = silhouette >= 0 ? reference_palette[silhouette & 255] & 0xffffff : 0;
    for (int j = 0; j < hd_n; j++)
        for (int i = 0; i < hd_n; i++) {
            uint32_t c = source[(size_t)j * row_length + i];
            if (silhouette >= 0) {
                uint32_t a = c >> 24;
                c = a << 24;
                for (int shift = 0; shift < 24; shift += 8)
                    c |= (((tint >> shift) & 255) * a / 255) << shift;
            }
            block[j * hd_n + i] = over(c, block[j * hd_n + i]);
        }
    block_put(r, offset, block, under);
}

/* The HD pixels of the full-size area (x0..x1) x (y0..y1) of `from` averaged into a block (rich
 * or not). With `on_white` (a sprite drawn twice, on colour 0 and 255: zoom.c), what was not drawn
 * is see-through (the colour numbers 0 under part-covered HD pixels too); else all is opaque, a
 * colour number under a part-covered pixel taken as its colour. Returns whether any HD pixel was
 * covered. */
static int average_area(const uint8_t *from, const uint8_t *on_white, int32_t stride, int x0, int y0, int x1, int y1,
                        uint32_t *block, uint8_t *under)
{
    int span_x = (x1 - x0) * hd_n, span_y = (y1 - y0) * hd_n, covered = 0;
    for (int j = 0; j < hd_n; j++)
        for (int i = 0; i < hd_n; i++) {
            int sx0 = i * span_x / hd_n, sx1 = (i + 1) * span_x / hd_n;
            int sy0 = j * span_y / hd_n, sy1 = (j + 1) * span_y / hd_n;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            uint32_t sum[4] = {0, 0, 0, 0}, count = 0;
            int have_under = 0;
            under[j * hd_n + i] = 0;
            for (int sy = sy0; sy < sy1; sy++)
                for (int sx = sx0; sx < sx1; sx++) {
                    intptr_t at = (intptr_t)(y0 + sy / hd_n) * stride + x0 + sx / hd_n;
                    const uint8_t *q = from + at;
                    Region *rq = region_of(q);
                    uint32_t c = 0;
                    uint8_t u = *q;
                    int rich = 0;
                    if (rq) {
                        size_t qo = (size_t)(q - rq->data);
                        int k = (sy % hd_n) * hd_n + sx % hd_n;
                        if (rq->rich[qo]) {
                            c = block_over(rq, qo)[k];
                            u = block_under(rq, qo)[k];
                            rich = 1;
                        }
                    }
                    if (on_white) {
                        if (rich) {
                            if (u != 0 && (c >> 24) != 255)
                                c = over(c, reference_palette[u]);
                        } else {
                            c = *q == on_white[at] ? reference_palette[u] : 0;
                        }
                    } else if ((c >> 24) != 255) {
                        c = over(c, reference_palette[u]);
                    }
                    if (rich && (c >> 24))
                        covered = 1;
                    if (!have_under) {
                        under[j * hd_n + i] = u;
                        have_under = 1;
                    }
                    for (int k = 0; k < 4; k++)
                        sum[k] += (c >> (8 * k)) & 255;
                    count++;
                }
            uint32_t c = 0;
            for (int k = 0; k < 4; k++)
                c |= ((sum[k] + count / 2) / count) << (8 * k);
            block[j * hd_n + i] = c;
        }
    return covered;
}

static int area_has_rich(const uint8_t *from, int32_t stride, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y < y1; y++) {
        const uint8_t *row = from + (intptr_t)y * stride + x0;
        Region *r = region_of(row);
        if (r && memchr(r->rich + (row - r->data), 1, (size_t)(x1 - x0)))
            return 1;
    }
    return 0;
}

void hd_reduce_pixel(uint8_t *p, const uint8_t *from, int32_t stride, int x0, int y0, int x1, int y1,
                     const uint8_t *pick)
{
    Region *rt = region_of(p);
    if (!rt)
        return;
    size_t to_offset = (size_t)(p - rt->data);
    if (!area_has_rich(from, stride, x0, y0, x1, y1)) {
        rt->rich[to_offset] = 0;
        touch(rt, to_offset);
        return;
    }
    uint32_t block[64];
    uint8_t under[64];
    average_area(from, NULL, stride, x0, y0, x1, y1, block, under);
    block_put(rt, to_offset, block, under);
    (void)pick;
}

void hd_reduce_sprite_pixel(uint8_t *p, const uint8_t *on_black, const uint8_t *on_white, int32_t stride, int x0,
                            int y0, int x1, int y1, int drawn)
{
    Region *rt = region_of(p);
    if (!rt)
        return;
    size_t to_offset = (size_t)(p - rt->data);
    if (!area_has_rich(on_black, stride, x0, y0, x1, y1)) {
        if (drawn) {
            rt->rich[to_offset] = 0;
            touch(rt, to_offset);
        }
        return;
    }
    uint32_t block[64], below[64];
    uint8_t under[64], below_under[64];
    if (!average_area(on_black, on_white, stride, x0, y0, x1, y1, block, under) && !drawn)
        return;
    block_get(rt, to_offset, below, below_under);
    for (int k = 0; k < NN; k++)
        block[k] = over(block[k], below[k]);
    block_put(rt, to_offset, block, below_under);
}

/* ---- presenting ---- */

static uint32_t *frame;          /* the HD frame */
static int picture_shown;        /* a picture was shown in its place (hd_present_picture) */
static uint8_t *indexed;         /* the colour numbers it stands for */
static int frame_w, frame_h;

static inline uint32_t faded(uint32_t c)
{
    if (fade >= 256)
        return c;
    uint32_t result = c & 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8)
        result |= ((((c >> shift) & 255) * (uint32_t)fade) >> 8) << shift;
    return result;
}

/* The HD pixels of one pixel into the frame at out (rows `row` apart); with `see_through` (the
 * pointer), colour number 0xff under a part-covered HD pixel is what the frame has there. */
static void compose_pixel(Region *r, size_t offset, uint8_t colour, uint32_t *out, int row, int see_through)
{
    if (!r || !r->rich[offset]) {
        uint32_t c = current_palette[colour];
        for (int j = 0; j < hd_n; j++, out += row)
            for (int i = 0; i < hd_n; i++)
                out[i] = c;
        return;
    }
    const uint32_t *o = block_over(r, offset);
    const uint8_t *u = block_under(r, offset);
    for (int j = 0; j < hd_n; j++, out += row)
        for (int i = 0; i < hd_n; i++, o++, u++) {
            uint32_t c = *o, a = c >> 24;
            if (a == 255) {
                out[i] = faded(c) | 0xff000000u;
                continue;
            }
            uint32_t below = see_through && *u == 0xff ? out[i] : current_palette[*u];
            if (a == 0) {
                out[i] = below;
                continue;
            }
            uint32_t f = faded(c), keep = 255 - a, result = 0xff000000u;
            for (int shift = 0; shift < 24; shift += 8) {
                uint32_t v = ((f >> shift) & 255) + (((below >> shift) & 255) * keep + 127) / 255;
                result |= (v > 255 ? 255 : v) << shift;
            }
            out[i] = result;
        }
}

/* Smoothing (RECOL_HD_SMOOTH=1): the plain pixels scaled up by Scale2x/Scale3x steps over their
 * colour numbers (so the palette still applies), instead of as squares. */
static uint8_t *smooth_a, *smooth_b;
static size_t smooth_size;

static void scale2x(const uint8_t *in, int w, int h, uint8_t *out)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t e = in[y * w + x];
            uint8_t b = y > 0 ? in[(y - 1) * w + x] : e, hh = y < h - 1 ? in[(y + 1) * w + x] : e;
            uint8_t d = x > 0 ? in[y * w + x - 1] : e, f = x < w - 1 ? in[y * w + x + 1] : e;
            uint8_t e0 = e, e1 = e, e2 = e, e3 = e;
            if (b != hh && d != f) {
                e0 = d == b ? d : e;
                e1 = b == f ? f : e;
                e2 = d == hh ? d : e;
                e3 = hh == f ? f : e;
            }
            uint8_t *o = out + (size_t)(2 * y) * (2 * w) + 2 * x;
            o[0] = e0, o[1] = e1, o[2 * w] = e2, o[2 * w + 1] = e3;
        }
}

static void scale3x(const uint8_t *in, int w, int h, uint8_t *out)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
#define P(dx, dy) in[(y + (dy) < 0 ? 0 : y + (dy) >= h ? h - 1 : y + (dy)) * w + (x + (dx) < 0 ? 0 : x + (dx) >= w ? w - 1 : x + (dx))]
            uint8_t a = P(-1, -1), b = P(0, -1), c = P(1, -1), d = P(-1, 0), e = P(0, 0), f = P(1, 0), g = P(-1, 1),
                    hh = P(0, 1), i = P(1, 1);
#undef P
            uint8_t o[9] = {e, e, e, e, e, e, e, e, e};
            if (b != hh && d != f) {
                o[0] = d == b ? d : e;
                o[1] = (d == b && e != c) || (b == f && e != a) ? b : e;
                o[2] = b == f ? f : e;
                o[3] = (d == b && e != g) || (d == hh && e != a) ? d : e;
                o[5] = (b == f && e != i) || (hh == f && e != c) ? f : e;
                o[6] = d == hh ? d : e;
                o[7] = (d == hh && e != i) || (hh == f && e != g) ? hh : e;
                o[8] = hh == f ? f : e;
            }
            uint8_t *q = out + (size_t)(3 * y) * (3 * w) + 3 * x;
            for (int k = 0; k < 9; k++)
                q[(k / 3) * 3 * w + k % 3] = o[k];
        }
}

/* The colour numbers of the frame scaled to N x by those steps (2, 3, 4, 6, 8), or NULL. */
static const uint8_t *smoothed(const uint8_t *in, int w, int h)
{
    size_t size = (size_t)w * h * NN;
    if (size > smooth_size) {
        free(smooth_a);
        free(smooth_b);
        smooth_a = malloc(size);
        smooth_b = malloc(size);
        smooth_size = smooth_a && smooth_b ? size : 0;
        if (!smooth_size)
            return NULL;
    }
    const uint8_t *current = in;
    int cw = w, ch = h, factor = hd_n;
    uint8_t *buffers[2] = {smooth_a, smooth_b};
    int which = 0;
    while (factor > 1) {
        uint8_t *out = buffers[which];
        if (factor % 3 == 0) {
            scale3x(current, cw, ch, out);
            cw *= 3, ch *= 3, factor /= 3;
        } else {
            scale2x(current, cw, ch, out);
            cw *= 2, ch *= 2, factor /= 2;
        }
        current = out;
        which ^= 1;
    }
    return current;
}

/* The game's pointer in the 320 x 200 picture (hd_pointer_cover). */
static struct {
    int x, y, w, h, stride;
    const uint8_t *under;
} Cover;

void hd_pointer_cover(int x, int y, int w, int h, const uint8_t *under, int stride)
{
    Cover.x = x;
    Cover.y = y;
    Cover.w = under ? w : 0;
    Cover.h = under ? h : 0;
    Cover.under = under;
    Cover.stride = stride;
}

int hd_present(const uint8_t *pixels, int width, int height, int32_t stride, const uint8_t *pointer, int px, int py,
               const uint8_t dac[768])
{
    if (hd_n < 2)
        return 0;
    uint64_t profile = plat_profile_start();
    palette_update(dac);
    /* Only the rows that may look different are composed again: those whose colour numbers, blocks
     * (their pages' change counts) or pointer changed, or all after a change of palette or size. */
    static uint8_t *last_lines;
    static uint32_t *row_marks;
    static uint32_t last_palette[256];
    static int pointer_top = 0, pointer_bottom = -1;
    int all = memcmp(last_palette, current_palette, sizeof last_palette) != 0 || S.smooth || picture_shown;
    picture_shown = 0;
    memcpy(last_palette, current_palette, sizeof last_palette);
    if (width != frame_w || height != frame_h) {
        free(frame);
        free(indexed);
        free(last_lines);
        free(row_marks);
        frame = malloc((size_t)width * height * NN * 4);
        indexed = malloc((size_t)width * height);
        last_lines = malloc((size_t)width * height);
        row_marks = malloc(sizeof *row_marks * (size_t)height);
        frame_w = frame && indexed && last_lines && row_marks ? width : 0;
        frame_h = frame_w ? height : 0;
        if (!frame_w)
            return 0;
        all = 1;
    }
    int new_pointer_top = pointer ? py : 0, new_pointer_bottom = pointer ? py + 15 : -1;
    int row = width * hd_n;
    int dirty_top = height, dirty_bottom = -1;
    for (int y = 0; y < height; y++) {
        const uint8_t *line = pixels + (intptr_t)y * stride;
        Region *r = region_of(line);
        size_t offset = r ? (size_t)(line - r->data) : 0;
        uint32_t mark = 0;
        if (r)
            for (size_t page = offset >> PAGE_SHIFT; page <= (offset + width - 1) >> PAGE_SHIFT; page++)
                mark += r->changes[page];
        uint8_t *last = last_lines + (size_t)y * width;
        int dirty = all || mark != row_marks[y] || memcmp(last, line, (size_t)width) ||
                    (y >= pointer_top && y <= pointer_bottom) || (y >= new_pointer_top && y <= new_pointer_bottom);
        if (!dirty)
            continue;
        if (y < dirty_top)
            dirty_top = y;
        dirty_bottom = y;
        memcpy(indexed + (size_t)y * width, line, (size_t)width);
        memcpy(last, line, (size_t)width);
        uint32_t *out = frame + (size_t)y * hd_n * row;
        for (int x = 0; x < width; x++, out += hd_n)
            compose_pixel(r, offset + x, line[x], out, row, 0);
        row_marks[y] = mark;
    }
    pointer_top = new_pointer_top;
    pointer_bottom = new_pointer_bottom;
    if (S.smooth) {
        const uint8_t *scaled = smoothed(indexed, width, height);
        if (scaled)
            for (int y = 0; y < height; y++) {
                const uint8_t *line = pixels + (intptr_t)y * stride;
                Region *r = region_of(line);
                size_t offset = r ? (size_t)(line - r->data) : 0;
                for (int x = 0; x < width; x++) {
                    if (r && r->rich[offset + x])
                        continue;
                    for (int j = 0; j < hd_n; j++) {
                        const uint8_t *s = scaled + (size_t)(y * hd_n + j) * row + x * hd_n;
                        uint32_t *out = frame + (size_t)(y * hd_n + j) * row + x * hd_n;
                        for (int i = 0; i < hd_n; i++)
                            out[i] = current_palette[s[i]];
                    }
                }
            }
    }
    /* the pointer (the map mode's: drawn on the frame, not in the display's plane) */
    if (pointer) {
        Region *r = region_of(pointer);
        for (int j = 0; j < 16; j++)
            for (int i = 0; i < 16; i++) {
                int x = px + i, y = py + j;
                const uint8_t *q = pointer + j * 16 + i;
                if (*q == 0xff || x < 0 || y < 0 || x >= width || y >= height)
                    continue;
                size_t offset = r ? (size_t)(q - r->data) : 0;
                indexed[(size_t)y * width + x] = *q;
                compose_pixel(r, offset, *q, frame + (size_t)y * hd_n * row + (size_t)x * hd_n, row, 1);
            }
    }
    S.frames++;
    /* the HD pixels under the game's pointer in the 320 x 200 picture (its save-under's), for the
     * frame shown without the pointer while the mouse is outside it */
    if (!pointer && width == 320 && height == 200 && Cover.under && Cover.w > 0 && Cover.h > 0 &&
        Cover.w <= 16 && Cover.h <= 16) {
        static uint32_t patch[16 * 8 * 16 * 8];
        int patch_row = Cover.w * hd_n;
        for (int j = 0; j < Cover.h; j++)
            for (int i = 0; i < Cover.w; i++) {
                const uint8_t *q = Cover.under + j * Cover.stride + i;
                Region *r = region_of(q);
                size_t offset = r ? (size_t)(q - r->data) : 0;
                compose_pixel(r, offset, *q, patch + (size_t)j * hd_n * patch_row + (size_t)i * hd_n, patch_row, 0);
            }
        plat_set_hd_pointer_cover(patch, hd_n, Cover.x, Cover.y, Cover.w, Cover.h);
    } else {
        plat_set_hd_pointer_cover(NULL, hd_n, 0, 0, 0, 0);
    }
    plat_profile_stop("hd: compose", profile);
    if (dirty_top < 0)
        dirty_top = 0;
    if (dirty_bottom >= height)
        dirty_bottom = height - 1;
    plat_present_hd(frame, hd_n, indexed, width, height, dirty_top, dirty_bottom);
    return 1;
}

/* The pointer's image as the system's pointer shows it (hd.h). */
int hd_pointer_image(const uint8_t *image, const uint8_t dac[768], uint32_t *out)
{
    if (hd_n < 2)
        return 0;
    palette_update(dac);
    int row = 16 * hd_n;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const uint8_t *q = image + y * 16 + x;
            Region *r = region_of(q);
            size_t offset = r ? (size_t)(q - r->data) : 0;
            uint32_t *to = out + (size_t)y * hd_n * row + (size_t)x * hd_n;
            if (!r || !r->rich[offset]) {
                uint32_t c = *q == 0xff ? 0 : current_palette[*q] | 0xff000000u;
                for (int j = 0; j < hd_n; j++)
                    for (int i = 0; i < hd_n; i++)
                        to[j * row + i] = c;
                continue;
            }
            const uint32_t *o = block_over(r, offset);
            const uint8_t *u = block_under(r, offset);
            for (int j = 0; j < hd_n; j++)
                for (int i = 0; i < hd_n; i++, o++, u++) {
                    uint32_t c = faded(*o), a = *o >> 24, result;
                    if (a == 255) {
                        result = c | 0xff000000u;
                    } else if (*u == 0xff) {    /* (over nothing: the art's own see-through) */
                        result = 0;
                        if (a)
                            for (int shift = 0; shift < 24; shift += 8) {
                                uint32_t v = (((c >> shift) & 255) * 255 + a / 2) / a;
                                result |= (v > 255 ? 255 : v) << shift;
                            }
                        result |= a << 24;
                    } else {
                        uint32_t below = current_palette[*u], keep = 255 - a;
                        result = 0xff000000u;
                        for (int shift = 0; shift < 24; shift += 8) {
                            uint32_t v = ((c >> shift) & 255) + (((below >> shift) & 255) * keep + 127) / 255;
                            result |= (v > 255 ? 255 : v) << shift;
                        }
                    }
                    to[j * row + i] = result;
                }
        }
    return hd_n;
}

void hd_present_picture(const uint32_t *rgba, int width, int height)
{
    if (width < 1 || height < 1)
        return;
    int n = width % 320 == 0 && height == width / 320 * 200 ? width / 320 : (height + 100) / 200;
    if (n < 1)
        n = 1;
    if (n > 8)
        n = 8;
    /* the platform keeps the frame's address (the screenshots): a buffer of its own */
    static uint32_t *picture;
    static size_t picture_size;
    static uint8_t black[320 * 200];    /* (the colour numbers it stands for: the VGA's, black) */
    int w = 320 * n, h = 200 * n;
    size_t size = (size_t)w * (size_t)h;
    if (size > picture_size) {
        free(picture);
        picture = malloc(size * sizeof *picture);
        picture_size = picture ? size : 0;
        if (!picture)
            return;
    }
    if (w == width && h == height) {
        memcpy(picture, rgba, size * sizeof *picture);
    } else {
        /* bilinear, the picture stretched to the frame */
        for (int y = 0; y < h; y++) {
            float fy = ((float)y + 0.5f) * (float)height / (float)h - 0.5f;
            int y0 = fy < 0 ? 0 : (int)fy, y1 = y0 + 1 < height ? y0 + 1 : y0;
            float ty = fy < 0 ? 0 : fy - (float)y0;
            for (int x = 0; x < w; x++) {
                float fx = ((float)x + 0.5f) * (float)width / (float)w - 0.5f;
                int x0 = fx < 0 ? 0 : (int)fx, x1 = x0 + 1 < width ? x0 + 1 : x0;
                float tx = fx < 0 ? 0 : fx - (float)x0;
                uint32_t p[4] = {rgba[(size_t)y0 * width + x0], rgba[(size_t)y0 * width + x1],
                                 rgba[(size_t)y1 * width + x0], rgba[(size_t)y1 * width + x1]};
                uint32_t out = 0xff000000u;
                for (int shift = 0; shift < 24; shift += 8) {
                    float top = (float)(p[0] >> shift & 255) * (1 - tx) + (float)(p[1] >> shift & 255) * tx;
                    float bottom = (float)(p[2] >> shift & 255) * (1 - tx) + (float)(p[3] >> shift & 255) * tx;
                    out |= (uint32_t)(top * (1 - ty) + bottom * ty + 0.5f) << shift;
                }
                picture[(size_t)y * w + x] = out;
            }
        }
    }
    plat_set_hd_pointer_cover(NULL, n, 0, 0, 0, 0);
    plat_present_hd_picture(picture, n, black);
    picture_shown = 1;
}

void hd_last_frame(const uint32_t **rgba, const uint8_t **colours, int *width, int *height, const uint32_t **palette)
{
    *rgba = frame;
    *colours = indexed;
    *width = frame_w;
    *height = frame_h;
    *palette = current_palette;
}

static void hd_report(void)
{
    if (hd_n && (S.debug || getenv("RECOL_HD_CHECK") || getenv("RECOL_HD_REPORT")))
        fprintf(stderr, "hd report: %dx, %lu frames\n", hd_n, S.frames);
}

int hd_wanted(void)
{
    const char *setting = getenv("RECOL_HD");
    int n = setting ? atoi(setting) : getenv("RECOL_VERIFY") ? 0 : 4;
    if (n != 0 && n != 2 && n != 3 && n != 4 && n != 6 && n != 8) {
        fprintf(stderr, "recol: RECOL_HD=%s: 0, 2, 3, 4, 6 or 8\n", setting);
        n = n < 2 ? 0 : n < 3 ? 2 : n < 4 ? 3 : n < 6 ? 4 : n < 8 ? 6 : 8;
    }
    return n;
}

void hd_init(int n)
{
    if (hd_n || n < 1)
        return;
    hd_n = n;
    NN = n * n;
    S.debug = getenv("RECOL_HD_DEBUG") ? atoi(getenv("RECOL_HD_DEBUG")) : 0;
    S.smooth = n > 1 && getenv("RECOL_HD_SMOOTH") && atoi(getenv("RECOL_HD_SMOOTH"));
    hd_memory = region_add(mem, MEM_SIZE + 0x10000);
    atexit(hd_report);
}
