/* Helpers shared by the Colonizopedia's files (pedia*.c, overlay 22). The generic drawing helpers
 * (show_rectangle, draw_sprite_on, stack_reserve ...) are the colony screen's.
 *
 * The originals keep their texts in their stack frames and pass near pointers to them (SS = DS),
 * so the replacements build the same frames (pedia_frame_enter: BP pushed, the locals below it,
 * SI and DI pushed after them as the originals do) and use the same offsets from BP. */
#ifndef RECOL_PEDIA_H
#define RECOL_PEDIA_H

#include "game.h"
#include "lift.h"
#include "colony_screen.h"
#include "helpers.h"

/* enter size, 0 */
static inline uint16_t pedia_frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
    return BP;
}

/* The entries: a far array of string table indices, two far arrays of bytes. */
static inline uint16_t pedia_count(void) { return data_word(PEDIA_ENTRY_COUNT); }
static inline uint16_t pedia_entry_name_index(int16_t entry)
{
    return far_word(data_far_pointer(PEDIA_ENTRY_NAMES), (uint16_t)(2 * entry));
}
static inline uint8_t pedia_entry_kind(int16_t entry) { return far_byte(data_far_pointer(PEDIA_ENTRY_KINDS), (uint16_t)entry); }
static inline uint8_t pedia_entry_subtype(int16_t entry)
{
    return far_byte(data_far_pointer(PEDIA_ENTRY_SUBTYPES), (uint16_t)entry);
}

/* A word of a sprite's header in a sheet (12 bytes per sprite from +0x3e: +0 the width, +2 the
 * height); the sheet given as its far pointer. */
static inline int16_t sheet_sprite_word(FarPointer sheet, int16_t sprite, uint16_t field)
{
    return (int16_t)far_word(sheet, (uint16_t)(0x3e + sprite * 12 + field));
}

static inline void text_spaces(uint16_t text, uint16_t count) { call_far_function(text_append_spaces, 2, text, count); }
static inline void text_call(RecompFn append, uint16_t text) { call_far_function(append, 1, text); }

/* Text in the tiny font: returns the x after it. */
static inline uint16_t tiny_text_colored(uint16_t text, int16_t x, int16_t y, uint16_t colour)
{
    return call_far_function(tiny_text_draw_colored, 5, text, SS, (uint16_t)x, (uint16_t)y, colour);
}

static inline void draw_icon_sprite(int16_t sprite, int16_t x, int16_t y)
{
    draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, sprite, x, y);
}

/* ---- the entries' pages (pedia_entries.c) ---- */

/* The wood panel with the title at the top; returns the y below it (the font's height + 7). */
int16_t pedia_draw_title(void);
/* "(" name ": " the category's name ")" centred at y in the highlight colour; returns the font's
 * height. The name is a string table index. */
void pedia_heading_open(uint16_t text, uint16_t name_index);
uint16_t pedia_heading_close(uint16_t text, uint16_t kind, int16_t y);
/* The page's text: the PEDIA message of the section (CARGO 3 ...) with the entry's name as its
 * string 0, at y; the screen shown, then a key or a click waited for. */
void pedia_show_page(uint16_t text, uint16_t section, uint16_t number, int16_t y, uint16_t name_index);
void pedia_show_page_text(uint16_t text);   /* (the last part) */

#endif
