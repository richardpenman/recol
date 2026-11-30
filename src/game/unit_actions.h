/* Overlay 08: helpers shared by unit_actions.c, unit_trade_routes.c, voyages.c and statistics.c. */
#ifndef RECOL_UNIT_ACTIONS_H
#define RECOL_UNIT_ACTIONS_H

#include "ai.h"

/* The result (none, a word), and no 32-bit or byte result left claimed by a callee replacement. */
static inline void actions_return_void(void)
{
    return_nothing();
    lift_result_long = 0;
    lift_result_byte = 0;
}
static inline void actions_return_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}

/* The original's stack frame (enter locals, 0 and the registers it saves), so that the calls
 * made from the replacement find the stack where the original's do; its arguments and locals
 * (bp - offset) are reached through BP. */
static inline void actions_frame_open(uint16_t locals, int saved_registers)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - locals - 2 * saved_registers);
}
static inline void actions_frame_close(void)
{
    SP = BP;
    BP = POP();
}
static inline uint16_t actions_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline uint16_t actions_local(uint16_t offset) { return (uint16_t)(BP - offset); }

/* Whether the nation is a human player's (as the game asks: below 4, the player's control 0). */
static inline int actions_human(int16_t nation) { return nation >= 0 && nation < EUROPEAN_NATION_COUNT && is_human_player(nation); }
static inline int16_t playing_nation(void) { return (int16_t)data_word(PLAYING_NATION); }

/* Whether the map shows what the playing nation does: its own turn on the screen, or the whole
 * map revealed with the turns of its kind (European, native) drawn. */
static inline int playing_turn_drawn(void)
{
    int16_t playing = playing_nation();
    if (playing == (int16_t)data_word(VIEWING_NATION))
        return 1;
    if (!data_word(REVEAL_MAP))
        return 0;
    return (data_word(HEADER_FLAGS) & (playing < 4 ? HEADER_FLAG_SHOW_EUROPEAN_TURNS : HEADER_FLAG_SHOW_NATIVE_TURNS)) != 0;
}

static inline int any_human_player_playing(void)
{
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (is_human_player(nation))
            return 1;
    return 0;
}

/* Whether a status line shown now waits for the one shown before (status_wait: on the clock,
 * which does not move while a call is checked). */
static inline int status_line_waits(void)
{
    return data_byte(STATUS_VISIBLE) && !data_word(MOUSE_PREVIOUS_BUTTONS);
}

/* Whether another nation's units or settlements (European or native) are within `reach` tiles
 * of x, y: a unit moving there may meet them or fight (news shown to the human player). */
static inline int foreign_near(int16_t x, int16_t y, int16_t nation, int16_t reach)
{
    for (int16_t dy = (int16_t)-reach; dy <= reach; dy++)
        for (int16_t dx = (int16_t)-reach; dx <= reach; dx++) {
            int16_t at_x = (int16_t)(x + dx), at_y = (int16_t)(y + dy);
            if (at_x < 0 || at_y < 0 || at_x >= (int16_t)data_word(MAP_WIDTH) || at_y >= (int16_t)data_word(MAP_HEIGHT))
                continue;
            int16_t occupant = occupant_nation(at_x, at_y);
            if (occupant >= 0 && occupant != nation)
                return 1;
        }
    return 0;
}

static inline int is_ship(uint8_t type) { return type >= CARAVEL && type <= MAN_O_WAR; }
static inline uint16_t colony_record(void) { return data_word(SELECTED_COLONY_RECORD); }
static inline uint16_t colony_goods_field(uint16_t cargo) { return (uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo); }
static inline uint8_t cargo_value(int16_t nation, uint16_t cargo)
{
    return data_byte((uint16_t)(AI_CARGO_VALUES + nation * 16 + cargo));
}
static inline uint16_t unit_type_word_name(uint8_t type)
{
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}
static inline uint16_t cargo_name(uint16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }

/* Adds to a byte, up to 255 (byte_add_capped): the sum (from 16 bits, compared signed). */
static inline int16_t add_capped(uint16_t field, int16_t amount)
{
    int16_t sum = (int16_t)(data_byte(field) + amount);
    if (sum > 0xff)
        sum = 0xff;
    set_data_byte(field, (uint8_t)sum);
    return sum;
}

static inline void increment_byte(uint16_t field) { set_data_byte(field, (uint8_t)(data_byte(field) + 1)); }

#endif
