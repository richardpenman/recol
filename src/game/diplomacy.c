/* Diplomacy (overlay 15): the European nations' ranking and relations (treaties and wars between
 * the computer players), units meeting other nations' units (contacts, ships evading or slowed),
 * scouts and wagon trains entering foreign colonies, and the GAME.TXT texts of the diplomats.
 * unit_meet_tribe and nations_negotiate are in diplomacy_meetings.c. */
#include "ai.h"
#include "diplomacy.h"

/* ---- the nations ---- */

/* The armed units (unit_stack_total 10) on the selected colony's tile, and around it: those of the
 * nation (their attack strength / 8 is the result), all of them, and the nation with the largest
 * stack; each written where a pointer (near, 0: none) is given. */
LIFTED_FAR(selected_colony_adjacent_forces) /* int (int *strongest, int *own, int *total, int nation) */
{
    uint16_t colony = data_word(SELECTED_COLONY_RECORD);
    int16_t nation = S16(arg_far(3));
    uint16_t strongest_p = arg_far(0), own_p = arg_far(1), total_p = arg_far(2);
    uint16_t saved = frame_open(0x18);
    int16_t own = 0, strongest = -1, total = 0, attack = 0, largest = 0;
    int16_t stack = ai_stack_at(data_byte(colony + COLONY_X), data_byte((uint16_t)(colony + COLONY_Y)));
    if (stack >= 0)
        own = S16(CALLF(unit_stack_total, U16(stack), STACK_ARMED_LAND_UNITS));
    for (int d = 0; d < DIRECTION_COUNT; d++) {
        colony = data_word(SELECTED_COLONY_RECORD);
        stack = ai_stack_at(S16(direction_dx(d) + data_byte(colony + COLONY_X)),
                            S16(direction_dy(d) + data_byte((uint16_t)(colony + COLONY_Y))));
        if (stack < 0)
            continue;
        int16_t other = S16(unit_nation_of(stack));
        int16_t armed = S16(CALLF(unit_stack_total, U16(stack), STACK_ARMED_LAND_UNITS));
        if (nation != other)
            continue;
        attack = S16(attack + (S16(CALLF(unit_stack_total, U16(stack), STACK_ATTACK_STRENGTH)) >> 3));
        total = S16(total + armed);
        if (largest <= armed) {
            largest = armed;
            strongest = other;
        }
    }
    SP = saved;
    if (strongest_p)
        set_data_word(strongest_p, U16(strongest));
    if (own_p)
        set_data_word(own_p, U16(own));
    if (total_p)
        set_data_word(total_p, U16(total));
    AX = U16(attack);
}

/* The European nations ranked (NATION_RANK_ORDER, NATION_RANKS) by their gold / 100, colonies (x 2),
 * people and attack strength. */
LIFTED_FAR(european_nations_rank) /* void (void) */
{
    uint16_t keys = (uint16_t)(SP - 0x0a);     /* (where the original keeps them: bp - 8) */
    uint16_t saved = frame_open(0x10);
    for (int16_t n = 0; n < EUROPEAN_NATION_COUNT; n++) {
        set_data_byte((uint16_t)(NATION_RANK_ORDER + n), (uint8_t)n);
        uint16_t gold = (uint16_t)(nation_record(n) + EUROPEAN_NATION_GOLD);
        uint16_t key = call_far_function_popping(crt_long_divide, 4, data_word(gold), data_word((uint16_t)(gold + 2)), 100, 0);
        key = (uint16_t)(key + data_byte((uint16_t)(NATION_COLONY_COUNTS + n)) * 2 + data_byte((uint16_t)(NATION_PEOPLE + n)) +
                         data_word((uint16_t)(NATION_ATTACK + n * 2)));
        WW(SS, (uint16_t)(keys + n * 2), key);
    }
    AX = EUROPEAN_NATION_COUNT;
    call_far_function_popping(sort_keys_with_bytes, 4, keys, SS, NATION_RANK_ORDER, DS);
    for (int16_t n = 0; n < EUROPEAN_NATION_COUNT; n++)
        set_data_byte((uint16_t)(NATION_RANKS + data_byte((uint16_t)(NATION_RANK_ORDER + n))), (uint8_t)n);
    SP = saved;
    return_nothing();
}

/* A European nation and a tribe meet: peace (RELATION_PEACE; the previous relation flags are the
 * result); a human player hears the tribe's welcome (INDIANPEACE), and INDIANCOME if the alarm is
 * low (the original asks tribe_alarm with the arguments the other way round). */
