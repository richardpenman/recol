/* The HD renderer's art (docs/ASSETS.md, "HD art"): full-colour pictures and sprites at any size of at
 * least N times the original's, read from custom/hd, $RECOL_HD_ART and the pack's assets/hd:
 *
 *   hd/pictures/NAME.png        the picture NAME.PIK
 *   hd/sprites/NAME/nnn.png     sprite nnn of the sprite set NAME.SS
 *
 * Each is scaled to exactly N times the 8-bit original's size when first used (area-averaged, or
 * bilinear when smaller), its colours premultiplied by their alpha. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/cpu.h"
#include "hd.h"
#include "platform/platform.h"

/* ---- scaling ---- */

static uint32_t premultiply(const uint8_t *rgba)
{
    uint32_t a = rgba[3];
    return a << 24 | (uint32_t)(rgba[0] * a / 255) << 16 | (uint32_t)(rgba[1] * a / 255) << 8 | rgba[2] * a / 255;
}

/* Premultiplied pixels sw x sh to dw x dh: each the average of the source area it covers (partly
 * covered pixels weighted), so smaller is smooth and larger is bilinear-like. */
static uint32_t *resample(const uint32_t *source, int sw, int sh, int dw, int dh)
{
    uint32_t *out = malloc((size_t)dw * dh * 4);
    if (!out)
        return NULL;
    double fx = (double)sw / dw, fy = (double)sh / dh;
    int bilinear = fx < 1 || fy < 1;
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++) {
            double sum[4] = {0, 0, 0, 0}, weight = 0;
            if (bilinear) {
                double sx = (x + 0.5) * fx - 0.5, sy = (y + 0.5) * fy - 0.5;
                int x0 = (int)(sx < 0 ? -1 : sx), y0 = (int)(sy < 0 ? -1 : sy);
                double ax = sx - x0, ay = sy - y0;
                for (int j = 0; j < 2; j++)
                    for (int i = 0; i < 2; i++) {
                        int qx = x0 + i, qy = y0 + j;
                        qx = qx < 0 ? 0 : qx >= sw ? sw - 1 : qx;
                        qy = qy < 0 ? 0 : qy >= sh ? sh - 1 : qy;
                        double w = (i ? ax : 1 - ax) * (j ? ay : 1 - ay);
                        uint32_t c = source[(size_t)qy * sw + qx];
                        for (int k = 0; k < 4; k++)
                            sum[k] += w * ((c >> (8 * k)) & 255);
                        weight += w;
                    }
            } else {
                double left = x * fx, right = (x + 1) * fx, top = y * fy, bottom = (y + 1) * fy;
                for (int qy = (int)top; qy < bottom && qy < sh; qy++) {
                    double wy = (qy + 1 < bottom ? qy + 1 : bottom) - (qy > top ? qy : top);
                    for (int qx = (int)left; qx < right && qx < sw; qx++) {
                        double wx = (qx + 1 < right ? qx + 1 : right) - (qx > left ? qx : left);
                        uint32_t c = source[(size_t)qy * sw + qx];
                        for (int k = 0; k < 4; k++)
                            sum[k] += wx * wy * ((c >> (8 * k)) & 255);
                        weight += wx * wy;
                    }
                }
            }
            uint32_t c = 0;
            for (int k = 0; k < 4; k++) {
                int v = weight > 0 ? (int)(sum[k] / weight + 0.5) : 0;
                c |= (uint32_t)(v > 255 ? 255 : v < 0 ? 0 : v) << (8 * k);
            }
            out[(size_t)y * dw + x] = c;
        }
    return out;
}

