/* The game's data and the hand-written functions shared between the files of src/game. */
#ifndef RECOL_GAME_H
#define RECOL_GAME_H

#include <stdint.h>

/* ---- the map (map.c) ---- */
int is_inner_tile(int16_t x, int16_t y);        /* on the map, not on its edge */
int is_water(int16_t x, int16_t y);             /* ocean or sea lane */
int16_t occupant_nation(int16_t x, int16_t y);  /* the nation on the tile, or -1 */
int16_t unit_nation_at(int16_t x, int16_t y);   /* the nation whose units are on the tile, or -1 */
int16_t land_region(int16_t x, int16_t y);      /* the region of a land tile, or -1 */
int has_rumour(int16_t x, int16_t y);           /* a Lost City Rumour on the tile */

/* ---- the game header and the players (read from the save file) ---- */
enum {
    VIEWING_NATION = 0x5396,    /* byte: the nation whose turn is shown */
    PLAYERS = 0x540e,           /* the 4 European players: 52-byte records */
    PLAYER_SIZE = 0x34,
    PLAYER_CONTROL = 0x31,      /* byte: 0 for a human player */
};

/* ---- colonies (colonies.c): 202-byte records ---- */
enum {
    COLONIES = 0x5d46,
    COLONY_SIZE = 0xca,
    COLONY_X = 0x00,            /* byte */
    COLONY_Y = 0x01,            /* byte */
    COLONY_NATION = 0x1a,       /* byte */
    COLONY_BUILDINGS = 0x84,    /* a bit per building */
    COLONY_COUNT = 0x539e,      /* word, in the game header */
    SELECTED_COLONY = 0x8dc6,   /* word: the index colony_select was given */
    SELECTED_COLONY_RECORD = 0x8542,    /* word: its record */
    SELECTED_COLONY_IS_PLAYERS = 0xa897,    /* byte: it is the human player's */
};

/* ---- units (units.c): 28-byte records in the data segment ---- */
enum {
    UNITS = 0x3144,
    UNIT_SIZE = 0x1c,
    UNIT_X = 0x00,              /* byte */
    UNIT_Y = 0x01,              /* byte */
    UNIT_TYPE = 0x02,           /* byte: the order of @UNIT in NAMES.TXT */
    UNIT_NATION = 0x03,         /* low 4 bits */
    UNIT_UNKNOWN_04 = 0x04,     /* byte: 0 when created */
    UNIT_MOVES_LEFT = 0x05,     /* byte */
    UNIT_HOME_VILLAGE = 0x06,   /* signed byte: a native unit's village, or -1 (when created: the
                                   colony on its tile, or -1) */
    UNIT_UNKNOWN_07 = 0x07,     /* byte: 0x58 when created */
    UNIT_ORDERS = 0x08,         /* byte: the order of @ORDERS in NAMES.TXT (0: none) */
    UNIT_CARGO_COUNT = 0x0c,    /* byte */
    UNIT_UNKNOWN_10 = 0x10,     /* bytes 0x10, 0x11, 0x14: 0 when created */
    UNIT_UNKNOWN_11 = 0x11,
    UNIT_UNKNOWN_12 = 0x12,     /* byte 0xff when created (a native unit: the word HEADER_UNKNOWN_538E) */
    UNIT_UNKNOWN_14 = 0x14,
    UNIT_TOOLS = 0x15,          /* byte: a pioneer's tools (100 when created) */
    UNIT_UNKNOWN_16 = 0x16,     /* byte: 0 when created */
    UNIT_SPECIALTY = 0x17,      /* byte: the order of @JOB in NAMES.TXT (enum Specialty) */
    UNIT_PREVIOUS_ON_TILE = 0x18,   /* word: unit index, or -1 */
    UNIT_NEXT_ON_TILE = 0x1a,       /* word: unit index, or -1 */
    UNIT_COUNT = 0x539c,        /* word, in the game header */
    HEADER_UNIT_INDEX = 0x5392,  /* word: a unit index the header keeps (kept up to date on deletion) */
    EUROPEAN_UNIT_COUNTERS = 0x8cfc,    /* a byte per European nation, decremented on deletion;
                                           no new units above 200 */
    MAXIMUM_UNIT_COUNT = 300,   /* the size of the table; computer players stop at 292 */
    HEADER_UNKNOWN_538E = 0x538e,       /* word */
};

