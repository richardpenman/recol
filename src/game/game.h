/* The game's data and the hand-written functions shared between the files of src/game. */
#ifndef RECOL_GAME_H
#define RECOL_GAME_H

#include <stdint.h>

/* ---- the map (map.c) ---- */
int is_inner_tile(int16_t x, int16_t y);        /* on the map, not on its edge */
int is_water(int16_t x, int16_t y);             /* ocean or sea lane */
int16_t occupant_nation(int16_t x, int16_t y);  /* the nation on the tile, or -1 */
int16_t unit_nation_at(int16_t x, int16_t y);   /* the nation whose units are on the tile, or -1 */

/* ---- units (units.c): 28-byte records in the data segment ---- */
enum {
    UNITS = 0x3144,
    UNIT_SIZE = 0x1c,
    UNIT_X = 0x00,              /* byte */
    UNIT_Y = 0x01,              /* byte */
    UNIT_PREVIOUS_ON_TILE = 0x18,   /* word: unit index, or -1 */
    UNIT_NEXT_ON_TILE = 0x1a,       /* word: unit index, or -1 */
    UNIT_COUNT = 0x539c,        /* word, in the game header */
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
