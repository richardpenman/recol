/* Numbers: random numbers (segment 09ef), clamping (segment 024c). */
#include "lift.h"
#include "game/fixes.h"

LIFTED_FAR(random_between) /* int (int low, int high): low to high, with rand() */
{
    int16_t low = (int16_t)arg_far(0), high = (int16_t)arg_far(1);
    int16_t random = (int16_t)call_far_function(crt_rand, 0);
    int32_t scaled = (int32_t)random * (int16_t)(high - low + 1);
    AX = (uint16_t)((scaled >> 15) + low);
}

LIFTED_FAR(clamp) /* int (int low, int value, int high) */
{
    int16_t low = (int16_t)arg_far(0), value = (int16_t)arg_far(1), high = (int16_t)arg_far(2);
    if (value < low)
        value = low;
    if (value > high)
        value = high;
    AX = (uint16_t)value;
    DX = (uint16_t)value;
}

/* Seeds the random numbers from the BIOS timer (15 bits), or with the fixed seed (RECOL_SEED;
 * the recompiler hooks the original the same way: HOOKS in tools/recomp/recomp.py). */
static void seed_from_clock(void)
{
    uint16_t ticks = machine_seed >= 0 ? (uint16_t)machine_seed : call_far_function(bios_timer_ticks, 0);
    call_far_function(crt_srand, 1, (uint16_t)(ticks & 0x7fff));
    return_nothing();
}

LIFTED_FAR(random_seed_from_clock) /* void (void) */
{
    seed_from_clock();
}

/* The fix for the streaks of wins and losses (FIX_RANDOM, docs/FIXES.md): the original reseeds
 * from the clock before nearly every random event, and the first rand() after srand() moves by
 * only about 3 in 32768 per tick of the clock, so events close in time get nearly the same
 * number. Fixed, the clock seeds the numbers once and they then run on; a fixed seed given in
 * between (random_seed: a colony's layout, a village's teaching) is undone by the next reseed,
 * which puts back the numbers as they were before it. */
#define RAND_STATE 0x28EE   /* rand()'s 32-bit state (crt.c) */
static int reseeded;
static int seed_saved;
static uint16_t saved_state[2];

LIFTED_FAR(random_seed) /* void (int seed) */
{
    if (fix_enabled(FIX_RANDOM) && reseeded && !seed_saved) {
        saved_state[0] = data_word(RAND_STATE);
        saved_state[1] = data_word(RAND_STATE + 2);
        seed_saved = 1;
    }
    call_far_function(crt_srand, 1, (uint16_t)(arg_far(0) & 0x7fff));
    return_nothing();
}

/* The same as random_seed_from_clock: its callers pass a seed, which it does not use. */
LIFTED_FAR(random_reseed) /* void (int ignored) */
{
    if (fix_enabled(FIX_RANDOM) && reseeded) {
        if (seed_saved) {
            set_data_word(RAND_STATE, saved_state[0]);
            set_data_word(RAND_STATE + 2, saved_state[1]);
            seed_saved = 0;
        }
        return_nothing();
        return;
    }
    reseeded = 1;
    seed_from_clock();
}
