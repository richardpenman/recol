/* Combat (overlay 16): unit_attack, a unit attacks a tile: the odds (the strengths and their
 * modifiers), the battle shown, the loser's fate (combat_losses.c) and the winner's promotion
 * (combat_rewards.c); colonies captured or burned, villages destroyed for their treasure and
 * converts, the natives' raids on colonies. */
#include "combat.h"

/* What is on the tile: a bit per nation with units, a colony or a village there; `weak_village`:
 * a village whose last townsperson a victory would burn. (For the checks: which calls wait.) */
static uint16_t tile_nations(int16_t x, int16_t y, int *weak_village)
{
    uint16_t nations = 0;
    *weak_village = 0;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
        if (unit_byte(unit, UNIT_X) == (uint8_t)x && unit_byte(unit, UNIT_Y) == (uint8_t)y)
            nations |= (uint16_t)(1u << unit_nation_of(unit));
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = colony_record(colony);
        if (data_byte((uint16_t)(record + COLONY_X)) == (uint8_t)x && data_byte((uint16_t)(record + COLONY_Y)) == (uint8_t)y)
            nations |= (uint16_t)(1u << (data_byte((uint16_t)(record + COLONY_NATION)) & 15));
    }
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
        if (data_byte((uint16_t)(record + VILLAGE_X)) == (uint8_t)x && data_byte((uint16_t)(record + VILLAGE_Y)) == (uint8_t)y) {
            nations |= (uint16_t)(1u << (data_byte((uint16_t)(record + VILLAGE_NATION)) & 15));
            if (data_byte((uint16_t)(record + VILLAGE_POPULATION)) <= 1)
                *weak_village = 1;
        }
    }
    return nations;
}

/* The attacks the checks see: the odds asked for (no attack), and the attacks no human player
 * sees or is told of: not shown, between computer players and away from a human player's units,
 * not the natives' attacks on Europeans (they raid and report), not where a village may burn. */
static int attack_waits_for_nothing(void)
{
    if (!arg_far(4))
        return 1;
    int16_t nation = (int16_t)unit_nation_of((int16_t)arg_far(0));
    if (arg_far(3) || is_human_european(nation))
        return 0;
    if (nation == (int16_t)data_word(PLAYER_NATION) && (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE))
        return 0;
    int weak_village;
    uint16_t nations = tile_nations((int16_t)arg_far(1), (int16_t)arg_far(2), &weak_village);
    if (!nations)
        return 0;
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if ((nations & (1u << other)) && (is_human_european(other) || nation >= EUROPEAN_NATION_COUNT))
            return 0;
    if (nation < EUROPEAN_NATION_COUNT && weak_village)
        return 0;
    return 1;
}

static uint16_t last_result;    /* the last call's AX: the attack's result in some cases */

static void draw_area(int16_t x, int16_t y, int16_t width, int16_t height, uint16_t show)
{
    last_result = CALLF(map_view_draw_area, U16(x), U16(y), U16(width), U16(height), show);
}

static void show_screen(void) { last_result = CALLF(screen_show_bytes, 8); }

/* The unit at the end of the lifted stack (the attacker, or what it became). */
static int16_t lifted_unit(void)
{
    AX = U16(stack_at(ASIDE_LIFTED, ASIDE_LIFTED));
    return (int16_t)CALLF0(unit_last_on_tile);
}

static uint8_t type_byte(int16_t type, uint16_t field) { return unit_type_byte((uint8_t)type, field); }
static uint16_t tribe_field(int16_t nation, uint16_t field)
{
    return (uint16_t)(TRIBES + (nation - EUROPEAN_NATION_COUNT) * TRIBE_SIZE + field);
}
static int16_t colony_people(uint16_t record) { return (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION)); }

/* The attacker attacks x, y (`show`: the battle is animated and told; `real`: without it only the
 * odds are worked out: 8 x attack / (defence + 1)). With fewer than 3 movement points left the
 * attack is weaker (a human player is asked; a computer player does not attack). A tile without a
 * defender is an error: its units, colony and village are removed. */
