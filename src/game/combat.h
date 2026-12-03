/* Combat (overlay 16): helpers shared by the src/game/combat*.c files. */
#ifndef RECOL_COMBAT_H
#define RECOL_COMBAT_H

#include "helpers.h"

/* GAME.TXT's sections of the battles' messages (their names in the data segment). */
enum {
    COMBAT_PICKACARGO_SECTION = 0x1b08, COMBAT_LOOTCAPTURE_SECTION = 0x1b13, COMBAT_WAGONCAPTURE_SECTION = 0x1b1f,
    COMBAT_COLONISTCAPTURE2_SECTION = 0x1b2c, COMBAT_COLONISTCAPTURE_SECTION = 0x1b3d, COMBAT_DEMOTE_SECTION = 0x1b4d,
    COMBAT_ARTILLERY_SECTION = 0x1b54, COMBAT_ARTILLERY2_SECTION = 0x1b5e, COMBAT_CARGOCAPTURE_SECTION = 0x1b69,
    COMBAT_SHIPDAMAGE_SECTION = 0x1b76, COMBAT_SHIPSUNK_SECTION = 0x1b81, COMBAT_RAIDWREAK_SECTION = 0x1b8a,
    COMBAT_RAIDSTORES_SECTION = 0x1b94, COMBAT_RAIDBURN_SECTION = 0x1b9f, COMBAT_RAIDSHIP_SECTION = 0x1ba8,
    COMBAT_RAIDGOLD_SECTION = 0x1bb1, COMBAT_RAIDNOTHING_SECTION = 0x1bba, COMBAT_CONTINENTAL_SECTION = 0x1bc6,
    COMBAT_VETERAN_SECTION = 0x1bd2, COMBAT_VALOR_SECTION = 0x1bda, COMBAT_CASHTREASURE_SECTION = 0x1be0,
    COMBAT_KINGGALLEON_SECTION = 0x1bed,       /* "KINGGALLEON", then "3" or "2" appended (Cortes) */
    COMBAT_KINGGALLEON_CORTES = 0x1bf9, COMBAT_KINGGALLEON_OTHERS = 0x1bfb,
    COMBAT_LOOTCASH_SECTION = 0x1bfd, COMBAT_HALF_SECTION = 0x1c06, COMBAT_EVASIVE_SECTION = 0x1c0b,
    COMBAT_EUROPEWIN_SECTION = 0x1c13, COMBAT_EUROPELOSE_SECTION = 0x1c1d, COMBAT_BURNED_SECTION = 0x1c28,
    COMBAT_BURNED2_SECTION = 0x1c2f, COMBAT_BURNED3_SECTION = 0x1c37, COMBAT_HOWTOWIN_SECTION = 0x1c3f,
    COMBAT_CAPTURED3_SECTION = 0x1c48, COMBAT_CAPTURED_SECTION = 0x1c52, COMBAT_CAPTURED2_SECTION = 0x1c5b,
    COMBAT_INDIANBURNCOLONY_SECTION = 0x1c65, COMBAT_INDIANBURNCOLONY2_SECTION = 0x1c76,
    COMBAT_INDIANWINCOLONY_SECTION = 0x1c88, COMBAT_INDIANWINCOLONY2_SECTION = 0x1c98,
    COMBAT_INDIANWIN0_SECTION = 0x1ca9,        /* "INDIANWIN0": the digit (offset 9) is the horses or
                                           muskets the braves took (1, 2) */
    COMBAT_INDIANLOSE_SECTION = 0x1cb4, COMBAT_INDIANSLAVES_SECTION = 0x1cbf, COMBAT_LOOT_SECTION = 0x1ccc,
    COMBAT_LOOT2_SECTION = 0x1cd1, COMBAT_INDIANBOW_SECTION = 0x1cd7,
    COMBAT_BAD_DEFENSE_TEXT = 0x1ce1,          /* "Bad defense" (debug_warning) */
};

/* The advisors beside the messages (message_show_with_advisor). */
enum { ADVISOR_NONE = 0, ADVISOR_MILITARY = 1, ADVISOR_FOREIGN = 2, ADVISOR_INDIAN = 3, ADVISOR_COLONY = 5 };

