/* Diplomacy (overlay 15, diplomacy*.c): helpers and the GAME.TXT sections of the data segment. */
#ifndef RECOL_DIPLOMACY_H
#define RECOL_DIPLOMACY_H

#include "ai.h"

/* A European nation played by a human. */
static inline int is_human_european(int16_t nation)
{
    return nation < EUROPEAN_NATION_COUNT && is_human_player(nation);
}

/* The original's frame (its locals and saved registers, below the saved BP): the stack pointer
 * set where the original's calls are made from, so that callees reading what the stack holds
 * (locals they have not set) find the same; the previous stack pointer is returned. */
static inline uint16_t frame_open(uint16_t bytes)
{
    uint16_t saved = SP;
    SP = (uint16_t)(SP - 2 - bytes);
    return saved;
}

/* A far function's argument n (and its change in place) once its frame has moved the stack
 * pointer: from the stack pointer at the entry. */
static inline uint16_t entry_arg(uint16_t entry, int n) { return RW(SS, (uint16_t)(entry + 4 + 2 * n)); }
static inline void set_entry_arg(uint16_t entry, int n, uint16_t value) { WW(SS, (uint16_t)(entry + 4 + 2 * n), value); }

/* What nations_update_relations will do for two nations: 0 nothing, else the section of the news
 * it shows (and waits): with NATION_RANK_ORDER as it is, or as european_nations_rank may leave it
 * (the human player ranked first or not). */
enum { RANKING_AS_IS, RANKING_PLAYER_FIRST, RANKING_PLAYER_NOT_FIRST };
uint16_t nations_relations_change(int16_t nation, int16_t other, int ranking);

/* Village and tribe fields (overlay 12's names; temporary copies until the natives' game.h merges). */
enum {
    VILLAGE_FLAGS_CAPITAL = 0x04,
    VILLAGE_MISSION = 0x05,
    VILLAGE_MISSION_JESUIT = 0x10,
    VILLAGE_ALARM = 0x0a,
    TRIBE_MUSKETS = 0x07,
    TRIBE_HORSE_HERDS = 0x08,
    TRIBE_HORSES = 0x0a,
    TRIBE_MOOD = 0x2e,
    VILLAGE_CARGO_DEMAND = 0x9e58,
    UNIT_STATUS_NATIVE_VISITING = 0x08,
};
/* The settlements' names per TRIBE_LEVEL: 6-byte records (natives.h's), the plural at +2. */
enum { SETTLEMENT_NAMES = 0x9634, SETTLEMENT_NAMES_SIZE = 6, SETTLEMENT_NAME_PLURAL = 2 };