/* An image file (relative to hd/) scaled to w x h at N x, or NULL. */
static HdArt *load_art(const char *relative, int w, int h)
{
    int sw, sh;
    uint8_t *rgba = plat_load_hd_rgba(relative, &sw, &sh);
    if (!rgba)
        return NULL;
    uint32_t *premultiplied = malloc((size_t)sw * sh * 4);
    HdArt *art = calloc(1, sizeof *art);
    if (!premultiplied || !art) {
        free(rgba);
        free(premultiplied);
        free(art);
        return NULL;
    }
    for (size_t i = 0; i < (size_t)sw * sh; i++)
        premultiplied[i] = premultiply(rgba + 4 * i);
    free(rgba);
    art->w = w;
    art->h = h;
    if (sw == w * hd_n && sh == h * hd_n) {
        art->px = premultiplied;
    } else {
        art->px = resample(premultiplied, sw, sh, w * hd_n, h * hd_n);
        free(premultiplied);
    }
    if (!art->px) {
        free(art);
        return NULL;
    }
    if (getenv("RECOL_HD_DEBUG"))
        fprintf(stderr, "hd: art %s (%dx%d) for %dx%d\n", relative, sw, sh, w, h);
    return art;
}

/* ---- sprites ---- */

enum { MAX_SETS = 128, MAX_SHEETS = 256, MAX_SCALED = 8 };

typedef struct {
    HdArt art;
    HdArt *scaled[MAX_SCALED];
} Sprite;

typedef struct {
    char name[16];          /* without ".SS" */
    int count;
    Sprite **sprites;       /* by index: NULL not tried yet */
    uint8_t *missing;
    int any;                /* -1 the set has no folder of art */
} SpriteSet;

static SpriteSet sets[MAX_SETS];
static int set_count;
static struct {
    uint32_t address;
    SpriteSet *set;
} sheets[MAX_SHEETS];
static int sheet_count;

static SpriteSet *set_named(const char *name)
{
    char base[16];
    int n = 0;
    if (*name == '*')
        name++;
    for (; name[n] && name[n] != '.' && n < 15; n++)
        base[n] = (char)toupper((unsigned char)name[n]);
    base[n] = 0;
    for (int i = 0; i < set_count; i++)
        if (!strcmp(sets[i].name, base))
            return &sets[i];
    if (set_count == MAX_SETS)
        return NULL;
    SpriteSet *set = &sets[set_count++];
    memcpy(set->name, base, sizeof set->name);
    return set;
}

void hd_sheet_loaded(uint32_t sheet, const char *name)
{
    if (hd_n < 2)
        return;
    SpriteSet *set = set_named(name);
    for (int i = 0; i < sheet_count; i++)
        if (sheets[i].address == sheet) {
            sheets[i].set = set;
            return;
        }
    if (sheet_count == MAX_SHEETS)
        memmove(sheets, sheets + 1, sizeof sheets[0] * --sheet_count);
    sheets[sheet_count].address = sheet;
    sheets[sheet_count++].set = set;
}

const HdArt *hd_sprite_art(uint32_t sheet, uint16_t index, int w, int h)
{
    if (hd_n < 2 || w <= 0 || h <= 0)
        return NULL;
    SpriteSet *set = NULL;
    for (int i = 0; i < sheet_count; i++)
        if (sheets[i].address == sheet) {
            set = sheets[i].set;
            break;
        }
    if (!set || set->any < 0)
        return NULL;
    if (!set->any) {    /* (a set without any art is known after one look) */
        char probe[64];
        snprintf(probe, sizeof probe, "sprites/%s", set->name);
        set->any = plat_hd_exists(probe) ? 1 : -1;
        if (set->any < 0)
            return NULL;
    }
    /* (the drawing calls number the sprites from 1: sprite 1 is the file's 000) */
    index &= 0x7fff;
    if (index == 0)
        return NULL;
    index--;
    if (index >= set->count) {
        int count = index + 64;
        Sprite **sprites = realloc(set->sprites, sizeof *sprites * count);
        uint8_t *missing = realloc(set->missing, (size_t)count);
        if (!sprites || !missing)
            return NULL;
        memset(sprites + set->count, 0, sizeof *sprites * (count - set->count));
        memset(missing + set->count, 0, (size_t)(count - set->count));
        set->sprites = sprites;
        set->missing = missing;
        set->count = count;
    }
    if (set->missing[index])
        return NULL;
    Sprite *sprite = set->sprites[index];
    if (sprite && (sprite->art.w != w || sprite->art.h != h)) {
        for (int i = 0; i < MAX_SCALED && sprite->scaled[i]; i++) {
            free(sprite->scaled[i]->px);
            free(sprite->scaled[i]);
        }
        free(sprite->art.px);
        free(sprite);
        sprite = set->sprites[index] = NULL;
    }
    if (!sprite) {
        char relative[64];
        snprintf(relative, sizeof relative, "sprites/%s/%03u.png", set->name, index);
        HdArt *art = load_art(relative, w, h);
        if (!art) {
            set->missing[index] = 1;
            return NULL;
        }
        sprite = calloc(1, sizeof *sprite);
        if (!sprite)
            return NULL;
        sprite->art = *art;
        free(art);
        set->sprites[index] = sprite;
    }
    return &sprite->art;
}

