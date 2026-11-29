/* The natives (overlay 12): a European unit entering a village, and what it does there: speak
 * with the chief, learn a skill, establish or denounce a mission, demand tribute, incite the tribe
 * against another nation. */
#include "natives.h"

static uint16_t adjective(int16_t nation) { return CALLF(nation_adjective, U16(nation)); }
static uint16_t people_name(int16_t nation) { return CALLF(nation_people_name, U16(nation)); }
static int16_t alarm_of(int16_t nation) { return (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)); }
static int16_t quarter_of(int16_t percent) { return (int16_t)CALLF(percent_quarter, U16(percent)); }
static int has_father(int16_t nation, int father) { return CALLF(nation_has_founding_father, U16(nation), U16(father)) != 0; }
static void change_alarm(int16_t nation, int16_t change)
{
    CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(change), 0);
}
static uint8_t specialty_of(int16_t unit) { return unit_byte(unit, UNIT_SPECIALTY); }
static uint16_t village_alarm_field(int16_t nation) { return (uint16_t)(selected_village() + VILLAGE_ALARM + nation * 2); }
static int16_t mission_of_selected(void) { return (int8_t)selected_village_byte(VILLAGE_MISSION); }

/* ---- learning ---- */

/* The skill the selected village teaches (a specialty): drawn from its goods (its own seed, so
 * always the same), fur trapping a scout's skill on some tiles, farming fishing by the sea. With
 * `query` only that; otherwise the unit (a free colonist or servant) learns it, unless the tribe is
 * angry (MAD), the colonist a criminal, convert or expert, the village taught already (a capital
 * teaches again), the tribe slow to trust (SLOW) or the player prefers not to (LATER). */
static int16_t learn(int16_t unit, int16_t nation, int16_t tribe_nation, int16_t query)
{
    int human = human_nation(nation);
    if (human && random_number(0, 3) == 0) {
        CALLF(music_set_next_mood, 5);
        if (data_word(SELECTED_TRIBE) == 0)
            CALLF(music_set_next_mood, 7);
        if (data_word(SELECTED_TRIBE) == 1)
            CALLF(music_set_next_mood, 6);
    }
    CALLF0(selected_village_compute_trade_values);
    CALLF(random_reseed, data_word(RANDOM_RESEED_VALUE));
    uint32_t seed = ((uint32_t)selected_village_byte(VILLAGE_Y) << 8) + selected_village_byte(VILLAGE_X) +
                    (uint32_t)ai_data_long(WORLD_RANDOM_SEED);
    CALLF(random_seed, (uint16_t)seed, (uint16_t)(seed >> 16));
    uint16_t goods = VILLAGE_CARGO_SCORES;
#define GOODS(cargo) (goods + (cargo) * 2)
    set_data_word(GOODS(HORSES), 0);
    uint8_t level = selected_tribe_byte(TRIBE_LEVEL);
    if (level < 1) {
        set_data_word(GOODS(COATS), 0);
        set_data_word(GOODS(ORE), 0);
        set_data_word(GOODS(FOOD), (uint16_t)((int16_t)data_word(GOODS(FOOD)) >> 1));
    }
    if (level < 2) {
        set_data_word(GOODS(CLOTH), 0);
        set_data_word(GOODS(CIGARS), 0);
        set_data_word(GOODS(SILVER), 0);
        set_data_word(GOODS(FOOD), (uint16_t)(data_word(GOODS(FOOD)) - ((int16_t)data_word(GOODS(FOOD)) >> 2)));
    }
    if (level < 3)
        set_data_word(GOODS(RUM), 0);
    if (level == 3)
        set_data_word(GOODS(SILVER), (uint16_t)(data_word(GOODS(SILVER)) + ((int16_t)data_word(GOODS(SILVER)) >> 1)));
    int16_t total = 0;
    for (int cargo = 0; cargo < CARGO_COUNT; cargo++)
        total = (int16_t)(total + data_word(GOODS(cargo)));
    int16_t roll = random_number(1, total);
    int16_t skill = -1;
    do {
        skill++;
        roll = (int16_t)(roll - data_word(GOODS(skill)));
    } while (roll > 0);
#undef GOODS
    if (skill == FURS && (int16_t)(selected_village_byte(VILLAGE_Y) + selected_village_byte(VILLAGE_X)) % 3 == 0)
        skill = SEASONED_SCOUT;
    if (skill == 0) {
        int16_t water = 0;
        for (int16_t tile = 0; tile < COLONY_TILES; tile++) {
            int16_t y = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DY + tile)) + selected_village_byte(VILLAGE_Y));
            int16_t x = (int16_t)((int8_t)data_byte((uint16_t)(COLONY_TILE_DX + tile)) + selected_village_byte(VILLAGE_X));
            if (CALLF(map_is_water, U16(x), U16(y)))
                water++;
        }
        if (random_number(1, 20) < water)
            skill = EXPERT_FISHERMAN;
    }
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    if (query)
        return skill;
    int16_t specialty = (int8_t)specialty_of(unit);
    set_message_string(0, people_name(tribe_nation));
    set_message_string(1, data_word((uint16_t)(JOBS + skill * JOB_SIZE + JOB_NAME)));
    const char *outcome;
    if (quarter_of(alarm_of(nation)) > 1) {
        outcome = "MAD";
        change_alarm(nation, 3);
        if ((CALLF(nation_relation, U16(nation), U16(tribe_nation)) & (RELATION_MET | RELATION_PEACE)) == RELATION_MET)
            return skill;
    } else if (specialty == PETTY_CRIMINAL)
        outcome = "CRIMINAL";
    else if (specialty == INDIAN_CONVERT) {
        show_game_text(TEACH_CONVERT_SECTION);
        return skill;
    } else if (specialty != NO_SPECIALTY && specialty != INDENTURED_SERVANT) {
        set_message_string(1, data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_NAME)));
        outcome = "MASTER";
    } else if ((selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_TAUGHT) &&
               !(selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL))
        outcome = "ALREADY";
    else {
        CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
        if (quarter_of(alarm_of(nation)) > 0) {
            int16_t chance = random_number(1, 1000);
            if ((int16_t)(200 * data_byte(DIFFICULTY) + 100) > chance) {
                outcome = "SLOW";
                goto tell;
            }
        }
        if (human && show_with_leader(LEARN_STAY_SECTION) != 1)
            outcome = "LATER";
        else {
            outcome = "DONE";
            set_unit_byte(unit, UNIT_SPECIALTY, (uint8_t)skill);
            set_selected_village_byte(VILLAGE_FLAGS, (uint8_t)(selected_village_byte(VILLAGE_FLAGS) | VILLAGE_FLAGS_TAUGHT));
        }
    }