LIFTED_FAR_CHECKED_WHEN(tribe_first_contact, !is_human_european(S16(arg_far(0)))) /* int (int nation, int tribe nation) */
{
    int16_t nation = S16(arg_far(0)), tribe = S16(arg_far(1));
    uint16_t saved = frame_open(4);
    uint16_t before = CALLF(nations_add_relation_flags, U16(nation), U16(tribe), RELATION_PEACE);
    if (is_human_european(nation)) {
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(tribe)));
        CALLF(message_set_table_string, 1, CALLF(nation_people_name, U16(nation)));
        CALLF(message_show_with_tribe_leader, INDIAN_PEACE_SECTION, U16(tribe - 4));
        if (S16(CALLF(tribe_alarm, U16(nation - 4), U16(tribe))) < 25) {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe)));
            CALLF(message_show_with_tribe_leader, INDIAN_COME_SECTION, U16(tribe - 4));
        }
    }
    SP = saved;
    AX = before;
}

/* Message string `slot`: line `line` (from 0) of the GAME.TXT section "GREAT" + suffix (the
 * section's name itself when it is missing; nothing past its end). */
LIFTED_FAR(message_set_great_text) /* void (int slot, char *suffix, int line) */
{
    uint16_t bp = (uint16_t)(SP - 2), name = (uint16_t)(bp - 0x50);
    uint16_t saved = SP;
    SP = (uint16_t)(bp - 0x54);
    CALLF(crt_strcpy, name, GREAT_SECTION);
    CALLF(crt_strcat, name, entry_arg(saved, 1));
    uint16_t text = name;
    if (!CALLF(text_file_open_section, GAME_TEXT_FILE, name))
        for (int16_t i = 0; i <= S16(entry_arg(saved, 2)); i++)
            text = CALLF0(text_file_read_line);
    CALLF(message_set_string, entry_arg(saved, 0), text, DS);
    CALLF0(text_file_close);
    SP = saved;
    return_nothing();
}

/* Message string `slot`: the second line of GAME.TXT's MEEKNESS (meek), or the first. (Without
 * the section, the original copies its uninitialized buffer: kept where its frame has it.) */
LIFTED_FAR(message_set_meekness_text) /* void (int slot, int meek) */
{
    uint16_t bp = (uint16_t)(SP - 2), text = (uint16_t)(bp - 0x50);
    uint16_t saved = SP;
    SP = (uint16_t)(bp - 0x56);
    if (!CALLF(text_file_open_section, GAME_TEXT_FILE, MEEKNESS_SECTION)) {
        int16_t lines = entry_arg(saved, 1) == 0 ? 2 : 1;
        for (int16_t i = 0; lines > i; i++)
            text = CALLF0(text_file_read_line);
    }
    CALLF(message_set_string, entry_arg(saved, 0), text, DS);
    CALLF0(text_file_close);
    SP = saved;
    return_nothing();
}

static int met_without_treaty(int16_t nation, int16_t other)
{
    return (CALLF(nation_relation, U16(nation), U16(other)) & (RELATION_MET | RELATION_PEACE)) == RELATION_MET;
}

/* Whether a computer player would go to war with another: never against the leading nation's
 * player... (the player ranked last in NATION_RANK_ORDER's last place), before turn 40, while both
 * are small, with the king's no-war flag, or while the human player (met, no treaty) is stronger;
 * then its enemies count against it, its aggression for it, and its forces in the regions where it
 * has colonies must outweigh the other's there. (The second human comparison takes the first
 * nation's people again.) */
static int wants_war_with_ranked(int16_t nation, int16_t other, int ranking)
{
    if (ranking == RANKING_PLAYER_FIRST || (ranking == RANKING_AS_IS && data_byte(NATION_RANK_ORDER + 3) == data_byte(PLAYER_NATION)))
        return 0;
    if (S16(data_word(TURN)) < 40)
        return 0;
    if (data_byte((uint16_t)(NATION_POPULATION + nation)) < 8 && data_byte((uint16_t)(NATION_POPULATION + other)) < 8)
        return 0;
    int16_t player = S16(data_word(PLAYER_NATION));
    if (data_byte(nation_record(nation) + EUROPEAN_NATION_FLAGS) & EUROPEAN_NATION_FLAG_NO_WAR)
        return 0;
    if (data_byte(nation_record(other) + EUROPEAN_NATION_FLAGS) & EUROPEAN_NATION_FLAG_NO_WAR)
        return 0;
    if (met_without_treaty(nation, player)) {
        if (data_word((uint16_t)(NATION_ATTACK + player * 2)) > data_word((uint16_t)(NATION_ATTACK + nation * 2)))
            return 0;
        if (data_byte((uint16_t)(NATION_PEOPLE + player)) > data_byte((uint16_t)(NATION_PEOPLE + nation)))
            return 0;
    }
    if (met_without_treaty(other, player)) {
        if (data_word((uint16_t)(NATION_ATTACK + player * 2)) > data_word((uint16_t)(NATION_ATTACK + other * 2)))
            return 0;
        if (data_byte((uint16_t)(NATION_PEOPLE + player)) > data_byte((uint16_t)(NATION_PEOPLE + nation)))
            return 0;
    }
    int16_t enemies = 0;
    for (int16_t n = 0; n < EUROPEAN_NATION_COUNT; n++)
        if (n != nation && n != other && met_without_treaty(nation, n))
            enemies++;
    if (!met_without_treaty(nation, other))
        enemies++;
    enemies = S16(enemies - (int8_t)data_byte((uint16_t)(LEADER_TRAITS + nation * LEADER_TRAITS_SIZE + LEADER_AGGRESSION)));
    uint16_t contested = 0;     /* (the original sums addresses: only its being 0 matters) */
    int16_t strength = 0, opposition = 1;
    for (int16_t region = 1; region < 15; region++) {
        uint16_t mine = (uint16_t)(nation * 16 + region), theirs = (uint16_t)(other * 16 + region);
        if (data_byte((uint16_t)(REGION_COLONY_COUNTS + mine)) != 0 &&
            (int16_t)((data_byte((uint16_t)(REGION_UNIT_COUNTS + mine)) >> 1) + (data_byte((uint16_t)(REGION_ATTACK + mine)) >> 1)) <
                (int16_t)data_byte((uint16_t)(REGION_ATTACK + theirs)))
            return 0;
        if (data_byte((uint16_t)(REGION_ATTACK + mine)) != 0 && data_byte((uint16_t)(REGION_UNIT_COUNTS + theirs)) != 0) {
            strength = S16(strength + data_byte((uint16_t)(REGION_ATTACK + mine)));
            opposition = S16(opposition + ((data_byte((uint16_t)(REGION_UNIT_COUNTS + theirs)) +
                                             data_byte((uint16_t)(REGION_ATTACK + theirs))) >> 1));
            contested = (uint16_t)(contested + nation * 16 + REGION_COLONY_COUNTS);
        }
    }
    int16_t ratio = S16((int32_t)S16(strength << 2) / opposition);
    if (ratio < enemies + 4 && contested != 0)
        return 0;
    return 1;
}

