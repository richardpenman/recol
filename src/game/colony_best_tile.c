/* Where a colonist works best (segment 05eb): every free tile around the selected colony, with
 * every outdoor job (or the job asked for), is scored and the best one taken.
 *
 * A tile's score is the job's production there in eighths (capped, when choosing the job, by the
 * room left in the warehouse) plus a little for tiles near the colony, times a weight: the goods'
 * value to the nation (for a computer player; food 4 when the colony has room to grow, else 1),
 * more for goods the colony lacks, less near natives who are alarmed or strong. When the colony
 * runs short of food, the food jobs count 32 times, less what the tile could otherwise give.
 * The locals stay in the original's frame (some are read before they are set). */
#include "frame.h"

enum {
    JOB_FARMER = 0, JOB_FISHERMAN = 8, JOB_LUMBERJACK = 5,
    JOB_TRIED = 0x12,                   /* the colonist's job while the tiles are tried (none outside) */
    JOB_CARPENTER = 13,                 /* a colony of the player's needs one */
    FIRST_FOREST = 8, LAST_FOREST = 0x18,   /* the terrain types with trees (8 to 0x17) */
};

#define L(offset) local_int(offset)
#define SET(offset, value) set_local_word(offset, value)

static int16_t colony_word(uint16_t field) { return (int16_t)data_word((uint16_t)(selected_colony() + field)); }
static int8_t colony_signed_byte(uint16_t field) { return (int8_t)data_byte((uint16_t)(selected_colony() + field)); }

/* Places the colonist (on the selected colony's tile, or a colonist of it) on the best tile for
 * the job (any outdoor job when -1; -2: the scores only, nothing changes). Returns 0 when it found
 * a tile (or made the colonist a carpenter), 1 when not (the colonist keeps its job). The best
 * production and score go to BEST_TILE_PRODUCTION and BEST_TILE_SCORE. */