tell:
    if (human) {
        char section[16] = "LEARN";
        for (int i = 0; outcome[i]; i++) {
            section[5 + i] = outcome[i];
            section[6 + i] = 0;
        }
        uint16_t text = frame_string(0x34, section);
        show_with_leader(text);
    }
    return skill;
}

static int learn_quiet(int16_t unit, int16_t nation, int16_t query)
{
    return query || (!human_nation(nation) && unit_byte(unit, UNIT_SPECIALTY) != INDIAN_CONVERT);
}

static void unit_learn_from_village_body(void)
{
    return_word((uint16_t)((uint16_t)learn((int16_t)frame_arg(0), (int16_t)frame_arg(1), (int16_t)frame_arg(2), (int16_t)frame_arg(3))));
}

LIFTED_FAR_CHECKED_WHEN(unit_learn_from_village, learn_quiet((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(3)))
/* int (int unit, int nation, int tribe_nation, int query) */
{
    frame_open(0x36, 1);
    unit_learn_from_village_body();
    frame_close();
}

/* ---- speaking with the chief ---- */

/* A scout speaks with the chief (1 when the scout is killed): an alarmed tribe (without de Soto's
 * ... father 6) or a bad roll kills him (the Aztecs are quicker to), else the chief greets him
 * (CHIEFHOWDY: the skill taught and the goods wanted, for a human player), and the first visit
 * may make him a seasoned scout, show the land around or give gold. */
static int16_t speak(int16_t unit, int16_t nation, int16_t tribe_nation)
{
    int seasoned = specialty_of(unit) == SEASONED_SCOUT;
    int16_t alarm = alarm_of(nation);
    int16_t roll = 0;
    if (alarm >= 75)
        goto angry;
    roll = random_number(0, (int16_t)(seasoned * 40 + 100));
    if (alarm >= 25 && (alarm >> 2) >= roll)
        goto angry;
    if (data_word(SELECTED_TRIBE) == 2 &&
        random_number(0, (int16_t)((8 - data_byte(DIFFICULTY)) << seasoned)) == 0)
        goto angry;
    if (human_nation(nation)) {
        int16_t skill = (int16_t)CALLF(unit_learn_from_village, U16(unit), U16(nation), U16(tribe_nation), 1);
        CALLF(unit_trade_with_village, U16(unit), data_word(SELECTED_VILLAGE), U16(-1), U16(tribe_nation));
        uint16_t keys = frame_local(0x12);
        for (int i = 0; i < 16; i++)
            WB(SS, (uint16_t)(keys + i), (uint8_t)i);
        if ((int8_t)selected_village_byte(VILLAGE_LAST_SOLD) >= 0)
            set_data_word((uint16_t)(VILLAGE_CARGO_DEMAND + (int8_t)selected_village_byte(VILLAGE_LAST_SOLD) * 2), 0);
        if ((int8_t)selected_village_byte(VILLAGE_LAST_BOUGHT) >= 0)
            set_data_word((uint16_t)(VILLAGE_CARGO_DEMAND + (int8_t)selected_village_byte(VILLAGE_LAST_BOUGHT) * 2), 0);
        AX = 16;
        call_far_function_popping(sort_keys_with_bytes, 4, VILLAGE_CARGO_DEMAND, DS, keys, SS);
        set_message_string(0, data_word((uint16_t)(JOBS + skill * JOB_SIZE + JOB_EXPERT_NAME)));
        for (int i = 0; i < 3; i++)
            set_message_string((uint16_t)(1 + i), data_word((uint16_t)(CARGO_NAMES + RB(SS, (uint16_t)(keys + 15 - i)) * 2)));
        show_with_leader(CHIEF_HOWDY_SECTION);
    }
    set_message_string(0, adjective(tribe_nation));
    if (roll <= alarm || (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_VISITED))
        goto bored;
    set_selected_village_byte(VILLAGE_FLAGS, (uint8_t)(selected_village_byte(VILLAGE_FLAGS) | VILLAGE_FLAGS_VISITED));
    switch (random_number(1, 3)) {
    case 1:
        if (!seasoned) {
            set_message_string(1, data_word((uint16_t)(SETTLEMENT_NAMES + selected_tribe_byte(TRIBE_LEVEL) * SETTLEMENT_NAMES_SIZE)));
            set_unit_byte(unit, UNIT_SPECIALTY, SEASONED_SCOUT);
            if (human_nation(nation)) {
                show_with_leader(CHIEF_GUIDES_SECTION);
                CALLF(map_view_redraw, 1);
                show_with_advisor(WELL_SEASONED_SECTION, 3);
            }
            return 0;
        }
        /* fall through */
    case 2:
        if (human_nation(nation)) {
            CALLF(map_view_centre_on, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 0);
            show_with_leader(CHIEF_AREA_SECTION);
        }
        AX = (uint16_t)unit;
        DX = 6;
        CALLF0(unit_reveal_map_around);
        if (human_nation(nation)) {
            CALLF(map_view_redraw, 0);
            CALLF0(map_view_dissolve);
            CALLF0(clock_ticks);
            uint32_t until = ((uint32_t)DX << 16 | AX) + 60;
            for (;;) {
                CALLF0(clock_ticks);
                int32_t now_high = (int16_t)DX, until_high = (int16_t)(until >> 16);
                if (now_high > until_high || (now_high == until_high && AX >= (uint16_t)until))
                    break;
            }
        }
        return 0;
    case 3: {
        set_message_string(1, adjective(nation));
        int16_t most = (int16_t)(10 - data_byte(DIFFICULTY));
        int16_t a = random_number(1, most);
        int16_t b = random_number(1, most);
        int16_t c = random_number(1, most);
        int16_t gift = (int16_t)(a + b + c);
        gift = (int16_t)((int16_t)(random_number(1, 6) * gift) << 2);
        gift = (int16_t)((selected_tribe_byte(TRIBE_LEVEL) + 1) * gift);
        CALLF(message_set_number, 0, U16(gift), U16(gift < 0 ? 0xffff : 0));
        if (human_nation(nation))
            show_with_leader(CHIEF_GIFT_SECTION);
        set_nation_gold_long(nation, nation_gold_long(nation) + gift);
        return 0;
    }
    default:
        goto bored;
    }
angry:
    if (has_father(nation, FRANCISCO_CORONADO))
        goto bored;
    set_message_string(0, adjective(tribe_nation));
    if (human_nation(nation)) {
        AX = 0x55;
        CALLF0(sound_command);
        show_with_leader(CHIEF_KILL_SECTION);
    }
    CALLF(unit_delete, U16(unit));
    return 1;
bored:
    set_message_string(1, adjective(nation));
    if (human_nation(nation))
        show_with_leader(CHIEF_BORED_SECTION);
    return 0;
}

static void unit_speak_with_chief_body(void)
{
    return_word((uint16_t)((uint16_t)speak((int16_t)frame_arg(0), (int16_t)frame_arg(1), (int16_t)frame_arg(2))));
}

LIFTED_FAR_CHECKED_WHEN(unit_speak_with_chief, !human_nation((int16_t)arg_far(1))) /* int (int unit, int nation, int tribe_nation) */
{
    frame_open(0x24, 2);
    unit_speak_with_chief_body();
    frame_close();
}

/* ---- missions ---- */

/* A missionary founds a mission (MISSION0 to 3 by how the tribe takes it): the tribe's alarm
 * moves by the nation's missions in the tribe (more with de Sepulveda, less with de las Casas,
 * Pocahontas or for the Dutch ... nation 1) against its present alarm; a Jesuit or de Brebeuf
 * makes it a Jesuit mission. */
static void unit_establish_mission_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1), tribe_nation = (int16_t)frame_arg(2);
    int16_t tribe = (int16_t)data_word(SELECTED_TRIBE), village = (int16_t)data_word(SELECTED_VILLAGE);
    int16_t missions = 0, change;
    for (int16_t other = 0; other < (int16_t)data_word(VILLAGE_COUNT); other++) {
        CALLF(village_select, U16(other));
        if ((int16_t)data_word(SELECTED_TRIBE) == tribe && (selected_village_byte(VILLAGE_MISSION) & 0x0f) == nation)
            missions++;
    }
    CALLF(village_select, U16(village));
    if (has_father(nation, JUAN_DE_SEPULVEDA))
        missions = (int16_t)(missions << 1);
    if (has_father(nation, BARTOLOME_DE_LAS_CASAS))
        missions = (int16_t)(missions >> 1);
    if (has_father(nation, POCAHONTAS))
        missions = (int16_t)(missions >> 1);
    if (nation == 1)
        missions = (int16_t)(missions >> 1);
    int16_t quarter = quarter_of(alarm_of(nation));
    switch (quarter) {
    case 0: change = (int16_t)(missions * 8 - 25); break;
    case 1: change = (int16_t)(missions * 8 - 15); break;
    case 2: change = (int16_t)(missions * 8 - 10); break;
    default: change = (int16_t)(missions * 8 - 5); break;
    }
    if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
        change = (int16_t)(change + (change > 0 ? 8 : change < 0 ? -8 : 0));
    if (change >= -5 && quarter < 1)
        quarter = 1;
    if (change > 0 && quarter < 2)
        quarter = 2;
    if (change >= 10)
        quarter = 3;
    char name[10] = "MISSION0";
    name[7] = (char)(name[7] + (uint8_t)quarter);
    uint16_t section = frame_string(0x28, name);
    int16_t colony = (int16_t)CALLF(colony_find_nearest, selected_village_byte(VILLAGE_X), selected_village_byte(VILLAGE_Y),
                                    U16(nation), U16(-1));
    set_message_string(0, data_word((uint16_t)(MISSION_NATION_NAMES + nation * 2)));
    if (colony >= 0)
        CALLF(message_set_string, 1, U16(COLONIES + colony * COLONY_SIZE + COLONY_NAME), DS);
    else
        set_message_string(1, data_word((uint16_t)(HOME_PORT_NAMES + nation * 2)));
    set_message_string(2, data_word((uint16_t)(SEASON_NAMES + data_word(SEASON) * 2)));
    ai_set_data_long(MESSAGE_NUMBERS, (int16_t)data_word(YEAR));
    set_message_string(3, adjective(tribe_nation));
    if (human_nation(nation)) {
        AX = 0x8024;
        CALLF0(sound_command);
        show_with_advisor(section, 4);
    }
    set_selected_village_byte(VILLAGE_MISSION, (uint8_t)nation);
    if (specialty_of(unit) == JESUIT_MISSIONARY || has_father(nation, JEAN_DE_BREBEUF))
        set_selected_village_byte(VILLAGE_MISSION, (uint8_t)(selected_village_byte(VILLAGE_MISSION) | VILLAGE_MISSION_JESUIT));
    CALLF(unit_delete, U16(unit));
    change_alarm(nation, change);
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(unit_establish_mission, !human_nation((int16_t)arg_far(1))) /* (int unit, int nation, int tribe_nation) */
{
    frame_open(0x38, 0);
    unit_establish_mission_body();
    frame_close();
}

