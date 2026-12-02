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
#include <sys/stat.h>

#include "../engine/mads.h"
#include "game_text.h"
#include "pack_texts.h"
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

/* ---- HD art (src/game/hd_art.c) ---- */

/* The path of hd/RELATIVE in the custom folder, $RECOL_HD_ART (a folder laid out as hd/ is) or the
 * pack, the first that has it. */
static int find_hd(const char *relative, char *path, size_t size)
{
    char name[1024];
    snprintf(name, sizeof name, "hd/%s", relative);
    struct stat st;
    if (plat_find_custom_file(name, path, size) && stat(path, &st) == 0)
        return 1;
    const char *extra = getenv("RECOL_HD_ART");
    if (extra && *extra) {
        snprintf(path, size, "%s/%s", extra, relative);
        if (stat(path, &st) == 0)
            return 1;
    }
    return plat_find_pack_file(name, path, size) && stat(path, &st) == 0;
}

int plat_hd_exists(const char *relative)
{
    char path[2048];
    return find_hd(relative, path, sizeof path);
}

uint8_t *plat_load_hd_rgba(const char *relative, int *width, int *height)
{
    char path[2048];
    if (!find_hd(relative, path, sizeof path))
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

/* The game's palette (6-bit RGB): VICEROY.PAL (the custom folder's, the game's or the pack's). */
static int game_palette(uint8_t rgb6[768])
{
    size_t size;
    uint8_t *d = read_file(plat_open_game_file("VICEROY.PAL", "rb"), &size);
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

/* ---- source forms shared by the custom folder and the pack (docs/ASSETS.md) ---- */

/* A palette in GIMP's .gpl form: 256 lines "R G B FLAGS" (8-bit components; the flags, the game's
 * per-colour byte, in the name column) to VICEROY.PAL's form: 768 bytes of 6-bit RGB, 256 flags. */
static FILE *make_palette(const char *name, const char *gpl_path)
{
    FILE *in = fopen(gpl_path, "r");
    if (!in)
        return NULL;
    uint8_t out[1024] = {0};
    char line[256];
    int n = 0;
    while (n < 256 && fgets(line, sizeof line, in)) {
        int r, g, b, flags = 0;
        if (line[0] == '#')
            continue;
        int got = sscanf(line, "%d %d %d %d", &r, &g, &b, &flags);
        if (got < 3)
            continue;
        out[3 * n] = (uint8_t)((r & 255) * 63 / 255);
        out[3 * n + 1] = (uint8_t)((g & 255) * 63 / 255);
        out[3 * n + 2] = (uint8_t)((b & 255) * 63 / 255);
        out[768 + n] = (uint8_t)(got >= 4 ? flags : 0);
        n++;
    }
    fclose(in);
    return n ? as_file(name, out, sizeof out) : NULL;
}

/* Any binary file as text: its bytes in hexadecimal pairs separated by white space; '#' to the
 * end of a line is a comment. */
static FILE *make_from_hex(const char *name, const char *hex_path)
{
    size_t size;
    uint8_t *text = read_path(hex_path, &size);
    if (!text)
        return NULL;
    uint8_t *out = malloc(size / 2 + 1);
    size_t n = 0;
    int high = -1;
    for (size_t i = 0; out && i < size; i++) {
        int c = text[i];
        if (c == '#') {
            while (i < size && text[i] != '\n')
                i++;
            c = ' ';
        }
        int v = isdigit(c) ? c - '0' : isxdigit(c) ? tolower(c) - 'a' + 10 : -1;
        if (v < 0) {
            if (high >= 0)
                out[n++] = (uint8_t)high;
            high = -1;
        } else if (high < 0) {
            high = v;
        } else {
            out[n++] = (uint8_t)(high << 4 | v);
            high = -1;
        }
    }
    if (out && high >= 0)
        out[n++] = (uint8_t)high;
    FILE *f = out ? as_file(name, out, n) : NULL;
    free(out);
    free(text);
    return f;
}

/* A font sheet (PNG): 16 x 8 cells, cell n the character n (cell 0 the character 128); each cell
 * is (sheet width / 16) wide and (sheet height / 8) = the font's height + 1 tall: the glyph's
 * rows, then its width row (as many marker pixels from the left as the character advances).
 * Pixel values: an indexed PNG's colour numbers 0-3 (0 background, 1-3 the text's three colours;
 * 4 or more: the marker), else the nearest of black (0), white (1), red (2), blue (3) and green
 * (the marker); transparent pixels are 0. To the game's .FF: height, widest, 128 widths and
 * offsets, 2-bit glyphs. */
static FILE *make_font(const char *name, const char *png_path)
{
    Png png;
    if (png_read(png_path, &png) != 0)
        return NULL;
    static const int ref[5][3] = {{0, 0, 0}, {255, 255, 255}, {255, 0, 0}, {0, 0, 255}, {0, 255, 0}};
    int cw = (int)png.width / 16, ch = (int)png.height / 8, height = ch - 1;
    FILE *f = NULL;
    uint8_t *data = NULL, *v = NULL;
    if (cw < 1 || height < 1 || height > 64)
        goto done;
    size_t n = (size_t)png.width * png.height;
    v = malloc(n);
    if (!v)
        goto done;
    for (size_t i = 0; i < n; i++) {
        if (png.indexed) {
            uint8_t c = png.pixels[i];
            v[i] = png.palette[4 * c + 3] < 128 ? 0 : c > 4 ? 4 : c;
        } else {
            const uint8_t *p = png.pixels + 4 * i;
            int best = 0;
            long best_d = -1;
            for (int k = 0; k < 5 && p[3] >= 128; k++) {
                long d = (long)(p[0] - ref[k][0]) * (p[0] - ref[k][0]) + (long)(p[1] - ref[k][1]) * (p[1] - ref[k][1]) +
                         (long)(p[2] - ref[k][2]) * (p[2] - ref[k][2]);
                if (best_d < 0 || d < best_d)
                    best_d = d, best = k;
            }
            v[i] = (uint8_t)best;
        }
    }
    int widths[128], widest = 0;
    size_t total = 386;
    for (int k = 0; k < 128; k++) {
        int cell = (k + 1) & 127, x0 = (cell % 16) * cw, y0 = (cell / 16) * ch, w = 0;
        while (w < cw && v[(size_t)(y0 + height) * png.width + x0 + w] == 4)
            w++;
        widths[k] = w;
        if (w > widest)
            widest = w;
        total += (size_t)height * ((w + 3) / 4);
    }
    data = calloc(1, total);
    if (!data)
        goto done;
    data[0] = (uint8_t)height;
    data[1] = (uint8_t)widest;
    size_t at = 386;
    for (int k = 0; k < 128; k++) {
        int cell = (k + 1) & 127, x0 = (cell % 16) * cw, y0 = (cell / 16) * ch, w = widths[k];
        data[2 + k] = (uint8_t)w;
        set16(data + 130 + 2 * k, (unsigned)at);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < w; x++) {
                uint8_t value = v[(size_t)(y0 + y) * png.width + x0 + x];
                if (value > 3)
                    value = 0;
                data[at + x / 4] |= (uint8_t)(value << (6 - 2 * (x % 4)));
            }
            at += (size_t)(w + 3) / 4;
        }
    }
    {
        MadsPack pack;
        memset(&pack, 0, sizeof pack);
        pack.count = 1;
        pack.item[0].size = (uint32_t)total;
        pack.item[0].data = data;
        size_t size;
        uint8_t *file = madspack_write(&pack, &size);
        if (file)
            f = as_file(name, file, size);
        free(file);
    }
done:
    free(v);
    free(data);
    free(png.pixels);
    return f;
}

