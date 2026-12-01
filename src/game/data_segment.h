/* The data segment's initial contents, in C (data_segment.c): VICEROY.EXE's copy is not needed.
 *
 * The program's other data outside its code is all zero at the start: the trade routes' far
 * segment (1c32:0000, TRADE_ROUTES_SEGMENT) and the words src/game keeps in code segments
 * (0b39:0000 the BIOS's timer vector, 0c32:0006 the int 24h vector, 0e2d:0012 and 0e2d:0014 the
 * dissolve's measures, 11b5:0250 and 11b5:0458 the FAB coder's read procedure and parameters). */
#ifndef RECOL_DATA_SEGMENT_H
#define RECOL_DATA_SEGMENT_H

#include <stdint.h>

enum {
    DATA_SEGMENT_IMAGE_PARAGRAPH = 0x1b5a,  /* DGROUP's paragraph in the program's image */
    DATA_SEGMENT_INIT_SIZE = 0x2cc5,        /* its bytes in the image (the rest starts as zeros) */
};

/* Writes the data segment's initial bytes (DATA_SEGMENT_INIT_SIZE of them) at dgroup, its far
 * pointers to the program's code relative to load_segment (where the image is loaded).
 * 0, or -1 if the table is damaged. */
int data_segment_init(uint8_t *dgroup, uint16_t load_segment);

#endif