/* A missionary denounces another nation's mission: the weight of each nation's missions and
 * presence in the tribe (Jesuits, capitals and alarm count) decides who keeps it (HERESY0: the
 * denouncer's now, HERESY1: not); the loser's standing with the tribe drops. Not checked: the
 * message is shown whoever denounces. */
static void unit_denounce_heresy_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1), tribe_nation = (int16_t)frame_arg(2);
    int16_t other = selected_village_byte(VILLAGE_MISSION) & 0x0f;
    int16_t village = (int16_t)data_word(SELECTED_VILLAGE);
    int16_t ours = 0, theirs = 0, their_change = 0, our_change = 0;
    uint16_t threat = frame_local(6);
    for (int16_t index = 0; index < (int16_t)data_word(VILLAGE_COUNT); index++) {
        CALLF(village_select, U16(index));
        if (selected_village_byte(VILLAGE_NATION) != (uint8_t)tribe_nation)
            continue;
        int16_t weight = 0;
        int16_t threatening = (int16_t)CALLF(village_most_threatening_nation, U16(index), threat);
        if (threatening == other)
            theirs = (int16_t)(theirs + (int16_t)RW(SS, threat));
        else if (nation == threatening)
            ours = (int16_t)(ours + (int16_t)RW(SS, threat));
        else
            weight = (int16_t)(weight + (int16_t)RW(SS, threat));
        if ((int8_t)selected_village_byte(VILLAGE_MISSION) < 0)
            continue;
        weight = (int16_t)(weight + selected_village_byte(VILLAGE_POPULATION));
        if (selected_village_byte(VILLAGE_MISSION) & VILLAGE_MISSION_JESUIT)
            weight = (int16_t)(weight << 1);
        if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
            weight = (int16_t)(weight << 1);
        /* (the original compares the denouncer's nation with itself: the others' missions count
         * for the defender) */
        if (other == nation)
            ours = (int16_t)(ours + weight);
        else
            theirs = (int16_t)(theirs + weight);
    }
    CALLF(village_select, U16(village));
    int preacher = specialty_of(unit) == 3;
    int jesuit = (selected_village_byte(VILLAGE_MISSION) & VILLAGE_MISSION_JESUIT) != 0;
    uint8_t capital = (uint8_t)(selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL);
    theirs = (int16_t)(theirs + (int16_t)SHL16((uint16_t)alarm_of(other), capital));
    ours = (int16_t)(ours + (int16_t)SAR16((uint16_t)alarm_of(nation), (uint8_t)(1 - capital)));
    our_change = (int16_t)(our_change + quarter_of(ours) + 1);
    their_change = (int16_t)(their_change + quarter_of(theirs) + 1);
    if (capital) {
        theirs = (int16_t)(theirs + random_number(1, 20));
        ours = (int16_t)(random_number(1, 20) + ours);
        their_change = (int16_t)(their_change << 1);
        our_change = (int16_t)(our_change << 1);
    }
    if (preacher) {
        theirs = (int16_t)(theirs << 1);
        their_change = (int16_t)(their_change << 1);
    }
    if (jesuit) {
        ours = (int16_t)(ours << 1);
        our_change = (int16_t)(our_change << 1);
    }
    set_message_string(0, adjective(nation));
    set_message_string(1, adjective(other));
    set_message_string(2, adjective((int16_t)data_word(SELECTED_TRIBE_NATION)));
    if (random_number(1, (int16_t)(ours + theirs)) <= theirs) {
        AX = 0x8024;
        CALLF0(sound_command);
        show_with_advisor(HERESY_WON_SECTION, 4);
        set_selected_village_byte(VILLAGE_MISSION, (uint8_t)nation);
        if (preacher)
            set_selected_village_byte(VILLAGE_MISSION, (uint8_t)(nation | VILLAGE_MISSION_JESUIT));
        our_change = (int16_t)-our_change;
    } else {
        AX = 0x53;
        CALLF0(sound_command);
        show_with_advisor(HERESY_LOST_SECTION, 4);
        their_change = (int16_t)-their_change;
    }
    CALLF(unit_delete, U16(unit));
    change_alarm(other, their_change);
    change_alarm(nation, our_change);
    return_void();
}

