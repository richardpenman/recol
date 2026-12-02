/* Overlay 08: helpers shared by unit_actions.c, unit_trade_routes.c, voyages.c and statistics.c. */
#ifndef RECOL_UNIT_ACTIONS_H
#define RECOL_UNIT_ACTIONS_H

#include "helpers.h"

/* Whether the nation is a human player's (as the game asks: below 4, the player's control 0). */
static inline int actions_human(int16_t nation) { return nation >= 0 && nation < EUROPEAN_NATION_COUNT && is_human_player(nation); }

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

/* Whether a step of the unit's orders (unit_follow_goto, unit_follow_trade_route) is checked: a
 * computer player's unit whose turn is not drawn (its move is animated otherwise, on the clock,
 * as the status line of a ship sailing for Europe), while a human player plays (in the automated
 * game, the news of what the move brings, a battle or a meeting, is shown and times out on the
 * clock), away from other nations' units and settlements (meeting them, a battle or a village
 * destroyed and looted, is news for the player). */
static inline int follow_orders_checked(int16_t unit)
{
    int16_t nation = S16(unit_nation_of(unit));
    return !actions_human(nation) && nation != (int16_t)data_byte(VIEWING_NATION) && !data_word(REVEAL_MAP) &&
           any_human_player() && !foreign_near(unit_x(unit), unit_y(unit), nation, 2);
}

static inline uint8_t cargo_value(int16_t nation, uint16_t cargo)
{
    return data_byte((uint16_t)(AI_CARGO_VALUES + nation * 16 + cargo));
}

/* Adds to a byte, up to 255 (byte_add_capped): the sum (from 16 bits, compared signed). */
static inline int16_t add_capped(uint16_t field, int16_t amount)
{
    int16_t sum = (int16_t)(data_byte(field) + amount);
    if (sum > 0xff)
        sum = 0xff;
    set_data_byte(field, (uint8_t)sum);
    return sum;
}

#endif
