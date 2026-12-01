/* RSOUND.COL and GSOUND.COL, the game's MIDI drivers (CONFIG.COL's music cards 0x30, 0x31: a
 * Roland MT-32 or compatible; 0x38: General MIDI), in C: what their x86 code does, written from
 * its disassembly (src/game/sound_c_driver.h: how the drivers in C run in place of the
 * original's code).
 *
 * Both play the music on an MPU-401 in UART mode (its data port, CONFIG.COL's port, 330h; its
 * status and command port next to it): MIDI bytes, nothing else. The two files are two versions
 * of one program, and one engine here plays both (the MidiLayout of each: where its variables
 * and procedures are; `gm` where the code differs):
 *   - the MPU-401's bytes (each when the port is ready, with its status polled; what the
 *     interface sends back read away), its reset, system exclusive messages (with their
 *     checksum: the MT-32's set-up, its patches at shutdown; RSOUND.COL only), the
 *     controllers;
 *   - nine channels (their status bytes' channels 1 to 9, i.e. MIDI channels 2 to 10; the
 *     last, the MT-32's and General MIDI's percussion, is the drums', or an effect's), each
 *     running a score (notes and chords, rests, and the byte
 *     code's instructions: programs, velocity, volume, pan, pitch bend and their slides, loops,
 *     calls, variables and tests, tempo, controllers, digitized sounds), stepped at each tick
 *     (the original's compiled C, its two versions here as `channel_step`, `score_instruction`);
 *     the notes sounding on each channel are kept (four at most) to be ended;
 *   - the commands (the game's music pieces and sound effects): which channels start which
 *     scores, as tables of the original's addresses; the effects first try their digitized
 *     sound;
 *   - fades (the volume of each channel's ending track brought down a step a tick), the pause,
 *     a countdown restarting a piece;
 *   - GSOUND.COL hooks the MPU-401's interrupt (CONFIG.COL's music interrupt, int 0ah for IRQ 2)
 *     while the driver is loaded: its handler reads a byte the interface has, and goes on to the
 *     handler before (`gm_driver_mpu_irq`; reCol's MPU-401 has no interrupt: never called);
 *   - the digitized sounds (COLDIG.BIN), the four drivers' module: src/game/sound_digitized.c.
 * The scores and the variables are in the data segment (the image's paragraph 0x333 on in
 * RSOUND.COL, 0x322 in GSOUND.COL): the C reads them there.
 *
 * Not in C: what no code or score reaches (RSOUND.COL's 013b, 04ba, 04e1, 08bd, 08cb, the
 * service flag at 0127; GSOUND.COL's 11cc, 125d, 126b, 14a6, 1924); the procedures a score's
 * call (instruction 0xc4) could reach but none does are (score_call).
 *
 * A game runs the same with the C or the original (RECOL_ORIGINAL=roland_driver, gm_driver),
 * which tests/verify_sound_driver.py checks, and RECOL_VERIFY checks each call against the
 * original (roland_driver_command, _tick, _service, _irq, _irq_test; gm_driver_...), the sound
 * ports' writes compared too (src/game/lift.c). Untested: card 0x31 (the same driver as 0x30),
 * the MPU-401's timeouts (reCol's is always ready), GSOUND.COL's interrupt handler. */
#include <stdio.h>

#include "sound_c_driver.h"

/* ---- the two drivers' places ---- */

/* The commands' plain handlers: what ends first, the digitized sounds tried (an effect), the
 * channels started (a channel 1 to 9, or a free one of a kind), the last by a jump (a poll). */
enum { PRE_NONE, PRE_MUSIC_END, PRE_ALL_END, PRE_RESET, PRE_VARIABLE };
enum { START_MUSIC = 0x10, START_EFFECT, START_ANY };
typedef struct {
    uint8_t how;
    uint16_t track;
    uint8_t by_jump;
} Start;
typedef struct {
    uint16_t sound, return_address;     /* the digitized sound, the address after its call */
} Digitized;
typedef struct {
    uint16_t address;
    uint8_t prelude;
    Digitized sounds[2];
    Start starts[9];
} Program;
typedef struct {
    uint16_t address;
    void (*run)(void);
} Handler;

typedef struct {
    int gm;                     /* GSOUND.COL */
    /* in the data segment */
    uint16_t digi_result;       /* word: the digitized part's init (0: playing digitized sounds) */
    uint16_t checksum;          /* byte: a system exclusive message's sum */
    uint16_t init_word, init_value;
    uint16_t tick_result;       /* word: tick's result (always 0) */
    uint16_t random;            /* word */
    uint16_t data_port, status_port;    /* words: the MPU-401's */
    uint16_t sysex_header;      /* bytes to 0xff: a system exclusive message's start */
    uint16_t tick_count;        /* word */
    uint16_t tempo_count;       /* word, bytes: the scores' tempo instructions' */
    uint16_t tempo_a, tempo_b, tempo_c;
    uint16_t busy;              /* word: the tick does nothing while set */
    uint16_t running;           /* byte: the last status byte sent */
    uint16_t status;            /* byte: the status byte to send */
    uint16_t chord;             /* byte: a chord was read (the channel's notes for this step) */
    uint16_t beat, bar, count;  /* bytes */
    uint16_t variables;         /* bytes, indexed by a signed byte */
    uint16_t score_at;          /* word: the score's byte being read */
    uint16_t channels;          /* nine of 0x28 bytes (CH_*) */
    uint16_t midi_channel;      /* byte: the channel being stepped (1 to 9) */
    uint16_t notes;             /* bytes[4] by MIDI channel: its notes sounding (0xff: none) */
    uint16_t current;           /* word: the channel being stepped */
    uint16_t countdown, countdown_start, callback;  /* words: ticks to a procedure (once) */
    uint16_t end_score;         /* a score that ends the track */
    uint16_t swap_notes, swap_at[4];    /* procedures the scores call (instruction 0xc4) */
    uint16_t switch_tempo, switch_at;
    uint16_t frame_table_call, frame_table, frame_fade_call, frame_value_call;
    /* in the code segment */
    uint16_t locked;            /* byte: the MPU-401 set up (GSOUND.COL: its interrupt hooked) */
    uint16_t ticks;             /* long: the ticks (service's result) */
    uint16_t fade_count, fade_speed;    /* bytes */
    uint16_t tables[4], bounds[4];      /* the commands' handlers, by 0, 0x20, 0x8020, 0x40 */
    const Program *programs;
    size_t program_count;
    const Handler *handlers;
} MidiLayout;

/* A channel's fields. */
enum {
    CH_LEFT = 0,        /* byte: ticks left of the note (0: the channel is off) */
    CH_BEND_STEP = 1,   /* byte: added to CH_BEND every CH_BEND_PERIOD ticks, CH_BEND_LEFT times */
    CH_VOLUME_STEP = 2, /* byte: added to CH_VOLUME every CH_VOLUME_PERIOD ticks */
    CH_PAN_STEP = 3,    /* byte: added to CH_PAN every CH_PAN_PERIOD ticks */
    CH_NOTE = 4,        /* byte: the note (not transposed) */
    CH_PROGRAM = 5,
    CH_VELOCITY = 6,
    CH_RELEASE = 7,     /* byte: the note's ticks off before its end (negative: tied notes) */
    CH_FIXED_HOLD = 8,
    CH_HOLD = 9,        /* byte: ticks before the notes are released */
    CH_VOLUME_COUNT = 0xa,
    CH_VOLUME_PERIOD = 0xb,
    CH_BEND_COUNT = 0xc,
    CH_PAN_COUNT = 0xd,
    CH_PAN_PERIOD = 0xe,
    CH_PAN = 0xf,
    CH_VOLUME = 0x10,
    CH_BEND = 0x11,     /* byte: the pitch bend's high byte */
    CH_BEND_PERIOD = 0x12,
    CH_BEND_LEFT = 0x13,
    CH_START = 0x14,    /* words: the score's start, where it is, the loops' starts */
    CH_AT = 0x16,
    CH_INNER_LOOP = 0x18,
    CH_OUTER_LOOP = 0x1a,
    CH_INNER_COUNT = 0x1c,
    CH_OUTER_COUNT = 0x1e,
    CH_TRACK = 0x20,    /* word: the track (the score's address), 0x7f80 or 0x8080 when ending */
    CH_RETURN = 0x22,
    CH_TRANSPOSE = 0x25,
    CH_ENDING = 0x26,   /* byte: 0xff: the track is ending (fading out) */
    CHANNEL_SIZE = 0x28,
};

static const MidiLayout roland_layout, gm_layout;
static const MidiLayout *M;
static void use_layout(void) { M = c_driver == &gm_driver ? &gm_layout : &roland_layout; }

/* MIDI channel n's (1 to 9) record: the ninth is the second in memory. */
static uint16_t channel_address(int n) { return (uint16_t)(M->channels + CHANNEL_SIZE * (n == 1 ? 0 : n == 9 ? 1 : n)); }
static uint16_t note_address(uint8_t channel, uint16_t i) { return (uint16_t)(M->notes + (uint16_t)(channel * 4) + i); }


/* ======== the MPU-401 (DS = the data segment) ======== */

static uint16_t status_port(void) { return dw(M->status_port); }
static uint16_t data_port(void) { return dw(M->data_port); }

/* 1c7 (G 127a): a pause: the status read 20000 times. */
static void mpu_delay(void)
{
    uint16_t port = status_port();
    for (int i = 0x4e20; i > 0; i--) {
        in(port);
        if (i > 1)
            POLL();
    }
}

/* 1ed (G 128b): a command to the interface (when it is ready), its acknowledgement (0xfe) waited
 * for: AX 1, or 0 if never. */
static uint16_t mpu_command(uint8_t value)
{
    uint16_t port = status_port();
    for (uint16_t cx = 0xffff;;) {
        if (!(in(port) & 0x40))
            break;
        if (--cx == 0)
            return AX = 0;
        POLL();
    }
    out(port, value);
    port = data_port();
    for (uint16_t cx = 0xffff;;) {
        if (in(port) == 0xfe)
            return AX = 1;
        if (--cx == 0)
            return AX = 0;
        POLL();
    }
}

/* 228 (G 12c6): a MIDI byte, when the interface is ready (0xffff tries); then what it sends back
 * read away. AX: 1, or 0 if never ready. */
static uint16_t midi_send(uint8_t value)
{
    uint16_t result = 0;
    uint16_t port = status_port();
    for (uint16_t cx = 0xffff;;) {
        if (!(in(port) & 0x40)) {
            out(data_port(), value);
            result = 1;
            break;
        }
        if (--cx == 0)
            break;
        POLL();
    }
    for (;;) {
        if (in(status_port()) & 0x80)
            break;
        in(data_port());
        POLL();
    }
    return AX = result;
}

/* 21e (G 12bc): a system exclusive message's byte, added to its sum. */
static uint16_t midi_send_summed(uint8_t value)
{
    set_db(M->checksum, (uint8_t)(db(M->checksum) + value));
    return midi_send(value);
}

/* 25f (G 12fd): a system exclusive message: the header, the bytes at `at` (to 0xff) summed, the
 * checksum, 0xf7; a pause. The terminator's address (SI after). */
static uint16_t sysex_send(uint16_t at)
{
    uint16_t si = M->sysex_header;
    for (;;) {
        uint8_t value = db(si);
        if (value == 0xff)
            break;
        midi_send(value);
        si++;
        POLL();
    }
    set_db(M->checksum, 0);
    si = at;
    for (;;) {
        uint8_t value = db(si);
        if (value == 0xff)
            break;
        midi_send_summed(value);
        si++;
        POLL();
    }
    midi_send((uint8_t)((uint8_t)((db(M->checksum) ^ 0xff) + 1) & 0x7f));
    midi_send(0xf7);
    mpu_delay();
    return SI = si;
}

/* 35b (G 133e): the interface reset (five tries) and its acknowledgement waited for, the
 * interrupts off: AX 0, or 0x52 (no MPU-401). */
static uint16_t mpu_reset(void)
{
    cli();
    uint16_t result = 0x52;
    for (uint8_t tries = 5;;) {
        uint16_t port = status_port();
        out(port, 0xff);
        for (uint16_t cx = 0xffff;;) {
            if (!(in(port) & 0x80))
                break;
            if (--cx == 0)
                break;
            POLL();
        }
        if (in(data_port()) == 0xfe) {
            mpu_delay();
            result = 0;
            break;
        }
        if (--tries == 0)
            break;
        POLL();
    }
    AX = result;
    sti();
    return result;
}

/* A status byte (with the channel's number) sent unless it was the last one. 0495, 04ba,
 * 083c...: the asm's (`running` set before); the compiled C's 0ad8, 0b50... (after). */
static void status_byte_asm(uint8_t value)
{
    if (db(M->running) != value) {
        set_db(M->running, value);
        set_db(M->status, value);
        midi_send(value);
        AL = db(M->status);
    }
}

/* ---- the MT-32's set-up (RSOUND.COL) ---- */

enum {
    R_PATCHES_SENT = 0x54,      /* byte: the patches' messages sent (once) */
    R_REVERB = 0x6b,            /* a message: the reverb's mode, time, level at 0x6e to 0x70 */
    R_PATCH_GROUP = 0x72,       /* bytes: 0x2b1's loop (the patches written back at shutdown) */
    R_PATCH_INDEX = 0x73,
    R_PATCH_TIMBRE = 0x74,
    R_PATCHES = 0x84,           /* the set-up's messages, one after the other (0xff 0xff ends) */
};

/* 2a0: the set-up's messages. AX: the last one's end. */
static void mt32_send_patches(void)
{
    uint16_t at = R_PATCHES;
    for (;;) {
        uint16_t si = (uint16_t)(sysex_send(at) + 1);
        SI = si;
        AX = at = si;
        if (db(si) == 0xff)
            break;
        POLL();
    }
}

