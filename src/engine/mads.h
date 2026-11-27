/* The MADS engine's resources, as Colonization uses them: MADSPACK containers (FAB
 * compression), pictures (.PIK), sprite sets (.SS), fonts (.FF) and the palette.
 * Formats: docs/FORMATS.md. */
#ifndef RECOL_MADS_H
#define RECOL_MADS_H

#include <stddef.h>
#include <stdint.h>

#define MADS_TRANSPARENT 0xFD

/* ---- MADSPACK ---- */
#define MADSPACK_MAX_ITEMS 16
typedef struct {
    int count;
    struct {
        uint8_t type, flags;
        uint32_t size;
        uint8_t *data; /* decompressed, malloc'd */
    } item[MADSPACK_MAX_ITEMS];
} MadsPack;

int mads_fab_decompress(const uint8_t *src, size_t src_size, uint8_t *dest, size_t dest_size);
/* Parse a MADSPACK file held in memory. 0 on success. */
int madspack_parse(const uint8_t *data, size_t size, MadsPack *pack);
/* Load a game file by name. 0 on success. */
int madspack_load(const char *name, MadsPack *pack);
void madspack_free(MadsPack *pack);

/* ---- Palette ---- */
/* 6-bit VGA components to 8-bit. */
void mads_pal6_to_rgb(const uint8_t *pal6, uint8_t rgb[768]);
/* VICEROY.PAL: the game's palette. 0 on success. */
int mads_load_palette(const char *name, uint8_t rgb[768]);

/* ---- Pictures ---- */
typedef struct {
    int width, height;
    uint8_t *pixels;
    int has_palette;
    uint8_t palette[768]; /* 8-bit RGB */
} Picture;

int picture_load(const char *name, Picture *pic);
void picture_free(Picture *pic);

/* ---- Sprite sets ---- */
typedef struct {
    int x, y, width, height; /* x, y: position in the artist's sheet */
    uint8_t *pixels;         /* width*height, MADS_TRANSPARENT where nothing is drawn */
} SpriteFrame;

typedef struct {
    int count;
    SpriteFrame *frames;
    uint8_t palette[768];
} SpriteSet;

int spriteset_load(const char *name, SpriteSet *set);
void spriteset_free(SpriteSet *set);
/* Decode one frame's run-length data. */
void mads_decode_sprite(const uint8_t *src, size_t size, int width, int height, uint8_t *out);

/* ---- Fonts ---- */
typedef struct {
    int height, max_width;
    uint8_t widths[128];
    uint16_t offsets[128];
    uint8_t *data;
    size_t size;
} Font;

int font_load(const char *name, Font *font);
void font_free(Font *font);
int font_text_width(const Font *font, const char *text, int spacing);

/* ---- Drawing on an 8-bit surface ---- */
typedef struct {
    uint8_t *pixels;
    int width, height, pitch;
} Surface;

void surface_fill_rect(Surface *s, int x, int y, int w, int h, uint8_t color);
void surface_draw_picture(Surface *s, const Picture *pic, int x, int y);
void surface_draw_sprite(Surface *s, const SpriteFrame *frame, int x, int y);
/* colors[0..2]: palette indexes for the glyphs' pixel values 1..3. Returns the x after the text. */
int surface_draw_text(Surface *s, const Font *font, const char *text, int x, int y,
                      const uint8_t colors[3], int spacing);

#endif
