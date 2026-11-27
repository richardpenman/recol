/* Prints a checksum (FNV-1a) of every decoded picture, sprite set and font in GAME_DIR, for
 * comparison with tools/asset_checksums.py: both decoders must agree on every file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/engine/mads.h"
#include "../src/platform/platform.h"

static uint32_t fnv(uint32_t h, const uint8_t *p, size_t n)
{
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

int main(int argc, char **argv)
{
    static char names[512][16];
    if (argc < 2 || plat_init_files_only(argv[1]) != 0)
        return 2;
    int n = plat_list_game_files(".PIK", names, 512);
    for (int i = 0; i < n; i++) {
        Picture p;
        if (picture_load(names[i], &p) != 0) { printf("%s FAIL\n", names[i]); continue; }
        printf("%s %dx%d %08x\n", names[i], p.width, p.height, fnv(2166136261u, p.pixels, (size_t)p.width * p.height));
        picture_free(&p);
    }
    n = plat_list_game_files(".SS", names, 512);
    for (int i = 0; i < n; i++) {
        SpriteSet s;
        if (spriteset_load(names[i], &s) != 0) { printf("%s FAIL\n", names[i]); continue; }
        uint32_t h = 2166136261u;
        for (int f = 0; f < s.count; f++)
            h = fnv(h, s.frames[f].pixels, (size_t)s.frames[f].width * s.frames[f].height);
        printf("%s %d %08x\n", names[i], s.count, h);
        spriteset_free(&s);
    }
    n = plat_list_game_files(".FF", names, 512);
    for (int i = 0; i < n; i++) {
        Font fo;
        if (font_load(names[i], &fo) != 0) { printf("%s FAIL\n", names[i]); continue; }
        uint32_t h = 2166136261u;
        for (int c = 1; c < 128; c++) {
            int bpr = (fo.widths[c] + 3) / 4;
            for (int y = 0; y < fo.height; y++)
                for (int x = 0; x < fo.widths[c]; x++) {
                    uint8_t v = (fo.data[fo.offsets[c] + y * bpr + x / 4] >> (6 - 2 * (x % 4))) & 3;
                    h = fnv(h, &v, 1);
                }
        }
        printf("%s %d %08x\n", names[i], fo.height, h);
        font_free(&fo);
    }
    return 0;
}
