/* Nations (segment 05b3): the 4 European nations' records and the 8 native tribes'. Each holds
 * a byte per other nation for their relations (RELATION_ flags in game.h). */
#include "game.h"
#include "lift.h"

/* Where the relation of nation `from` with nation `to` is kept. */
static uint16_t relation_offset(int16_t from, int16_t to)
{
    if (from >= EUROPEAN_NATION_COUNT)
        return (uint16_t)(TRIBES + (from - EUROPEAN_NATION_COUNT) * TRIBE_SIZE + TRIBE_RELATIONS + to);
    return (uint16_t)(EUROPEAN_NATIONS + from * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + to);
}

LIFTED_FAR(nation_relation) /* int (int from, int to) */
{
    AX = data_byte(relation_offset((int16_t)arg_far(0), (int16_t)arg_far(1)));
}

LIFTED_FAR(nation_set_relation) /* int (int from, int to, int relation) */
{
    set_data_byte(relation_offset((int16_t)arg_far(0), (int16_t)arg_far(1)), (uint8_t)arg_far(2));
    AX = arg_far(2);
}

/* Whether the European nation has the founding father in its congress: the father's bit (not
 * 0 or 1), 0 for the natives, 1 for "no father" (-1). */
LIFTED_FAR(nation_has_founding_father) /* int (int nation, int father) */
{
    int16_t nation = (int16_t)arg_far(0), father = (int16_t)arg_far(1);
    if (father < 0)
        AX = 1;
    else if (nation >= EUROPEAN_NATION_COUNT)
        AX = 0;
    else
        AX = data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FATHERS +
                                  (father >> 3))) &
             (1 << (father & 7));
}

static int independence_declared(void) { return data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE; }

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
LIFTED_FAR(text_append_country_name) /* char far *(int nation, int capitalized, char *text) */
{
    int16_t nation = (int16_t)arg_far(0);
    uint16_t text = arg_far(2);
    if (nation == 3) {
        call_far_function(text_append_table_string, 2, text, data_word(LABEL_THE));
        call_far_function(text_append_space, 1, text);
        if (arg_far(1) == 0) {
            uint8_t first = data_byte(text);
            if (data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)first)) & CTYPE_UPPER)
                set_data_byte(text, (uint8_t)(first + 0x20));
        }
    }
    call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(COUNTRY_NAMES + nation * 2)));
}

/* The nation's people: "English", "Incas"; "Rebels" and "Tories" after the declaration of
 * independence. A string table index. */
LIFTED_FAR(nation_people_name) /* int (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    if (nation >= EUROPEAN_NATION_COUNT)
        AX = tribe_name(nation, TRIBE_NAME_PLURAL);
    else if (independence_declared() && nation == (int16_t)data_word(PLAYER_NATION))
        AX = data_word(LABEL_REBELS);
    else if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        AX = data_word(LABEL_TORIES);
    else
        AX = nationality_name(nation);
}

/* The nation's adjective: "English", "Inca"; "Rebel" and "Tory" after the declaration. */
LIFTED_FAR(nation_adjective) /* int (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    if (nation >= EUROPEAN_NATION_COUNT)
        AX = tribe_name(nation, TRIBE_NAME_ADJECTIVE);
    else if (independence_declared() && nation == (int16_t)data_word(PLAYER_NATION))
        AX = data_word(LABEL_REBEL);
    else if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        AX = data_word(LABEL_TORY);
    else
        AX = nationality_name(nation);
}

/* The same without the rebels and tories. */
LIFTED_FAR(nation_original_people_name) /* int (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    AX = nation >= EUROPEAN_NATION_COUNT ? tribe_name(nation, TRIBE_NAME_PLURAL) : nationality_name(nation);
}

LIFTED_FAR(nation_original_adjective) /* int (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    AX = nation >= EUROPEAN_NATION_COUNT ? tribe_name(nation, TRIBE_NAME_ADJECTIVE) : nationality_name(nation);
}

/* The country name the player chose (the tories have the rebels'). A near pointer. */
LIFTED_FAR(player_country_name) /* char *(int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    if (independence_declared() && nation == (int16_t)data_word(TORY_NATION))
        nation = (int16_t)data_word(PLAYER_NATION);
    AX = (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME);
}

/* Makes the tribe (0 to 7; others become 0) the selected one. */
LIFTED_FAR(tribe_select) /* TribeRecord *(int tribe) */
{
    int16_t tribe = (int16_t)arg_far(0);
    set_data_word(SELECTED_TRIBE, (uint16_t)tribe);
    if (tribe < 0 || tribe >= 8) {
        tribe = 0;
        set_arg_far(0, 0);
    }
    set_data_word(SELECTED_TRIBE_NATION, (uint16_t)(tribe + EUROPEAN_NATION_COUNT));
    AX = (uint16_t)(TRIBES + tribe * TRIBE_SIZE);
    set_data_word(SELECTED_TRIBE_RECORD, AX);
}

