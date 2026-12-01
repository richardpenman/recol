/* PSOUND.COL, the game's driver for the Pro Audio Spectrum and the Sound Blaster 16 (CONFIG.COL's
 * music cards 0x20: the Sound Blaster 16's OPL3 at the card's port, 220h; 0x21, 0x22: the PAS 16's
 * at 388h), in C: what its x86 code does, written from its disassembly (src/game/sound_c_driver.h:
 * how the drivers in C run in place of the original's code).
 *
 * The driver has two parts:
 *   - the music, on the OPL3 (both halves: port and port + 2): nine channels, six of music and
 *     three of sound effects, each running a score (notes, rests and the byte code's
 *     instructions: instruments, volume and pitch slides, panning, loops, calls, variables and
 *     tests), stepped by the timer (tick, about 61 a second). The music's six voices are the
 *     OPL3's four-operator voices (three on each half, panned by their output bits), the effects'
 *     three are two-operator voices on both halves (panned by their volumes). Its scores and
 *     instruments are in its data segment (the image's paragraph 0x348 on). Unlike ASOUND.COL's
 *     (adlib_driver.c), its engine is compiled C (enter/leave frames, locals on the stack);
 *   - the digitized sounds (COLDIG.BIN), the four drivers' module: src/game/sound_digitized.c,
 *     at code 1e4d..2d68 here (code_delta 0x1e04).
 *
 * The channel's step (1594) reads a local of its frame ([bp-3], "the volume changed") before
 * setting it when a rest follows a note at once: what the stack held there. The tick and the
 * service run on the game's timer stack (src/game/timer.c), at the same depth each time, where
 * nothing but this driver's tick and service write: so the C writes the bytes the original's
 * frames leave there (stack_set) and reads the flag from there, as the original does.
 *
 * The cards 0x21 and 0x22 (the PAS 16's mixer, through its mixer driver, int 2fh bc00h; card
 * 0x22's registers) are written from the disassembly but not run by the tests (no such card
 * emulated): the tests run card 0x20 (RECOL_MUSIC=sb16).
 *
 * A game runs the same with the C or the original (RECOL_ORIGINAL=pas_driver: the interpreted
 * original), which tests/verify_sound_driver.py checks, and RECOL_VERIFY checks each call against
 * the original (pas_driver_command, _tick, _service, _irq, _irq_test), the sound ports' writes
 * compared too (src/game/lift.c). */
#include <stdio.h>

#include "sound_c_driver.h"

/* ---- the loaded driver ---- */

enum {
    DRIVER_CODE_SIZE = 0x3480,          /* the image's bytes before its data segment: the code */
    DRIVER_CODE_CHECKSUM = 0xbe79eb76u, /* FNV-1a of those bytes in the file: the version this C is of */
    ENTRY_INIT = 0x0ac3,
    ENTRY_COMMAND = 0x0b18,
    ENTRY_SHUTDOWN = 0x0bbc,
    ENTRY_TICK = 0x0bf9,
    ENTRY_SERVICE = 0x0c0d,
    CALLBACK_RESTART_FIRST = 0x3127,    /* procedures the score's countdown runs (MUSIC_CALLBACK) */
    CALLBACK_RESTART_SECOND = 0x314e,
    SCORE_CALL_SWITCH_TEMPO = 0x2ed6,   /* procedures the scores call (their instruction 0xc4) */
    SCORE_CALL_SWAP_NOTES = 0x3176,
    EFFECT_DIGITIZED_RETURN = 6,        /* an effect's code: mov ax, sound; call 1ccc (its return address) */
};

/* ---- its variables ----
 * In its code segment: */
enum {
    MIXER_CALL = 0x50,          /* far pointers: card 0x21's mixer driver's entries */
    MIXER_CALL_2 = 0x54,
    TICKS = 0x59,               /* word */
    MUSIC_PORT = 0x5b,          /* word: the OPL3's port (left half; the right: + 2) */
    MUSIC_CARD_CS = 0x65,       /* word: the music card */
    DIGI_CARD_CS = 0x67,        /* word: the digitized card */
    CARRIER_REGISTERS = 0x69,   /* bytes[18]: the operators' level registers paused */
    FADE_COUNT = 0x8f4,         /* bytes: the ending tracks' fade, every FADE_PERIOD ticks (0: none) */
    FADE_PERIOD = 0x8f5,
};
/* In its data segment: */
enum {
    TICK_RESULT = 0x50,         /* word: tick's result (1: wants service calls, -1: no more) */
    SERVICE_WANTED = 0x52,      /* word */
    RANDOM = 0x56,              /* word */
    DIGI_RESULT = 0x5a,         /* word: the digitized part's init (0: playing digitized sounds) */
    MUSIC_CARD = 0x5c,          /* word */
    SWEEPING = 0x5e,            /* byte: a voice's frequency sweeps */
    SWEEPS = 0x5f,              /* words[9]: each voice's sweep's record (its channel) */
    TEMPO_SET = 0x71,           /* words: the score's tempo instructions' (0xbf, 0xc0) */
    TEMPO_SET_2 = 0x81,
    TICK_COUNT = 0x83,
    TEMPO_BAR = 0x85,
    TEMPO = 0x87,
    MIXER_SAVED = 0x8b,         /* words: the mixer's levels before */
    MIXER_SAVED_2 = 0x8d,
    MIXER_SAVED_3 = 0x8f,
    MIXER_SAVED_4 = 0x91,
    MIXER_SAVED_5 = 0x93,
    MIXER_SAVED_6 = 0x95,
    MIXER_SAVED_SET = 0x97,     /* byte */
    MIXER_VERSION = 0x98,       /* words: the mixer driver's (int 2fh bc01h, bc03h) */
    MIXER_VERSION_2 = 0x9a,
    MIXER_CALLS = 0x9c,
    MIXER_FOUND = 0x9e,         /* byte */
    COUNTDOWN = 0xa0,           /* words: a countdown of ticks (from COUNTDOWN_START), and */
    COUNTDOWN_START = 0xa2,
    MUSIC_CALLBACK = 0xa4,      /* the procedure run when it ends (once) */
    TEMPO_FIRST = 0xee,         /* words: the first tick's tempo */
    TEMPO_BAR_FIRST = 0xf0,
    MUSIC_BUSY = 0xf4,          /* word: the tick does nothing while set */
    BALANCE_LEFT = 0xf6,        /* bytes, by balance (signed): the attenuation of the left half */
    BALANCE_RIGHT = 0x175,      /* (0x175 - balance): the right's */
    FREQUENCIES = 0x176,        /* words[12]: by note in the octave */
    VOICE_BANKS = 0x192,        /* bytes[9] by voice: its OPL3 half (1 left, 2 right, 3 both) */
    VOICE_REGISTERS = 0x19c,    /* bytes[9] by voice: its channel's register offset */
    VOICE_OPERATORS = 0x1a6,    /* bytes[4] by voice: its operators' register offsets */
    DRUM_CHANNEL = 0x1ca,       /* byte: the channel whose notes are digitized drums (0xff none) */
    SILENT_TRACK = 0x1cc,       /* a score of silence (the faded tracks') */
    INSTRUMENTS = 0x31e,        /* 0x40 bytes each: four operators' settings (0xe each) and more */
    VOICE_REGISTER = 0x8760,    /* byte: the channel being stepped: its register offset */
    SCORE_VARIABLES = 0x8762,   /* bytes, indexed by a signed byte */
    SCORE_AT = 0x8782,          /* word: the score's byte being read */
    BANK = 0x8914,              /* byte: the channel being stepped: its half (VOICE_BANKS) */
    CHANNEL_INDEX = 0x8948,     /* byte: the channel being stepped (its voice) */
    OPL_SHADOW = 0x894c,        /* bytes[256] by half: the registers as written (left, right) */
    CURRENT_CHANNEL = 0x8b4c,   /* words: the channel being stepped; the operator being set */
    OPERATOR_AT = 0x8b4e,
};
/* A channel's fields. */
enum {
    CH_LEFT = 0,        /* byte: ticks left of the note (0: the channel is off) */
    CH_BEND = 1,        /* byte: added to the frequency at each tick */
    CH_SLIDE = 2,       /* byte: added to CH_VOLUME_SLIDE every CH_SLIDE_PERIOD ticks */
    CH_PAN_STEP = 3,    /* byte: added to CH_BALANCE every CH_PAN_PERIOD ticks */
    CH_NOTE = 4,
    CH_INSTRUMENT = 5,
    CH_VOLUME = 6,
    CH_RELEASE = 7,     /* byte: the note's ticks off before its end */
    CH_HOLD = 8,        /* byte: ticks before the key is released */
    CH_SLIDE_COUNT = 9,
    CH_SLIDE_PERIOD = 0xa,
    CH_PAN_COUNT = 0xb,
    CH_PAN_PERIOD = 0xc,
    CH_BALANCE = 0xd,
    CH_VOLUME_SLIDE = 0xe,
    CH_CONNECTION = 0xf,    /* byte: the instrument's operators' connection */
    CH_LEVELS = 0x10,       /* bytes[4]: the operators' levels (the instrument's) */
    CH_START = 0x14,        /* words: the score's start, where it is, the loops' starts */
    CH_AT = 0x16,
    CH_INNER_LOOP = 0x18,
    CH_OUTER_LOOP = 0x1a,
    CH_INNER_COUNT = 0x1c,
    CH_OUTER_COUNT = 0x1e,
    CH_TRACK = 0x20,        /* word: its id (0xffff: ending) */
    CH_RETURN = 0x22,
    CH_SWEEP_MASK = 0x24,
    CH_SWEEP_BASE = 0x26,
    CH_SWEEP_STEP = 0x28,
    CH_SWEEP_LEFT = 0x2a,   /* byte (also: CH_PAUSED_LEFT, 0x2b, kept while paused) */
    CH_DETUNE = 0x2c,
    CH_TRANSPOSE = 0x2d,
    CH_ENDING = 0x2e,       /* byte: 0xff: the track is ending (the next command may take it) */
    CH_ATTENUATION = 0x2f,  /* byte (never set but by the start: 0) */
    CH_FIXED_HOLD = 0x30,
    CHANNEL_CLEARED = 0x31, /* the bytes cleared at a start */
    MUSIC_CHANNELS = 6,
    ALL_CHANNELS = 9,
    FOUR_OPERATOR_VOICES = 6,
};

/* The channels: 0x32 bytes apart, the last two more (at 8916). */
static uint16_t channel_address(int n) { return n == 8 ? 0x8916 : (uint16_t)(0x8784 + n * 0x32); }

/* The tick's and the service's entry's stack pointer, and the original's bytes below it
 * (offsets from it: its frames' pushes, the channel's step's locals). */
static uint16_t entry_sp;
static uint8_t stack_byte(uint16_t below) { return RB(SS, (uint16_t)(entry_sp - below)); }
static void stack_set(uint16_t below, uint8_t value) { WB(SS, (uint16_t)(entry_sp - below), value); }
static void stack_set_word(uint16_t below, uint16_t value)
{
    stack_set(below, (uint8_t)value);
    stack_set((uint16_t)(below - 1), (uint8_t)(value >> 8));
}

