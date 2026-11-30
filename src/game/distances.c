/* Distances between tiles and directions (segment 024c). */
#include "frame.h"

/* Exchanges two words (near pointers). */
LIFTED_FAR(swap_words) /* void (int *a, int *b) */
{
    uint16_t a = arg_far(0), b = arg_far(1);
    uint16_t first = RW(DS, a);
    AX = RW(DS, b);
    DX = first;
    WW(DS, a, AX);
    WW(DS, b, DX);
    return_nothing();
}

/* The larger of the two distances along x and y. */
LIFTED_FAR(map_distance_max) /* int (int dx, int dy) */
{
    int16_t dx = (int16_t)arg_far(0), dy = (int16_t)arg_far(1);
    if (dx <= 0)
        dx = (int16_t)-dx;
    if (dy <= 0)
        dy = (int16_t)-dy;
    AX = CX = (uint16_t)(dy < dx ? dx : dy);
}

static uint16_t distance_of(RecompFn measure)
{
    int16_t dx = (int16_t)(arg_far(0) - arg_far(2)), dy = (int16_t)(arg_far(1) - arg_far(3));
    return call_far_function(measure, 2, U16(dx > 0 ? dx : -dx), U16(dy > 0 ? dy : -dy));
}

/* The distance between two tiles as map_distance counts it (the longer side and half the
 * shorter). */
LIFTED_FAR(map_distance_between) /* int (int x1, int y1, int x2, int y2) */
{
    result_word(distance_of(map_distance));
}

/* The larger of the distances along x and y between two tiles. */
LIFTED_FAR(map_distance_max_between) /* int (int x1, int y1, int x2, int y2) */
{
    result_word(distance_of(map_distance_max));
}

/* Whether two directions (0-7, round the compass) are next to each other. */
LIFTED_FAR(directions_adjacent) /* int (int direction, int other) */
{
    uint16_t direction = arg_far(0), other = arg_far(1);
    AX = DX = ((other + 1) & 7) == direction || ((other - 1) & 7) == direction;
}
