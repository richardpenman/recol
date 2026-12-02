/* The game's sound drivers (*SOUND.COL) in C: what they share (src/game/sound_drivers.c: which
 * one is loaded, the calls to it; src/game/sound_digitized.c: the digitized sounds on the Sound
 * Blaster family, the same module in the four drivers). Each driver's own part (its music) is in
 * its file: adlib_driver.c (ASOUND.COL), pas_driver.c (PSOUND.COL), midi_driver.c (RSOUND.COL,
 * GSOUND.COL).
 *
 * The game loads a driver's file as an overlay (DOS's exec, function 3) and calls it through the
 * five far entries of its header (src/game/sound_driver.c): init, command, shutdown, tick,
 * service. The file's image stays in memory as DOS loaded it: its code (not run) and its data
 * (the music's scores, the instruments, the variables), which the C reads and writes where the
 * original does. Nothing of the files is in this source: their addresses only. The machine sends
 * the calls to the driver's code here (sound_c_driver_call, from machine_foreign_call) instead of
 * to the interpreter; RECOL_ORIGINAL=<name> (adlib_driver, pas_driver, roland_driver, gm_driver)
 * interprets the original, and RECOL_VERIFY=<name>_command,... checks each call against it.
 *
 * The C does what the x86 does to the machine, in the same order: the same port reads and writes,
 * the same DOS, EMS and BIOS calls, the same memory; the interrupts polled where the interpreter
 * polls them (every jump backwards, POLL), with the interrupt flag as the original sets it; and
 * the registers the callers see. */
#ifndef RECOL_SOUND_C_DRIVER_H
#define RECOL_SOUND_C_DRIVER_H

#include <stddef.h>
#include <stdint.h>

#include "dos/machine.h"
#include "lift.h"

/* Where the digitized module (sound_digitized.c, written with ASOUND.COL's addresses) is in a
 * driver: its variables and code are ASOUND.COL's offsets plus code_delta (ems_delta from its
 * EMS variables on, 0xdb6), its variables in the data segment ASOUND.COL's plus data_delta. */
typedef struct {
    uint16_t code_delta, ems_delta, data_delta;
    uint16_t digi_card_copy;    /* the music part's copy of the digitized card (code segment) */
    int older;                  /* GSOUND.COL's older version: COLDIG.BIN's table read to its end
                                   (no empty entry ends it), and its size not cut to the EMS pages */
} DigitizedLayout;

typedef struct {
    uint16_t offset;
    const char *name;
    RecompFn entry;
} SoundCEntry;

typedef struct {
    const char *name;           /* adlib_driver: RECOL_ORIGINAL's name, RECOL_VERIFY's prefix */
    uint32_t checksum;          /* FNV-1a of the code (the image's first code_size bytes) in the
                                   player's file: the version the C is of */
    uint16_t code_size;         /* the code: the image's bytes before the data segment */
    uint16_t data_size;         /* the data segment's bytes at least */
    DigitizedLayout digitized;
    const SoundCEntry *entries; /* the five entries */
    const SoundCEntry *more_entries;    /* more code the machine may call (an interrupt handler
                                           the driver installs), to an empty one; or NULL */
    const char *irq_test_name, *irq_name;  /* the digitized part's interrupt handlers' names */
} SoundCDriver;

extern const SoundCDriver adlib_driver, pas_driver, roland_driver, gm_driver;
/* The fifth: the music and effects files (files_driver.c), loaded in place of a missing one. */
extern const SoundCDriver files_driver;

/* The loaded driver (in C), and its segment (0 if none). */
extern const SoundCDriver *c_driver;
extern uint16_t c_driver_segment;

/* Its variables: in its code segment, in its data segment (CS + code_size / 16). */
static inline uint16_t c_driver_data_segment(void) { return (uint16_t)(c_driver_segment + c_driver->code_size / 16); }
static inline uint8_t cb(uint16_t o) { return RB(c_driver_segment, o); }
static inline void set_cb(uint16_t o, uint8_t v) { WB(c_driver_segment, o, v); }
static inline uint16_t cw(uint16_t o) { return RW(c_driver_segment, o); }
static inline void set_cw(uint16_t o, uint16_t v) { WW(c_driver_segment, o, v); }
static inline uint8_t db(uint16_t o) { return RB(c_driver_data_segment(), o); }
static inline void set_db(uint16_t o, uint8_t v) { WB(c_driver_data_segment(), o, v); }
static inline uint16_t dw(uint16_t o) { return RW(c_driver_data_segment(), o); }
static inline void set_dw(uint16_t o, uint16_t v) { WW(c_driver_data_segment(), o, v); }

/* A jump backwards: the interpreter polls the interrupts there. */
#define POLL() IRQ_POLL()
static inline void cli(void) { cpu.iflag = 0; }
static inline void sti(void) { cpu.iflag = 1; }
static inline uint8_t in(uint16_t port) { return port_in8(port); }
static inline void out(uint16_t port, uint8_t value) { port_out8(port, value); }
/* seg:off as a linear address. */
static inline uint32_t linear(uint16_t segment, uint16_t offset) { return ((uint32_t)segment << 4) + offset; }
/* A far call from the driver (to code outside it), its return address CS:0 (as the original's
 * are, near the start of its code: never returned to by the C). */
void c_driver_far_call(uint16_t segment, uint16_t offset);

/* ---- the digitized sounds (sound_digitized.c); DS is the driver's code segment in them, as in
 * the original's ---- */
uint16_t digi_initialize(uint16_t port, uint16_t card, uint16_t irq, uint16_t dma); /* (far) */
uint16_t digi_play(uint16_t sound);     /* 0, 1 (no such sound), or the queue's next entry's length */
void digi_queue_clear(void);
uint16_t digi_stop_all(void);           /* 0, or 1 if none was playing */
/* digi_stop_all called from a driver's code (DS: the digitized part's segment); AX: its result. */
static inline void driver_digi_stop_all(void)
{
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_stop_all();
    DS = ds;
}
void digi_shutdown(void);
int digi_playing(void);                 /* (DIGI_PLAYING) */
/* the card's interrupt handlers: their offsets in ASOUND.COL (plus code_delta), their C */
enum { DIGI_IRQ_TEST_HANDLER = 0x067b, DIGI_IRQ_HANDLER = 0x06e4 };
void digi_irq_test_entry(void);
void digi_irq_entry(void);

/* ---- the music cards' mixers (ASOUND.COL's and PSOUND.COL's, the same code at other addresses) ---- */

/* The Pro Audio Spectrum's mixer driver (int 2fh bc00h: its version, its entries): where a
 * driver keeps what it found (data segment: bytes found, words version, version_2, calls; code
 * segment: far pointers call, call_2). */
typedef struct {
    uint16_t found, version, version_2, calls;
    uint16_t call, call_2;
} CDriverMixerPas;
void c_driver_mixer_pas_find(const CDriverMixerPas *mixer);
/* Card 0x22's indexed registers, through the music port + 2: read (AX: the index and the value),
 * written (waiting for the card). */
uint16_t c_driver_mixer_22_read(uint16_t music_port, uint8_t index);
void c_driver_mixer_22_write(uint16_t music_port, uint8_t index, uint8_t value);

/* DOS's time set from the clock (int 1ah), at shutdown: the time the game's timer kept from it
 * (the same procedure in the four drivers). */
void c_driver_time_from_clock(void);

#endif
