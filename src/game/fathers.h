/* The founding fathers, the liberty bells and independence (overlay 06): helpers shared by
 * src/game/fathers.c and src/game/independence.c.
 *
 * As the reports do (reports.h), the replacements keep their local variables where the
 * originals do: in a frame of the same size on the emulated stack, BP pointing at it
 * (frame_enter, frame_leave), so that the callees' frames are where the original's calls put them
 * and the texts built in a local are where the original builds them. Locals are named by their
 * offsets below BP. */
#ifndef RECOL_FATHERS_H
#define RECOL_FATHERS_H

#include "ai.h"
#include "colony_screen.h"   /* (SURFACE_ARGS) */

/* The frame: PUSH BP, BP = SP, SP -= size (enter size, 0, then the registers pushed), and back. */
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
/* A local's address (BP - offset), its word (signed: li) and byte. */
static inline uint16_t lea(uint16_t offset) { return (uint16_t)(BP - offset); }
static inline uint16_t lw(uint16_t offset) { return RW(SS, lea(offset)); }
static inline int16_t li(uint16_t offset) { return (int16_t)RW(SS, lea(offset)); }
static inline void slw(uint16_t offset, int value) { WW(SS, lea(offset), (uint16_t)value); }
static inline void lw_add(uint16_t offset, int value) { slw(offset, lw(offset) + value); }
/* The far function's argument n, read through BP. */
static inline uint16_t frame_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline int16_t frame_int(int n) { return (int16_t)frame_arg(n); }

/* The result as a word or none (the result flags nested replacements set are cleared). */
static inline void return_word(uint16_t value)
{
    AX = value;
    lift_result_long = lift_result_byte = lift_result_void = 0;
}
static inline void return_void(void)
{
    lift_result_long = lift_result_byte = 0;
    lift_result_void = 1;
}

static inline int is_human(int16_t nation) { return nation < EUROPEAN_NATION_COUNT && is_human_player(nation); }
static inline int header_flag(uint16_t flag) { return (data_word(HEADER_FLAGS) & flag) != 0; }

/* The nation's record's fields; the selected nation's (european_nation_select). */
static inline uint16_t nation_field(int16_t nation, uint16_t field) { return (uint16_t)(nation_record(nation) + field); }
static inline uint16_t selected_nation_field(uint16_t field)
{
    return (uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + field);
}

/* A founding father's record (FATHERS): his name (a string table index), his category, his
 * weight in an era (founding_father_era). */
static inline uint16_t father_name(int16_t father) { return data_word((uint16_t)(FATHERS + father * FATHER_SIZE)); }
static inline uint8_t father_category(int16_t father)
{
    return data_byte((uint16_t)(FATHERS + father * FATHER_SIZE + FATHER_CATEGORY));
}
static inline uint8_t father_weight(int16_t father, int16_t era)
{
    return data_byte((uint16_t)(FATHERS + father * FATHER_SIZE + FATHER_WEIGHTS + era));
}
static inline int has_father(int16_t nation, int16_t father)
{
    return CALLF(nation_has_founding_father, U16(nation), U16(father)) != 0;
}

/* The message's strings and numbers (message_set_*). */
static inline void set_table_string(uint16_t slot, uint16_t index) { CALLF(message_set_table_string, slot, index); }
static inline void set_message_number(uint16_t slot, int32_t number)
{
    CALLF(message_set_number, slot, (uint16_t)number, (uint16_t)((uint32_t)number >> 16));
}
static inline uint16_t show_advisor(uint16_t section, uint16_t advisor)
{
    return CALLF(message_show_with_advisor, section, advisor);
}
/* A GAME.TXT message (message_show) or menu (message_load: its record, a far pointer). */
static inline uint16_t show_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    return call_far_function(message_show, 0);
}
static inline FarPointer load_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    return far_pointer_result();
}

#endif