static void digi_call_stop_all(void)
{
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_stop_all();
    DS = ds;
}


/* ======== the music (DS = the data segment) ======== */

/* ---- the mixers (the music card's levels set at init, put back at shutdown) ---- */

/* 0088, 0096: the Sound Blaster's mixer register set, read (AL: the value read). */
static void mixer_write(uint8_t index, uint8_t value)
{
    uint16_t port = (uint16_t)(cw(MUSIC_PORT) + 4);
    out(port, index);
    out((uint16_t)(port + 1), value);
}
static void mixer_read(uint8_t index)
{
    uint16_t port = (uint16_t)(cw(MUSIC_PORT) + 4);
    out(port, index);
    AL = in((uint16_t)(port + 1));
}

/* 00a2, 0111: its levels saved and set (the Sound Blaster 16's from DSP version 4 on: master and
 * FM, left and right; the Pro's before); put back. The words keep AH as it was. */
static void mixer_sb_save(void)
{
    static const uint8_t sb16[4] = {0x32, 0x33, 0x34, 0x35};
    static const uint16_t sb16_saved[4] = {MIXER_SAVED_3, MIXER_SAVED_4, MIXER_SAVED, MIXER_SAVED_2};
    static const uint8_t sb16_levels[4] = {0xb0, 0xb0, 0xd8, 0xd8};
    if (cw(0x1fa1) >= 0x400) {  /* the digitized part's DSP version (its 019d) */
        for (int i = 0; i < 4; i++) {
            AL = sb16[i];
            mixer_read(AL);
            set_dw(sb16_saved[i], AX);
        }
        set_db(MIXER_SAVED_SET, 1);
        for (int i = 0; i < 4; i++)
            mixer_write(sb16[i], sb16_levels[i]);
        AL = 0x35;
        return;
    }
    AL = 4;
    mixer_read(4);
    set_dw(MIXER_SAVED_3, AX);
    AL = 0x26;
    mixer_read(0x26);
    set_dw(MIXER_SAVED, AX);
    set_db(MIXER_SAVED_SET, 1);
    mixer_write(4, 0x99);
    mixer_write(0x26, 0xee);
    AL = 0x26;
}
static void mixer_sb_restore(void)
{
    if (cw(0x1fa1) >= 0x400) {
        if (db(MIXER_SAVED_SET)) {
            mixer_write(0x32, (uint8_t)dw(MIXER_SAVED_3));
            mixer_write(0x33, (uint8_t)dw(MIXER_SAVED_4));
            mixer_write(0x34, (uint8_t)dw(MIXER_SAVED));
            mixer_write(0x35, (uint8_t)dw(MIXER_SAVED_2));
            AX = 0x35;
        }
        return;
    }
    if (db(MIXER_SAVED_SET)) {
        mixer_write(4, (uint8_t)dw(MIXER_SAVED_3));
        mixer_write(0x26, (uint8_t)dw(MIXER_SAVED));
        AX = 0x26;
    }
}

/* 016a: the Pro Audio Spectrum's mixer driver found (int 2fh bc00h): its entries. */
static const CDriverMixerPas pas_mixer = {
    .found = MIXER_FOUND, .version = MIXER_VERSION, .version_2 = MIXER_VERSION_2, .calls = MIXER_CALLS,
    .call = MIXER_CALL, .call_2 = MIXER_CALL_2,
};

/* 01d7, 029c: its levels saved and set (through its entries); put back. */
static void mixer_pas_save(void)
{
    static const uint8_t channels[6] = {1, 8, 6, 0xd, 0, 0xf};
    static const uint8_t levels[6] = {0x58, 0x58, 0x40, 0x40, 0x32, 0x32};
    c_driver_mixer_pas_find(&pas_mixer);
    if (dw(MIXER_CALLS) >= 5) {
        for (int i = 0; i < 6; i++) {
            CX = 0;
            DX = channels[i];
            c_driver_far_call(cw(MIXER_CALL_2 + 2), cw(MIXER_CALL_2));
            set_dw((uint16_t)(MIXER_SAVED + 2 * i), BX);
        }
        set_db(MIXER_SAVED_SET, 1);
    }
    if (dw(MIXER_CALLS))
        for (int i = 0; i < 6; i++) {
            BX = levels[i];
            CX = 0;
            DX = channels[i];
            c_driver_far_call(cw(MIXER_CALL + 2), cw(MIXER_CALL));
        }
}
static void mixer_pas_restore(void)
{
    static const uint8_t channels[4] = {1, 8, 6, 0xd};
    if (db(MIXER_SAVED_SET))
        for (int i = 0; i < 4; i++) {
            BX = dw((uint16_t)(MIXER_SAVED + 2 * i));
            CX = 0;
            DX = channels[i];
            c_driver_far_call(cw(MIXER_CALL + 2), cw(MIXER_CALL));
        }
}

/* 0322, 0360: card 0x22's levels saved and set; put back (through the music port + 2). */
static void mixer_22_save(void)
{
    static const uint16_t saved[4] = {MIXER_SAVED, MIXER_SAVED_2, MIXER_SAVED_3, MIXER_SAVED_4};
    static const uint8_t levels[4] = {0xf0, 0xf0, 0xb0, 0xb0};
    for (int i = 0; i < 4; i++)
        set_dw(saved[i], AX = c_driver_mixer_22_read(cw(MUSIC_PORT), (uint8_t)(9 + i)));
    set_db(MIXER_SAVED_SET, 1);
    for (int i = 0; i < 4; i++) {
        AX = (uint16_t)((9 + i) << 8 | levels[i]);
        c_driver_mixer_22_write(cw(MUSIC_PORT), (uint8_t)(9 + i), levels[i]);
    }
}
static void mixer_22_restore(void)
{
    static const uint16_t saved[4] = {MIXER_SAVED, MIXER_SAVED_2, MIXER_SAVED_3, MIXER_SAVED_4};
    if (db(MIXER_SAVED_SET))
        for (int i = 0; i < 4; i++) {
            AX = (uint16_t)((9 + i) << 8 | (dw(saved[i]) & 0xff));
            c_driver_mixer_22_write(cw(MUSIC_PORT), (uint8_t)(9 + i), AL);
        }
}

/* 038e: the music card's mixer levels saved and set. */
static void mixer_save(void)
{
    switch (dw(MUSIC_CARD)) {
    case 0x20: mixer_sb_save(); break;
    case 0x21: mixer_pas_save(); break;
    case 0x22: mixer_22_save(); break;
    }
}

/* 03b3: put back (its jumps back to 03b2's ret: a poll). */
static void mixer_restore(void)
{
    switch (dw(MUSIC_CARD)) {
    case 0x20: mixer_sb_restore(); break;
    case 0x21: mixer_pas_restore(); POLL(); break;
    case 0x22: mixer_22_restore(); break;
    default: POLL(); break;
    }
}

/* ---- the OPL3 ---- */

/* 007d: the status read 10 times (the chip's delay). */
static void opl_delay(uint16_t port)
{
    for (int i = 0xa; i > 0; i--) {
        in(port);
        if (i > 1)
            POLL();
    }
}

/* 055f...: a register written at the port (the delay, the register, 4 reads, the value). */
static void opl_out(uint16_t port, uint8_t reg, uint8_t value)
{
    opl_delay(port);
    out(port, reg);
    for (int i = 0; i < 4; i++)
        in(port);
    out((uint16_t)(port + 1), value);
}

/* 058e: an OPL3 register written on the halves of `bank` (1: the left, 2: the right, 3: both),
 * kept in OPL_SHADOW. AX after: the bank and the register. */
static void opl_write(uint8_t bank, uint8_t reg, uint8_t value)
{
    if (bank & 1) {
        set_db((uint16_t)(OPL_SHADOW + reg), value);
        opl_out(cw(MUSIC_PORT), reg, value);
    }
    if (bank & 2) {
        set_db((uint16_t)(OPL_SHADOW + 0x100 + reg), value);
        opl_out((uint16_t)(cw(MUSIC_PORT) + 2), reg, value);
    }
    AX = (uint16_t)(bank << 8 | reg);
}

/* A register as written: on the half of the bank (its right when both). */
static uint8_t opl_shadow(uint8_t bank, uint8_t reg)
{
    return db((uint16_t)(OPL_SHADOW + ((bank & 0xfe) << 7) + reg));
}

/* 05fc: the random numbers. */
static uint16_t random_next(void)
{
    uint16_t value = (uint16_t)(0x9248 + dw(RANDOM));
    value = (uint16_t)(value >> 3 | value << 13);
    set_dw(RANDOM, value);
    AX = value;
    return value;
}

/* 047c: a voice's sweep record (SWEEPS: its channel) cleared. */
static void sweep_reset(int voice)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    set_db(record, 0);
    set_db((uint16_t)(record + 1), 0);
    set_db((uint16_t)(record + 2), 0);
    set_db((uint16_t)(record + 3), 0);
    set_db((uint16_t)(record + CH_SWEEP_LEFT), 0);
    set_dw((uint16_t)(record + CH_SWEEP_MASK), 0);
    set_dw((uint16_t)(record + CH_SWEEP_BASE), 0);
    set_dw((uint16_t)(record + CH_SWEEP_STEP), 0);
}

/* 04a0: all silent: the sweeps cleared, every operator's level to the least, the other registers
 * 0x60 to 0xff and 0x20 to 0x3f to 0 (both halves), the rhythm's depths, no drums, the digitized
 * sounds stopped. AX: digi_stop_all's. */
static void music_reset(void)
{
    AX = 0;
    uint16_t busy = dw(MUSIC_BUSY);
    set_dw(MUSIC_BUSY, 0xffff);
    for (int voice = 8; voice > 0; voice--) {
        sweep_reset(voice);
        if (voice > 1)
            POLL();
    }
    sweep_reset(0);
    for (int reg = 0x56; reg >= 0x40; reg--) {
        opl_write(3, (uint8_t)reg, 0x3f);
        if (reg > 0x40)
            POLL();
    }
    for (int reg = 0xff; reg >= 0x60; reg--) {
        opl_write(3, (uint8_t)reg, 0);
        if (reg > 0x60)
            POLL();
    }
    for (int reg = 0x3f; reg >= 0x20; reg--) {
        opl_write(3, (uint8_t)reg, 0);
        if (reg > 0x20)
            POLL();
    }
    opl_write(3, 0xbd, 0xc0);
    set_db(DRUM_CHANNEL, 0xff);     /* 0c56 */
    digi_call_stop_all();
    set_dw(MUSIC_BUSY, busy);
}

/* 03d8: the OPL3 set up (its second half's NEW bit) and found (its timer 1 run: the status's bits
 * 0xe0 before 0, after 0xc0), the mixer's levels set: 0, or 0x50 (not found, or not a card of
 * this driver's); silent either way. */
