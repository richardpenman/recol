/* The computer players' strategies (docs/AI_STRATEGIES.md): the original AI (the baseline) and
 * three examples, presets of the knobs (ai_strategy.h) and, for two of them, a `decide` hook of
 * their own. A new strategy: a table like these, added to ai_strategies[] below. */
#include "ai_strategy.h"
#include "helpers.h"

/* ---- baseline: the original AI, untouched ---- */

static const AiStrategy baseline = {
    .name = "baseline",
    .description = "The original game's AI, unchanged.",
};

/* ---- expansionist: many colonies, early and spread out ---- */

static const AiKnobSetting expansionist_knobs[] = {
    {AI_KNOB_EXPANSION, 1},
    {AI_KNOB_SETTLE_RATE, 175},
    {AI_KNOB_COLONY_SPACING, 4},
    {AI_KNOB_SETTLE_PRIORITY, 175},
    {AI_KNOB_MILITARY_PURCHASES, 70},
    {AI_KNOB_SHIP_PURCHASES, 120},
    {AI_KNOB_MISSIONARIES, 2},
    {AI_KNOB_COUNT, 0},
};

static const AiStrategy expansionist = {
    .name = "expansionist",
    .description = "Settles fast and wide: more colonies wanted, closer together, fewer soldiers bought.",
    .knobs = expansionist_knobs,
};

/* ---- trader: fewer, richer colonies, ships and goods, at peace ---- */

static const AiKnobSetting trader_knobs[] = {
    {AI_KNOB_AGGRESSION, -1},
    {AI_KNOB_TRADE_FOCUS, 175},
    {AI_KNOB_NAVAL_PRIORITY, 130},
    {AI_KNOB_SHIP_PURCHASES, 175},
    {AI_KNOB_MILITARY_PURCHASES, 60},
    {AI_KNOB_ATTACK_PRIORITY, 60},
    {AI_KNOB_NATIVE_AGGRESSION, 50},
    {AI_KNOB_MISSIONARIES, 2},
    {AI_KNOB_TAX_TOLERANCE, 45},
    {AI_KNOB_COUNT, 0},
};

/* Wants no war it does not have: only against a nation already at war with it. */
static int trader_decide(int nation, AiDecision decision, int value, int a, int b)
{
    (void)b;
    if (decision == AI_DECIDE_WANTS_WAR && value) {
        uint16_t relation = c_nation_relation((int16_t)nation, (int16_t)a);
        int at_war = (relation & (RELATION_MET | RELATION_PEACE)) == RELATION_MET;
        return at_war;
    }
    return value;
}

static const AiStrategy trader = {
    .name = "trader",
    .description = "Trade first: ships, docks and custom houses, goods fetched sooner; peaceful; "
                   "refuses taxes above 45%.",
    .knobs = trader_knobs,
    .decide = trader_decide,
};

/* ---- militarist: armies, forts, conquest ---- */

static const AiKnobSetting militarist_knobs[] = {
    {AI_KNOB_AGGRESSION, 1},
    {AI_KNOB_MILITARISM, 1},
    {AI_KNOB_ATTACK_PRIORITY, 175},
    {AI_KNOB_CAPTURE_PRIORITY, 175},
    {AI_KNOB_DEFEND_PRIORITY, 125},
    {AI_KNOB_MILITARY_PURCHASES, 200},
    {AI_KNOB_COLONY_DEFENDERS, 150},
    {AI_KNOB_BUILD_DEFENSES, 1},
    {AI_KNOB_NATIVE_ALARM, 50},
    {AI_KNOB_NATIVE_AGGRESSION, 150},
    {AI_KNOB_MISSIONARIES, 0},
    {AI_KNOB_COUNT, 0},
};

/* Wants war with a European nation whose army is weaker than its own (and the original's reasons). */
static int militarist_decide(int nation, AiDecision decision, int value, int a, int b)
{
    (void)b;
    if (decision == AI_DECIDE_WANTS_WAR && !value && a >= 0 && a < EUROPEAN_NATION_COUNT &&
        (int16_t)data_word(TURN) >= 60) {
        int16_t ours = (int16_t)data_word((uint16_t)(NATION_ATTACK + nation * 2));
        int16_t theirs = (int16_t)data_word((uint16_t)(NATION_ATTACK + a * 2));
        if (ours > 2 * theirs + 4)
            return 1;
    }
    return value;
}

static const AiStrategy militarist = {
    .name = "militarist",
    .description = "Soldiers, forts and conquest: more arms bought, attacks on weaker neighbours and "
                   "hostile villages.",
    .knobs = militarist_knobs,
    .decide = militarist_decide,
};

const AiStrategy *const ai_strategies[] = {&baseline, &expansionist, &trader, &militarist};
const int ai_strategy_count = sizeof ai_strategies / sizeof ai_strategies[0];