/* 2b1: the 128 patches (four messages of 32, eight bytes each) set back: timbre group, number,
 * key shift 0x18, fine tune 0x32, bender range 0x0c, assign mode 0, reverb 1. */
static void mt32_reset_patches(void)
{
    set_db(R_PATCH_GROUP, 0);
    set_db(R_PATCH_INDEX, 0);
    set_db(R_PATCH_TIMBRE, 0);
    for (;;) {
        for (uint16_t si = M->sysex_header;; si++) {
            uint8_t value = db(si);
            if (value == 0xff)
                break;
            midi_send(value);
            POLL();
        }
        set_db(M->checksum, 0);
        midi_send_summed(5);
        midi_send_summed((uint8_t)(db(R_PATCH_GROUP) << 1));
        midi_send_summed(0);
        for (;;) {
            midi_send_summed(db(R_PATCH_GROUP) >> 1);
            midi_send_summed((uint8_t)(db(R_PATCH_INDEX) + db(R_PATCH_TIMBRE)));
            midi_send_summed(0x18);
            midi_send_summed(0x32);
            midi_send_summed(0xc);
            midi_send_summed(0);
            midi_send_summed(1);
            midi_send_summed(0);
            set_db(R_PATCH_INDEX, (uint8_t)(db(R_PATCH_INDEX) + 1));
            if (db(R_PATCH_INDEX) == 0x20)
                break;
            POLL();
        }
        midi_send((uint8_t)((uint8_t)((db(M->checksum) ^ 0xff) + 1) & 0x7f));
        midi_send(0xf7);
        mpu_delay();
        set_db(R_PATCH_INDEX, 0);
        set_db(R_PATCH_TIMBRE, (uint8_t)((db(R_PATCH_TIMBRE) + 0x20) & 0x3f));
        set_db(R_PATCH_GROUP, (uint8_t)(db(R_PATCH_GROUP) + 1));
        if (db(R_PATCH_GROUP) == 4)
            break;
        POLL();
    }
}

/* 939: the reverb (a score's instruction 0xc2): mode, time, level. */
static void mt32_reverb(uint16_t mode, uint16_t time, uint16_t level)
{
    set_db(R_REVERB + 3, (uint8_t)(mode & 3));
    set_db(R_REVERB + 4, (uint8_t)(time & 7));
    set_db(R_REVERB + 5, (uint8_t)(level & 7));
    sysex_send(R_REVERB);
}

/* ---- GSOUND.COL: the MPU-401's interrupt ---- */

enum {
    G_MUSIC_IRQ = 0x8e,         /* word: CONFIG.COL's music interrupt (IRQ) */
    G_SAVED_VECTOR = 0x10f6,    /* far pointer (code segment): its vector before */
    G_MPU_HANDLER = 0x136e,
};

/* 8d (G 1107): the driver's set-up flag; GSOUND.COL hooks the interrupt (int 21h 35h, 25h). */
static void mpu_lock(void)
{
    if (cb(M->locked) == 0xff)
        return;
    set_cb(M->locked, 0xff);
    cli();
    if (M->gm) {
        uint16_t es = ES;
        AX = (uint16_t)((dw(G_MUSIC_IRQ) & 0xf) + 8);
        AH = 0x35;
        cpu_int(0x21);
        set_cw(G_SAVED_VECTOR, BX);
        set_cw(G_SAVED_VECTOR + 2, ES);
        ES = es;
        uint16_t ds = DS;
        BX = (uint16_t)(0x2500 | (uint8_t)((dw(G_MUSIC_IRQ) & 0xf) + 8));
        DX = G_MPU_HANDLER;
        DS = c_driver_segment;
        AX = BX;
        cpu_int(0x21);
        DS = ds;
    }
    sti();
}

/* 9e (G 1149): undone (the vector put back). */
static void mpu_unlock(void)
{
    if (!cb(M->locked))
        return;
    set_cb(M->locked, 0);
    cli();
    if (M->gm) {
        uint16_t ax = AX, bx = BX, cx = CX, ds = DS;
        BX = (uint16_t)(0x2500 | (uint8_t)((dw(G_MUSIC_IRQ) & 0xf) + 8));
        DX = cw(G_SAVED_VECTOR);
        DS = cw(G_SAVED_VECTOR + 2);
        AX = BX;
        cpu_int(0x21);
        DS = ds;
        set_cb(M->locked, 0);
        CX = cx, BX = bx, AX = ax;
    }
    sti();
}

/* G 136e: the interrupt: a byte the interface has read, the interrupt acknowledged; on to the
 * handler before. */
static void entry_mpu_irq(void)
{
    use_layout();
    PUSH(DS);
    PUSH(DX);
    PUSH(AX);
    DS = c_driver_data_segment();
    if (!(in(status_port()) & 0x80))
        in(data_port());
    cli();
    out(0x20, 0x20);
    AX = POP();
    DX = POP();
    DS = POP();
    /* jmp far cs:[10f6]: the iret frame stays for the handler before */
    cpu_call_far(cw(G_SAVED_VECTOR + 2), cw(G_SAVED_VECTOR));
}


/* ======== the channels (asm) ======== */

/* c2 (G 118a): the random numbers. */
static uint16_t random_next(void)
{
    uint16_t value = (uint16_t)(0x9249 + dw(M->random));
    value = (uint16_t)(value >> 3 | value << 13);
    set_dw(M->random, value);
    return AX = value;
}

