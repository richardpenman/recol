/* Colonies (segment 05eb): records of COLONY_SIZE bytes at COLONIES. Much of the game works on
 * the selected colony (colony_select). */
#include "game.h"
#include "lift.h"

static uint16_t colony_record(int16_t colony) { return (uint16_t)(COLONIES + colony * COLONY_SIZE); }

LIFTED_FAR(colony_select) /* void (int colony) */
{
    int16_t colony = (int16_t)arg_far(0);
    int invalid = 0;
    set_data_word(SELECTED_COLONY, (uint16_t)colony);
    if (colony < 0 || colony >= (int16_t)data_word(COLONY_COUNT)) {
        colony = 0;
        set_arg_far(0, 0);      /* the original changes its argument */
        invalid = 1;
    }
    uint16_t record = colony_record(colony);
    set_data_word(SELECTED_COLONY_RECORD, record);
    uint8_t nation = data_byte((uint16_t)(record + COLONY_NATION));
    int players = nation == data_byte(VIEWING_NATION) && nation < EUROPEAN_NATION_COUNT &&
                  data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0 && !invalid;
    set_data_byte(SELECTED_COLONY_IS_PLAYERS, (uint8_t)players);
    set_data_word(0x348, 0);
    set_data_byte(0x34c, 0);
    return_nothing();
}

LIFTED_FAR(colony_land_region) /* int (int colony) */
{
    uint16_t record = colony_record((int16_t)arg_far(0));
    AX = (uint16_t)land_region(data_byte((uint16_t)(record + COLONY_X)), data_byte((uint16_t)(record + COLONY_Y)));
}

/* The building's bit (not 0 or 1), 0 for "no building" (< 0). */
static uint16_t has_building(int16_t colony, int16_t building)
{
    if (building < 0)
        return 0;
    return data_byte((uint16_t)(colony_record(colony) + COLONY_BUILDINGS + (building >> 3))) & (1 << (building & 7));
}

LIFTED_FAR(colony_has_building) /* int (int colony, int building) */
{
    AX = has_building((int16_t)arg_far(0), (int16_t)arg_far(1));
}

LIFTED_FAR(current_colony_has_building) /* int (int building) */
{
    AX = has_building((int16_t)data_word(SELECTED_COLONY), (int16_t)arg_far(0));
}

/* The colony on the tile, or -1 (with a message if the map says there is one). */
LIFTED_FAR(colony_at) /* int (int x, int y) */
{
    int16_t x = (int16_t)arg_far(0), y = (int16_t)arg_far(1);
    int16_t found = -1;
    if (is_inner_tile(x, y) && (int16_t)call_far_function(map_colony_nation, 2, (uint16_t)x, (uint16_t)y) >= 0) {
        for (int16_t colony = 0; found < 0 && colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            uint16_t record = colony_record(colony);
            if (data_byte((uint16_t)(record + COLONY_X)) == (uint8_t)x &&
                data_byte((uint16_t)(record + COLONY_Y)) == (uint8_t)y)
                found = colony;
        }
        if (found < 0) {
            BX = 0x350;     /* "COLONYFLAG" in GAME.TXT */
            call_far_function(message_show_game_text, 0);
        }
    }
    AX = (uint16_t)found;
}