static int wants_war_with(int16_t nation, int16_t other) { return wants_war_with_ranked(nation, other, RANKING_AS_IS); }

LIFTED_FAR(nation_wants_war_with) /* int (int nation, int other) */
{
    int16_t nation = S16(arg_far(0)), other = S16(arg_far(1));
    uint16_t saved = frame_open(0x0e);
    int wants = wants_war_with(nation, other);
    SP = saved;
    AX = U16(wants);
}

/* The nation's armed land units next to a colony of colony_nation stop fortifying (a treaty). */
LIFTED_FAR(nation_units_near_colonies_clear_orders) /* void (int colony nation, int nation) */
{
    int16_t colony_nation = S16(arg_far(0));
    uint8_t nation = (uint8_t)arg_far(1);
    uint16_t saved = frame_open(0x0e);
    for (int16_t unit = 0; unit < S16(data_word(UNIT_COUNT)); unit++) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != nation)
            continue;
        if (is_ship_type(unit_type_of(unit)) || unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) <= 1)
            continue;
        int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
        int found = 0;
        if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
            continue;
        for (int d = 0; !found && d < DIRECTION_COUNT; d++)
            if (S16(CALLF(map_colony_nation, U16(direction_dx(d) + x), U16(direction_dy(d) + y))) == colony_nation)
                found = 1;
        if (found && (unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFY || unit_byte(unit, UNIT_ORDERS) == ORDERS_FORTIFIED))
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
    }
    SP = saved;
    return_nothing();
}

/* What nations_update_relations will do: 0 nothing, else the GAME.TXT section it shows (with the
 * nations ranked as they are, or as they may be after european_nations_rank: diplomacy.h). */
uint16_t nations_relations_change(int16_t nation, int16_t other, int ranking)
{
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        return 0;
    if (S16(nation + data_word(TURN) + other) % 3 != 0 && (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_MET))
        return 0;
    if (CALLF(nation_relation, U16(nation), U16(other)) & 2)
        return 0;
    if (CALLF(nation_relation, U16(other), U16(nation)) & 2)
        return 0;
    if (!wants_war_with_ranked(nation, other, ranking) && !wants_war_with_ranked(other, nation, ranking))
        return (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_PEACE) ? 0 : SIGN_TREATY_SECTION;
    uint16_t relation = CALLF(nation_relation, U16(nation), U16(other));
    if (!(relation & RELATION_PEACE) && (relation & RELATION_MET))
        return 0;
    return (relation & RELATION_PEACE) ? CANCEL_TREATY_SECTION : DECLARE_WAR_SECTION;
}

static void set_at_peace(int16_t nation, int16_t other, uint8_t value)
{
    set_data_byte((uint16_t)(nation_record(nation) + EUROPEAN_NATION_PEACE_TERM + other), value);
}

/* Two computer players' relations, every third turn once met: a treaty when neither wants war
 * (SIGNTREATY; their units next to the other's colonies stop fortifying), else war (CANCELTREATY,
 * DECLAREWAR). Not after the declaration of independence. The news is shown: checked when there
 * is none. */
