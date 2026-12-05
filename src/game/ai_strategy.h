/* Strategies for the computer players (docs/AI_STRATEGIES.md): the original AI as the baseline,
 * named knobs that its own decision points read, and a table of hooks through which a strategy
 * written in C changes the decisions.
 *
 * Off unless asked for (RECOL_AI_STRATEGY, RECOL_AI_KNOBS, or the all-AI trials of ai_trial.c),
 * and only in the standalone and independent builds: then ai_strategy_on() is 0 for every nation
 * and every decision point runs the original's code alone (the verification against the original,
 * RECOL_VERIFY, never sees a strategy). A nation playing the baseline with no knob changed is also
 * "off": its turns are the original's, call for call. */
#ifndef RECOL_AI_STRATEGY_H
#define RECOL_AI_STRATEGY_H

#include <stdint.h>

/* The knobs. Each has a name (RECOL_AI_KNOBS=nation.name=value), a default that leaves the
 * original's decision as it is, and a range. Percentages scale what the original computes. */
typedef enum {
    /* the leader's personality, the three traits NAMES.TXT gives each nation (-1, 0, 1) and the
     * original AI reads throughout; AI_KNOB_KEEP (the default) keeps NAMES.TXT's */
    AI_KNOB_AGGRESSION,         /* wars with Europeans, muskets wanted in the colonies */
    AI_KNOB_EXPANSION,          /* colonies wanted, their size before more are founded */
    AI_KNOB_MILITARISM,         /* soldiers per colony */
    /* settling */
    AI_KNOB_SETTLE_RATE,        /* % of the original's wish for new colonies (pioneers, founding) */
    AI_KNOB_COLONY_SPACING,     /* tiles: the distance from its colonies a colonist prefers (5) */
    /* the goals its units are sent to (% of each kind's priority) */
    AI_KNOB_SETTLE_PRIORITY,    /* places to found colonies */
    AI_KNOB_ATTACK_PRIORITY,    /* foreign colonies and hostile villages to attack */
    AI_KNOB_CAPTURE_PRIORITY,   /* foreign colonies to take */
    AI_KNOB_DEFEND_PRIORITY,    /* its colonies short of defenders */
    AI_KNOB_NAVAL_PRIORITY,     /* ships: pick-ups at its colonies, raiders, blockades */
    /* natives */
    AI_KNOB_NATIVE_ALARM,       /* the alarm (0-100) from which a tribe is an enemy (75) */
    AI_KNOB_NATIVE_AGGRESSION,  /* % of the priority of attacking hostile villages */
    AI_KNOB_MISSIONARIES,       /* missionaries it makes in Europe, at most (1) */
    /* Europe */
    AI_KNOB_MILITARY_PURCHASES, /* % of the chances of arming colonists and recruiting soldiers */
    AI_KNOB_SHIP_PURCHASES,     /* % of the chances of buying ships */
    /* colonies and trade */
    AI_KNOB_TRADE_FOCUS,        /* % of the worth of a colony's goods for the ships to fetch; from
                                   150 its colonies build docks and custom houses early */
    AI_KNOB_COLONY_DEFENDERS,   /* % of the soldiers each colony wants */
    AI_KNOB_BUILD_DEFENSES,     /* 1: stockade, fort and fortress before the rest (0) */
    /* the King */
    AI_KNOB_TAX_TOLERANCE,      /* the highest tax it accepts (100: any, as the original); a rise
                                   above it is refused: the most traded goods are boycotted */
    AI_KNOB_COUNT
} AiKnob;

enum { AI_KNOB_KEEP = -99 };    /* a personality knob's default: NAMES.TXT's trait */

typedef struct {
    const char *name;
    int default_value, minimum, maximum;
    const char *description;
} AiKnobInfo;

extern const AiKnobInfo ai_knob_info[AI_KNOB_COUNT];

/* A knob's value in a strategy's preset. */
typedef struct {
    AiKnob knob;
    int value;
} AiKnobSetting;

