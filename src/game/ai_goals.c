/* The computer players' goals (overlay 13): per European nation a list of 64 goals (AI_GOALS)
 * and one of 16 local goals (AI_LOCAL_GOALS), 4-byte records {x, y, kind, priority} kept in
 * descending order of priority (kind -1: an empty place); and a list of 16 candidates
 * (AI_CANDIDATES: {key, priority, two bytes}, key -1: empty) also by priority. */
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

LIFTED_FAR(ai_goal_clear) /* void (int nation, int index) */
{
    clear_goal(goal((int16_t)arg_far(0), (int16_t)arg_far(1)));
    return_nothing();
}

/* Clears the local goals of the kind within `distance` of x, y. */
LIFTED_FAR(ai_local_goals_clear_near) /* void (int nation, int kind, int x, int y, int distance) */
{
    int16_t nation = (int16_t)arg_far(0);
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++) {
        uint16_t record = local_goal(nation, i);
        if (data_byte((uint16_t)(record + AI_GOAL_KIND)) != (uint8_t)arg_far(1))
            continue;
        int16_t distance = (int16_t)CALLF(map_distance_between, arg_far(2), arg_far(3),
                                         U16((int8_t)data_byte((uint16_t)(record + AI_GOAL_X))),
                                         U16((int8_t)data_byte((uint16_t)(record + AI_GOAL_Y))));
        if (distance <= (int16_t)arg_far(4))
            clear_goal(record);
    }
    return_nothing();
}

static void goals_make_room(int16_t nation, int16_t index)
{
    for (int16_t i = GOAL_COUNT - 2; i >= index; i--) {
        set_data_word((uint16_t)(goal(nation, i) + 4), data_word(goal(nation, i)));
        set_data_word((uint16_t)(goal(nation, i) + 6), data_word((uint16_t)(goal(nation, i) + 2)));
    }
}

LIFTED_FAR(ai_goals_make_room) /* void (int nation, int index): the goals from index move down */
{
    goals_make_room((int16_t)arg_far(0), (int16_t)arg_far(1));
    return_nothing();
}

static void local_goals_make_room(int16_t nation, int16_t index)
{
    for (int16_t i = LOCAL_GOAL_COUNT - 2; i >= index; i--) {
        set_data_word((uint16_t)(local_goal(nation, i) + 4), data_word(local_goal(nation, i)));
        set_data_word((uint16_t)(local_goal(nation, i) + 6), data_word((uint16_t)(local_goal(nation, i) + 2)));
    }
}

LIFTED_FAR(ai_local_goals_make_room) /* void (int nation, int index) */
{
    local_goals_make_room((int16_t)arg_far(0), (int16_t)arg_far(1));
    return_nothing();
}

static void candidates_make_room(int16_t index)
{
    for (int16_t i = CANDIDATE_COUNT - 2; i >= index; i--)
        for (uint16_t b = 0; b < AI_CANDIDATE_SIZE; b += 2)
            set_data_word((uint16_t)(candidate(i + 1) + b), data_word((uint16_t)(candidate(i) + b)));
}

LIFTED_FAR(ai_candidates_make_room) /* void (int index) */
{
    candidates_make_room((int16_t)arg_far(0));
    return_nothing();
}

/* The highest priority of the goals at x, y of the kind (0 if none). */
LIFTED_FAR(ai_goal_priority) /* int (int nation, int x, int y, int kind) */
{
    int16_t nation = (int16_t)arg_far(0), best = 0;
    for (int16_t i = 0; i < GOAL_COUNT; i++) {
        uint16_t record = goal(nation, i);
        if (data_byte((uint16_t)(record + AI_GOAL_X)) == (uint8_t)arg_far(1) &&
            data_byte((uint16_t)(record + AI_GOAL_Y)) == (uint8_t)arg_far(2) &&
            data_byte((uint16_t)(record + AI_GOAL_KIND)) == (uint8_t)arg_far(3) &&
            (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)) >= (int8_t)best)
            best = (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY));
    }
    AX = (uint16_t)best;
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

LIFTED_FAR(ai_goal_add) /* void (int nation, int x, int y, int kind, int priority) */
{
    add_goal(goal, goals_make_room, GOAL_COUNT, (int16_t)arg_far(0), (uint8_t)arg_far(1), (uint8_t)arg_far(2),
             (uint8_t)arg_far(3), (int8_t)arg_far(4));
    return_nothing();
}

LIFTED_FAR(ai_local_goal_add) /* void (int nation, int x, int y, int kind, int priority) */
{
    add_goal(local_goal, local_goals_make_room, LOCAL_GOAL_COUNT, (int16_t)arg_far(0), (uint8_t)arg_far(1),
             (uint8_t)arg_far(2), (uint8_t)arg_far(3), (int8_t)arg_far(4));
    return_nothing();
}

LIFTED_FAR(ai_candidate_add) /* void (int key, int priority, int a, int b) */
{
    int16_t priority = (int16_t)arg_far(1);
    return_nothing();
    for (int16_t i = 0; i < CANDIDATE_COUNT; i++) {
        uint16_t record = candidate(i);
        if ((int16_t)data_word((uint16_t)(record + AI_CANDIDATE_PRIORITY)) < priority ||
            (int16_t)data_word((uint16_t)(record + AI_CANDIDATE_KEY)) < 0) {
            candidates_make_room(i);
            set_data_word((uint16_t)(record + AI_CANDIDATE_KEY), arg_far(0));
            set_data_word((uint16_t)(record + AI_CANDIDATE_PRIORITY), (uint16_t)priority);
            set_data_byte((uint16_t)(record + 4), (uint8_t)arg_far(2));
            set_data_byte((uint16_t)(record + 5), (uint8_t)arg_far(3));
            return;
        }
    }
}

LIFTED_FAR(ai_candidates_clear) /* void (void) */
{
    for (int16_t i = 0; i < CANDIDATE_COUNT; i++)
        set_data_word((uint16_t)(candidate(i) + AI_CANDIDATE_KEY), 0xffff);
    return_nothing();
}

/* The goals become the local goals (in their order of priority). */
LIFTED_FAR(ai_goals_reset_from_local) /* void (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    for (int16_t i = 0; i < GOAL_COUNT; i++)
        clear_goal(goal(nation, i));
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++) {
        uint16_t record = local_goal(nation, i);
        if ((int8_t)data_byte((uint16_t)(record + AI_GOAL_KIND)) >= 0)
            add_goal(goal, goals_make_room, GOAL_COUNT, nation, data_byte((uint16_t)(record + AI_GOAL_X)),
                     data_byte((uint16_t)(record + AI_GOAL_Y)), data_byte((uint16_t)(record + AI_GOAL_KIND)),
                     (int8_t)data_byte((uint16_t)(record + AI_GOAL_PRIORITY)));
    }
    return_nothing();
}

LIFTED_FAR(ai_local_goals_clear) /* void (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    for (int16_t i = 0; i < LOCAL_GOAL_COUNT; i++)
        clear_goal(local_goal(nation, i));
    return_nothing();
}
