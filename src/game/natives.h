/* The natives (overlay 12): helpers shared by the src/game/natives*.c files. */
#ifndef RECOL_NATIVES_H
#define RECOL_NATIVES_H

#include "ai.h"

static inline uint16_t village_record(int16_t village) { return (uint16_t)(VILLAGES + village * VILLAGE_SIZE); }
static inline uint8_t village_byte(int16_t village, uint16_t field)
{
    return data_byte((uint16_t)(village_record(village) + field));
}
static inline void set_village_byte(int16_t village, uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(village_record(village) + field), value);
}
static inline uint16_t tribe_record(int16_t tribe) { return (uint16_t)(TRIBES + tribe * TRIBE_SIZE); }

/* The selected village's and tribe's records (village_select, tribe_select). */
static inline uint16_t selected_village(void) { return data_word(SELECTED_VILLAGE_RECORD); }
static inline uint8_t selected_village_byte(uint16_t field) { return data_byte((uint16_t)(selected_village() + field)); }
static inline void set_selected_village_byte(uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(selected_village() + field), value);
}
static inline uint16_t selected_tribe(void) { return data_word(SELECTED_TRIBE_RECORD); }
static inline uint8_t selected_tribe_byte(uint16_t field) { return data_byte((uint16_t)(selected_tribe() + field)); }
static inline void set_selected_tribe_byte(uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(selected_tribe() + field), value);
}

static inline int16_t random_number(int16_t low, int16_t high)
{
    return (int16_t)CALLF(random_between, U16(low), U16(high));
}

/* The result (none, a word), and no 32-bit or byte result left claimed by a callee replacement. */
static inline void return_void(void)
{
    return_nothing();
    lift_result_long = 0;
    lift_result_byte = 0;
}
static inline void return_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
}

/* The original's stack frame (enter locals, 0 and the registers it saves), so that the calls
 * made from the replacement find the stack where the original's do (callees that read locals they
 * have not set see the same); its arguments and locals (bp - offset) are reached through BP. */
static inline void frame_open(uint16_t locals, int saved_registers)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - locals - 2 * saved_registers);
}
static inline void frame_close(void)
{
    SP = BP;
    BP = POP();
}
static inline uint16_t frame_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline uint16_t frame_local(uint16_t offset) { return (uint16_t)(BP - offset); }
/* A string written to the local at bp - offset (a GAME.TXT section's name built from parts): its
 * near pointer. */
static inline uint16_t frame_string(uint16_t offset, const char *text)
{
    uint16_t buffer = frame_local(offset);
    uint16_t i = 0;
    do
        WB(SS, (uint16_t)(buffer + i), (uint8_t)text[i]);
    while (text[i++]);
    return buffer;
}

/* Whether the nation is a human player's (as the game asks: below 4, the player's control 0). */
static inline int human_nation(int16_t nation) { return nation < EUROPEAN_NATION_COUNT && is_human_player(nation); }

static inline void set_message_string(uint16_t slot, uint16_t table_index)
{
    CALLF(message_set_table_string, slot, table_index);
}
static inline int16_t show_with_leader(uint16_t section)
{
    return (int16_t)CALLF(message_show_with_tribe_leader, section, data_word(SELECTED_TRIBE));
}
static inline int16_t show_with_advisor(uint16_t section, uint16_t advisor)
{
    return (int16_t)CALLF(message_show_with_advisor, section, advisor);
}
static inline void show_game_text(uint16_t section)
{
    BX = section;
    CALLF0(message_show_game_text);
}
static inline FarPointer load_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    CALLF0(message_load);
    return far_pointer(DX, AX);
}
static inline FarPointer table_string(uint16_t index)
{
    CALLF(string_table_entry_far, index);
    return far_pointer_result();
}
static inline void add_message_line(FarPointer message, FarPointer text, uint16_t line)
{
    CALLF(message_add_element, message.offset, message.segment, text.offset, text.segment, line);
}
static inline int32_t nation_gold_long(int16_t nation)
{
    return ai_data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD));
}
static inline void set_nation_gold_long(int16_t nation, int32_t gold)
{
    ai_set_data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD), gold);
}
/* The mood of the music for the selected tribe (music_change_mood, music_set_next_mood). */
static inline uint16_t tribe_music_mood(void)
{
    return data_word(SELECTED_TRIBE) == 0 ? 7 : data_word(SELECTED_TRIBE) == 1 ? 6 : 5;
}

