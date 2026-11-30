/* The strength of a unit in combat (segment 057e): its type's attack or defence in eighths, with
 * the veterans', the privateers' (Francis Drake) and the ships' (their cargo) modifiers; the
 * defence with the village's, the colony's fortifications or the terrain's bonus and fortifying.
 * The modifiers are noted for the combat analysis (COMBAT_ATTACK_FLAGS, COMBAT_DEFENCE_FLAGS). */
#include "frame.h"
#include "combat.h"

enum {
    COMBAT_BASE_STRENGTH = 0x8d06,      /* words: the attack's and the defence's type strength */
    UNIT_ORDER_FORTIFIED = 6,           /* UNIT_ORDERS */
    FATHER_FRANCIS_DRAKE = 0xd,
};

/* The colony's stockade, fort and fortress (0 to 3). */
LIFTED_FAR(selected_colony_fortification_level) /* int (void) */
{
    int16_t level = 0;
    for (int16_t building = STOCKADE; building <= FORTRESS; building++)
        if (call_far_function(current_colony_has_building, 1, U16(building)))
            level++;
    result_word(U16(level));
}

/* A unit's strength attacking (or defending), in eighths. */
LIFTED_FAR(unit_combat_strength) /* int (int unit, int attacking) */
{
    int16_t unit = (int16_t)arg_far(0);
    int attacking = arg_far(1) != 0;
    uint16_t side = (uint16_t)(2 * !attacking);
    uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    set_data_word((uint16_t)(COMBAT_ATTACK_FLAGS + side), (uint16_t)(data_word((uint16_t)(COMBAT_ATTACK_FLAGS + side)) | attacking));
    int16_t strength = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE +
                                            (attacking ? UNIT_TYPE_ATTACK : UNIT_TYPE_COMBAT)));
    if (type == ARTILLERY && (data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED))
        strength = (int16_t)(strength - 2);
    set_data_word((uint16_t)(COMBAT_BASE_STRENGTH + side), U16(strength));
    int16_t eighths = (int16_t)(strength << 3);
    if ((type == SOLDIER || type == DRAGOON) && data_byte((uint16_t)(record + UNIT_SPECIALTY)) == VETERAN_SOLDIER) {
        eighths = (int16_t)(eighths + ((int16_t)(strength << 3) >> 1));
        set_data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + side), (uint8_t)(data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + side)) | 2));
    }
    if (type == PRIVATEER && call_far_function(nation_has_founding_father, 2, data_byte((uint16_t)(record + UNIT_NATION)) & 0xf,
                                               FATHER_FRANCIS_DRAKE)) {
        eighths = (int16_t)(eighths + (eighths >> 1));
        set_data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + 1 + side),
                      (uint8_t)(data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + 1 + side)) | 0x40));
    }
    if (type >= CARAVEL && type <= MAN_O_WAR) {
        uint8_t holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
        eighths = (int16_t)(eighths - holds);
        if (holds)
            set_data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + side), (uint8_t)(data_byte((uint16_t)(COMBAT_ATTACK_FLAGS + side)) | 4));
    }
    result_word(U16(eighths));
}

static void defence_flag(uint16_t at, uint8_t bit) { set_data_byte(at, (uint8_t)(data_byte(at) | bit)); }

static uint8_t terrain_defence(int16_t terrain)
{
    return data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + TERRAIN_TYPE_DEFENCE));
}

/* A unit's defence against the attacker, in quarters of its strength: in a native village 50%
 * (100% for the cities of the advanced tribes, doubled for a capital); in a colony 50% per level
 * of fortification above none (100% with none); else the terrain's bonus: the defender's when it
 * is native or when a European attacks (except a human player after the declaration); otherwise
 * (a native attacker, or a human player's after the declaration) the attacker's, unless the
 * defender is fortified (a native's attack) or the fight is on or from a colony's tile (a human
 * player's: then the defender's again). Fortified (not ships): 50% more, up to 125%. */
