/* Verification of the hand-written replacements against the recompiled originals (lift.h). */
#include "lift.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lift_verifying(const char *name)
{
    const char *list = getenv("RECOL_VERIFY");
    if (!list)
        return 0;
    if (strcmp(list, "all") == 0)
        return 1;
    size_t n = strlen(name);
    for (const char *p = list; (p = strstr(p, name)) != NULL; p += n)
        if ((p == list || p[-1] == ',') && (p[n] == 0 || p[n] == ','))
            return 1;
    return 0;
}

static uint8_t *snapshot, *after_original;
int lift_result_long;

void lift_verify_call(const char *name, RecompFn original, RecompFn replacement, int far)
{
    static long calls, failures;
    (void)far;
    if (!snapshot) {
        snapshot = malloc(MEM_SIZE);
        after_original = malloc(MEM_SIZE);
        if (!snapshot || !after_original) {
            replacement();
            return;
        }
    }
    cpu_irq_hold++;
    Cpu before = cpu;
    int ret_before = ret_sp;
    memcpy(snapshot, mem, MEM_SIZE);
    original();
    Cpu orig = cpu;
    memcpy(after_original, mem, MEM_SIZE);
    memcpy(mem, snapshot, MEM_SIZE);
    cpu = before;
    ret_sp = ret_before;
    lift_result_long = 0;
    replacement();
    cpu_irq_hold--;
    calls++;
    char diffs[512] = "";
    size_t len = 0;
#define CHECK(reg)                                                                       \
    if (orig.reg != cpu.reg)                                                             \
        len += (size_t)snprintf(diffs + len, sizeof diffs - len, " " #reg " %04x != %04x", \
                                (unsigned)orig.reg, (unsigned)cpu.reg);
    CHECK(a.w) if (lift_result_long) { CHECK(d.w) } CHECK(si) CHECK(di) CHECK(bp) CHECK(sp) CHECK(ds) CHECK(ss)
#undef CHECK
    /* the stack below the caller's frame is the callee's scratch space: not compared */
    uint32_t scratch_end = LIN(before.ss, before.sp), scratch_start = scratch_end - 0x1000;
    for (uint32_t a = 0; a < MEM_SIZE; a++)
        if (after_original[a] != mem[a] && !(a >= scratch_start && a < scratch_end)) {
            if (len < sizeof diffs - 40)
                len += (size_t)snprintf(diffs + len, sizeof diffs - len, " memory %05x: %02x != %02x",
                                        (unsigned)a, after_original[a], mem[a]);
            break;
        }
    if (len) {
        failures++;
        fprintf(stderr, "verify %s (call %ld, %ld differing):%s\n", name, calls, failures, diffs);
        /* go on with the original's results */
        memcpy(mem, after_original, MEM_SIZE);
        cpu = orig;
    }
}
