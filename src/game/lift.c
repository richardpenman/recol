/* Verification of the hand-written replacements against the recompiled originals (lift.h). */
#include "lift.h"
#include "dos/machine.h"
#include "dos/sound.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int name_listed(const char *list, const char *name)
{
    size_t n = strlen(name);
    for (const char *p = list; (p = strstr(p, name)) != NULL; p += n)
        if ((p == list || p[-1] == ',') && (p[n] == 0 || p[n] == ','))
            return 1;
    return 0;
}

#ifdef RECOL_STANDALONE
/* The standalone build has no original code: none to run, none to check against. */
int lift_running_original(const char *name)
{
    (void)name;
    (void)name_listed;
    return 0;
}

int lift_verifying(const char *name)
{
    (void)name;
    return 0;
}

void lift_no_original(const char *name)
{
    fprintf(stderr, "recol: %s asked for the original code, which the standalone build does not have\n", name);
    machine_fatal();
}
#else
int lift_running_original(const char *name)
{
    const char *list = getenv("RECOL_ORIGINAL");
    return list && name_listed(list, name);
}

int lift_verifying(const char *name)
{
    const char *list = getenv("RECOL_VERIFY");
    if (!list)
        return 0;
    if (strcmp(list, "all") == 0)
        return 1;
    /* "all,-name,-name...": all but those (callers left unchecked so that what they call is
     * checked on its own calls: a call made while one is checked is not) */
    if (strncmp(list, "all,", 4) == 0) {
        size_t n = strlen(name);
        for (const char *p = list; (p = strstr(p, name)) != NULL; p += n)
            if (p > list && p[-1] == '-' && p[-2] == ',' && (p[n] == 0 || p[n] == ','))
                return 0;
        return 1;
    }
    return name_listed(list, name);
}
#endif

int lift_poll_countdown;

void lift_poll(void)
{
    lift_poll_countdown = 32;
    machine_host_poll();
}

uint16_t far_string_length(FarPointer string)
{
    uint16_t length = 0;
    while (far_byte(string, length))
        length++;
    return length;
}

void far_string_copy(FarPointer destination, FarPointer source)
{
    uint16_t index = 0;
    uint8_t byte;
    do {
        byte = far_byte(source, index);
        set_far_byte(destination, index++, byte);
    } while (byte);
}

void far_string_append(FarPointer destination, FarPointer source)
{
    far_string_copy(far_pointer_add(destination, far_string_length(destination)), source);
}

void far_string_append_text(FarPointer destination, const char *text)
{
    FarPointer end = far_pointer_add(destination, far_string_length(destination));
    uint16_t index = 0;
    do
        set_far_byte(end, index, (uint8_t)text[index]);
    while (text[index++]);
}

static uint16_t call_with_arguments(RecompFn function, int caller_pops, int count, va_list list, int near)
{
    uint16_t arguments[16];
    for (int i = 0; i < count && i < 16; i++)
        arguments[i] = (uint16_t)va_arg(list, int);
    for (int i = count - 1; i >= 0; i--)
        PUSH(arguments[i]);
    PUSH(0);    /* the return address: nothing looks at it */
    if (!near)
        PUSH(0);
    function();
    if (caller_pops)
        SP = (uint16_t)(SP + 2 * count);
    return AX;
}

uint16_t call_far_function(RecompFn function, int count, ...)
{
    va_list list;
    va_start(list, count);
    uint16_t result = call_with_arguments(function, 1, count, list, 0);
    va_end(list);
    return result;
}

uint16_t call_far_function_popping(RecompFn function, int count, ...)
{
    va_list list;
    va_start(list, count);
    uint16_t result = call_with_arguments(function, 0, count, list, 0);
    va_end(list);
    return result;
}

uint16_t call_near_function(RecompFn function, int count, ...)
{
    va_list list;
    va_start(list, count);
    uint16_t result = call_with_arguments(function, 1, count, list, 1);
    va_end(list);
    return result;
}

uint16_t call_near_function_popping(RecompFn function, int count, ...)
{
    va_list list;
    va_start(list, count);
    uint16_t result = call_with_arguments(function, 0, count, list, 1);
    va_end(list);
    return result;
}

