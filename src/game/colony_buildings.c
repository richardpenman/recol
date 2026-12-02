/* The selected colony's buildings (segment 05eb): the population its town hall allows, the colony
 * screen's slot of a building, the kind of building a job is done in. */
#include "frame.h"

/* The colonists the town hall's level allows: 4, 8, 12, or 32 (none). */
LIFTED_FAR(selected_colony_population_limit) /* int (void) */
{
    frame_enter(2);
    uint16_t limit;
    switch (call_far_function(selected_colony_town_hall_level, 0)) {
    case 1: limit = 4; break;
    case 2: limit = 8; break;
    case 3: limit = 12; break;
    default: limit = 0x20; break;
    }
    set_local_word(2, limit);
    frame_leave();
    result_word(limit);
}

static int16_t building_place_slot(int16_t building)
{
    int8_t family = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_FAMILY));
    return (int8_t)data_byte((uint16_t)(BUILDING_PLACE_SLOTS + family));
}

/* The colony screen's slot where the building's family (any level) is drawn, or -1 when the colony
 * has none. (The argument becomes the family's first level.) */
LIFTED_FAR(selected_colony_building_family_slot) /* int (int building) */
{
    int16_t slot = -1;
    uint16_t base = call_far_function(building_base_level, 1, arg_far(0));
    set_arg_far(0, base);
    if (call_far_function(current_colony_has_building, 1, base))
        slot = building_place_slot((int16_t)base);
    result_word(U16(slot));
}

/* The colony screen's slot of the building when that level is the one drawn there, or -1. */
LIFTED_FAR(selected_colony_building_slot) /* int (int building) */
{
    int16_t building = (int16_t)arg_far(0), slot = -1;
    if (call_far_function(current_colony_has_building, 1, U16(building))) {
        int16_t place = building_place_slot(building);
        if (data_byte((uint16_t)(BUILDING_SLOT_BUILDINGS + place)) == (uint8_t)building)
            slot = place;
    }
    result_word(U16(slot));
}

/* Where a job is done: 0 outside (on the land, or no job), 1 in a building without a higher
 * level, 2 in one that can be upgraded. */
LIFTED_FAR(job_building_kind) /* int (int job) */
{
    int16_t job = (int16_t)arg_far(0), kind = 0;
    if (job >= 0) {
        int16_t building = (int16_t)call_far_function(job_building, 1, U16(job));
        if (building >= 0) {
            kind = 1;
            if ((int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NEXT_LEVEL)) >= 0)
                kind = 2;
        }
    }
    result_word(U16(kind));
}
