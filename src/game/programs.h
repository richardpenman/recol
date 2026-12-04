/* The game's two other programs, OPENING.EXE (the opening animation) and CLOSING.EXE (the end
 * of a won game), in C: src/game/opening.c, closing.c. src/dos/programs.c runs them where the game
 * runs the originals (COLONIZE.BAT's "opening -g" at the start, VICEROY.EXE's chaining to them).
 *
 * Each plays its program with its command line's arguments ("-g", "-gok" ...) on the emulated PC,
 * and gives the command it chains to (the game: "viceroy -o...", "viceroy -ow..."), or "" when it
 * returns to DOS; the result is the exit code. They are the only entries, so that another way of
 * playing them can take their place: a video, in the standalone build (video.h), inside them. */
#ifndef RECOL_PROGRAMS_H
#define RECOL_PROGRAMS_H

#include <stddef.h>

int play_opening(const char *arguments, char *next, size_t size);
int play_ending(const char *arguments, char *next, size_t size);

#endif
