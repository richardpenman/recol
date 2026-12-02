/* Load VICEROY.EXE: the resident image at LOAD_SEG with its relocations applied, and every
 * .RTLink overlay at its own fixed segment (B000 upwards) with its relocations, so that no overlay
 * manager is needed: the thunks (the stubs through which the program calls into an overlay) are
 * pointed at their overlay. The layout is worked out from the user's own file, as
 * tools/rtlink.py and tools/recomp/image.py do at build time.
 *
 * The overlay table (in the resident image): 32-byte entries, +4 the code's paragraphs, +8 the
 * file offset of the overlay's header, +14 the entry number (overlay index + 1, from 2).
 * An overlay's header: +0 total paragraphs, +2 header paragraphs, +6 first relocation,
 * +8 relocation count, relocations (offset, segment) from +16; the code follows the header.
 * A thunk: 9A AB 0D 0D 11 (call the loader) EA oo oo 00 00 (jmp to the overlay, segment 0) ww ww
 * (the overlay, low 14 bits) [pp pp] (in 14-byte entries: the paragraph of the target within the
 * overlay); 9A 91 0D 0D 11 EA ... is a thunk to resident code, already a real target. Each thunk's
 * call into .RTLink becomes a copy of its jump, so a thunk is one far jump to its target and no
 * .RTLink code ever runs (docs/RTLINK.md); the rest of its bytes are left as they are.
 *
 * With RECOL_BUILTIN_DATA=1 the data segment's initial contents come from reCol's own copy
 * (src/game/data_segment.c) instead of the file's: the image's bytes there are cleared first. */
#ifndef RECOL_STANDALONE   /* (the standalone build has no VICEROY.EXE: src/dos/standalone.c) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/data_segment.h"
#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"

enum { OVERLAY_BASE = 0xB000, MAX_OVERLAYS = 64 };

static uint16_t overlay_segs[MAX_OVERLAYS + 1];  /* by overlay index (from 1) */
static int overlay_count;
static uint16_t entry_seg, entry_off, stack_seg, stack_ptr;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)rd16(p) | (uint32_t)rd16(p + 2) << 16; }

static void relocate(uint32_t at)
{
    uint16_t v = (uint16_t)((mem[at] | mem[at + 1] << 8) + LOAD_SEG);
    mem[at] = (uint8_t)v;
    mem[at + 1] = (uint8_t)(v >> 8);
}

uint16_t machine_overlay_seg(int index) { return index >= 1 && index <= overlay_count ? overlay_segs[index] : 0; }
int machine_overlay_count(void) { return overlay_count; }
void machine_entry(uint16_t *seg, uint16_t *off, uint16_t *ss, uint16_t *sp)
{
    *seg = entry_seg;
    *off = entry_off;
    *ss = stack_seg;
    *sp = stack_ptr;
}

/* The overlay table: the first place where six 32-byte entries number themselves 2, 3, 4 ... */
static long find_overlay_table(const uint8_t *image, uint32_t size)
{
    for (uint32_t o = 0; o + 6 * 32 + 16 <= size; o += 2) {
        int k = 0;
        while (k < 6 && rd16(image + o + 14 + 32 * k) == 2 + k)
            k++;
        if (k == 6)
            return (long)o;
    }
    return -1;
}

static int is_thunk(const uint8_t *p)
{
    return p[0] == 0x9A && (p[1] == 0xAB || p[1] == 0x91) && p[2] == 0x0D && p[3] == 0x0D && p[4] == 0x11 &&
           p[5] == 0xEA;
}

/* Points every overlay thunk's jump at its overlay's segment (plus the target's paragraph in
 * 14-byte entries; an entry's size is the distance to the next thunk), then puts that jump in
 * place of the thunk's call into .RTLink. */
static void patch_thunks(const uint8_t *image, uint32_t size, uint32_t base)
{
    uint32_t previous = 0;
    int have_previous = 0, entry_size = 12;
    for (uint32_t o = 0; o + 14 <= size; o++) {
        if (!is_thunk(image + o))
            continue;
        uint32_t next = o + 12;
        while (next + 6 <= size && next < o + 15 && !is_thunk(image + next))
            next++;
        if (next < o + 15 && next + 6 <= size && is_thunk(image + next) && (next - o == 12 || next - o == 14))
            entry_size = (int)(next - o);
        else if (have_previous && (o - previous == 12 || o - previous == 14))
            entry_size = (int)(o - previous);
        previous = o;
        have_previous = 1;
        if (image[o + 1] == 0xAB) {   /* (else a thunk to resident code: its jump is relocated) */
            int overlay = rd16(image + o + 10) & 0x3FFF;
            uint16_t para = entry_size == 14 ? rd16(image + o + 12) : 0;
            uint16_t seg = (uint16_t)(machine_overlay_seg(overlay) + para);
            mem[base + o + 8] = (uint8_t)seg;
            mem[base + o + 9] = (uint8_t)(seg >> 8);
        }
        memcpy(mem + base + o, mem + base + o + 5, 5);
    }
}