LIFTED_FAR_UNCHECKED(unit_denounce_heresy) /* (int unit, int nation, int tribe_nation) */
{
    frame_open(0x20, 1);
    unit_denounce_heresy_body();
    frame_close();
}

/* ---- hostile trade, tribute, incitement ---- */

/* A wagon train or ship trades with a hostile village: it may be destroyed (1), turned away, or
 * allowed to trade. Not checked: the messages are shown whoever trades. */
static void unit_trade_with_hostile_village_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(2), tribe_nation = (int16_t)frame_arg(3);
    int16_t alarm = alarm_of(nation);
    int16_t roll = random_number(0, 500);
    set_message_string(0, adjective(tribe_nation));
    if (roll <= alarm) {
        show_with_advisor(KILL_WAGONS_SECTION, 3);
        CALLF(unit_delete, U16(unit));
        return_word((uint16_t)(1));
        return;
    }
    if ((int16_t)(alarm * 2) >= roll) {
        show_with_leader(MAD_AT_WAGONS_SECTION);
        return_word((uint16_t)(0));
        return;
    }
    show_with_leader(GRUDGE_WAGONS_SECTION);
    CALLF(unit_trade_with_village, U16(unit), frame_arg(1), U16(nation), U16(tribe_nation));
    return_word((uint16_t)(0));
}