/* ---- the free asset pack (docs/ASSETS.md): the game's files made from its sources ---- */

/* assets/layout.txt: the sizes and counts the pack's pictures and sprite sets have, and the few
 * header fields the game reads (tools/pack_layout.py). */
typedef struct {
    char name[16];
    int count, mode, flags;
    uint16_t words[16];
    int first;              /* its sprites in Layout.sprites */
} LayoutSet;
typedef struct {
    char name[16];
    int palette;
} LayoutPicture;
static struct {
    int loaded;
    LayoutSet *sets;
    int set_count;
    LayoutPicture *pictures;
    int picture_count;
    uint16_t (*sprites)[4];     /* width, height, x, y */
    int sprite_count;
} Layout;

static void layout_load(void)
{
    if (Layout.loaded)
        return;
    Layout.loaded = 1;
    char path[2048], line[512];
    if (!plat_find_pack_file("layout.txt", path, sizeof path))
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        char kind[16], name[32], words[256];
        int a, b, c, d, e;
        if (sscanf(line, "%15s %31s", kind, name) != 2 || strlen(name) >= 16)
            continue;
        if (!strcmp(kind, "picture") && sscanf(line, "%*s %*s %d %d %d", &a, &b, &c) == 3) {
            LayoutPicture *p = realloc(Layout.pictures, (size_t)(Layout.picture_count + 1) * sizeof *p);
            if (!p)
                break;
            Layout.pictures = p;
            p += Layout.picture_count++;
            snprintf(p->name, sizeof p->name, "%s", name);
            p->palette = c;
        } else if (!strcmp(kind, "set") && sscanf(line, "%*s %*s %d %d %d %255s", &a, &b, &c, words) == 4) {
            LayoutSet *s = realloc(Layout.sets, (size_t)(Layout.set_count + 1) * sizeof *s);
            if (!s)
                break;
            Layout.sets = s;
            s += Layout.set_count++;
            memset(s, 0, sizeof *s);
            snprintf(s->name, sizeof s->name, "%s", name);
            s->count = a, s->mode = b, s->flags = c, s->first = Layout.sprite_count;
            char *w = words;
            for (int i = 0; i < 16 && *w; i++) {
                s->words[i] = (uint16_t)strtoul(w, &w, 10);
                if (*w == ',')
                    w++;
            }
        } else if (!strcmp(kind, "sprite") && sscanf(line, "%*s %*s %d %d %d %d %d", &a, &b, &c, &d, &e) == 5) {
            uint16_t (*sp)[4] = realloc(Layout.sprites, (size_t)(Layout.sprite_count + 1) * sizeof *sp);
            if (!sp)
                break;
            Layout.sprites = sp;
            sp[Layout.sprite_count][0] = (uint16_t)b;
            sp[Layout.sprite_count][1] = (uint16_t)c;
            sp[Layout.sprite_count][2] = (uint16_t)d;
            sp[Layout.sprite_count][3] = (uint16_t)e;
            Layout.sprite_count++;
        }
    }
    fclose(f);
}