/* d3: whether a track is ending (AX: the channels' CH_ENDING or'ed). */
static uint16_t channels_ending(void)
{
    static const uint8_t order[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    uint8_t any = 0;
    for (int i = 0; i < 9; i++)
        any |= db((uint16_t)(channel_address(order[i]) + CH_ENDING));
    return AX = any;
}

/* 451 (G 145b; 477: the music's channels, 1 to 6 and 9): whether any channel plays (AX: their
 * CH_LEFT or'ed). */
static uint16_t channels_playing(void)
{
    uint8_t any = 0;
    for (int n = 1; n <= 9; n++)
        any |= db(channel_address(n));
    return AX = any;
}
static uint16_t music_playing(void)
{
    uint8_t any = 0;
    for (int n = 1; n <= 6; n++)
        any |= db(channel_address(n));
    any |= db(channel_address(9));
    return AX = any;
}

/* 14a (G 11e0): the channel (1 to 8) playing the track, or 0 (BX). */
static uint16_t channel_playing_track(uint16_t track)
{
    for (int n = 1; n <= 8; n++) {
        uint16_t channel = channel_address(n);
        if (db(channel) && dw((uint16_t)(channel + CH_TRACK)) == track)
            return BX = channel;
    }
    return BX = 0;
}

/* 495 (G 1481): channel n's pitch bend centred. AX: 1. */
static void pitch_center(uint8_t n)
{
    status_byte_asm((uint8_t)(n | 0xe0));
    midi_send(0);
    midi_send(0x40);
}

/* 63b (G 1640): a channel's record cleared and started on a track (GSOUND.COL: volume 100). */
static void channel_clear(uint16_t channel, uint16_t track)
{
    for (int i = CHANNEL_SIZE; i > 0; i--) {
        set_db((uint16_t)(channel + CHANNEL_SIZE - i), 0);
        if (i > 1)
            POLL();
    }
    AX = 0;
    set_dw((uint16_t)(channel + CH_START), track);
    set_dw((uint16_t)(channel + CH_AT), track);
    set_dw((uint16_t)(channel + CH_INNER_LOOP), track);
    set_dw((uint16_t)(channel + CH_OUTER_LOOP), track);
    set_dw((uint16_t)(channel + CH_TRACK), track);
    set_db((uint16_t)(channel + CH_PAN), 0x40);
    set_db((uint16_t)(channel + CH_BEND), 0x40);
    if (M->gm)
        set_db((uint16_t)(channel + CH_VOLUME), 0x64);
}

/* 621 (G 1626; 61b...: by channel): channel n started on a track (the tick held meanwhile), its
 * pitch bend centred. AX: 1. */
static void channel_start(int n, uint16_t track)
{
    CX = track;
    uint16_t channel = channel_address(n);
    uint16_t busy = dw(M->busy);
    set_dw(M->busy, 0xffff);
    channel_clear(channel, track);
    set_db(channel, 1);
    pitch_center((uint8_t)n);
    set_dw(M->busy, busy);
}

static int channel_free(int n) { return db(channel_address(n)) == 0; }
static int channel_ending(int n) { return db((uint16_t)(channel_address(n) + CH_ENDING)) == 0xff; }

/* 569 (G 14cd): a music track started on a free channel of 1 to 6, else on one whose track is
 * ending (from the sixth); none: AX unchanged. (RSOUND.COL's jumps to the starts go back: a
 * poll.) */
static void start_music(uint16_t track)
{
    CX = track;
    int n = 0;
    for (int i = 1; i <= 6 && !n; i++)
        if (channel_free(i))
            n = i;
    for (int i = 6; i >= 1 && !n; i--)
        if (channel_ending(i))
            n = i;
    if (!n)
        return;
    if (!M->gm)
        POLL();
    channel_start(n, track);
}

/* G 1540: on any channel of 1 to 8 (RSOUND.COL's 4e1 is called by nothing). */
static void start_any(uint16_t track)
{
    CX = track;
    int n = 0;
    for (int i = 1; i <= 8 && !n; i++)
        if (channel_free(i))
            n = i;
    for (int i = 8; i >= 1 && !n; i--)
        if (channel_ending(i))
            n = i;
    if (n)
        channel_start(n, track);
}

/* 5be (G 15c1): a sound effect's track on channel 7 or 8. */
static void start_effect(uint16_t track)
{
    CX = track;
    int n = channel_free(7) ? 7 : channel_free(8) ? 8 : channel_ending(8) ? 8 : channel_ending(7) ? 7 : 0;
    if (n)
        channel_start(n, track);
}

/* 66c (G 1697): channel n's controllers reset: all notes off (0x7b), the controllers (0x79),
 * volume 100, pan centre; GSOUND.COL: reverb, chorus 0, the pitch bend's range 2 (registered
 * parameter 0). The fade stopped. */
static void controllers_reset(uint8_t n)
{
    static const uint8_t roland[8] = {0x7b, 0, 0x79, 0, 7, 0x64, 0xa, 0x40};
    static const uint8_t gm[20] = {0x7b, 0, 0x79, 0, 7, 0x64, 0xa, 0x40, 0x5b, 0, 0x5d, 0, 0x65, 0, 0x64, 0, 6, 2, 0x26, 0};
    set_cb(M->fade_speed, 0);
    uint8_t status = (uint8_t)(n | 0xb0);
    set_db(M->running, status);
    midi_send(status);
    const uint8_t *bytes = M->gm ? gm : roland;
    int count = M->gm ? 20 : 8;
    for (int i = 0; i < count; i++)
        midi_send(bytes[i]);
}

/* 669 (G 168d): every channel's (9 to 1; GSOUND.COL: to 0). */
static void controllers_reset_all(void)
{
    if (M->gm) {
        for (int n = 9; n >= 0; n--) {
            CX = (uint16_t)n;
            controllers_reset((uint8_t)n);
            if (n > 0)
                POLL();
        }
        return;
    }
    for (int n = 9; n >= 1; n--) {
        CX = (uint16_t)n;
        controllers_reset((uint8_t)n);
        if (n > 1)
            POLL();
    }
}

/* 6c4 (G 171f): every channel off, no notes sounding (RSOUND.COL: the digitized sounds
 * stopped); 730 (G 1786): the music's (1 to 6; GSOUND.COL: and 9); 77f (G 17dd): the effects'
 * (7, 8; RSOUND.COL: and 9; GSOUND.COL: the digitized sounds stopped). */
static void channel_off(int n)
{
    uint16_t channel = channel_address(n);
    set_dw(channel, 0);
    set_dw((uint16_t)(channel + 2), 0);
}
static void notes_clear(void)
{
    for (uint16_t i = 0; i < 0x20; i++) {
        set_dw((uint16_t)(M->notes + 2 * i), 0xffff);
        if (i < 0x1f)
            POLL();
    }
    AX = 0xffff;
}
static void digitized_stop(void)
{
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_stop_all();
    DS = ds;
}
static void channels_clear(void)
{
    uint16_t busy = dw(M->busy);
    set_dw(M->busy, 0xffff);
    for (int n = 1; n <= 9; n++)
        channel_off(n);
    notes_clear();
    if (!M->gm)
        digitized_stop();
    set_dw(M->busy, busy);
}
static void music_clear(void)
{
    uint16_t busy = dw(M->busy);
    set_dw(M->busy, 0xffff);
    for (int n = 1; n <= 6; n++)
        channel_off(n);
    if (M->gm)
        channel_off(9);
    notes_clear();
    set_dw(M->busy, busy);
}
static void effects_clear(void)
{
    uint16_t busy = dw(M->busy);
    set_dw(M->busy, 0xffff);
    AX = 0;
    channel_off(7);
    channel_off(8);
    if (M->gm) {
        digitized_stop();
        set_dw(M->busy, 0);
    } else {
        channel_off(9);
        set_dw(M->busy, busy);
    }
}

/* 6ab (G 1710): all silent: the channels cleared, their controllers reset; RSOUND.COL: the
 * set-up's first message again; GSOUND.COL: the countdown's procedure cleared, the digitized
 * sounds stopped. */
static void music_reset(void)
{
    if (M->gm) {
        set_dw(M->callback, 0);
        channels_clear();
        controllers_reset_all();
        digitized_stop();
        return;
    }
    channels_clear();
    controllers_reset_all();
    AX = R_PATCHES;
    sysex_send(R_PATCHES);
}

/* 1d8: RSOUND.COL's set-up (once): silent, the MT-32's messages. */
static void mt32_setup(void)
{
    if (db(R_PATCHES_SENT))
        return;
    music_reset();
    mt32_send_patches();
    set_db(R_PATCHES_SENT, 0xff);
}

/* 7b5 (G 180c): the fade at its speed 1 (GSOUND.COL: the countdown's procedure cleared). */
static void fade_start(void)
{
    if (M->gm)
        set_dw(M->callback, 0);
    set_cb(M->fade_speed, 1);
}

/* 890 (G 1901): a playing channel's track marked as ending (AL: 0xff), on to the score that
 * ends it (RSOUND.COL: at once if its note is in its last tick). */
static void channel_mark_ending(int n)
{
    uint16_t channel = channel_address(n);
    if (!db(channel))
        return;
    if (!M->gm && db(channel) == 1)
        set_dw((uint16_t)(channel + CH_AT), M->end_score);
    set_db((uint16_t)(channel + CH_ENDING), AL);
    set_dw((uint16_t)(channel + CH_TRACK), M->end_score);
}

/* 864 (G 18cf): the music's tracks (1 to 6, 9) faded out; 8ab (G 1912): the effects' (7, 8);
 * 8a8 (G 190f): all. AL: 0xff. */
static void music_end(void)
{
    if (M->gm)
        set_dw(M->callback, 0);
    fade_start();
    AL = 0xff;
    for (int n = 1; n <= 6; n++)
        channel_mark_ending(n);
    channel_mark_ending(9);
}
static void effects_end(void)
{
    fade_start();
    AL = 0xff;
    channel_mark_ending(7);
    channel_mark_ending(8);
}
static void all_end(void)
{
    music_end();
    effects_end();
}

/* 7bc (G 1819): the fade's tick: every fade_speed ticks, each ending track's volume down a
 * step (GSOUND.COL: two), sent; at 0 the track ends. */
static void channel_fade(int n)
{
    uint16_t channel = channel_address(n);
    if (!db(channel) || !db((uint16_t)(channel + CH_ENDING))) {
        if (M->gm)
            set_db((uint16_t)(channel + CH_ENDING), 0);
        return;
    }
    if (!db((uint16_t)(channel + CH_VOLUME))) {
        if (M->gm)
            set_db((uint16_t)(channel + CH_VOLUME_STEP), 0);
        CX = M->end_score;
        set_dw((uint16_t)(channel + CH_AT), M->end_score);
        set_db((uint16_t)(channel + CH_ENDING), 0);
        return;
    }
    set_db((uint16_t)(channel + CH_VOLUME), (uint8_t)(db((uint16_t)(channel + CH_VOLUME)) - 1));
    if (M->gm && db((uint16_t)(channel + CH_VOLUME)))
        set_db((uint16_t)(channel + CH_VOLUME), (uint8_t)(db((uint16_t)(channel + CH_VOLUME)) - 1));
    uint8_t status = (uint8_t)(n | 0xb0);
    set_db(M->status, status);
    if (db(M->running) != status) {
        set_db(M->running, status);
        midi_send(status);
    }
    midi_send(7);
    POLL();     /* (jmp 228) */
    midi_send(db((uint16_t)(channel + CH_VOLUME)));
}
static void fade_tick(void)
{
    if (!cb(M->fade_speed))
        return;
    set_cb(M->fade_count, (uint8_t)(cb(M->fade_count) - 1));
    if ((int8_t)cb(M->fade_count) > 0)
        return;
    set_cb(M->fade_count, cb(M->fade_speed));
    for (int n = 1; n <= 9; n++) {
        AL = (uint8_t)n;
        channel_fade(n);
    }
}

/* 39d (G 13a7): paused: the tick held, every channel's volume 0. AX: 1. */
static void music_pause(void)
{
    set_dw(M->busy, 0xffff);
    for (int n = 1; n <= 9; n++) {
        uint8_t status = (uint8_t)(0xb0 | n);
        set_db(M->running, status);
        midi_send(status);
        midi_send(7);
        POLL();     /* (jmp 228) */
        midi_send(0);
    }
}

/* 3f9 (G 1403): resumed: the volumes back. */
static void music_resume(void)
{
    for (int n = 1; n <= 9; n++) {
        uint8_t status = (uint8_t)(0xb0 | n);
        set_db(M->running, status);
        midi_send(status);
        midi_send(7);
        midi_send(db((uint16_t)(channel_address(n) + CH_VOLUME)));
    }
    set_dw(M->busy, 0);
}


/* ======== a channel's step (the compiled C; CURRENT, MIDI_CHANNEL) ======== */

static uint16_t current(void) { return dw(M->current); }
static uint8_t cur_b(int field) { return db((uint16_t)(current() + field)); }
static void set_cur_b(int field, uint8_t v) { set_db((uint16_t)(current() + field), v); }
static uint16_t cur_w(int field) { return dw((uint16_t)(current() + field)); }
static void set_cur_w(int field, uint16_t v) { set_dw((uint16_t)(current() + field), v); }
static void advance(uint16_t n) { set_cur_w(CH_AT, (uint16_t)(cur_w(CH_AT) + n)); }
static uint8_t midi_channel(void) { return db(M->midi_channel); }
static uint16_t channel_note(uint16_t i) { return note_address(midi_channel(), i); }

/* The score's bytes: SCORE_AT moved on and the byte there. */
static uint16_t score_at(void) { return dw(M->score_at); }
static uint8_t score_next(void)
{
    uint16_t at = (uint16_t)(score_at() + 1);
    set_dw(M->score_at, at);
    return db(at);
}
static uint16_t score_signed(void) { return (uint16_t)(int8_t)score_next(); }
/* c56 (G 1d6): the word after (SCORE_AT on its high byte). */
static uint16_t score_word(void)
{
    uint8_t low = score_next();
    uint8_t high = score_next();
    return (uint16_t)(low | high << 8);
}
static uint16_t variable_address(uint16_t index) { return (uint16_t)(M->variables + (int16_t)index); }
static uint8_t variable(uint16_t index) { return db(variable_address(index)); }
static void set_variable(uint16_t index, uint8_t value) { set_db(variable_address(index), value); }

/* The compiled C's status byte: 0b50's, 0b86's... */
static void status_byte(uint8_t kind)
{
    uint8_t value = (uint8_t)(midi_channel() | kind);
    set_db(M->status, value);
    if (value != db(M->running)) {
        midi_send(value);
        set_db(M->running, db(M->status));
    }
}

/* ad8 (G 48): the channel's notes sounding ended (note on, velocity 0). */
static void notes_off(void)
{
    for (uint8_t i = 0;;) {
        uint8_t note = db(channel_note(i));
        if (note == 0xff)
            return;
        status_byte(0x90);
        midi_send(note);
        midi_send(0);
        set_db(channel_note(i), 0xff);
        i++;
        if (i >= 4)
            return;
        POLL();
    }
}

/* b50 (G cb): a note on, at the channel's velocity. */
static void note_on(uint8_t note)
{
    status_byte(0x90);
    midi_send(note);
    midi_send(cur_b(CH_VELOCITY));
}

/* b86 (G 10f): the program. */
static void program_change(void)
{
    status_byte(0xc0);
    midi_send(cur_b(CH_PROGRAM));
}

/* G 143: a controller. */
static void controller(uint8_t number, uint8_t value)
{
    status_byte(0xb0);
    midi_send(number);
    midi_send(value);
}

/* bb0: the volume (controller 7), unless the track is ending (the fade's). */
static void volume_send(void)
{
    if (cur_b(CH_ENDING))
        return;
    controller(7, cur_b(CH_VOLUME));
}

/* bee (G 183): the pitch bend (its high byte). */
static void bend_send(void)
{
    status_byte(0xe0);
    midi_send(0);
    midi_send(cur_b(CH_BEND));
}

/* c22: the pan (controller 10). */
static void pan_send(void) { controller(0xa, cur_b(CH_PAN)); }

/* ac2 (G 1bf): a digitized sound for the score (if the digitized part plays). */
static void score_digitized(uint16_t sound)
{
    if (dw(M->digi_result))
        return;
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_play(sound);
    DS = ds;
}

/* The instructions' divisions: the processor's divide error by 0 (the program ends). */
static int score_divide(uint16_t dividend, uint16_t divisor, int byte, uint16_t *quotient, uint16_t *remainder)
{
    if (!divisor || (byte && dividend / divisor > 0xff)) {
        AX = dividend;
        cpu_int(0);
        return 0;
    }
    *quotient = (uint16_t)(dividend / divisor);
    *remainder = (uint16_t)(dividend % divisor);
    return 1;
}

static void command_handler(uint16_t address);
static uint16_t frame_word;     /* the word at the step's [bp+8] (the tick's caller's DI or SI) */

/* A call of the score's (instruction 0xc4): the driver's procedures. */
static void score_call(uint16_t procedure)
{
    if (procedure == M->swap_notes) {
        /* 2c8c (G 2c66): two notes (0x32, 0x35) of a score put in a random order */
        uint8_t first = 0x32, second = 0x35;
        if (random_next() & 4) {
            first = 0x35;
            second = 0x32;
        }
        set_db(M->swap_at[0], first);
        set_db(M->swap_at[1], second);
        set_db(M->swap_at[2], second);
        set_db(M->swap_at[3], first);
    } else if (procedure == M->switch_tempo) {
        /* 2d26 (G 2e02): a score's byte switched between 0x10 and 0x18 */
        uint8_t value = db(M->switch_at) == 0x10 ? 0x18 : 0x10;
        set_db(M->switch_at, value);
    } else if (procedure == M->frame_table_call) {
        /* 3172 (G 2b0a; no score calls it): a command's handler of a table, by the caller's word */
        command_handler(cw((uint16_t)(M->frame_table + (frame_word & 0xe))));
    } else if (procedure == M->frame_fade_call) {
        /* 7aa (G 1801; none either): all ended, faded at the caller's word's speed */
        all_end();
        AX = frame_word;
        set_cb(M->fade_speed, AL);
    } else if (procedure && procedure == M->frame_value_call) {
        /* G 2a24 (none either) */
        AX = (uint16_t)((frame_word >> 1) + 0x24);
    } else {
        static int told;
        if (!told++)
            fprintf(stderr, "recol: the %s's score calls %04x, which has no C (ignored)\n", c_driver->name, procedure);
    }
}

/* The scores' tempo: the beat (1854, G e0e), the bar (187c, G e2b). */
static void tempo_beat(void)
{
    set_db(M->beat, score_next());
    uint8_t count = (uint8_t)(db(M->beat) * db(M->bar));
    set_db(M->tempo_b, count);
    set_db(M->count, count);
}
static void tempo_bar(void)
{
    uint8_t c = db(M->tempo_c), bar = db(M->bar);
    set_db(M->tempo_c, score_next());
    set_db(M->bar, score_next());
    if (db(M->tempo_c) != c || db(M->bar) != bar) {
        uint8_t count = (uint8_t)(db(M->beat) * db(M->bar));
        set_db(M->tempo_b, count);
        set_db(M->count, count);
        set_db(M->tempo_a, 1);
        set_dw(M->tempo_count, (uint16_t)(dw(M->tempo_count) + 1));
    }
}

/* G dd9, deb, dfd: a controller from the score (by a jump back to 566, then to 44f). */
static void gm_controller_instruction(uint8_t number)
{
    uint8_t value = (uint8_t)score_signed();
    POLL();
    controller(number, value);
    POLL();
    advance(2);
}

/* The instructions (RSOUND.COL: 0xbe to 0xff; GSOUND.COL: 0xbb to 0xff), one, at SCORE_AT: the
 * original's backward jumps between its cases (its polls) in place. */
static void score_instruction(uint8_t code)
{
    int gm = M->gm;
    switch (code) {
    case 0xff: /* d2a (G 2af): the inner loop, n times (0: ends it) */
        if (!cur_w(0x1c)) {
            uint8_t count = score_next();
            if (!count) {
                advance(2);
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
            } else {
                set_cur_w(CH_INNER_COUNT, (uint16_t)(int8_t)count);
                set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
            }
        } else {
            set_cur_w(CH_INNER_COUNT, (uint16_t)(cur_w(CH_INNER_COUNT) - 1));
            if (cur_w(CH_INNER_COUNT)) {
                POLL();
                set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
            } else {
                advance(2);
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
            }
        }
        break;
    case 0xfe: /* d94 (G 315): the outer loop */
        if (!cur_w(CH_OUTER_COUNT)) {
            uint8_t count = score_next();
            if (!count) {
                advance(2);
                set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
                set_cur_w(CH_OUTER_COUNT, 0);
                break;
            }
            set_cur_w(CH_OUTER_COUNT, (uint16_t)(int8_t)count);
            set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
            POLL();
        } else {
            set_cur_w(CH_OUTER_COUNT, (uint16_t)(cur_w(CH_OUTER_COUNT) - 1));
            if (cur_w(CH_OUTER_COUNT)) {
                if (!gm)
                    POLL();
                set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
            } else {
                advance(2);
                set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
            }
            POLL();
        }
        set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
        break;
    case 0xfd: /* e18 (G 385): from the track's start again */
        if (!cur_w(CH_TRACK)) {
            set_cur_w(CH_AT, cur_w(CH_START));
        } else {
            uint16_t track = cur_w(CH_TRACK);
            set_cur_w(CH_START, track);
            set_cur_w(CH_AT, track);
            set_cur_w(CH_INNER_LOOP, track);
            set_cur_w(CH_OUTER_LOOP, track);
        }
        if (cur_b(CH_ENDING) != 0xff)
            set_dw(M->tempo_count, 0);
        break;
    case 0xfc: { /* e64 (G 3bc): a new track */
        uint16_t to = score_word();
        set_cur_w(CH_START, to);
        set_cur_w(CH_AT, to);
        set_cur_w(CH_INNER_LOOP, to);
        set_cur_w(CH_OUTER_LOOP, to);
        set_cur_w(CH_TRACK, to);
        break;
    }
    case 0xfb: /* e90 (G 3d8): goto */
        AX = score_word();
        POLL();
        set_cur_w(CH_AT, AX);
        break;
    case 0xfa: { /* e9c (G 3e8): gosub */
        uint16_t to = score_word();
        set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 3));
        POLL();
        POLL();
        set_cur_w(CH_AT, to);
        break;
    }
    case 0xf9: /* eb2 (G 3ff): return */
        if (cur_w(CH_RETURN)) {
            set_cur_w(CH_AT, cur_w(CH_RETURN));
            set_cur_w(CH_RETURN, 0);
        } else
            advance(1);
        break;
    case 0xf8: /* ed4 (G 41f): the program */
        set_cur_b(CH_PROGRAM, score_next());
        advance(2);
        program_change();
        break;
    case 0xf7: /* ef4 (G 43a): the release */
        set_cur_b(CH_RELEASE, score_next());
        set_cur_b(CH_FIXED_HOLD, 0);
        advance(2);
        break;
    case 0xf6: /* f18 (G 45a): the hold */
        set_cur_b(CH_FIXED_HOLD, score_next());
        set_cur_b(CH_RELEASE, 0);
        POLL();
        advance(2);
        break;
    case 0xf5: /* f34 (G 471): the pitch bend sliding */
        set_cur_b(CH_BEND_PERIOD, score_next());
        set_cur_b(CH_BEND_STEP, score_next());
        set_cur_b(CH_BEND_LEFT, score_next());
        set_cur_b(CH_BEND_COUNT, 1);
        advance(4);
        break;
    case 0xf4: /* fa0 (G 4ee): the velocity */
        set_cur_b(CH_VELOCITY, score_next());
        POLL();
        advance(2);
        break;
    case 0xf3: /* fb4 (G 502): the volume sliding (GSOUND.COL: not while ending) */
        if (!gm || !cur_b(CH_ENDING)) {
            set_cur_b(CH_VOLUME_PERIOD, score_next());
            set_cur_b(CH_VOLUME_STEP, score_next());
            set_cur_b(CH_VOLUME_COUNT, 1);
        }
        advance(3);
        break;
    case 0xf2: /* fea (G 535): the pitch bend */
        set_cur_b(CH_BEND, score_next());
        advance(2);
        bend_send();
        break;
    case 0xf1: /* f7a (G 4ab): the volume (RSOUND.COL: not while ending; GSOUND.COL: never
                * louder while ending) */
        if (!gm) {
            if (!cur_b(CH_ENDING))
                set_cur_b(CH_VOLUME, score_next());
            advance(2);
            volume_send();
        } else {
            uint16_t value = score_signed();
            if (!cur_b(CH_ENDING) || cur_b(CH_VOLUME) > value)
                set_cur_b(CH_VOLUME, (uint8_t)value);
            advance(2);
            controller(7, cur_b(CH_VOLUME));
        }
        break;
    case 0xf0: /* 100a (G 550): the pan */
        set_cur_b(CH_PAN, score_next());
        if (!gm)
            pan_send();
        else
            controller(0xa, cur_b(CH_PAN));
        POLL();
        advance(2);
        break;
    case 0xef: /* 1022 (G 570): the pan sliding */
        set_cur_b(CH_PAN_PERIOD, score_next());
        set_cur_b(CH_PAN_STEP, score_next());
        set_cur_b(CH_PAN_COUNT, 1);
        POLL();
        advance(3);
        break;
    case 0xee: /* 104e (G 594): the transposition */
        set_cur_b(CH_TRANSPOSE, score_next());
        POLL();
        advance(2);
        break;
    case 0xed: { /* 1062 (G 5a8): a chord: n notes (the channel's notes), its length */
        uint16_t n = score_signed();
        uint16_t first = (uint16_t)((int8_t)cur_b(CH_TRANSPOSE) + (int8_t)db((uint16_t)(score_at() + 1)));
        if (first != db(channel_note(0)))
            notes_off();
        /* (each loop's test after its body, its jump back a poll) */
        for (uint16_t i = 0; i < n; i++) {
            POLL();
            uint8_t note = (uint8_t)(cur_b(CH_TRANSPOSE) + score_next());
            if (!((int8_t)cur_b(CH_RELEASE) < 0 && db(channel_note(i)) == note)) {
                set_db(channel_note(i), note);
                note_on(note);
            }
        }
        for (uint16_t i = n; i < 4; i++) {
            POLL();
            set_db(channel_note(i), 0xff);
        }
        set_cur_b(CH_LEFT, score_next());
        set_cur_b(CH_HOLD, cur_b(CH_FIXED_HOLD) ? cur_b(CH_FIXED_HOLD) : (uint8_t)(cur_b(CH_LEFT) - cur_b(CH_RELEASE)));
        advance((uint16_t)(n + 3));
        set_db(M->chord, 1);
        break;
    }
    case 0xec: { /* 1156 (G 69f): a random entry of a table written into the score */
        uint16_t n = score_signed();
        set_dw(M->score_at, (uint16_t)(score_at() + 1));
        uint16_t quotient, remainder;
        if (!score_divide(random_next() & 0x7fff, n, 0, &quotient, &remainder))
            return;
        uint16_t at = score_at();
        uint8_t value = db((uint16_t)(at + remainder));
        set_db((uint16_t)(at + (int8_t)db((uint16_t)(at + n)) + n + 1), value);
        advance((uint16_t)(n + 3));
        break;
    }
    case 0xeb: { /* 119a (G 6ea): a random number from low to high written into the score */
        uint16_t low = score_signed(), high = score_signed();
        uint16_t range = (uint16_t)(high - low + 1);
        set_dw(M->score_at, (uint16_t)(score_at() + 1));
        uint16_t quotient, remainder;
        if (!score_divide(random_next() & 0x7fff, range, 0, &quotient, &remainder))
            return;
        uint16_t at = score_at();
        set_db((uint16_t)(at + (int8_t)db(at) + 1), (uint8_t)(low + remainder));
        POLL();
        advance(4);
        break;
    }
    case 0xea: { /* 11e4 (G 734): a table's entry (by a variable) written into the score */
        uint16_t a = score_signed(), n = score_signed();
        uint16_t at = (uint16_t)(score_at() + 1);
        set_dw(M->score_at, at);
        uint8_t value = db((uint16_t)(at + variable(a)));
        set_db((uint16_t)(at + (int8_t)db((uint16_t)(at + n)) + n + 1), value);
        POLL();
        advance((uint16_t)(n + 4));
        break;
    }
    case 0xe9: { /* 1228 (G 783): variable = number */
        uint16_t a = score_signed();
        set_variable(a, score_next());
        POLL();
        advance(3);
        break;
    }
    case 0xe8: { /* 1248 (G 7a4): variable = variable */
        uint16_t a = score_signed(), b = score_signed();
        POLL();
        set_variable(a, variable(b));
        POLL();
        advance(3);
        break;
    }
    case 0xe7: { /* 126a (G 7cb): a variable written into the score */
        uint16_t a = score_signed(), n = score_signed();
        set_db((uint16_t)(score_at() + n + 1), variable(a));
        POLL();
        advance(3);
        break;
    }
    case 0xe6: case 0xe5: { /* 1292, 12aa (G 7fb, 812) */
        uint16_t a = score_signed();
        set_variable(a, (uint8_t)(variable(a) + (code == 0xe6 ? 1 : -1)));
        POLL();
        advance(2);
        break;
    }
    case 0xe4: case 0xe2: case 0xda: case 0xd8: case 0xd6: { /* with a number: + - & | ^ */
        uint16_t a = score_signed();
        uint8_t n = (uint8_t)score_signed(), v = variable(a);
        set_variable(a, code == 0xe4 ? (uint8_t)(v + n) : code == 0xe2 ? (uint8_t)(v - n) : code == 0xda ? v & n
                        : code == 0xd8 ? v | n : v ^ n);
        POLL();
        advance(3);
        break;
    }
    case 0xe3: case 0xe1: case 0xd9: case 0xd7: case 0xd5: { /* with a variable */
        uint16_t a = score_signed(), b = score_signed();
        uint8_t n = variable(b), v = variable(a);
        POLL();
        set_variable(a, code == 0xe3 ? (uint8_t)(v + n) : code == 0xe1 ? (uint8_t)(v - n) : code == 0xd9 ? v & n
                        : code == 0xd7 ? v | n : v ^ n);
        POLL();
        advance(3);
        break;
    }
    case 0xe0: case 0xdf: { /* 134e, 1372 (G 8c9, 8f2): times a number, a variable */
        uint16_t a = score_signed(), b = score_signed();
        uint8_t n = code == 0xe0 ? (uint8_t)b : variable(b);
        if (code == 0xdf)
            POLL();
        uint8_t value = (uint8_t)(n * variable(a));
        POLL();
        set_variable(a, value);
        POLL();
        advance(3);
        break;
    }
    case 0xde: case 0xdc: { /* 1394, 13f0 (G 916, 971): divided by a number: the quotient, the
                             * remainder */
        uint16_t a = score_signed(), n = score_signed(), quotient, remainder;
        if (!score_divide(variable(a), n, 0, &quotient, &remainder))
            return;
        if (code == 0xde)
            POLL();
        set_variable(a, (uint8_t)(code == 0xde ? quotient : remainder));
        POLL();
        advance(3);
        break;
    }
    case 0xdd: case 0xdb: { /* 13c0, 1420 (G 943, 9a2): by a variable */
        uint16_t a = score_signed(), b = score_signed(), quotient, remainder;
        if (!score_divide(variable(a), variable(b), 1, &quotient, &remainder))
            return;
        if (gm && code == 0xdd)
            POLL();
        set_variable(a, (uint8_t)(code == 0xdd ? quotient : remainder));
        POLL();
        advance(3);
        break;
    }
    case 0xd4: case 0xd3: case 0xd2: case 0xd1: /* 1522... (G ac4...): number against variable:
                                                 * goto */
    case 0xcc: case 0xcb: case 0xca: case 0xc9: /* 1686... (G c3b...): gosub */
    case 0xd0: case 0xcf: case 0xce: case 0xcd: /* 15ce... (G b8b...): variable against
                                                 * variable: goto */
    case 0xc8: case 0xc7: case 0xc6: case 0xc5: { /* 172a... (G d08...): gosub */
        int with_number = (code >= 0xd1 && code <= 0xd4) || (code >= 0xc9 && code <= 0xcc);
        int gosub = code <= 0xcc;
        int kind = with_number ? (code >= 0xd1 ? 0xd4 - code : 0xcc - code) : (code >= 0xcd ? 0xd0 - code : 0xc8 - code);
        uint16_t a = score_signed(), b = score_signed();
        uint16_t left = variable(a), right = with_number ? b : variable(b);
        /* kind 0: equal, 1: not equal, 2: the variable below, 3: above */
        int taken = kind == 0 ? left == right : kind == 1 ? left != right : kind == 2 ? left < right : left > right;
        int polls;
        if (!gm) {
            /* RSOUND.COL: c6 jumps back to ca's test (16fa); not taken: back to 154a; taken:
             * on to 17ea or 17dd */
            polls = code == 0xc6 ? 1 : 0;
            polls += taken ? 0 : 1;
        } else {
            /* GSOUND.COL: the variable-against-variable tests jump back to the number's; the
             * skip (af8), the goto (aee), the gosub's (c68) are back from the tests but those
             * of the equality (forward) */
            polls = with_number ? 0 : 1;
            if (!taken)
                polls += kind == 0 && !gosub ? 0 : 1;
            else if (gosub)
                polls += kind == 0 ? 1 : 2;
            else
                polls += kind == 0 ? 0 : 1;
        }
        for (int i = 0; i < polls; i++)
            POLL();
        if (!taken) {
            advance(5);
            break;
        }
        if (gosub)
            set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 5));
        AX = score_word();
        POLL();     /* (the jump back to d6f, G 2f1) */
        set_cur_w(CH_AT, AX);
        break;
    }
    case 0xc4: /* 17f4 (G db8): a call of the driver's (RSOUND.COL: not while a track ends) */
        if (!gm && channels_ending()) {
            POLL();
            advance(3);
            break;
        }
        score_call(score_word());
        POLL();
        advance(3);
        break;
    case 0xc3: /* 180a (G dc4): a digitized sound */
        score_digitized(score_signed());
        POLL();
        advance(2);
        break;
    case 0xc2: /* 1820: the reverb (G dd9: controller 0x5b, the reverb's) */
        if (!gm) {
            uint16_t mode = score_signed(), time = score_signed(), level = score_signed();
            mt32_reverb(mode, time, level);
            POLL();
            advance(4);
            break;
        }
        gm_controller_instruction(0x5b);
        break;
    case 0xc1: /* 1854: the beat (G deb: controller 0x5d, the chorus's) */
        if (gm) {
            gm_controller_instruction(0x5d);
            break;
        }
        if (cur_b(CH_ENDING) != 0xff)
            tempo_beat();
        POLL();
        advance(2);
        break;
    case 0xc0: /* 187c: the bar (G dfd: controller 0, the bank) */
        if (gm) {
            gm_controller_instruction(0);
            break;
        }
        if (cur_b(CH_ENDING) != 0xff)
            tempo_bar();
        POLL();
        advance(3);
        break;
    case 0xbf: /* 18da (G e0e: the beat) */
        if (gm) {
            tempo_beat();
            POLL();
            advance(2);
            break;
        }
        if (cur_b(CH_ENDING) != 0xff) {
            set_db(M->tempo_a, (uint8_t)(score_next() - 1));
            set_db(M->count, 0);
        }
        POLL();
        advance(2);
        break;
    case 0xbe: /* 18fe: the tempo's count (G e2b: the bar) */
        if (gm) {
            tempo_bar();
            POLL();
            advance(3);
            break;
        }
        if (cur_b(CH_ENDING) != 0xff) {
            set_dw(M->tempo_count, score_signed());
            set_db(M->count, 0);
            set_db(M->tempo_a, 0);
        }
        POLL();
        advance(2);
        break;
    case 0xbd: /* G e7f */
        set_db(M->tempo_a, (uint8_t)(score_next() - 1));
        advance(2);
        set_db(M->count, 0);
        break;
    case 0xbc: /* G e9e: the tempo's count */
        set_dw(M->tempo_count, score_signed());
        set_db(M->count, 0);
        set_db(M->tempo_a, 0);
        POLL();
        advance(2);
        break;
    case 0xbb: /* G eb9: the pitch bend's range (registered parameter 0) */
        controller(0x65, 0);
        controller(0x64, 0);
        controller(6, (uint8_t)score_signed());
        POLL();
        controller(0x26, 0);
        POLL();
        advance(2);
        break;
    }
}

