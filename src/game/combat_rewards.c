/* Combat (overlay 16): the rewards of battle. A soldier or dragoon who wins may be promoted
 * (veteran, or Continental after independence); treasure is cashed, the King taking his share
 * unless his galleons are bypassed by independence. */
#include "combat.h"

/* What a colonist's specialty becomes on promotion: a veteran soldier (after independence a
 * veteran becomes a Continental: -1), a criminal a servant, a servant a free colonist; converts
 * stay converts. */
static int16_t promoted_specialty(int16_t specialty)
{
    int16_t promoted = VETERAN_SOLDIER;
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && specialty == VETERAN_SOLDIER)
        promoted = -1;
    if (specialty == PETTY_CRIMINAL)
        promoted = INDENTURED_SERVANT;
    if (specialty == INDENTURED_SERVANT)
        promoted = NO_SPECIALTY;
    if (specialty == INDIAN_CONVERT)
        promoted = INDIAN_CONVERT;
    return promoted;
}

LIFTED_FAR(specialty_after_promotion) /* int (int specialty) */
{
    AX = (uint16_t)promoted_specialty((int16_t)arg_far(0));
}

/* (Called by unit_attack after a village destroyed for treasure: does nothing.) */
LIFTED_FAR(nation_empty_hook) /* void (int nation) */
{
    return_nothing();
}

/* After a won battle, a soldier or dragoon may be promoted: the odds are the enemy's strength
 * against both strengths (George Washington: always), the difficulty favouring a human player;
 * criminals and servants are promoted less. Experts other than veterans are not promoted, veterans
 * only to Continentals after independence when the player's nation allows it. A human player is
 * told. */
static void try_promote(int16_t unit, int16_t own, int16_t enemy)
{
    if (unit_type_of(unit) != SOLDIER && unit_type_of(unit) != DRAGOON)
        return;
    if (unit_byte(unit, UNIT_SPECIALTY) == VETERAN_SOLDIER) {
        if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE))
            return;
        if (!(data_byte(nation_field((int16_t)data_word(PLAYER_NATION), EUROPEAN_NATION_FLAGS)) &
              COMBAT_NATION_CONTINENTAL_ARMY))
            return;
    } else if (CALLF(specialty_is_expert, U16((int8_t)unit_byte(unit, UNIT_SPECIALTY))))
        return;
    int16_t odds = (int16_t)(enemy + own);
    int16_t nation = (int16_t)unit_nation_of(unit);
    if (is_human(nation))
        odds = (int16_t)(odds + data_byte(DIFFICULTY));
    else
        odds = (int16_t)(odds - data_byte(DIFFICULTY));
    int16_t specialty = (int8_t)unit_byte(unit, UNIT_SPECIALTY);
    if (specialty == PETTY_CRIMINAL)
        odds = (int16_t)(odds - 10);
    if (specialty == INDENTURED_SERVANT)
        odds = (int16_t)(odds - 5);
    if (!has_father(unit_nation_of(unit), GEORGE_WASHINGTON) && random_number(1, odds) > enemy)
        return;
    int16_t promoted = (int16_t)CALLF(specialty_after_promotion, U16(specialty));
    if (promoted == specialty)
        return;
    if (promoted < 0) {
        if (!is_human((int16_t)unit_nation_of(unit)))
            return;
        set_unit_byte(unit, UNIT_TYPE, unit_type_of(unit) == SOLDIER ? CONTINENTAL_ARMY : CONTINENTAL_CAVALRY);
    } else
        set_unit_byte(unit, UNIT_SPECIALTY, (uint8_t)promoted);
    if (!is_human((int16_t)unit_nation_of(unit)))
        return;
    set_table_string(0, unit_type_name(unit_type_of(unit)));
    if (promoted < 0)
        show_advisor(COMBAT_CONTINENTAL_SECTION, ADVISOR_MILITARY);
    else if (promoted == VETERAN_SOLDIER)
        show_advisor(COMBAT_VETERAN_SECTION, ADVISOR_MILITARY);
    else {
        set_table_string(1, CALLF(expert_name, U16(specialty)));
        set_table_string(2, CALLF(expert_name, U16(promoted)));
        show_advisor(COMBAT_VALOR_SECTION, ADVISOR_MILITARY);
    }
}