static void update_relations(int16_t nation, int16_t other)
{
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        return;
    if (S16(nation + data_word(TURN) + other) % 3 != 0 && (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_MET))
        return;
    if (CALLF(nation_relation, U16(nation), U16(other)) & 2)
        return;
    if (CALLF(nation_relation, U16(other), U16(nation)) & 2)
        return;
    CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(nation)));
    CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(other)));
    if (!CALLF(nation_wants_war_with, U16(nation), U16(other)) && !CALLF(nation_wants_war_with, U16(other), U16(nation))) {
        if (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_PEACE)
            return;
        CALLF(message_show_with_advisor, SIGN_TREATY_SECTION, 2);
        CALLF(nations_add_relation_flags, U16(nation), U16(other), RELATION_PEACE);
        CALLF(nation_units_near_colonies_clear_orders, U16(nation), U16(other));
        CALLF(nation_units_near_colonies_clear_orders, U16(other), U16(nation));
        set_at_peace(nation, other, 1);
        set_at_peace(other, nation, 1);
        return;
    }
    if (!(CALLF(nation_relation, U16(nation), U16(other)) & RELATION_PEACE) &&
        (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_MET))
        return;
    if (CALLF(nation_relation, U16(nation), U16(other)) & RELATION_PEACE)
        CALLF(message_show_with_advisor, CANCEL_TREATY_SECTION, 2);
    else
        CALLF(message_show_with_advisor, DECLARE_WAR_SECTION, 2);
    set_at_peace(nation, other, 0);
    set_at_peace(other, nation, 0);
    CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
}

LIFTED_FAR_CHECKED_WHEN(nations_update_relations, nations_relations_change(S16(arg_far(0)), S16(arg_far(1)), RANKING_AS_IS) == 0) /* void (int nation, int other) */
{
    int16_t nation = S16(arg_far(0)), other = S16(arg_far(1));
    uint16_t saved = frame_open(2);
    update_relations(nation, other);
    SP = saved;
    return_nothing();
}

/* ---- units meeting ---- */

/* A ship's chance to get away: its moves + 3 (doubled for a privateer, + 3 for a galleon), 4
 * less per hold in use; at least 1. */
LIFTED_FAR(unit_ship_evasion) /* int (int unit) */
{
    int16_t unit = S16(arg_far(0));
    uint16_t saved = frame_open(2);
    int16_t evasion = S16((CALLF(unit_movement_points, U16(unit)) & 0xff) + 3);
    SP = saved;
    if (unit_type_of(unit) == PRIVATEER)
        evasion = S16(evasion << 1);
    if (unit_type_of(unit) == GALLEON)
        evasion = S16(evasion + 3);
    evasion = S16(evasion - unit_byte(unit, UNIT_CARGO_COUNT) * 4);
    AX = U16(evasion < 1 ? 1 : evasion);
}

