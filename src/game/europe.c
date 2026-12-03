/* Europe (overlay 4): the selected European nation's market and its units in Europe, which are
 * kept at the map position (EUROPE_POSITION + nation, EUROPE_POSITION + nation). */
#include "game.h"
#include "lift.h"
#include "helpers.h"
#include "native.h"

static int8_t price(int16_t cargo)
{
    return (int8_t)data_byte((uint16_t)(selected_nation_record() + EUROPEAN_NATION_PRICES + cargo));
}

/* At least 0. */
NATIVE_FAR uint16_t european_market_buy_price_native(int16_t cargo)
{
    int16_t buy = (int16_t)(price(cargo) + (int8_t)data_byte((uint16_t)(MARKET_SPREADS + cargo * MARKET_RECORD_SIZE)));
    return (uint16_t)(buy < 0 ? 0 : buy);
}

/* At least 0. */
NATIVE_FAR uint16_t european_market_sell_price_native(int16_t cargo)
{
    int16_t sell = (int16_t)(price(cargo) - 1);
    return (uint16_t)(sell < 0 ? 0 : sell);
}

/* Its bit, not 0 or 1. */
NATIVE_FAR uint16_t european_market_boycotted_native(uint16_t cargo)
{
    return (uint16_t)((1u << (cargo & 31)) & data_word((uint16_t)(selected_nation_record() + EUROPEAN_NATION_BOYCOTTS)));
}

/* The n-th ship (from 0) of the selected nation in Europe, or -1. */
NATIVE_FAR int16_t europe_nth_ship_native(int16_t n)
{
    int16_t found = -1, count = -1;
    AX = DX = (uint16_t)((int16_t)data_word(SELECTED_EUROPEAN_NATION) + EUROPE_POSITION);
    for (int16_t unit = (int16_t)call_far_function(unit_stack_at, 0); unit >= 0;) {
        int type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO)) &&
            ++count == n)
            found = unit;
        AX = (uint16_t)unit;
        unit = (int16_t)call_far_function(unit_next_on_tile, 0);
    }
    return found;
}

/* The selected nation's ships in Europe; *damaged gets those under repair. */
NATIVE_NEAR uint16_t europe_count_ships_native(uint16_t damaged)
{
    uint16_t ships = 0;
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
    return ships;
}