int machine_load(const char *exe_name)
{
    size_t size;
    uint8_t *d = plat_load_game_file(exe_name, &size);
    if (!d) {
        fprintf(stderr, "recol: %s not found in the game folder\n", exe_name);
        return -1;
    }
    if (size < 64 || d[0] != 'M' || d[1] != 'Z') {
        fprintf(stderr, "recol: %s is not a DOS program\n", exe_name);
        free(d);
        return -1;
    }
#ifdef RECOMP_EXE_SIZE
    if (!machine_plain_program && size != RECOMP_EXE_SIZE) {
        fprintf(stderr, "recol: %s is not the version this build was made from (%lu bytes, expected %lu)\n",
                exe_name, (unsigned long)size, (unsigned long)RECOMP_EXE_SIZE);
        free(d);
        return -1;
    }
#endif
    uint32_t hdr = rd16(d + 8) * 16u;
    uint32_t pages = rd16(d + 4), last = rd16(d + 2);
    uint32_t end = last ? (pages - 1) * 512 + last : pages * 512;
    if (end > size || hdr >= end) {
        fprintf(stderr, "recol: %s is damaged\n", exe_name);
        free(d);
        return -1;
    }
    const uint8_t *image = d + hdr;
    uint32_t image_size = end - hdr, base = LOAD_SEG * 16u;
    memcpy(mem + base, image, image_size);
    uint16_t nrel = rd16(d + 6), relofs = rd16(d + 24);
    for (unsigned i = 0; i < nrel; i++) {
        const uint8_t *r = d + relofs + 4 * i;
        relocate(base + rd16(r + 2) * 16u + rd16(r));
    }
    if (machine_plain_program) {
        /* another of the game's DOS programs (OPENING.EXE, CLOSING.EXE), for comparison with its
         * C (RECOL_DOS_PROGRAM, game_main.c): no overlays, its header's entry point and stack */
        entry_seg = (uint16_t)(LOAD_SEG + rd16(d + 0x16));
        entry_off = rd16(d + 0x14);
        stack_seg = (uint16_t)(LOAD_SEG + rd16(d + 0x0E));
        stack_ptr = rd16(d + 0x10);
        overlay_count = 0;
        free(d);
        return 0;
    }
    /* The header's entry point (110D:071D) is .RTLink's start-up, which sets up its overlay
     * manager; it is not needed (the overlays are placed here), so the program starts at the
     * Microsoft C start-up it hands over to, as tools/recomp/image.py does. */
    entry_seg = (uint16_t)(LOAD_SEG + 0x0D1D);
    entry_off = 0x0150;
    stack_seg = (uint16_t)(LOAD_SEG + rd16(d + 0x0E));
    stack_ptr = rd16(d + 0x10);

    long table = find_overlay_table(image, image_size);
    if (table < 0) {
        fprintf(stderr, "recol: %s has no overlay table (not Colonization's VICEROY.EXE?)\n", exe_name);
        free(d);
        return -1;
    }
    uint16_t seg = OVERLAY_BASE;
    overlay_count = 0;
    for (uint32_t p = (uint32_t)table; p + 32 <= image_size && overlay_count < MAX_OVERLAYS &&
                                        rd16(image + p + 14) == overlay_count + 2;
         p += 32) {
        uint16_t paras = rd16(image + p + 4);
        uint32_t header = rd32(image + p + 8);
        if (header + 16 > size)
            break;
        uint16_t header_paras = rd16(d + header + 2), first = rd16(d + header + 6), count = rd16(d + header + 8);
        uint32_t code = header + header_paras * 16u, bytes = paras * 16u;
        overlay_segs[++overlay_count] = seg;
        uint32_t a0 = seg * 16u, available = code < size ? (uint32_t)size - code : 0;
        memcpy(mem + a0, d + code, available < bytes ? available : bytes);
        for (unsigned i = 0; i < count; i++) {
            const uint8_t *r = d + header + 16 + 4 * (first + i);
            if (r + 4 <= d + size)
                relocate(a0 + rd16(r + 2) * 16u + rd16(r));
        }
        seg = (uint16_t)(seg + (bytes + 15) / 16);
    }
    patch_thunks(image, image_size, base);
    free(d);
    const char *builtin = getenv("RECOL_BUILTIN_DATA");
    if (builtin && *builtin && *builtin != '0') {
        uint8_t *dgroup = mem + (LOAD_SEG + DATA_SEGMENT_IMAGE_PARAGRAPH) * 16u;
        memset(dgroup, 0, DATA_SEGMENT_INIT_SIZE);
        if (data_segment_init(dgroup, LOAD_SEG) != 0) {
            fprintf(stderr, "recol: the built-in data segment is damaged\n");
            return -1;
        }
    }
    return 0;
}
#endif