static uint16_t unit_type_name_of(int16_t unit)
{
    return data_word((uint16_t)(UNIT_TYPES + unit_type_of(unit) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}

/* The nation of a tile's units, or else of its settlement (-1: none). */
static int16_t tile_nation(int16_t x, int16_t y, int16_t *settlement, int16_t *stack)
{
    *settlement = S16(CALLF(map_settlement_nation, U16(x), U16(y)));
    *stack = ai_stack_at(x, y);
    return *stack >= 0 ? S16(unit_nation_of(*stack)) : *settlement;
}

/* Whether unit_check_contacts may show something (and wait): a human player's nation is the
 * unit's or next to it, or two European nations may meet (nations_negotiate may show the news of
 * their treaty or war). */
static int contacts_may_show(int16_t unit, int16_t x, int16_t y)
{
    int16_t nation = S16(unit_nation_of(unit));
    if (is_human_european(nation))
        return 1;
    for (int d = 0; d < DIRECTION_COUNT; d++) {
        int16_t settlement, stack;
        int16_t other = tile_nation(S16(direction_dx(d) + x), S16(direction_dy(d) + y), &settlement, &stack);
        if (other >= 0 && is_human_european(other))
            return 1;
        if (other >= 0 && other != nation && other < EUROPEAN_NATION_COUNT && nation < EUROPEAN_NATION_COUNT)
            return 1;
    }
    return 0;
}

/* After a unit moved to x, y: the foreign units and settlements around it. Warships (privateers
 * always, others when there is no treaty) next to the ship slow it down unless it gets away
 * (SHIPRUN, SHIPSLOW); a fort or fortress next to it does too; sentries around wake up; on land, the
 * nations not met yet meet: two tribes share TRIBE_HORSE_HERDS, a tribe meets the Europeans
 * (unit_meet_tribe), two Europeans negotiate (nations_negotiate, not after the declaration of
 * independence); then they have met (RELATION_MET). */
static void check_contacts(int16_t unit, int16_t x, int16_t y)
{
    int16_t met[12];
    for (int i = 0; i < 12; i++)
        met[i] = 0;
    int16_t nation = S16(unit_nation_of(unit));
    uint8_t moves = (uint8_t)CALLF(unit_movement_points, U16(unit));
    uint16_t on_water = CALLF(map_is_water, U16(x), U16(y));
    int colony_here = S16(CALLF(map_colony_nation, U16(x), U16(y))) >= 0;
    int is_ship = is_ship_type(unit_type_of(unit));
    for (int d = 0; d < DIRECTION_COUNT; d++) {
        int16_t ny = S16(direction_dy(d) + y), nx = S16(direction_dx(d) + x);
        int16_t settlement, stack;
        int16_t other = tile_nation(nx, ny, &settlement, &stack);
        int16_t mine = nation, theirs = other;
        if (other >= 0 && nation != other) {
            if (is_ship && on_water && CALLF(map_is_water, U16(nx), U16(ny)) && stack >= 0 &&
                (!(CALLF(nation_relation, U16(mine), U16(theirs)) & RELATION_PEACE) || unit_type_of(unit) == PRIVATEER)) {
                for (int16_t s = stack; s >= 0 && unit_byte(unit, UNIT_MOVES_USED) < moves; s = ai_next_on_tile(s)) {
                    if (!is_ship_type(unit_type_of(s)))
                        continue;
                    uint8_t slowed = 0;
                    if (unit_type_of(s) == PRIVATEER)
                        slowed = 4;
                    if (unit_type_of(s) == FRIGATE)
                        slowed = 6;
                    if (unit_type_of(s) == MAN_O_WAR)
                        slowed = 8;
                    if (slowed) {
                        int16_t evasion = S16(CALLF(unit_ship_evasion, U16(unit)));
                        int16_t chase = S16(CALLF(unit_ship_evasion, U16(s)) + 2);
                        int16_t roll = S16(CALLF(random_between, 1, U16(chase + evasion)));
                        if (roll < evasion)
                            slowed = 0;
                        else if (roll == evasion)
                            slowed = (uint8_t)(slowed >> 1);
                        if (!slowed && (is_human_european(mine) || is_human_european(theirs))) {
                            CALLF(message_set_table_string, 0, unit_type_name_of(unit));
                            CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(theirs)));
                            CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(mine)));
                            CALLF(message_set_table_string, 3, unit_type_name_of(s));
                            CALLF(message_show_with_advisor, SHIP_RUN_SECTION, 0);
                        }
                    }
                    if (slowed) {
                        set_unit_byte(unit, UNIT_MOVES_USED, (uint8_t)(unit_byte(unit, UNIT_MOVES_USED) + slowed));
                        CALLF(message_set_table_string, 0, unit_type_name_of(unit));
                        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(other)));
                        CALLF(message_set_table_string, 2, unit_type_name_of(s));
                        if (is_human_european(mine))
                            CALLF(message_show_with_advisor, SHIP_SLOW_SECTION, 0);
                    }
                }
            }
            int has_settlement = settlement >= 0;
            if (is_ship && has_settlement && unit_byte(unit, UNIT_MOVES_USED) < moves &&
                (!(CALLF(nation_relation, U16(mine), U16(theirs)) & RELATION_PEACE) || unit_type_of(unit) == PRIVATEER)) {
                int16_t colony = S16(CALLF(colony_at, U16(nx), U16(ny)));
                if (colony >= 0) {
                    CALLF(colony_select, U16(colony));
                    int16_t defence = -1;
                    if (CALLF(current_colony_has_building, FORTRESS)) {
                        set_unit_byte(unit, UNIT_MOVES_USED, (uint8_t)(unit_byte(unit, UNIT_MOVES_USED) + 0x32));
                        defence = S16(data_word(BUILDINGS + FORTRESS * BUILDING_SIZE + BUILDING_NAME));
                    } else if (CALLF(current_colony_has_building, FORT)) {
                        set_unit_byte(unit, UNIT_MOVES_USED, (uint8_t)(unit_byte(unit, UNIT_MOVES_USED) + 2));
                        defence = S16(data_word(BUILDINGS + FORT * BUILDING_SIZE + BUILDING_NAME));
                    }
                    if (defence >= 0) {
                        CALLF(message_set_table_string, 0, unit_type_name_of(unit));
                        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(other)));
                        CALLF(message_set_table_string, 2, U16(defence));
                        if (is_human_european(mine))
                            CALLF(message_show_with_advisor, SHIP_SLOW_SECTION_2, 0);
                    }
                }
            }
            if ((colony_here || has_settlement || CALLF(map_is_water, U16(nx), U16(ny)) == on_water) && stack >= 0)
                for (int16_t s = stack; s >= 0; s = ai_next_on_tile(s))
                    if (unit_byte(s, UNIT_ORDERS) == ORDERS_SENTRY &&
                        (is_ship_type(unit_type_of(s)) || !CALLF(map_is_water, unit_byte(s, UNIT_X), unit_byte(s, UNIT_Y))))
                        set_unit_byte(s, UNIT_ORDERS, ORDERS_NONE);
        }
        if (on_water)
            continue;
        if (CALLF(map_is_water, U16(nx), U16(ny)) || other < 0 || nation == other || met[other])
            continue;
        if (stack >= 0)
            set_unit_byte(stack, UNIT_AI_DIRECTION, (uint8_t)d);
        if (nation >= 4 && other >= 4) {
            uint16_t first = (uint16_t)(TRIBES + (nation - 4) * TRIBE_SIZE + TRIBE_HORSE_HERDS);
            uint16_t second = (uint16_t)(TRIBES + (other - 4) * TRIBE_SIZE + TRIBE_HORSE_HERDS);
            int8_t level = (int8_t)data_byte(first);
            if (level < (int8_t)data_byte(second))
                level = (int8_t)data_byte(second);
            set_data_byte(first, (uint8_t)level);
            set_data_byte(second, (uint8_t)level);
            met[other] = 1;
            continue;
        }
        /* the European first (a human player's nation first) */
        if (is_human_european(nation))
            ;
        else if (is_human_european(other) || (nation >= 4 && other < 4)) {
            int16_t swap = mine;
            mine = theirs;
            theirs = swap;
        }
        if (theirs >= 4)
            met[other] = S16(CALLF(unit_meet_tribe, U16(mine), U16(theirs), U16(unit), U16(d)));
        else if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE))
            met[other] = S16(CALLF(nations_negotiate, U16(mine), U16(theirs), U16(unit), U16(d), 0));
        if (met[other])
            CALLF(nations_add_relation_flags, U16(nation), U16(other), RELATION_MET);
    }
}

