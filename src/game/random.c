/* Random numbers (segment 09ef). */
#include "lift.h"

LIFTED_FAR(random_between) /* int (int low, int high): low to high, with rand() */
{
    int16_t low = (int16_t)arg_far(0), high = (int16_t)arg_far(1);
    int16_t random = (int16_t)call_far_function(crt_rand, 0);
    int32_t scaled = (int32_t)random * (int16_t)(high - low + 1);
    AX = (uint16_t)((scaled >> 15) + low);
}