/* Combat data (names local to combat*.c; some less certain). */
enum {
    COMBAT_ATTACK_FLAGS = 0x8d00,       /* words of flags combat_show_analysis lists: the attack's */
    COMBAT_ATTACK_FLAGS_2 = 0xa156,     /* modifiers, then the defence's (DEFENCE_BONUS_FLAGS: */
    COMBAT_DEFENCE_FLAGS = 0x8d02,      /* unit_defence_strength sets its own) */
    COMBAT_DEFENCE_FLAGS_2 = 0xa158,
    COMBAT_ATTACK_BONUS = 0x8d04,       /* word: added (in quarters) to the attack: unit_combat_strength's */
    COMBAT_ANALYSIS_X = 0x1b04,         /* words: where combat_show_analysis shows its box (-1) */
    COMBAT_ANALYSIS_Y = 0x1b06,
    COMBAT_CARGO_REPORTED = 0xa154,     /* word: unit_choose_cargo_to_capture chose without the
                                           player, or the player took the first line: reported */
    COMBAT_HEADER_ANALYSIS = 0x02,      /* in HEADER_FLAGS_HIGH: the combat analysis is shown */
    COMBAT_HEADER_TORY_CAPTURE = 0x40,  /* in HEADER_FLAGS: the tories took a colony */
    COMBAT_TUTORIAL_HOW_TO_WIN = 0x01,  /* in HEADER_TUTORIAL_SHOWN_3: HOWTOWIN shown */
    COMBAT_LABEL_WILDERNESS = 0x2ddc,   /* LABELS.TXT "Wilderness" */
    COMBAT_LABEL_DEFEAT = 0x2e4c,       /* "defeat" */
    COMBAT_LABEL_DEFEATS = 0x2e4e,      /* "defeats" */
    COMBAT_TRIBE_LEVEL_NAMES = 0x9632,  /* NAMES.TXT @LEVELS: per tribe level 3 words (+2: a settlement) */
    /* the tribes' records */
    COMBAT_TRIBE_FLAGS = 0x03,          /* byte */
    COMBAT_TRIBE_SIDES_WITH_KING = 0x40,    /* set when a human player burns one of its villages */
    COMBAT_TRIBE_MUSKETS = 0x07,        /* byte: armed braves defend its villages while not 0 */
    COMBAT_TRIBE_HORSES = 0x08,         /* byte */
    COMBAT_TRIBE_HORSE_COUNT = 0x0a,    /* word: 25 or more, its villages' defenders are mounted */
    /* the villages' records */
    COMBAT_VILLAGE_ALARM = 0x0a,        /* a word per village and nation (9 per village from here) */
    COMBAT_VILLAGE_FLAGS = 0x03,
    COMBAT_VILLAGE_CAPITAL = 0x04,      /* in it: the tribe's capital */
    COMBAT_VILLAGE_MISSION = 0x05,      /* byte: the low 4 bits the mission's nation, 0x10 Jesuit */
    /* the European nations' records */
    COMBAT_NATION_CONTINENTAL_ARMY = 0x08,  /* in EUROPEAN_NATION_FLAGS: veterans become Continentals */
    COMBAT_NATION_VILLAGES_BURNED = 0x18,   /* byte */
    COMBAT_NATION_REPAIR_PLACE = 0x32,      /* 2 bytes (EUROPEAN_NATION_NEW_UNIT_09): copied to a
                                               damaged ship's bytes 9 and 10 */
    /* a colony's record */
    COMBAT_COLONY_CAPITOL_LEVEL = 0x96, /* byte (less certain) */
    COMBAT_COLONY_LIBERTY = 0xc2,       /* long (two thirds of it are kept when the colony is taken) */
    /* UNIT_STATUS bits */
    COMBAT_UNIT_RAIDED = 0x10,          /* a brave that took a colony's goods: they come back if it
                                           loses (and the winner of a colony's last battle) */
    COMBAT_PURCHASE_TAX = 1,            /* AI_PURCHASES: the tax byte (less certain) */
    COMBAT_UNIT_TAXED = 0x40,           /* its loss lowers its nation's tax (AI_PURCHASES's byte 1) */
};

static inline void set_message_string(uint16_t slot, uint16_t text) { c_message_set_string(slot, far_pointer(DS, text)); }

static inline uint16_t village_alarm_field(int16_t village, int16_t nation)
{
    return (uint16_t)(VILLAGES + COMBAT_VILLAGE_ALARM + (village * 9 + nation) * 2);
}

/* The original's frame: SP moved down by its locals and saved registers (and the pushed BP), so
 * that the callees' frames are where the original's calls put them (some read stack words they
 * did not set). Returns the entry SP (the arguments are read before), to be restored. */
static inline uint16_t frame_open(uint16_t bytes)
{
    uint16_t entry = SP;
    SP = (uint16_t)(entry - bytes);
    return entry;
}
/* A local of the original's frame (bp - offset), for the entry SP. */
static inline uint16_t frame_local(uint16_t entry, uint16_t offset) { return (uint16_t)(entry - 2 - offset); }

static inline void unit_put_on(int16_t unit, int16_t x, int16_t y)
{
    AX = U16(unit);
    DX = U16(x);
    BX = U16(y);
    CALLF0(unit_put_on_tile);
}
static inline void unit_take_off(int16_t unit)
{
    AX = U16(unit);
    CALLF0(unit_take_off_tile);
}

#endif
