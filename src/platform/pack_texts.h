/* reCol's own NAMES.TXT, LABELS.TXT, MENU.TXT, PEDIA.TXT, COLONY.TXT, TRIBE.TXT, WOODCUT.TXT,
 * OPENING.TXT and CLOSING.TXT, built in (pack_texts.c): written afresh for reCol. */
#ifndef RECOL_PACK_TEXTS_H
#define RECOL_PACK_TEXTS_H

#include <stddef.h>

/* Whether the text NAME (any case) is built in. */
int pack_text_has(const char *name);

/* The text NAME as a file (CR LF lines), allocated (to be freed), its size in *size; NULL when
 * not built in or out of memory. */
char *pack_text_file(const char *name, size_t *size);

#endif
