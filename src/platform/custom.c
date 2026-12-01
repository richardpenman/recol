/* Custom files: the game's files replaced by the player's own, one at a time.
 *
 * The custom folder is $RECOL_CUSTOM, else "custom" in the game's folder. When the game opens a
 * file to read it, the custom folder is looked at first:
 *
 *   NAME.EXT        any file, used as it is (texts, maps, sounds, or pictures already in the
 *                   game's formats)
 *   NAME.png        a picture: made into NAME.PIK
 *   NAME/nnn.png    sprite nnn (from 000) of the sprite set NAME.SS; the sprites without a
 *                   picture stay the game's own
 *
 * The game draws in 256 colours. A PNG with a palette (as `make assets` writes them) gives the
 * colour numbers as they are (a picture with its own palette takes the PNG's); other PNGs are
 * matched to the nearest colour of the picture's palette (or the game's, VICEROY.PAL), and
 * their transparent pixels are left out of sprites. Formats: docs/FORMATS.md. */
#define LODEPNG_NO_COMPILE_ENCODER
#define LODEPNG_NO_COMPILE_DISK
#define LODEPNG_NO_COMPILE_CPP
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include "../third_party/lodepng.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../engine/mads.h"
#include "platform.h"

enum { TRANSPARENT = MADS_TRANSPARENT };

/* ---- whole files ---- */

static uint8_t *read_file(FILE *f, size_t *size)
{
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n > 0 ? (size_t)n : 1);
    if (buf && n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (buf)
        *size = n > 0 ? (size_t)n : 0;
    return buf;
}

static uint8_t *read_path(const char *path, size_t *size) { return read_file(fopen(path, "rb"), size); }

/* What was made, as a file the game can read: a temporary file, else NAME.built in the custom
 * folder (where temporary files cannot be made). */
static FILE *as_file(const char *name, const uint8_t *data, size_t size)
{
    FILE *f = tmpfile();
    if (!f) {
        char path[2048], dir[1200];
        if (!plat_find_custom_file(".", dir, sizeof dir))
            return NULL;
        snprintf(path, sizeof path, "%s/%s.built", dir, name);
        f = fopen(path, "w+b");
    }
    if (!f)
        return NULL;
    if (fwrite(data, 1, size, f) != size) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    return f;
}

/* ---- PNG pictures ---- */

uint8_t *plat_load_custom_rgba(const char *name, int *width, int *height)
{
    char path[1024];
    if (!plat_find_custom_file(name, path, sizeof path))
        return NULL;
    size_t size;
    uint8_t *data = read_path(path, &size);
    if (!data)
        return NULL;
    unsigned char *pixels = NULL;
    unsigned w, h, error = lodepng_decode32(&pixels, &w, &h, data, size);
    free(data);
    if (error) {
        fprintf(stderr, "recol: %s: %s\n", path, lodepng_error_text(error));
        free(pixels);
        return NULL;
    }
    *width = (int)w;
    *height = (int)h;
    return pixels;
}

typedef struct {
    unsigned width, height;
    uint8_t *pixels;        /* indexed: colour numbers; else RGBA */
    int indexed;
    uint8_t palette[1024];  /* indexed: the PNG's palette, RGBA */
} Png;

static int png_read(const char *path, Png *png)
{
    memset(png, 0, sizeof *png);
    size_t size;
    uint8_t *data = read_path(path, &size);
    if (!data)
        return -1;
    LodePNGState state;
    lodepng_state_init(&state);
    unsigned w, h, error = lodepng_inspect(&w, &h, &state, data, size);
    if (!error && state.info_png.color.colortype == LCT_PALETTE && state.info_png.color.bitdepth == 8) {
        png->indexed = 1;
        state.info_raw.colortype = LCT_PALETTE;
        state.info_raw.bitdepth = 8;
    } else {
        state.info_raw.colortype = LCT_RGBA;
        state.info_raw.bitdepth = 8;
    }
    if (!error)
        error = lodepng_decode(&png->pixels, &png->width, &png->height, &state, data, size);
    if (!error && png->indexed) {
        for (size_t i = 0; i < state.info_png.color.palettesize && i < 256; i++)
            memcpy(png->palette + 4 * i, state.info_png.color.palette + 4 * i, 4);
    }
    lodepng_state_cleanup(&state);
    free(data);
    if (error) {
        fprintf(stderr, "recol: %s: %s\n", path, lodepng_error_text(error));
        free(png->pixels);
        png->pixels = NULL;
        return -1;
    }
    return 0;
}