LIFTED_FAR(selected_colony_place_colonist_on_best_tile) /* int (int colonist, int job) */
{
    enum {
        NOT_PLACED = 0xa, REGION = 0xc, TERRAIN_YIELD = 0xe, BEST_SCORE = 0x10, ARMED_UNITS = 0x12, TILE = 0x14,
        BEST_CARGO = 0x16, BEST_DX = 0x18, BEST_DY = 0x1a, SCORE = 0x1c, BEST_PRODUCTION = 0x1e, TILES = 0x20,
        CARGO = 0x22, DX2 = 0x24, HUMAN = 0x26, OLD_JOB = 0x28, DY2 = 0x2a, PRODUCTION_HERE = 0x2c, SAVED = 0x2e,
        TERRAIN = 0x30, JOB = 0x32, FOOD_SHORT = 0x34, WEIGHT_EXTRA = 0x36, NATION = 0x38, NATIVE_PENALTY = 0x3a,
        DISTANCE_X = 0x3c, DX_MINUS_2 = 0x40, DY_MINUS_2 = 0x42, CAPACITY = 4, ROOM = 6, CLAIM = 8, WEIGHT = 2,
    };
    frame_enter(0x42);
    PUSH(SI);
#define COLONIST frame_int(0)
#define ASKED frame_int(1)
    SET(NOT_PLACED, 1);
    SET(ARMED_UNITS, 0);
    SET(REGION, 0);
    SET(NATION, data_byte((uint16_t)(selected_colony() + COLONY_NATION)));
    SET(HUMAN, L(NATION) < 4 && data_byte((uint16_t)(PLAYERS + L(NATION) * PLAYER_SIZE + PLAYER_CONTROL)) == 0);
    SET(CAPACITY, call_far_function(selected_colony_storage_capacity, 0));
    if (!L(HUMAN)) {
        /* (the armed units in the colony, and its land mass: the natives' threat) */
        SET(SAVED, frame_arg(0));
        AX = data_byte(selected_colony());
        DX = data_byte((uint16_t)(selected_colony() + 1));
        WW(SS, (uint16_t)(BP + 6), call_far_function(unit_stack_at, 0));
        while (frame_int(0) >= 0) {
            uint8_t type = data_byte((uint16_t)(UNITS + frame_int(0) * UNIT_SIZE + UNIT_TYPE));
            if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_COMBAT)) > 1)
                SET(ARMED_UNITS, L(ARMED_UNITS) + 1);
            AX = frame_arg(0);
            WW(SS, (uint16_t)(BP + 6), call_far_function(unit_next_on_tile, 0));
        }
        WW(SS, (uint16_t)(BP + 6), local_word(SAVED));
        SET(REGION, call_far_function(map_land_region, 2, data_byte(selected_colony()), data_byte((uint16_t)(selected_colony() + 1))));
    }
    SET(BEST_SCORE, 0);
    SET(BEST_PRODUCTION, 0);
    SET(BEST_CARGO, -1);
    SET(OLD_JOB, call_far_function(selected_colony_colonist_job, 1, frame_arg(0)));
    call_far_function(selected_colony_set_colonist_job, 2, frame_arg(0), JOB_TRIED);
    call_far_function(selected_colony_compute_production, 0);
    SET(FOOD_SHORT, (int16_t)data_word(DEMAND) > (int16_t)data_word(PRODUCTION));
    if (data_word(AI_COLONY_PLANNING))
        SET(FOOD_SHORT, 0);
    if (!L(HUMAN)) {
        if ((int16_t)call_far_function(selected_colony_storage_capacity, 0) < colony_word(COLONY_GOODS))
            SET(FOOD_SHORT, 0);
        if ((int16_t)(data_word(DEMAND_BEYOND_PRODUCTION) << 4) < colony_word(COLONY_GOODS))
            SET(FOOD_SHORT, 0);
    }
    if (!L(FOOD_SHORT) && ASKED < 0 && L(HUMAN) &&
        !call_far_function(selected_colony_count_job, 1, JOB_CARPENTER) &&
        colony_signed_byte(COLONY_POPULATION) >= 3 && colony_signed_byte(COLONY_PRODUCING) >= 0) {
        /* (a colony of the player's of three or more building something without one: a carpenter) */
        call_far_function(selected_colony_set_colonist_job, 2, frame_arg(0), JOB_CARPENTER);
        SET(NOT_PLACED, 0);
        goto done;
    }
    set_data_byte(COLONY_TRIAL_PLACEMENT, 1);
    SET(TILES, data_byte((uint16_t)(TOWN_HALL_TILE_COUNTS + call_far_function(selected_colony_town_hall_level, 0))));
    for (SET(TILE, 0); L(TILE) < L(TILES); SET(TILE, L(TILE) + 1)) {
        SET(DY2, (int8_t)data_byte((uint16_t)(COLONY_TILE_DY + L(TILE))) + 2);
        SET(DX2, (int8_t)data_byte((uint16_t)(COLONY_TILE_DX + L(TILE))) + 2);
        uint16_t square = (uint16_t)(L(DX2) * 5 + L(DY2));
        if (data_byte((uint16_t)(SELECTED_COLONY_TILE_REACH + square)))
            continue;
        if (L(HUMAN) && (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + square)) >= 0)
            continue;
        if (colony_signed_byte((uint16_t)(COLONY_TILE_WORKERS + L(TILE))) >= 0)
            continue;
        call_far_function(selected_colony_set_tile_worker, 3, local_word(DX2), local_word(DY2), (uint8_t)frame_arg(0));
        for (SET(JOB, 0); L(JOB) < 9; SET(JOB, L(JOB) + 1)) {
            if (ASKED >= 0 && L(JOB) != ASKED)
                continue;
            call_far_function(selected_colony_set_colonist_job, 2, frame_arg(0), local_word(JOB));
            SET(PRODUCTION_HERE, call_far_function(selected_colony_tile_production, 4, local_word(DX2), local_word(DY2), local_address(CARGO), 0));
            SET(SCORE, L(PRODUCTION_HERE));
            if (ASKED < 0) {
                int16_t room = (int16_t)(L(CAPACITY) - colony_word((uint16_t)(COLONY_GOODS + 2 * L(CARGO))));
                if (room < 1)
                    room = 1;
                SET(ROOM, room);
                SET(SCORE, room > L(PRODUCTION_HERE) ? L(PRODUCTION_HERE) : room);
            }
            SET(SCORE, L(SCORE) << 3);
            if (L(SCORE)) {
                /* (a little more for the tiles nearer the colony) */
                SET(DX_MINUS_2, L(DX2) - 2);
                SET(DISTANCE_X, L(DX_MINUS_2) > 0 ? L(DX_MINUS_2) : -(L(DX2) - 2));
                SET(DY_MINUS_2, L(DY2) - 2);
                int16_t distance_y = L(DY_MINUS_2) > 0 ? L(DY_MINUS_2) : -(L(DY2) - 2);
                SET(SCORE, L(SCORE) + (7 - distance_y) - L(DISTANCE_X));
            }
            if (ASKED < 0 && L(OLD_JOB) == L(JOB) && L(HUMAN))
                SET(SCORE, L(SCORE) << 1);
            if (ASKED >= 0)
                goto compare;
            if (L(FOOD_SHORT)) {
                if (L(JOB) == JOB_FARMER || L(JOB) == JOB_FISHERMAN) {
                    if (L(JOB) == JOB_FISHERMAN && L(SCORE))
                        SET(SCORE, L(SCORE) + 8);
                    SET(SCORE, L(SCORE) << 5);
                    if (L(SCORE)) {
                        SET(TERRAIN, call_far_function(map_terrain_type, 2,
                                                       (uint16_t)(data_byte(selected_colony()) + L(DX2) - 2),
                                                       (uint16_t)(data_byte((uint16_t)(selected_colony() + 1)) + L(DY2) - 2)));
                        SET(TERRAIN_YIELD, data_byte((uint16_t)(TERRAIN_TYPES + L(TERRAIN) * TERRAIN_TYPE_SIZE +
                                                                TERRAIN_TYPE_BEST_YIELD)));
                        if (L(TERRAIN) >= FIRST_FOREST && L(TERRAIN) < LAST_FOREST &&
                            colony_word((uint16_t)(COLONY_GOODS + 2 * LUMBER)) <= 10 &&
                            data_word((uint16_t)(PRODUCTION + 2 * LUMBER)) == 0)
                            SET(TERRAIN_YIELD, L(TERRAIN_YIELD) + 0x18);
                        int16_t score = (int16_t)(L(SCORE) - L(TERRAIN_YIELD));
                        SET(SCORE, score < 1 ? 1 : score);
                    }
                }
                if ((int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + L(DX2) * 5 + L(DY2))) >= 0)
                    SET(SCORE, L(SCORE) >> 1);
                goto compare;
            }
            if (L(JOB) == JOB_FISHERMAN || L(JOB) == JOB_FARMER) {
                int8_t population = colony_signed_byte(COLONY_POPULATION);
                SET(WEIGHT, population < (int8_t)(uint8_t)(L(TILES) << 1) && data_word(AI_COLONY_PLANNING) ? 4 : 0);
                if (L(HUMAN) || ASKED >= 0)
                    SET(WEIGHT, L(WEIGHT) < 1 ? 1 : L(WEIGHT));
            } else {
                SET(WEIGHT, data_byte((uint16_t)(AI_CARGO_VALUES + L(NATION) * 16 + L(CARGO))));
                if (!L(HUMAN) && L(CARGO) == ORE && colony_signed_byte(COLONY_POPULATION) >= 8 &&
                    (int16_t)data_word(TURN) >= 0x50) {
                    SET(WEIGHT, L(WEIGHT) + 2);
                    if (data_byte((uint16_t)(NATION_RANKS + L(NATION))) >=
                        data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION)))) {
                        /* (a nation not ahead of the player arms: ore for the tools and the muskets) */
                        SET(WEIGHT, L(WEIGHT) + (int16_t)call_far_function(selected_colony_building_level, 1, 0x28));
                        SET(WEIGHT, L(WEIGHT) + 2 * (int16_t)call_far_function(selected_colony_building_level, 1, 3));
                    }
                }
            }
            SET(WEIGHT_EXTRA, L(WEIGHT) + 1);
            if (ASKED < 0) {
                uint16_t cargo = (uint16_t)(2 * L(CARGO));
                if (data_word((uint16_t)(DEMAND_BEYOND_PRODUCTION + cargo)) ||
                    data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo))) {
                    SET(WEIGHT_EXTRA, L(WEIGHT_EXTRA) + 1);
                    if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + cargo)))
                        SET(SCORE, L(SCORE) << 1);
                } else if (L(JOB) == JOB_LUMBERJACK &&
                           (uint16_t)(colony_word((uint16_t)(COLONY_GOODS + 2 * LUMBER)) +
                                      data_word((uint16_t)(PRODUCTION + 2 * LUMBER))) >= 2) {
                    SET(WEIGHT_EXTRA, L(WEIGHT_EXTRA) - 1);
                }
                SET(WEIGHT_EXTRA, L(WEIGHT_EXTRA) +
                                      (int16_t)call_far_function(job_building_kind, 1,
                                                                 (uint16_t)(int8_t)data_byte((uint16_t)(JOB_CARGOS + L(JOB)))));
                SET(CLAIM, (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + L(DX2) * 5 + L(DY2))));
                if (L(CLAIM) >= 0) {
                    /* (land the natives claim: less the more alarmed and the stronger they are) */
                    SET(NATIVE_PENALTY, 4 - (int16_t)call_far_function(tribe_alarm, 2, local_word(CLAIM), local_word(NATION)));
                    if (data_byte((uint16_t)(NATION_REGION_STRENGTH + L(NATION) * 16 + L(REGION))) <
                        data_byte((uint16_t)(NATION_REGION_STRENGTH + (4 + L(CLAIM)) * 16 + L(REGION))))
                        SET(NATIVE_PENALTY, L(NATIVE_PENALTY) << 1);
                    if (data_byte((uint16_t)(NATION_STRENGTH + L(NATION))) <
                        data_byte((uint16_t)(NATION_STRENGTH + 4 + L(CLAIM))))
                        SET(NATIVE_PENALTY, (int16_t)(L(NATIVE_PENALTY) * 3) >> 1);
                    int16_t penalty = (int16_t)(L(NATIVE_PENALTY) - L(ARMED_UNITS));
                    SET(NATIVE_PENALTY, penalty < 0 ? 0 : penalty);
                    SET(WEIGHT_EXTRA, L(WEIGHT_EXTRA) - L(NATIVE_PENALTY));
                }
            }
            SET(WEIGHT_EXTRA, L(WEIGHT_EXTRA) < 0 ? 0 : L(WEIGHT_EXTRA));
            SET(SCORE, (int16_t)(uint16_t)((L(WEIGHT_EXTRA) + L(WEIGHT)) * L(SCORE)));
            if (ASKED < 0 && L(CARGO) != LUMBER && L(TERRAIN) >= FIRST_FOREST && L(TERRAIN) < LAST_FOREST &&
                colony_word((uint16_t)(COLONY_GOODS + 2 * LUMBER)) <= 10 && data_word((uint16_t)(PRODUCTION + 2 * LUMBER)) == 0)
                SET(SCORE, L(SCORE) - 10);
        compare:
            if (L(BEST_SCORE) < L(SCORE)) {
                SET(BEST_SCORE, L(SCORE));
                SET(BEST_CARGO, L(CARGO));
                SET(BEST_PRODUCTION, L(PRODUCTION_HERE));
                SET(BEST_DX, L(DX2));
                SET(BEST_DY, L(DY2));
            }
        }
        call_far_function(selected_colony_set_tile_worker, 3, local_word(DX2), local_word(DY2), 0xffff);
    }
    set_data_byte(COLONY_TRIAL_PLACEMENT, 0);
    if (L(BEST_CARGO) >= 0)
        SET(NOT_PLACED, 0);
    if (L(BEST_CARGO) >= 0 && ASKED > -2) {
        call_far_function(selected_colony_set_tile_worker, 3, local_word(BEST_DX), local_word(BEST_DY), (uint8_t)frame_arg(0));
        call_far_function(selected_colony_set_colonist_job, 2, frame_arg(0), local_word(BEST_CARGO));
    } else {
        call_far_function(selected_colony_set_colonist_job, 2, frame_arg(0), local_word(OLD_JOB));
        SET(BEST_PRODUCTION, 0);
    }
done:
    set_data_word(BEST_TILE_PRODUCTION, local_word(BEST_PRODUCTION));
    set_data_word(BEST_TILE_SCORE, local_word(BEST_SCORE));
    SET(CARGO, L(BEST_CARGO));
    uint16_t result = local_word(NOT_PLACED);
    SI = POP();
    frame_leave();
    result_word(result);
#undef COLONIST
#undef ASKED
}
