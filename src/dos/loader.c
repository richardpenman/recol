/* Load VICEROY.EXE as the recompiled code expects it: the resident image at LOAD_SEG with its
 * relocations applied, and every .RTLink overlay at its fixed segment (B000 upwards) with its
 * own relocations. The layout comes from the recompiler (recomp_layout), so the program's code
 * is the user's own file's: the generated code only knows where things are. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"
#include "recomp_layout.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static void relocate(uint32_t at)
{
    uint16_t v = (uint16_t)(mem[at] | mem[at + 1] << 8);
    v = (uint16_t)(v + RECOMP_LOAD_SEG);
    mem[at] = (uint8_t)v;
    mem[at + 1] = (uint8_t)(v >> 8);
}

int machine_load(const char *exe_name)
{
    size_t size;
    uint8_t *d = plat_load_game_file(exe_name, &size);
    if (!d) {
        fprintf(stderr, "recol: %s not found in the game folder\n", exe_name);
        return -1;
    }
    if (size != RECOMP_EXE_SIZE || d[0] != 'M' || d[1] != 'Z') {
        fprintf(stderr, "recol: %s is not the version this build was made from (%lu bytes, expected %lu)\n",
                exe_name, (unsigned long)size, (unsigned long)RECOMP_EXE_SIZE);
        free(d);
        return -1;
    }
    uint32_t hdr = rd16(d + 8) * 16u;
    uint32_t pages = rd16(d + 4), last = rd16(d + 2);
    uint32_t end = last ? (pages - 1) * 512 + last : pages * 512;
    uint32_t base = RECOMP_LOAD_SEG * 16u;
    memcpy(mem + base, d + hdr, end - hdr);
    uint16_t nrel = rd16(d + 6), relofs = rd16(d + 24);
    for (unsigned i = 0; i < nrel; i++) {
        const uint8_t *r = d + relofs + 4 * i;
        relocate(base + rd16(r + 2) * 16u + rd16(r));
    }
    for (int k = 0; k < RECOMP_OVERLAY_COUNT; k++) {
        const RecompOverlay *o = &recomp_overlays[k];
        uint32_t a0 = o->seg * 16u;
        uint32_t n = o->file_ofs < size ? (uint32_t)size - o->file_ofs : 0;
        memcpy(mem + a0, d + o->file_ofs, n < o->size ? n : o->size);
        for (unsigned i = 0; i < o->nrelocs; i++) {
            const uint8_t *r = d + o->reloc_ofs + 4 * i;
            relocate(a0 + rd16(r + 2) * 16u + rd16(r));
        }
    }
    free(d);
    return 0;
}
