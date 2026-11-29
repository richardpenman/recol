/* Diplomacy (overlay 15): a human player's negotiations with a computer player's leader
 * (nations_negotiate). */
#include "diplomacy.h"

static uint16_t relation(int16_t nation, int16_t other) { return CALLF(nation_relation, U16(nation), U16(other)); }
static uint16_t relations_byte(int16_t nation, int16_t other)
{
    return (uint16_t)(nation_record(nation) + EUROPEAN_NATION_RELATIONS + other);
}
static void or_byte(uint16_t offset, uint8_t bits) { set_data_byte(offset, (uint8_t)(data_byte(offset) | bits)); }
static uint16_t country_name(int16_t nation) { return (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME); }
static uint16_t player_name(int16_t nation) { return (uint16_t)(PLAYERS + nation * PLAYER_SIZE); }
static int has_franklin(int16_t nation) { return CALLF(nation_has_founding_father, U16(nation), BENJAMIN_FRANKLIN) != 0; }
static uint8_t field_strength(int16_t nation) { return data_byte((uint16_t)(NATION_FIELD_STRENGTH + nation)); }
static uint16_t attack(int16_t nation) { return data_word((uint16_t)(NATION_ATTACK + nation * 2)); }
static uint8_t region_byte(uint16_t table, int16_t nation, int16_t region)
{
    return data_byte((uint16_t)(table + nation * 16 + region));
}
static int32_t gold_of(uint16_t record) { return ai_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD)); }
static void add_gold(uint16_t record, int32_t amount)
{
    ai_set_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD), gold_of(record) + amount);
}
/* The player's nation (european_nation_select'ed: the human player's). */
static uint16_t selected_record(void) { return data_word(SELECTED_EUROPEAN_NATION_RECORD); }
static void set_message_number(uint16_t slot, int16_t number)
{
    CALLF(message_set_number, slot, U16(number), number < 0 ? 0xffff : 0);
}
static int16_t long_divide(int32_t dividend, int32_t divisor)
{
    return S16(call_far_function_popping(crt_long_divide, 4, U16(dividend), U16((uint32_t)dividend >> 16), U16(divisor),
                                         U16((uint32_t)divisor >> 16)));
}
static int32_t long_divide_long(int32_t dividend, int32_t divisor)
{
    call_far_function_popping(crt_long_divide, 4, U16(dividend), U16((uint32_t)dividend >> 16), U16(divisor),
                              U16((uint32_t)divisor >> 16));
    return (int32_t)((uint32_t)DX << 16 | AX);
}
static int32_t long_multiply(int32_t a, int32_t b)
{
    call_far_function_popping(crt_long_multiply, 4, U16(a), U16((uint32_t)a >> 16), U16(b), U16((uint32_t)b >> 16));
    return (int32_t)((uint32_t)DX << 16 | AX);
}
/* clamp's arguments as the original pushes them: (low, value, high). */
static int16_t clamp3(int16_t low, int16_t value, int16_t high) { return S16(CALLF(clamp, U16(low), U16(value), U16(high))); }

static int16_t show(uint16_t text, int16_t nation) { return S16(CALLF(message_show_with_european, text, U16(nation))); }
static void great_text(uint16_t slot, uint16_t suffix, int16_t nation) { CALLF(message_set_great_text, slot, suffix, U16(nation)); }

/* The nation's units near the other's colonies leave for Europe, bound back for its landing
 * place (armed: only units with an attack above 1). */
static void units_near_colonies_to_europe(uint16_t entry, int16_t nation, int16_t colony_nation, int armed)
{
    for (int16_t unit = 0; unit < S16(data_word(UNIT_COUNT)); unit++) {
        set_entry_arg(entry, 2, U16(unit));
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)nation)
            continue;
        if (is_ship_type(unit_type_of(unit)))
            continue;
        if (armed && unit_type_byte(unit_type_of(unit), UNIT_TYPE_ATTACK) <= 1)
            continue;
        int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
        int found = 0;
        if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
            continue;
        for (int d = 0; !found && d < DIRECTION_COUNT; d++)
            if (S16(CALLF(map_colony_nation, U16(direction_dx(d) + x), U16(direction_dy(d) + y))) == colony_nation)
                found = 1;
        if (found) {
            CALLF(unit_move_to, U16(unit), U16(nation - 20), U16(nation - 20));
            set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(nation_record(nation) + EUROPEAN_NATION_LANDING_X)));
            set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(nation_record(nation) + EUROPEAN_NATION_LANDING_Y)));
        }
    }
    set_entry_arg(entry, 2, data_word(UNIT_COUNT));
}