LIFTED_FAR_CHECKED_WHEN(unit_check_contacts, !contacts_may_show(S16(arg_far(0)), S16(arg_far(1)), S16(arg_far(2)))) /* void (int unit, int x, int y) */
{
    int16_t unit = S16(arg_far(0)), x = S16(arg_far(1)), y = S16(arg_far(2));
    uint16_t saved = frame_open(0x4c);
    check_contacts(unit, x, y);
    SP = saved;
    return_nothing();
}

/* ---- foreign colonies ---- */

/* A scout at a foreign colony: a human player chooses (SCOUTCOLONY) to meet its leaders
 * (nations_negotiate; not during the revolution) or look inside; then it may be caught (a
 * chance from the colony's stockade, halved for a seasoned scout, raised by the difficulty for
 * a human player on his turn): its horses go to the colony (LOSTOURSCOUTS, LOSTTHEIRSCOUTS);
 * otherwise the colony screen opens to look. The result: whether a choice was made. */
static int16_t scout_colony(int16_t unit)
{
    int16_t nation = S16(unit_nation_of(unit));
    uint16_t colony = data_word(SELECTED_COLONY_RECORD);
    int16_t colony_nation = data_byte((uint16_t)(colony + COLONY_NATION));
    int16_t choice, chose = 0;
    if (is_human_european(nation)) {
        CALLF(message_set_string, 0, (uint16_t)(colony + COLONY_NAME), DS);
        choice = S16(CALLF(message_show_with_advisor, SCOUT_COLONY_SECTION, 3));
    } else
        choice = 3;
    if (choice != 3)
        chose = 1;
    if (choice >= 3)
        return chose;
    if (choice == 1) {
        if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
            CALLF(message_show_with_advisor, NO_MAYORS_SECTION, 1);
        else {
            colony = data_word(SELECTED_COLONY_RECORD);
            AX = U16(data_byte(colony + COLONY_X) - unit_byte(unit, UNIT_X));
            DX = U16(data_byte((uint16_t)(colony + COLONY_Y)) - unit_byte(unit, UNIT_Y));
            uint16_t direction = CALLF0(direction_from_delta);
            CALLF(nations_negotiate, U16(nation), U16(colony_nation), U16(unit), direction, 1);
        }
        return chose;
    }
    int16_t chance = S16((CALLF(selected_colony_building_level, STOCKADE) + 6) * 2);
    if (unit_byte(unit, UNIT_SPECIALTY) == SEASONED_SCOUT)
        chance = S16(chance >> 1);
    if (is_human_european(S16(data_word(PLAYING_NATION))))
        chance = S16(chance + data_byte(DIFFICULTY) - 2);
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    if (S16(CALLF(random_between, 1, 36)) <= chance) {
        CALLF(message_set_string, 1, (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME), DS);
        CALLF(message_set_number, 0, 100, 0);
        if (is_human_european(nation)) {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(colony_nation)));
            CALLF(message_show_with_advisor, LOST_OUR_SCOUTS_SECTION, 3);
        } else if (is_human_european(colony_nation)) {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(nation)));
            CALLF(message_show_with_advisor, LOST_THEIR_SCOUTS_SECTION, 3);
        }
        colony = data_word(SELECTED_COLONY_RECORD);
        set_data_word((uint16_t)(colony + COLONY_GOODS + HORSES * 2),
                      (uint16_t)(data_word((uint16_t)(colony + COLONY_GOODS + HORSES * 2)) + 100));
        CALLF(unit_delete, U16(unit));
        CALLF(map_view_redraw, 1);
    } else {
        set_data_word(COLONY_SCREEN_VIEW_ONLY, 1);
        set_data_byte(COLONY_SCREEN_INFO_MODE, 1);
        CALLF(colony_screen_run, data_word(SELECTED_COLONY));
        set_data_word(COLONY_SCREEN_VIEW_ONLY, 0);
    }
    return chose;
}