LIFTED_FAR_CHECKED_WHEN(unit_try_promote, !is_human((int16_t)(unit_byte((int16_t)arg_far(0), UNIT_NATION) & 0x0f)))
/* void (int unit, int own_strength, int enemy_strength) */
{
    int16_t unit = (int16_t)arg_far(0), own = (int16_t)arg_far(1), enemy = (int16_t)arg_far(2);
    uint16_t entry = frame_open(0x0a);
    try_promote(unit, own, enemy);
    SP = entry;
    return_nothing();
}

/* A treasure train reaches a colony with a port (or Europe): after independence it is all the
 * nation's; before, the King's galleons carry it for a share (the tax rate, at least 50% + 5% per
 * difficulty level and twice the tax without Hernan Cortes, 90% at most), if the player accepts. */
LIFTED_FAR_UNCHECKED(unit_cash_treasure) /* void (int unit, int nation) */
{
    int16_t unit = (int16_t)arg_far(0), nation = (int16_t)arg_far(1);
    uint16_t saved = frame_open(0x64);
    uint16_t section = frame_local(saved, 0x50);
    uint16_t amount = (uint16_t)(100 * unit_byte(unit, UNIT_SPECIALTY));
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
        set_message_number(0, amount);
        show_advisor(COMBAT_CASHTREASURE_SECTION, ADVISOR_FOREIGN);
        CALLF(music_event_mood, 2);
    } else {
        set_table_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
        set_message_string(1, (uint16_t)(PLAYERS + nation * PLAYER_SIZE));
        CALLF(message_set_country_name, 2, 0, U16(nation));
        int16_t tax = (int8_t)data_byte(nation_field(nation, EUROPEAN_NATION_TAX_RATE));
        set_message_number(0, tax);
        CALLF(crt_strcpy, section, COMBAT_KINGGALLEON_SECTION);
        CALLF(crt_strcat, section, has_father(nation, HERNAN_CORTES) ? COMBAT_KINGGALLEON_CORTES : COMBAT_KINGGALLEON_OTHERS);
        CALLF(music_play_track, 0x3e);
        BX = section;
        if (CALLF0(message_show_game_text) != 1) {
            SP = saved;
            return;
        }
        int16_t share = (int8_t)data_byte(nation_field(nation, EUROPEAN_NATION_TAX_RATE));
        if (!has_father(nation, HERNAN_CORTES)) {
            int16_t least = (int16_t)((data_byte(DIFFICULTY) + 10) * 5);
            share = (int16_t)(share * 2);
            if (least >= share)
                share = least;
        }
        if (share > 90)
            share = 90;
        int32_t cut = (int32_t)amount * share / 100;
        set_message_number(0, amount);
        set_message_number(1, share);
        amount = (uint16_t)(amount - (uint16_t)cut);
        set_message_number(2, amount);
        set_table_string(0, adjective(nation));
        set_table_string(1, data_word((uint16_t)(HOME_PORT_NAMES + nation * 2)));
        CALLF(music_event_mood, 2);
        show_advisor(COMBAT_LOOTCASH_SECTION, ADVISOR_FOREIGN);
        uint16_t fund = nation_field(nation, EUROPEAN_NATION_ROYAL_FUND);
        set_data_long(fund, data_long(fund) + cut);
    }
    uint16_t gold = nation_field(nation, EUROPEAN_NATION_GOLD);
    set_data_long(gold, data_long(gold) + amount);
    uint16_t income = nation_field(nation, EUROPEAN_NATION_TRADE_INCOME);
    set_data_long(income, data_long(income) + amount);
    CALLF(unit_delete, U16(unit));
    SP = saved;
}
