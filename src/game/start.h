/* Starting the program and a game, saving and loading (overlay 26): helpers shared by
 * src/game/start*.c and saves.c.
 *
 * As in the reports (reports.h), the replacements keep their locals where the originals do: in a
 * frame of the same size on the emulated stack (frame_enter), with the registers the original
 * saves pushed below it, so that every call finds the stack as the original's does. */
#ifndef RECOL_START_H
#define RECOL_START_H

#include "reports.h"

/* push si / push di after the frame, popped again before frame_leave. */
static inline void save_si_di(void)
{
    PUSH(DI);
    PUSH(SI);
}
static inline void restore_si_di(void)
{
    SI = POP();
    DI = POP();
}

/* The result (none, a word, a far pointer), and no 32-bit or byte result left claimed by a
 * callee's replacement. */
static inline void start_return_void(void)
{
    return_nothing();
    lift_result_long = 0;
    lift_result_byte = 0;
}
static inline void start_return_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}
static inline void start_return_far(FarPointer pointer)
{
    lift_result_byte = 0;
    lift_result_void = 0;
    return_far(pointer);
}

/* A far pointer kept in two locals (offset, segment at the offsets given). */
static inline FarPointer local_far(uint16_t offset_local, uint16_t segment_local)
{
    return far_pointer(lw(segment_local), lw(offset_local));
}
static inline void set_local_far(uint16_t offset_local, uint16_t segment_local, FarPointer pointer)
{
    slw(offset_local, pointer.offset);
    slw(segment_local, pointer.segment);
}

/* message_load of a section of a text file (DX: 0): the message, or a null pointer. */
static inline FarPointer load_message(uint16_t file, uint16_t section)
{
    AX = section;
    BX = file;
    DX = 0;
    CF0(message_load);
    return far_pointer(DX, AX);
}
/* message_show of a section of a text file (DX: 0): the answer. */
static inline uint16_t show_message(uint16_t file, uint16_t section)
{
    AX = section;
    BX = file;
    DX = 0;
    return CF0(message_show);
}
static inline uint16_t run_message(FarPointer message)
{
    return call_far_function_popping(message_run, 2, message.offset, message.segment);
}
static inline void free_memory(FarPointer block)
{
    call_far_function_popping(memory_free, 2, block.offset, block.segment);
}

/* The width of a text (near, in the stack segment) in a font (far pointer at `font`); AX: the
 * spacing argument. */
static inline int16_t text_width_in(uint16_t text, uint16_t font, uint16_t spacing)
{
    AX = spacing;
    return (int16_t)call_far_function_popping(font_text_width, 4, text, SS, data_word(font),
                                              data_word((uint16_t)(font + 2)));
}

/* Appends a string table entry reached by a far pointer (string_table_entry_far). */
static inline void append_far_table_string(uint16_t text, uint16_t index)
{
    CF(string_table_entry_far, index);
    CF(crt_far_strcat, text, SS, AX, DX);
}

#endif