LIFTED_FAR_UNCHECKED(unit_trade_with_hostile_village) /* int (int unit, int village, int nation, int tribe_nation) */
{
    frame_open(0x6, 0);
    unit_trade_with_hostile_village_body();
    frame_close();
}

/* A soldier demands tribute: the nation's strength in the region (more for the Spanish ... nation
 * 2 and with Cortes) against the tribe's and its alarm; a refusal (EXTORTLAUGH, EXTORTNO), a poor
 * or already robbed village (EXTORTPOOR), or goods for the nearest colony (EXTORTSTUFF, the
 * village's most plentiful); the alarm rises the more, the more is taken. */
static void unit_demand_tribute_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1), tribe_nation = (int16_t)frame_arg(2);
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    int16_t region = (int16_t)CALLF(map_land_region, U16(x), U16(y));
    int16_t alarm = alarm_of(nation);
    int16_t strength = (int16_t)(data_byte((uint16_t)(REGION_FIELD_STRENGTH + nation * 16 + region)) +
                                 (data_word((uint16_t)(NATION_ATTACK + nation * 2)) >> 1));
    if (nation == 2)
        strength = (int16_t)((strength >> 1) + strength);
    if (has_father(nation, HERNAN_CORTES))
        strength = (int16_t)(strength + (strength >> 1));
    int16_t tribe = (int16_t)data_word(SELECTED_TRIBE);
    int16_t defence = (int16_t)(((data_byte((uint16_t)(NATION_REGION_STRENGTH + (tribe + 4) * 16 + region)) +
                                  (data_byte((uint16_t)(NATION_STRENGTH + 4 + tribe)) >> 1)) << 1) + (alarm >> 1));
    int16_t anger = human_nation(nation) ? (int16_t)(data_byte(DIFFICULTY) + 1) : 1;
    int16_t roll = random_number(0, strength);
    int yields = random_number(0, defence) < roll;
    int16_t colony = (int16_t)CALLF(colony_find_nearest, U16(x), U16(y), U16(nation), U16(region));
    if (colony < 0)
        yields = 0;
    if (!((yields || strength > defence) && alarm < 75)) {
        if (human_nation(nation)) {
            set_message_string(0, adjective(tribe_nation));
            show_with_leader(EXTORT_LAUGH_SECTION);
        }
    } else if (!yields && alarm >= 50) {
        if (human_nation(nation)) {
            set_message_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
            CALLF(message_set_string, 1, U16(PLAYERS + nation * PLAYER_SIZE), DS);
            set_message_string(2, people_name(tribe_nation));
            show_with_leader(EXTORT_NO_SECTION);
        }
    } else if ((selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_ROBBED) || !yields) {
        if (human_nation(nation)) {
            set_message_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
            set_message_string(1, people_name(tribe_nation));
            show_with_leader(EXTORT_POOR_SECTION);
        }
        anger = 0;
    } else {
        anger = (int16_t)(anger << 1);
        set_selected_village_byte(VILLAGE_FLAGS, (uint8_t)(selected_village_byte(VILLAGE_FLAGS) | VILLAGE_FLAGS_ROBBED));
        CALLF0(selected_village_compute_trade_values);
        uint16_t keys = frame_local(0x16);
        for (int i = 0; i < 16; i++)
            WB(SS, (uint16_t)(keys + i), (uint8_t)i);
        AX = 16;
        call_far_function_popping(sort_keys_with_bytes, 4, VILLAGE_CARGO_SCORES, DS, keys, SS);
        int16_t cargo = RB(SS, (uint16_t)(keys + 15));
        CALLF(colony_select, U16(colony));
        int16_t room = (int16_t)CALLF0(selected_colony_storage_capacity);
        uint16_t stored = (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + cargo * 2);
        int16_t amount = (int16_t)(room - (int16_t)data_word(stored));
        int16_t most = (int16_t)((int16_t)data_word((uint16_t)(VILLAGE_CARGO_SCORES + MUSKETS * 2)) * 3 + 10);
        if (most > 100)
            most = 100;
        if (amount > most)
            amount = most;
        if (amount < 10)
            amount = 10;
        set_message_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
        set_message_string(1, people_name(tribe_nation));
        CALLF(message_set_number, 0, U16(amount), U16(amount < 0 ? 0xffff : 0));
        set_message_string(2, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
        CALLF(message_set_string, 3, U16(data_word(SELECTED_COLONY_RECORD) + COLONY_NAME), DS);
        if (human_nation(nation))
            show_with_leader(EXTORT_STUFF_SECTION);
        stored = (uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_GOODS + cargo * 2);
        set_data_word(stored, (uint16_t)(data_word(stored) + amount));
    }
    change_alarm(nation, anger);
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(unit_demand_tribute, !human_nation((int16_t)arg_far(1))) /* (int unit, int nation, int tribe_nation) */
{
    frame_open(0x2a, 1);
    unit_demand_tribute_body();
    frame_close();
}

static int16_t player_relation_known(int16_t tribe_nation)
{
    return (CALLF(nation_relation, U16(tribe_nation), data_word(PLAYER_NATION)) & RELATION_MET) != 0;
}

/* Whether a computer player's incitement fails before the tribe goes to war (INDIANWARFARE,
 * shown whoever incites): the tribe has not met the player or is at war with him already. */
static int incite_quiet(int16_t nation, int16_t tribe_nation)
{
    if (human_nation(nation))
        return 0;
    return !player_relation_known(tribe_nation) || alarm_of((int16_t)data_word(PLAYER_NATION)) >= 75;
}

/* A missionary incites the tribe against another nation (a computer player's: against the
 * player) for a price: the tribe's alarm at the inciter and its strength, less the inciter's
 * missions there (Jesuit ones more), a Jesuit and a capital; at least 500 (the Dutch ... nation 1
 * pay two thirds). The tribe's alarm at the target becomes war. */
static void unit_incite_natives_body(void)
{
    int16_t unit = (int16_t)frame_arg(0), nation = (int16_t)frame_arg(1), tribe_nation = (int16_t)frame_arg(2);
    int32_t factor = (int16_t)(alarm_of(nation) + 75);
    uint16_t tribe = data_word(SELECTED_TRIBE);
    uint8_t villages = data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + tribe));
    int32_t worth = (int16_t)(villages << 3);
    worth += (int16_t)(((data_byte((uint16_t)(NATION_STRENGTH + 4 + tribe)) >> 2) & 0xfe) - villages * 2);
    worth += (int16_t)((int8_t)selected_tribe_byte(TRIBE_MUSKETS) * 2);
    worth += (int16_t)((int8_t)selected_tribe_byte(TRIBE_HORSE_HERDS) * 2);
    int32_t price = (int32_t)((uint32_t)factor * (uint32_t)worth);
    if (nation == 1)
        price = (int32_t)((uint32_t)price << 1) / 3;
    int16_t village = (int16_t)data_word(SELECTED_VILLAGE);
    for (int16_t index = 0; index < (int16_t)data_word(VILLAGE_COUNT); index++) {
        CALLF(village_select, U16(index));
        if (selected_village_byte(VILLAGE_NATION) != (uint8_t)tribe_nation ||
            (selected_village_byte(VILLAGE_MISSION) & 0x0f) != nation)
            continue;
        int32_t discount = selected_village_byte(VILLAGE_MISSION) & VILLAGE_MISSION_JESUIT ? 1000 : 250;
        if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
            discount <<= 1;
        price -= discount;
    }
    CALLF(village_select, U16(village));
    if (specialty_of(unit) == JESUIT_MISSIONARY)
        price -= 1500;
    if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL)
        price -= 500;
    if (price < 500)
        price = 500;
    int16_t target;
    if (human_nation(nation)) {
        if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
            target = (int16_t)data_word(TORY_NATION);
        else {
            set_data_word(MESSAGE_TRIBE, data_word(SELECTED_TRIBE));
            set_message_string(0, adjective(tribe_nation));
            FarPointer menu = load_game_message(WAR_PATH_SECTION);
            if (far_pointer_is_null(menu))
                goto done;
            for (target = 0; target < EUROPEAN_NATION_COUNT; target++)
                if (target != nation && target != (int16_t)data_word(TORY_NATION))
                    add_message_line(menu, table_string(people_name(target)), U16(target + 1));
            target = (int16_t)CALLF(message_run, menu.offset, menu.segment);
            if (target < 1)
                target = 1;
            target--;
            /* (the menu is not freed) */
        }
        if (!(CALLF(nation_relation, U16(tribe_nation), U16(target)) & RELATION_MET)) {
            set_message_string(0, people_name(target));
            show_with_leader(NO_CONTACT_SECTION);
            goto done;
        }
        set_message_string(0, people_name(target));
        CALLF(message_set_number, 0, (uint16_t)price, (uint16_t)((uint32_t)price >> 16));
        if (show_with_leader(WAR_PATH_PRICE_SECTION) != 1)
            goto done;
        if (nation_gold_long(nation) < price) {
            show_with_leader(UNFORTUNATE_SECTION);
            goto done;
        }
        if (alarm_of(target) >= 75) {
            set_message_string(0, people_name(target));
            show_with_leader(ALREADY_SMITE_SECTION);
            goto done;
        }
    } else {
        target = (int16_t)data_word(PLAYER_NATION);
        if (!(CALLF(nation_relation, U16(tribe_nation), U16(target)) & RELATION_MET))
            goto done;
        if (alarm_of(target) >= 75)
            goto done;
        if (nation_gold_long(nation) < price)
            goto done;
    }
    set_message_string(0, adjective(tribe_nation));
    set_message_string(1, adjective(nation));
    set_message_string(2, people_name(tribe_nation));
    set_message_string(3, adjective(target));
    show_with_advisor(INDIAN_WARFARE_SECTION, 1);
    change_alarm(target, 100);
    set_nation_gold_long(nation, nation_gold_long(nation) - price);
