/* Pictures, sprite sets, fonts, the palette, and drawing them. */
#include "mads.h"

#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

void mads_pal6_to_rgb(const uint8_t *pal6, uint8_t rgb[768])
{
    for (int i = 0; i < 768; i++)
        rgb[i] = (uint8_t)((pal6[i] & 0x3F) * 255 / 63);
}

int mads_load_palette(const char *name, uint8_t rgb[768])
{
    size_t size;
    uint8_t *d = plat_load_game_file(name, &size);
    if (!d || size < 768) {
        free(d);
        return -1;
    }
    mads_pal6_to_rgb(d, rgb);
    free(d);
    return 0;
}

/* ---- Pictures ---- */

int picture_load(const char *name, Picture *pic)
{
    MadsPack pk;
    memset(pic, 0, sizeof *pic);
    if (madspack_load(name, &pk) != 0)
        return -1;
    if (pk.count < 2 || pk.item[0].size < 4)
        goto fail;
    pic->height = rd16(pk.item[0].data);
    pic->width = rd16(pk.item[0].data + 2);
    if ((size_t)pic->width * pic->height > pk.item[1].size)
        goto fail;
    pic->pixels = pk.item[1].data;
    pk.item[1].data = NULL;
    if (pk.count > 2 && pk.item[2].size >= 768) {
        mads_pal6_to_rgb(pk.item[2].data, pic->palette);
        pic->has_palette = 1;
    }
    madspack_free(&pk);
    return 0;
fail:
    madspack_free(&pk);
    return -1;
}

void picture_free(Picture *pic)
{
    free(pic->pixels);
    memset(pic, 0, sizeof *pic);
}

/* ---- Sprite sets ---- */

void mads_decode_sprite(const uint8_t *src, size_t size, int width, int height, uint8_t *out)
{
    const uint8_t *p = src, *end = src + size;
    memset(out, MADS_TRANSPARENT, (size_t)width * height);
    for (int y = 0; y < height && p < end; y++) {
        int mode = *p++;
        if (mode == 0xFF)
            continue; /* empty row */
        if (mode == 0xFC)
            break;    /* end of the sprite */
        int x = 0;
        while (p < end) {
            int c = *p++, n, color;
            if (c == 0xFF)
                break;
            if (mode == 0xFE) {          /* literal pixels, FE n c = a run */
                if (c == 0xFE) {
                    if (p + 2 > end)
                        return;
                    n = p[0];
                    color = p[1];
                    p += 2;
                } else {
                    n = 1;
                    color = c;
                }
            } else if (mode == 0xFD) {   /* (count, colour) pairs */
                if (p >= end)
                    return;
                n = c;
                color = *p++;
            } else {
                return;                  /* unknown row mode */
            }
            for (; n > 0; n--, x++)
                if (x < width)
                    out[y * width + x] = (uint8_t)color;
        }
    }
}

int spriteset_load(const char *name, SpriteSet *set)
{
    MadsPack pk;
    memset(set, 0, sizeof *set);
    if (madspack_load(name, &pk) != 0)
        return -1;
    if (pk.count < 4)
        goto fail;
    set->count = (int)(pk.item[1].size / 16);
    set->frames = calloc(set->count ? set->count : 1, sizeof *set->frames);
    if (!set->frames)
        goto fail;
    {
        /* The palette item may be shorter than 256 colours (WIN-FWRK.SS: 104 bytes). */
        uint8_t pal6[768] = {0};
        memcpy(pal6, pk.item[2].data, pk.item[2].size < 768 ? pk.item[2].size : 768);
        mads_pal6_to_rgb(pal6, set->palette);
    }
    for (int i = 0; i < set->count; i++) {
        const uint8_t *e = pk.item[1].data + i * 16;
        uint32_t ofs = rd32(e), size = rd32(e + 4);
        SpriteFrame *f = &set->frames[i];
        f->x = rd16(e + 8);
        f->y = rd16(e + 10);
        f->width = rd16(e + 12);
        f->height = rd16(e + 14);
        f->pixels = malloc((size_t)f->width * f->height + 1);
        if (!f->pixels || ofs > pk.item[3].size || size > pk.item[3].size - ofs)
            goto fail;
        mads_decode_sprite(pk.item[3].data + ofs, size, f->width, f->height, f->pixels);
    }
    madspack_free(&pk);
    return 0;
fail:
    madspack_free(&pk);
    spriteset_free(set);
    return -1;
}