int lift_result_long, lift_result_byte, lift_result_void, lift_result_carry;
/* Set by native_no_result() (NATIVE_RESULT_SOMETIMES), cleared by the entry or c_NAME. */
int native_result_omitted;

#ifdef RECOL_STANDALONE
void lift_verify_call(const char *name, RecompFn original, RecompFn replacement, int far)
{
    (void)original;
    (void)replacement;
    (void)far;
    lift_no_original(name);
}
#else
static uint8_t *snapshot, *after_original;

/* How often each replacement was verified, for the summary at exit. */
static struct {
    const char *name;
    long seen, calls, failures;
} verified[2048];
static int verified_count;

static void print_verify_summary(void)
{
    for (int i = 0; i < verified_count; i++)
        fprintf(stderr, "verified %s: %ld of %ld calls, %ld differing\n", verified[i].name, verified[i].calls,
                verified[i].seen, verified[i].failures);
    /* RECOL_VERIFY_SUMMARY=file: the whole summary appended to the file too (the tests print only
     * its end): which replacements ran at all */
    const char *path = getenv("RECOL_VERIFY_SUMMARY");
    FILE *file = path ? fopen(path, "a") : NULL;
    if (file) {
        for (int i = 0; i < verified_count; i++)
            fprintf(file, "verified %s: %ld of %ld calls, %ld differing\n", verified[i].name, verified[i].calls,
                    verified[i].seen, verified[i].failures);
        fclose(file);
    }
}

static int verified_index(const char *name)
{
    for (int i = 0; i < verified_count; i++)
        if (verified[i].name == name)
            return i;
    if (verified_count == 0)
        atexit(print_verify_summary);
    if (verified_count == 2048)
        return 2047;
    verified[verified_count].name = name;
    return verified_count++;
}

