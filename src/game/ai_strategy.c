/* The computer players' strategies: the settings, the knobs and the hooks' entry points
 * (ai_strategy.h, docs/AI_STRATEGIES.md). The strategies themselves are in ai_strategies.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai_strategy.h"
#include "helpers.h"

const AiKnobInfo ai_knob_info[AI_KNOB_COUNT] = {
    [AI_KNOB_AGGRESSION] = {"aggression", AI_KNOB_KEEP, -1, 2,
                            "leader trait: wars with Europeans, muskets wanted (-1 friendly, 1 aggressive)"},
    [AI_KNOB_EXPANSION] = {"expansion", AI_KNOB_KEEP, -1, 2,
                           "leader trait: colonies wanted, their size first (-1 perfectionist, 1 expansionist)"},
    [AI_KNOB_MILITARISM] = {"militarism", AI_KNOB_KEEP, -1, 2,
                            "leader trait: soldiers per colony (-1 civilizing, 1 militaristic)"},
    [AI_KNOB_SETTLE_RATE] = {"settle_rate", 100, 0, 400, "% of the wish for new colonies"},
    [AI_KNOB_COLONY_SPACING] = {"colony_spacing", 5, 2, 12, "tiles from its colonies a new one prefers"},
    [AI_KNOB_SETTLE_PRIORITY] = {"settle_priority", 100, 0, 400, "% priority of places to found colonies"},
    [AI_KNOB_ATTACK_PRIORITY] = {"attack_priority", 100, 0, 400, "% priority of attacking colonies and villages"},
    [AI_KNOB_CAPTURE_PRIORITY] = {"capture_priority", 100, 0, 400, "% priority of taking foreign colonies"},
    [AI_KNOB_DEFEND_PRIORITY] = {"defend_priority", 100, 0, 400, "% priority of defending its colonies"},
    [AI_KNOB_NAVAL_PRIORITY] = {"naval_priority", 100, 0, 400, "% priority of ships' goals"},
    [AI_KNOB_NATIVE_ALARM] = {"native_alarm", 75, 0, 101, "tribe alarm from which it is an enemy"},
    [AI_KNOB_NATIVE_AGGRESSION] = {"native_aggression", 100, 0, 400, "% priority of attacking hostile villages"},
    [AI_KNOB_MISSIONARIES] = {"missionaries", 1, 0, 8, "missionaries made in Europe, at most"},
    [AI_KNOB_MILITARY_PURCHASES] = {"military_purchases", 100, 0, 400,
                                    "% chance of arming colonists and recruiting soldiers"},
    [AI_KNOB_SHIP_PURCHASES] = {"ship_purchases", 100, 0, 400, "% chance of buying ships"},
    [AI_KNOB_TRADE_FOCUS] = {"trade_focus", 100, 0, 400,
                             "% worth of colony goods to ship; >= 150: docks and custom houses early"},
    [AI_KNOB_COLONY_DEFENDERS] = {"colony_defenders", 100, 0, 400, "% of the soldiers each colony wants"},
    [AI_KNOB_BUILD_DEFENSES] = {"build_defenses", 0, 0, 1, "1: stockade, fort, fortress first"},
    [AI_KNOB_TAX_TOLERANCE] = {"tax_tolerance", 100, 0, 100, "highest tax accepted (boycott above)"},
};

static const char *const nation_names[EUROPEAN_NATION_COUNT] = {"england", "france", "spain", "netherlands"};

#if defined(RECOL_STANDALONE) || defined(RECOL_INDEPENDENT)
#define STRATEGIES_POSSIBLE 1
#else
#define STRATEGIES_POSSIBLE 0
#endif

static int set_up, enabled;
static const AiStrategy *assigned[EUROPEAN_NATION_COUNT];
static int knobs[EUROPEAN_NATION_COUNT][AI_KNOB_COUNT];
static int custom[EUROPEAN_NATION_COUNT];      /* not the untouched baseline */
static uint32_t random_state[EUROPEAN_NATION_COUNT];

const char *ai_strategy_nation_name(int nation)
{
    return nation >= 0 && nation < EUROPEAN_NATION_COUNT ? nation_names[nation] : "?";
}

