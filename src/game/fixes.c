/* RECOL_FIXES: which of the original's bugs are fixed (fixes.h, docs/FIXES.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game/fixes.h"

static const struct { const char *name; unsigned bit; } fix_names[] = {
    {"random", FIX_RANDOM}, {"tribe", FIX_TRIBE_ALARM}, {"distillery", FIX_DISTILLERY},
    {"demotion", FIX_DEMOTION}, {"privateer", FIX_PRIVATEER}, {"pioneer", FIX_PIONEER}, {"path", FIX_PATH},
};

static unsigned parse_fixes(const char *text)
{
    if (!text || !strcmp(text, "all"))
        return ~0u;
    unsigned fixes = 0;
    char buffer[256];
    snprintf(buffer, sizeof buffer, "%s", text);
    for (char *name = strtok(buffer, ", "); name; name = strtok(NULL, ", ")) {
        if (!strcmp(name, "none"))
            continue;
        size_t i;
        for (i = 0; i < sizeof fix_names / sizeof fix_names[0]; i++)
            if (!strcmp(name, fix_names[i].name))
                break;
        if (i < sizeof fix_names / sizeof fix_names[0])
            fixes |= fix_names[i].bit;
        else
            fprintf(stderr, "recol: RECOL_FIXES: no fix named %s\n", name);
    }
    return fixes;
}

int fix_enabled(unsigned fix)
{
    static int parsed;
    static unsigned fixes;
    if (!parsed) {
        fixes = parse_fixes(getenv("RECOL_FIXES"));
        parsed = 1;
    }
    return (fixes & fix) != 0;
}