/* GAME.TXT sections (their names in the data segment). */
enum {
    INDIAN_BURN_SECTION = 0x14c8,       /* "INDIANBURN" */
    EXTINCT_SECTION = 0x14d4,           /* "EXTINCT" */
    INDIAN_SURPRISE_SECTION = 0x14dc,   /* "INDIANSURPRISE" */
    TORY_TRIBE_SECTION = 0x14f6,        /* "INDIANGRUDGE" */
    TRADE_DEBUG_FORMAT = 0x154b,        /* "%Fs %d %d" (a debug list) */
    HERESY_WON_SECTION = 0x153b,        /* "HERESY0" */
    HERESY_LOST_SECTION = 0x1543,       /* "HERESY1" */
    KILL_WAGONS_SECTION = 0x15c3,       /* "KILLWAGONS" */
    MAD_AT_WAGONS_SECTION = 0x15ce,     /* "MADATWAGONS" */
    GRUDGE_WAGONS_SECTION = 0x15da,     /* "GRUDGEWAGONS" */
    TEACH_CONVERT_SECTION = 0x15f4,     /* "TEACHCONVERT" */
    LEARN_STAY_SECTION = 0x1615,        /* "LEARNSTAY" */
    CHIEF_HOWDY_SECTION = 0x1630,       /* "CHIEFHOWDY" */
    CHIEF_GUIDES_SECTION = 0x163b,      /* "CHIEFGUIDES" */
    WELL_SEASONED_SECTION = 0x1647,     /* "WELLSEASONED" */
    CHIEF_AREA_SECTION = 0x1654,        /* "CHIEFAREA" */
    CHIEF_GIFT_SECTION = 0x165e,        /* "CHIEFGIFT" */
    CHIEF_KILL_SECTION = 0x1668,        /* "CHIEFKILL" */
    CHIEF_BORED_SECTION = 0x1672,       /* "CHIEFBORED" */
    EXTORT_LAUGH_SECTION = 0x167d,      /* "EXTORTLAUGH" */
    EXTORT_NO_SECTION = 0x1689,         /* "EXTORTNO" */
    EXTORT_POOR_SECTION = 0x1692,       /* "EXTORTPOOR" */
    EXTORT_STUFF_SECTION = 0x169d,      /* "EXTORTSTUFF" */
    WAR_PATH_SECTION = 0x16a9,          /* "INDIANWARPATH" */
    NO_CONTACT_SECTION = 0x16b7,        /* "NOCONTACT" */
    WAR_PATH_PRICE_SECTION = 0x16c1,    /* "INDIANWARPATH2" */
    UNFORTUNATE_SECTION = 0x16d0,       /* "UNFORTUNATE" */
    ALREADY_SMITE_SECTION = 0x16dc,     /* "ALREADYSMITE" */
    INDIAN_WARFARE_SECTION = 0x16e9,    /* "INDIANWARFARE" */
    DONT_KNOW_SHIPS_SECTION = 0x16f7,   /* "DONTKNOWSHIPS" */
    MAD_AT_SHIPS_SECTION = 0x1705,      /* "MADATSHIPS" */
};

/* Data of the natives' code. */
enum {
    /* words: string table indices of the lines of the menu shown entering a village: trade,
       hostile trade, establish a mission, denounce (a format for the mission's people), learn,
       speak with the chief, incite, demand tribute, attack, leave */
    VILLAGE_ACTION_LABELS = 0x932a,
    /* per tribe level 3 words: string table indices; the first the settlements' name */
    SETTLEMENT_NAMES = 0x9634,
    SETTLEMENT_NAMES_SIZE = 6,
    /* a word per European nation: string table indices (MISSION0's first string) */
    MISSION_NATION_NAMES = 0x97f8,
};

#endif