static uint16_t music_initialize(void)
{
    uint16_t card = dw(MUSIC_CARD);
    uint16_t result = 0x50;
    if (card == 0x20 || card == 0x21 || card == 0x22) {
        opl_write(2, 5, 1);
        opl_write(2, 4, 0x3f);
        uint16_t port = cw(MUSIC_PORT);
        opl_out(port, 4, 0x60);
        opl_out(port, 4, 0x80);
        AL = in(port);
        uint8_t before = AL;
        AL = 2;
        opl_out(port, 2, 0xff);
        AL = 4;
        opl_out(port, 4, 0x21);
        for (int i = 0xc8; i > 0; i--) {
            AL = in(port);
            if (i > 1)
                POLL();
        }
        uint8_t after = AL;
        opl_out(port, 4, 0x60);
        opl_out(port, 4, 0x80);
        AL = after;
        DX = 0;
        AL &= 0xe0;
        if (AL == 0xc0 && (before & 0xe0) == 0) {
            mixer_save();
            result = 0;
        }
    }
    music_reset();
    return result;
}

/* 060d: a voice's sweep counted down: its base moved on a step; at its end the voice keyed on at
 * its base (the frames left on the stack: its first write's). */
static void sweep_step(int voice)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    if (!db((uint16_t)(record + CH_SWEEP_LEFT)))
        return;
    set_db(SWEEPING, 1);
    uint16_t base = (uint16_t)(dw((uint16_t)(record + CH_SWEEP_BASE)) + dw((uint16_t)(record + CH_SWEEP_STEP)));
    set_dw((uint16_t)(record + CH_SWEEP_BASE), base);
    uint8_t left = (uint8_t)(db((uint16_t)(record + CH_SWEEP_LEFT)) - 1);
    set_db((uint16_t)(record + CH_SWEEP_LEFT), left);
    if (left)
        return;
    uint8_t bank = db((uint16_t)(VOICE_BANKS + voice)), reg = db((uint16_t)(VOICE_REGISTERS + voice));
    opl_write(bank, (uint8_t)(reg + 0xa0), (uint8_t)base);
    stack_set_word(0x14, (uint16_t)(bank << 8 | (uint8_t)(reg + 0xa0)));    /* 007d's push ax, */
    stack_set_word(0x16, (uint16_t)(bank << 8 | (uint8_t)(reg + 0xa0)));    /* push cx */
    opl_write(bank, (uint8_t)(reg + 0xb0), (uint8_t)(base >> 8 | 0x20));
}

/* 06a7, 05da: a sweeping voice's frequency: its base and random bits of its mask, keyed on. */
static void sweep_play(int voice)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    if (!db((uint16_t)(record + CH_SWEEP_LEFT)))
        return;
    uint16_t frequency = (uint16_t)((random_next() & dw((uint16_t)(record + CH_SWEEP_MASK))) + dw((uint16_t)(record + CH_SWEEP_BASE)));
    uint8_t bank = db((uint16_t)(VOICE_BANKS + voice)), reg = db((uint16_t)(VOICE_REGISTERS + voice));
    opl_write(bank, (uint8_t)(reg + 0xa0), (uint8_t)frequency);
    stack_set_word(0x16, (uint16_t)(bank << 8 | (uint8_t)(reg + 0xa0)));    /* 007d's push ax */
    opl_write(bank, (uint8_t)(reg + 0xb0), (uint8_t)(frequency >> 8 | 0x20));
    stack_set_word(0x14, (uint16_t)(bank << 8 | (uint8_t)(reg + 0xb0)));    /* the second's push cx */
}

/* 06d4: service calls wanted (the timer then calls sweeps_play at its rate). */
static void service_want(void)
{
    if (dw(SERVICE_WANTED) != 1) {
        set_dw(SERVICE_WANTED, 1);
        set_dw(TICK_RESULT, 1);
    }
}

/* ---- the channels ---- */

/* 0799: a channel started on a track (its score). AX after: 0. The frames left on the stack (in
 * the countdown's procedures, on the tick's): its pushes of MUSIC_BUSY and of the channel. */
static void channel_start(uint16_t channel, uint16_t track)
{
    uint16_t busy = dw(MUSIC_BUSY);
    set_dw(MUSIC_BUSY, 0xffff);
    CX = track;
    AX = 0;
    for (int i = CHANNEL_CLEARED; i > 0; i--) {
        set_db((uint16_t)(channel + CHANNEL_CLEARED - i), 0);
        if (i > 1)
            POLL();
    }
    set_dw((uint16_t)(channel + CH_START), track);
    set_dw((uint16_t)(channel + CH_AT), track);
    set_dw((uint16_t)(channel + CH_INNER_LOOP), track);
    set_dw((uint16_t)(channel + CH_OUTER_LOOP), track);
    set_dw((uint16_t)(channel + CH_TRACK), track);
    set_db((uint16_t)(channel + CH_BALANCE), 0x40);
    set_db((uint16_t)(channel + CH_LEFT), 1);
    set_dw(MUSIC_BUSY, busy);
}
/* (in the tick: the countdown's procedures' frames) */
static void channel_start_in_tick(uint16_t channel, uint16_t track)
{
    stack_set_word(0x14, dw(MUSIC_BUSY));
    stack_set_word(0x16, channel);
    channel_start(channel, track);
}

/* 06e8: a sound effect started on one of the three effects' channels: a free one (8, then 9,
 * then 7), else one whose track is ending (7, 8, 9). AX: 0 if started, else unchanged. */
static void effect_start(uint16_t track)
{
    uint16_t channel;
    if (!db(channel_address(7)))
        channel = channel_address(7);
    else if (!db(channel_address(8)))
        channel = channel_address(8);
    else if (!db(channel_address(6)))
        channel = channel_address(6);
    else if (db((uint16_t)(channel_address(6) + CH_ENDING)) == 0xff)
        channel = channel_address(6);
    else if (db((uint16_t)(channel_address(7) + CH_ENDING)) == 0xff)
        channel = channel_address(7);
    else if (db((uint16_t)(channel_address(8) + CH_ENDING)) == 0xff)
        channel = channel_address(8);
    else
        return;
    channel_start(channel, track);
}

/* 07cc: the music's channels faded (on to the silent track); 07f4: the effects', the digitized
 * sounds stopped. */
static void music_fade(void)
{
    CX = SILENT_TRACK;
    for (int i = 0; i < MUSIC_CHANNELS; i++)
        set_dw((uint16_t)(channel_address(i) + CH_AT), SILENT_TRACK);
}
static void effects_fade(void)
{
    CX = SILENT_TRACK;
    for (int i = MUSIC_CHANNELS; i < ALL_CHANNELS; i++)
        set_dw((uint16_t)(channel_address(i) + CH_AT), SILENT_TRACK);
    digi_call_stop_all();
}

/* 080f: paused: the sweeps held, every operator's level to the least on both halves (not kept).
 * AX: its last register (with AH as it was). */
static void music_pause(void)
{
    set_dw(MUSIC_BUSY, 0xffff);
    for (int i = 0; i < ALL_CHANNELS; i++)
        set_db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT), db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT + 1)));
    for (int i = 0; i < ALL_CHANNELS; i++)
        set_db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT), 0);
    for (int i = 0x11; i >= 0; i--) {
        /* 0506 */
        uint8_t reg = cb((uint16_t)(CARRIER_REGISTERS + i));
        AL = reg;
        uint16_t port = cw(MUSIC_PORT);
        opl_out(port, reg, 0x3f);
        opl_out((uint16_t)(port + 2), reg, 0x3f);
        if (i > 0)
            POLL();
    }
}

/* 087b: resumed: the levels as written put back, the sweeps going on. */
static void music_resume(void)
{
    for (int i = 0x11; i >= 0; i--) {
        /* 0536 */
        uint8_t reg = cb((uint16_t)(CARRIER_REGISTERS + i));
        opl_write(1, reg, db((uint16_t)(OPL_SHADOW + reg)));
        opl_write(2, reg, db((uint16_t)(OPL_SHADOW + 0x100 + reg)));
        if (i > 0)
            POLL();
    }
    uint8_t any = 0;
    for (int i = 0; i < ALL_CHANNELS; i++)
        any |= db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT + 1));
    AL = any;
    if (any) {
        for (int i = 0; i < ALL_CHANNELS; i++) {
            AL = db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT));
            set_db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT + 1), AL);
        }
        service_want();
    }
    set_dw(MUSIC_BUSY, 0);
}

/* 08f6: a playing channel's track marked as ending (any command may take it); the ending tracks'
 * fade on. */
static void channel_mark_ending(uint16_t channel)
{
    if (db(channel)) {
        set_db((uint16_t)(channel + CH_ENDING), 0xff);
        set_dw((uint16_t)(channel + CH_TRACK), 0xffff);
    }
    set_cb(FADE_PERIOD, 1);
}

/* 090f: the music's tracks ending (and the first effect's); 093d: the other effects'. AX: 0xffff. */
static void music_end(void)
{
    AX = 0xffff;
    for (int i = 0; i < 7; i++)
        channel_mark_ending(channel_address(i));
}
static void effects_end(void)
{
    AX = 0xffff;
    channel_mark_ending(channel_address(7));
    channel_mark_ending(channel_address(8));
}
/* 0908 */
static void all_end(void)
{
    music_end();
    effects_end();
}

/* 095f, 09b1: every FADE_PERIOD ticks, the ending tracks faded: stopped (on to the silent track)
 * when their volume is out of 9 to 0x78, else their volume sliding down. */
static void channel_fade_step(uint16_t channel)
{
    if (!db(channel) || !db((uint16_t)(channel + CH_ENDING)))
        return;
    uint8_t volume = (uint8_t)(db((uint16_t)(channel + CH_VOLUME_SLIDE)) + db((uint16_t)(channel + CH_VOLUME)));
    if (volume > 0x78 || volume <= 8) {
        CX = SILENT_TRACK;
        set_dw((uint16_t)(channel + CH_AT), SILENT_TRACK);
        set_db((uint16_t)(channel + CH_ENDING), 0);
        return;
    }
    set_db((uint16_t)(channel + CH_SLIDE), 0xfe);
    set_db((uint16_t)(channel + CH_SLIDE_PERIOD), 4);
    if (db((uint16_t)(channel + CH_SLIDE_COUNT)))
        POLL();
    else
        set_db((uint16_t)(channel + CH_SLIDE_COUNT), 1);
}
static void fade_step(void)
{
    if (!cb(FADE_PERIOD))
        return;
    set_cb(FADE_COUNT, (uint8_t)(cb(FADE_COUNT) - 1));
    if ((int8_t)cb(FADE_COUNT) > 0)
        return;
    set_cb(FADE_COUNT, cb(FADE_PERIOD));
    for (int i = 0; i < ALL_CHANNELS; i++)
        channel_fade_step(channel_address(i));
}

/* 09e8, 0a0e: whether any channel plays (AX: the channels' CH_LEFT or'ed). */
static uint16_t channels_playing(int count)
{
    uint8_t any = 0;
    for (int i = 0; i < count; i++)
        any |= db(channel_address(i));
    AX = any;
    return any;
}

/* 0a28: the channel playing the track, or 0. */
static uint16_t channel_playing_track(uint16_t track)
{
    for (int i = 0; i < ALL_CHANNELS; i++)
        if (db(channel_address(i)) && dw((uint16_t)(channel_address(i) + CH_TRACK)) == track)
            return channel_address(i);
    return 0;
}

/* ---- a channel's step (the current one: CURRENT_CHANNEL, its voice CHANNEL_INDEX, its half
 * BANK and register offset VOICE_REGISTER) ---- */

