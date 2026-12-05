/* The computer players' goals (overlay 13): per European nation a list of 64 goals (AI_GOALS)
 * and one of 16 local goals (AI_LOCAL_GOALS), 4-byte records {x, y, kind, priority} kept in
 * descending order of priority (kind -1: an empty place); and a list of 16 candidates
 * (AI_CANDIDATES: {key, priority, two bytes}, key -1: empty) also by priority. */
#include "ai_strategy.h"
#include "helpers.h"

enum { GOAL_COUNT = 64, LOCAL_GOAL_COUNT = 16, CANDIDATE_COUNT = 16 };

static uint16_t goal(int16_t nation, int16_t index) { return (uint16_t)(AI_GOALS + (nation * GOAL_COUNT + index) * AI_GOAL_SIZE); }
static uint16_t local_goal(int16_t nation, int16_t index)
{
    return (uint16_t)(AI_LOCAL_GOALS + (nation * LOCAL_GOAL_COUNT + index) * AI_GOAL_SIZE);
}
static uint16_t candidate(int16_t index) { return (uint16_t)(AI_CANDIDATES + index * AI_CANDIDATE_SIZE); }

static void clear_goal(uint16_t record)
{
    set_data_byte((uint16_t)(record + AI_GOAL_KIND), 0xff);
    set_data_byte((uint16_t)(record + AI_GOAL_PRIORITY), 0);
}

NATIVE_FAR void ai_goal_clear_native(int16_t nation, int16_t index)
{
    clear_goal(goal(nation, index));
}

/* Clears the local goals of the kind within `distance` of x, y. */
NATIVE_FAR void ai_local_goals_clear_near_native(int16_t nation, uint16_t kind, int16_t x, int16_t y, int16_t distance)
{
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++) {
        uint16_t record = local_goal(nation, i);
        if (data_byte((uint16_t)(record + AI_GOAL_KIND)) != (uint8_t)kind)
            continue;
        int16_t away = (int16_t)c_map_distance_between(x, y, (int8_t)data_byte((uint16_t)(record + AI_GOAL_X)), (int8_t)data_byte((uint16_t)(record + AI_GOAL_Y)));
        if (away <= distance)
            clear_goal(record);
    }
}

static void goals_make_room(int16_t nation, int16_t index)
{
    for (int16_t i = GOAL_COUNT - 2; i >= index; i--) {
        set_data_word((uint16_t)(goal(nation, i) + 4), data_word(goal(nation, i)));
        set_data_word((uint16_t)(goal(nation, i) + 6), data_word((uint16_t)(goal(nation, i) + 2)));
    }
}

/* The goals from index move down. */
NATIVE_FAR void ai_goals_make_room_native(int16_t nation, int16_t index)
{
    goals_make_room(nation, index);
}

static void local_goals_make_room(int16_t nation, int16_t index)
{
    for (int16_t i = LOCAL_GOAL_COUNT - 2; i >= index; i--) {
        set_data_word((uint16_t)(local_goal(nation, i) + 4), data_word(local_goal(nation, i)));
        set_data_word((uint16_t)(local_goal(nation, i) + 6), data_word((uint16_t)(local_goal(nation, i) + 2)));
    }
}

NATIVE_FAR void ai_local_goals_make_room_native(int16_t nation, int16_t index)
{
    local_goals_make_room(nation, index);
}

static void candidates_make_room(int16_t index)
{
    for (int16_t i = CANDIDATE_COUNT - 2; i >= index; i--)
        for (uint16_t b = 0; b < AI_CANDIDATE_SIZE; b += 2)
            set_data_word((uint16_t)(candidate(i + 1) + b), data_word((uint16_t)(candidate(i) + b)));
}

NATIVE_FAR void ai_candidates_make_room_native(int16_t index)
{
    candidates_make_room(index);
}

/* The highest priority of the goals at x, y of the kind (0 if none). */
NATIVE_FAR int16_t ai_goal_priority_native(int16_t nation, uint16_t x, uint16_t y, uint16_t kind)
{
    int16_t best = 0;
    for (int16_t i = 0; i < GOAL_COUNT; i++) {
        uint16_t record = goal(nation, i);
        if (data_byte((uint16_t)(record + AI_GOAL_X)) == (uint8_t)x &&
            data_byte((uint16_t)(record + AI_GOAL_Y)) == (uint8_t)y &&
            data_byte((uint16_t)(record + AI_GOAL_KIND)) == (uint8_t)kind &&
            (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)) >= (int8_t)best)
            best = (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY));
    }
    return best;
}

/* Adds a goal in its place by priority, unless the same goal is there with as high a priority. */
static void add_goal(uint16_t (*record_of)(int16_t, int16_t), void (*make_room)(int16_t, int16_t), int16_t count,
                     int16_t nation, uint8_t x, uint8_t y, uint8_t kind, int8_t priority)
{
    for (int16_t i = 0; i < count; i++) {
        uint16_t record = record_of(nation, i);
        if (data_byte((uint16_t)(record + AI_GOAL_X)) == x && data_byte((uint16_t)(record + AI_GOAL_Y)) == y &&
            data_byte((uint16_t)(record + AI_GOAL_KIND)) == kind &&
            (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)) >= priority)
            return;
    }
    for (int16_t i = 0; i < count; i++) {
        uint16_t record = record_of(nation, i);
        if ((int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)) < priority ||
            data_byte((uint16_t)(record + AI_GOAL_KIND)) == 0xff) {
            make_room(nation, i);
            set_data_byte((uint16_t)(record + AI_GOAL_X), x);
            set_data_byte((uint16_t)(record + AI_GOAL_Y), y);
            set_data_byte((uint16_t)(record + AI_GOAL_KIND), kind);
            set_data_byte((uint16_t)(record + AI_GOAL_PRIORITY), (uint8_t)priority);
            return;
        }
    }
}

