/* The sound drivers in C (src/game/sound_c_driver.h): DOS tells which file it loaded
 * (sound_c_driver_loaded: the C runs in its place if it is a version the C is of, known by a
 * checksum of its code), and the machine sends the calls to an address in it (its entries, the
 * interrupt handlers it installs) here (sound_c_driver_call, from machine_foreign_call). */
#include <stdio.h>
#include <stdlib.h>

#include "sound_c_driver.h"

static const SoundCDriver *const drivers[] = {&adlib_driver, &pas_driver, &roland_driver, &gm_driver};

const SoundCDriver *c_driver;
uint16_t c_driver_segment;

static uint32_t checksum(const uint8_t *bytes, size_t size)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

int sound_c_driver_loaded(const char *name, uint16_t segment, const uint8_t *image, size_t size)
{
    c_driver = NULL;
    c_driver_segment = 0;
    for (size_t i = 0; i < sizeof drivers / sizeof drivers[0]; i++) {
        const SoundCDriver *driver = drivers[i];
        if (size < (size_t)driver->code_size + driver->data_size)
            continue;
        uint32_t sum = checksum(image, driver->code_size);
        if (getenv("RECOL_DRIVER_CHECKSUM"))
            fprintf(stderr, "recol: %s: %08x (%s's: %08x)\n", name, sum, driver->name, driver->checksum);
        if (sum == driver->checksum) {
            c_driver = driver;
            c_driver_segment = segment;
            return 1;
        }
    }
    return 0;
}

int sound_c_driver_active(void) { return c_driver_segment != 0; }

/* Whether a segment is the files' driver's, which has no x86 code: every call or jump to it goes
 * to its C, the interpreter's too (src/dos/interp.c). */
int sound_files_driver_segment(uint16_t segment)
{
    return c_driver == &files_driver && c_driver_segment && segment == c_driver_segment;
}

void c_driver_far_call(uint16_t segment, uint16_t offset)
{
    PUSH(c_driver_segment);
    PUSH(0);
    cpu_call_far(segment, offset);
}

static uint8_t from_bcd(uint8_t value) { return (uint8_t)((value >> 4) * 10 + (value & 0xf)); }
void c_driver_time_from_clock(void)
{
    AH = 2;
    cpu_int(0x1a);
    uint8_t hours = from_bcd(CH), minutes = from_bcd(CL), seconds = from_bcd(DH);
    CH = hours;
    CL = minutes;
    DH = seconds;
    DL = 0;
    AH = 0x2d;
    cpu_int(0x21);
}

/* ASOUND.COL's 0fe4, PSOUND.COL's 016a: the mixer driver found (once): its version, its entries
 * (the first; the fifth if it has 4 or more). */
void c_driver_mixer_pas_find(const CDriverMixerPas *mixer)
{
    if (db(mixer->found))
        return;
    AX = 0xbc00;
    BX = 0x3f3f;
    CX = 0;
    DX = 0;
    cpu_int(0x2f);
    if (BH != 0x6d || CL != 0x76)
        return;
    AX = 0xbc01;
    cpu_int(0x2f);
    set_dw(mixer->version, BX);
    set_dw(mixer->version_2, CX);
    uint16_t es = ES, si = SI;
    CX = 0;
    AX = 0xbc03;
    cpu_int(0x2f);
    SI = BX;
    ES = DX;
    set_dw(mixer->calls, CX);
    set_cw(mixer->call, RW(ES, SI));
    set_cw((uint16_t)(mixer->call + 2), RW(ES, (uint16_t)(SI + 2)));
    if (CX >= 4) {
        set_cw(mixer->call_2, RW(ES, (uint16_t)(SI + 0x10)));
        set_cw((uint16_t)(mixer->call_2 + 2), RW(ES, (uint16_t)(SI + 0x12)));
    }
    SI = si;
    ES = es;
    set_db(mixer->found, 1);
}

/* ASOUND.COL's 1151, 116e; PSOUND.COL's 02e6, 0303 (with 02e0's wait). */
uint16_t c_driver_mixer_22_read(uint16_t music_port, uint8_t index)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(2 + music_port);
    out(port, 0xff);
    out(port, index);
    uint8_t value = in((uint16_t)(port + 1));
    out((uint16_t)(port + 1), 0xfe);
    cpu_set_flags(flags);
    return (uint16_t)(index << 8 | value);
}
void c_driver_mixer_22_write(uint16_t music_port, uint8_t index, uint8_t value)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(2 + music_port);
    out(port, 0xff);
    out(port, index);
    out((uint16_t)(port + 1), value);
    while (in(port) & 0xc0)
        POLL();
    out(port, 0xfe);
    cpu_set_flags(flags);
}

#ifndef RECOL_STANDALONE
static uint16_t original_segment, original_offset;
static void run_original(void) { interp_run(original_segment, original_offset); }
#endif

int sound_c_driver_call(uint16_t segment, uint16_t offset)
{
    if (!c_driver_segment || segment != c_driver_segment)
        return 0;
    const SoundCDriver *driver = c_driver;
    SoundCEntry irq_entries[2] = {
        {(uint16_t)(DIGI_IRQ_TEST_HANDLER + driver->digitized.code_delta), driver->irq_test_name, digi_irq_test_entry},
        {(uint16_t)(DIGI_IRQ_HANDLER + driver->digitized.code_delta), driver->irq_name, digi_irq_entry},
    };
    const SoundCEntry *entry = NULL;
    int checked = 1;
    for (int i = 0; i < 5; i++)
        if (driver->entries[i].offset == offset) {
            entry = &driver->entries[i];
            /* init and shutdown are not checked call by call: init waits for the card's
             * interrupt, which the check holds; shutdown ends the card's EMS
             * (tests/verify_sound_driver.py compares whole games instead) */
            checked = i != 0 && i != 2;
        }
    for (int i = 0; i < 2; i++)
        if (irq_entries[i].offset == offset)
            entry = &irq_entries[i];
    for (const SoundCEntry *more = driver->more_entries; more && more->entry; more++)
        if (more->offset == offset)
            entry = more;
    if (!entry)
        return 0;
#ifndef RECOL_STANDALONE
    /* the files' driver has no original (its segment holds only a header): never run or checked
     * against one */
    if (driver == &files_driver) {
        entry->entry();
        return 1;
    }
    static const SoundCDriver *original_of;
    static int original;
    if (original_of != driver) {
        original_of = driver;
        original = lift_running_original(driver->name);
    }
    if (original)
        return 0;
    if (checked && lift_verifying(entry->name)) {
        original_segment = segment;
        original_offset = offset;
        lift_verify_call(entry->name, run_original, entry->entry, 1);
        return 1;
    }
#else
    (void)checked;
#endif
    entry->entry();
    return 1;
}