static uint16_t current(void) { return dw(CURRENT_CHANNEL); }
static uint8_t cur_b(int field) { return db((uint16_t)(current() + field)); }
static void set_cur_b(int field, uint8_t v) { set_db((uint16_t)(current() + field), v); }
static uint16_t cur_w(int field) { return dw((uint16_t)(current() + field)); }
static void set_cur_w(int field, uint16_t v) { set_dw((uint16_t)(current() + field), v); }
static void advance(uint16_t n) { set_cur_w(CH_AT, (uint16_t)(cur_w(CH_AT) + n)); }
static uint8_t voice(void) { return db(CHANNEL_INDEX); }
static uint8_t bank(void) { return db(BANK); }
/* the voice's operator's register offset (signed) */
static int16_t operator_offset(int which) { return (int8_t)db((uint16_t)(VOICE_OPERATORS + voice() * 4 + which)); }
static uint16_t instrument(void) { return (uint16_t)(INSTRUMENTS + cur_b(CH_INSTRUMENT) * 0x40); }
static uint8_t clamp63(uint8_t value) { return (int8_t)value < 0 ? 0 : (int8_t)value > 0x3f ? 0x3f : value; }

/* 0cfa: a digitized sound for the score (unless the digitized part is off or the track ending). */
static void score_digitized(uint16_t sound)
{
    if (dw(DIGI_RESULT) || cur_b(CH_ENDING))
        return;
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_play(sound);
    DS = ds;
}

/* 0d18: a four-operator voice's operator's level: `volume` less the operator's. */
static void operator_set_volume(int op, uint8_t volume)
{
    uint8_t scaling = (uint8_t)(db((uint16_t)(instrument() + 7 + 0xe * op)) << 6);
    uint8_t level = clamp63((uint8_t)(volume - cur_b(CH_LEVELS + op)));
    opl_write(bank(), (uint8_t)(operator_offset(op) + 0x40), (uint8_t)(level | scaling));
}

/* 0d8e: the voice's volume (CH_VOLUME and the slide): a four-operator voice's on its carriers (by
 * its connection), louder when panned to the middle; a two-operator voice's on its second
 * operator's register, balanced between the halves (twice when its operators add: the first's
 * level on the same register). */
static void channel_set_volume(void)
{
    uint16_t channel = current();
    uint8_t connection = cur_b(CH_CONNECTION);
    uint8_t volume = (uint8_t)(0x7f - cur_b(CH_VOLUME) - cur_b(CH_VOLUME_SLIDE) - cur_b(CH_ATTENUATION));
    if (voice() >= FOUR_OPERATOR_VOICES) {
        uint8_t reg = (uint8_t)((int8_t)db((uint16_t)(VOICE_OPERATORS + voice() * 4 + 1)) + 0x40);
        uint8_t scaling = (uint8_t)(db((uint16_t)(instrument() + 0x15)) << 6);
        for (int op = 1; op >= 0; op--) {
            int16_t balance = (int8_t)db((uint16_t)(channel + CH_BALANCE));
            uint8_t left = clamp63((uint8_t)(db((uint16_t)(BALANCE_LEFT + balance)) - db((uint16_t)(channel + CH_LEVELS + op)) + volume));
            opl_write(1, reg, (uint8_t)(scaling | left));
            balance = (int8_t)db((uint16_t)(channel + CH_BALANCE));
            uint8_t right = clamp63((uint8_t)(db((uint16_t)(BALANCE_RIGHT - balance)) - db((uint16_t)(channel + CH_LEVELS + op)) + volume));
            opl_write(2, reg, (uint8_t)(scaling | right));
            if (connection)
                return;
        }
        return;
    }
    int8_t balance = (int8_t)db((uint16_t)(channel + CH_BALANCE));
    if (balance > 0x2a && balance < 0x55)
        volume = (uint8_t)(volume + 6);
    operator_set_volume(3, volume);
    if (connection == 1)
        operator_set_volume(1, volume);
    if (connection & 2)
        operator_set_volume(0, volume);
    if (connection == 3)
        operator_set_volume(2, volume);
}

/* The output bits of a four-operator voice by its balance: both, the left, the right. */
static uint8_t pan_bits(uint8_t balance)
{
    return balance > 0x2a && balance < 0x55 ? 0x30 : balance < 0x2b ? 0x10 : 0x20;
}

/* 0f3a: a four-operator voice's panning (its two connection registers' output bits). */
static void channel_set_pan(void)
{
    if (voice() >= FOUR_OPERATOR_VOICES)
        return;
    uint8_t pan = pan_bits(cur_b(CH_BALANCE));
    uint8_t reg = (uint8_t)(db(VOICE_REGISTER) + 0xc0);
    opl_write(bank(), reg, (uint8_t)((opl_shadow(bank(), reg) & 0xf) | pan));
    reg = (uint8_t)(reg + 3);
    opl_write(bank(), reg, (uint8_t)((opl_shadow(bank(), reg) & 0xf) | pan));
}

/* 0fce: the voice's frequency for its note (transposed, detuned): fnum and block. */
static void channel_set_frequency(void)
{
    uint8_t note = (uint8_t)(cur_b(CH_NOTE) + cur_b(CH_TRANSPOSE));
    uint8_t octave = (uint8_t)(note / 12);
    uint16_t fnum = (uint16_t)((int8_t)cur_b(CH_DETUNE) + dw((uint16_t)(FREQUENCIES + (note % 12) * 2)));
    uint8_t reg = (uint8_t)(db(VOICE_REGISTER) + 0xa0);
    opl_write(bank(), reg, (uint8_t)fnum);
    reg = (uint8_t)(reg + 0x10);
    opl_write(bank(), reg, (uint8_t)((opl_shadow(bank(), reg) & 0x20) | (fnum >> 8) | (uint8_t)(octave << 2)));
}

/* 1050: the voice's frequency bent (CH_BEND added to fnum and block). */
static void channel_bend(void)
{
    uint8_t low_reg = (uint8_t)(db(VOICE_REGISTER) + 0xa0), high_reg = (uint8_t)(low_reg + 0x10);
    uint16_t frequency = (uint16_t)(((opl_shadow(bank(), high_reg) & 0x1f) << 8) | opl_shadow(bank(), low_reg));
    frequency = (uint16_t)(frequency + (int8_t)cur_b(CH_BEND));
    opl_write(bank(), low_reg, (uint8_t)frequency);
    opl_write(bank(), high_reg, (uint8_t)((opl_shadow(bank(), high_reg) & 0x20) | (frequency >> 8)));
}

/* 10be: the voice keyed off. */
static void channel_key_off(void)
{
    uint8_t reg = (uint8_t)(db(VOICE_REGISTER) + 0xb0);
    opl_write(bank(), reg, opl_shadow(bank(), reg) & 0xdf);
}

/* 10ec: a drum note's digitized sound. */
static uint16_t drum_sound(uint8_t note)
{
    return note < 0x25 ? 4 : note < 0x2a ? 3 : note < 0x32 ? 2 : note < 0x37 ? 1 : 0;
}

/* 1122: a note played: on the drums' channel a digitized drum; else the volume, and the frequency
 * keyed on (or the instrument's sweep started). */
static void channel_note_on(void)
{
    if (db(DRUM_CHANNEL) == voice() && !dw(DIGI_RESULT)) {
        score_digitized(drum_sound(cur_b(CH_VOLUME)));
        return;
    }
    channel_set_volume();
    set_cur_b(CH_SWEEP_LEFT, db((uint16_t)(instrument() + 0x38)));
    if (cur_b(CH_SWEEP_LEFT)) {
        service_want();
        return;
    }
    channel_set_frequency();
    uint8_t reg = (uint8_t)(db(VOICE_REGISTER) + 0xb0);
    opl_write(bank(), reg, (uint8_t)(opl_shadow(bank(), reg) | 0x20));
}

/* 11a2: the channel's instrument (CH_INSTRUMENT) set on its voice: its operators silenced, its
 * connection (and panning), each operator's registers, their levels, its sweep. */
static void channel_set_instrument(void)
{
    int count = voice() >= FOUR_OPERATOR_VOICES ? 2 : 4;
    opl_write(bank(), (uint8_t)(operator_offset(0) + 0x80), 0xff);
    opl_write(bank(), (uint8_t)(operator_offset(1) + 0x80), 0xff);
    opl_write(bank(), (uint8_t)(operator_offset(0) + 0x40), 0x3f);
    opl_write(bank(), (uint8_t)(operator_offset(1) + 0x40), 0x3f);
    if (count == 4) {
        opl_write(bank(), (uint8_t)(operator_offset(2) + 0x40), 0x3f);
        opl_write(bank(), (uint8_t)(operator_offset(3) + 0x40), 0x3f);
        opl_write(bank(), (uint8_t)(operator_offset(2) + 0x80), 0xff);
        opl_write(bank(), (uint8_t)(operator_offset(3) + 0x80), 0xff);
    }
    uint16_t record = instrument();
    set_cur_b(CH_CONNECTION, db((uint16_t)(record + 0xd)));
    uint8_t reg = (uint8_t)(db(VOICE_REGISTER) + 0xc0);
    uint8_t feedback = (uint8_t)(db((uint16_t)(record + 0xa)) << 1);
    if (count == 4) {
        uint8_t pan = pan_bits(cur_b(CH_BALANCE));
        opl_write(bank(), reg, (uint8_t)((uint8_t)((int8_t)cur_b(CH_CONNECTION) >> 1) | feedback | pan));
        opl_write(bank(), (uint8_t)(reg + 3), (uint8_t)((cur_b(CH_CONNECTION) & 1) | feedback | pan));
    } else {
        uint8_t value = (uint8_t)((~cur_b(CH_CONNECTION) & 1) | feedback);
        opl_write(2, reg, (uint8_t)(value | 0x10));
        opl_write(1, reg, (uint8_t)(value | 0x20));
    }
    for (int op = 0; op < count; op++) {
        uint16_t at = (uint16_t)(record + 0xe * op);
        set_dw(OPERATOR_AT, at);
        set_cur_b(CH_LEVELS + op, db((uint16_t)(at + 6)));
        uint8_t base = (uint8_t)(operator_offset(op) + 0x20);
        uint8_t flags = db((uint16_t)(at + 0xb));
        flags = (uint8_t)(flags << 1 | db((uint16_t)(at + 0xc)));
        flags = (uint8_t)(flags << 1 | db((uint16_t)(at + 4)));
        flags = (uint8_t)(flags << 1 | db((uint16_t)(at + 5)));
        flags = (uint8_t)(flags << 4 | db((uint16_t)(at + 9)));
        opl_write(bank(), base, flags);
        opl_write(bank(), (uint8_t)(base + 0x40), (uint8_t)(db(at) << 4 | db((uint16_t)(at + 1))));
        opl_write(bank(), (uint8_t)(base + 0x60), (uint8_t)(db((uint16_t)(at + 2)) << 4 | db((uint16_t)(at + 3))));
        opl_write(bank(), (uint8_t)(base + 0xc0), db((uint16_t)(at + 8)));
        if (op + 1 < count)
            POLL();
    }
    /* the levels: the instrument's, or the least (the operators the connection does not hear
     * directly) */
#define LEVEL(op, silent) (uint8_t)(db((uint16_t)(record + 0xe * (op) + 7)) << 6 | \
                                    ((silent) ? 0x3f : (uint8_t)(0x3f - db((uint16_t)(record + 0xe * (op) + 6)))))
    opl_write(bank(), (uint8_t)(operator_offset(0) + 0x40), LEVEL(0, cur_b(CH_CONNECTION) & 2));
    opl_write(bank(), (uint8_t)(operator_offset(1) + 0x40), LEVEL(1, cur_b(CH_CONNECTION) == 1));
    if (count > 2) {
        opl_write(bank(), (uint8_t)(operator_offset(3) + 0x40), LEVEL(3, 1));
        opl_write(bank(), (uint8_t)(operator_offset(2) + 0x40), LEVEL(2, cur_b(CH_CONNECTION) == 3));
    }