/* The unit types, in the order of @UNIT in NAMES.TXT. */
enum UnitType {
    COLONIST, SOLDIER, PIONEER, MISSIONARY, DRAGOON, SCOUT, REGULAR, CONTINENTAL_CAVALRY,
    CAVALRY, CONTINENTAL_ARMY, TREASURE, ARTILLERY, WAGON_TRAIN, CARAVEL, MERCHANTMAN, GALLEON,
    PRIVATEER, FRIGATE, MAN_O_WAR, BRAVE, ARMED_BRAVE, MOUNTED_BRAVE, MOUNTED_WARRIOR,
    UNIT_TYPE_COUNT
};

/* A colonist's specialty, in the order of @JOB in NAMES.TXT (the expert of each job). */
enum Specialty {
    EXPERT_FARMER, MASTER_SUGAR_PLANTER, MASTER_TOBACCO_PLANTER, MASTER_COTTON_PLANTER,
    EXPERT_FUR_TRAPPER, EXPERT_LUMBERJACK, EXPERT_ORE_MINER, EXPERT_SILVER_MINER,
    EXPERT_FISHERMAN, MASTER_DISTILLER, MASTER_TOBACCONIST, MASTER_WEAVER, MASTER_FUR_TRADER,
    MASTER_CARPENTER, MASTER_BLACKSMITH, MASTER_GUNSMITH, FIREBRAND_PREACHER, ELDER_STATESMAN,
    EXPERT_TEACHER, FREE_COLONIST, HARDY_PIONEER, VETERAN_SOLDIER, SEASONED_SCOUT,
    VETERAN_DRAGOON, JESUIT_MISSIONARY, INDENTURED_SERVANT, PETTY_CRIMINAL, INDIAN_CONVERT,
    NO_SPECIALTY      /* past the list: what new units other than colonists get */
};

/* ---- native villages: 18-byte records ---- */
enum {
    VILLAGES = 0x54ec,
    VILLAGE_SIZE = 0x12,
    VILLAGE_FLAGS = 0x03,       /* byte */
};

/* Unit types: 14-byte records, in the order of @UNIT in NAMES.TXT. */
enum {
    UNIT_TYPES = 0x5230,
    UNIT_TYPE_SIZE = 14,
    UNIT_TYPE_NAME = 0x00,      /* word: string table index */
    UNIT_TYPE_ICON = 0x02,      /* byte */
    UNIT_TYPE_MOVES = 0x04,     /* byte */
    UNIT_TYPE_COMBAT = 0x05,    /* byte */
    UNIT_TYPE_ATTACK = 0x06,    /* byte */
    UNIT_TYPE_CARGO = 0x07,     /* byte: cargo holds */
    UNIT_TYPE_TRANSPORT_SIZE = 0x08,    /* byte: holds it takes on a ship (99: none) */
    UNIT_TYPE_COST = 0x09,      /* byte: the "cost" column */
    UNIT_TYPE_TOOLS = 0x0a,     /* byte */
    UNIT_TYPE_GUNS = 0x0b,      /* byte */
    UNIT_TYPE_HULL = 0x0c,      /* byte */
    UNIT_TYPE_AI_ROLES = 0x0d,  /* byte: a bit per role (NAMES.TXT) */
};

/* ---- nations (nations.c) ---- */
enum {
    EUROPEAN_NATION_COUNT = 4,
    EUROPEAN_NATIONS = 0x8808,      /* 316-byte records */
    EUROPEAN_NATION_SIZE = 0x13c,
    EUROPEAN_NATION_RELATIONS = 0x34,   /* a byte per nation */
    TRIBES = 0x5ad6,                /* the 8 native tribes: 78-byte records */
    TRIBE_SIZE = 0x4e,
    TRIBE_RELATIONS = 0x3a,
    EUROPEAN_NATION_FATHERS = 0x07,     /* a bit per founding father */
};

/* The founding fathers, in the order of @FATHERS in NAMES.TXT. */
enum FoundingFather {
    ADAM_SMITH, JAKOB_FUGGER, PETER_MINUIT, PETER_STUYVESANT, JAN_DE_WITT,
    FERDINAND_MAGELLAN, FRANCISCO_CORONADO, HERNANDO_DE_SOTO, HENRY_HUDSON, SIEUR_DE_LA_SALLE,
    HERNAN_CORTES, GEORGE_WASHINGTON, PAUL_REVERE, FRANCIS_DRAKE, JOHN_PAUL_JONES,
    THOMAS_JEFFERSON, POCAHONTAS, THOMAS_PAINE, SIMON_BOLIVAR, BENJAMIN_FRANKLIN,
    WILLIAM_BREWSTER, WILLIAM_PENN, JEAN_DE_BREBEUF, JUAN_DE_SEPULVEDA, BARTOLOME_DE_LAS_CASAS,
    FOUNDING_FATHER_COUNT
};

#endif