/* c7a (G 1fd): the current channel's tick: the note counted down (its notes released when its
 * hold ends); at its end the score read on (its instructions) to the next note, chord or rest;
 * then the volume's, the pitch bend's and the pan's slides. MIDI_CHANNEL moved on. */
static void channel_step(void)
{
    int gm = M->gm;
    uint8_t note = 0;
    if (!cur_b(CH_LEFT))
        goto slides;
    if (cur_b(CH_HOLD)) {
        set_cur_b(CH_HOLD, (uint8_t)(cur_b(CH_HOLD) - 1));
        if (!cur_b(CH_HOLD))
            notes_off();
    }
    set_cur_b(CH_LEFT, (uint8_t)(cur_b(CH_LEFT) - 1));
    if (cur_b(CH_LEFT))
        goto slides;
    for (;;) {
        uint16_t at = cur_w(CH_AT);
        set_dw(M->score_at, at);
        uint8_t code = db(at);
        if ((code & 0x80) && (int8_t)code > (int8_t)(gm ? 0xba : 0xbd)) {
            score_instruction(code);
            POLL();     /* (the jump back to the next) */
            if (!db(M->chord))
                continue;
        }
        break;
    }
    if (db(M->chord)) {
        set_db(M->chord, 0);
        goto slides;
    }
    {
        /* d0c (G 249): a note (and its length), or a rest */
        uint16_t at = cur_w(CH_AT);
        set_dw(M->score_at, at);
        note = db(at);
        set_dw(M->score_at, (uint16_t)(at + 1));
        set_cur_b(CH_LEFT, db((uint16_t)(at + 1)));
        set_dw(M->score_at, (uint16_t)(at + 2));
        advance(2);
        if (cur_b(CH_NOTE) != note)
            notes_off();
        if (!note || !cur_b(CH_LEFT)) {
            if (gm)
                notes_off();
            goto slides;
        }
        /* 19ca (G f89) */
        set_cur_b(CH_HOLD, cur_b(CH_FIXED_HOLD) ? cur_b(CH_FIXED_HOLD) : (uint8_t)(cur_b(CH_LEFT) - cur_b(CH_RELEASE)));
        uint8_t played = (uint8_t)(note + cur_b(CH_TRANSPOSE));
        if ((int8_t)cur_b(CH_RELEASE) < 0 && db(channel_note(0)) == played)
            goto slides;
        set_cur_b(CH_NOTE, (uint8_t)(played - cur_b(CH_TRANSPOSE)));
        set_db(channel_note(0), played);
        note_on(played);
    }
slides:
    /* 1a2d (G ff3): the volume's slide (above 0x7f: 0 if it went down, 0x7f up) */
    if (cur_b(CH_VOLUME_STEP)) {
        set_cur_b(CH_VOLUME_COUNT, (uint8_t)(cur_b(CH_VOLUME_COUNT) - 1));
        if (!cur_b(CH_VOLUME_COUNT)) {
            set_cur_b(CH_VOLUME_COUNT, cur_b(CH_VOLUME_PERIOD));
            set_cur_b(CH_VOLUME, (uint8_t)(cur_b(CH_VOLUME) + cur_b(CH_VOLUME_STEP)));
            if (cur_b(CH_VOLUME) > 0x7f) {
                set_cur_b(CH_VOLUME_STEP, 0);
                set_cur_b(CH_VOLUME, cur_b(CH_VOLUME) > 0xaf ? 0 : 0x7f);
            }
            if (gm)
                controller(7, cur_b(CH_VOLUME));
            else
                volume_send();
        }
    }
    /* 1a79 (G 103a): the pitch bend's slide */
    if (cur_b(CH_BEND_STEP)) {
        set_cur_b(CH_BEND_COUNT, (uint8_t)(cur_b(CH_BEND_COUNT) - 1));
        if (!cur_b(CH_BEND_COUNT)) {
            set_cur_b(CH_BEND_COUNT, cur_b(CH_BEND_PERIOD));
            set_cur_b(CH_BEND, (uint8_t)(cur_b(CH_BEND) + cur_b(CH_BEND_STEP)));
            if (!gm && cur_b(CH_BEND) >= 0x7f) {
                set_cur_b(CH_BEND, 0x7f);
                set_cur_b(CH_BEND_STEP, 0);
            }
            bend_send();
        }
        set_cur_b(CH_BEND_LEFT, (uint8_t)(cur_b(CH_BEND_LEFT) - 1));
        if (!cur_b(CH_BEND_LEFT))
            set_cur_b(CH_BEND_STEP, 0);
    }
    /* 1aec (G 1067): the pan's slide (RSOUND.COL: kept within 0 to 0x7f) */
    if (cur_b(CH_PAN_STEP)) {
        set_cur_b(CH_PAN_COUNT, (uint8_t)(cur_b(CH_PAN_COUNT) - 1));
        if (!cur_b(CH_PAN_COUNT)) {
            set_cur_b(CH_PAN_COUNT, cur_b(CH_PAN_PERIOD));
            if (gm) {
                set_cur_b(CH_PAN, (uint8_t)(cur_b(CH_PAN) + cur_b(CH_PAN_STEP)));
                controller(0xa, cur_b(CH_PAN));
            } else {
                uint8_t step = cur_b(CH_PAN_STEP);
                set_cur_b(CH_PAN, (uint8_t)(cur_b(CH_PAN) + step));
                if (step >= 0x80 ? cur_b(CH_PAN) >= 0x80 : cur_b(CH_PAN) >= 0x7f) {
                    set_cur_b(CH_PAN, step >= 0x80 ? 0 : 0x7f);
                    set_cur_b(CH_PAN_STEP, 0);
                }
                pan_send();
            }
        }
    }
    set_db(M->midi_channel, (uint8_t)(db(M->midi_channel) + 1));
}