/* A strategy's priority for a goal (ai_strategy.h: the knob of its kind, then its hook); 0 when
 * the strategy wants none of the kind. */
static int strategy_priority(int16_t nation, uint16_t x, uint16_t y, uint16_t kind, int priority)
{
    AiKnob knob;
    switch ((uint8_t)kind) {
    case AI_GOAL_KIND_SETTLE: knob = AI_KNOB_SETTLE_PRIORITY; break;
    case AI_GOAL_KIND_ATTACK: knob = AI_KNOB_ATTACK_PRIORITY; break;
    case AI_GOAL_KIND_CAPTURE: knob = AI_KNOB_CAPTURE_PRIORITY; break;
    case AI_GOAL_KIND_DEFEND: knob = AI_KNOB_DEFEND_PRIORITY; break;
    case AI_GOAL_KIND_SHIP: knob = AI_KNOB_NAVAL_PRIORITY; break;
    default: knob = AI_KNOB_COUNT; break;
    }
    if (knob != AI_KNOB_COUNT) {
        if (ai_knob(nation, knob) == 0)
            return 0;
        priority = ai_knob_scale(nation, knob, priority);
        if (priority < 1)
            priority = 1;
    }
    priority = ai_strategy_decide(nation, AI_DECIDE_GOAL_PRIORITY, priority, (int8_t)kind,
                                  ((x & 0xff) << 8) | (y & 0xff));
    return priority < 0 ? 0 : priority > 127 ? 127 : priority;
}

NATIVE_FAR void ai_goal_add_native(int16_t nation, uint16_t x, uint16_t y, uint16_t kind, uint16_t priority)
{
    if (ai_strategy_on(nation)) {
        int wanted = strategy_priority(nation, x, y, kind, (int8_t)priority);
        if (!wanted)
            return;
        priority = (uint16_t)wanted;
    }
    add_goal(goal, goals_make_room, GOAL_COUNT, nation, (uint8_t)x, (uint8_t)y, (uint8_t)kind, (int8_t)priority);
}

NATIVE_FAR void ai_local_goal_add_native(int16_t nation, uint16_t x, uint16_t y, uint16_t kind, uint16_t priority)
{
    if (ai_strategy_on(nation)) {
        int wanted = strategy_priority(nation, x, y, kind, (int8_t)priority);
        if (!wanted)
            return;
        priority = (uint16_t)wanted;
    }
    add_goal(local_goal, local_goals_make_room, LOCAL_GOAL_COUNT, nation, (uint8_t)x, (uint8_t)y, (uint8_t)kind,
             (int8_t)priority);
}

NATIVE_FAR void ai_candidate_add_native(uint16_t key, int16_t priority, uint16_t a, uint16_t b)
{
    for (int16_t i = 0; i < CANDIDATE_COUNT; i++) {
        uint16_t record = candidate(i);
        if ((int16_t)data_word((uint16_t)(record + AI_CANDIDATE_PRIORITY)) < priority ||
            (int16_t)data_word((uint16_t)(record + AI_CANDIDATE_KEY)) < 0) {
            candidates_make_room(i);
            set_data_word((uint16_t)(record + AI_CANDIDATE_KEY), key);
            set_data_word((uint16_t)(record + AI_CANDIDATE_PRIORITY), (uint16_t)priority);
            set_data_byte((uint16_t)(record + 4), (uint8_t)a);
            set_data_byte((uint16_t)(record + 5), (uint8_t)b);
            return;
        }
    }
}

NATIVE_FAR void ai_candidates_clear_native(void)
{
    for (int16_t i = 0; i < CANDIDATE_COUNT; i++)
        set_data_word((uint16_t)(candidate(i) + AI_CANDIDATE_KEY), 0xffff);
}

/* The goals become the local goals (in their order of priority). */
NATIVE_FAR void ai_goals_reset_from_local_native(int16_t nation)
{
    for (int16_t i = 0; i < GOAL_COUNT; i++)
        clear_goal(goal(nation, i));
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++) {
        uint16_t record = local_goal(nation, i);
        if ((int8_t)data_byte((uint16_t)(record + AI_GOAL_KIND)) >= 0)
            add_goal(goal, goals_make_room, GOAL_COUNT, nation, data_byte((uint16_t)(record + AI_GOAL_X)),
                     data_byte((uint16_t)(record + AI_GOAL_Y)), data_byte((uint16_t)(record + AI_GOAL_KIND)),
                     (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)));
    }
}

NATIVE_FAR void ai_local_goals_clear_native(int16_t nation)
{
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++)
        clear_goal(local_goal(nation, i));
}