static uint8_t nearest(const uint8_t *rgb6, int r, int g, int b)
{
    int best = 0;
    long best_d = -1;
    for (int i = 0; i < 256; i++) {
        if (i == TRANSPARENT)
            continue;
        /* 6-bit to 8-bit as tools/export_custom.py writes them */
        int dr = (rgb6[3 * i] & 63) * 255 / 63 - r, dg = (rgb6[3 * i + 1] & 63) * 255 / 63 - g,
            db = (rgb6[3 * i + 2] & 63) * 255 / 63 - b;
        long d = 30L * dr * dr + 59L * dg * dg + 11L * db * db;
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return (uint8_t)best;
}

/* The PNG's pixels as colour numbers (palette: 6-bit RGB to match full-colour pixels to). */
static uint8_t *png_colours(const Png *png, const uint8_t *palette, int transparency)
{
    size_t n = (size_t)png->width * png->height;
    uint8_t *out = malloc(n ? n : 1);
    if (!out)
        return NULL;
    for (size_t i = 0; i < n; i++) {
        if (png->indexed) {
            uint8_t c = png->pixels[i];
            out[i] = transparency && png->palette[4 * c + 3] < 128 ? TRANSPARENT : c;
        } else {
            const uint8_t *p = png->pixels + 4 * i;
            out[i] = transparency && p[3] < 128 ? TRANSPARENT : nearest(palette, p[0], p[1], p[2]);
        }
    }
    return out;
}

/* The game's palette (6-bit RGB): VICEROY.PAL. */
static int game_palette(uint8_t rgb6[768])
{
    size_t size;
    uint8_t *d = read_file(plat_open_original_file("VICEROY.PAL"), &size);
    if (!d || size < 768) {
        free(d);
        return -1;
    }
    memcpy(rgb6, d, 768);
    free(d);
    return 0;
}

/* ---- MADSPACK containers, written with their items stored (not compressed) ---- */

static uint8_t *madspack_write(const MadsPack *pack, size_t *size)
{
    size_t total = 16 + 160;
    for (int i = 0; i < pack->count; i++)
        total += pack->item[i].size;
    uint8_t *out = calloc(1, total);
    if (!out)
        return NULL;
    memcpy(out, "MADSPACK 2.0\x1a\x00", 14);
    out[14] = (uint8_t)pack->count;
    size_t pos = 16 + 160;
    for (int i = 0; i < pack->count; i++) {
        uint8_t *rec = out + 16 + 10 * i;
        uint32_t n = pack->item[i].size;
        rec[0] = 0;     /* stored (1: FAB-compressed) */
        rec[1] = pack->item[i].flags;
        for (int k = 0; k < 4; k++) {
            rec[2 + k] = (uint8_t)(n >> 8 * k);
            rec[6 + k] = (uint8_t)(n >> 8 * k);
        }
        memcpy(out + pos, pack->item[i].data, n);
        pos += n;
    }
    *size = total;
    return out;
}

static int original_pack(const char *name, MadsPack *pack)
{
    size_t size;
    uint8_t *d = read_file(plat_open_original_file(name), &size);
    if (!d)
        return -1;
    int r = madspack_parse(d, size, pack);
    free(d);
    return r;
}

static void set16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void set32(uint8_t *p, uint32_t v) { set16(p, v & 0xFFFF), set16(p + 2, v >> 16); }
static unsigned get16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }

/* ---- pictures (.PIK): item 0 the size, 1 the pixels, 2 (optional) the palette ---- */

static FILE *make_picture(const char *name, const char *png_path)
{
    Png png;
    if (png_read(png_path, &png) != 0)
        return NULL;
    MadsPack pack;
    if (original_pack(name, &pack) != 0 || pack.count < 2 || pack.item[0].size < 8) {
        /* a new picture: its size and its pixels, in the game's colours */
        memset(&pack, 0, sizeof pack);
        pack.count = 2;
        pack.item[0].size = 8;
        pack.item[0].data = calloc(1, 8);
        pack.item[1].data = malloc(1);
    }
    uint8_t palette[768];
    int own_palette = pack.count > 2 && pack.item[2].size >= 768;
    if (own_palette)
        memcpy(palette, pack.item[2].data, 768);
    else if (game_palette(palette) != 0)
        memset(palette, 0, sizeof palette);
    if (png.indexed && own_palette)
        for (int i = 0; i < 256; i++)
            for (int k = 0; k < 3; k++)
                pack.item[2].data[3 * i + k] = png.palette[4 * i + k] >> 2;
    uint8_t *pixels = png_colours(&png, palette, 0);
    FILE *f = NULL;
    if (pixels && pack.item[0].data) {
        set16(pack.item[0].data, png.height);
        set16(pack.item[0].data + 2, png.width);
        free(pack.item[1].data);
        pack.item[1].data = pixels;
        pack.item[1].size = png.width * png.height;
        pixels = NULL;
        size_t size;
        uint8_t *file = madspack_write(&pack, &size);
        if (file)
            f = as_file(name, file, size);
        free(file);
    }
    free(pixels);
    free(png.pixels);
    madspack_free(&pack);
    return f;
}

/* ---- sprite sets (.SS): item 0 the header (+38 the sprite count, +148 the data's size), 1 a
 * 16-byte record per sprite (data offset, data size, x, y, width, height), 2 a palette, 3 the
 * sprites' run-length data ---- */