LIFTED_FAR_CHECKED_WHEN(unit_scout_colony, !is_human_european(S16(unit_nation_of(S16(arg_far(0)))))) /* int (int unit) */
{
    int16_t unit = S16(arg_far(0));
    uint16_t saved = frame_open(0x14);
    int16_t chose = scout_colony(unit);
    SP = saved;
    AX = U16(chose);
}

static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + cargo * 2)); }

static void set_message_number(uint16_t slot, int16_t number)
{
    CALLF(message_set_number, slot, U16(number), number < 0 ? 0xffff : 0);
}

/* A human player's wagon train or ship trades at a foreign colony: at peace, with Jan de Witt
 * (else LEADER2's text and TRADEMERCANTILISM); one hold (chosen with TRADEWHICH when there are
 * several) for the most of another kind of goods the colony has (up to 100; no muskets, tools,
 * food or lumber unless during the revolution, then 50 horses or muskets at least, 100 from the
 * intervening nation) worth no more than the hold, or for gold (TRADEWITH: 1 the goods, 2 the
 * gold): its worth at the colony nation's prices less tax, halved with... (relation flag 2), less a
 * random part. Always 1 (a computer player's units trade nothing). */
LIFTED_FAR_CHECKED_WHEN(unit_trade_with_colony, !is_human_european(S16(unit_nation_of(S16(arg_far(0)))))) /* int (int unit) */
{
    int16_t unit = S16(arg_far(0));
    int16_t nation = S16(unit_nation_of(unit));
    int16_t colony_nation = data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION));
    AX = 1;
    if (!is_human_european(nation))
        return;
    uint16_t saved = SP;
    uint16_t bp = (uint16_t)(SP - 2), text = (uint16_t)(bp - 0x56);
    SP = (uint16_t)(bp - 0x76);
    if (!(CALLF(nation_relation, U16(nation), U16(colony_nation)) & RELATION_PEACE)) {
        BX = TRADE_AT_WAR_SECTION;
        CALLF0(message_show_game_text);
        SP = saved;
        AX = 1;
        return;
    }
    if (!CALLF(nation_has_founding_father, U16(nation), JAN_DE_WITT)) {
        CALLF(message_set_great_text, 0, LEADER2_SUFFIX, U16(colony_nation));
        CALLF(message_show_with_european, TRADE_MERCANTILISM_SECTION, U16(colony_nation));
        SP = saved;
        AX = 1;
        return;
    }
    if (unit_byte(unit, UNIT_CARGO_COUNT) == 0) {
        CALLF(message_show_with_european, TRADE_NO_CARGO_SECTION, U16(colony_nation));
        SP = saved;
        AX = 1;
        return;
    }
    int16_t hold = 0;
    if (unit_byte(unit, UNIT_CARGO_COUNT) > 1) {
        AX = TRADE_WHICH_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        CALLF0(message_load);
        FarPointer menu = far_pointer(DX, AX);
        if (far_pointer_is_null(menu)) {
            SP = saved;
            AX = 1;
            return;
        }
        for (int16_t h = 0; unit_byte(unit, UNIT_CARGO_COUNT) > h; h++) {
            int16_t cargo = S16(CALLF(unit_cargo_type, U16(unit), U16(h)));
            uint16_t amount = CALLF(unit_cargo_amount, U16(unit), U16(h));
            CALLF(crt_itoa, amount, text, 10);
            CALLF(text_append_space, text);
            CALLF(text_append_table_string, text, cargo_name(cargo));
            CALLF(message_add_element, menu.offset, menu.segment, text, SS, U16(h + 1));
        }
        CALLF(string_table_entry_far, data_word(LABEL_NOTHING));
        CALLF(message_add_element, menu.offset, menu.segment, AX, DX, 0x63);
        int16_t choice = S16(CALLF(message_run, menu.offset, menu.segment));
        call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
        if (choice == 0 || choice == 0x63) {
            SP = saved;
            AX = 1;
            return;
        }
        hold = S16(choice - 1);
    }
    int16_t cargo = S16(CALLF(unit_cargo_type, U16(unit), U16(hold)));
    int16_t amount = S16(CALLF(unit_cargo_amount, U16(unit), U16(hold)));
    uint16_t prices = (uint16_t)(EUROPEAN_SELL_PRICES + colony_nation * 16);
    int16_t worth = S16(data_byte((uint16_t)(prices + cargo)) * amount);
    int16_t tax = S16(S16(worth * (int8_t)data_byte(nation_record(colony_nation) + EUROPEAN_NATION_TAX_RATE)) / 100);
    int16_t price = S16(worth - tax);
    int revolution = data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE;
    if (!revolution && (CALLF(nation_relation, U16(nation), U16(colony_nation)) & 2))
        price = S16(price >> 1);
    if (!revolution || colony_nation != S16(data_word(INTERVENTION_NATION))) {
        int16_t roll = S16(CALLF(random_between, 10, U16((data_byte(DIFFICULTY) + 1) * 12)));
        price = S16(price + S16(S16(roll * price) / -100));
    } else
        price = S16(price + S16(S16((-5 - data_byte(DIFFICULTY)) * price) / 100));
    if (price < 1)
        price = 1;
    int16_t best = -1, best_cargo = -1, best_amount = 0;
    for (int16_t other = 0; other < CARGO_COUNT; other++) {
        if (!revolution && (other == MUSKETS || other == TOOLS || other == FOOD || other == LUMBER))
            continue;
        if (cargo == other)
            continue;
        int16_t have = S16(data_word((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + other * 2)));
        if (have > 100)
            have = 100;
        if (revolution && (cargo == MUSKETS || cargo == HORSES)) {
            if (colony_nation == S16(data_word(INTERVENTION_NATION)))
                have = 100;
            else if (have < 50)
                have = 50;
        }
        int16_t total = S16(data_byte((uint16_t)(prices + other)) * have);
        while (total > worth) {
            have--;
            total = S16(total - data_byte((uint16_t)(prices + other)));
        }
        if (have > 0 && best < total) {
            best = total;
            best_amount = have;
            best_cargo = other;
        }
    }
    if (best < 0) {
        CALLF(message_set_table_string, 0, cargo_name(cargo));
        set_message_number(0, amount);
        CALLF(message_show_with_european, TRADE_NO_WANT_SECTION, U16(colony_nation));
        SP = saved;
        AX = 1;
        return;
    }
    CALLF(message_set_table_string, 1, cargo_name(cargo));
    set_message_number(1, amount);
    CALLF(message_set_table_string, 0, cargo_name(best_cargo));
    set_message_number(0, best_amount);
    set_message_number(2, price);
    int16_t choice = S16(CALLF(message_show_with_european, TRADE_WITH_SECTION, U16(colony_nation)));
    if (choice <= 2) {
        if (choice == 1) {
            CALLF(unit_set_cargo_type, U16(unit), U16(hold), U16(best_cargo));
            CALLF(unit_set_cargo_amount, U16(unit), U16(hold), U16(best_amount));
        } else {
            CALLF(unit_unload_hold, U16(unit), U16(hold));
            uint16_t gold = (uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD);
            ai_set_data_long(gold, ai_data_long(gold) + price);
        }
        uint16_t goods = (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + cargo * 2);
        set_data_word(goods, (uint16_t)(data_word(goods) + amount));
    }
    SP = saved;
    AX = 1;
}