static const LayoutSet *layout_set(const char *name)
{
    layout_load();
    for (int i = 0; i < Layout.set_count; i++)
        if (!strcmp(Layout.sets[i].name, name))
            return &Layout.sets[i];
    return NULL;
}

static int layout_picture_palette(const char *name)
{
    layout_load();
    for (int i = 0; i < Layout.picture_count; i++)
        if (!strcmp(Layout.pictures[i].name, name))
            return Layout.pictures[i].palette;
    return 1;
}

/* A PNG's colour numbers in the game's palette: an indexed PNG's as they are where its palette
 * is the game's (the pack's art is drawn on the pack's palette), else matched to the nearest of
 * the game's (the pack's art under another palette: the player's VICEROY.PAL). */
static uint8_t *pack_png_colours(const Png *png, const uint8_t *palette, int transparency)
{
    uint8_t *out = png_colours(png, palette, transparency);
    if (!png->indexed || !out)
        return out;
    uint8_t map[256];
    for (int i = 0; i < 256; i++) {
        const uint8_t *c = png->palette + 4 * i;
        int same = c[0] * 63 / 255 == palette[3 * i] && c[1] * 63 / 255 == palette[3 * i + 1] &&
                   c[2] * 63 / 255 == palette[3 * i + 2];
        map[i] = same || i == TRANSPARENT ? (uint8_t)i : nearest(palette, c[0], c[1], c[2]);
    }
    size_t n = (size_t)png->width * png->height;
    for (size_t i = 0; i < n; i++)
        if (!(transparency && out[i] == TRANSPARENT))
            out[i] = map[out[i]];
    return out;
}

/* A picture of the pack: its size and pixels, and (all but COLONY) its own palette: an indexed
 * PNG's, else the game's. */
static FILE *pack_picture(const char *name, const char *base, const char *png_path)
{
    Png png;
    if (png_read(png_path, &png) != 0)
        return NULL;
    uint8_t palette[768];
    if (game_palette(palette) != 0)
        memset(palette, 0, sizeof palette);
    int own = layout_picture_palette(base);
    MadsPack pack;
    memset(&pack, 0, sizeof pack);
    pack.count = own ? 3 : 2;
    pack.item[0].size = 8;
    pack.item[0].data = calloc(1, 8);
    pack.item[1].size = png.width * png.height;
    pack.item[1].data = own && png.indexed ? png_colours(&png, palette, 0) : pack_png_colours(&png, palette, 0);
    if (own) {
        pack.item[2].size = 768;
        pack.item[2].data = malloc(768);
        if (pack.item[2].data) {
            memcpy(pack.item[2].data, palette, 768);
            if (png.indexed)
                for (int i = 0; i < 768; i++)
                    pack.item[2].data[i] = (uint8_t)(png.palette[4 * (i / 3) + i % 3] * 63 / 255);
        }
    }
    FILE *f = NULL;
    if (pack.item[0].data && pack.item[1].data && (!own || pack.item[2].data)) {
        set16(pack.item[0].data, png.height);
        set16(pack.item[0].data + 2, png.width);
        size_t size;
        uint8_t *file = madspack_write(&pack, &size);
        if (file)
            f = as_file(name, file, size);
        free(file);
    }
    free(png.pixels);
    madspack_free(&pack);
    return f;
}