/* A European nation's unit meets another's (or a scout visits its colony: `talk`). A computer
 * player's meeting only updates the relations (nations_update_relations). A human player
 * (not after the declaration of independence) talks with the computer player's leader when
 * they first meet, when 16 turns have passed since the last talk, or on a scout's visit: the
 * leader weighs his forces near the player's colonies and in the regions where both have
 * colonies, the player's leading the nations, the king's wars, the tribes and nations at war
 * with him; he greets (HELLO...), may ask for help against an enemy (APOSTATES, HEATHEN),
 * complain of piracy (PIRACY: the player's privateers go back to Europe), of sieges (SIEGES:
 * the player's soldiers near his colonies withdraw), demand tribute or goods (TRIBUTE,
 * WANTSTUFF), declare war (PROVOKE, WARMANLY, RID); offers peace (WORTHY, GIVECASH) or keeps it
 * (OLDPEACE); then the player may ask him to withdraw his units (the WITHDRAW sections), give
 * gifts (GIFTS) or threaten (THREATS), or pay him to go to war with a third nation (MILITARY,
 * SMITEINDIANS, SMITEEUROPE, MERCENARY). In peace, the countdown of the computer player's
 * relations is set (fewer turns at higher difficulty, halved with Franklin). The result: 1
 * once they talked (0 when nothing happened). Checked for the computer players' meetings. */
/* (checked when no human player talks and the relations' update shows no news, however
 * european_nations_rank ranks the nations) */
static int negotiation_quiet(int16_t nation, int16_t other)
{
    return !is_human_european(nation) && nations_relations_change(nation, other, RANKING_PLAYER_FIRST) == 0 &&
           nations_relations_change(nation, other, RANKING_PLAYER_NOT_FIRST) == 0;
}