LIFTED_FAR_CHECKED_WHEN(unit_attack, attack_waits_for_nothing())
/* int (int unit, int x, int y, int show, int real) */
{
    int16_t x = (int16_t)arg_far(1), y = (int16_t)arg_far(2);
    uint16_t show = arg_far(3), real = arg_far(4);
    uint16_t attacker_argument = (uint16_t)(SP + 4); /* (the unit argument's place: changed in place) */
    uint16_t saved = frame_open(0xe4);
    uint16_t text = frame_local(saved, 0x5e);
    int16_t colony = -1, village = -1, mission = -1;
    int16_t captured = 0, destroyed = 0, gun_defender = 0, fatigue = 0, mounted = 0, armed = 0;
    int16_t raider_won = 0, converted = 0, forced = 0, colonist = 0, specialty = 0, capital = 0;
    int16_t rx = 0, ry = 0, rw = 0, rh = 0, treasure = 0;
    int16_t code;
    int16_t attacker = (int16_t)RW(SS, attacker_argument);
    int16_t attacker_type = unit_type_of(attacker);
    int16_t moves = (int16_t)((CALLF(unit_movement_points, U16(attacker)) & 0xff) - unit_byte(attacker, UNIT_MOVES_USED));
    if (real)
        set_unit_byte(attacker, UNIT_MOVES_USED, (uint8_t)(unit_byte(attacker, UNIT_MOVES_USED) + 3));
    int16_t nation = (int16_t)unit_nation_of(attacker);
    int16_t home = (int8_t)unit_byte(attacker, UNIT_HOME_VILLAGE);
    int attacker_ship = unit_is_ship(attacker);
    /* (the attacker's nation is passed for the attacker, as the original does) */
    int16_t stack = stack_at(x, y);
    int16_t defender = (int16_t)CALLF(unit_stack_choose_defender, U16(stack), U16(nation));
    set_data_word(COMBAT_ATTACK_FLAGS, 0);
    set_data_word(COMBAT_ATTACK_FLAGS_2, 0);
    set_data_word(COMBAT_DEFENCE_FLAGS, 0);
    set_data_word(COMBAT_DEFENCE_FLAGS_2, 0);
    if (moves < 3) {
        fatigue = moves;
        if (real) {
            if (!is_human_european(nation))
                goto done;
            set_message_number(0, moves);
            if (show_advisor(COMBAT_HALF_SECTION, ADVISOR_MILITARY) != 1)
                goto done;
        }
        if (moves == 2)
            or_byte(COMBAT_ATTACK_FLAGS + 1, 1);
        if (moves == 1)
            or_byte(COMBAT_ATTACK_FLAGS_2, 8);
    }
    if (real)
        CALLF(unit_use_up_moves, U16(attacker));
    int16_t settlement = (int16_t)CALLF(map_settlement_nation, U16(x), U16(y));
    colony = (int16_t)CALLF(colony_at, U16(x), U16(y));
    if (defender < 0) {
        /* the colonists of a colony take up arms, a village's braves defend it */
        gun_defender = 1;
        int16_t gun;
        if (settlement < 0) {
            code = 1;
            goto bad_defence;
        }
        if (colony >= 0) {
            CALLF(colony_select, U16(colony));
            colonist = random_number(0, (int16_t)(colony_people(selected_colony()) - 1));
            specialty = (int16_t)CALLF(selected_colony_colonist_specialty, U16(colonist));
            int16_t strength = type_byte(COLONIST, UNIT_TYPE_COMBAT);
            or_byte(COMBAT_DEFENCE_FLAGS + 1, 2);
            AX = U16(specialty);
            int16_t icon = (int16_t)CALLF0(specialty_icon);
            if (has_father(settlement, PAUL_REVERE) &&
                (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + MUSKETS * 2)) >= 50) {
                icon = 0x4b;
                strength++;
                or_byte(COMBAT_DEFENCE_FLAGS + 1, 4);
            }
            gun = (int16_t)CALLF(colony_gun_unit_create, U16(icon), U16(x), U16(y), U16(settlement), U16(strength));
            set_unit_byte(gun, UNIT_SPECIALTY, (uint8_t)specialty);
        } else {
            village = (int16_t)CALLF(village_at, U16(x), U16(y));
            if (village < 0) {
                code = 2;
                goto bad_defence;
            }
            CALLF(village_select, U16(village));
            int16_t type = BRAVE;
            if (data_byte((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_MUSKETS)))
                type = ARMED_BRAVE;
            if ((int16_t)data_word((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_HORSE_COUNT)) >= 25)
                type = (int16_t)(type + 2);
            mission = (int8_t)data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + COMBAT_VILLAGE_MISSION));
            int16_t strength = type_byte(type, UNIT_TYPE_COMBAT);
            gun = (int16_t)CALLF(colony_gun_unit_create, type_byte(type, UNIT_TYPE_ICON), U16(x), U16(y), U16(settlement),
                                 U16(strength));
            /* (the stand-in's type is given the brave's name) */
            set_data_word((uint16_t)(UNIT_TYPES + unit_type_of(gun) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME),
                          unit_type_name((uint8_t)type));
        }
        defender = gun;
        if (defender < 0) {
            code = 3;
            goto bad_defence;
        }
    }
    int16_t defender_nation = (int16_t)unit_nation_of(defender);
    int16_t defender_type = unit_type_of(defender);
    int16_t defence = (int16_t)CALLF(unit_defence_strength, U16(defender), U16(attacker));
    int defender_ship = unit_is_ship(defender);
    int16_t attack = (int16_t)CALLF(unit_combat_strength, U16(attacker), 1);
    attack = (int16_t)((int16_t)((data_word(COMBAT_ATTACK_BONUS) + 4) * attack) >> 2);
    attack = (int16_t)((int16_t)(attack * 3) >> 1);
    if (is_human_european(nation))
        attack = (int16_t)(attack + 4 - data_byte(DIFFICULTY));
    if (is_human_european(defender_nation))
        defence = (int16_t)(defence + 4 - data_byte(DIFFICULTY));
    if (fatigue)
        attack = (int16_t)((int16_t)(attack * fatigue) / 3);
    if (!attacker_ship && !defender_ship && type_byte(attacker_type, UNIT_TYPE_ATTACK) > 1 &&
        type_byte(defender_type, UNIT_TYPE_COMBAT) < 2)
        defence = (int16_t)(defence >> 1);
    if (settlement < 0) {
        /* artillery in the open, unless a European unit fortified */
        if (attacker_type == ARTILLERY &&
            !((unit_byte(defender, UNIT_ORDERS) == ORDERS_FORTIFY || unit_byte(defender, UNIT_ORDERS) == ORDERS_FORTIFIED) &&
              defender_nation < EUROPEAN_NATION_COUNT)) {
            attack = (int16_t)(attack >> 2);
            or_byte(COMBAT_ATTACK_FLAGS + 1, 8);
        }
        if (defender_type == ARTILLERY &&
            !((unit_byte(defender, UNIT_ORDERS) == ORDERS_FORTIFY || unit_byte(defender, UNIT_ORDERS) == ORDERS_FORTIFIED) &&
              defender_nation < EUROPEAN_NATION_COUNT)) {
            or_byte(COMBAT_DEFENCE_FLAGS + 1, 8);
            defence = (int16_t)(defence >> 2);
        }
    } else if (defender_type == ARTILLERY && nation >= EUROPEAN_NATION_COUNT) {
        or_byte(COMBAT_DEFENCE_FLAGS_2, 1);
        defence = (int16_t)(defence << 1);
    }
    if (nation == 2 && defender_nation >= EUROPEAN_NATION_COUNT && settlement >= 0) {
        attack = (int16_t)(attack + (attack >> 1));
        or_byte(COMBAT_ATTACK_FLAGS + 1, 0x10);
    }
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && nation < EUROPEAN_NATION_COUNT) {
        int16_t tory = (int16_t)data_word(TORY_NATION);
        if (colony >= 0) {
            if (nation == tory || (data_byte(HEADER_FLAGS) & HEADER_FLAG_INTERVENTION)) {
                or_byte(COMBAT_ATTACK_FLAGS + 1, 0x80);
                attack = (int16_t)(attack + (attack >> 1));
            }
            CALLF(colony_select, U16(colony));
            int16_t liberty = (int16_t)CALLF0(selected_colony_liberty_percent);
            uint16_t flag;
            if (nation == tory) {
                flag = 2;
                liberty = (int16_t)(100 - liberty);
            } else
                flag = 4;
            if (liberty) {
                set_data_word(COMBAT_ATTACK_FLAGS_2, (uint16_t)(data_word(COMBAT_ATTACK_FLAGS_2) | flag));
                attack = (int16_t)(attack + (int16_t)(liberty * attack) / 100);
            }
        } else if (nation == tory && !CALLF(map_is_water, U16(x), U16(y)))
            attack = (int16_t)(attack + (int16_t)(data_byte(DIFFICULTY) * attack) / 20);
        if (nation == tory)
            CALLF(map_colony_nation, U16(x), U16(y));
    }
    if (!real) {
        if (gun_defender)
            CALLF0(colony_gun_unit_delete);
        result_word(U16((int16_t)(attack << 3) / (int16_t)(defence + 1)));
        SP = saved;
        return;
    }
    if (data_byte(DIFFICULTY) <= 1 &&
        (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) || colony < 0 || is_ship_type((uint8_t)attacker_type))) {
        /* the easy levels spare a human player's colonies early on */
        if (is_human_european(defender_nation) && (int16_t)data_word(TURN) < 80 && colony >= 0) {
            if (data_byte(DIFFICULTY))
                attack = (int16_t)(attack >> 1);
            else
                attack = (int16_t)(attack - (attack >> 2));
            if (gun_defender && data_byte(DIFFICULTY) == 0)
                attack = 0;
        }
        if (is_human_european(defender_nation) && (nation < EUROPEAN_NATION_COUNT || (int16_t)data_word(TURN) < 80))
            attack = (int16_t)(attack >> 1);
    }
    if (data_byte(DIFFICULTY) == 0 && is_human_european(nation))
        attack = (int16_t)(attack << 1);
    if (colony >= 0) {
        if (nation >= EUROPEAN_NATION_COUNT && data_byte((uint16_t)(NATION_COLONY_COUNTS + defender_nation)) == 1)
            attack = 0;
        if (is_human_european(defender_nation) &&
            (data_byte((uint16_t)(NATION_POPULATION + defender_nation)) >> 1) <= colony_people(colony_record(colony)))
            defence = (int16_t)(defence + (4 - data_byte(DIFFICULTY)) * 4);
    }
    int16_t from_x = unit_byte(attacker, UNIT_X), from_y = unit_byte(attacker, UNIT_Y);
    CALLF(unit_lift_from_map, U16(attacker));
    CALLF(unit_bring_to_front, U16(attacker));
    int16_t roll = random_number(1, (int16_t)(defence + attack));
    int16_t won = roll <= attack;
    if (nation >= EUROPEAN_NATION_COUNT && is_human_european(defender_nation) && attacker_type == BRAVE && defender_type == ARTILLERY) {
        won = 0;
        forced = 1;
    }
    if (show) {
        int16_t first = 0;
        if (nation >= EUROPEAN_NATION_COUNT && is_human_european(defender_nation)) {
            sound_effect(U16(attacker_type + 0x3b));
            first = (int16_t)CALLF(first_event_seen, 0xd);
            CALLF(first_event_show, 0xd);
        }
        if ((data_byte(HEADER_FLAGS_HIGH) & COMBAT_HEADER_ANALYSIS) &&
            (is_human_european(nation) || is_human_european(defender_nation) || data_word(REVEAL_MAP))) {
            CALLF(map_view_redraw_tile, U16(x), U16(y));
            call_far_function(combat_show_analysis, 13, U16(attacker), U16(defender), U16(from_x), U16(from_y), U16(x),
                              U16(y), U16(nation), U16(defender_nation), data_word(COMBAT_ANALYSIS_Y),
                              data_word(COMBAT_ANALYSIS_X), U16(attack), U16(defence), U16(roll));
            first = 0;
        }
        if (!first) {
            uint16_t effect;
            if (attacker_ship || attacker_type == ARTILLERY || defender_type == ARTILLERY)
                effect = 0x42;
            else if (attacker_type == DRAGOON || attacker_type == SCOUT || attacker_type == CAVALRY ||
                     attacker_type == CONTINENTAL_CAVALRY)
                effect = 0x4c;
            else if (type_byte(attacker_type, UNIT_TYPE_ATTACK) > 1 || type_byte(defender_type, UNIT_TYPE_ATTACK) > 1)
                effect = 0x41;
            else
                effect = 0x40;
            sound_effect(effect);
        }
        uint16_t animation = 0xc0;
        if ((int16_t)CALLF(map_settlement_nation, U16(x), U16(y)) < 0 || won)
            animation |= 0x10;
        if ((uint8_t)unit_nation_of(attacker) != data_byte(VIEWING_NATION))
            animation |= 0x20;
        CALLF(unit_animate_move, U16(attacker), animation, U16(defender), U16(from_x), U16(from_y), U16(x), U16(y));
    }
    if (attacker_ship && defender_ship && type_byte(defender_type, UNIT_TYPE_ATTACK) < type_byte(attacker_type, UNIT_TYPE_ATTACK)) {
        /* the weaker ship may evade */
        int16_t attacker_evasion = (int16_t)CALLF(unit_ship_evasion, U16(attacker));
        int16_t defender_evasion = (int16_t)CALLF(unit_ship_evasion, U16(defender));
        if (random_number(1, (int16_t)(defender_evasion + attacker_evasion)) <= defender_evasion) {
            CALLF(unit_stack_move_to, U16(attacker), U16(from_x), U16(from_y));
            if (!show)
                goto done;
            draw_area(from_x, from_y, 1, 1, 1);
            set_table_string(0, adjective(defender_nation));
            set_table_string(1, unit_type_name((uint8_t)defender_type));
            set_table_string(2, adjective(nation));
            set_table_string(3, unit_type_name((uint8_t)attacker_type));
            show_advisor(COMBAT_EVASIVE_SECTION, ADVISOR_NONE);
            goto done;
        }
    }
    if (gun_defender)
        CALLF0(colony_gun_unit_delete);
    if (won) {
        CALLF(unit_move_to_bottom_of_stack, U16(attacker));
        if (nation >= EUROPEAN_NATION_COUNT && colony >= 0 && (colony_people(selected_colony()) > 1 || !gun_defender)) {
            raider_won = 1;
            set_unit_byte(attacker, UNIT_STATUS, (uint8_t)(unit_byte(attacker, UNIT_STATUS) | COMBAT_UNIT_RAIDED));
        }
        if (gun_defender && colony >= 0 && nation < EUROPEAN_NATION_COUNT)
            captured = 1;
        if (!gun_defender) {
            if (show)
                sound_effect(attacker_ship || attacker_type == ARTILLERY ? 0x43 : settlement >= 0 ? 0x49 : 0x40);
            if (type_byte(attacker_type, UNIT_TYPE_ATTACK) && !is_ship_type((uint8_t)attacker_type) &&
                !is_ship_type((uint8_t)defender_type))
                CALLF(unit_lose_battle, U16(defender), U16(attacker), show, U16(x), U16(y));
            else
                CALLF(unit_stack_lose_battle, U16(defender), U16(attacker), show, U16(x), U16(y));
        } else if (colony >= 0) {
            int european = nation < EUROPEAN_NATION_COUNT;
            if (colony_people(selected_colony()) > 1 || european) {
                /* a colonist killed by the natives; the Europeans take the colony */
                if (!european)
                    CALLF(selected_colony_remove_colonist, U16(colonist));
                if (show)
                    sound_effect(captured ? 0x4b : 0x4a);
            } else {
                /* the natives burn a colony of one */
                int16_t units = stack_at(x, y);
                if (units >= 0)
                    CALLF(unit_stack_lose_battle, U16(units), U16(attacker), show, U16(x), U16(y));
                if (show)
                    sound_effect(0x4a);
                if (nation >= EUROPEAN_NATION_COUNT) {
                    CALLF(tribe_select, U16(nation - EUROPEAN_NATION_COUNT));
                    if (data_word((uint16_t)(selected_colony() + COLONY_GOODS + HORSES * 2)))
                        increment_byte((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_HORSES));
                    if (data_word((uint16_t)(selected_colony() + COLONY_GOODS + MUSKETS * 2)))
                        increment_byte((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_MUSKETS));
                }
                set_message_string(3, (uint16_t)(selected_colony() + COLONY_NAME));
                CALLF(colony_delete, U16(colony));
                destroyed = 1;
            }
        } else {
            /* a village loses a townsperson; with its last, it is destroyed (a mission of the
             * attacker's nation leaves a missionary) */
            uint16_t record = data_word(SELECTED_VILLAGE_RECORD);
            capital = data_byte((uint16_t)(record + COMBAT_VILLAGE_FLAGS)) & COMBAT_VILLAGE_CAPITAL;
            if (data_byte((uint16_t)(record + VILLAGE_POPULATION)) > 1) {
                set_data_byte((uint16_t)(record + VILLAGE_POPULATION),
                              (uint8_t)(data_byte((uint16_t)(record + VILLAGE_POPULATION)) - 1));
                if (show)
                    sound_effect(0x48);
            } else {
                if (is_human_european(nation))
                    or_byte((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_FLAGS), COMBAT_TRIBE_SIDES_WITH_KING);
                CALLF(village_delete, U16(village));
                destroyed = 1;
                if (show)
                    sound_effect(0x4a);
                if ((mission & 0xf) == nation) {
                    int16_t missionary = (int16_t)CALLF(unit_create, MISSIONARY, U16(mission & 0xf), U16(x), U16(y));
                    if (missionary >= 0 && (mission & 0x10))
                        set_unit_byte(missionary, UNIT_SPECIALTY, JESUIT_MISSIONARY);
                }
            }
        }
        attacker = lifted_unit();
        WW(SS, attacker_argument, U16(attacker));
        CALLF(unit_try_promote, U16(attacker), U16(attack), U16(defence));
        if (nation >= EUROPEAN_NATION_COUNT && defender_nation < EUROPEAN_NATION_COUNT && !gun_defender && !raider_won) {
            /* braves take the horses of dragoons and scouts, the muskets of soldiers */
            if ((defender_type == DRAGOON || defender_type == SCOUT) && (attacker_type == BRAVE || attacker_type == ARMED_BRAVE)) {
                armed = 1;
                set_unit_byte(attacker, UNIT_TYPE, (uint8_t)(unit_type_of(attacker) + 2));
                CALLF(unit_use_up_moves, U16(attacker));
                increment_byte(tribe_field(nation, COMBAT_TRIBE_HORSES));
            } else if (defender_type == SOLDIER && (attacker_type == MOUNTED_BRAVE || attacker_type == BRAVE)) {
                mounted = 1;
                set_unit_byte(attacker, UNIT_TYPE, (uint8_t)(unit_type_of(attacker) + 1));
            }
        }
        CALLF(unit_move_to_bottom_of_stack, U16(attacker));
    }
    if (won && !raider_won)
        CALLF(unit_stack_move_to, U16(attacker), U16(from_x), U16(from_y));
    else {
        if (!won) {
            CALLF(unit_try_promote, U16(defender), U16(defence), U16(attack));
            CALLF(unit_stack_lose_battle, U16(attacker), U16(defender), show, U16(from_x), U16(from_y));
        } else
            CALLF(unit_stack_delete, U16(attacker));
        if (stack_at(ASIDE_LIFTED, ASIDE_LIFTED) >= 0)
            CALLF(unit_stack_move_to, RW(SS, attacker_argument), U16(from_x), U16(from_y));
        if (won && show)
            sound_effect(attacker_ship ? 0x44 : 0x45);
    }
    if (show) {
        ry = y > from_y ? from_y : y;
        rx = x > from_x ? from_x : x;
        rw = (int16_t)(x - rx + 2);
        rh = (int16_t)(y - ry + 2);
        if (!raider_won && won)
            draw_area(from_x, from_y, 1, 1, 1);
        if (!won)
            draw_area(x, y, 1, 1, 1);
        if (destroyed)
            CALLF(map_view_redraw, 0);
        draw_area(rx, ry, rw, rh, 0);
        show_screen();
    }
    attacker = (int16_t)RW(SS, attacker_argument);
    set_table_string(0, people_name(nation));
    set_table_string(1, adjective(defender_nation));
    int16_t nearest = (int16_t)CALLF(colony_find_nearest, U16(x), U16(y), 0xffff, 0xffff);
    if (nearest >= 0) {
        if (!destroyed)
            set_message_string(3, (uint16_t)(selected_colony() + COLONY_NAME));
    } else
        set_table_string(3, data_word(COMBAT_LABEL_WILDERNESS));
    if (nation < EUROPEAN_NATION_COUNT && is_human_european(defender_nation) && !destroyed && !captured) {
        set_table_string(2, gun_defender ? CALLF(job_name, U16(specialty)) : unit_type_name((uint8_t)defender_type));
        if (won) {
            set_table_string(4, data_word(COMBAT_LABEL_DEFEAT));
            show_advisor(COMBAT_EUROPEWIN_SECTION, ADVISOR_MILITARY);
        } else {
            set_table_string(4, data_word(defender_type < 7 ? COMBAT_LABEL_DEFEAT : COMBAT_LABEL_DEFEATS));
            CALLF(music_change_mood, 4);
            show_advisor(COMBAT_EUROPELOSE_SECTION, ADVISOR_MILITARY);
        }
    }
    if (nation < EUROPEAN_NATION_COUNT && defender_nation < EUROPEAN_NATION_COUNT) {
        int take = captured && !destroyed;
        int ships = attacker_ship && defender_ship && won;
        if (destroyed) {
            set_table_string(0, people_name(nation));
            set_table_string(1, people_name(defender_nation));
            if (is_human_european(defender_nation)) {
                CALLF(music_change_mood, 1);
                CALLF(first_event_show, 0xb);
                show_advisor(COMBAT_BURNED_SECTION, ADVISOR_MILITARY);
            } else if (is_human_european(nation)) {
                CALLF(music_change_mood, 4);
                show_advisor(COMBAT_BURNED2_SECTION, ADVISOR_MILITARY);
            } else
                show_advisor(COMBAT_BURNED3_SECTION, ADVISOR_FOREIGN);
        }
        if (take || ships) {
            /* the winner moves in: the rest of the stack is beaten (a colony's units captured) */
            CALLF(unit_lift_from_map, U16(attacker));
            CALLF(unit_move_to_bottom_of_stack, U16(attacker));
            int16_t units = stack_at(x, y);
            CALLF(unit_stack_lose_battle, U16(units), U16(attacker), show, U16(x), U16(y));
            attacker = lifted_unit();
            WW(SS, attacker_argument, U16(attacker));
            if (show) {
                if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
                    CALLF(music_change_mood, 3);
                uint16_t animation = (uint8_t)unit_nation_of(attacker) != data_byte(VIEWING_NATION) ? 0xe0 : 0xc0;
                CALLF(unit_animate_move, U16(attacker), animation, 0xffff, U16(from_x), U16(from_y), U16(x), U16(y));
            }
            CALLF(unit_stack_move_to, U16(attacker), U16(x), U16(y));
            CALLF(map_set_occupant_nation, U16(x), U16(y), U16(nation));
            if (take) {
                if (is_human_european(nation))
                    CALLF(music_change_mood, 4);
                else if (is_human_european(defender_nation))
                    CALLF(music_change_mood, 1);
                if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
                    if (nation == (int16_t)data_word(TORY_NATION))
                        or_byte(HEADER_FLAGS, COMBAT_HEADER_TORY_CAPTURE);
                    if (nation == (int16_t)data_word(PLAYER_NATION) &&
                        !(data_byte(HEADER_TUTORIAL_SHOWN_3) & COMBAT_TUTORIAL_HOW_TO_WIN)) {
                        or_byte(HEADER_TUTORIAL_SHOWN_3, COMBAT_TUTORIAL_HOW_TO_WIN);
                        show_advisor(COMBAT_HOWTOWIN_SECTION, ADVISOR_MILITARY);
                    }
                }
                /* the colony changes hands with its people; a third of its liberty is lost */
                uint16_t record = selected_colony();
                uint8_t owner = data_byte((uint16_t)(record + COLONY_NATION));
                uint8_t people = data_byte((uint16_t)(record + COLONY_POPULATION));
                uint8_t taker = (uint8_t)nation;
                set_data_byte((uint16_t)(NATION_COLONY_COUNTS + owner), (uint8_t)(data_byte((uint16_t)(NATION_COLONY_COUNTS + owner)) - 1));
                set_data_byte((uint16_t)(NATION_POPULATION + owner), (uint8_t)(data_byte((uint16_t)(NATION_POPULATION + owner)) - people));
                set_data_byte((uint16_t)(record + COLONY_NATION), taker);
                set_data_byte((uint16_t)(NATION_COLONY_COUNTS + taker), (uint8_t)(data_byte((uint16_t)(NATION_COLONY_COUNTS + taker)) + 1));
                set_data_byte((uint16_t)(NATION_POPULATION + taker), (uint8_t)(data_byte((uint16_t)(NATION_POPULATION + taker)) + people));
                uint16_t liberty = (uint16_t)(record + COMBAT_COLONY_LIBERTY);
                set_data_long(liberty, (int32_t)((uint32_t)data_long(liberty) << 1) / 3);
                for (int16_t d = 0; d < 8; d++) {
                    int16_t ty = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + d)) + y);
                    int16_t tx = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + d)) + x);
                    if ((int16_t)CALLF(map_owner_nation, U16(tx), U16(ty)) < 0)
                        CALLF(map_set_occupant_nation, U16(tx), U16(ty), U16(nation));
                }
                if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && nation == (int16_t)data_word(TORY_NATION)) {
                    /* the tories' units around now belong to the colony (not unit 0) */
                    for (int16_t d = 0; d < 8; d++) {
                        int16_t ty = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + d)) + y);
                        int16_t tx = (int16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + d)) + x);
                        int16_t unit = stack_at(tx, ty);
                        if (unit < 0 || (uint8_t)unit_nation_of(unit) != (uint8_t)nation)
                            continue;
                        for (; unit > 0; unit = next_unit_on_tile(unit))
                            set_unit_byte(unit, UNIT_HOME_VILLAGE, data_byte(SELECTED_COLONY));
                    }
                }
            }
            if (show)
                draw_area(rx, ry, rw, rh, 1);
        }
        if (take && show) {
            set_table_string(0, people_name(nation));
            set_message_string(2, (uint16_t)(selected_colony() + COLONY_NAME));
            int16_t people = colony_people(selected_colony());
            for (int16_t c = 0; c < (int16_t)data_word(COLONY_COUNT); c++)
                if (data_byte((uint16_t)(colony_record(c) + COLONY_NATION)) == (uint8_t)defender_nation)
                    people = (int16_t)(people + colony_people(colony_record(c)));
            if (people < 1)
                people = 1;
            if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
                /* the loser's treasury, in proportion to the colony's people */
                uint16_t from = nation_field(defender_nation, EUROPEAN_NATION_GOLD);
                int32_t loot = data_long(from) * colony_people(selected_colony()) / people;
                set_data_long(from, data_long(from) - loot);
                uint16_t to = nation_field(nation, EUROPEAN_NATION_GOLD);
                set_data_long(to, data_long(to) + loot);
                set_message_number(0, loot);
            }
            set_data_word((uint16_t)(WAR_DECLARED_TURNS + nation * 2), 0);
            set_data_word((uint16_t)(WAR_DECLARED_TURNS + defender_nation * 2), 0);
            uint16_t relation = (uint16_t)(nation_field(nation, EUROPEAN_NATION_RELATIONS) + defender_nation);
            if (data_byte(relation) & 2)
                set_data_byte(relation, (uint8_t)(data_byte(relation) & 0xfd));
            else
                or_byte((uint16_t)(nation_field(defender_nation, EUROPEAN_NATION_RELATIONS) + nation), 2);
            if (is_human_european(defender_nation) || is_human_european(nation))
                show_advisor((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) ? COMBAT_CAPTURED3_SECTION : COMBAT_CAPTURED_SECTION,
                             ADVISOR_MILITARY);
            else
                show_advisor(COMBAT_CAPTURED2_SECTION, ADVISOR_FOREIGN);
            if (is_human_european(nation))
                CALLF(colony_screen_run, U16(colony));
        }
    }
    if (nation >= EUROPEAN_NATION_COUNT && defender_nation < EUROPEAN_NATION_COUNT) {
        CALLF(tribe_select, U16(nation - EUROPEAN_NATION_COUNT));
        if (nearest >= 0 && data_word(NEAREST_DISTANCE) == 0 && !won)
            CALLF(tribe_raid_colony, U16(nation), U16(nearest), U16(home), U16(forced), U16(attacker_type));
        else {
            int16_t change = 0;
            set_data_word(village_alarm_field(home, defender_nation), 0);
            if (gun_defender) {
                set_table_string(2, CALLF(job_name, U16(specialty)));
                if (destroyed) {
                    if (is_human_european(defender_nation)) {
                        sound_effect(0x53);
                        CALLF(music_play_track, 0x32);
                        CALLF(first_event_show, 0xb);
                    }
                    if (is_human_european(defender_nation))
                        show_advisor(COMBAT_INDIANBURNCOLONY_SECTION, ADVISOR_MILITARY);
                    else
                        show_advisor(COMBAT_INDIANBURNCOLONY2_SECTION, ADVISOR_INDIAN);
                    change = -50;
                } else {
                    if (is_human_european(defender_nation)) {
                        CALLF(music_play_track, 0x32);
                        show_advisor(COMBAT_INDIANWINCOLONY_SECTION, ADVISOR_MILITARY);
                    } else
                        show_advisor(COMBAT_INDIANWINCOLONY2_SECTION, ADVISOR_INDIAN);
                    change = (int16_t)((is_human_european(defender_nation) ? data_byte(DIFFICULTY) : 0) - 10);
                }
            } else {
                set_table_string(2, unit_type_name((uint8_t)defender_type));
                if (won) {
                    CALLF(crt_strcpy, text, COMBAT_INDIANWIN0_SECTION);
                    if (mounted)
                        WB(SS, (uint16_t)(text + 9), '1');
                    if (armed)
                        WB(SS, (uint16_t)(text + 9), '2');
                    if (mounted || armed)
                        set_table_string(4, adjective(nation));
                    if (is_human_european(defender_nation)) {
                        CALLF(music_play_track, 0x32);
                        show_advisor(text, ADVISOR_MILITARY);
                    }
                    change = (int16_t)((is_human_european(defender_nation) ? data_byte(DIFFICULTY) >> 1 : 0) - 5);
                } else {
                    set_table_string(4, data_word(defender_type < 7 ? COMBAT_LABEL_DEFEAT : COMBAT_LABEL_DEFEATS));
                    if (is_human_european(defender_nation)) {
                        CALLF(music_change_mood, 4);
                        show_advisor(COMBAT_INDIANLOSE_SECTION, ADVISOR_MILITARY);
                    }
                }
            }
            if (change && !(CALLF(nation_relation, data_word(SELECTED_TRIBE_NATION), U16(defender_nation)) & 2))
                CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(defender_nation), U16(change), 0);
        }
    }
    if (nation >= EUROPEAN_NATION_COUNT || defender_nation < EUROPEAN_NATION_COUNT || !won)
        goto done;
    if (gun_defender && mission >= 0 && (mission & 0xf) == nation) {
        /* converts: more with a Jesuit mission, for the French (nation 2), with Pocahontas (father
         * 23); fewer with Benjamin Franklin (24) */
        int16_t chance = (mission & 0x10) ? 8 : 4;
        if ((mission & 0xf) == 2)
            chance = (int16_t)(chance + 4);
        if (has_father((int16_t)(mission & 0xf), 0x17))
            chance = (int16_t)(chance + 4);
        if (has_father(nation, 0x18))
            chance = (int16_t)(chance - 4);
        converted = random_number(0, 12) < chance;
        if (converted) {
            if (is_human_european(nation)) {
                set_table_string(0, people_name(defender_nation));
                set_table_string(1, adjective(nation));
                show_advisor(COMBAT_INDIANSLAVES_SECTION, ADVISOR_MILITARY);
            }
            int16_t convert = (int16_t)CALLF(unit_create, COLONIST, U16(nation), U16(from_x), U16(from_y));
            if (convert >= 0) {
                set_unit_byte(convert, UNIT_SPECIALTY, INDIAN_CONVERT);
                if (show && !destroyed) {
                    draw_area(rx, ry, rw, rh, 0);
                    show_screen();
                }
            }
        }
    }
    if (destroyed) {
        /* the village's treasure: by the tribe's level, more in a capital, with Hernan Cortes, for
         * nation 2 */
        if (is_human_european(nation))
            CALLF(music_change_mood, 4);
        increment_byte(nation_field(nation, COMBAT_NATION_VILLAGES_BURNED));
        CALLF(tribe_select, U16(defender_nation - EUROPEAN_NATION_COUNT));
        int cortes = has_father(nation, HERNAN_CORTES);
        int spanish = nation == 2;
        treasure = 0;
        switch (data_byte((uint16_t)(selected_tribe_record() + TRIBE_LEVEL))) {
        case 0:
            if (random_number(0, spanish ? 3 : 6) == 0 || capital || cortes)
                treasure = random_number(2, 4);
            if (capital)
                treasure = (int16_t)(treasure << 1);
            if (cortes)
                treasure = (int16_t)(treasure + (treasure >> 1));
            break;
        case 1:
            if (random_number(0, 2) == 0 || capital || cortes)
                treasure = random_number(3, 8);
            if (capital)
                treasure = (int16_t)(treasure << 1);
            if (cortes)
                treasure = (int16_t)(treasure + (treasure >> 1));
            break;
        case 2: {
            int16_t r = capital ? random_number(4, 10) : random_number(2, 6);
            treasure = (int16_t)((r + (cortes ? 6 : 0) + (spanish ? 3 : 0)) * 10);
            break;
        }
        case 3: {
            int16_t r = (int16_t)(random_number(0, 4) + 2);
            treasure = (int16_t)(((capital ? 25 : 16) + (cortes ? 10 : 0) + (spanish ? 5 : 0)) * r);
            break;
        }
        }
        int16_t name_level = capital ? 4 : data_byte((uint16_t)(selected_tribe_record() + TRIBE_LEVEL));
        set_table_string(0, adjective(nation));
        set_table_string(1, adjective(defender_nation));
        set_table_string(2, data_word((uint16_t)(COMBAT_TRIBE_LEVEL_NAMES + 2 + name_level * 6)));
        if (treasure) {
            int16_t train = (int16_t)CALLF(unit_create, TREASURE, U16(nation), U16(x), U16(y));
            if (train >= 0) {
                set_unit_byte(train, UNIT_SPECIALTY, (uint8_t)treasure);
                set_message_number(0, (int16_t)(treasure * 100));
                CALLF(music_change_mood, 2);
                show_advisor(COMBAT_LOOT_SECTION, ADVISOR_MILITARY);
                CALLF(empty_function, U16(nation));
            } else
                treasure = 0;
        } else
            show_advisor(COMBAT_LOOT2_SECTION, ADVISOR_MILITARY);
        if (show) {
            draw_area(rx, ry, rw, rh, 0);
            if (treasure || converted)
                show_screen();
        }
    }
    if (destroyed && capital) {
        /* burning a capital calms the tribe down to 15, and its villages toward the nation */
        int16_t change = (int16_t)(15 - (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)));
        if (change < 0)
            CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(change), 0);
        /* (the villages' nation, 4 to 11, compared with the tribe's index, as the original does) */
        for (int16_t v = 0; v < (int16_t)data_word(VILLAGE_COUNT); v++)
            if (data_byte((uint16_t)(VILLAGES + v * VILLAGE_SIZE + VILLAGE_NATION)) == (uint8_t)data_word(SELECTED_TRIBE))
                set_data_word(village_alarm_field(v, nation), 0);
        if (is_human_european(nation)) {
            set_table_string(0, adjective(defender_nation));
            set_table_string(1, adjective(nation));
            CALLF(message_show_with_tribe_leader, COMBAT_INDIANBOW_SECTION, data_word(SELECTED_TRIBE));
        }
    }
    goto done;
bad_defence:
    CALLF(debug_warning, COMBAT_BAD_DEFENSE_TEXT, U16(x), U16(y), U16(code));
    last_result = CALLF(map_is_inner_tile, U16(x), U16(y));
    if (last_result) {
        /* nothing defends the tile: whatever is there is removed */
        int16_t units = stack_at(x, y);
        if (units >= 0)
            CALLF(unit_stack_delete, U16(units));
        int16_t found = (int16_t)CALLF(colony_at, U16(x), U16(y));
        if (found >= 0)
            CALLF(colony_delete, U16(found));
        found = (int16_t)CALLF(village_at, U16(x), U16(y));
        if (found >= 0)
            CALLF(village_delete, U16(found));
        CALLF(map_set_flags, U16(x), U16(y), 1, 0);
        last_result = CALLF(map_set_flags, U16(x), U16(y), 2, 0);
        if (show) {
            CALLF(map_view_redraw, 0);
            show_screen();
        }
    }
    result_word(last_result);
    SP = saved;
    return;
done:
    return_nothing();   /* (the callers of an attack do not use its result) */
    SP = saved;
}
