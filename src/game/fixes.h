/* Fixes for bugs of the original game (docs/FIXES.md). They are on by default; RECOL_FIXES chooses:
 * "none" (the original's behaviour: the tests and the verification against the original use it),
 * "all", or a comma-separated list of the names below. */
#ifndef RECOL_FIXES_H
#define RECOL_FIXES_H

enum {
    FIX_RANDOM = 1 << 0,      /* random:     no reseeding from the clock before each random event */
    FIX_TRIBE_ALARM = 1 << 1, /* tribe:      a refused brave's alarm goes to the European nation */
    FIX_DISTILLERY = 1 << 2,  /* distillery: at most three distillers, as in the other buildings */
    FIX_DEMOTION = 1 << 3,    /* demotion:   a losing attacker's water check reads its own tile */
    FIX_PRIVATEER = 1 << 4,   /* privateer:  a privateer in a colony doesn't let it be attacked in peace */
    FIX_PIONEER = 1 << 5,     /* pioneer:    work turns don't carry over to a new job or tile */
    FIX_PATH = 1 << 6,        /* path:       the long-route fallback costs rivers and steps properly */
};

/* Whether the fix is on. */
int fix_enabled(unsigned fix);

#endif