/* Strings of the data segment: GAME.TXT sections (and the suffix of a GREAT section). */
enum {
    INDIAN_PEACE_SECTION = 0x17ec,      /* "INDIANPEACE" */
    INDIAN_COME_SECTION = 0x17f8,       /* "INDIANCOME" */
    INDIAN_WELCOME_SECTION = 0x1803,    /* "INDIANWELCOME" */
    INDIAN_SHUN_SECTION = 0x1811,       /* "INDIANSHUN" */
    INDIAN_BEG_FOOD_SECTION = 0x181c,   /* "INDIANBEGFOOD" */
    INDIANS_CONVERT_SECTION = 0x182a,   /* "INDIANSCONVERT" */
    INDIAN_GIVE_FOOD_SECTION = 0x1839,  /* "INDIANGIVEFOOD" */
    INDIAN_GIVE_STUFF_SECTION = 0x1848, /* "INDIANGIVESTUFF" */
    INDIAN_COMMENT_SECTION = 0x1858,    /* "INDIANCOMMENT" */
    INDIAN_CITY_SECTION = 0x1866,       /* "INDIANCITY" */
    INDIAN_WAGONS_SECTION = 0x1871,     /* "INDIANWAGONS" */
    GREAT_SECTION = 0x187e,             /* "GREAT": + a suffix (message_set_great_text) */
    MEEKNESS_SECTION = 0x1884,          /* "MEEKNESS" */
    SIGN_TREATY_SECTION = 0x188d,       /* "SIGNTREATY" */
    CANCEL_TREATY_SECTION = 0x1898,     /* "CANCELTREATY" */
    DECLARE_WAR_SECTION = 0x18a5,       /* "DECLAREWAR" */
    MEEK_SUFFIX = 0x18b0,               /* "MEEK" (HELLOMEEK, WARMEEK ...) */
    MANLY_SUFFIX = 0x18b5,              /* "MANLY" */
    KINGS_SUFFIX = 0x18bb,              /* "KINGS" (GREATKINGS) */
    DEEDS_SUFFIX = 0x18c1,              /* "DEEDS" (GREATDEEDS) */
    HELLO_SECTION = 0x18c7,             /* "HELLO": + MEEK, MANLY, AHOY, FIRST */
    AHOY_SUFFIX = 0x18cd,               /* "AHOY" */
    FIRST_SUFFIX = 0x18d2,              /* "FIRST" */
    HELLO_USA_SECTION = 0x18d8,         /* "HELLOUSA" */
    APOSTATES_SECTION = 0x18e1,         /* "APOSTATES" */
    HEATHEN_SECTION = 0x18eb,           /* "HEATHEN" */
    USA_SUFFIX = 0x17e8,                /* "USA": the sections' versions for the rebels */
    LEADER_SUFFIX = 0x18f3,             /* "LEADER" (GREATLEADER) */
    PIRACY_SECTION = 0x18fa,            /* "PIRACY" */
    LEADER_SUFFIX_2 = 0x1901,           /* "LEADER" */
    SIEGES_SECTION = 0x1908,            /* "SIEGES" */
    LEADER_SUFFIX_3 = 0x190f,           /* "LEADER" */
    TRIBUTE_SECTION = 0x1916,           /* "TRIBUTE" */
    LEADER2_SUFFIX_2 = 0x191e,          /* "LEADER2" */
    WANT_STUFF_SECTION = 0x1926,        /* "WANTSTUFF" */
    PROVOKE_SECTION = 0x1930,           /* "PROVOKE" */
    LEADER2_SUFFIX_3 = 0x1938,          /* "LEADER2" */
    WAR_MANLY_SECTION = 0x1940,         /* "WARMANLY" */
    LEADER2_SUFFIX_4 = 0x1949,          /* "LEADER2" */
    RID_SECTION = 0x1951,               /* "RID" */
    LEADER2_SUFFIX_5 = 0x1955,          /* "LEADER2" */
    WORTHY_SECTION = 0x195d,            /* "WORTHY" */
    PEACE_SECTION = 0x1964,             /* "PEACE" */
    MEEK_SUFFIX_2 = 0x196a,             /* "MEEK" */
    GIVE_CASH_SECTION = 0x196f,         /* "GIVECASH" */
    WAR_SECTION = 0x1978,               /* "WAR" */
    LEADER2_SUFFIX_6 = 0x197c,          /* "LEADER2" */
    OLD_PEACE_SECTION = 0x1984,         /* "OLDPEACE" */
    PEACE_USA_SECTION = 0x198d,         /* "PEACEUSA" */
    NOTHING_WITHDRAW_SECTION = 0x1996,  /* "NOTHINGWITHDRAW" */
    WITHDRAW_SECTION = 0x19a6,          /* "WITHDRAW" */
    NOT_WITHDRAW_SECTION = 0x19af,      /* "NOTWITHDRAW" */
    MAYBE_WITHDRAW_SECTION = 0x19bb,    /* "MAYBEWITHDRAW" */
    WITHDRAW_SECTION_2 = 0x19c9,        /* "WITHDRAW" */
    WAR_SECTION_2 = 0x19d2,             /* "WAR" */
    MANLY_SUFFIX_2 = 0x19d6,            /* "MANLY" */
    LEADER2_SUFFIX_7 = 0x19dc,          /* "LEADER2" */
    GIFTS_SECTION = 0x19e4,             /* "GIFTS" */
    PROVOKE_SECTION_2 = 0x19ea,         /* "PROVOKE" */
    THREATS_SECTION = 0x19f2,           /* "THREATS" */
    MILITARY_SECTION = 0x19fa,          /* "MILITARY" */
    NO_CONTACT_SECTION = 0x1a03,        /* "NOCONTACT" */
    ALREADY_SMITE_SECTION = 0x1a0d,     /* "ALREADYSMITE" */
    SMITE_INDIANS_SECTION = 0x1a1a,     /* "SMITEINDIANS" */
    SMITE_EUROPE_SECTION = 0x1a27,      /* "SMITEEUROPE" */
    UNFORTUNATE_SECTION = 0x1a33,       /* "UNFORTUNATE" */
    MERCENARY_SECTION = 0x1a3f,         /* "MERCENARY" */
    SHIP_RUN_SECTION = 0x1a49,          /* "SHIPRUN" */
    SHIP_SLOW_SECTION = 0x1a51,         /* "SHIPSLOW" */
    SHIP_SLOW_SECTION_2 = 0x1a5a,       /* "SHIPSLOW" (a fort's guns) */
    SCOUT_COLONY_SECTION = 0x1a64,      /* "SCOUTCOLONY" */
    NO_MAYORS_SECTION = 0x1a70,         /* "NOMAYORSDURINGREV" */
    LOST_OUR_SCOUTS_SECTION = 0x1a82,   /* "LOSTOURSCOUTS" */
    LOST_THEIR_SCOUTS_SECTION = 0x1a90, /* "LOSTTHEIRSCOUTS" */
    TRADE_AT_WAR_SECTION = 0x1aa0,      /* "TRADEATWAR" */
    LEADER2_SUFFIX = 0x1aab,            /* "LEADER2" (GREATLEADER2) */
    TRADE_MERCANTILISM_SECTION = 0x1ab3,    /* "TRADEMERCANTILISM" */
    TRADE_NO_CARGO_SECTION = 0x1ac5,    /* "TRADENOCARGO" */
    TRADE_WHICH_SECTION = 0x1ad2,       /* "TRADEWHICH" */
    TRADE_NO_WANT_SECTION = 0x1add,     /* "TRADENOWANT" */
    TRADE_WITH_SECTION = 0x1ae9,        /* "TRADEWITH" */
    NO_WARS_SECTION = 0x1af3,           /* "NOWARSDURINGREV" */
};

#endif
