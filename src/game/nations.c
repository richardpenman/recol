/* Nations (segment 05b3): the 4 European nations' records and the 8 native tribes'. Each holds
 * a byte per other nation for their relations (RELATION_ flags in game.h). */
#include "game.h"
#include "lift.h"
#include "helpers.h"

/* Where the relation of nation `from` with nation `to` is kept. */
static uint16_t relation_offset(int16_t from, int16_t to)
{
    if (from >= EUROPEAN_NATION_COUNT)
        return (uint16_t)(TRIBES + (from - EUROPEAN_NATION_COUNT) * TRIBE_SIZE + TRIBE_RELATIONS + to);
    return (uint16_t)(EUROPEAN_NATIONS + from * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + to);
}

NATIVE_FAR uint16_t nation_relation_native(int16_t from, int16_t to)
{
    return data_byte(relation_offset(from, to));
}

/* (returns the relation) */
NATIVE_FAR uint16_t nation_set_relation_native(int16_t from, int16_t to, uint16_t relation)
{
    set_data_byte(relation_offset(from, to), (uint8_t)relation);
    return relation;
}

/* Whether the European nation has the founding father in its congress: the father's bit (not
 * 0 or 1), 0 for the natives, 1 for "no father" (-1). */
NATIVE_FAR uint16_t nation_has_founding_father_native(int16_t nation, int16_t father)
{
    if (father < 0)
        return 1;
    if (nation >= EUROPEAN_NATION_COUNT)
        return 0;
    return data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FATHERS +
                                  (father >> 3))) &
             (1 << (father & 7));
}

static uint16_t tribe_name(int16_t nation, uint16_t field)
{
    return data_word((uint16_t)(TRIBE_NAMES + (nation - EUROPEAN_NATION_COUNT) * TRIBE_NAMES_SIZE + field));
}

static uint16_t nationality_name(int16_t nation)
{
    return data_word((uint16_t)(NATIONALITY_NAMES + nation * 2));
}

/* Appends the country's name ("England"); "the Netherlands" (or "The" when `capitalized`; the
 * text's first letter is made small otherwise). */
NATIVE_FAR FarPointer text_append_country_name_native(int16_t nation, uint16_t capitalized, uint16_t text)
{
    if (nation == 3) {
        c_text_append_table_string(text, data_word(LABEL_THE));
        c_text_append_space(text);
        if (capitalized == 0) {
            uint8_t first = data_byte(text);
            if (data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)first)) & CTYPE_UPPER)
                set_data_byte(text, (uint8_t)(first + 0x20));
        }
    }
    return c_text_append_table_string(text, data_word((uint16_t)(COUNTRY_NAMES + nation * 2)));
}

/* The nation's people: "English", "Incas"; "Rebels" and "Tories" after the declaration of
 * independence. A string table index. */
NATIVE_FAR uint16_t nation_people_name_native(int16_t nation)
{
    if (nation >= EUROPEAN_NATION_COUNT)
        return tribe_name(nation, TRIBE_NAME_PLURAL);
    if (independence_declared() && nation == (int16_t)data_word(PLAYER_NATION))
        return data_word(LABEL_REBELS);
    if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        return data_word(LABEL_TORIES);
    return nationality_name(nation);
}

/* The nation's adjective: "English", "Inca"; "Rebel" and "Tory" after the declaration. */
NATIVE_FAR uint16_t nation_adjective_native(int16_t nation)
{
    if (nation >= EUROPEAN_NATION_COUNT)
        return tribe_name(nation, TRIBE_NAME_ADJECTIVE);
    if (independence_declared() && nation == (int16_t)data_word(PLAYER_NATION))
        return data_word(LABEL_REBEL);
    if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        return data_word(LABEL_TORY);
    return nationality_name(nation);
}

/* The same without the rebels and tories. */
NATIVE_FAR uint16_t nation_original_people_name_native(int16_t nation)
{
    return nation >= EUROPEAN_NATION_COUNT ? tribe_name(nation, TRIBE_NAME_PLURAL) : nationality_name(nation);
}

NATIVE_FAR uint16_t nation_original_adjective_native(int16_t nation)
{
    return nation >= EUROPEAN_NATION_COUNT ? tribe_name(nation, TRIBE_NAME_ADJECTIVE) : nationality_name(nation);
}

/* The country name the player chose (the tories have the rebels'). A near pointer. */
NATIVE_FAR uint16_t player_country_name_native(int16_t nation)
{
    if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        nation = (int16_t)data_word(PLAYER_NATION);
    return (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME);
}

/* Makes the tribe (0 to 7; others become 0, also in the call's frame, as the original changes its
 * argument) the selected one. Returns its record. */
NATIVE_FAR uint16_t tribe_select_native(int16_t tribe)
{
    set_data_word(SELECTED_TRIBE, (uint16_t)tribe);
    if (tribe < 0 || tribe >= 8) {
        tribe = 0;
        set_arg_far(0, 0);      /* the original changes its argument */
    }
    set_data_word(SELECTED_TRIBE_NATION, (uint16_t)(tribe + EUROPEAN_NATION_COUNT));
    uint16_t record = (uint16_t)(TRIBES + tribe * TRIBE_SIZE);
    set_data_word(SELECTED_TRIBE_RECORD, record);
    return record;
}

