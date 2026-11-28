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
    UNIT_MOVES_LEFT = 0x05,     /* byte */
    UNIT_HOME_VILLAGE = 0x06,   /* signed byte: a native unit's village, or -1 */
    UNIT_PREVIOUS_ON_TILE = 0x18,   /* word: unit index, or -1 */
    UNIT_NEXT_ON_TILE = 0x1a,       /* word: unit index, or -1 */
    UNIT_COUNT = 0x539c,        /* word, in the game header */
    HEADER_UNIT_INDEX = 0x5392,  /* word: a unit index the header keeps (kept up to date on deletion) */
    EUROPEAN_UNIT_COUNTERS = 0x8cfc,    /* a byte per European nation, decremented on deletion */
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
    UNIT_TYPE_MOVES = 0x04,     /* byte */
    UNIT_TYPE_CARAVEL = 13,     /* the ships: caravel to man-o-war */
    UNIT_TYPE_MAN_O_WAR = 18,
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