const HdArt *hd_art_scaled(const HdArt *art, int w, int h)
{
    if (!art || w <= 0 || h <= 0)
        return NULL;
    if (art->w == w && art->h == h)
        return art;
    Sprite *sprite = (Sprite *)art;     /* (the art is a Sprite's first member) */
    int i = 0;
    for (; i < MAX_SCALED && sprite->scaled[i]; i++)
        if (sprite->scaled[i]->w == w && sprite->scaled[i]->h == h)
            return sprite->scaled[i];
    if (i == MAX_SCALED) {
        free(sprite->scaled[0]->px);
        free(sprite->scaled[0]);
        memmove(sprite->scaled, sprite->scaled + 1, sizeof sprite->scaled[0] * (MAX_SCALED - 1));
        i = MAX_SCALED - 1;
    }
    HdArt *scaled = calloc(1, sizeof *scaled);
    if (!scaled)
        return NULL;
    scaled->w = w;
    scaled->h = h;
    scaled->px = resample(art->px, art->w * hd_n, art->h * hd_n, w * hd_n, h * hd_n);
    if (!scaled->px) {
        free(scaled);
        return NULL;
    }
    sprite->scaled[i] = scaled;
    return scaled;
}

/* ---- pictures ---- */

enum { KEPT_PICTURES = 4 };
static struct {
    char name[16];
    int w, h;
    HdArt *art;         /* NULL: none */
} pictures[KEPT_PICTURES];
static int next_picture;

void hd_picture_loaded(const char *name, uint8_t *p, int w, int h)
{
    if (!hd_n || w <= 0 || h <= 0)
        return;
    hd_plain_run(p, (size_t)w * h);
    if (hd_n < 2)
        return;     /* (no art at the game's resolution) */
    char base[16];
    int n = 0;
    for (; name[n] && name[n] != '.' && n < 15; n++)
        base[n] = (char)toupper((unsigned char)name[n]);
    base[n] = 0;
    HdArt *art = NULL;
    int found = 0;
    for (int i = 0; i < KEPT_PICTURES; i++)
        if (!strcmp(pictures[i].name, base) && pictures[i].w == w && pictures[i].h == h) {
            art = pictures[i].art;
            found = 1;
            break;
        }
    if (!found) {
        char relative[64];
        snprintf(relative, sizeof relative, "pictures/%s.png", base);
        art = load_art(relative, w, h);
        int i = next_picture++ % KEPT_PICTURES;
        if (pictures[i].art) {
            free(pictures[i].art->px);
            free(pictures[i].art);
        }
        memcpy(pictures[i].name, base, sizeof base);
        pictures[i].w = w;
        pictures[i].h = h;
        pictures[i].art = art;
    }
    if (!art)
        return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            hd_art_pixel(p + (size_t)y * w + x, p[(size_t)y * w + x], art, x, y, 0, -1);
}