/* 1b54 (G 1098): the nine channels' step (MIDI channels 1 to 8, then 9). */
static void channels_step(uint16_t di, uint16_t si)
{
    set_db(M->midi_channel, 1);
    for (int n = 1; n <= 9; n++) {
        set_dw(M->current, channel_address(n));
        /* (RSOUND.COL jumps to the ninth's step: its [bp+8] is the caller's SI) */
        frame_word = !M->gm && n == 9 ? si : di;
        if (!M->gm && n == 9)
            POLL();
        channel_step();
    }
}

/* 2ac8 (G 2a2e): the countdown: at its end its procedure run (once). */
static void countdown_step(void)
{
    if (!dw(M->countdown_start))
        return;
    set_dw(M->countdown, (uint16_t)(dw(M->countdown) - 1));
    if (dw(M->countdown))
        return;
    set_dw(M->countdown, dw(M->countdown_start));
    if (!dw(M->callback))
        return;
    uint16_t procedure = dw(M->callback);
    set_dw(M->callback, 0);
    command_handler(procedure);
}

/* f9 (G 119b): the tick: unless held, the channels stepped, the countdown, the fade. */
static void music_tick(void)
{
    random_next();
    if (dw(M->busy))
        return;
    uint32_t ticks = (uint32_t)(cw(M->ticks) | cw((uint16_t)(M->ticks + 2)) << 16) + 1;
    set_cw(M->ticks, (uint16_t)ticks);
    set_cw((uint16_t)(M->ticks + 2), (uint16_t)(ticks >> 16));
    set_dw(M->tick_count, (uint16_t)(dw(M->tick_count) + 1));
    uint16_t es = ES, si = SI, di = DI, bp = BP;
    channels_step(di, si);
    countdown_step();
    fade_tick();
    BP = bp, DI = di, SI = si, ES = es;
}


/* ======== the commands ======== */

/* An effect's digitized sound, played if the digitized part plays: 1 if the handler ends there
 * (AX: its return address). RSOUND.COL's 3317: not if it could not be played (AX: why), the
 * digitized part's result's low byte tested; GSOUND.COL's 30c4: whatever digi_play says. */
static int effect_digitized(const Digitized *sound)
{
    AX = sound->sound;
    if (M->gm ? dw(M->digi_result) != 0 : db(M->digi_result) != 0)
        return 0;
    uint16_t ds = DS;
    DS = c_driver_segment;
    AX = digi_play(sound->sound);
    DS = ds;
    if (!M->gm && AX)
        return 0;
    AX = sound->return_address;
    return 1;
}

static void piece_run(const Program *program)
{
    for (int i = 0; i < 2 && program->sounds[i].sound; i++)
        if (effect_digitized(&program->sounds[i]))
            return;
    switch (program->prelude) {
    case PRE_VARIABLE:
        set_variable(2, 0);
        music_end();
        break;
    case PRE_MUSIC_END:
        music_end();
        break;
    case PRE_ALL_END:
        all_end();
        break;
    case PRE_RESET:
        music_reset();
        break;
    }
    for (int i = 0; i < 9 && program->starts[i].track; i++) {
        const Start *start = &program->starts[i];
        if (start->by_jump)
            POLL();
        switch (start->how) {
        case START_MUSIC: start_music(start->track); break;
        case START_EFFECT: start_effect(start->track); break;
        case START_ANY: start_any(start->track); break;
        default: channel_start(start->how, start->track); break;
        }
    }
}

static const Program *piece_at(uint16_t address)
{
    for (size_t i = 0; i < M->program_count; i++)
        if (M->programs[i].address == address)
            return &M->programs[i];
    return NULL;
}

static void countdown_set(uint16_t ticks)
{
    set_dw(M->callback, 0);
    set_dw(M->countdown, ticks);
    set_dw(M->countdown_start, ticks);
}

/* A command's handler (also the countdown's procedures): its program, or its C. */
static void command_handler(uint16_t address)
{
    for (const Handler *handler = M->handlers; handler->run; handler++)
        if (handler->address == address) {
            handler->run();
            return;
        }
    const Program *program = piece_at(address);
    if (program) {
        piece_run(program);
        return;
    }
    static int told;
    if (!told++)
        fprintf(stderr, "recol: the %s's handler %04x has no C (ignored)\n", c_driver->name, address);
}

/* 9c6 (G 19bc): a command: its handler from a table by its range (0 to 8, 0x20 to 0x3f, 0x40
 * to 0x5d, 0x8020 to 0x8026; the ranges' ends read from the data). AX after: its handler's, the
 * data segment if none. */
static void command(uint16_t code)
{
    AX = c_driver_data_segment();     /* (mov ax, 0x333: relocated) */
    int range = code >= 0x8020 ? 2 : code >= 0x40 ? 3 : code >= 0x20 ? 1 : 0;
    static const uint16_t firsts[4] = {0, 0x20, 0x8020, 0x40};
    if (code > cw(M->bounds[range]))
        return;
    command_handler(cw((uint16_t)(M->tables[range] + 2 * (code - firsts[range]))));
}

/* ---- the handlers in C (the others: Program) ---- */

/* 2aef (G 2a12): 0: the countdown cleared, all silent (by a jump back). */
static void command_reset(void)
{
    AX = 0;
    set_dw(M->countdown, 0);
    set_dw(M->countdown_start, 0);
    set_dw(M->callback, 0);
    POLL();
    music_reset();
}

/* 661 (G 167a): 2: the music's channels cleared; RSOUND.COL: channels 4 to 1's controllers
 * reset (the loop's count: 4); GSOUND.COL: 5 to 0's and 9's. */
static void command_music_clear(void)
{
    music_clear();
    if (M->gm) {
        for (int n = 5; n >= 0; n--) {
            CX = (uint16_t)n;
            controllers_reset((uint8_t)n);
            if (n > 0)
                POLL();
        }
        CX = 9;
        controllers_reset(9);
        return;
    }
    for (int n = 4; n >= 1; n--) {
        CX = (uint16_t)n;
        controllers_reset((uint8_t)n);
        if (n > 1)
            POLL();
    }
}

/* 6b8 (G 166a): 4: the effects' channels cleared, the controllers reset (RSOUND.COL: all's;
 * GSOUND.COL: 6's and 7's), the digitized sounds stopped (RSOUND.COL). */
static void command_effects_clear(void)
{
    effects_clear();
    if (M->gm) {
        CX = 6;
        controllers_reset(6);
        CX = 7;
        controllers_reset(7);
        return;
    }
    controllers_reset_all();
    digitized_stop();
}

/* 2c08 (G 2cac): 0x25: while a countdown runs and music plays, its procedure set (to go on with
 * a piece, by which one plays); else the piece started with a countdown of 0xc0 ticks. */
