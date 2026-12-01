/* The standalone build's machine side (docs/STANDALONE.md): the program's memory without
 * VICEROY.EXE, and the table through which every call by address reaches the C of src/game.
 *
 * Memory: the 1 MB address space stays as the other builds have it, with the program's image at
 * LOAD_SEG and the overlays at their segments from B000, but no code in it: the data segment's
 * initial contents come from src/game/data_segment.c, everything else starts as zeros (the data
 * the program keeps elsewhere starts as zeros in VICEROY.EXE too: src/game/data_segment.h).
 *
 * Calls: tools/lift_table.py --standalone lists every function of src/game with its original
 * address (standalone_functions); standalone_resolve puts them at their real segments, sorted,
 * in recomp_table, which src/dos/cpu.c searches for each call by address (cpu_call_far,
 * cpu_call_near, cpu_int: the far pointers the program keeps in its data, interrupt vectors,
 * the mouse driver's handler). An address reached through another segment:offset spelling is
 * found by its linear address, and an .RTLink thunk (whose code is not in memory) by its target
 * (src/dos/standalone_layout.h). An address without a C function ends the program with the
 * address: nothing is interpreted. */
#ifdef RECOL_STANDALONE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/data_segment.h"
#include "cpu.h"
#include "machine.h"
#include "standalone_layout.h"

enum {
    OVERLAY_BASE = 0xB000,
    /* the start-up's address (the Microsoft C start-up, which src/game/standalone.c replaces) and
     * the stack VICEROY.EXE's header gives (image 25E5:4096) */
    ENTRY_SEG = LOAD_SEG + 0x0D1D,
    ENTRY_OFF = 0x0150,
    ENTRY_SS = LOAD_SEG + 0x25E5,
    ENTRY_SP = 0x4096,
};

RecompThunk recomp_thunks[STANDALONE_THUNK_COUNT];
int recomp_thunk_count;

uint16_t machine_overlay_seg(int index)
{
    if (index < 1 || index > STANDALONE_OVERLAY_COUNT)
        return 0;
    uint16_t seg = OVERLAY_BASE;
    for (int i = 1; i < index; i++)
        seg = (uint16_t)(seg + standalone_overlay_paragraphs[i - 1]);
    return seg;
}

int machine_overlay_count(void) { return STANDALONE_OVERLAY_COUNT; }

void machine_entry(uint16_t *seg, uint16_t *off, uint16_t *ss, uint16_t *sp)
{
    *seg = ENTRY_SEG;
    *off = ENTRY_OFF;
    *ss = ENTRY_SS;
    *sp = ENTRY_SP;
}

/* No file read: the data segment's initial contents put in place (the rest of memory is zeros). */
int machine_load(const char *exe_name)
{
    (void)exe_name;
    uint8_t *dgroup = mem + (LOAD_SEG + DATA_SEGMENT_IMAGE_PARAGRAPH) * 16u;
    if (data_segment_init(dgroup, LOAD_SEG) != 0) {
        fprintf(stderr, "recol: the built-in data segment is damaged\n");
        return -1;
    }
    return 0;
}

static uint16_t real_segment(int overlay, uint16_t seg)
{
    return (uint16_t)((overlay ? machine_overlay_seg(overlay) : LOAD_SEG) + seg);
}

static int by_address(const void *a, const void *b)
{
    const RecompFunc *x = a, *y = b;
    return x->seg != y->seg ? (x->seg < y->seg ? -1 : 1) : (x->off < y->off ? -1 : x->off > y->off);
}

/* The function at seg:off in the table, exactly or by its linear address. */
static RecompFn table_find(uint16_t seg, uint16_t off)
{
    RecompFunc key = {seg, off, NULL};
    const RecompFunc *found = bsearch(&key, recomp_table, (size_t)recomp_table_count, sizeof *recomp_table, by_address);
    if (found)
        return found->fn;
    uint32_t lin = LIN(seg, off);
    for (int i = 0; i < recomp_table_count; i++)
        if (LIN(recomp_table[i].seg, recomp_table[i].off) == lin)
            return recomp_table[i].fn;
    return NULL;
}

void standalone_resolve(void)
{
    recomp_table_count = 0;
    for (int i = 0; i < standalone_function_count; i++) {
        const StandaloneFunction *f = &standalone_functions[i];
        RecompFunc *entry = &recomp_table[recomp_table_count++];
        entry->seg = real_segment(f->overlay, f->seg);
        entry->off = f->off;
        entry->fn = f->fn;
    }
    qsort(recomp_table, (size_t)recomp_table_count, sizeof *recomp_table, by_address);
    for (int i = 1; i < recomp_table_count; i++)
        if (by_address(&recomp_table[i - 1], &recomp_table[i]) == 0 && recomp_table[i - 1].fn != recomp_table[i].fn)
            fprintf(stderr, "recol: two functions at %04x:%04x\n", recomp_table[i].seg, recomp_table[i].off);
    /* the thunks whose target has a C function (the others: none of the program's calls) */
    recomp_thunk_count = 0;
    for (int i = 0; i < STANDALONE_THUNK_COUNT; i++) {
        const StandaloneThunk *t = &standalone_thunks[i];
        RecompFn fn = table_find(real_segment(t->overlay, t->seg), t->off);
        if (fn)
            recomp_thunks[recomp_thunk_count++] = (RecompThunk){LOAD_SEG * 16u + t->at, fn};
    }
}

/* Where an address is in the program: the image's segment, or the overlay and its offset. */
static void describe(uint16_t seg, uint16_t off, char *text, size_t size)
{
    uint32_t lin = LIN(seg, off);
    for (int i = STANDALONE_OVERLAY_COUNT; i >= 1; i--) {
        uint32_t start = machine_overlay_seg(i) * 16u, end = start + standalone_overlay_paragraphs[i - 1] * 16u;
        if (lin >= start && lin < end) {
            snprintf(text, size, "overlay %d, offset %04x", i, (unsigned)(lin - start));
            return;
        }
    }
    if (seg >= LOAD_SEG && lin < (uint32_t)OVERLAY_BASE * 16u)
        snprintf(text, size, "image %04x:%04x", (unsigned)(seg - LOAD_SEG), (unsigned)off);
    else
        snprintf(text, size, "outside the program");
}

void standalone_missing(uint16_t seg, uint16_t off)
{
    char where[64];
    describe(seg, off, where, sizeof where);
    fprintf(stderr, "recol: a call to %04x:%04x (%s), which has no C function in the standalone build\n",
            (unsigned)seg, (unsigned)off, where);
    machine_fatal();
}

void standalone_call_named(const char *name, int overlay, uint16_t seg, uint16_t off)
{
    uint16_t real = real_segment(overlay, seg);
    RecompFn fn = recomp_find(real, off);
    if (!fn) {
        fprintf(stderr, "recol: %s has no C function in the standalone build\n", name);
        standalone_missing(real, off);
        return;
    }
    fn();
}
#else
typedef int standalone_unused;  /* (ISO C wants something in a file) */
#endif