LIFTED_FAR_CHECKED_WHEN(nations_negotiate, negotiation_quiet(S16(arg_far(0)), S16(arg_far(1)))) /* int (int nation, int other, int unit, int d, int talk) */
{
    uint16_t saved = SP;
    int16_t nation = S16(entry_arg(saved, 0)), other = S16(entry_arg(saved, 1));
    uint16_t bp = (uint16_t)(SP - 2);
    uint16_t text = (uint16_t)(bp - 0x5a), tone = (uint16_t)(bp - 0x7e);
    uint16_t strongest_p = (uint16_t)(bp - 0x90), own_p = (uint16_t)(bp - 4), total_p = (uint16_t)(bp - 0xc2);
    SP = (uint16_t)(bp - 0xda);
    int16_t cargo_choice = -1, result = 0, threat = 0, demand = 0, war = 0, leading = 0, manly = 0, talk = 0;
    int16_t yields = 0, sieged = 0, usa = 0;
    int16_t i = 0, choice = 0, near_forces = 0, besieged_value = 0, has_colonies_near = 0;
    int16_t last_talk = 0, ally = -1, enemies, nearest = -1, target = -1, capacity = 0, best = 0, amount = 0;
    int16_t old_peace = 0, war_wanted = 0, price = 0;
    uint16_t king_war, mutual;
    CALLF0(european_nations_rank);
    if (!is_human_european(nation)) {
        CALLF(nations_update_relations, U16(nation), U16(other));
        result = 1;
        goto end;
    }
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
        goto end;
    talk = S16(entry_arg(saved, 4));
    if (!(relation(nation, other) & RELATION_MET)) {
        talk = 1;
        CALLF(first_event_show, 10);
    }
    if (S16(data_word((uint16_t)(WAR_DECLARED_TURNS + other * 2)) + 16) <= S16(data_word(TURN))) {
        talk = 1;
        CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_WAR);
    }
    king_war = relation(nation, other) & RELATION_WAR;
    if (!talk)
        goto end;
    if (other >= 0 && other < EUROPEAN_NATION_COUNT) {
        AX = U16(0x8020 + other);
        CALLF0(sound_command);
    }
    if (data_byte(nation_record(other) + EUROPEAN_NATION_FLAGS) & EUROPEAN_NATION_FLAG_NO_WAR)
        usa = 1;
    CALLF(european_nation_select, U16(nation));
    last_talk = S16(data_word((uint16_t)(WAR_DECLARED_TURNS + other * 2)));
    set_data_word((uint16_t)(WAR_DECLARED_TURNS + other * 2), data_word(TURN));
    result = 1;
    /* the regions where the other has colonies */
    for (int16_t region = 1; region < 15; region++) {
        uint8_t several = data_byte((uint16_t)(NATION_COLONY_COUNTS + other)) > 1 ? 1 : 0;
        if (region_byte(REGION_COLONY_COUNTS, other, region) > several &&
            region_byte(REGION_UNIT_COUNTS, other, region) < region_byte(REGION_FIELD_STRENGTH, nation, region)) {
            int16_t outnumbered = S16(region_byte(REGION_FIELD_STRENGTH, nation, region) /
                                      (int16_t)(region_byte(REGION_UNIT_COUNTS, other, region) + 1));
            threat = S16(threat + (outnumbered << (data_byte(DIFFICULTY) == 0 ? 2 : 1)));
            continue;
        }
        int16_t change;
        if (region_byte(REGION_FIELD_STRENGTH, nation, region) != 0 && region_byte(REGION_FIELD_STRENGTH, other, region) != 0)
            war = 1;
        if (region_byte(REGION_FIELD_STRENGTH, other, region) != 0 && region_byte(REGION_PEOPLE, nation, region) > 4)
            war = 1;
        if (region_byte(REGION_COLONY_COUNTS, nation, region) != 0) {
            if (region_byte(REGION_COLONY_COUNTS, other, region) > 1)
                change = S16(region_byte(REGION_FIELD_STRENGTH, other, region) - region_byte(REGION_FIELD_STRENGTH, nation, region));
            else
                change = region_byte(REGION_FIELD_STRENGTH, other, region);
        } else {
            change = S16(region_byte(REGION_FIELD_STRENGTH, other, region) - region_byte(REGION_FIELD_STRENGTH, nation, region));
            change = S16(change >> (region_byte(REGION_COLONY_COUNTS, other, region) == 0 ? 2 : 1));
        }
        demand = S16(demand + change);
    }
    /* the forces around both nations' colonies */
    near_forces = 0;
    besieged_value = 0;
    has_colonies_near = 0;
    for (int16_t colony = 0; colony < S16(data_word(COLONY_COUNT)); colony++) {
        CALLF(colony_select, U16(colony));
        uint8_t owner = data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION));
        if (owner != (uint8_t)nation && owner != (uint8_t)other)
            continue;
        int16_t forces = S16(CALLF(selected_colony_adjacent_forces, strongest_p, own_p, total_p, U16(other)));
        if (S16(RW(SS, strongest_p)) == other) {
            demand = S16(demand + forces * 2);
            if (RW(SS, own_p) == 0 || S16(RW(SS, total_p)) > 1) {
                if (threat)
                    threat--;
                war = 1;
            }
            uint16_t colony_record = data_word(SELECTED_COLONY_RECORD);
            int16_t region = S16(CALLF(map_land_region, data_byte(colony_record + COLONY_X),
                                       data_byte((uint16_t)(colony_record + COLONY_Y))));
            if (region_byte(REGION_COLONY_COUNTS, other, region) == 0)
                forces = S16(forces << 1);
            besieged_value = S16(besieged_value + forces);
            has_colonies_near = 1;
        }
        if (S16(RW(SS, strongest_p)) == nation) {
            near_forces = S16(near_forces + forces);
            demand = S16(demand - S16(RW(SS, total_p)) * 2);
        }
    }
    if (data_byte(NATION_RANK_ORDER + 3) == (uint8_t)nation && S16(data_word(TURN)) >= 80 &&
        data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) > 3 && data_byte((uint16_t)(NATION_COLONY_COUNTS + other)) > 1)
        leading = 1;
    mutual = data_byte(relations_byte(other, nation)) & 2;
    if (leading || (mutual && (uint8_t)(field_strength(other) * 3) > field_strength(nation))) {
        war = 1;
        threat = 0;
        demand = clamp3(demand, S16(data_byte(DIFFICULTY) * 200 + 100), 9900);
    }
    if (king_war)
        war = 1;
    if (threat) {
        war = 0;
        manly = 0;
    }
    if (has_franklin(nation)) {
        leading = 0;
        war = 0;
        if (last_talk < 0)
            last_talk = 0;
    }
    if (!mutual && S16((10 - data_byte(DIFFICULTY)) * 10) > S16(data_word(TURN))) {
        leading = 0;
        war = 0;
        if (last_talk < 0)
            last_talk = 0;
    }
    demand = S16(S16(S16((data_byte(DIFFICULTY) + 8) * demand) * 10) / 100);
    if (mutual)
        demand = S16(demand << 1);
    else if (last_talk < 0)
        demand = S16(demand >> 2);
    else {
        if (S16(data_word(TURN)) < 50)
            demand = S16(demand >> 1);
        else if (S16(data_word(TURN)) < 100)
            demand = S16(demand - (demand >> 2));
        if (data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) <= 2 && data_byte((uint16_t)(NATION_PEOPLE + nation)) < 8)
            demand = S16(demand >> 1);
    }
    demand = S16(clamp3(S16(S16((data_byte(DIFFICULTY) + 1) * demand) >> 3), 0, 400) * 50);
    if (king_war)
        demand = S16(demand + (data_byte(DIFFICULTY) + 1) * 500);
    {
        int32_t gold = gold_of(selected_record());
        if (gold < demand && gold * 2 > demand && gold >= 300)
            demand = S16(long_divide(gold, 50) * 50);
    }
    if (has_franklin(nation))
        demand = S16(demand >> 1);
    if (demand == 0 || (uint8_t)(field_strength(other) * 3) < field_strength(nation))
        war = 0;
    if (war)
        manly = 1;
    war_wanted = war;
    /* goods the other wants from the player's colony next to his unit */
    if ((unit_byte(S16(entry_arg(saved, 2)), UNIT_NATION) & 0x0f) == (uint8_t)other) {
        int16_t unit = S16(entry_arg(saved, 2));
        nearest = S16(CALLF(colony_find_nearest, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), U16(other), 0xffff));
        int16_t cx = S16(unit_byte(unit, UNIT_X) + direction_dx(S16(entry_arg(saved, 3))));
        int16_t cy = S16(unit_byte(unit, UNIT_Y) + direction_dy(S16(entry_arg(saved, 3))));
        int16_t colony = S16(CALLF(colony_at, U16(cx), U16(cy)));
        if (colony >= 0 && nearest >= 0) {
            CALLF(colony_select, U16(nearest));
            capacity = S16(CALLF0(selected_colony_storage_capacity));
            target = colony;
            CALLF(colony_select, U16(colony));
            int16_t tenth = S16(demand / 10);
            int16_t wanted = S16(S16(tenth * (data_byte(DIFFICULTY) - 2)) + (demand >> 1));
            best = 0;
            for (i = 0; i < CARGO_COUNT; i++) {
                int16_t room = S16(capacity - data_word((uint16_t)(COLONIES + nearest * COLONY_SIZE + COLONY_GOODS + i * 2)));
                int16_t have = S16(data_word((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + i * 2)));
                if (room > have)
                    room = have;
                int16_t worth = S16(room * data_byte((uint16_t)(EUROPEAN_SELL_PRICES + other * 16 + i)));
                if (worth >= wanted && worth >= best) {
                    best = worth;
                    cargo_choice = i;
                    amount = room;
                }
            }
        }
    }
    /* the other's enemies and the tribes and nations the player could be asked to fight */
    enemies = mutual ? -2 : 0;
    ally = -1;
    for (i = 0; i < 8; i++) {
        CALLF(tribe_select, U16(i));
        if (data_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + 3)) & 0x80)
            continue;
        if (S16(CALLF(tribe_alarm, U16(i), U16(other))) >= 75 || (relation(nation, S16(i + 4)) & 2)) {
            if (S16(attack(other)) < (int16_t)data_byte((uint16_t)(NATION_STRENGTH + 4 + i)))
                enemies++;
            enemies++;
            if (S16(CALLF(tribe_alarm, U16(i), U16(nation))) < 75 && !(relation(nation, S16(i + 4)) & 2))
                ally = S16(i + 4);
        }
    }
    for (i = 0; i < EUROPEAN_NATION_COUNT; i++) {
        if (i == nation || i == other || i == S16(data_word(TORY_NATION)))
            continue;
        if ((relation(other, i) & (RELATION_MET | RELATION_PEACE)) != RELATION_MET)
            continue;
        if (S16(attack(i) << 2) > S16(attack(other)))
            enemies++;
        if (attack(i) > attack(other))
            enemies++;
        if (relation(nation, i) & RELATION_PEACE)
            ally = i;
    }
    enemies = S16(enemies - (int8_t)data_byte((uint16_t)(LEADER_TRAITS + other * LEADER_TRAITS_SIZE + LEADER_AGGRESSION)));
    if (attack(other) > attack(nation))
        enemies--;
    if (!leading && ((relation(nation, other) & RELATION_PEACE) ? 0 : 1) < enemies) {
        war = 0;
        if (CALLF(random_between, 0, 1))
            demand = 0;
    }
    if (entry_arg(saved, 4) == 0 && !war && threat && (relation(nation, other) & RELATION_PEACE))
        goto end;
    if (war && (relation(nation, other) & RELATION_PEACE) && (mutual || attack(other) < attack(nation))) {
        yields = 1;
        war = 0;
        manly = 0;
    }
    /* the greeting */
    CALLF(crt_strcpy, tone, manly ? MANLY_SUFFIX : MEEK_SUFFIX);
    WB(SS, text, 0);
    CALLF(text_append_table_string, text, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
    CALLF(text_append_space, text);
    CALLF(crt_strcat, text, player_name(nation));
    CALLF(message_set_string, 0, text, SS);
    CALLF(message_set_string, 1, country_name(other), DS);
    great_text(2, KINGS_SUFFIX, other);
    great_text(3, DEEDS_SUFFIX, other);
    CALLF(crt_strcpy, text, HELLO_SECTION);
    if (!(relation(nation, other) & RELATION_MET))
        CALLF(crt_strcat, text, is_ship_type(unit_type_of(S16(entry_arg(saved, 2)))) ? AHOY_SUFFIX : FIRST_SUFFIX);
    else
        CALLF(crt_strcat, text, tone);
    if (usa)
        CALLF(crt_strcpy, text, HELLO_USA_SECTION);
    show(text, other);
    /* help against an enemy */
    if (ally >= 0 && !king_war && (relation(nation, ally) & RELATION_MET)) {
        CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(ally)));
        if (ally < EUROPEAN_NATION_COUNT) {
            CALLF(crt_strcpy, text, APOSTATES_SECTION);
            CALLF(message_set_meekness_text, 1, manly == 0);
            if (usa)
                CALLF(crt_strcat, text, USA_SUFFIX);
        } else {
            CALLF(crt_strcpy, text, HEATHEN_SECTION);
            CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(ally)));
            if (usa) {
                CALLF(crt_strcat, text, USA_SUFFIX);
                CALLF(message_set_string, 0, country_name(other), DS);
            } else
                CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(ally)));
        }
        choice = show(text, other);
        if (choice == 2) {
            war = 0;
            if (CALLF(random_between, 0, 1))
                demand = 0;
            if (ally < EUROPEAN_NATION_COUNT) {
                CALLF(nations_remove_relation_flags, U16(nation), U16(ally), RELATION_PEACE);
                or_byte(relations_byte(ally, nation), 2);
            } else
                CALLF(tribe_change_alarm, U16(ally - 4), U16(nation), 100, 0);
        }
    }
    /* piracy */
    if ((relation(other, nation) & 0x80) && !king_war &&
        data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 19 + PRIVATEER)) != 0) {
        great_text(0, LEADER_SUFFIX, other);
        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(nation)));
        CALLF(message_set_string, 2, country_name(other), DS);
        CALLF(message_set_meekness_text, 3, U16(manly));
        CALLF(crt_strcpy, text, PIRACY_SECTION);
        if (usa) {
            CALLF(crt_strcat, text, USA_SUFFIX);
            CALLF(message_set_string, 0, country_name(other), DS);
        }
        choice = show(text, other);
        if (choice == 2) {
            uint16_t unit_argument = entry_arg(saved, 2);
            int16_t at_sea = 0;
            for (int16_t unit = 0; unit < S16(data_word(UNIT_COUNT)); unit++) {
                set_entry_arg(saved, 2, U16(unit));
                if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)nation || unit_type_of(unit) != PRIVATEER)
                    continue;
                if ((uint8_t)(unit_byte(unit, UNIT_X) - (uint8_t)nation) != 0xec)
                    at_sea++;
                CALLF(ship_lift_with_passengers, U16(unit));
                CALLF(unit_stack_move_to, U16(unit), U16(nation - 20), U16(nation - 20));
                set_unit_byte(unit, UNIT_GOTO_X, data_byte((uint16_t)(nation_record(nation) + EUROPEAN_NATION_LANDING_X)));
                set_unit_byte(unit, UNIT_GOTO_Y, data_byte((uint16_t)(nation_record(nation) + EUROPEAN_NATION_LANDING_Y)));
            }
            set_data_byte(relations_byte(other, nation), (uint8_t)(data_byte(relations_byte(other, nation)) & 0x7f));
            if (at_sea && CALLF(random_between, 0, U16(at_sea)))
                war = 0;
            demand = S16(demand / (at_sea + 1));
            set_entry_arg(saved, 2, unit_argument);
        }
    }
    /* sieges */
    if (!king_war &&
        (S16(data_byte((uint16_t)(NATION_POPULATION + other)) >> 2) <= near_forces ||
         (near_forces > 12 && CALLF(random_between, 0, 4) == 0))) {
        great_text(0, LEADER_SUFFIX_2, other);
        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(nation)));
        CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(other)));
        CALLF(message_set_meekness_text, 3, U16(manly));
        CALLF(crt_strcpy, text, SIEGES_SECTION);
        if (usa) {
            CALLF(crt_strcat, text, USA_SUFFIX);
            CALLF(message_set_string, 0, country_name(other), DS);
        }
        choice = show(text, other);
        if (choice == 2) {
            demand = S16(demand + near_forces * -100);
            if (demand < 0)
                demand = 0;
            sieged = 1;
            war = 0;
            units_near_colonies_to_europe(saved, nation, other, 1);
        }
    }
    /* tribute */
    if (demand != 0 && manly == 1 && gold_of(selected_record()) > demand) {
        great_text(0, LEADER_SUFFIX_3, other);
        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(nation)));
        CALLF(message_set_string, 2, country_name(other), DS);
        set_message_number(0, demand);
        CALLF(crt_strcpy, text, TRIBUTE_SECTION);
        if (usa) {
            CALLF(crt_strcat, text, USA_SUFFIX);
            CALLF(message_set_string, 0, country_name(other), DS);
        }
        choice = show(text, other);
        if (choice == 2) {
            add_gold(selected_record(), -(int32_t)demand);
            add_gold(nation_record(other), demand);
            war = 0;
        }
        demand = 999;
    }
    /* goods */
    if (manly && demand != 999 && cargo_choice >= 0) {
        great_text(0, LEADER2_SUFFIX_2, other);
        set_message_number(0, amount);
        CALLF(message_set_table_string, 1, data_word((uint16_t)(CARGO_NAMES + cargo_choice * 2)));
        CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(other)));
        CALLF(crt_strcpy, text, WANT_STUFF_SECTION);
        if (usa) {
            CALLF(crt_strcat, text, USA_SUFFIX);
            CALLF(message_set_string, 0, country_name(other), DS);
        }
        choice = show(text, other);
        if (choice == 2) {
            /* (the original moves the goods of the loop counter's last value, not the goods named) */
            uint16_t from = (uint16_t)(COLONIES + target * COLONY_SIZE + COLONY_GOODS + i * 2);
            uint16_t to = (uint16_t)(COLONIES + nearest * COLONY_SIZE + COLONY_GOODS + i * 2);
            set_data_word(from, (uint16_t)(data_word(from) - amount));
            set_data_word(to, (uint16_t)(data_word(to) + amount));
            war = 0;
        }
    }
    /* war */
    if (war && (relation(nation, other) & RELATION_PEACE) && demand > 100) {
        show(PROVOKE_SECTION, other);
        CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
    } else if (war && demand == 999) {
        great_text(0, LEADER2_SUFFIX_3, other);
        CALLF(message_set_string, 1, country_name(other), DS);
        CALLF(music_change_mood, 4);
        show(WAR_MANLY_SECTION, other);
        CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
    } else if (war) {
        great_text(0, LEADER2_SUFFIX_4, other);
        CALLF(message_set_string, 1, country_name(other), DS);
        CALLF(crt_strcpy, text, RID_SECTION);
        if (usa)
            CALLF(crt_strcat, text, USA_SUFFIX);
        show(text, other);
    }
    /* peace */
    old_peace = 0;
    if (!war && !(relation(nation, other) & RELATION_PEACE)) {
        great_text(0, LEADER2_SUFFIX_5, other);
        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(nation)));
        CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(other)));
        if (usa)
            choice = 1;
        else
            choice = show(WORTHY_SECTION, other);
        if (choice == 1) {
            CALLF(nations_add_relation_flags, U16(nation), U16(other), RELATION_PEACE);
            set_data_word((uint16_t)(WAR_DECLARED_TURNS + other * 2), (uint16_t)(data_word(TURN) + 16));
            CALLF(crt_strcpy, text, PEACE_SECTION);
        } else {
            if (!mutual) {
                price = S16(clamp3(S16((threat - 2) << 1), 0, long_divide(gold_of(nation_record(other)), 100)) * 100);
                if (price) {
                    CALLF(crt_strcpy, tone, MEEK_SUFFIX_2);
                    manly = 0;
                    set_message_number(0, price);
                    choice = show(GIVE_CASH_SECTION, other);
                    if (choice == 1) {
                        CALLF(nations_add_relation_flags, U16(nation), U16(other), RELATION_PEACE);
                        add_gold(nation_record(other), -(int32_t)price);
                        add_gold(selected_record(), price);
                    }
                }
            }
            if (!(relation(nation, other) & RELATION_PEACE)) {
                CALLF(crt_strcpy, text, WAR_SECTION);
                CALLF(crt_strcat, text, tone);
                great_text(0, LEADER2_SUFFIX_6, other);
                CALLF(message_set_string, 1, country_name(other), DS);
                CALLF(music_change_mood, 4);
                show(text, other);
            }
        }
    } else if (!war) {
        CALLF(crt_strcpy, text, OLD_PEACE_SECTION);
        old_peace = 1;
    }
    if (relation(nation, other) & RELATION_PEACE) {
        CALLF(nation_units_near_colonies_clear_orders, U16(nation), U16(other));
        CALLF(nation_units_near_colonies_clear_orders, U16(other), U16(nation));
    }
    if (war || !(relation(nation, other) & RELATION_PEACE))
        goto done_talking;
    /* the player's requests */
    CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(nation)));
    CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(other)));
    CALLF(crt_strcat, text, tone);
    if (old_peace) {
        CALLF(message_set_table_string, 2, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
        CALLF(message_set_string, 3, player_name(nation), DS);
    }
    if (usa) {
        CALLF(crt_strcpy, text, PEACE_USA_SECTION);
        CALLF(message_set_string, 0, country_name(other), DS);
        CALLF(message_set_table_string, 1, CALLF(nation_people_name, U16(nation)));
    }
    choice = show(text, other);
    if (choice == 2) {
        int withdraw = 0;
        if (!has_colonies_near)
            show(NOTHING_WITHDRAW_SECTION, other);
        else if (threat && !yields) {
            show(WITHDRAW_SECTION, other);
            withdraw = 1;
        } else {
            int16_t price = S16(S16(S16((data_byte(DIFFICULTY) + 2) * besieged_value) * 25));
            if (mutual)
                price = S16(price << 1);
            if (war_wanted)
                price = S16(price + (price >> 1));
            if (sieged)
                price = S16(price + near_forces * -50);
            if (has_franklin(nation))
                price = S16(price >> 1);
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(other)));
            if (price < 100)
                price = 100;
            if (price > gold_of(selected_record()) || yields)
                show(NOT_WITHDRAW_SECTION, other);
            else {
                set_message_number(0, price);
                int16_t answer = show(MAYBE_WITHDRAW_SECTION, other);
                if (answer == 1) {
                    add_gold(selected_record(), -(int32_t)price);
                    add_gold(nation_record(other), price);
                    withdraw = 1;
                }
                if (answer == 2) {
                    int16_t odds = S16(field_strength(other) + field_strength(nation));
                    if (mutual)
                        odds = S16(odds << 1);
                    if (field_strength(nation) >= S16(CALLF(random_between, 0, U16(odds)))) {
                        show(WITHDRAW_SECTION_2, other);
                        withdraw = 1;
                    } else {
                        CALLF(crt_strcpy, text, WAR_SECTION_2);
                        if (usa)
                            CALLF(crt_strcpy, tone, MANLY_SUFFIX_2);
                        CALLF(crt_strcat, text, tone);
                        great_text(0, LEADER2_SUFFIX_7, other);
                        CALLF(message_set_string, 1, country_name(other), DS);
                        CALLF(music_change_mood, 4);
                        show(text, other);
                        CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
                    }
                }
            }
        }
        if (withdraw) {
            set_data_word(AI_UNKNOWN_1740, 1);
            units_near_colonies_to_europe(saved, other, nation, 0);
        }
    }
    if (choice == 3) {
        if (has_franklin(nation) && CALLF(random_between, 0, 2) == 0)
            threat++;
        price = S16(clamp3(threat, 0, long_divide(gold_of(nation_record(other)), 100)) * 100);
        if (price > 0) {
            set_message_number(0, price);
            show(GIFTS_SECTION, other);
            add_gold(nation_record(other), -(int32_t)price);
            add_gold(selected_record(), price);
        } else if (war_wanted) {
            CALLF(music_change_mood, 4);
            CALLF(nations_remove_relation_flags, U16(nation), U16(other), RELATION_PEACE);
            show(PROVOKE_SECTION_2, other);
        } else
            show(THREATS_SECTION, other);
    }
    if (choice != 4)
        goto done_talking;
    {
        /* war on a third nation, for gold */
        AX = MILITARY_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        CALLF0(message_load);
        FarPointer menu = far_pointer(DX, AX);
        if (far_pointer_is_null(menu))
            goto end;
        int16_t any = 0;
        for (i = 0; i < 12; i++) {
            if (i < EUROPEAN_NATION_COUNT) {
                if (i == nation || i == other || !(relation(nation, i) & RELATION_MET))
                    continue;
            } else {
                /* (the original selects "tribe" i, the nation's number) */
                CALLF(tribe_select, U16(i));
                if (data_byte((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + 3)) & 0x80)
                    continue;
                if (!(relation(nation, i) & RELATION_MET))
                    continue;
            }
            uint16_t name = CALLF(nation_people_name, U16(i));
            CALLF(string_table_entry_far, name);
            CALLF(message_add_element, menu.offset, menu.segment, AX, DX, U16(i + 1));
            any = 1;
        }
        if (!any) {
            call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
            goto end;
        }
        choice = S16(CALLF(message_run, menu.offset, menu.segment));
        call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
        if (choice <= 0)
            goto done_talking;
        int16_t enemy = S16(choice - 1);
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(enemy)));
        if (!(relation(other, enemy) & RELATION_MET)) {
            show(NO_CONTACT_SECTION, other);
            goto done_talking;
        }
        if (!(relation(other, enemy) & RELATION_PEACE)) {
            show(ALREADY_SMITE_SECTION, other);
            goto done_talking;
        }
        int32_t fiftieths = long_divide_long(gold_of(nation_record(nation)), 50);
        if (enemy >= EUROPEAN_NATION_COUNT) {
            CALLF(tribe_select, U16(enemy));
            int32_t product = long_multiply(fiftieths, data_byte((uint16_t)(NATION_STRENGTH + 4 + S16(data_word(SELECTED_TRIBE)))));
            price = S16(clamp3(long_divide(product * 3, 50), 10, 200) * 50);
            if (has_franklin(nation))
                price = S16(price >> 1);
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(enemy)));
            set_message_number(0, price);
            choice = show(SMITE_INDIANS_SECTION, other);
        } else {
            int32_t product = long_multiply((int32_t)(uint16_t)(field_strength(enemy) + attack(enemy)), fiftieths);
            price = S16(clamp3(long_divide(product, 50), 10, 200) * 50);
            if (has_franklin(nation))
                price = S16(price >> 1);
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(enemy)));
            set_message_number(0, price);
            choice = show(SMITE_EUROPE_SECTION, other);
        }
        if (choice != 1)
            goto done_talking;
        if (gold_of(selected_record()) < price) {
            show(UNFORTUNATE_SECTION, other);
            goto done_talking;
        }
        CALLF(nations_remove_relation_flags, U16(other), U16(enemy), RELATION_PEACE);
        if (enemy < EUROPEAN_NATION_COUNT)
            or_byte(relations_byte(enemy, other), 2);
        else
            CALLF(nations_add_relation_flags, U16(other), U16(enemy), 2);
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(other)));
        CALLF(message_set_table_string, 1, CALLF(nation_people_name, U16(enemy)));
        CALLF(music_change_mood, 4);
        show(MERCENARY_SECTION, other);
        add_gold(selected_record(), -(int32_t)price);
        add_gold(nation_record(other), price);
    }
done_talking:
    if (yields)
        or_byte(relations_byte(other, nation), 8);
end:
    SP = saved;
    if (relation(nation, other) & RELATION_PEACE) {
        int16_t turns = S16((6 - data_byte(DIFFICULTY)) * 2);
        if (has_franklin(nation))
            turns = S16(turns >> 1);
        set_data_byte((uint16_t)(nation_record(other) + EUROPEAN_NATION_PEACE_TERM + nation), (uint8_t)turns);
    }
    AX = U16(result);
}