#undef LEVEL
    set_cur_b(CH_SWEEP_LEFT, db((uint16_t)(record + 0x38)));
    set_cur_w(CH_SWEEP_MASK, dw((uint16_t)(record + 0x3a)));
    set_cur_w(CH_SWEEP_BASE, dw((uint16_t)(record + 0x3c)));
    set_cur_w(CH_SWEEP_STEP, dw((uint16_t)(record + 0x3e)));
}

/* The score's bytes. */
static uint8_t score_byte(uint16_t at, int n) { return db((uint16_t)(at + n)); }
static int16_t score_signed(uint16_t at, int n) { return (int8_t)db((uint16_t)(at + n)); }
/* 1574: the word after SCORE_AT (SCORE_AT moved on two). */
static uint16_t score_word(void)
{
    uint16_t at = dw(SCORE_AT);
    uint16_t word = (uint16_t)(db((uint16_t)(at + 1)) | db((uint16_t)(at + 2)) << 8);
    set_dw(SCORE_AT, (uint16_t)(at + 2));
    return word;
}
static uint8_t variable(int16_t index) { return db((uint16_t)(SCORE_VARIABLES + index)); }
static void set_variable(int16_t index, uint8_t value) { set_db((uint16_t)(SCORE_VARIABLES + index), value); }

/* A call of the score's (instruction 0xc4): the driver's procedures at 2ed6, 3176. */
static void score_call(uint16_t procedure)
{
    if (procedure == SCORE_CALL_SWITCH_TEMPO) {
        /* 2ed6: the byte at 24cb switched between 0x10 and 0x18 */
        set_db(0x24cb, db(0x24cb) == 0x10 ? 0x18 : 0x10);
    } else if (procedure == SCORE_CALL_SWAP_NOTES) {
        /* 3176: two notes (0x1f, 0x22) of a score put in a random order */
        uint8_t first = 0x1f, second = 0x22;
        if (random_next() & 4) {
            first = 0x22;
            second = 0x1f;
        }
        set_db(0x6519, first);
        set_db(0x6544, second);
        set_db(0x651d, second);
        set_db(0x6548, first);
    } else {
        static int told;
        if (!told++)
            fprintf(stderr, "recol: the PAS driver's score calls %04x, which has no C (ignored)\n", procedure);
    }
}

/* The division of the score's random instructions (0xeb, 0xec): the processor's divide error by
 * 0 (the program ends). */
static int score_divide(uint16_t dividend, int16_t divisor, int16_t *remainder)
{
    if (!divisor) {
        AX = dividend;
        DX = 0;
        cpu_int(0);
        return 0;
    }
    *remainder = (int16_t)((int32_t)dividend % divisor);
    return 1;
}

/* The ends of the instructions' code: the score moved on n (where the original jumps to a
 * shared tail; `jumped`: by a jump backwards, a poll), on to the next instruction (1594's loop at
 * 15d1: a jump backwards, a poll). */
static void on(int jumped, uint16_t n)
{
    if (jumped)
        POLL();
    advance(n);
    POLL();
}
/* 16b1: (the channel reloaded) on to the next. */
static void next_after(int jumped)
{
    if (jumped)
        POLL();
    POLL();
}

/* The flag "the volume changed" (1594's [bp-3]): on the stack, where the channel's frame has it
 * (the ninth channel's frame, jumped to, a word higher). */
static uint16_t flag_below;
static uint8_t volume_changed(void) { return stack_byte(flag_below); }
static void set_volume_changed(uint8_t v) { stack_set(flag_below, v); }

/* 16f4...: the score's tests: a gosub (the return after it) or a goto to the word after the two
 * bytes (at + 3) if `taken`, else on 5; `jumps`: the jumps backwards on the way (polls). */
static void score_gosub(uint16_t at, int taken, int jumps)
{
    for (int i = 0; i < jumps; i++)
        POLL();
    if (!taken) {
        on(1, 5);           /* 1700 */
        return;
    }
    set_dw(SCORE_AT, (uint16_t)(at + 2));   /* 171e */
    set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 5));
    set_cur_w(CH_AT, score_word());
    next_after(1);
}
static void score_goto(uint16_t at, int taken, int jumps)
{
    for (int i = 0; i < jumps; i++)
        POLL();
    if (!taken) {
        on(1, 5);           /* 1700 */
        return;
    }
    set_dw(SCORE_AT, (uint16_t)(at + 2));   /* 17a5 */
    POLL();                                 /* (its jump back to 172f) */
    set_cur_w(CH_AT, score_word());
    next_after(1);
}

