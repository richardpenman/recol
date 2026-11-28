/* MADSPACK 2.0 containers and FAB decompression. */
#include "mads.h"

#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

typedef struct {
    const uint8_t *src, *end;
    const uint8_t *p;
    uint32_t buf;
    int left;
    int error;
} BitReader;

static int fab_byte(BitReader *r)
{
    if (r->p >= r->end) {
        r->error = 1;
        return 0;
    }
    return *r->p++;
}

static int fab_bit(BitReader *r)
{
    if (--r->left == 0) {
        if (r->p + 2 > r->end) {
            r->error = 1;
            return 0;
        }
        r->buf = (uint32_t)rd16(r->p) << 1 | (r->buf & 1);
        r->p += 2;
        r->left = 16;
    }
    int bit = r->buf & 1;
    r->buf >>= 1;
    return bit;
}

int mads_fab_decompress(const uint8_t *src, size_t src_size, uint8_t *dest, size_t dest_size)
{
    if (src_size < 6 || memcmp(src, "FAB", 3) != 0)
        return -1;
    int shift = src[3];
    if (shift < 10 || shift > 13)
        return -1;
    int ofs_shift = 16 - shift;
    int ofs_mask = (0xFF << (shift - 8)) & 0xFF;
    int len_mask = (1 << ofs_shift) - 1;
    BitReader r = {src, src + src_size, src + 6, rd16(src + 4), 16, 0};
    size_t out = 0;

    for (;;) {
        int len;
        long ofs;
        if (fab_bit(&r)) {
            if (out >= dest_size)
                return -1;
            dest[out++] = (uint8_t)fab_byte(&r);
        } else {
            if (fab_bit(&r) == 0) {
                len = (fab_bit(&r) << 1);
                len = (len | fab_bit(&r)) + 2;
                ofs = fab_byte(&r) - 256;
            } else {
                int lo = fab_byte(&r), hi = fab_byte(&r);
                ofs = (long)((((hi >> ofs_shift) | ofs_mask) << 8) | lo) - 65536;
                len = hi & len_mask;
                if (len == 0) {
                    len = fab_byte(&r);
                    if (len == 0)
                        break;
                    if (len == 1)
                        continue;
                    len++;
                } else {
                    len += 2;
                }
            }
            if ((long)out + ofs < 0 || out + (size_t)len > dest_size)
                return -1;
            while (len-- > 0) {
                dest[out] = dest[out + ofs];
                out++;
            }
        }
        if (r.error)
            return -1;
    }
    return out == dest_size ? 0 : -1;
}

int madspack_parse(const uint8_t *data, size_t size, MadsPack *pack)
{
    memset(pack, 0, sizeof *pack);
    if (size < 16 + 0xA0 || memcmp(data, "MADSPACK 2.0", 12) != 0)
        return -1;
    int count = rd16(data + 14);
    if (count > MADSPACK_MAX_ITEMS)
        return -1;
    size_t pos = 16 + 0xA0;
    for (int i = 0; i < count; i++) {
        const uint8_t *rec = data + 16 + i * 10;
        uint32_t isize = rd32(rec + 2), csize = rd32(rec + 6);
        if (pos + csize > size)
            goto fail;
        uint8_t *buf = malloc(isize ? isize : 1);
        if (!buf)
            goto fail;
        pack->item[i].type = rec[0];
        pack->item[i].flags = rec[1];
        pack->item[i].size = isize;
        pack->item[i].data = buf;
        pack->count = i + 1;
        if (isize == csize)
            memcpy(buf, data + pos, isize);
        else if (mads_fab_decompress(data + pos, csize, buf, isize) != 0)
            goto fail;
        pos += csize;
    }
    return 0;
fail:
    madspack_free(pack);
    return -1;
}

int madspack_load(const char *name, MadsPack *pack)
{
    size_t size;
    uint8_t *data = plat_load_game_file(name, &size);
    if (!data)
        return -1;
    int r = madspack_parse(data, size, pack);
    free(data);
    return r;
}

void madspack_free(MadsPack *pack)
{
    for (int i = 0; i < pack->count; i++)
        free(pack->item[i].data);
    memset(pack, 0, sizeof *pack);
}

/* A sprite's run-length data (docs/FORMATS.md) to width*height pixels, MADS_TRANSPARENT
 * where nothing is drawn (here, not in graphics.c, for the game builds: src/platform/custom.c). */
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