done:
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(unit_incite_natives, incite_quiet((int16_t)arg_far(1), (int16_t)arg_far(2)))
/* (int unit, int nation, int tribe_nation) */
{
    frame_open(0x14, 1);
    unit_incite_natives_body();
    frame_close();
}

/* ---- entering a village ---- */

static int is_ship(int16_t unit) { return is_ship_type(unit_type_of(unit)); }

/* Whether a unit entering a village goes on without the player: a computer player's land unit,
 * not a missionary (who may denounce or incite, with messages shown to all). */
static int entering_quiet(int16_t unit)
{
    return !human_nation((int16_t)unit_nation_of(unit)) && !is_ship(unit) && unit_type_of(unit) != MISSIONARY;
}

static void add_label_line(FarPointer menu, int label, uint16_t line)
{
    add_message_line(menu, table_string(data_word((uint16_t)(VILLAGE_ACTION_LABELS + label * 2))), line);
}

/* A unit enters the village at x, y: a ship from a tribe it knows and that is calm trades, a
 * human player chooses what to do from a menu (VILLAGE and the tribe's mood), a computer player's
 * unit does what its kind does (a missionary founds, denounces or incites, a soldier attacks, a
 * scout speaks, a wagon train trades, a free colonist learns). 2 when units were created or
 * removed (or the action asks), otherwise 1 (the unit's moves used up) or 0 (an attack). */