static void command_25(void)
{
    if (dw(M->countdown)) {
        uint16_t first = M->gm ? 0x3f3e : 0x55ac;
        if (M->gm ? channels_playing() : music_playing()) {
            uint16_t callback;
            if (M->gm) {
                callback = channel_playing_track(first) ? 0x2d05 : 0x2ce3;
            } else {
                uint16_t found = channel_playing_track(first);
                found |= channel_playing_track(0x560f);
                AX = found;
                callback = found ? 0x2c6a : 0x2c48;
            }
            BX = callback;
            set_dw(M->callback, callback);
            return;
        }
    }
    countdown_set(0xc0);
    piece_run(piece_at(M->gm ? 0x2ce3 : 0x2c48));
}

/* 2ec8 (G 2d66): 0x8026: unless its first track plays (its third channel not yet past a point),
 * the piece on eight channels with a countdown of 0x30 ticks. */
static void command_8026(void)
{
    uint16_t first = M->gm ? 0x3f3e : 0x55ac, point = M->gm ? 0x42d6 : 0x58d5;
    if (channel_playing_track(first)) {
        CX = point;
        if (dw((uint16_t)(channel_address(3) + CH_AT)) > point)
            return;
    }
    countdown_set(0x30);
    piece_run(piece_at(M->gm ? 0x2d8b : 0x2eee));
}

/* 2f1f (G 2dbc): 0x34: the same piece's other start, all ended first. */
static void command_34(void)
{
    countdown_set(0x30);
    piece_run(piece_at(M->gm ? 0x2dce : 0x2f31));
}

/* 308e, 30c8, 30fe, 3134: RSOUND.COL's 0x8023, 0x8021, 0x8022, 0x8020: unless the track plays,
 * the piece with a countdown of 0x60 ticks (and no procedure). */
static void piece_with_countdown(uint16_t track, uint16_t program)
{
    if (channel_playing_track(track))
        return;
    countdown_set(0x60);
    piece_run(piece_at(program));
}
static void command_8023(void) { piece_with_countdown(0x7a4e, 0x30ab); }
static void command_8021(void) { piece_with_countdown(0x7ae4, 0x30e2); }
static void command_8022(void) { piece_with_countdown(0x7be0, 0x3118); }
static void command_8020(void) { piece_with_countdown(0x7c7e, 0x314e); }

/* G 2f32: 0x39: unless it plays. */
static void command_39(void)
{
    if (channel_playing_track(0x61f4))
        return;
    piece_run(piece_at(0x2f3a));
}

/* 3236 (G 300e): 0x3c: random notes on four channels (three scores' second byte; GSOUND.COL:
 * the music ended first). */
static void command_random(void)
{
    if (M->gm)
        music_end();
    static const uint16_t roland[4] = {0x8046, 0x804d, 0x8054, 0x8058}, gm[4] = {0x7ae6, 0x7aed, 0x7af4, 0x7af8};
    const uint16_t *tracks = M->gm ? gm : roland;
    static const uint8_t bases[3] = {0xe, 0x1c, 0x2a};
    for (int i = 0; i < 3; i++) {
        uint16_t value = (uint16_t)((random_next() & 7) + bases[i]);
        AX = value;
        BX = tracks[i];
        set_db((uint16_t)(tracks[i] + 1), (uint8_t)value);
        channel_start(i + 1, tracks[i]);
    }
    if (!M->gm)
        POLL();
    channel_start(4, tracks[3]);
}

static void command_all_end(void) { all_end(); }
static void command_music_end(void) { music_end(); }
static void command_effects_end(void) { effects_end(); }
static void command_playing(void) { channels_playing(); }

/* RSOUND.COL: the tables of its commands' plain handlers (tools: their disassembly). */
static const Program roland_programs[] = {
    {0x2ba2, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x0924, 0}, {START_MUSIC, 0x09b8, 0}, {START_MUSIC, 0x0b83, 0}, {START_MUSIC, 0x0b8c, 0}, {START_MUSIC, 0x0ba6, 0}, {START_MUSIC, 0x0bc0, 0}}}, /* 0x20 */
    {0x2bca, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x0c58, 0}, {START_MUSIC, 0x0c64, 0}, {START_MUSIC, 0x0ecd, 0}, {START_MUSIC, 0x0ef1, 0}, {START_MUSIC, 0x104b, 0}}}, /* 0x24 */
    {0x2bec, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x10d6, 0}, {START_MUSIC, 0x11ed, 0}, {START_MUSIC, 0x127b, 0}, {START_MUSIC, 0x12cd, 0}}}, /* 0x32 */
    {0x2caa, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x1c64, 0}, {START_MUSIC, 0x1c98, 0}, {START_MUSIC, 0x1d76, 0}, {START_MUSIC, 0x1e68, 0}, {START_MUSIC, 0x1f07, 0}, {START_MUSIC, 0x1f9f, 0}}}, /* 0x26 */
    {0x2cd2, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x24bb, 0}, {START_MUSIC, 0x24b2, 0}, {START_MUSIC, 0x264b, 0}, {START_MUSIC, 0x2644, 0}}}, /* 0x27 */
    {0x2cee, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x2792, 0}, {START_MUSIC, 0x2821, 0}, {START_MUSIC, 0x2826, 0}, {START_MUSIC, 0x2828, 0}}}, /* 0x33 */
    {0x2d0a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x2844, 0}, {START_MUSIC, 0x2965, 0}, {START_MUSIC, 0x29e6, 0}, {START_MUSIC, 0x2a98, 0}}}, /* 0x21 */
    {0x2d36, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x2cac, 0}, {START_MUSIC, 0x2e36, 0}, {START_MUSIC, 0x2e3f, 0}, {START_MUSIC, 0x2f68, 0}}}, /* 0x22 */
    {0x2d52, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x307e, 0}, {START_MUSIC, 0x3120, 0}, {START_MUSIC, 0x3186, 0}, {START_MUSIC, 0x3191, 0}, {START_MUSIC, 0x326b, 0}, {START_MUSIC, 0x336b, 0}}}, /* 0x23 */
    {0x2d7a, PRE_VARIABLE, {{0}}, {{START_MUSIC, 0x33ee, 0}, {START_MUSIC, 0x34ec, 0}, {START_MUSIC, 0x34f5, 0}, {START_MUSIC, 0x369d, 0}}}, /* 0x2e */
    {0x2d9c, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x36a6, 0}, {START_MUSIC, 0x3790, 0}, {START_MUSIC, 0x3799, 0}, {START_MUSIC, 0x3862, 0}}}, /* 0x2f */
    {0x2db8, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x38f0, 0}, {START_MUSIC, 0x3901, 0}, {START_MUSIC, 0x392d, 0}, {START_MUSIC, 0x3936, 0}, {START_MUSIC, 0x3951, 0}, {START_MUSIC, 0x3958, 0}}}, /* 0x30 */
    {0x2de0, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x3bfa, 0}, {START_MUSIC, 0x3c67, 0}, {START_MUSIC, 0x3c70, 0}, {START_MUSIC, 0x3c74, 0}}}, /* 0x31 */
    {0x2dfc, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x3e04, 0}, {START_MUSIC, 0x3ea1, 0}, {START_MUSIC, 0x3eaa, 0}, {START_MUSIC, 0x4048, 0}, {START_MUSIC, 0x405a, 0}, {START_MUSIC, 0x404f, 0}}}, /* 0x3d */
    {0x2e24, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x4104, 0}, {START_MUSIC, 0x41d1, 0}, {START_MUSIC, 0x41dc, 0}, {START_MUSIC, 0x41e0, 0}}}, /* 0x29 */
    {0x2e40, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x4340, 0}, {START_MUSIC, 0x4362, 0}, {START_MUSIC, 0x436d, 0}, {START_MUSIC, 0x4387, 0}, {START_MUSIC, 0x4383, 0}, {START_MUSIC, 0x4486, 0}}}, /* 0x2a */
    {0x2e68, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x4be2, 0}, {START_MUSIC, 0x4c49, 0}, {START_MUSIC, 0x4c52, 0}, {START_MUSIC, 0x4c56, 0}, {START_MUSIC, 0x4d91, 0}}}, /* 0x2b */
    {0x2e8a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5060, 0}, {START_MUSIC, 0x5100, 0}, {START_MUSIC, 0x5109, 0}, {START_MUSIC, 0x5195, 0}, {START_MUSIC, 0x5199, 0}, {START_MUSIC, 0x520f, 0}}}, /* 0x2c */
    {0x2eb2, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5336, 0}, {START_MUSIC, 0x53eb, 0}, {START_MUSIC, 0x54e1, 0}}}, /* 0x2d */
    {0x2f66, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5ca6, 0}, {START_MUSIC, 0x5dfb, 0}, {START_MUSIC, 0x5f96, 0}, {START_MUSIC, 0x601f, 0}, {START_MUSIC, 0x60b5, 0}, {START_MUSIC, 0x6198, 0}}}, /* 0x37 */
    {0x2f8e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x64ce, 0}, {START_MUSIC, 0x65ff, 0}, {START_MUSIC, 0x6700, 0}, {START_MUSIC, 0x6938, 0}, {START_MUSIC, 0x69b4, 0}, {START_MUSIC, 0x6a32, 0}}}, /* 0x38 */
    {0x2fb6, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x6c04, 0}, {START_MUSIC, 0x6e5b, 0}, {START_MUSIC, 0x6f24, 0}}}, /* 0x39 */
    {0x2fcc, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x723c, 0}, {START_MUSIC, 0x7334, 0}, {START_MUSIC, 0x7447, 0}}}, /* 0x3b */
    {0x2fe2, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x74c0, 0}, {START_MUSIC, 0x74e7, 0}, {START_MUSIC, 0x7509, 0}, {START_MUSIC, 0x7555, 0}, {START_MUSIC, 0x7589, 0}}}, /* 0x3a */
    {0x3004, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7666, 0}, {START_MUSIC, 0x768b, 0}, {START_MUSIC, 0x76ef, 0}, {START_MUSIC, 0x771b, 0}}}, /* 0x35 */
    {0x3020, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x777c, 0}, {START_MUSIC, 0x779f, 0}}}, /* 0x8025 */
    {0x3030, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x77ea, 0}}}, /* 0x3f */
    {0x303a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7836, 0}, {START_MUSIC, 0x785d, 0}}}, /* 0x8024 */
    {0x304a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7874, 0}, {START_MUSIC, 0x7922, 0}, {START_MUSIC, 0x7943, 0}, {START_MUSIC, 0x7954, 0}, {9, 0x7969, 0}}}, /* 0x36 */
    {0x306c, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x79ba, 0}, {START_MUSIC, 0x79dc, 0}, {START_MUSIC, 0x79f6, 0}, {START_MUSIC, 0x7a0c, 0}, {START_MUSIC, 0x7a31, 0}}}, /* 0x3e */
    {0x317e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7d1e, 0}, {START_MUSIC, 0x7ec3, 0}, {START_MUSIC, 0x7ed5, 0}, {START_MUSIC, 0x7eca, 0}}}, /* 0x28 */
    {0x319a, PRE_NONE, {{0}}, {{START_EFFECT, 0x7f82, 1}}}, /* 0x46 */
    {0x31a0, PRE_NONE, {{0}}, {{START_EFFECT, 0x7f8c, 1}}}, /* 0x47 */
    {0x31a6, PRE_NONE, {{0x1d, 0x31ac}}, {{START_EFFECT, 0x7f96, 1}}}, /* 0x48 */
    {0x31b2, PRE_NONE, {{0x22, 0x31b8}}, {{START_EFFECT, 0x7fa4, 1}}}, /* 0x49 */
    {0x31be, PRE_NONE, {{0x1c, 0x31c4}}, {{START_EFFECT, 0x7fb2, 1}}}, /* 0x4a */
    {0x31ca, PRE_NONE, {{0x21, 0x31d0}}, {{START_EFFECT, 0x7fc0, 1}}}, /* 0x4b */
    {0x31d6, PRE_NONE, {{0x1f, 0x31dc}}, {{START_EFFECT, 0x7fd2, 0}, {9, 0x7fdc, 1}}}, /* 0x40 */
    {0x31e8, PRE_NONE, {{0x20, 0x31ee}}, {{START_EFFECT, 0x7fe4, 0}, {9, 0x7ff0, 1}}}, /* 0x41 */
    {0x31fa, PRE_NONE, {{0x1e, 0x3200}}, {{START_EFFECT, 0x7ffa, 1}}}, /* 0x42 */
    {0x3206, PRE_NONE, {{0x1b, 0x320c}}, {{START_EFFECT, 0x8008, 0}, {9, 0x8016, 1}}}, /* 0x43 */
    {0x3218, PRE_NONE, {{0x12, 0x321e}}, {{START_EFFECT, 0x8030, 0}, {START_EFFECT, 0x803c, 1}}}, /* 0x44 */
    {0x322a, PRE_NONE, {{0x11, 0x3230}}, {{START_EFFECT, 0x8022, 1}}}, /* 0x45 */
    {0x3278, PRE_NONE, {{0xe, 0x327e}}, {{START_EFFECT, 0x807f, 0}, {START_EFFECT, 0x8104, 1}}}, /* 0x4c */
    {0x3280, PRE_NONE, {{0x6, 0x3286}}, {{0}}}, /* 0x4e */
    {0x3287, PRE_NONE, {{0x16, 0x328d}}, {{START_EFFECT, 0x80ec, 1}}}, /* 0x5b */
    {0x3293, PRE_NONE, {{0x8, 0x3299}}, {{START_EFFECT, 0x807f, 1}}}, /* 0x5c */
    {0x329b, PRE_NONE, {{0xb, 0x32a1}}, {{START_EFFECT, 0x8104, 1}}}, /* 0x4f */
    {0x32a3, PRE_NONE, {{0x7, 0x32a9}}, {{START_EFFECT, 0x807f, 1}}}, /* 0x50 */
    {0x32af, PRE_NONE, {{0x5, 0x32b5}}, {{START_EFFECT, 0x807f, 0}, {START_EFFECT, 0x8104, 1}}}, /* 0x51 */
    {0x32c1, PRE_NONE, {{0xc, 0x32c7}}, {{0}}}, /* 0x52 */
    {0x32c8, PRE_NONE, {{0x13, 0x32ce}}, {{0}}}, /* 0x53 */
    {0x32cf, PRE_NONE, {{0xd, 0x32d5}}, {{0}}}, /* 0x54 */
    {0x32d6, PRE_NONE, {{0x14, 0x32dc}}, {{START_EFFECT, 0x80c3, 1}}}, /* 0x55 */
    {0x32e2, PRE_NONE, {{0x9, 0x32e8}}, {{0}}}, /* 0x56 */
    {0x32e9, PRE_NONE, {{0x10, 0x32ef}}, {{0}}}, /* 0x57 */
    {0x32f0, PRE_NONE, {{0x15, 0x32f6}}, {{0}}}, /* 0x58 */
    {0x32f7, PRE_NONE, {{0}}, {{START_EFFECT, 0x80a1, 1}}}, /* 0x59 */
    {0x32fd, PRE_NONE, {{0xf, 0x3303}}, {{0}}}, /* 0x5a */
    {0x3304, PRE_NONE, {{0xa, 0x330a}}, {{0}}}, /* 0x4d */
    {0x330b, PRE_NONE, {{0}}, {{START_EFFECT, 0x80af, 0}, {START_EFFECT, 0x80b9, 1}}}, /* 0x5d */
    /* the countdown's procedures, the hand-written handlers' parts */
    {0x2c48, PRE_ALL_END, {{0}}, {{START_MUSIC, 0x12ea, 0}, {START_MUSIC, 0x1576, 0}, {START_MUSIC, 0x17a9, 0}, {START_MUSIC, 0x18dc, 0}, {START_MUSIC, 0x1a34, 0}}},
    {0x2c6a, PRE_ALL_END, {{0}}, {{1, 0x134b, 0}, {2, 0x15f2, 0}, {3, 0x17ac, 0}, {4, 0x18df, 0}, {5, 0x1a37, 0}}},
    {0x2eee, PRE_NONE, {{0}}, {{1, 0x560f, 0}, {2, 0x5712, 0}, {3, 0x58d5, 0}, {4, 0x597a, 0}, {5, 0x59fa, 0}, {6, 0x5a9a, 0}, {7, 0x5b3b, 0}, {8, 0x5bef, 0}}},
    {0x2f31, PRE_ALL_END, {{0}}, {{1, 0x55ac, 0}, {2, 0x56f0, 0}, {3, 0x589d, 0}, {4, 0x593d, 0}, {5, 0x59ee, 0}, {6, 0x5a6b, 0}, {7, 0x5b0c, 0}, {8, 0x5bd3, 0}}},
    {0x30ab, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7a4e, 0}, {START_MUSIC, 0x7a7b, 0}, {START_MUSIC, 0x7a9b, 0}, {START_MUSIC, 0x7abd, 0}}},
    {0x30e2, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7ae4, 0}, {START_MUSIC, 0x7b35, 0}, {START_MUSIC, 0x7b61, 0}, {START_MUSIC, 0x7b9d, 0}}},
    {0x3118, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7be0, 0}, {START_MUSIC, 0x7c19, 0}, {START_MUSIC, 0x7c39, 0}, {START_MUSIC, 0x7c59, 0}}},
    {0x314e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7c7e, 0}, {START_MUSIC, 0x7cad, 0}, {START_MUSIC, 0x7cd1, 0}, {START_MUSIC, 0x7cf3, 0}}},
};

