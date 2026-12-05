/* The all-AI trials (docs/AI_STRATEGIES.md): a new game in which the computer plays all four
 * European nations, headless and unattended, to a turn cap, 1850 or the end, then reported
 * (results.json, a timeline, a picture of the territory) in RECOL_AI_OUT.
 *
 * Only with RECOL_AI_TRIAL=1, in the standalone and independent builds; otherwise
 * ai_trial_active() is 0 and nothing here does anything. */
#ifndef RECOL_AI_TRIAL_H
#define RECOL_AI_TRIAL_H

/* Whether this run is a trial. */
int ai_trial_active(void);
/* The game's start: the program runs by itself (as with -d: QUIT_REQUESTED, WAIT_TIMES_OUT). */
void ai_trial_program_start(void);
/* The difficulty of the trial's game (RECOL_AI_DIFFICULTY, 0-4). */
int ai_trial_difficulty(void);
/* The new game is ready (every nation the computer's): the trial starts. */
void ai_trial_game_started(void);
/* After each round (the year advanced): the timeline, the end conditions. Does not return when
 * the trial ends (the report written, the program ended). */
void ai_trial_round_end(void);
/* The game loop ended on its own: the report, then the end. */
void ai_trial_game_ended(void);

/* Whether the war of succession (the weakest computer player leaves, when the human player's rebels
 * reach half) is left out: in a trial the "human player's" nation is a computer player like the
 * others (RECOL_AI_SUCCESSION=1 keeps it). */
int ai_trial_skips_succession(void);

/* Events counted for the report. */
void ai_trial_note_battle(int attacker, int defender, int attacker_won);
void ai_trial_note_tax_refused(int nation, int cargo);

/* (colony_turn.c) The computer players' independence granted when their rebels are enough. */
void colony_turn_independence_grants(void);

#endif