LIFTED_FAR(unit_defence_strength) /* int (int unit, int attacker) */
{
    int16_t unit = (int16_t)arg_far(0), attacker = (int16_t)arg_far(1);
    uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    int16_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
    int16_t attacker_nation = data_byte((uint16_t)(UNITS + attacker * UNIT_SIZE + UNIT_NATION)) & 0xf;
    int16_t strength = (int16_t)CALLF(unit_combat_strength, U16(unit), 0);
    int16_t bonus = 0;
    set_data_word(COMBAT_ATTACK_BONUS, 0);
    if ((int16_t)CALLF(map_village_nation, U16(x), U16(y)) >= 0) {
        bonus = 2;
        int16_t village = (int16_t)CALLF(village_at, U16(x), U16(y));
        set_data_word(COMBAT_ANALYSIS_X, U16(village));     /* (the village, for the analysis) */
        uint16_t tribe = (uint16_t)(data_byte((uint16_t)(VILLAGES + village * VILLAGE_SIZE + VILLAGE_NATION)) - 4);
        if (data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_LEVEL)) >= 2) {
            bonus = 4;
            defence_flag(COMBAT_DEFENCE_FLAGS, 0x10);
        }
        if (data_byte((uint16_t)(VILLAGES + village * VILLAGE_SIZE + VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL) {
            bonus = (int16_t)(bonus << 1);
            defence_flag(COMBAT_DEFENCE_FLAGS, 0x20);
        }
        defence_flag(COMBAT_DEFENCE_FLAGS, 8);
    } else if ((int16_t)CALLF(map_colony_nation, U16(x), U16(y)) >= 0) {
        int16_t colony = (int16_t)CALLF(colony_at, U16(x), U16(y));
        set_data_word(COMBAT_ANALYSIS_Y, U16(colony));      /* (the colony, for the analysis) */
        CALLF(colony_select, U16(colony));
        bonus = (int16_t)(bonus + ((int16_t)CALLF0(selected_colony_fortification_level) + 1) * 2);
        defence_flag(COMBAT_DEFENCE_FLAGS, 0x40);
    } else {
        int16_t terrain = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
        int human_attacker = attacker_nation < 4 &&
                             data_byte((uint16_t)(PLAYERS + attacker_nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
        int terrain_to_defender = (data_byte((uint16_t)(record + UNIT_NATION)) & 0xf) >= 4 ||
                                  (attacker_nation < 4 && !((data_byte(HEADER_FLAGS) & 1) && human_attacker));
        if (terrain_to_defender) {
            bonus = (int16_t)(bonus + terrain_defence(terrain));
            defence_flag(COMBAT_DEFENCE_FLAGS, 0x80);
        } else {
            int to_attacker = 1;
            if (human_attacker) {
                uint16_t attacker_record = (uint16_t)(UNITS + attacker * UNIT_SIZE);
                if ((int16_t)CALLF(map_colony_nation, U16(x), U16(y)) >= 0 ||
                    (int16_t)CALLF(map_colony_nation, data_byte((uint16_t)(attacker_record + UNIT_X)),
                                   data_byte((uint16_t)(attacker_record + UNIT_Y))) >= 0) {
                    to_attacker = 0;
                    bonus = (int16_t)(bonus + terrain_defence(terrain));
                    defence_flag(COMBAT_DEFENCE_FLAGS, 0x80);
                }
            } else if (data_byte((uint16_t)(record + UNIT_ORDERS)) == UNIT_ORDER_FORTIFIED) {
                to_attacker = 0;
            }
            if (to_attacker) {
                set_data_word(COMBAT_ATTACK_BONUS, terrain_defence(terrain));
                defence_flag(COMBAT_ATTACK_FLAGS, 0x80);
            }
        }
    }
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    if (data_byte((uint16_t)(record + UNIT_ORDERS)) == UNIT_ORDER_FORTIFIED && !(type >= CARAVEL && type <= MAN_O_WAR) &&
        bonus < 5) {
        bonus = (int16_t)(bonus + 2);
        defence_flag((uint16_t)(COMBAT_DEFENCE_FLAGS + 1), 0x20);
    }
    result_word(U16((int16_t)(uint16_t)((bonus + 4) * strength) >> 2));
}