/* The questions a strategy may answer for the AI (AiStrategy.decide). */
typedef enum {
    AI_DECIDE_EXPANSION,        /* value: how much it wants new colonies (ai_settling.c) */
    AI_DECIDE_FOUNDING,         /* value: the modifier against founding where the unit `a`
                                   stands (<= 0; 0: found here) */
    AI_DECIDE_GOAL_PRIORITY,    /* value: the priority of a goal of kind `a` at x = b >> 8,
                                   y = b & 0xff (ai_goals.c: AI_GOAL_KIND_*) */
    AI_DECIDE_ARM_COLONIST,     /* value 0/1: arm the colonist `a` on the docks */
    AI_DECIDE_BUY_SHIP,         /* value 0/1: buy the purchase `a` (AI_PURCHASES: 1 caravel, 2
                                   merchantman, 3 galleon, 4 privateer, 5 frigate) */
    AI_DECIDE_RECRUIT_SOLDIERS, /* value 0/1: recruit soldiers to fill the ships in Europe */
    AI_DECIDE_COLONY_BUILD,     /* value: what colony `a` builds (COLONY_PRODUCING: a building,
                                   0x1f + a unit type, 0xff nothing) */
    AI_DECIDE_COLONY_DEFENDERS, /* value: the soldiers colony `a` wants */
    AI_DECIDE_WANTS_WAR,        /* value 0/1: it wants war with the European nation `a` */
    AI_DECIDE_ACCEPT_TAX,       /* value 0/1: accept the King's tax rise to `a` percent */
    AI_DECIDE_ENEMY_TRIBE,      /* value 0/1: treat tribe `a` (0-7, alarm b) as an enemy */
    AI_DECIDE_COUNT
} AiDecision;

/* A strategy. The original AI plays every turn; the knobs adjust its decisions at their places,
 * then `decide` (if any) has the last word on each. NULL hooks leave everything to the original. */
typedef struct AiStrategy {
    const char *name;
    const char *description;
    const AiKnobSetting *knobs;     /* the preset: the knobs it changes, ended by {AI_KNOB_COUNT} */
    /* before and after the original AI's turn for the nation (its colonies' turns have run) */
    void (*turn_begin)(int nation);
    void (*turn_end)(int nation);
    /* the last word on a decision: `value` is what the original (with the knobs) decided */
    int (*decide)(int nation, AiDecision decision, int value, int a, int b);
} AiStrategy;

/* The strategies there are (ai_strategies.c), the baseline first. */
extern const AiStrategy *const ai_strategies[];
extern const int ai_strategy_count;

/* Whether the nation plays something other than the untouched original (strategies enabled, a
 * strategy other than the baseline or a knob changed). 0 in the builds that check the original. */
int ai_strategy_on(int nation);
/* Whether strategies are enabled at all (RECOL_AI_STRATEGY, RECOL_AI_KNOBS or a trial). */
int ai_strategies_enabled(void);
/* The nation's knob (its default when off). */
int ai_knob(int nation, AiKnob knob);
/* A value scaled by a percentage knob. */
int ai_knob_scale(int nation, AiKnob knob, int value);
const AiStrategy *ai_strategy_of(int nation);
/* A random number 0 .. below-1 of the strategies' own (seeded from RECOL_SEED: the game's own
 * random numbers are not drawn, so the original's draws stay as they were). */
int ai_strategy_random(int nation, int below);
/* The decision through the knobs' adjustments (none) and the strategy's `decide`. */
int ai_strategy_decide(int nation, AiDecision decision, int value, int a, int b);
/* Before and after a computer player's turn: the personality knobs written, the hooks run. */
void ai_strategy_turn_begin(int nation);
void ai_strategy_turn_end(int nation);
/* The settings (RECOL_AI_STRATEGY="england=trader,..." or "trader" for all, RECOL_AI_KNOBS=
 * "france.settle_rate=150,all.missionaries=2"): 0, or -1 with a message on stderr. Read once. */
int ai_strategy_setup(void);
/* A nation's name for the settings: england, france, spain, netherlands. */
const char *ai_strategy_nation_name(int nation);

/* ---- the decision points' helpers (used by src/game/ai_*.c) ---- */
/* AI_KNOB_TAX_TOLERANCE: whether the nation refuses a rise of the tax to `rate` (the boycott then
 * done by nation_change_tax_rate). */
int ai_strategy_refuses_tax(int nation, int rate);
/* The cargo most traded by the nation (for a boycott), or -1. */
int ai_strategy_boycott_cargo(int nation);

#endif
