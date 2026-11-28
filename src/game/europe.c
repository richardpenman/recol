/* Europe (overlay 4): the selected European nation's market and its units in Europe, which are
 * kept at the map position (EUROPE_POSITION + nation, EUROPE_POSITION + nation). */
#include "game.h"
#include "lift.h"

static uint16_t selected_nation(void) { return data_word(SELECTED_EUROPEAN_NATION_RECORD); }

static int8_t price(int16_t cargo)
{
    return (int8_t)data_byte((uint16_t)(selected_nation() + EUROPEAN_NATION_PRICES + cargo));
}

LIFTED_FAR(european_market_buy_price) /* int (int cargo): at least 0 */
{
    int16_t cargo = (int16_t)arg_far(0);
    int16_t buy = (int16_t)(price(cargo) + (int8_t)data_byte((uint16_t)(MARKET_SPREADS + cargo * MARKET_RECORD_SIZE)));
    AX = (uint16_t)(buy < 0 ? 0 : buy);
}

LIFTED_FAR(european_market_sell_price) /* int (int cargo): at least 0 */
{
    int16_t sell = (int16_t)(price((int16_t)arg_far(0)) - 1);
    AX = (uint16_t)(sell < 0 ? 0 : sell);
}

LIFTED_FAR(european_market_boycotted) /* int (int cargo): its bit, not 0 or 1 */
{
    AX = (uint16_t)((1u << (arg_far(0) & 31)) & data_word((uint16_t)(selected_nation() + EUROPEAN_NATION_BOYCOTTS)));
}

/* The n-th ship (from 0) of the selected nation in Europe, or -1. */
LIFTED_FAR(europe_nth_ship) /* int (int n) */
{
    int16_t found = -1, count = -1;
    AX = DX = (uint16_t)((int16_t)data_word(SELECTED_EUROPEAN_NATION) + EUROPE_POSITION);
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) &&
            ++count == (int16_t)arg_far(0))
            found = unit;
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    AX = (uint16_t)found;
}

/* The selected nation's ships in Europe; *damaged gets those under repair. */
LIFTED_NEAR(europe_count_ships) /* int (int *damaged) */
{
    uint16_t damaged = arg_near(0);
    int16_t ships = 0;
    set_data_word(damaged, 0);
    AX = DX = (uint16_t)((int16_t)data_word(SELECTED_EUROPEAN_NATION) + EUROPE_POSITION);
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
        int type = data_byte((uint16_t)(record + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO))) {
            if ((data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) && type != ARTILLERY)
                set_data_word(damaged, (uint16_t)(data_word(damaged) + 1));
            ships++;
        }
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    AX = (uint16_t)ships;
}