void spriteset_free(SpriteSet *set)
{
    for (int i = 0; i < set->count && set->frames; i++)
        free(set->frames[i].pixels);
    free(set->frames);
    memset(set, 0, sizeof *set);
}

/* ---- Fonts ---- */

int font_load(const char *name, Font *font)
{
    MadsPack pk;
    memset(font, 0, sizeof *font);
    if (madspack_load(name, &pk) != 0)
        return -1;
    const uint8_t *d = pk.item[0].data;
    size_t size = pk.item[0].size;
    if (pk.count < 1 || size < 386) {
        madspack_free(&pk);
        return -1;
    }
    font->height = d[0];
    font->max_width = d[1];
    /* Entry i of both tables describes character i + 1. */
    for (int c = 1; c < 128; c++) {
        font->widths[c] = d[2 + c - 1];
        font->offsets[c] = rd16(d + 130 + 2 * (c - 1));
    }
    font->data = pk.item[0].data;
    font->size = size;
    pk.item[0].data = NULL;
    madspack_free(&pk);
    return 0;
}

void font_free(Font *font)
{
    free(font->data);
    memset(font, 0, sizeof *font);
}

int font_text_width(const Font *font, const char *text, int spacing)
{
    int w = 0;
    for (; *text; text++)
        w += font->widths[(unsigned char)*text & 127] + spacing;
    return w;
}

/* ---- Drawing ---- */

void surface_fill_rect(Surface *s, int x, int y, int w, int h, uint8_t color)
{
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < s->height; yy++)
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < s->width; xx++)
            s->pixels[yy * s->pitch + xx] = color;
}

void surface_draw_picture(Surface *s, const Picture *pic, int x, int y)
{
    for (int yy = 0; yy < pic->height; yy++) {
        int sy = y + yy;
        if (sy < 0 || sy >= s->height)
            continue;
        for (int xx = 0; xx < pic->width; xx++) {
            int sx = x + xx;
            if (sx >= 0 && sx < s->width)
                s->pixels[sy * s->pitch + sx] = pic->pixels[yy * pic->width + xx];
        }
    }
}

void surface_draw_sprite(Surface *s, const SpriteFrame *f, int x, int y)
{
    for (int yy = 0; yy < f->height; yy++) {
        int sy = y + yy;
        if (sy < 0 || sy >= s->height)
            continue;
        for (int xx = 0; xx < f->width; xx++) {
            int sx = x + xx;
            uint8_t c = f->pixels[yy * f->width + xx];
            if (c != MADS_TRANSPARENT && sx >= 0 && sx < s->width)
                s->pixels[sy * s->pitch + sx] = c;
        }
    }
}

int surface_draw_text(Surface *s, const Font *font, const char *text, int x, int y,
                      const uint8_t colors[3], int spacing)
{
    for (; *text; text++) {
        int c = (unsigned char)*text & 127;
        int w = font->widths[c];
        int bpr = (w + 3) / 4;
        size_t ofs = font->offsets[c];
        if (w && ofs + (size_t)bpr * font->height <= font->size) {
            for (int yy = 0; yy < font->height; yy++) {
                for (int xx = 0; xx < w; xx++) {
                    int b = font->data[ofs + yy * bpr + xx / 4];
                    int v = (b >> (6 - 2 * (xx % 4))) & 3;
                    int sx = x + xx, sy = y + yy;
                    if (v && sx >= 0 && sx < s->width && sy >= 0 && sy < s->height)
                        s->pixels[sy * s->pitch + sx] = colors[v - 1];
                }
            }
        }
        x += w + spacing;
    }
    return x;
}