/* A sprite set of the pack: sprites/NAME/nnn.png, as many as layout.txt says (else up to the last
 * file), a missing one empty; the header's fields and each sprite's position from layout.txt. */
static FILE *pack_sprite_set(const char *name, const char *base, const char *dir)
{
    const LayoutSet *ls = layout_set(base);
    int count = ls ? ls->count : 0;
    char path[2400];
    if (!ls)
        for (int i = 0; i < 1000; i++) {
            snprintf(path, sizeof path, "%s/%03d.png", dir, i);
            FILE *t = fopen(path, "rb");
            if (t) {
                fclose(t);
                count = i + 1;
            }
        }
    if (count <= 0)
        return NULL;
    uint8_t palette[768];
    if (game_palette(palette) != 0)
        memset(palette, 0, sizeof palette);
    MadsPack pack;
    memset(&pack, 0, sizeof pack);
    pack.count = 4;
    pack.item[0].size = 152;
    pack.item[0].data = calloc(1, 152);
    pack.item[1].size = 16u * (uint32_t)count;
    pack.item[1].data = calloc((size_t)count, 16);
    pack.item[2].size = 768;
    pack.item[2].data = malloc(768);
    uint8_t **pixels = calloc((size_t)count, sizeof *pixels);
    int *sizes = calloc((size_t)count * 2, sizeof *sizes);
    size_t data_size = 1;
    FILE *f = NULL;
    if (!pack.item[0].data || !pack.item[1].data || !pack.item[2].data || !pixels || !sizes)
        goto done;
    memcpy(pack.item[2].data, palette, 768);
    for (int i = 0; i < count; i++) {
        Png png;
        snprintf(path, sizeof path, "%s/%03d.png", dir, i);
        if (png_read(path, &png) == 0) {
            pixels[i] = pack_png_colours(&png, palette, 1);
            sizes[2 * i] = (int)png.width;
            sizes[2 * i + 1] = (int)png.height;
            free(png.pixels);
        }
        uint8_t *rec = pack.item[1].data + 16 * i;
        if (ls && ls->first + i < Layout.sprite_count) {
            set16(rec + 8, Layout.sprites[ls->first + i][2]);
            set16(rec + 10, Layout.sprites[ls->first + i][3]);
        }
        set16(rec + 12, (unsigned)sizes[2 * i]);
        set16(rec + 14, (unsigned)sizes[2 * i + 1]);
        data_size += (size_t)sizes[2 * i] * sizes[2 * i + 1] * 3 + (size_t)sizes[2 * i + 1] * 2 + 1;
    }
    uint8_t *data = malloc(data_size);
    if (!data)
        goto done;
    size_t o = 0;
    for (int i = 0; i < count; i++) {
        uint8_t *rec = pack.item[1].data + 16 * i;
        size_t n = pixels[i] ? encode_sprite(pixels[i], sizes[2 * i], sizes[2 * i + 1], data + o) : 0;
        set32(rec, (uint32_t)o);
        set32(rec + 4, (uint32_t)n);
        o += n;
    }
    pack.item[3].data = data;
    pack.item[3].size = (uint32_t)o;
    uint8_t *head = pack.item[0].data;
    head[1] = 1;
    set16(head + 2, ls ? (unsigned)ls->mode : 0);
    set16(head + 4, ls ? (unsigned)ls->flags : 3);
    for (int k = 0; k < 16; k++)
        set16(head + 6 + 2 * k, ls ? ls->words[k] : 0);
    if (!get16(head + 12))
        set16(head + 12, 1);    /* (the game refuses a sheet without it) */
    set16(head + 0x26, (unsigned)count);
    set16(head + 0x8c, 200);
    set32(head + 0x94, (uint32_t)o);
    size_t size;
    uint8_t *file = madspack_write(&pack, &size);
    if (file)
        f = as_file(name, file, size);
    free(file);
done:
    for (int i = 0; pixels && i < count; i++)
        free(pixels[i]);
    free(pixels);
    free(sizes);
    madspack_free(&pack);
    return f;
}

/* The source forms a folder may hold for a file besides the file itself (the custom folder's
 * flat, the pack's by kind): NAME.EXT.hex (any file as hexadecimal text), NAME.gpl (a palette),
 * NAME.png (a font sheet, for a .FF). */
