/* Helpers shared by the advisers' reports (reports*.c, overlay 05).
 *
 * The reports keep their local variables where the originals do: in a frame of the same size on
 * the emulated stack, BP pointing at it (frame_enter, frame_leave), so that the texts built there
 * and every read of a local see what the original's would. Locals are named by their offsets
 * below BP. */
#ifndef RECOL_REPORTS_H
#define RECOL_REPORTS_H

#include "game.h"
#include "lift.h"
#include "colony_screen.h"

/* Calls a function of the program with its arguments on the stack (cdecl). */
#define REPORT_ARGC_(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, n, ...) n
#define REPORT_ARGC(...) REPORT_ARGC_(__VA_ARGS__, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define CF(function, ...) call_far_function(function, REPORT_ARGC(__VA_ARGS__), __VA_ARGS__)
#define CF0(function) call_far_function(function, 0)
#define U(value) ((uint16_t)(value))

/* The frame: PUSH BP, BP = SP, SP -= size (enter size, 0), and back (leave). */
static inline void frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
}
static inline void frame_leave(void)
{
    SP = BP;
    BP = POP();
}
/* A local's address (BP - offset) and its word, signed word, byte. */
static inline uint16_t lea(uint16_t offset) { return (uint16_t)(BP - offset); }
static inline uint16_t lw(uint16_t offset) { return RW(SS, lea(offset)); }
static inline int16_t li(uint16_t offset) { return (int16_t)RW(SS, lea(offset)); }
static inline void slw(uint16_t offset, int value) { WW(SS, lea(offset), (uint16_t)value); }
static inline uint8_t lb(uint16_t offset) { return RB(SS, lea(offset)); }
static inline void slb(uint16_t offset, int value) { WB(SS, lea(offset), (uint8_t)value); }
static inline void lw_add(uint16_t offset, int value) { slw(offset, lw(offset) + value); }
/* The far function's argument n, read through BP (BP + 6 + 2n), and changed in place. */
static inline uint16_t frame_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline void set_frame_arg(int n, uint16_t value) { WW(SS, (uint16_t)(BP + 6 + 2 * n), value); }

/* A unit's field's address; the selected colony's byte. */
static inline uint16_t unit_field(int16_t unit, uint16_t field) { return (uint16_t)(UNITS + unit * UNIT_SIZE + field); }
static inline uint8_t selected_colony_byte(uint16_t field)
{
    return data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + field));
}

/* The tiny font's height (its first byte). */
static inline uint8_t tiny_font_height(void) { return far_byte(data_far_pointer(TINY_FONT), 0); }

/* Text building in a local (near: the data segment is the stack segment). */
static inline void text_clear(uint16_t text) { WB(SS, text, 0); }
static inline void append_table_string(uint16_t text, uint16_t index) { CF(text_append_table_string, text, index); }
static inline void append_number(uint16_t text, uint16_t number) { CF(text_append_number, text, SS, number); }
static inline void append_space(uint16_t text) { CF(text_append_space, text); }
static inline void append_colon(uint16_t text) { CF(text_append_colon, text); }

/* tiny_text_draw_colored: returns the x after the text. */
static inline uint16_t draw_tiny(uint16_t text, uint16_t x, uint16_t y, uint16_t colour)
{
    return CF(tiny_text_draw_colored, text, SS, x, y, colour);
}
static inline uint16_t tiny_width(uint16_t text) { return CF(tiny_text_width, text, SS, 0); }
/* A string table entry (far) drawn centred in the tiny font. */
static inline void draw_table_string_centred(uint16_t index, uint16_t left, uint16_t width, uint16_t y,
                                             uint16_t colour)
{
    CF(string_table_entry_far, index);
    CF(tiny_text_draw_centered, AX, DX, left, width, y, colour);
}

/* The end of most reports: the OK button, the whole screen shown, a key or a click awaited. */
static inline void report_finish(void)
{
    CF(report_draw_ok_button, 0xfffe, 0xffff);
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
    CF0(wait_for_key_or_click);
}

#endif