/* 15e4: the score's instructions (0xbc to 0xff), one, at `at` (CH_AT), with its polls. */
static void score_instruction(uint8_t code, uint16_t at)
{
    switch (code) {
    case 0xbc: case 0xbe: case 0xc1: /* 1684 */
        on(0, 2);
        break;
    case 0xbd: case 0xd5: case 0xd6: case 0xd7: case 0xd8: case 0xd9: case 0xda: case 0xdb: case 0xdc:
    case 0xdd: case 0xde: case 0xdf: case 0xe1: case 0xe3: case 0xe4: /* 187f */
        on(0, 3);
        break;
    case 0xbf: { /* 168c: the tempo */
        set_dw(SCORE_AT, at);
        uint16_t tempo = score_word();
        set_dw(TEMPO, tempo);
        if (!dw(TICK_COUNT))
            set_dw(TEMPO_FIRST, tempo);
        set_dw(TEMPO_SET, 1);
        set_dw(TEMPO_SET_2, 1);
        on(0, 3);
        break;
    }
    case 0xc0: { /* 16b8 */
        uint16_t bar = (uint16_t)score_signed(at, 1);
        set_dw(TEMPO_BAR, bar);
        if (!dw(TICK_COUNT))
            set_dw(TEMPO_BAR_FIRST, bar);
        on(1, 2);
        break;
    }
    case 0xc2: /* 16cc */
        on(0, 4);
        break;
    case 0xc3: /* 16d4: a digitized sound */
        set_dw(SCORE_AT, (uint16_t)(at + 1));
        score_digitized((uint16_t)score_signed(at, 1));
        advance(2);
        next_after(1);
        break;
    case 0xc4: /* 16f4: a call of the driver's */
        set_dw(SCORE_AT, at);
        score_call(score_word());
        on(1, 3);
        break;
    case 0xc5: case 0xc6: case 0xc7: case 0xc8: /* 1700 */
        on(0, 5);
        break;
    case 0xc9: case 0xca: case 0xcb: case 0xcc: { /* 1708...: number against variable: gosub */
        int16_t number = score_signed(at, 2);
        uint8_t value = variable(score_signed(at, 1));
        if (code == 0xc9)
            score_gosub(at, number < value, 0);
        else if (code == 0xca)
            score_gosub(at, number > value, number > value);
        else if (code == 0xcb)
            score_gosub(at, number != value, number != value);
        else
            score_gosub(at, number == value, number == value);
        break;
    }
    case 0xcd: case 0xce: case 0xcf: case 0xd0: { /* 1788...: variable against variable: goto */
        uint8_t a = variable(score_signed(at, 1)), b = variable(score_signed(at, 2));
        if (code == 0xcd)
            score_goto(at, b < a, 0);
        else if (code == 0xce)
            score_goto(at, b > a, b > a);
        else if (code == 0xcf)
            score_goto(at, b != a, b != a);
        else
            score_goto(at, b == a, b == a);
        break;
    }
    case 0xd1: case 0xd2: case 0xd3: case 0xd4: { /* 180c...: number against variable: goto */
        int16_t number = score_signed(at, 2);
        uint8_t value = variable(score_signed(at, 1));
        if (code == 0xd1)
            score_goto(at, number < value, number < value);
        else if (code == 0xd2)
            score_goto(at, number > value, number > value);
        else if (code == 0xd3)
            score_goto(at, number != value, 1 + (number != value));
        else
            score_goto(at, number == value, 1 + (number == value));
        break;
    }
    case 0xe0: /* (15d1 itself: the same instruction again, for ever) */
        for (;;)
            ;
    case 0xe2: { /* 1870 */
        int16_t a = score_signed(at, 1);
        set_variable(a, (uint8_t)(variable(a) - score_byte(at, 2)));
        on(0, 3);
        break;
    }
    case 0xe5: case 0xe6: { /* 1886, 1894 */
        int16_t a = score_signed(at, 1);
        set_variable(a, (uint8_t)(variable(a) + (code == 0xe5 ? -1 : 1)));
        on(1, 2);
        break;
    }
    case 0xe7: { /* 18a2: a variable written into the score */
        uint8_t value = variable(score_signed(at, 1));
        set_db((uint16_t)(at + 2 + score_signed(at, 2) + 1), value);
        on(1, 3);
        break;
    }
    case 0xe8: /* 18bc */
        set_variable(score_signed(at, 1), variable(score_signed(at, 2)));
        on(1, 3);
        break;
    case 0xe9: /* 18d4 */
        POLL();
        set_variable(score_signed(at, 1), score_byte(at, 2));
        on(1, 3);
        break;
    case 0xea: { /* 18e0: a table's entry (by a variable) written into the score */
        int16_t n = score_signed(at, 2);
        uint16_t table = (uint16_t)(at + 3);
        uint8_t value = db((uint16_t)(table + variable(score_signed(at, 1))));
        set_db((uint16_t)(table + n + (int8_t)db((uint16_t)(table + n)) + 1), value);
        advance((uint16_t)(n + 4));
        POLL();
        break;
    }
    case 0xeb: { /* 190c: a random number from low to high written into the score */
        set_dw(SCORE_AT, (uint16_t)(at + 1));
        int16_t low = score_signed(at, 1);
        set_dw(SCORE_AT, (uint16_t)(at + 2));
        int16_t range = (int16_t)(score_signed(at, 2) - low + 1);
        set_dw(SCORE_AT, (uint16_t)(at + 3));
        int16_t remainder;
        if (!score_divide(random_next() & 0x7fff, range, &remainder))
            return;
        stack_set_word((uint16_t)(flag_below - 1), (uint16_t)remainder);  /* [bp-2] */
        set_db((uint16_t)(at + 3 + score_signed(at, 3) + 1), (uint8_t)(low + remainder));
        advance(4);
        next_after(1);
        break;
    }
    case 0xec: { /* 1958: a random entry of a table written into the score */
        int16_t n = score_signed(at, 1);
        set_dw(SCORE_AT, (uint16_t)(at + 2));
        int16_t remainder;
        if (!score_divide(random_next() & 0x7fff, n, &remainder))
            return;
        uint16_t table = (uint16_t)(at + 2);
        uint8_t value = db((uint16_t)(table + remainder));
        set_db((uint16_t)(table + n + (int8_t)db((uint16_t)(table + n)) + 1), value);
        advance((uint16_t)(n + 3));
        next_after(1);
        break;
    }
    case 0xed: /* 199a: skip */
        advance((uint16_t)(score_signed(at, 1) + 3));
        POLL();
        break;
    case 0xee: /* 19a8 */
        set_cur_b(CH_TRANSPOSE, score_byte(at, 1));
        on(1, 2);
        break;
    case 0xef: /* 19b2: panning */
        set_cur_b(CH_PAN_PERIOD, score_byte(at, 1));
        set_cur_b(CH_PAN_STEP, score_byte(at, 2));
        set_cur_b(CH_PAN_COUNT, 1);
        on(1, 3);
        break;
    case 0xf0: /* 19c6: the balance */
        set_dw(SCORE_AT, (uint16_t)(at + 1));
        set_cur_b(CH_BALANCE, score_byte(at, 1));
        advance(2);
        channel_set_pan();
        set_volume_changed(1);
        next_after(1);
        break;
    case 0xf1: { /* 19ea: the volume's slide set (never louder while ending) */
        int16_t value = (int16_t)((int8_t)score_byte(at, 1) >> 1) - 0x32;
        if (cur_b(CH_ENDING)) {
            if ((int8_t)cur_b(CH_VOLUME_SLIDE) > value)
                set_cur_b(CH_VOLUME_SLIDE, (uint8_t)value);
            on(1, 2);
            break;
        }
        set_cur_b(CH_VOLUME_SLIDE, (uint8_t)value);
        advance(2);
        set_volume_changed(1);
        POLL();
        break;
    }
    case 0xf2: /* 1a1a */
        set_cur_b(CH_DETUNE, score_byte(at, 1));
        on(1, 2);
        break;
    case 0xf3: /* 1a24: the volume sliding (not while ending) */
        if (!cur_b(CH_ENDING)) {
            set_cur_b(CH_SLIDE_PERIOD, score_byte(at, 1));
            set_cur_b(CH_SLIDE, score_byte(at, 2));
            set_cur_b(CH_SLIDE_COUNT, 1);
        }
        on(1, 3);
        break;
    case 0xf4: /* 1a40: the volume */
        set_cur_b(CH_VOLUME, (uint8_t)((int8_t)score_byte(at, 1) >> 1));
        POLL();
        advance(2);
        set_volume_changed(1);
        POLL();
        break;
    case 0xf5: /* 1a4a */
        set_cur_b(CH_BEND, score_byte(at, 1));
        on(1, 2);
        break;
    case 0xf6: /* 1a54 */
        set_cur_b(CH_FIXED_HOLD, score_byte(at, 1));
        set_cur_b(CH_RELEASE, 0);
        on(1, 2);
        break;
    case 0xf7: /* 1a62 */
        set_cur_b(CH_RELEASE, score_byte(at, 1));
        set_cur_b(CH_FIXED_HOLD, 0);
        on(1, 2);
        break;
    case 0xf8: /* 1a70: the instrument */
        set_dw(SCORE_AT, (uint16_t)(at + 1));
        set_cur_b(CH_INSTRUMENT, score_byte(at, 1));
        advance(2);
        channel_set_instrument();
        next_after(1);
        break;
    case 0xf9: /* 1a90: return */
        if (cur_w(CH_RETURN)) {
            set_cur_w(CH_AT, cur_w(CH_RETURN));
            set_cur_w(CH_RETURN, 0);
        } else
            advance(1);
        POLL();
        break;
    case 0xfa: { /* 1aaa: gosub */
        set_dw(SCORE_AT, at);
        uint16_t to = score_word();
        set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 3));
        set_cur_w(CH_AT, to);
        next_after(1);
        break;
    }
    case 0xfb: { /* 1ac6: goto */
        set_dw(SCORE_AT, at);
        uint16_t to = score_word();
        POLL();
        set_cur_w(CH_AT, to);
        next_after(1);
        break;
    }
    case 0xfc: { /* 1ad6: a new start */
        set_dw(SCORE_AT, at);
        uint16_t to = score_word();
        set_cur_w(CH_START, to);
        set_cur_w(CH_AT, to);
        set_cur_w(CH_INNER_LOOP, to);
        set_cur_w(CH_OUTER_LOOP, to);
        set_cur_w(CH_TRACK, to);
        next_after(1);
        break;
    }
    case 0xfd: { /* 1af6: from the start again */
        uint16_t track = cur_w(CH_TRACK);
        set_cur_w(CH_START, track);
        set_cur_w(CH_AT, track);
        set_cur_w(CH_INNER_LOOP, track);
        set_cur_w(CH_OUTER_LOOP, track);
        static const uint8_t cleared[] = {CH_BEND, CH_SLIDE, CH_PAN_STEP, CH_DETUNE, CH_VOLUME_SLIDE};
        for (size_t i = 0; i < sizeof cleared; i++)
            set_cur_b(cleared[i], 0);
        set_cur_w(CH_INNER_COUNT, 0);
        set_cur_w(CH_OUTER_COUNT, 0);
        set_cur_b(CH_VOLUME, 0);
        set_cur_b(CH_SLIDE_COUNT, 0);
        set_cur_b(CH_PAN_COUNT, 0);
        set_cur_b(CH_RELEASE, 0);
        POLL();
        break;
    }
    case 0xfe: /* 1b2e: the outer loop: repeated n times (0: ends it) */
        if (!cur_w(CH_OUTER_COUNT)) {
            if (!score_byte(at, 1)) {
                advance(2);
                set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
                set_cur_w(CH_OUTER_COUNT, 0);
            } else {
                set_cur_w(CH_OUTER_COUNT, (uint16_t)score_signed(at, 1));
                set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_OUTER_LOOP));
            }
            POLL();
            break;
        }
        set_cur_w(CH_OUTER_COUNT, (uint16_t)(cur_w(CH_OUTER_COUNT) - 1));
        if (!cur_w(CH_OUTER_COUNT)) {
            advance(2);
            set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
            set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
        } else
            set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
        POLL();                     /* 1b81's jump back to 1b5e */
        set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
        set_cur_w(CH_INNER_LOOP, cur_w(CH_OUTER_LOOP));
        POLL();
        break;
    case 0xff: /* 1b84: the inner loop */
        if (!cur_w(CH_INNER_COUNT)) {
            if (!score_byte(at, 1)) {
                advance(2);
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
            } else {
                set_cur_w(CH_INNER_COUNT, (uint16_t)score_signed(at, 1));
                set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
            }
            POLL();
            break;
        }
        set_cur_w(CH_INNER_COUNT, (uint16_t)(cur_w(CH_INNER_COUNT) - 1));
        POLL();                     /* the jump back to 1ba8, or 1bbe's to 1b5e */
        if (cur_w(CH_INNER_COUNT)) {
            set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
        } else {
            advance(2);
            set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
        }
        POLL();
        break;
    }
}

/* 1594: the current channel's tick: the note counted down (released when its hold ends); at its
 * end the score read on (its instructions) to the next note or rest; then the bend, the slides. */
static void channel_step(void)
{
    set_db(BANK, db((uint16_t)(VOICE_BANKS + voice())));
    set_db(VOICE_REGISTER, db((uint16_t)(VOICE_REGISTERS + voice())));
    if (!cur_b(CH_LEFT))
        goto next;
    if (cur_b(CH_HOLD)) {
        set_cur_b(CH_HOLD, (uint8_t)(cur_b(CH_HOLD) - 1));
        if (!cur_b(CH_HOLD))
            channel_key_off();
    }
    set_cur_b(CH_LEFT, (uint8_t)(cur_b(CH_LEFT) - 1));
    if (!cur_b(CH_LEFT)) {
        for (;;) {
            uint16_t at = cur_w(CH_AT);
            uint8_t code = db(at);
            if (!(code & 0x80) || (int8_t)code <= (int8_t)0xbb)
                break;
            set_volume_changed(0);
            score_instruction(code, at);
        }
        /* 1bc0: a note (and its length), or a rest */
        uint16_t at = cur_w(CH_AT);
        set_cur_b(CH_NOTE, db(at));
        set_cur_b(CH_LEFT, db((uint16_t)(at + 1)));
        set_dw(SCORE_AT, (uint16_t)(at + 2));
        advance(2);
        if (cur_b(CH_NOTE) && cur_b(CH_LEFT)) {
            if (cur_b(CH_FIXED_HOLD))
                set_cur_b(CH_HOLD, cur_b(CH_FIXED_HOLD));
            else
                set_cur_b(CH_HOLD, (uint8_t)(cur_b(CH_LEFT) - cur_b(CH_RELEASE)));
            channel_note_on();
        } else {
            if (volume_changed())
                channel_set_volume();
            channel_key_off();
        }
    }
    /* 1c08 */
    if (cur_b(CH_BEND))
        channel_bend();
    set_volume_changed(0);
    if (cur_b(CH_SLIDE_COUNT) || cur_b(CH_PAN_COUNT)) {
        set_cur_b(CH_SLIDE_COUNT, (uint8_t)(cur_b(CH_SLIDE_COUNT) - 1));
        if (!cur_b(CH_SLIDE_COUNT)) {
            set_cur_b(CH_SLIDE_COUNT, cur_b(CH_SLIDE_PERIOD));
            if (cur_b(CH_SLIDE)) {
                set_cur_b(CH_VOLUME_SLIDE, (uint8_t)(cur_b(CH_VOLUME_SLIDE) + cur_b(CH_SLIDE)));
                set_volume_changed(1);
            }
        }
        set_cur_b(CH_PAN_COUNT, (uint8_t)(cur_b(CH_PAN_COUNT) - 1));
        if (!cur_b(CH_PAN_COUNT)) {
            set_cur_b(CH_PAN_COUNT, cur_b(CH_PAN_PERIOD));
            if (cur_b(CH_PAN_STEP)) {
                set_cur_b(CH_BALANCE, (uint8_t)(cur_b(CH_BALANCE) + cur_b(CH_PAN_STEP)));
                channel_set_pan();
                set_volume_changed(1);
            }
        }
    }
    if (volume_changed())
        channel_set_volume();
next:
    set_db(CHANNEL_INDEX, (uint8_t)(voice() + 1));
}

/* 1c76: the nine channels' step (the ninth by a jump: a poll, and its frame a word higher: its
 * push of DI where the others' flag is). The stack: the tick's entry (push ds), 0652's call and
 * its four pushes, 1c76's call, 1594's call and its bp: the frame's bp 18 bytes below the entry's
 * stack pointer. */
static void channels_step(void)
{
    set_db(CHANNEL_INDEX, 0);
    for (int i = 0; i < ALL_CHANNELS; i++) {
        set_dw(CURRENT_CHANNEL, channel_address(i));
        if (i == 8) {
            POLL();
            stack_set_word(0x16, DI);
            flag_below = 0x13;
        } else
            flag_below = 0x15;
        channel_step();
    }
}