static FILE *from_sources(const char *name, const char *base, int (*find)(const char *, char *, size_t),
                          const char *fonts, const char *palettes, const char *data)
{
    char path[2048], other[160];
    snprintf(other, sizeof other, "%s%s.hex", data, name);
    if (find(other, path, sizeof path))
        return make_from_hex(name, path);
    if (has_extension(name, "PAL")) {
        snprintf(other, sizeof other, "%s%s.gpl", palettes, base);
        if (find(other, path, sizeof path))
            return make_palette(name, path);
    }
    if (has_extension(name, "FF")) {
        snprintf(other, sizeof other, "%s%s.png", fonts, base);
        if (find(other, path, sizeof path))
            return make_font(name, path);
    }
    return NULL;
}

static int same_name(const char *a, const char *b)
{
    for (; tolower((unsigned char)*a) == tolower((unsigned char)*b); a++, b++)
        if (!*a)
            return 1;
    return 0;
}

static int split_name(const char *name, char *base, size_t size)
{
    const char *dot = strrchr(name, '.');
    size_t n = dot ? (size_t)(dot - name) : strlen(name);
    if (n >= size || strchr(name, '/') || strchr(name, '\\'))
        return -1;
    memcpy(base, name, n);
    base[n] = 0;
    return 0;
}

/* A game file made from the pack: GAME.TXT built in (game_text.c); the other texts built in
 * (pack_texts.c), unless FreeCol's files' folder or the pack has the file in text/ (FreeCol's
 * TRIBE.TXT, made for its map of America); as it is in text/, data/, map/ or sound/; a picture
 * from pictures/NAME.png; a sprite set from sprites/NAME/; a font from fonts/NAME.png; the
 * palette from palette/NAME.gpl; any file from its .hex in data/ (maps: map/, CYCLE.DAT:
 * palette/). Each is looked for in FreeCol's files' folder, then in the pack's
 * (plat_find_pack_file). */
FILE *pack_open(const char *name)
{
    char path[2048], base[64], other[160];
    if (same_name(name, "GAME.TXT")) {
        size_t size = 0;
        char *text = game_text_file(&size);
        FILE *f = text ? as_file(name, (const uint8_t *)text, size) : NULL;
        free(text);
        return f;
    }
    if (pack_text_has(name)) {
        snprintf(other, sizeof other, "text/%s", name);
        if ((plat_pack_dir()[0] || plat_freecol_dir()[0]) && plat_find_pack_file(other, path, sizeof path))
            return fopen(path, "rb");
        size_t size = 0;
        char *text = pack_text_file(name, &size);
        FILE *f = text ? as_file(name, (const uint8_t *)text, size) : NULL;
        free(text);
        return f;
    }
    if ((!plat_pack_dir()[0] && !plat_freecol_dir()[0]) || split_name(name, base, sizeof base) != 0)
        return NULL;
    static const char *const raw[] = {"text/", "data/", "map/", "sound/", NULL};
    for (int i = 0; raw[i]; i++) {
        snprintf(other, sizeof other, "%s%s", raw[i], name);
        if (plat_find_pack_file(other, path, sizeof path))
            return fopen(path, "rb");
    }
    if (has_extension(name, "PIK")) {
        snprintf(other, sizeof other, "pictures/%s.png", base);
        return plat_find_pack_file(other, path, sizeof path) ? pack_picture(name, base, path) : NULL;
    }
    if (has_extension(name, "SS")) {
        snprintf(other, sizeof other, "sprites/%s", base);
        return plat_find_pack_file(other, path, sizeof path) ? pack_sprite_set(name, base, path) : NULL;
    }
    FILE *f = from_sources(name, base, plat_find_pack_file, "fonts/", "palette/", "data/");
    if (!f && has_extension(name, "MP"))
        f = from_sources(name, base, plat_find_pack_file, "fonts/", "palette/", "map/");
    if (!f && has_extension(name, "DAT"))
        f = from_sources(name, base, plat_find_pack_file, "fonts/", "palette/", "palette/");
    return f;
}

FILE *custom_open(const char *name)
{
    char path[2048], base[64], other[80];
    if (plat_find_custom_file(name, path, sizeof path))
        return fopen(path, "rb");
    if (split_name(name, base, sizeof base) != 0)
        return NULL;
    if (has_extension(name, "PIK")) {
        snprintf(other, sizeof other, "%s.png", base);
        if (plat_find_custom_file(other, path, sizeof path))
            return make_picture(name, path);
    } else if (has_extension(name, "SS")) {
        if (plat_find_custom_file(base, path, sizeof path))
            return make_sprite_set(name, path);
        return NULL;
    }
    return from_sources(name, base, plat_find_custom_file, "", "", "");
}