static void unit_enter_village_body(void)
{
    int16_t unit = (int16_t)frame_arg(0);
    int16_t result = 1, armed = 0, choice = 0;
    int16_t units = (int16_t)data_word(UNIT_COUNT);
    int16_t village = (int16_t)CALLF(village_at, frame_arg(1), frame_arg(2));
    CALLF(village_select, U16(village));
    int16_t nation = (int16_t)unit_nation_of(unit);
    int16_t tribe_nation = selected_village_byte(VILLAGE_NATION);
    int16_t alarm = (int16_t)CALLF(tribe_alarm, U16(tribe_nation - 4), U16(nation));
    int16_t village_anger = (int16_t)data_word(village_alarm_field(nation));
    if (human_nation(nation) && data_word(BACKGROUND_MUSIC_ON) == 0)
        CALLF(music_change_mood, tribe_music_mood());
    uint8_t type = unit_type_of(unit);
    if (is_ship_type(type)) {
        if (!(CALLF(nation_relation, U16(nation), U16(tribe_nation)) & RELATION_MET)) {
            show_game_text(DONT_KNOW_SHIPS_SECTION);
            goto end;
        }
        if (alarm >= 75 || village_anger >= 0x40) {
            set_message_string(0, adjective(tribe_nation));
            show_with_leader(MAD_AT_SHIPS_SECTION);
            goto end;
        }
    }
    if (!human_nation(nation)) {
        switch (type) {
        case MISSIONARY:
            if (alarm_of((int16_t)data_word(PLAYER_NATION)) < 75 &&
                (CALLF(nation_relation, data_word(PLAYER_NATION), U16(tribe_nation)) & RELATION_MET) &&
                data_byte((uint16_t)(NATION_RANKS + nation)) < data_byte((uint16_t)(NATION_RANKS + data_word(PLAYER_NATION))) &&
                nation_gold_long(nation) >= 1500) {
                if (random_number(0, 4) != 0 || mission_of_selected() >= 0) {
                    choice = 7;
                    break;
                }
            }
            if (mission_of_selected() < 0)
                choice = 3;
            else if ((mission_of_selected() & 0x0f) == nation)
                goto end;
            else
                choice = 4;
            break;
        case SOLDIER:
        case DRAGOON:
        case ARTILLERY:
            CALLF(map_land_region, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
            choice = 9;
            break;
        case SCOUT:
            choice = 6;
            break;
        case WAGON_TRAIN:
            choice = 1;
            break;
        default:
            if ((int16_t)CALLF(unit_job, U16(unit)) < 0)
                goto end;
            if (specialty_of(unit) != NO_SPECIALTY && specialty_of(unit) != INDENTURED_SERVANT)
                goto end;
            if (alarm >= 75)
                goto end;
            choice = 5;
            break;
        }
    } else {
        CALLF(first_event_show, 7);
        set_message_string(0, data_word((uint16_t)(SETTLEMENT_NAMES + selected_tribe_byte(TRIBE_LEVEL) * SETTLEMENT_NAMES_SIZE)));
        set_message_string(1, people_name(tribe_nation));
        const char *mood;
        if (alarm >= 75)
            mood = "VILLAGEWAR";
        else if (alarm >= 50)
            mood = "VILLAGEBAD";
        else if (alarm >= 25 || (int16_t)data_word(village_alarm_field(nation)) >= 0x80)
            mood = "VILLAGEMEDIUM";
        else if (data_word(SELECTED_TRIBE) == 2)
            mood = "VILLAGESAVAGE";
        else
            mood = "VILLAGEHAPPY";
        if (alarm >= 50)
            CALLF(music_change_mood, tribe_music_mood());
        uint16_t section = frame_string(0x52, mood);
        FarPointer menu = load_game_message(section);
        if (far_pointer_is_null(menu))
            goto end;
        uint8_t attack = unit_type_byte(type, UNIT_TYPE_ATTACK);
        if (type == WAGON_TRAIN || is_ship_type(type))
            add_label_line(menu, alarm < 75 ? 0 : 1, alarm < 75 ? 1 : 2);
        if (type == SCOUT)
            add_label_line(menu, 5, 6);
        if (!is_ship_type(type) && attack > 1) {
            add_label_line(menu, 8, 9);
            armed = 1;
        }
        if (CALLF(nation_relation, U16(nation), U16(tribe_nation)) & RELATION_PEACE) {
            if (type == MISSIONARY) {
                if (mission_of_selected() < 0)
                    add_label_line(menu, 2, 3);
                else if ((mission_of_selected() & 0x0f) != nation) {
                    uint16_t format = frame_local(0xb8);
                    FarPointer label = table_string(data_word((uint16_t)(VILLAGE_ACTION_LABELS + 3 * 2)));
                    CALLF(crt_far_strcpy, section, SS, label.offset, label.segment);
                    FarPointer people = table_string(people_name(mission_of_selected() & 0x0f));
                    CALLF(crt_sprintf, format, section, people.offset, people.segment);
                    add_message_line(menu, far_pointer(SS, format), 4);
                }
                add_label_line(menu, 6, 7);
            } else {
                if ((int16_t)CALLF(unit_job, U16(unit)) >= 0 && attack < 2 && type != SCOUT &&
                    (int16_t)CALLF(unit_job, U16(unit)) != INDIAN_CONVERT)
                    add_label_line(menu, 4, 5);
                if (attack != 0 && !is_ship_type(type))
                    add_label_line(menu, 7, 8);
            }
        }
        if (!armed && attack != 0 && !is_ship_type(type))
            add_label_line(menu, 8, 9);
        add_label_line(menu, 9, 10);
        choice = (int16_t)CALLF(message_run, menu.offset, menu.segment);
        call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
    }
    switch (choice) {
    case 1:
        CALLF(unit_trade_with_village, U16(unit), U16(village), U16(nation), U16(tribe_nation));
        break;
    case 2:
        if (CALLF(unit_trade_with_hostile_village, U16(unit), U16(village), U16(nation), U16(tribe_nation)))
            result = 2;
        break;
    case 3:
        result = 2;
        CALLF(unit_establish_mission, U16(unit), U16(nation), U16(tribe_nation));
        break;
    case 4:
        CALLF(unit_denounce_heresy, U16(unit), U16(nation), U16(tribe_nation));
        break;
    case 5:
        CALLF(unit_learn_from_village, U16(unit), U16(nation), U16(tribe_nation), 0);
        break;
    case 6:
        if (CALLF(unit_speak_with_chief, U16(unit), U16(nation), U16(tribe_nation)))
            result = 2;
        break;
    case 7:
        CALLF(unit_incite_natives, U16(unit), U16(nation), U16(tribe_nation));
        break;
    case 8:
        CALLF(unit_demand_tribute, U16(unit), U16(nation), U16(tribe_nation));
        break;
    case 9:
        CALLF(nations_add_relation_flags, U16(nation), U16(tribe_nation), 4);
        result = 0;
        break;
    default:
        break;
    }
end:
    CALLF(map_view_redraw, 1);
    if ((int16_t)data_word(UNIT_COUNT) != units) {
        return_word((uint16_t)(2));
        return;
    }
    if (result == 1)
        CALLF(unit_use_up_moves, U16(unit));
    return_word((uint16_t)((uint16_t)result));
}

LIFTED_FAR_CHECKED_WHEN(unit_enter_village, entering_quiet((int16_t)arg_far(0))) /* int (int unit, int x, int y) */
{
    frame_open(0xba, 1);
    unit_enter_village_body();
    frame_close();
}