static void callback_run(uint16_t procedure);

/* 0c2f: the countdown: at its end its procedure run (once). */
static void countdown_step(void)
{
    if (!dw(COUNTDOWN_START))
        return;
    set_dw(COUNTDOWN, (uint16_t)(dw(COUNTDOWN) - 1));
    if (dw(COUNTDOWN))
        return;
    set_dw(COUNTDOWN, dw(COUNTDOWN_START));
    if (!dw(MUSIC_CALLBACK))
        return;
    uint16_t procedure = dw(MUSIC_CALLBACK);
    set_dw(MUSIC_CALLBACK, 0);
    callback_run(procedure);
}

/* 0652: the tick: the channels stepped (unless busy), the countdown, the fades, the sweeps
 * counted down; when none sweeps any more, service calls no longer wanted (TICK_RESULT -1). */
static void music_tick(void)
{
    if (dw(MUSIC_BUSY))
        return;
    uint16_t es = ES, si = SI, di = DI, bp = BP;
    random_next();
    set_cw(TICKS, (uint16_t)(cw(TICKS) + 1));
    set_dw(TICK_COUNT, (uint16_t)(dw(TICK_COUNT) + 1));
    channels_step();
    countdown_step();
    fade_step();
    BP = bp, DI = di, SI = si, ES = es;
    set_db(SWEEPING, 0);
    for (int voice = 8; voice > 0; voice--) {
        sweep_step(voice);
        if (voice > 1)
            POLL();
    }
    sweep_step(0);
    if (db(SWEEPING))
        return;
    if (dw(SERVICE_WANTED) != 0xffff) {
        set_dw(SERVICE_WANTED, 0xffff);
        set_dw(TICK_RESULT, 0xffff);
    }
}

/* 06c8: the service: the sweeping voices' frequencies. */
static void music_service(void)
{
    for (int voice = 8; voice > 0; voice--) {
        sweep_play(voice);
        if (voice > 1)
            POLL();
    }
    sweep_play(0);
}

/* ---- the commands ---- */

/* The music's tracks (0x20 to 0x3f, 0x8020 to 0x8026): what ends before, the channels started
 * (STEP_DRUMS: DRUM_CHANNEL set), the last by a jump (a poll); unless the track `unless_playing`
 * plays. */
enum { PRELUDE_NONE, PRELUDE_MUSIC_END, PRELUDE_ALL_END, PRELUDE_VARIABLE_ALL_END };
enum { STEP_DRUMS = 0x100 };

typedef struct {
    uint16_t channel, track;
} Step;
#define S(c, t) {c, t}
#define DRUMS(n) {STEP_DRUMS, n}
typedef struct {
    uint8_t prelude, last_by_jump;
    uint16_t unless_playing;
    Step steps[10];
} Music;

static const Music music_20 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x118a), S(1, 0x1233), S(2, 0x1224), S(3, 0x13a6), S(4, 0x13c4), S(5, 0x13e4)}};
static const Music music_21 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x7f91), S(1, 0x81e0), S(2, 0x8272), S(3, 0x8328), S(4, 0x7f84)}};
static const Music music_22 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x23a4), S(1, 0x2392), S(2, 0x2399), S(3, 0x24d0), S(4, 0x2581)}};
static const Music music_23 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x7c0e), S(1, 0x7caf), S(2, 0x7d0d), S(3, 0x7d18), S(4, 0x7df6), S(5, 0x7ef6)}};
static const Music music_24 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x271b), S(1, 0x29c8), S(2, 0x2a3a), S(3, 0x2b78), S(4, 0x2716)}};
static const Music music_26 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x5d0c), S(1, 0x5d3e), S(2, 0x5e16), S(3, 0x6194), S(4, 0x62cb), S(5, 0x6358)}};
static const Music music_27 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x663b), S(1, 0x6630), S(2, 0x6947), S(3, 0x693c)}};
static const Music music_28 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x40f1), S(1, 0x40e6), S(2, 0x411e), S(3, 0x4113), DRUMS(4), S(4, 0x4138), S(5, 0x4237)}};
static const Music music_29 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x3eed), S(1, 0x3ec2), S(2, 0x3ecf), S(3, 0x3ede), DRUMS(5), S(5, 0x3f90)}};
static const Music music_2b = {PRELUDE_ALL_END, 0, 0, {S(0, 0x48f2), S(1, 0x48d8), DRUMS(3), S(2, 0x48e5), S(3, 0x495b), S(4, 0x4a96), S(5, 0x4a98)}};
static const Music music_2d = {PRELUDE_ALL_END, 0, 0, {S(0, 0x4d80), S(1, 0x4d68), S(2, 0x4d73), DRUMS(3), S(3, 0x4ec1), S(4, 0x4fb9)}};
static const Music music_2e = {PRELUDE_VARIABLE_ALL_END, 0, 0, {S(0, 0x6ccf), S(1, 0x6cae), S(2, 0x6cb9), S(3, 0x6cc4), DRUMS(5), S(5, 0x6dcf)}};
static const Music music_2f = {PRELUDE_ALL_END, 0, 0, {S(0, 0x6f4b), S(1, 0x6f2a), S(2, 0x6f35), S(3, 0x6f40), DRUMS(4), S(4, 0x7039)}};
static const Music music_30 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x7176), S(1, 0x718b), S(2, 0x71b9), S(3, 0x71c4), DRUMS(5), S(5, 0x71df)}};
static const Music music_31 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x74b7), S(1, 0x7496), S(2, 0x74a1), S(3, 0x74ac), DRUMS(5), S(5, 0x758d)}};
static const Music music_32 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x518d), S(1, 0x52aa), S(2, 0x5182), S(4, 0x533a), S(5, 0x538d)}};
static const Music music_33 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x6b78), S(1, 0x6c05), S(2, 0x6c0a), S(3, 0x6c0c)}};
static const Music music_35 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x6a56), S(1, 0x6aae), S(2, 0x6b12), S(3, 0x6b42)}};
static const Music music_36 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x3af4), S(1, 0x3ba9), S(2, 0x3bcc), S(3, 0x3be3), S(4, 0x3bf7), S(5, 0x3c11)}};
static const Music music_37 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x2c10), S(1, 0x2d8e), S(2, 0x2f5c), S(3, 0x2fee), S(4, 0x308b), S(5, 0x3177)}};
static const Music music_38 = {PRELUDE_ALL_END, 1, 0, {S(0, 0x143c), S(1, 0x1586), S(2, 0x1699), S(3, 0x18d9), S(4, 0x19df), S(5, 0x1ab7)}};
static const Music music_39 = {PRELUDE_ALL_END, 0, 0x3496, {S(0, 0x3496), S(1, 0x36df), S(2, 0x37a8), S(3, 0x392c)}};
static const Music music_3a = {PRELUDE_ALL_END, 0, 0, {S(0, 0x859e), S(1, 0x85c9), S(2, 0x85ef), S(3, 0x863f), S(4, 0x8677)}};
static const Music music_3b = {PRELUDE_ALL_END, 0, 0, {S(0, 0x78fc), S(1, 0x79fc), S(2, 0x7b11)}};
static const Music music_3d = {PRELUDE_ALL_END, 0, 0, {S(0, 0x3c7a), S(1, 0x3c6d), DRUMS(2), S(2, 0x3d0a), S(4, 0x3e29), S(5, 0x3c66)}};
static const Music music_3e = {PRELUDE_ALL_END, 0, 0, {S(0, 0x6c2f), S(1, 0x6c53), S(2, 0x6c6b), S(3, 0x6c7b), S(4, 0x6c93), S(5, 0x6c28)}};
static const Music music_3f = {PRELUDE_MUSIC_END, 0, 0, {S(0, 0x1122), S(2, 0x1145), S(3, 0x1167)}};
static const Music music_8020 = {PRELUDE_MUSIC_END, 0, 0x7722, {S(0, 0x7722), S(1, 0x7745), S(2, 0x775f), S(3, 0x7779)}};
static const Music music_8021 = {PRELUDE_MUSIC_END, 0, 0x780c, {S(0, 0x780c), S(1, 0x783f), S(2, 0x785b), S(3, 0x787d)}};
static const Music music_8022 = {PRELUDE_ALL_END, 0, 0x7792, {S(0, 0x7792), S(1, 0x77bf), S(2, 0x77d9), S(3, 0x77f3)}};
static const Music music_8023 = {PRELUDE_MUSIC_END, 0, 0x76b4, {S(0, 0x76b4), S(1, 0x76d5), S(2, 0x76ef), S(3, 0x7709)}};
static const Music music_8024 = {PRELUDE_MUSIC_END, 1, 0, {S(0, 0x78a6), S(1, 0x78c7), S(2, 0x78e3)}};
static const Music music_8025 = {PRELUDE_MUSIC_END, 0, 0, {S(0, 0x7b8a), S(1, 0x7bb2), S(2, 0x7be0)}};
/* 2e26 and 2e87: eight channels, with a countdown of 0x30 ticks; 3127, 314e: the countdown's
 * procedures (0x25's music, from its start or another) */
static const Music music_8026 = {PRELUDE_NONE, 0, 0, {S(0, 0x1d81), S(1, 0x1e2f), S(2, 0x1edf), S(3, 0x1f8c), S(4, 0x2015), S(5, 0x20bf), S(6, 0x216c), S(7, 0x21fb)}};
static const Music music_34 = {PRELUDE_ALL_END, 0, 0, {S(0, 0x1d1e), S(1, 0x1e0f), S(2, 0x1ecf), S(3, 0x1f4c), S(4, 0x2005), S(5, 0x208e), S(6, 0x213b), S(7, 0x21e3)}};
static const Music music_first = {PRELUDE_NONE, 0, 0, {S(0, 0x53a8), S(1, 0x55f1), S(2, 0x5893), S(3, 0x59ca), S(4, 0x5b22)}};
static const Music music_second = {PRELUDE_NONE, 0, 0, {S(0, 0x5406), S(1, 0x5694), S(2, 0x5896), S(3, 0x59cd), S(4, 0x5b25)}};
#undef S
#undef DRUMS

static void music_play(const Music *music, void (*start)(uint16_t, uint16_t))
{
    if (music->unless_playing && channel_playing_track(music->unless_playing))
        return;
    switch (music->prelude) {
    case PRELUDE_VARIABLE_ALL_END:
        set_db(SCORE_VARIABLES, 0);
        all_end();
        break;
    case PRELUDE_MUSIC_END:
        music_end();
        break;
    case PRELUDE_ALL_END:
        all_end();
        break;
    }
    int count = 0;
    while (count < 10 && music->steps[count].track)
        count++;
    for (int i = 0; i < count; i++) {
        const Step *step = &music->steps[i];
        if (step->channel == STEP_DRUMS) {
            set_db(DRUM_CHANNEL, (uint8_t)step->track);
            continue;
        }
        if (i == count - 1 && music->last_by_jump)
            POLL();
        start(channel_address(step->channel), step->track);
    }
}

/* 3127, 314e: the countdown's procedures: all silent, 0x25's music (in the tick: their frames on
 * its stack, 04a0's then the channels' starts'). */
