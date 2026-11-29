/* Expanded memory (EMS 4.0, int 67h), which the sound drivers use for the digitized effects
 * (coldig.bin). The 64 KB page frame is at the top of conventional memory (EMS_FRAME_SEG,
 * reserved by dos.c), the area above 640 KB holding the program's overlays; mapping a page
 * copies the frame's slot out to the page it held and the new page in. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "machine.h"

#define PAGE 16384
#define TOTAL_PAGES 128          /* 2 MB */
#define MAX_HANDLES 32

static struct {
    int used;
    int npages;
    uint8_t **pages;
} handles[MAX_HANDLES];

static struct { int handle, page; } slot[4];   /* what each physical page shows (-1: nothing) */
static int free_pages = TOTAL_PAGES;
static int verbose;

static uint8_t *frame(int p) { return mem + EMS_FRAME_SEG * 16u + (uint32_t)p * PAGE; }

/* ---- the state for the replacement verification (src/game/lift.c): the frame is in the memory
 * snapshot, the mapping and the pages written while a call is checked are kept here ---- */
typedef struct { int handle, page; uint8_t *before, *after; } Written;
static struct {
    int recording;
    Written *written;           /* the pages written by the run: their contents before */
    int count, capacity;
} runs[2];
static int run;                 /* 0 the original's, 1 the replacement's */
static struct { int handle, page; } slot_before[4], slot_after_original[4];

static void note_written(int h, int page)
{
    if (!runs[run].recording)
        return;
    for (int i = 0; i < runs[run].count; i++)
        if (runs[run].written[i].handle == h && runs[run].written[i].page == page)
            return;
    if (runs[run].count == runs[run].capacity) {
        runs[run].capacity = runs[run].capacity ? runs[run].capacity * 2 : 4;
        runs[run].written = realloc(runs[run].written, sizeof(Written) * (size_t)runs[run].capacity);
    }
    Written *w = &runs[run].written[runs[run].count++];
    w->handle = h;
    w->page = page;
    w->before = malloc(PAGE);
    w->after = NULL;
    memcpy(w->before, handles[h].pages[page], PAGE);
}

static void forget(int r)
{
    for (int i = 0; i < runs[r].count; i++) {
        free(runs[r].written[i].before);
        free(runs[r].written[i].after);
    }
    runs[r].count = 0;
    runs[r].recording = 0;
}

static void restore_before(int r)
{
    for (int i = runs[r].count - 1; i >= 0; i--)
        memcpy(handles[runs[r].written[i].handle].pages[runs[r].written[i].page], runs[r].written[i].before, PAGE);
}

void ems_verify_begin(void)
{
    memcpy(slot_before, slot, sizeof slot);
    run = 0;
    runs[0].recording = 1;
}

void ems_verify_between(void)
{
    memcpy(slot_after_original, slot, sizeof slot);
    for (int i = 0; i < runs[0].count; i++) {
        Written *w = &runs[0].written[i];
        w->after = malloc(PAGE);
        memcpy(w->after, handles[w->handle].pages[w->page], PAGE);
    }
    restore_before(0);
    memcpy(slot, slot_before, sizeof slot);
    run = 1;
    runs[1].recording = 1;
}

void ems_verify_end(int keep_original)
{
    if (keep_original) {
        restore_before(1);
        for (int i = 0; i < runs[0].count; i++)
            memcpy(handles[runs[0].written[i].handle].pages[runs[0].written[i].page], runs[0].written[i].after, PAGE);
        memcpy(slot, slot_after_original, sizeof slot);
    }
    forget(0);
    forget(1);
    run = 0;
}

static void unmap(int p)
{
    if (slot[p].handle >= 0) {
        note_written(slot[p].handle, slot[p].page);
        memcpy(handles[slot[p].handle].pages[slot[p].page], frame(p), PAGE);
    }
    slot[p].handle = -1;
}

static int map(int p, int h, int page)
{
    if (p < 0 || p > 3)
        return 0x8B;
    if (page == 0xFFFF) {
        unmap(p);
        return 0;
    }
    if (h < 0 || h >= MAX_HANDLES || !handles[h].used)
        return 0x83;
    if (page < 0 || page >= handles[h].npages)
        return 0x8A;
    if (slot[p].handle == h && slot[p].page == page)
        return 0;
    /* the same logical page in another slot: keep one copy */
    for (int q = 0; q < 4; q++)
        if (q != p && slot[q].handle == h && slot[q].page == page)
            unmap(q);
    unmap(p);
    memcpy(frame(p), handles[h].pages[page], PAGE);
    slot[p].handle = h;
    slot[p].page = page;
    return 0;
}