static const Handler roland_handlers[] = {
    {0x2aef, command_reset}, {0x08a8, command_all_end}, {0x0661, command_music_clear}, {0x0864, command_music_end},
    {0x06b8, command_effects_clear}, {0x08ab, command_effects_end}, {0x039d, music_pause}, {0x03f9, music_resume},
    {0x0451, command_playing}, {0x2c08, command_25}, {0x2ec8, command_8026}, {0x2f1f, command_34},
    {0x308e, command_8023}, {0x30c8, command_8021}, {0x30fe, command_8022}, {0x3134, command_8020},
    {0x3236, command_random}, {0, NULL},
};

static const Program gm_programs[] = {
    {0x2b16, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x0100, 0}, {START_MUSIC, 0x0175, 0}, {START_MUSIC, 0x0180, 0}, {START_MUSIC, 0x018f, 0}, {9, 0x019e, 0}}}, /* 0x31 */
    {0x2b38, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x03ee, 0}, {START_MUSIC, 0x0401, 0}, {START_MUSIC, 0x042f, 0}, {START_MUSIC, 0x043a, 0}, {9, 0x0459, 0}}}, /* 0x30 */
    {0x2b5a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x07cc, 0}, {START_MUSIC, 0x08b3, 0}, {START_MUSIC, 0x08be, 0}, {START_MUSIC, 0x08cd, 0}, {9, 0x08dc, 0}}}, /* 0x2f */
    {0x2b7c, PRE_VARIABLE, {{0}}, {{START_MUSIC, 0x0b14, 0}, {START_MUSIC, 0x0bfd, 0}, {START_MUSIC, 0x0c08, 0}, {START_MUSIC, 0x0c17, 0}, {9, 0x0c26, 0}}}, /* 0x2e */
    {0x2ba4, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x0f44, 0}, {START_MUSIC, 0x10c5, 0}, {START_MUSIC, 0x10d0, 0}, {START_MUSIC, 0x10df, 0}, {START_MUSIC, 0x12c4, 0}, {9, 0x10ee, 0}}}, /* 0x2a 0x2d */
    {0x2bcc, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x12e4, 0}, {START_MUSIC, 0x1384, 0}, {START_MUSIC, 0x138f, 0}, {START_MUSIC, 0x1421, 0}, {START_MUSIC, 0x14e7, 0}, {9, 0x142e, 0}}}, /* 0x2c */
    {0x2bf4, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x1638, 0}, {START_MUSIC, 0x169e, 0}, {START_MUSIC, 0x16a9, 0}, {START_MUSIC, 0x16b8, 0}, {START_MUSIC, 0x1848, 0}, {9, 0x16c7, 0}}}, /* 0x28 0x2b */
    {0x2c1c, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x1b8a, 0}, {START_MUSIC, 0x1c3e, 0}, {START_MUSIC, 0x1c49, 0}, {START_MUSIC, 0x1c58, 0}, {9, 0x1c67, 0}}}, /* 0x29 */
    {0x2c3e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x1edc, 0}, {START_MUSIC, 0x1f70, 0}, {START_MUSIC, 0x1f7b, 0}, {START_MUSIC, 0x1f8a, 0}, {START_MUSIC, 0x2274, 0}, {9, 0x1f99, 0}}}, /* 0x3d */
    {0x2c84, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x2310, 0}, {START_MUSIC, 0x234c, 0}, {START_MUSIC, 0x242a, 0}, {START_MUSIC, 0x2a47, 0}, {START_MUSIC, 0x2ae8, 0}, {START_MUSIC, 0x2b82, 0}}}, /* 0x26 */
    {0x2d28, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x3860, 0}, {START_MUSIC, 0x380c, 0}, {START_MUSIC, 0x3b66, 0}, {START_MUSIC, 0x3b5d, 0}}}, /* 0x27 */
    {0x2d44, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x3c64, 0}, {START_MUSIC, 0x3cfc, 0}, {START_MUSIC, 0x3e89, 0}, {START_MUSIC, 0x3ea7, 0}, {START_MUSIC, 0x3ec5, 0}}}, /* 0x20 */
    {0x2e12, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x46d8, 0}, {START_MUSIC, 0x4864, 0}, {START_MUSIC, 0x4871, 0}, {START_MUSIC, 0x499c, 0}}}, /* 0x22 */
    {0x2e2e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x4aa1, 0}, {START_MUSIC, 0x4a98, 0}, {START_MUSIC, 0x4b8d, 0}, {START_MUSIC, 0x4c1d, 0}, {START_MUSIC, 0x4c73, 0}}}, /* 0x32 */
    {0x2e50, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x4c90, 0}, {START_MUSIC, 0x4c9e, 0}, {START_MUSIC, 0x4f11, 0}, {START_MUSIC, 0x4f81, 0}, {START_MUSIC, 0x50ce, 0}}}, /* 0x24 */
    {0x2e72, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x512e, 0}, {START_MUSIC, 0x532d, 0}, {START_MUSIC, 0x53b1, 0}, {START_MUSIC, 0x5467, 0}}}, /* 0x21 */
    {0x2e8e, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5612, 0}, {START_MUSIC, 0x56b6, 0}, {START_MUSIC, 0x571e, 0}, {START_MUSIC, 0x572b, 0}, {START_MUSIC, 0x5807, 0}, {START_MUSIC, 0x5909, 0}}}, /* 0x23 */
    {0x2eb6, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x59a9, 0}, {START_MUSIC, 0x599e, 0}, {START_MUSIC, 0x5a68, 0}, {START_MUSIC, 0x5b1c, 0}, {START_MUSIC, 0x5c3c, 0}}}, /* 0x35 */
    {0x2ed8, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5cf5, 0}, {START_MUSIC, 0x5cec, 0}, {START_MUSIC, 0x5d85, 0}, {START_MUSIC, 0x5d8c, 0}, {START_MUSIC, 0x5d90, 0}}}, /* 0x33 */
    {0x2efa, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5dae, 0}, {START_MUSIC, 0x5dd9, 0}, {START_MUSIC, 0x5dff, 0}, {START_MUSIC, 0x5e4f, 0}, {START_MUSIC, 0x5e87, 0}}}, /* 0x3a */
    {0x2f1c, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x5f64, 0}, {START_MUSIC, 0x6060, 0}, {START_MUSIC, 0x6179, 0}}}, /* 0x3b */
    {0x2f50, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x6838, 0}, {START_MUSIC, 0x6994, 0}, {START_MUSIC, 0x6b34, 0}, {START_MUSIC, 0x6bc2, 0}, {START_MUSIC, 0x6c5d, 0}, {START_MUSIC, 0x6d45, 0}}}, /* 0x37 */
    {0x2f78, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x707c, 0}, {START_MUSIC, 0x719e, 0}, {START_MUSIC, 0x729a, 0}, {START_MUSIC, 0x74d1, 0}, {START_MUSIC, 0x755f, 0}, {START_MUSIC, 0x75ef, 0}}}, /* 0x38 */
    {0x2fa0, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x77f6, 0}, {START_MUSIC, 0x781f, 0}}}, /* 0x8024 */
    {0x2fb0, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7836, 0}}}, /* 0x3f */
    {0x2fba, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7886, 0}, {START_MUSIC, 0x7937, 0}, {START_MUSIC, 0x7958, 0}, {START_MUSIC, 0x796b, 0}, {9, 0x797e, 0}}}, /* 0x36 */
    {0x2fdc, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x79d6, 0}, {START_MUSIC, 0x79fb, 0}}}, /* 0x8025 */
    {0x2fec, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7a48, 0}, {START_MUSIC, 0x7a6e, 0}, {START_MUSIC, 0x7a88, 0}, {START_MUSIC, 0x7aa0, 0}, {START_MUSIC, 0x7ac7, 0}}}, /* 0x3e */
    {0x3054, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7b24, 0}, {START_MUSIC, 0x7b77, 0}, {START_MUSIC, 0x7ba5, 0}, {START_MUSIC, 0x7be3, 0}}}, /* 0x8021 */
    {0x3070, PRE_MUSIC_END, {{0}}, {{START_ANY, 0x7c2a, 0}, {START_ANY, 0x7c69, 0}, {START_ANY, 0x7c8d, 0}, {START_ANY, 0x7cb1, 0}}}, /* 0x8022 */
    {0x308c, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7cda, 0}, {START_MUSIC, 0x7d0d, 0}, {START_MUSIC, 0x7d31, 0}, {START_MUSIC, 0x7d57, 0}}}, /* 0x8023 */
    {0x30a8, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x7d82, 0}, {START_MUSIC, 0x7db5, 0}, {START_MUSIC, 0x7ddd, 0}, {START_MUSIC, 0x7e03, 0}}}, /* 0x8020 */
    {0x30d4, PRE_NONE, {{0xb, 0x30da}, {0x20, 0x30e0}}, {{START_EFFECT, 0x7ef0, 1}}}, /* 0x4f */
    {0x30da, PRE_NONE, {{0x20, 0x30e0}}, {{START_EFFECT, 0x7ef0, 1}}}, /* 0x41 */
    {0x30e6, PRE_NONE, {{0x16, 0x30ec}, {0x1f, 0x30f2}}, {{START_EFFECT, 0x7ed4, 1}}}, /* 0x5b */
    {0x30ec, PRE_NONE, {{0x1f, 0x30f2}}, {{START_EFFECT, 0x7ed4, 1}}}, /* 0x40 */
    {0x30f8, PRE_NONE, {{0x1b, 0x30fe}}, {{START_EFFECT, 0x7f0c, 0}, {START_EFFECT, 0x7f1a, 1}}}, /* 0x43 */
    {0x310a, PRE_NONE, {{0x1d, 0x3110}}, {{7, 0x7f24, 0}, {8, 0x7f30, 1}}}, /* 0x48 */
    {0x3110, PRE_NONE, {{0}}, {{7, 0x7f24, 0}, {8, 0x7f30, 1}}}, /* 0x59 */
    {0x311c, PRE_NONE, {{0x9, 0x3122}}, {{START_EFFECT, 0x7f3c, 0}, {START_EFFECT, 0x7f4f, 1}}}, /* 0x56 */
    {0x312e, PRE_NONE, {{0x12, 0x3134}}, {{START_EFFECT, 0x7f62, 0}, {START_EFFECT, 0x7f80, 1}}}, /* 0x44 */
    {0x3140, PRE_NONE, {{0x11, 0x3146}}, {{START_EFFECT, 0x7e94, 1}}}, /* 0x45 */
    {0x314c, PRE_NONE, {{0}}, {{START_EFFECT, 0x7eaa, 1}}}, /* 0x46 */
    {0x3152, PRE_NONE, {{0}}, {{START_EFFECT, 0x7eb6, 1}}}, /* 0x47 */
    {0x3158, PRE_NONE, {{0x10, 0x315e}}, {{START_EFFECT, 0x7e32, 0}, {START_EFFECT, 0x7f3c, 1}}}, /* 0x57 */
    {0x316a, PRE_NONE, {{0x14, 0x3170}}, {{START_EFFECT, 0x7e54, 0}, {START_EFFECT, 0x7e7a, 1}}}, /* 0x55 */
    {0x317c, PRE_NONE, {{0x1c, 0x3182}}, {{START_EFFECT, 0x7fac, 0}, {START_EFFECT, 0x7fca, 1}}}, /* 0x4a */
    {0x318e, PRE_NONE, {{0x22, 0x3194}}, {{7, 0x7fea, 0}, {8, 0x7ffa, 1}}}, /* 0x49 */
    {0x31a0, PRE_NONE, {{0x1e, 0x31a6}}, {{START_EFFECT, 0x7ec2, 1}}}, /* 0x42 */
    {0x31ac, PRE_NONE, {{0x21, 0x31b2}}, {{START_EFFECT, 0x803c, 0}, {START_EFFECT, 0x805e, 0}}}, /* 0x4b */
    {0x31bf, PRE_NONE, {{0x5, 0x31c5}, {0xe, 0x31cb}}, {{START_EFFECT, 0x800a, 0}, {START_EFFECT, 0x7ed4, 0}}}, /* 0x51 */
    {0x31c5, PRE_NONE, {{0xe, 0x31cb}}, {{START_EFFECT, 0x800a, 0}, {START_EFFECT, 0x7ed4, 0}}}, /* 0x4c */
    {0x31d8, PRE_NONE, {{0x7, 0x31de}, {0x8, 0x31e4}}, {{START_EFFECT, 0x800a, 0}}}, /* 0x50 */
    {0x31de, PRE_NONE, {{0x8, 0x31e4}}, {{START_EFFECT, 0x800a, 0}}}, /* 0x5c */
    {0x31eb, PRE_NONE, {{0x15, 0x31f1}}, {{0}}}, /* 0x58 */
    {0x31f2, PRE_NONE, {{0x6, 0x31f8}}, {{0}}}, /* 0x4e */
    {0x31f9, PRE_NONE, {{0xd, 0x31ff}}, {{0}}}, /* 0x54 */
    {0x3200, PRE_NONE, {{0xa, 0x3206}}, {{0}}}, /* 0x4d */
    {0x3207, PRE_NONE, {{0xc, 0x320d}}, {{0}}}, /* 0x52 */
    {0x320e, PRE_NONE, {{0x13, 0x3214}}, {{0}}}, /* 0x53 */
    {0x3215, PRE_NONE, {{0xf, 0x321b}}, {{0}}}, /* 0x5a */
    /* the countdown's procedures, the hand-written handlers' parts */
    {0x2ce3, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x2e5e, 0}, {START_MUSIC, 0x30ec, 0}, {START_MUSIC, 0x3432, 0}, {START_MUSIC, 0x354c, 0}, {START_MUSIC, 0x36a6, 0}}},
    {0x2d05, PRE_RESET, {{0}}, {{START_MUSIC, 0x2ec1, 0}, {START_MUSIC, 0x3169, 0}, {START_MUSIC, 0x3435, 0}, {START_MUSIC, 0x354f, 0}, {START_MUSIC, 0x36a9, 0}}},
    {0x2d8b, PRE_NONE, {{0}}, {{1, 0x3fa3, 0}, {2, 0x4126, 0}, {3, 0x42d6, 0}, {4, 0x43a5, 0}, {5, 0x4425, 0}, {6, 0x44c5, 0}, {7, 0x4566, 0}, {8, 0x461f, 0}}},
    {0x2dce, PRE_ALL_END, {{0}}, {{1, 0x3f3e, 0}, {2, 0x4104, 0}, {3, 0x4271, 0}, {4, 0x433e, 0}, {5, 0x4419, 0}, {6, 0x4496, 0}, {7, 0x4537, 0}, {8, 0x4603, 0}}},
    {0x2f3a, PRE_MUSIC_END, {{0}}, {{START_MUSIC, 0x61f4, 0}, {START_MUSIC, 0x6451, 0}, {START_MUSIC, 0x651c, 0}}},
};