void lift_verify_call(const char *name, RecompFn original, RecompFn replacement, int far)
{
    static long calls, failures;
    static int depth;
    int index = verified_index(name);
    (void)far;
    /* a replacement called while one is verified: the memory snapshots are in use, and it is
     * checked on its own calls */
    if (depth) {
        /* (what it says of its result is its own: the caller's result is checked as the caller
         * says) */
        int result_long = lift_result_long, result_byte = lift_result_byte, result_void = lift_result_void,
            result_carry = lift_result_carry;
        replacement();
        lift_result_long = result_long;
        lift_result_byte = result_byte;
        lift_result_void = result_void;
        lift_result_carry = result_carry;
        return;
    }
    /* every call at first, then one in 32 (comparing all the memory takes a while) */
    if (++verified[index].seen > 2000 && verified[index].seen % 32) {
        replacement();
        return;
    }
    if (!snapshot) {
        snapshot = malloc(MEM_SIZE);
        after_original = malloc(MEM_SIZE);
        if (!snapshot || !after_original) {
            replacement();
            return;
        }
    }
    cpu_irq_hold++;
    cpu_irq_hold_owner = name;
    cpu_irq_hold_polls = 0;
    Cpu before = cpu;
    int ret_before = ret_sp;
    memcpy(snapshot, mem, MEM_SIZE);
    /* the sound chip and the ports too: the sound driver reads them into memory */
    static unsigned char *opl_before, *opl_after, *cards_before, *cards_after;
    if (!opl_before) {
        opl_before = malloc(opl_state_size());
        opl_after = malloc(opl_state_size());
        cards_before = malloc(sound_state_size());
        cards_after = malloc(sound_state_size());
    }
    opl_state_save(opl_before);
    sound_state_save(cards_before);
    int ports_before[5], ports_after[5];
    ports_state_save(ports_before);
    ems_verify_begin();
    machine_clock_keep();   /* (the timer's port answers from the clock, which polling advances) */
    depth++;
    dos_journal_record();
    /* the sound ports' writes, compared: the original's (not logged: the replacement's are, as
     * they are the ones kept) */
    static PortCapture original_writes, replacement_writes;
    original_writes.count = replacement_writes.count = 0;
    port_capture = &original_writes;
    port_log_paused++;
    original();
    port_log_paused--;
    port_capture = NULL;
    Cpu orig = cpu;
    int orig_carry = CF();
    memcpy(after_original, mem, MEM_SIZE);
    memcpy(mem, snapshot, MEM_SIZE);
    opl_state_save(opl_after);
    opl_state_load(opl_before);
    ports_state_save(ports_after);
    ports_state_load(ports_before);
    sound_state_save(cards_after);
    sound_state_load(cards_before);
    ems_verify_between();
    cpu = before;
    ret_sp = ret_before;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
    lift_result_carry = 0;
    dos_journal_replay();
    machine_clock_restore();
    port_capture = &replacement_writes;
    replacement();
    port_capture = NULL;
    char journal_diff[64] = "";
    int journal_differs = dos_journal_end(journal_diff, sizeof journal_diff);
    depth--;
    cpu_irq_hold--;
    calls++;
    verified[index].calls++;
    char diffs[512] = "";
    size_t len = 0;
    if (journal_differs)
        len += (size_t)snprintf(diffs + len, sizeof diffs - len, "%s", journal_diff);
    if (original_writes.count != replacement_writes.count ||
        memcmp(original_writes.writes, replacement_writes.writes, original_writes.count * sizeof *original_writes.writes)) {
        size_t i = 0;
        while (i < original_writes.count && i < replacement_writes.count &&
               original_writes.writes[i] == replacement_writes.writes[i])
            i++;
        len += (size_t)snprintf(diffs + len, sizeof diffs - len, " port writes (%zu, %zu) differ at %zu:", original_writes.count,
                                replacement_writes.count, i);
        if (i < original_writes.count)
            len += (size_t)snprintf(diffs + len, sizeof diffs - len, " %x<-%02x", original_writes.writes[i] >> 8,
                                    original_writes.writes[i] & 0xff);
        if (i < replacement_writes.count)
            len += (size_t)snprintf(diffs + len, sizeof diffs - len, " != %x<-%02x", replacement_writes.writes[i] >> 8,
                                    replacement_writes.writes[i] & 0xff);
    }
#define CHECK(reg)                                                                       \
    if (orig.reg != cpu.reg)                                                             \
        len += (size_t)snprintf(diffs + len, sizeof diffs - len, " " #reg " %04x != %04x", \
                                (unsigned)orig.reg, (unsigned)cpu.reg);
    if (lift_result_void) { } else if (lift_result_byte) { CHECK(a.b.l) } else { CHECK(a.w) }
    if (lift_result_carry && orig_carry != CF())
        len += (size_t)snprintf(diffs + len, sizeof diffs - len, " CF %d != %d", orig_carry, CF());
    if (lift_result_long) { CHECK(d.w) } CHECK(si) CHECK(di) CHECK(bp) CHECK(sp) CHECK(ds) CHECK(ss)
    /* RECOL_VERIFY_POLLS: the interrupt polls counted too (their countdown: the replacement polls
     * where the original does, for the same timing; the sound drivers in C) */
    if (getenv("RECOL_VERIFY_POLLS")) { CHECK(irq_countdown) }
#undef CHECK
    /* the stack below the caller's frame is the callee's scratch space: not compared */
    uint32_t scratch_end = LIN(before.ss, before.sp), scratch_start = scratch_end - 0x1000;
    for (uint32_t a = 0; a < MEM_SIZE; a++)
        if (after_original[a] != mem[a] && !(a >= scratch_start && a < scratch_end)) {
            if (len < sizeof diffs - 40)
                len += (size_t)snprintf(diffs + len, sizeof diffs - len, " memory %05x (SS:%04x, SP at the call %04x): %02x != %02x",
                                        (unsigned)a, (unsigned)(a - LIN(before.ss, 0)) & 0xFFFF, (unsigned)before.sp,
                                        after_original[a], mem[a]);
            break;
        }
    if (len) {
        failures++;
        verified[index].failures++;
        fprintf(stderr, "verify %s (call %ld, %ld differing):%s\n", name, calls, failures, diffs);
        /* go on with the original's results */
        memcpy(mem, after_original, MEM_SIZE);
        opl_state_load(opl_after);
        ports_state_load(ports_after);
        sound_state_load(cards_after);
        cpu = orig;
    }
    ems_verify_end(len != 0);
}
#endif