/* A sprite's pixels to its run-length data: each row a mode byte (FE: literal pixels, FE n c a
 * run; FF: an empty row) and FF (the rest is transparent); FC at the end. */
static size_t encode_sprite(const uint8_t *pixels, int width, int height, uint8_t *out)
{
    size_t o = 0;
    for (int y = 0; y < height; y++) {
        const uint8_t *row = pixels + (size_t)y * width;
        int end = width;
        while (end > 0 && row[end - 1] == TRANSPARENT)
            end--;
        if (end == 0) {
            out[o++] = 0xFF;
            continue;
        }
        out[o++] = 0xFE;
        for (int x = 0; x < end;) {
            int n = 1;
            while (x + n < end && row[x + n] == row[x] && n < 255)
                n++;
            if (n >= 3 || row[x] >= 0xFE) {
                out[o++] = 0xFE;
                out[o++] = (uint8_t)n;
                out[o++] = row[x];
            } else {
                for (int k = 0; k < n; k++)
                    out[o++] = row[x];
            }
            x += n;
        }
        out[o++] = 0xFF;
    }
    out[o++] = 0xFC;
    return o;
}

static FILE *make_sprite_set(const char *name, const char *dir)
{
    MadsPack pack;
    if (original_pack(name, &pack) != 0)
        return NULL;
    if (pack.count < 4 || pack.item[0].size < 152 || pack.item[1].size < 16) {
        madspack_free(&pack);
        return NULL;
    }
    int count = (int)(pack.item[1].size / 16);
    uint8_t palette[768];
    if (game_palette(palette) != 0)
        memcpy(palette, pack.item[2].data, pack.item[2].size >= 768 ? 768 : 0);
    /* each sprite's pixels: the custom picture's, else the original's */
    uint8_t **pixels = calloc((size_t)count, sizeof *pixels);
    size_t data_size = 0;
    int replaced = 0;
    for (int i = 0; pixels && i < count; i++) {
        uint8_t *rec = pack.item[1].data + 16 * i;
        char path[2400];
        Png png;
        snprintf(path, sizeof path, "%s/%03d.png", dir, i);
        if (png_read(path, &png) == 0) {
            pixels[i] = png_colours(&png, palette, 1);
            set16(rec + 12, png.width);
            set16(rec + 14, png.height);
            free(png.pixels);
            replaced++;
        } else {
            uint32_t ofs = get32(rec), size = get32(rec + 4);
            int w = (int)get16(rec + 12), h = (int)get16(rec + 14);
            pixels[i] = malloc((size_t)w * h + 1);
            if (pixels[i] && ofs + size <= pack.item[3].size)
                mads_decode_sprite(pack.item[3].data + ofs, size, w, h, pixels[i]);
        }
        data_size += (size_t)get16(rec + 12) * get16(rec + 14) * 3 + get16(rec + 14) * 2 + 1;
    }
    FILE *f = NULL;
    uint8_t *data = pixels && replaced ? malloc(data_size) : NULL;
    if (data) {
        size_t o = 0;
        for (int i = 0; i < count; i++) {
            uint8_t *rec = pack.item[1].data + 16 * i;
            size_t n = pixels[i] ? encode_sprite(pixels[i], get16(rec + 12), get16(rec + 14), data + o) : 0;
            set32(rec, (uint32_t)o);
            set32(rec + 4, (uint32_t)n);
            o += n;
        }
        free(pack.item[3].data);
        pack.item[3].data = data;
        pack.item[3].size = (uint32_t)o;
        set16(pack.item[0].data + 38, (unsigned)count);
        set32(pack.item[0].data + 148, (uint32_t)o);
        size_t size;
        uint8_t *file = madspack_write(&pack, &size);
        if (file)
            f = as_file(name, file, size);
        free(file);
    }
    for (int i = 0; pixels && i < count; i++)
        free(pixels[i]);
    free(pixels);
    madspack_free(&pack);
    return f;
}

static int has_extension(const char *name, const char *ext)
{
    const char *dot = strrchr(name, '.');
    if (!dot)
        return 0;
    for (const char *a = dot + 1, *b = ext;; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        if (!*a)
            return 1;
    }
}

FILE *custom_open(const char *name)
{
    char path[2048], base[64], other[80];
    if (plat_find_custom_file(name, path, sizeof path))
        return fopen(path, "rb");
    const char *dot = strrchr(name, '.');
    size_t n = dot ? (size_t)(dot - name) : strlen(name);
    if (n >= sizeof base)
        return NULL;
    memcpy(base, name, n);
    base[n] = 0;
    if (has_extension(name, "PIK")) {
        snprintf(other, sizeof other, "%s.png", base);
        if (plat_find_custom_file(other, path, sizeof path))
            return make_picture(name, path);
    } else if (has_extension(name, "SS")) {
        if (plat_find_custom_file(base, path, sizeof path))
            return make_sprite_set(name, path);
    }
    return NULL;
}
