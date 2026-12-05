/* The game's programs, run one after the other as DOS runs them (machine.h).
 *
 * The game is three programs: COLONIZE.BAT starts OPENING.EXE ("opening -g"), which plays the
 * opening and chains to VICEROY.EXE ("viceroy -o": the game, which then keeps the opening's last
 * screen under its menu); VICEROY.EXE chains to CLOSING.EXE when the war of independence is won
 * ("closing -gok", which chains back to "viceroy -ow": the game reloaded, the score shown) and to
 * OPENING.EXE at the end of a demonstration ("opening -od", which starts the next one). In reCol the
 * two small programs are C (src/game/opening.c, closing.c: play_opening, play_ending), run on the
 * same emulated PC; VICEROY.EXE is the program of the build (recompiled, interpreted or in C).
 *
 * Chaining (the C library's execv, through DOS's EXEC or, in the standalone build, in C) does not
 * return: the program's memory is given back, the interrupt vectors put back as DOS starts a
 * program with them, and the next program runs (VICEROY.EXE loaded again). The screen and its
 * palette stay as the last program left them, as on a PC.
 *
 * RECOL_OPENING=0 starts the game without the opening (as running VICEROY.EXE does); scripted runs
 * (RECOL_SCRIPT, the tests) start without it unless RECOL_OPENING=1, as the reference harness runs
 * VICEROY.EXE itself. RECOL_FIRST_PROGRAM="closing -gok" starts with another (the ending, without
 * winning a game first); RECOL_STOP_AT_GAME ends the run where VICEROY.EXE would start, printing
 * the command (tests/verify_opening.py). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/programs.h"
#include "cpu.h"
#include "machine.h"

int machine_plain_program;

enum { PROGRAM_NONE, PROGRAM_OPENING, PROGRAM_CLOSING, PROGRAM_VICEROY };

/* The program a command names ("opening", "C:\GAME\OPENING.EXE ...") and its arguments. */
static int program_of(const char *command, const char **arguments)
{
    const char *end = command;
    while (*end && *end != ' ')
        end++;
    const char *base = command;
    for (const char *c = command; c < end; c++)
        if (*c == '\\' || *c == '/' || *c == ':')
            base = c + 1;
    char name[16];
    size_t n = 0;
    for (const char *c = base; c < end && *c != '.' && n + 1 < sizeof name; c++)
        name[n++] = (char)tolower((unsigned char)*c);
    name[n] = 0;
    while (*end == ' ')
        end++;
    *arguments = end;
    if (strcmp(name, "opening") == 0)
        return PROGRAM_OPENING;
    if (strcmp(name, "closing") == 0)
        return PROGRAM_CLOSING;
    if (strcmp(name, "viceroy") == 0)
        return PROGRAM_VICEROY;
    return PROGRAM_NONE;
}

/* The machine as DOS leaves it for the next program: its memory freed (and cleared: the next
 * program's own), the interrupt vectors the programs took back to the BIOS's, the command line
 * given. The VGA's memory, its palette, the sound card, EMS and the BIOS's data stay. */
static void reset_for_program(const char *arguments)
{
    for (int n = 0; n < 256; n++) {
        WW(0, (uint16_t)(n * 4), (uint16_t)n);
        WW(0, (uint16_t)(n * 4 + 2), BIOS_SEG);
    }
    WW(0, 0x67 * 4, 0x67);
    WW(0, 0x67 * 4 + 2, EMS_DEVICE_SEG);
    memset(mem + (PSP_SEG - 1) * 16u, 0, (EMS_FRAME_SEG - (PSP_SEG - 1)) * 16u);
    char tail[160];
    snprintf(tail, sizeof tail, "%s", arguments);
    dos_set_command_line(tail);
    dos_init();
    memset(&cpu, 0, sizeof cpu);
    cpu.ds = cpu.es = PSP_SEG;
    cpu.iflag = 1;
    cpu.fop = F_EXPL;
    cpu.fexpl = 0x0202;
    cpu.irq_countdown = 2000;
    ret_sp = 0;
    unwind_to = -1;
}

void machine_chain(const char *command)
{
    char current[160], next[160];
    snprintf(current, sizeof current, "%s", command);
    for (;;) {
        const char *arguments;
        int program = program_of(current, &arguments);
        if (program == PROGRAM_NONE)
            return;     /* (not one of the game's: the exec fails) */
        if (getenv("RECOL_TRACE_PROGRAMS"))
            fprintf(stderr, "recol: running %s\n", current);
        /* (tests/verify_opening.py: the opening's or the ending's run ends where the game would
         * start, with the command it was given) */
        if (program == PROGRAM_VICEROY && getenv("RECOL_STOP_AT_GAME")) {
            fprintf(stderr, "recol: chains to viceroy%s%s\n", *arguments ? " " : "", arguments);
            script_frame(0xffffffffu);  /* (the screen it leaves) */
            machine_exit(0);
        }
        reset_for_program(arguments);
        if (program == PROGRAM_VICEROY) {
#ifdef RECOL_STANDALONE
            int failed = machine_load(NULL);
#else
            int failed = machine_load("VICEROY.EXE");
#endif
            if (failed)
                machine_exit(1);
            machine_enter_program();
        }
        int code = program == PROGRAM_OPENING ? play_opening(arguments, next, sizeof next)
                                              : play_ending(arguments, next, sizeof next);
        if (!next[0])
            machine_exit(code);
        snprintf(current, sizeof current, "%s", next);
    }
}

void machine_programs_start(void)
{
    const char *setting = getenv("RECOL_OPENING");
    int opening = setting && *setting ? atoi(setting) != 0 : !getenv("RECOL_SCRIPT");
    if (getenv("RECOL_AI_TRIAL") && atoi(getenv("RECOL_AI_TRIAL")))
        opening = 0;    /* (the all-AI trials: src/game/ai_trial.c) */
    /* (RECOL_FIRST_PROGRAM: another command to start with, "closing -gok" for the ending) */
    const char *first = getenv("RECOL_FIRST_PROGRAM");
    if (first && *first)
        machine_chain(first);
    else if (opening)
        machine_chain("opening -g");
    machine_enter_program();
}