/* A unit entering a foreign colony: a scout scouts it, a wagon train or ship trades; during the
 * revolution a human player's units refuse to enter a computer player's colony (but the Tories')
 * (NOWARSDURINGREV). The unit's moves are used up when something happened. */
static int16_t enter_foreign_colony(int16_t unit, int16_t colony)
{
    int16_t done = 0, count = S16(data_word(UNIT_COUNT));
    CALLF(colony_select, U16(colony));
    if (unit_type_of(unit) == SCOUT)
        done = S16(CALLF(unit_scout_colony, U16(unit)));
    else if (unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) != 0)
        done = S16(CALLF(unit_trade_with_colony, U16(unit)));
    if (count != S16(data_word(UNIT_COUNT)))
        return done;
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && !done) {
        uint8_t colony_nation = data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION));
        if ((colony_nation >= 4 || !is_human_european(colony_nation)) && colony_nation != data_byte(TORY_NATION) &&
            is_human_european(S16(unit_nation_of(unit)))) {
            BX = NO_WARS_SECTION;
            CALLF0(message_show_game_text);
            done = 1;
        }
    }
    if (done)
        CALLF(unit_use_up_moves, U16(unit));
    return done;
}

static void enter_foreign_colony_framed(void)
{
    int16_t unit = S16(arg_far(0)), colony = S16(arg_far(1));
    uint16_t saved = frame_open(4);
    int16_t done = enter_foreign_colony(unit, colony);
    SP = saved;
    AX = U16(done);
}

LIFTED_FAR_CHECKED_WHEN(unit_enter_foreign_colony, !is_human_european(S16(unit_nation_of(S16(arg_far(0)))))) /* int (int unit, int colony) */
{
    enter_foreign_colony_framed();
}

LIFTED_FAR_CHECKED_WHEN(unit_enter_foreign_colony_alias, !is_human_european(S16(unit_nation_of(S16(arg_far(0))))))
{
    enter_foreign_colony_framed();
}