static const Handler gm_handlers[] = {
    {0x2a12, command_reset}, {0x190f, command_all_end}, {0x167a, command_music_clear}, {0x18cf, command_music_end},
    {0x166a, command_effects_clear}, {0x1912, command_effects_end}, {0x13a7, music_pause}, {0x1403, music_resume},
    {0x145b, command_playing}, {0x2cac, command_25}, {0x2d66, command_8026}, {0x2dbc, command_34},
    {0x2f32, command_39}, {0x300e, command_random}, {0, NULL},
};


/* ======== the entries ======== */

/* 969 (G 1958): init (the MPU-401's port, ...; GSOUND.COL: its interrupt at argument 2; the
 * digitized card's id, port, interrupt and DMA channel at arguments 4 to 7): 0, or 0x52 (no
 * MPU-401). */
static void entry_init(void)
{
    use_layout();
    uint16_t ds = DS, di = DI, si = SI;
    DS = c_driver_data_segment();
    uint16_t port = arg_far(0);
    set_dw(M->data_port, port);
    set_dw(M->status_port, (uint16_t)(port + 1));
    uint16_t digi_card = arg_far(4);
    if (digi_card >= 0x11 && digi_card <= 0x2f) {
        set_cw(c_driver->digitized.digi_card_copy, digi_card);
        set_dw(M->digi_result, digi_initialize(arg_far(3), digi_card, arg_far(5), arg_far(6)));
    }
    if (M->gm)
        set_dw(G_MUSIC_IRQ, arg_far(2));
    set_dw(M->init_word, M->init_value);
    channels_clear();
    if (!mpu_reset()) {
        mpu_lock();
        mpu_command(0x3f);
        if (M->gm)
            music_reset();
        else
            mt32_setup();
        AX = 0;
    }
    SI = si, DI = di, DS = ds;
    RET_FAR(0);
}

static void entry_command(void)
{
    use_layout();
    uint16_t ds = DS, si = SI, di = DI;
    DS = c_driver_data_segment();
    command(arg_far(0));
    DI = di, SI = si, DS = ds;
    RET_FAR(0);
}

/* a3d (G 1a33): shutdown: silent (RSOUND.COL: the MT-32's patches set back; GSOUND.COL: the
 * channels waited for), a pause, the MPU-401 left and reset, DOS's time set, the digitized part
 * ended. */
static void entry_shutdown(void)
{
    use_layout();
    uint16_t di = DI, si = SI, ds = DS;
    DS = c_driver_data_segment();
    music_reset();
    if (M->gm) {
        while ((uint8_t)channels_playing())
            POLL();
    } else
        mt32_reset_patches();
    for (int i = 5; i > 0; i--) {
        CX = (uint16_t)i;
        mpu_delay();
        if (i > 1)
            POLL();
    }
    mpu_unlock();
    mpu_reset();
    c_driver_time_from_clock();  /* a6e (G 1a68) */
    {
        uint16_t data = DS;
        DS = c_driver_segment;
        digi_shutdown();
        DS = data;
    }
    AX = dw(M->tick_result);
    set_dw(M->tick_result, 0);
    DS = ds, SI = si, DI = di;
    RET_FAR(0);
}

static void entry_tick(void)
{
    use_layout();
    uint16_t ds = DS;
    DS = c_driver_data_segment();
    music_tick();
    AX = dw(M->tick_result);
    set_dw(M->tick_result, 0);
    DS = ds;
    RET_FAR(0);
}

/* ab1 (G 1aab): service: the ticks (DX:AX). */
static void entry_service(void)
{
    use_layout();
    DX = cw((uint16_t)(M->ticks + 2));
    AX = cw(M->ticks);
    RET_FAR(0);
}

static const SoundCEntry roland_entries[] = {
    {0x0969, "roland_driver_init", entry_init},
    {0x09c6, "roland_driver_command", entry_command},
    {0x0a3d, "roland_driver_shutdown", entry_shutdown},
    {0x0a9d, "roland_driver_tick", entry_tick},
    {0x0ab1, "roland_driver_service", entry_service},
};

static const SoundCEntry gm_entries[] = {
    {0x1958, "gm_driver_init", entry_init},
    {0x19bc, "gm_driver_command", entry_command},
    {0x1a33, "gm_driver_shutdown", entry_shutdown},
    {0x1a97, "gm_driver_tick", entry_tick},
    {0x1aab, "gm_driver_service", entry_service},
};

static const SoundCEntry gm_more_entries[] = {
    {G_MPU_HANDLER, "gm_driver_mpu_irq", entry_mpu_irq},
    {0, NULL, NULL},
};

static const MidiLayout roland_layout = {
    .gm = 0,
    .digi_result = 0x50, .checksum = 0x55, .init_word = 0x56, .init_value = 0x4c90, .tick_result = 0x58,
    .random = 0x5c, .data_port = 0x5f, .status_port = 0x61, .sysex_header = 0x65, .tick_count = 0x75,
    .tempo_count = 0x78, .tempo_a = 0x7a, .tempo_b = 0x7b, .tempo_c = 0x7c, .busy = 0x7e, .running = 0x80,
    .status = 0x81, .chord = 0x82, .beat = 0x8120, .bar = 0x8121, .count = 0x8122, .variables = 0x8124,
    .score_at = 0x8144, .channels = 0x8146, .midi_channel = 0x82ae, .notes = 0x82b0, .current = 0x82f0,
    .countdown = 0x916, .countdown_start = 0x918, .callback = 0x91a, .end_score = 0x7f80,
    .swap_notes = 0x2c8c, .swap_at = {0x2160, 0x218b, 0x2164, 0x218f}, .switch_tempo = 0x2d26, .switch_at = 0x2e31,
    .frame_table_call = 0x3172, .frame_table = 0x316a, .frame_fade_call = 0x07aa, .frame_value_call = 0,
    .locked = 0x86, .ticks = 0x88, .fade_count = 0x7a8, .fade_speed = 0x7a9,
    .tables = {0x2afd, 0x2b0f, 0x2b53, 0x2b63}, .bounds = {0x3c4c, 0x3c4e, 0x3c50, 0x3c52},
    .programs = roland_programs, .program_count = sizeof roland_programs / sizeof roland_programs[0],
    .handlers = roland_handlers,
};

static const MidiLayout gm_layout = {
    .gm = 1,
    .digi_result = 0x7c, .checksum = 0x80, .init_word = 0x81, .init_value = 0x4dbf, .tick_result = 0x83,
    .random = 0x87, .data_port = 0x8a, .status_port = 0x8c, .sysex_header = 0x90, .tick_count = 0xa0,
    .tempo_count = 0x50, .tempo_a = 0x52, .tempo_b = 0x53, .tempo_c = 0x54, .busy = 0x56, .running = 0x58,
    .status = 0x59, .chord = 0x5a, .beat = 0x8090, .bar = 0x8091, .count = 0x8092, .variables = 0x5c,
    .score_at = 0x8094, .channels = 0x8096, .midi_channel = 0x81fe, .notes = 0x8200, .current = 0x8240,
    .countdown = 0xe6, .countdown_start = 0xe8, .callback = 0xea, .end_score = 0x8080,
    .swap_notes = 0x2c66, .swap_at = {0x2d47, 0x2d72, 0x2d4b, 0x2d76}, .switch_tempo = 0x2e02, .switch_at = 0x485f,
    .frame_table_call = 0x2b0a, .frame_table = 0x2b02, .frame_fade_call = 0x1801, .frame_value_call = 0x2a24,
    .locked = 0x10fe, .ticks = 0x1100, .fade_count = 0x1105, .fade_speed = 0x1106,
    .tables = {0x2a5c, 0x2a6e, 0x2ab6, 0x2ac4}, .bounds = {0x3318, 0x331a, 0x331e, 0x331c},
    .programs = gm_programs, .program_count = sizeof gm_programs / sizeof gm_programs[0],
    .handlers = gm_handlers,
};

const SoundCDriver roland_driver = {
    .name = "roland_driver",
    .checksum = 0xffe78bccu,
    .code_size = 0x3330,
    .data_size = 0x8000,
    .digitized = {.code_delta = 0x1b62, .ems_delta = 0x1b66, .data_delta = 0x882, .digi_card_copy = 0x3382},
    .entries = roland_entries,
    .irq_test_name = "roland_driver_irq_test",
    .irq_name = "roland_driver_irq",
};

const SoundCDriver gm_driver = {
    .name = "gm_driver",
    .checksum = 0x61c4cabau,
    .code_size = 0x3220,
    .data_size = 0x8000,
    .digitized = {.code_delta = 0x1adc, .ems_delta = 0x1ad4, .data_delta = 0x52, .digi_card_copy = 0x10f0, .older = 1},
    .entries = gm_entries,
    .more_entries = gm_more_entries,
    .irq_test_name = "gm_driver_irq_test",
    .irq_name = "gm_driver_irq",
};