static int resize(int h, int n)
{
    if (n - handles[h].npages > free_pages)
        return 0x88;
    for (int p = 0; p < 4; p++)
        if (slot[p].handle == h && slot[p].page >= n)
            unmap(p);
    for (int k = n; k < handles[h].npages; k++)
        free(handles[h].pages[k]);
    uint8_t **pages = realloc(handles[h].pages, sizeof *pages * (size_t)(n ? n : 1));
    if (!pages)
        return 0x80;
    for (int k = handles[h].npages; k < n; k++)
        pages[k] = calloc(1, PAGE);
    free_pages -= n - handles[h].npages;
    handles[h].pages = pages;
    handles[h].npages = n;
    return 0;
}

void ems_init(void)
{
    verbose = getenv("RECOL_TRACE_EMS") != NULL;
    for (int p = 0; p < 4; p++)
        slot[p].handle = -1;
    handles[0].used = 1;    /* the system handle */
    /* int 67h's vector points into a "device" whose name the programs check */
    static const char name[] = "EMMXXXX0";
    memcpy(mem + EMS_DEVICE_SEG * 16u + 10, name, 8);
    WW(0, 0x67 * 4, 0x67);
    WW(0, 0x67 * 4 + 2, EMS_DEVICE_SEG);
}

void ems_int67(void)
{
    int status = 0;
    if (verbose)
        fprintf(stderr, "ems: ax=%04x bx=%04x dx=%04x\n", AX, BX, DX);
    switch (AH) {
    case 0x40: break;
    case 0x41: BX = EMS_FRAME_SEG; break;
    case 0x42: BX = (uint16_t)free_pages; DX = TOTAL_PAGES; break;
    case 0x43: {
        int h;
        for (h = 1; h < MAX_HANDLES && handles[h].used; h++)
            ;
        if (h == MAX_HANDLES) { status = 0x85; break; }
        if (BX > free_pages) { status = 0x88; break; }
        handles[h].used = 1;
        handles[h].npages = 0;
        handles[h].pages = NULL;
        status = resize(h, BX);
        if (!status) DX = (uint16_t)h;
        else handles[h].used = 0;
        break;
    }
    case 0x44: status = map(AL, DX, BX); break;
    case 0x45:
        if (DX == 0 || DX >= MAX_HANDLES || !handles[DX].used) { status = 0x83; break; }
        resize(DX, 0);
        free(handles[DX].pages);
        handles[DX].pages = NULL;
        handles[DX].used = 0;
        break;
    case 0x46: AL = 0x40; break;
    case 0x47: case 0x48: break;   /* save / restore the page map: the drivers restore by mapping */
    case 0x4B: {
        int n = 0;
        for (int h = 0; h < MAX_HANDLES; h++) n += handles[h].used;
        BX = (uint16_t)n;
        break;
    }
    case 0x4C:
        if (DX >= MAX_HANDLES || !handles[DX].used) status = 0x83;
        else BX = (uint16_t)handles[DX].npages;
        break;
    case 0x4D: {
        int n = 0;
        for (int h = 0; h < MAX_HANDLES; h++)
            if (handles[h].used) {
                WW(ES, (uint16_t)(DI + 4 * n), (uint16_t)h);
                WW(ES, (uint16_t)(DI + 4 * n + 2), (uint16_t)handles[h].npages);
                n++;
            }
        BX = (uint16_t)n;
        break;
    }
    case 0x50:
        if (AL == 0) {
            for (int i = 0; i < CX && !status; i++)
                status = map(RW(DS, (uint16_t)(SI + 4 * i + 2)), DX, RW(DS, (uint16_t)(SI + 4 * i)));
        } else {
            for (int i = 0; i < CX && !status; i++) {
                int seg = RW(DS, (uint16_t)(SI + 4 * i + 2));
                status = map((seg - EMS_FRAME_SEG) / (PAGE / 16), DX, RW(DS, (uint16_t)(SI + 4 * i)));
            }
        }
        break;
    case 0x51:
        if (DX >= MAX_HANDLES || !handles[DX].used) { status = 0x83; break; }
        status = resize(DX, BX);
        BX = (uint16_t)handles[DX].npages;
        break;
    case 0x58:
        if (AL == 0)
            for (int p = 0; p < 4; p++) {
                WW(ES, (uint16_t)(DI + 4 * p), (uint16_t)(EMS_FRAME_SEG + p * (PAGE / 16)));
                WW(ES, (uint16_t)(DI + 4 * p + 2), (uint16_t)p);
            }
        CX = 4;
        break;
    default:
        if (verbose) fprintf(stderr, "ems: function %02x not supported\n", AH);
        status = 0x84;
        break;
    }
    AH = (uint8_t)status;
}
