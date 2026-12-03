/* Distances between tiles and directions (segment 024c). */
#include "frame.h"

/* Exchanges two words (near pointers). */
NATIVE_FAR void swap_words_native(uint16_t a, uint16_t b)
{
    uint16_t first = RW(DS, a), second = RW(DS, b);
    WW(DS, a, second);
    WW(DS, b, first);
    /* (the registers as the original leaves them) */
    AX = second;
    DX = first;
}

/* The larger of the two distances along x and y. */
NATIVE_FAR int16_t map_distance_max_native(int16_t dx, int16_t dy)
{
    if (dx <= 0)
        dx = (int16_t)-dx;
    if (dy <= 0)
        dy = (int16_t)-dy;
    CX = (uint16_t)(dy < dx ? dx : dy);  /* (as the original leaves it) */
    return dy < dx ? dx : dy;
}

static int16_t magnitude(int16_t d) { return (int16_t)(d > 0 ? d : -d); }

/* The distance between two tiles as map_distance counts it (the longer side and half the
 * shorter). */
NATIVE_FAR int16_t map_distance_between_native(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    return c_map_distance(magnitude((int16_t)(x1 - x2)), magnitude((int16_t)(y1 - y2)));
}

/* The larger of the distances along x and y between two tiles. */
NATIVE_FAR int16_t map_distance_max_between_native(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    return c_map_distance_max(magnitude((int16_t)(x1 - x2)), magnitude((int16_t)(y1 - y2)));
}

/* Whether two directions (0-7, round the compass) are next to each other. */
NATIVE_FAR int16_t directions_adjacent_native(uint16_t direction, uint16_t other)
{
    int16_t adjacent = ((other + 1) & 7) == direction || ((other - 1) & 7) == direction;
    DX = (uint16_t)adjacent;  /* (as the original leaves it) */
    return adjacent;
}