/* Makes the village (others than -1 out of range become 0) and its tribe the selected ones. */
LIFTED_FAR(village_select) /* (int village) */
{
    int16_t village = (int16_t)arg_far(0);
    set_data_word(SELECTED_VILLAGE, (uint16_t)village);
    if (village < 0)
        return;
    if (village >= (int16_t)data_word(VILLAGE_COUNT)) {
        village = 0;
        set_arg_far(0, 0);
    }
    uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
    set_data_word(SELECTED_VILLAGE_RECORD, record);
    BX = record;
    call_far_function(tribe_select, 1, (uint16_t)(data_byte((uint16_t)(record + VILLAGE_NATION)) - 4));
}

/* 1 for the nomadic and agrarian tribes, 2 for the Aztecs (level 2), 3 for the Incas. */
LIFTED_FAR(tribe_settlement_class) /* int (int tribe) */
{
    int level = data_byte((uint16_t)(TRIBES + (int16_t)arg_far(0) * TRIBE_SIZE + TRIBE_LEVEL));
    AX = level <= 1 ? 1 : level == 2 ? 2 : 3;
}

/* Which quarter of 0..100 a percentage is in: 0 to 3. */
LIFTED_FAR(percent_quarter) /* int (int percent) */
{
    int16_t percent = (int16_t)arg_far(0);
    AX = percent < 25 ? 0 : percent < 50 ? 1 : percent < 75 ? 2 : 3;
}

/* The tribe's alarm at the European nation, in percent. */
LIFTED_FAR(tribe_alarm) /* int (int tribe, int european_nation) */
{
    AX = data_word((uint16_t)(TRIBES + (int16_t)arg_far(0) * TRIBE_SIZE + TRIBE_ALARM +
                              (int16_t)arg_far(1) * 2));
}

/* Whether a colonist's specialty is an expert's (not a free colonist, servant, criminal or
 * convert, nor none). */
LIFTED_FAR(specialty_is_expert) /* int (int specialty) */
{
    int16_t specialty = (int16_t)arg_far(0);
    AX = !(specialty == NO_SPECIALTY || specialty == FREE_COLONIST || specialty == INDENTURED_SERVANT ||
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

LIFTED_FAR(nation_gold) /* long (int nation) */
{
    return_long((uint32_t)gold((int16_t)arg_far(0)));
}

static void add_gold(int16_t nation, int32_t amount)
{
    int32_t total = (int32_t)((uint32_t)gold(nation) + (uint32_t)amount);
    if (total < 0)
        total = 0;
    if (total > MAXIMUM_GOLD)
        total = MAXIMUM_GOLD;
    set_data_word(gold_offset(nation), (uint16_t)total);
    set_data_word((uint16_t)(gold_offset(nation) + 2), (uint16_t)((uint32_t)total >> 16));
    return_long((uint32_t)total);
}

/* Adds gold to the nation's treasury (negative: takes), kept within 0 and MAXIMUM_GOLD. */
LIFTED_FAR(nation_add_gold) /* long (int nation, long amount) */
{
    add_gold((int16_t)arg_far(0), (int32_t)(arg_far(1) | (uint32_t)arg_far(2) << 16));
}

LIFTED_FAR(nation_spend_gold) /* long (int nation, long amount) */
{
    add_gold((int16_t)arg_far(0), -(int32_t)(arg_far(1) | (uint32_t)arg_far(2) << 16));
}

/* Adds relation flags between two nations, both ways; a difference between the two ways in those
 * flags is reported (DEBUG.TXT). Returns the first nation's relation. */
LIFTED_FAR(nations_add_relation_flags) /* int (int nation, int other, int flags) */
{
    uint16_t nation = arg_far(0), other = arg_far(1), flags = arg_far(2);
    uint16_t forward = call_far_function(nation_set_relation, 3, nation, other,
                                         call_far_function(nation_relation, 2, nation, other) | flags);
    uint16_t backward = call_far_function(nation_set_relation, 3, other, nation,
                                          call_far_function(nation_relation, 2, other, nation) | flags);
    if ((backward & flags) != (flags & forward))
        call_far_function(debug_warning, 4, 0x202, forward, backward, flags);
    AX = forward;
}

/* Removes relation flags between two nations, both ways (the same report). */
LIFTED_FAR(nations_remove_relation_flags) /* int (int nation, int other, int flags) */
{
    uint16_t nation = arg_far(0), other = arg_far(1), flags = arg_far(2);
    uint16_t forward = call_far_function(nation_set_relation, 3, nation, other,
                                         call_far_function(nation_relation, 2, nation, other) & ~flags);
    uint16_t backward = call_far_function(nation_set_relation, 3, other, nation,
                                          call_far_function(nation_relation, 2, other, nation) & ~flags);
    if ((backward & flags) != (forward & flags))
        call_far_function(debug_warning, 4, 0x212, forward, backward, flags);
    AX = forward;
}

/* Appends the nation's gold (text_append_gold) to a text in the data segment. */
LIFTED_FAR(text_append_nation_gold) /* char far *(int nation, char *text) */
{
    call_far_function(nation_gold, 1, arg_far(0));
    call_far_function(text_append_gold, 4, arg_far(1), DS, AX, DX);
}

/* The same on the status line (status_append_gold). */
LIFTED_FAR(status_append_nation_gold) /* char far *(int nation) */
{
    call_far_function(nation_gold, 1, arg_far(0));
    call_far_function(status_append_gold, 2, AX, DX);
}