static int nation_by_name(const char *name, size_t length)
{
    for (int nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (strlen(nation_names[nation]) == length && !strncmp(name, nation_names[nation], length))
            return nation;
    if (length == 5 && !strncmp(name, "dutch", 5))
        return 3;
    if (length == 3 && !strncmp(name, "all", 3))
        return EUROPEAN_NATION_COUNT;
    return -1;
}

static const AiStrategy *strategy_by_name(const char *name, size_t length)
{
    for (int i = 0; i < ai_strategy_count; i++)
        if (strlen(ai_strategies[i]->name) == length && !strncmp(name, ai_strategies[i]->name, length))
            return ai_strategies[i];
    return NULL;
}

static int knob_by_name(const char *name, size_t length)
{
    for (int k = 0; k < AI_KNOB_COUNT; k++)
        if (strlen(ai_knob_info[k].name) == length && !strncmp(name, ai_knob_info[k].name, length))
            return k;
    return -1;
}

static void assign(int nation, const AiStrategy *strategy)
{
    assigned[nation] = strategy;
    for (int k = 0; k < AI_KNOB_COUNT; k++)
        knobs[nation][k] = ai_knob_info[k].default_value;
    if (strategy->knobs)
        for (const AiKnobSetting *s = strategy->knobs; s->knob < AI_KNOB_COUNT; s++)
            knobs[nation][s->knob] = s->value;
}

/* Walks a comma-separated list, calling `item` with each (its text and length): -1 on an error. */
static int each_item(const char *list, int (*item)(const char *text, size_t length))
{
    while (list && *list) {
        const char *end = strchr(list, ',');
        size_t length = end ? (size_t)(end - list) : strlen(list);
        while (length && (*list == ' '))
            list++, length--;
        while (length && list[length - 1] == ' ')
            length--;
        if (length && item(list, length) < 0)
            return -1;
        list = end ? end + 1 : NULL;
    }
    return 0;
}

static int strategy_item(const char *text, size_t length)
{
    const char *equals = memchr(text, '=', length);
    int nation = EUROPEAN_NATION_COUNT;
    const char *name = text;
    size_t name_length = length;
    if (equals) {
        nation = nation_by_name(text, (size_t)(equals - text));
        name = equals + 1;
        name_length = length - (size_t)(equals + 1 - text);
    }
    const AiStrategy *strategy = strategy_by_name(name, name_length);
    if (nation < 0 || !strategy) {
        fprintf(stderr, "recol: RECOL_AI_STRATEGY: '%.*s': %s\n", (int)length, text,
                nation < 0 ? "no such nation (england, france, spain, netherlands, all)" : "no such strategy");
        return -1;
    }
    for (int n = 0; n < EUROPEAN_NATION_COUNT; n++)
        if (nation == EUROPEAN_NATION_COUNT || nation == n)
            assign(n, strategy);
    return 0;
}

static int knob_item(const char *text, size_t length)
{
    const char *equals = memchr(text, '=', length);
    if (!equals) {
        fprintf(stderr, "recol: RECOL_AI_KNOBS: '%.*s': nation.knob=value expected\n", (int)length, text);
        return -1;
    }
    const char *dot = memchr(text, '.', (size_t)(equals - text));
    int nation = EUROPEAN_NATION_COUNT;
    const char *name = text;
    if (dot) {
        nation = nation_by_name(text, (size_t)(dot - text));
        name = dot + 1;
    }
    int knob = knob_by_name(name, (size_t)(equals - name));
    char value_text[32];
    size_t value_length = length - (size_t)(equals + 1 - text);
    if (value_length >= sizeof value_text)
        value_length = sizeof value_text - 1;
    memcpy(value_text, equals + 1, value_length);
    value_text[value_length] = 0;
    char *end;
    double value = strtod(value_text, &end);
    if (nation < 0 || knob < 0 || end == value_text || *end) {
        fprintf(stderr, "recol: RECOL_AI_KNOBS: '%.*s': %s\n", (int)length, text,
                nation < 0 ? "no such nation" : knob < 0 ? "no such knob" : "not a number");
        return -1;
    }
    /* percentages may be given as factors: settle_rate=1.5 is 150 */
    if (ai_knob_info[knob].maximum >= 400 && value > 0 && value < 10 && strchr(value_text, '.'))
        value *= 100;
    int v = (int)(value < 0 ? value - 0.5 : value + 0.5);
    if (v < ai_knob_info[knob].minimum || v > ai_knob_info[knob].maximum) {
        fprintf(stderr, "recol: RECOL_AI_KNOBS: '%.*s': %s is from %d to %d\n", (int)length, text,
                ai_knob_info[knob].name, ai_knob_info[knob].minimum, ai_knob_info[knob].maximum);
        return -1;
    }
    for (int n = 0; n < EUROPEAN_NATION_COUNT; n++)
        if (nation == EUROPEAN_NATION_COUNT || nation == n)
            knobs[n][knob] = v;
    return 0;
}

int ai_strategy_setup(void)
{
    static int result;
    if (set_up)
        return result;
    set_up = 1;
    for (int n = 0; n < EUROPEAN_NATION_COUNT; n++)
        assign(n, ai_strategies[0]);
    const char *strategies = getenv("RECOL_AI_STRATEGY"), *knob_list = getenv("RECOL_AI_KNOBS");
    int trial = getenv("RECOL_AI_TRIAL") && atoi(getenv("RECOL_AI_TRIAL")) != 0;
    if (!STRATEGIES_POSSIBLE)
        return result = 0;
    if (each_item(strategies, strategy_item) < 0 || each_item(knob_list, knob_item) < 0)
        result = -1;
    enabled = trial || (strategies && *strategies) || (knob_list && *knob_list);
    uint32_t seed = getenv("RECOL_SEED") ? (uint32_t)atol(getenv("RECOL_SEED")) : 1;
    for (int n = 0; n < EUROPEAN_NATION_COUNT; n++) {
        custom[n] = assigned[n] != ai_strategies[0];
        for (int k = 0; k < AI_KNOB_COUNT; k++)
            if (knobs[n][k] != ai_knob_info[k].default_value)
                custom[n] = 1;
        random_state[n] = seed * 2654435761u + (uint32_t)n * 40503u + 0x9e3779b9u;
        if (!random_state[n])
            random_state[n] = 1;
    }
    return result;
}

int ai_strategies_enabled(void)
{
    if (!set_up)
        ai_strategy_setup();
    return enabled;
}

int ai_strategy_on(int nation)
{
    if (!set_up)
        ai_strategy_setup();
    if (!enabled || nation < 0 || nation >= EUROPEAN_NATION_COUNT || !custom[nation])
        return 0;
    return !is_human_player((int16_t)nation);
}

int ai_knob(int nation, AiKnob knob)
{
    if (!ai_strategy_on(nation))
        return ai_knob_info[knob].default_value;
    return knobs[nation][knob];
}

int ai_knob_scale(int nation, AiKnob knob, int value)
{
    int percent = ai_knob(nation, knob);
    if (percent == 100)
        return value;
    return (int)((long)value * percent / 100);
}

const AiStrategy *ai_strategy_of(int nation)
{
    if (!set_up)
        ai_strategy_setup();
    return nation >= 0 && nation < EUROPEAN_NATION_COUNT ? assigned[nation] : ai_strategies[0];
}

int ai_strategy_random(int nation, int below)
{
    if (below <= 1)
        return 0;
    uint32_t *state = &random_state[nation & 3];
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (int)(x % (uint32_t)below);
}

int ai_strategy_decide(int nation, AiDecision decision, int value, int a, int b)
{
    if (!ai_strategy_on(nation))
        return value;
    const AiStrategy *strategy = assigned[nation];
    if (strategy->decide)
        value = strategy->decide(nation, decision, value, a, b);
    return value;
}

void ai_strategy_turn_begin(int nation)
{
    if (!ai_strategy_on(nation))
        return;
    static const AiKnob traits[3] = {AI_KNOB_AGGRESSION, AI_KNOB_EXPANSION, AI_KNOB_MILITARISM};
    for (int t = 0; t < 3; t++) {
        int value = knobs[nation][traits[t]];
        if (value != AI_KNOB_KEEP)
            set_data_byte((uint16_t)(LEADER_TRAITS + nation * LEADER_TRAITS_SIZE + t), (uint8_t)(int8_t)value);
    }
    if (assigned[nation]->turn_begin)
        assigned[nation]->turn_begin(nation);
}

void ai_strategy_turn_end(int nation)
{
    if (ai_strategy_on(nation) && assigned[nation]->turn_end)
        assigned[nation]->turn_end(nation);
}

int ai_strategy_refuses_tax(int nation, int rate)
{
    if (!ai_strategy_on(nation))
        return 0;
    int refuses = rate > knobs[nation][AI_KNOB_TAX_TOLERANCE];
    return !ai_strategy_decide(nation, AI_DECIDE_ACCEPT_TAX, !refuses, rate, 0);
}

int ai_strategy_boycott_cargo(int nation)
{
    uint16_t record = nation_record((int16_t)nation);
    uint16_t boycotts = data_word((uint16_t)(record + EUROPEAN_NATION_BOYCOTTS));
    int best = -1;
    int32_t most = 0;
    for (int cargo = 0; cargo < CARGO_COUNT; cargo++) {
        if (boycotts & (1u << cargo) || cargo == MUSKETS || cargo == TOOLS || cargo == HORSES)
            continue;
        int32_t sold = data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_VOLUME + 4 * cargo));
        if (sold > most) {
            most = sold;
            best = cargo;
        }
    }
    return best;
}