/* Makes the village (others than -1 out of range become 0, also in the call's frame) and its tribe
 * the selected ones. Returns the tribe's record (tribe_select's), or the village when it is
 * negative (what the original leaves in AX). */
NATIVE_FAR uint16_t village_select_native(int16_t village)
{
    set_data_word(SELECTED_VILLAGE, (uint16_t)village);
    if (village < 0)
        return (uint16_t)village;
    if (village >= (int16_t)data_word(VILLAGE_COUNT)) {
        village = 0;
        set_arg_far(0, 0);      /* the original changes its argument */
    }
    uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
    set_data_word(SELECTED_VILLAGE_RECORD, record);
    BX = record;
    return c_tribe_select((int16_t)(data_byte((uint16_t)(record + VILLAGE_NATION)) - 4));
}

/* 1 for the nomadic and agrarian tribes, 2 for the Aztecs (level 2), 3 for the Incas. */
NATIVE_FAR uint16_t tribe_settlement_class_native(int16_t tribe)
{
    int level = data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_LEVEL));
    return level <= 1 ? 1 : level == 2 ? 2 : 3;
}

/* Which quarter of 0..100 a percentage is in: 0 to 3. */
NATIVE_FAR uint16_t percent_quarter_native(int16_t percent)
{
    return percent < 25 ? 0 : percent < 50 ? 1 : percent < 75 ? 2 : 3;
}

/* The tribe's alarm at the European nation, in percent. */
NATIVE_FAR uint16_t tribe_alarm_native(int16_t tribe, int16_t european_nation)
{
    return data_word((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_ALARM + european_nation * 2));
}

/* Whether a colonist's specialty is an expert's (not a free colonist, servant, criminal or
 * convert, nor none). */
NATIVE_FAR int16_t specialty_is_expert_native(int16_t specialty)
{
    return !(specialty == NO_SPECIALTY || specialty == FREE_COLONIST || specialty == INDENTURED_SERVANT ||
           specialty == PETTY_CRIMINAL || specialty == INDIAN_CONVERT);
}

static uint16_t gold_offset(int16_t nation)
{
    return (uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_GOLD);
}

static int32_t gold(int16_t nation)
{
    return (int32_t)(data_word(gold_offset(nation)) | (uint32_t)data_word((uint16_t)(gold_offset(nation) + 2)) << 16);
}

NATIVE_FAR int32_t nation_gold_native(int16_t nation)
{
    return gold(nation);
}

static int32_t add_gold(int16_t nation, int32_t amount)
{
    int32_t total = (int32_t)((uint32_t)gold(nation) + (uint32_t)amount);
    if (total < 0)
        total = 0;
    if (total > MAXIMUM_GOLD)
        total = MAXIMUM_GOLD;
    set_data_word(gold_offset(nation), (uint16_t)total);
    set_data_word((uint16_t)(gold_offset(nation) + 2), (uint16_t)((uint32_t)total >> 16));
    return total;
}

/* Adds gold to the nation's treasury (negative: takes), kept within 0 and MAXIMUM_GOLD. */
NATIVE_FAR int32_t nation_add_gold_native(int16_t nation, int32_t amount)
{
    return add_gold(nation, amount);
}

NATIVE_FAR int32_t nation_spend_gold_native(int16_t nation, int32_t amount)
{
    return add_gold(nation, (int32_t)(0u - (uint32_t)amount));
}

/* Adds relation flags between two nations, both ways; a difference between the two ways in those
 * flags is reported (DEBUG.TXT). Returns the first nation's relation. */
NATIVE_FAR uint16_t nations_add_relation_flags_native(int16_t nation, int16_t other, uint16_t flags)
{
    uint16_t forward = c_nation_set_relation(nation, other, c_nation_relation(nation, other) | flags);
    uint16_t backward = c_nation_set_relation(other, nation, c_nation_relation(other, nation) | flags);
    if ((backward & flags) != (flags & forward))
        c_debug_warning(0x202, forward, backward, flags);
    return forward;
}

/* Removes relation flags between two nations, both ways (the same report). */
NATIVE_FAR uint16_t nations_remove_relation_flags_native(int16_t nation, int16_t other, uint16_t flags)
{
    uint16_t forward = c_nation_set_relation(nation, other, c_nation_relation(nation, other) & ~flags);
    uint16_t backward = c_nation_set_relation(other, nation, c_nation_relation(other, nation) & ~flags);
    if ((backward & flags) != (forward & flags))
        c_debug_warning(0x212, forward, backward, flags);
    return forward;
}

/* Appends the nation's gold (text_append_gold) to a text in the data segment. */
NATIVE_FAR FarPointer text_append_nation_gold_native(int16_t nation, uint16_t text)
{
    uint32_t amount = (uint32_t)c_nation_gold(nation);
    return c_text_append_gold(far_pointer(DS, text), (int32_t)amount);
}

/* The same on the status line (status_append_gold). */
NATIVE_FAR FarPointer status_append_nation_gold_native(int16_t nation)
{
    uint32_t amount = (uint32_t)c_nation_gold(nation);
    return c_status_append_gold((int32_t)amount);
}