static void music_restart(const Music *music, void (*start)(uint16_t, uint16_t))
{
    music_reset();
    music_play(music, start);
}

/* The procedures of MUSIC_CALLBACK. */
static void callback_run(uint16_t procedure)
{
    if (procedure == CALLBACK_RESTART_FIRST)
        music_restart(&music_first, channel_start_in_tick);
    else if (procedure == CALLBACK_RESTART_SECOND)
        music_restart(&music_second, channel_start_in_tick);
    else {
        static int told;
        if (!told++)
            fprintf(stderr, "recol: the PAS driver's countdown calls %04x, which has no C (ignored)\n", procedure);
    }
}

/* 30da (0x25): the tracks of 0x34's or 0x8026's music go on after their countdown (with
 * 0x25's); if 0x25's plays, it goes on from its start after it; otherwise 0x25's started, with
 * a countdown of 0xc0 ticks. */
static void music_25(void)
{
    if (dw(COUNTDOWN) && channels_playing(MUSIC_CHANNELS)) {
        if (channel_playing_track(0x1d1e) || channel_playing_track(0x1d81))
            set_dw(MUSIC_CALLBACK, CALLBACK_RESTART_SECOND);
        else if (!channel_playing_track(0x53a8))
            set_dw(MUSIC_CALLBACK, CALLBACK_RESTART_FIRST);
        return;
    }
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0xc0);
    set_dw(COUNTDOWN_START, 0xc0);
    music_restart(&music_first, channel_start);
}

/* 2e26 (0x8026): unless 0x34's music plays (its eighth channel not yet at 21fb), the music with
 * the countdown. */
static void music_with_countdown(void)
{
    if (channel_playing_track(0x1d1e) && dw((uint16_t)(channel_address(7) + CH_AT)) > 0x21fb)
        return;
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0x30);
    set_dw(COUNTDOWN_START, 0x30);
    music_restart(&music_8026, channel_start);
}

/* 2e87 (0x34) */
static void music_with_countdown_2(void)
{
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0x30);
    set_dw(COUNTDOWN_START, 0x30);
    music_play(&music_34, channel_start);
}

/* 2de0 (0x3c): four channels of random notes (the others go on). */
static void music_random(void)
{
    static const uint16_t tracks[3] = {0x1ce6, 0x1ced, 0x1cf4};
    static const uint8_t bases[3] = {0xe, 0x1c, 0x2a};
    for (int i = 0; i < 3; i++) {
        uint16_t value = (uint16_t)((random_next() & 7) + bases[i]);
        set_db((uint16_t)(tracks[i] + 1), (uint8_t)value);
        channel_start(channel_address(i), tracks[i]);
    }
    POLL();
    channel_start(channel_address(3), 0x1cf6);
}

/* 1ccc: an effect's digitized sound, if the digitized part plays and no music has drums: 1 if
 * started (the effect's FM sound is then not played). AX: digi_play's, or the original's
 * return address when started. */
static int effect_digitized(uint16_t sound, uint16_t return_address)
{
    AX = sound;
    if (dw(DIGI_RESULT) || db(DRUM_CHANNEL) != 0xff)
        return 0;
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_play(sound);
    DS = ds;
    if (AX)
        return 0;
    AX = return_address;
    return 1;
}

/* The sound effects (0x40 to 0x5d): a digitized sound (-1: none), else FM tracks on the effects'
 * channels (none: 0), the last by a jump (a poll). The original's address of each, for the return
 * address (+6) 1ccc leaves in AX. */
typedef struct {
    uint16_t address;
    int16_t sound;
    uint16_t tracks[3];
} Effect;
static const Effect effects[0x1e] = {
    {0x1d26, 0x1f, {0x1f2}}, {0x1d1a, 0x20, {0x1fe}}, {0x1d4a, 0x1e, {0x252}}, {0x1d56, 0x1b, {0x25e}},
    {0x1d3e, 0x12, {0x20a}}, {0x1d32, 0x11, {0x216}}, {0x1d62, -1, {0x1dc}}, {0x1d68, -1, {0x1e8}},
    {0x1cea, 0x1d, {0x222}}, {0x1cf6, 0x22, {0x22e}}, {0x1d02, 0x1c, {0x23a}}, {0x1d0e, 0x21, {0x246}},
    {0x1d6e, 0xe, {0x278, 0x29e}}, {0x1d82, 0xa, {0}}, {0x1d89, 6, {0}}, {0x1d90, 0xb, {0x29e}},
    {0x1d9d, 7, {0x278}}, {0x1daa, 5, {0x278, 0x29e}}, {0x1dbe, 0xc, {0}}, {0x1dc5, 0x13, {0}},
    {0x1dcc, 0xd, {0x302}}, {0x1dd9, 0x14, {0x2e8}}, {0x1de6, 9, {0x2b2, 0x2c4, 0x2d6}}, {0x1e01, 0x10, {0x2f8}},
    {0x1e0e, 0x15, {0}}, {0x1e15, -1, {0x26a}}, {0x1e1c, 0xf, {0}}, {0x1e30, 0x16, {0x28a, 0x29e}},
    {0x1e23, 8, {0x278}}, {0x1e44, -1, {0x316}},
};

static void effect_play(const Effect *effect)
{
    if (effect->sound >= 0 &&
        effect_digitized((uint16_t)effect->sound, (uint16_t)(effect->address + EFFECT_DIGITIZED_RETURN)))
        return;
    int count = 0;
    while (count < 3 && effect->tracks[count])
        count++;
    for (int i = 0; i < count; i++) {
        CX = effect->tracks[i];
        if (i == count - 1)
            POLL();
        effect_start(effect->tracks[i]);
    }
}

/* 0b18: a command (AX after: its handler's, the data segment if none). */
static void command(uint16_t code)
{
    AX = c_driver_data_segment();     /* (mov ax, 0x348: relocated) */
    if (code >= 0x8020) {
        if (code > 0x8026)
            return;
        set_db(DRUM_CHANNEL, 0xff);
        switch (code) {
        case 0x8020: music_play(&music_8020, channel_start); break;
        case 0x8021: music_play(&music_8021, channel_start); break;
        case 0x8022: music_play(&music_8022, channel_start); break;
        case 0x8023: music_play(&music_8023, channel_start); break;
        case 0x8024: music_play(&music_8024, channel_start); break;
        case 0x8025: music_play(&music_8025, channel_start); break;
        case 0x8026: music_with_countdown(); break;
        }
        return;
    }
    if (code >= 0x40) {
        if (code <= 0x5d)
            effect_play(&effects[code - 0x40]);
        return;
    }
    if (code >= 0x20) {
        set_db(DRUM_CHANNEL, 0xff);
        static const Music *const pieces[0x20] = {
            &music_20, &music_21, &music_22, &music_23, &music_24, NULL, &music_26, &music_27,
            &music_28, &music_29, &music_28, &music_2b, &music_2b, &music_2d, &music_2e, &music_2f,
            &music_30, &music_31, &music_32, &music_33, NULL, &music_35, &music_36, &music_37,
            &music_38, &music_39, &music_3a, &music_3b, NULL, &music_3d, &music_3e, &music_3f,
        };
        switch (code) {
        case 0x25: music_25(); break;
        case 0x34: music_with_countdown_2(); break;
        case 0x3c: music_random(); break;
        default: music_play(pieces[code - 0x20], channel_start); break;
        }
        return;
    }
    if (code > 8)
        return;
    switch (code) {
    case 0: music_reset(); break;
    case 1: all_end(); break;
    case 2: music_fade(); break;
    case 3: music_end(); break;
    case 4: effects_fade(); break;
    case 5: effects_end(); break;
    case 6: music_pause(); break;
    case 7: music_resume(); break;
    case 8: channels_playing(ALL_CHANNELS); break;
    }
}

/* ======== the entries ======== */

/* 0ac3: init (the music card's port and id, ...; the digitized card's id, port, interrupt and
 * DMA channel at its arguments 3 to 6): 0, or 0x50 (no OPL3). */
static void entry_init(void)
{
    uint16_t ds = DS, di = DI, si = SI;
    DS = c_driver_data_segment();
    uint16_t card = arg_far(1);
    set_cw(MUSIC_CARD_CS, card);
    set_dw(MUSIC_CARD, card);
    if (card == 0x20)
        set_cw(MUSIC_PORT, arg_far(0));
    uint16_t digi_card = arg_far(4);
    if (digi_card >= 0x11 && digi_card <= 0x2f) {
        set_cw(DIGI_CARD_CS, digi_card);
        set_dw(DIGI_RESULT, digi_initialize(arg_far(3), digi_card, arg_far(5), arg_far(6)));
    }
    AX = music_initialize();
    SI = si, DI = di, DS = ds;
    RET_FAR(0);
}

static void entry_command(void)
{
    uint16_t ds = DS, si = SI;
    DS = c_driver_data_segment();
    command(arg_far(0));
    SI = si, DS = ds;
    RET_FAR(0);
}

/* 0bbc: shutdown: silent, the OPL3's second half's NEW bit off, the mixer put back (if there is
 * a digitized card), the digitized part ended, DOS's time set. */
static void entry_shutdown(void)
{
    uint16_t ds = DS, di = DI, si = SI;
    DS = c_driver_data_segment();
    music_reset();
    opl_write(2, 4, 0);
    opl_write(2, 5, 0);
    if (cw(DIGI_CARD_CS))
        mixer_restore();
    {
        uint16_t data = DS;
        DS = c_driver_segment;
        digi_shutdown();
        DS = data;
    }
    c_driver_time_from_clock();  /* 0b9c */
    AX = dw(TICK_RESULT);
    set_dw(TICK_RESULT, 0);
    SI = si, DI = di, DS = ds;
    RET_FAR(0);
}

static void entry_tick(void)
{
    entry_sp = SP;
    uint16_t ds = DS;
    DS = c_driver_data_segment();
    music_tick();
    AX = dw(TICK_RESULT);
    set_dw(TICK_RESULT, 0);
    DS = ds;
    RET_FAR(0);
}

static void entry_service(void)
{
    entry_sp = SP;
    uint16_t ds = DS;
    DS = c_driver_data_segment();
    music_service();
    DS = ds;
    AX = 0;
    RET_FAR(0);
}

static const SoundCEntry entries[] = {
    {ENTRY_INIT, "pas_driver_init", entry_init},
    {ENTRY_COMMAND, "pas_driver_command", entry_command},
    {ENTRY_SHUTDOWN, "pas_driver_shutdown", entry_shutdown},
    {ENTRY_TICK, "pas_driver_tick", entry_tick},
    {ENTRY_SERVICE, "pas_driver_service", entry_service},
};

const SoundCDriver pas_driver = {
    .name = "pas_driver",
    .checksum = DRIVER_CODE_CHECKSUM,
    .code_size = DRIVER_CODE_SIZE,
    .data_size = 0x8700,
    .digitized = {.code_delta = 0x1e04, .ems_delta = 0x1e08, .data_delta = 0x108e, .digi_card_copy = DIGI_CARD_CS},
    .entries = entries,
    .irq_test_name = "pas_driver_irq_test",
    .irq_name = "pas_driver_irq",
};
