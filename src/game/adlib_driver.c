/* ASOUND.COL, the game's AdLib driver (CONFIG.COL's music card 0x10, and the Sound Blaster family's
 * FM), in C: what its x86 code does, written from its disassembly. The game loads the file as an
 * overlay (DOS's exec, function 3) and calls it through the five far entries of its header
 * (src/game/sound_driver.c): init, command, shutdown, tick, service. The machine sends the calls to
 * the driver's code here (adlib_driver_call, from machine_foreign_call) instead of to the
 * interpreter, and the standalone build, which has no interpreter, can play music and sound.
 *
 * The file's image stays in memory as DOS loaded it: its code (not run) and its data, which this
 * C reads and writes where the original does: the music (scores of a small byte code, the
 * instruments) in its data segment (the image's paragraph 0x3c0 on), its variables in both
 * segments. Nothing of the file is in this source: its addresses only.
 *
 * The driver has two parts:
 *   - the music, on the AdLib's OPL2 (ports 388h/389h; on an OPL3 card both halves): nine
 *     channels, six of music and three of sound effects, each running a score (notes, rests and
 *     the byte code's instructions: instruments, volume and pitch slides, loops, calls, variables
 *     and tests), stepped by the timer (tick, about 61 a second);
 *   - the digitized sounds (COLDIG.BIN, read into EMS at init) on a Sound Blaster or a card of
 *     the same family (the configuration's second card, 0x11 to 0x2f), played by DMA in blocks,
 *     its interrupt starting the next block or the next sound of a queue of 32.
 *
 * The C does what the x86 does to the machine, in the same order: the same port reads and writes,
 * the same DOS, EMS and BIOS calls, the same memory; the interrupts polled where the interpreter
 * polls them (every jump backwards, IRQ_POLL), with the interrupt flag as the original sets it; and
 * the registers the callers see (AX, the result; the others as the original leaves them). So a
 * game runs the same with either (RECOL_ORIGINAL=adlib_driver: the interpreted original), which
 * tests/verify_sound_driver.py checks, and RECOL_VERIFY checks each call against the original
 * (adlib_driver_command, _tick, _service, _irq, _irq_test; sound_driver_command and the others
 * call them), the sound ports' writes compared too (src/game/lift.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/machine.h"
#include "lift.h"

/* ---- the loaded driver ---- */

enum {
    DRIVER_DATA_PARAGRAPH = 0x3c0,      /* its data segment: CS + this */
    DRIVER_CODE_SIZE = 0x3c00,          /* the image's bytes before it: the code (checksummed) */
    DRIVER_CODE_CHECKSUM = 0x965f98cfu, /* FNV-1a of those bytes in the file: the version this C is of */
    ENTRY_INIT = 0x19d2,
    ENTRY_COMMAND = 0x1a35,
    ENTRY_SHUTDOWN = 0x1ad2,
    ENTRY_TICK = 0x1af5,
    ENTRY_SERVICE = 0x1b09,
    IRQ_TEST_HANDLER = 0x067b,          /* the card's interrupt while init tests the DMA */
    IRQ_HANDLER = 0x06e4,               /* the card's interrupt while it plays */
    CALLBACK_RESTART_SECOND = 0x37c3,   /* procedures the score's countdown runs (MUSIC_CALLBACK) */
    CALLBACK_RESTART_FIRST = 0x37ea,
    SCORE_CALL_SWITCH_TEMPO = 0x3604,   /* procedures the scores call (their instruction 0xc4) */
    SCORE_CALL_SWAP_NOTES = 0x3812,
};

static uint16_t code_segment;   /* the driver's segment, 0 if not loaded (or not this version) */

/* ---- its variables ----
 * In its code segment (the digitized part runs with DS = CS): */
enum {
    DIGI_CARD = 0x48,           /* word: the digitized sounds' card (0x11 to 0x22) */
    DIGI_PORT = 0x4a,           /* word: its base port */
    DIGI_IRQ = 0x4c,            /* byte */
    DIGI_DMA = 0x4d,            /* byte: the DMA channel */
    DMA_PAGE_PORT = 0x4e,       /* words: the channel's DMA controller ports */
    DMA_ADDRESS_PORT = 0x50,
    DMA_COUNT_PORT = 0x52,
    DMA_MASK_PORT = 0x54,
    DMA_MODE_PORT = 0x56,
    DMA_FLIPFLOP_PORT = 0x58,
    IRQ_HOOKED = 0x5a,          /* word: the interrupt's vector is the driver's */
    DMA_MODE = 0x5c,            /* byte: 0x58 (auto-init, the test) or 0x48 */
    IRQ_SEEN = 0x5d,            /* byte: the test's interrupt came */
    DIGI_PLAYING = 0x5e,        /* byte */
    DSP_TEST_BLOCK = 0x60,      /* the test's bytes */
    SAVED_VECTOR = 0x62,        /* far pointer: the interrupt's vector before */
    BLOCK_ADDRESS = 0x6a,       /* long: the sound's next byte in the EMS (an offset from its start) */
    BLOCK_LINEAR = 0x6e,        /* long: that byte's address in the page frame (linear) */
    BLOCK_LEFT = 0x72,          /* long: the sound's bytes not played yet */
    MORE_BLOCKS = 0x76,         /* byte: the sound has more blocks */
    DIGI_RATE = 0x77,           /* word: the card's rate (time constant, divisor) */
    MIXER_22_C = 0x79,          /* bytes: card 0x22's registers 0xc and 9 */
    MIXER_22_9 = 0x7a,
    DMA_PAGE_PORTS = 0x7b,      /* bytes[8] by channel */
    DMA_ADDRESS_PORTS = 0x83,
    DMA_COUNT_PORTS = 0x8b,
    SOUND_COUNT = 0x93,         /* word: the sounds in COLDIG.BIN */
    QUEUE = 0x95,               /* the sounds to play: 32 of 8 bytes (offset, length: longs) */
    QUEUE_END = 0x195,
    QUEUE_IN = 0x197,           /* words: where the next is put, and taken */
    QUEUE_OUT = 0x199,
    QUEUES_TAKEN = 0x19b,       /* word */
    DSP_VERSION = 0x19d,        /* word */
    SOUND_TABLE = 0x19f,        /* COLDIG.BIN's sounds: 8 bytes each (offset, length: longs) */
    EMS_PAGE = 0x83a,           /* word: the logical page mapped */
    EMS_START = 0x83c,          /* long: the page frame's first byte (linear) */
    EMS_END = 0x840,            /* long: past its first 16 KB page */
    EMS_FRAME = 0xdb6,          /* word: the EMS page frame's segment */
    EMS_HANDLE = 0xdb8,         /* word */
    SOUNDS_SIZE = 0xdba,        /* long: COLDIG.BIN's bytes read */
    SOUNDS_TO_READ = 0xdbe,     /* long */
    MIXER_CALL = 0xf68,         /* far pointers: card 0x19/0x21's mixer driver's entries */
    MIXER_CALL_2 = 0xf6c,
    TICKS = 0xf70,              /* word */
    MUSIC_PORT = 0xf7c,         /* word: the music card's port (OPL3: base) */
    MUSIC_CARD_CS = 0xf82,      /* word: the music card */
    DIGI_CARD_CS = 0xf88,       /* word: the digitized card */
};
/* In its data segment: */
enum {
    EMS_NAME = 0x50,            /* "EMMXXXX0" */
    SOUNDS_FILE_NAME = 0x58,    /* "COLDIG.BIN" */
    SOUNDS_DTA = 0x63,          /* the file found (its size at +0x1a: 0x7d) */
    SOUNDS_FILE_SIZE = 0x7d,
    SOUNDS_HANDLE = 0x8e,       /* word */
    SOUNDS_PAGE = 0x90,         /* word: the EMS page being read into */
    EMS_PAGES_FREE = 0x92,      /* word */
    TICK_RESULT = 0x94,         /* word: tick's result (1: wants service calls, -1: no more) */
    SERVICE_WANTED = 0x96,      /* word */
    SWEEPING = 0x98,            /* byte: a channel's frequency sweeps */
    RANDOM = 0x9b,              /* word */
    MUSIC_CARD = 0x9d,          /* word */
    OPL3 = 0x9f,                /* byte: 0xff for cards 0x20 to 0x22 (one port for both halves) */
    DIGI_RESULT = 0xa0,         /* word: the digitized part's init (0: playing digitized sounds) */
    SWEEPS = 0xa2,              /* words[9]: each channel's sweep's record */
    TICK_COUNT = 0xc6,          /* word */
    MIXER_SAVED = 0xce,         /* words: the mixer's levels before (cards 0x18 to 0x22) */
    MIXER_SAVED_2 = 0xd0,
    MIXER_SAVED_3 = 0xd2,
    MIXER_SAVED_4 = 0xd4,
    MIXER_SAVED_5 = 0xd6,
    MIXER_SAVED_6 = 0xd8,
    MIXER_SAVED_SET = 0xda,     /* byte */
    MIXER_VERSION = 0xdb,       /* words: the mixer driver's (int 2fh bc01h, bc03h) */
    MIXER_VERSION_2 = 0xdd,
    MIXER_CALLS = 0xdf,
    MIXER_FOUND = 0xe1,         /* byte */
    COUNTDOWN = 0xe2,           /* words: a countdown of ticks (from COUNTDOWN_START), and */
    COUNTDOWN_START = 0xe4,
    MUSIC_CALLBACK = 0xe6,      /* the procedure run when it ends (once) */
    TEMPO_COUNT = 0x248,        /* word */
    TEMPO_A = 0x24a,            /* bytes */
    TEMPO_B = 0x24b,
    TEMPO_C = 0x24c,
    DRUM_CHANNEL = 0x24d,       /* byte: the channel whose notes are digitized drums (0xff none) */
    BALANCE_LEFT = 0x250,       /* bytes, by balance: the attenuation of an OPL3's halves */
    BALANCE_RIGHT = 0x2cf,      /* (0x2cf - balance) */
    MUSIC_BUSY = 0x2d0,         /* word: the tick does nothing while set */
    FREQUENCIES = 0x2d2,        /* words[12]: by note in the octave */
    RHYTHM_DEPTH_A = 0x2ea,     /* bytes: register 0xbd's bits 7, 6; register 8's bit 6 */
    RHYTHM_DEPTH_V = 0x2eb,
    NOTE_SELECT = 0x2ec,
    VOICE_OPERATORS = 0x2ee,    /* bytes[2] by voice: the operators (indexes in OPERATOR_OFFSETS) */
    OPERATOR_OFFSETS = 0x300,
    INSTRUMENTS = 0x5376,       /* 0x2c bytes each: the operators' settings (0x16 each) and more */
    SCORE_BEAT = 0x8010,        /* bytes */
    SCORE_BAR = 0x8011,
    SCORE_COUNT = 0x8012,
    SCORE_VARIABLES = 0x8014,   /* bytes, indexed by a signed byte */
    SCORE_AT = 0x8034,          /* word: the score's byte being read */
    CHANNELS = 0x8036,          /* nine channels of 0x2c bytes (CHANNEL_*) */
    CHANNEL_INDEX = 0x81c2,     /* byte: the channel being stepped (its voice) */
    OPL_SHADOW = 0x81c6,        /* bytes[256]: the registers as written */
    OPL_SHADOW_BD = 0x8283,
    INSTRUMENT_VOICE = 0x82c6,  /* words: the instrument being set: its voice, operator, record */
    INSTRUMENT_OPERATOR = 0x82c8,
    CURRENT_CHANNEL = 0x82ca,
    INSTRUMENT_AT = 0x82cc,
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
    CH_START = 0xe,     /* words: the score's start, where it is, the loops' starts, its id */
    CH_AT = 0x10,
    CH_INNER_LOOP = 0x12,
    CH_OUTER_LOOP = 0x14,
    CH_TRACK = 0x16,
    CH_RETURN = 0x18,
    CH_INNER_COUNT = 0x1a,
    CH_OUTER_COUNT = 0x1c,
    CH_SWEEP_MASK = 0x1e,
    CH_SWEEP_BASE = 0x20,
    CH_SWEEP_STEP = 0x22,
    CH_SWEEP_LEFT = 0x24,   /* byte (also: CH_PAUSED_LEFT, 0x25, kept while paused) */
    CH_DETUNE = 0x26,
    CH_VOLUME_SLIDE = 0x27,
    CH_LEVEL = 0x28,
    CH_TRANSPOSE = 0x29,
    CH_ENDING = 0x2a,   /* byte: 0xff: the track is ending (the next command may take it) */
    CH_FIXED_HOLD = 0x2b,
    CHANNEL_SIZE = 0x2c,
    MUSIC_CHANNELS = 6,
    ALL_CHANNELS = 9,
    NO_TRACK = 0xfe,    /* a score of silence */
};

static uint16_t data_segment(void) { return (uint16_t)(code_segment + DRIVER_DATA_PARAGRAPH); }
static uint8_t cb(uint16_t o) { return RB(code_segment, o); }
static void set_cb(uint16_t o, uint8_t v) { WB(code_segment, o, v); }
static uint16_t cw(uint16_t o) { return RW(code_segment, o); }
static void set_cw(uint16_t o, uint16_t v) { WW(code_segment, o, v); }
static uint8_t db(uint16_t o) { return RB(data_segment(), o); }
static void set_db(uint16_t o, uint8_t v) { WB(data_segment(), o, v); }
static uint16_t dw(uint16_t o) { return RW(data_segment(), o); }
static void set_dw(uint16_t o, uint16_t v) { WW(data_segment(), o, v); }
static uint16_t channel_address(int n) { return (uint16_t)(CHANNELS + n * CHANNEL_SIZE); }

/* A jump backwards: the interpreter polls the interrupts there. */
#define POLL() IRQ_POLL()
static void cli(void) { cpu.iflag = 0; }
static void sti(void) { cpu.iflag = 1; }
static uint8_t in(uint16_t port) { return port_in8(port); }
static void out(uint16_t port, uint8_t value) { port_out8(port, value); }
/* `add dl, n`: a port of the digitized card (the carry does not reach DH) */
static uint16_t card_port(uint8_t n)
{
    uint16_t base = cw(DIGI_PORT);
    return (uint16_t)((base & 0xff00) | (uint8_t)(base + n));
}

/* ======== the digitized sounds (DS = CS) ======== */

/* 02f6: card 0x22's indexed register `index` (its unit 0 or 1) set. */
static void card22_write(uint8_t unit, uint8_t index, uint8_t value)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(unit * 2 + 4 + cw(DIGI_PORT));
    out(port, index);
    in(0x21);
    in(0x21);
    out((uint16_t)(port + 1), value);
    cpu_set_flags(flags);
}

/* 02bf: card 0x22's unit reset (register 9: 0x80, then 0). */
static void card22_reset(uint8_t unit)
{
    card22_write(unit, 9, 0x80);
    in(0x21);
    in(0x21);
    card22_write(unit, 9, 0);
}

/* 02d2: waits while the port's bits 6, 7 are set. */
static void wait_port_clear(uint16_t port)
{
    while (in(port) & 0xc0)
        POLL();
}

/* 02d8: card 0x22's register (index: AH) set to AL through its second port. */
static void card22_write_2(uint16_t ax)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(2 + cw(DIGI_PORT));
    out(port, 0xff);
    out(port, (uint8_t)(ax >> 8));
    out((uint16_t)(port + 1), (uint8_t)ax);
    wait_port_clear(port);
    out(port, 0xfe);
    cpu_set_flags(flags);
}

/* 0311: a DSP command (the port given), when it is ready (500 tries): 1 if never. */
static int dsp_try_write(uint16_t port, uint8_t value)
{
    for (uint16_t count = 0x1f4;;) {
        if (!(in(port) & 0x80)) {
            out(port, value);
            return 0;
        }
        if (--count == 0)
            return 1;
        POLL();
    }
}

/* 0325: the DSP's byte, when there is one (512 tries): -1 if none. */
static int dsp_try_read(void)
{
    uint16_t port = card_port(0xe);
    for (uint16_t count = 0x200;;) {
        if (in(port) & 0x80)
            return in((uint16_t)((port & 0xff00) | (uint8_t)(port - 4)));
        if (--count == 0)
            return -1;
        POLL();
    }
}

/* 0343: a DSP command, waiting for it to be ready. */
static void dsp_write(uint16_t port, uint8_t value)
{
    while (in(port) & 0x80)
        POLL();
    out(port, value);
}

/* 034e: the DSP's byte, waiting for it. */
static uint8_t dsp_read(void)
{
    uint16_t port = card_port(0xe);
    while (!(in(port) & 0x80))
        POLL();
    return in((uint16_t)((port & 0xff00) | (uint8_t)(port - 4)));
}

/* 0361: the card reset (the DSP: 0xaa within 64 tries): 0, or 2 if it does not answer. */
static uint16_t digi_reset(void)
{
    uint16_t card = cw(DIGI_CARD);
    if (card == 0x12 || card == 0x18 || card == 0x20) {
        uint16_t port = card_port(6);
        out(port, 1);
        in(port);
        in(port);
        in(port);
        in(port);
        out(port, 0);
        for (uint8_t tries = 0x40;;) {
            if (dsp_try_read() == 0xaa)
                return 0;
            if (--tries == 0)
                return 2;
            POLL();
        }
    }
    if (card == 0x22) {
        card22_write(0, 0xd, 0x3f);
        card22_write(0, 8, 0x70);
        card22_write(0, 0xd, 0x35);
        card22_reset(0);
        card22_reset(1);
        in((uint16_t)(4 + cw(DIGI_PORT)));
        set_cb(MIXER_22_C, 0);
        card22_write(0, 0xc, 0);
        uint8_t value = (uint8_t)(cb(DIGI_RATE) | 0x66);
        set_cb(MIXER_22_9, value);
        card22_write(0, 9, value);
        card22_write(0, 0xa, 0xff);
        card22_write_2(0);
        card22_write_2(0x1100);
    }
    return 0;
}

/* 0553: seg:off as a linear address. */
static uint32_t linear(uint16_t segment, uint16_t offset) { return ((uint32_t)segment << 4) + offset; }

/* 0567: the card's interrupt pointed at the driver's `handler` (once), and unmasked. */
static void irq_hook(uint16_t handler)
{
    uint16_t flags = cpu_get_flags();
    cli();
    if (!cw(IRQ_HOOKED)) {
        uint8_t irq = cb(DIGI_IRQ);
        uint16_t vector = irq >= 8 ? (uint16_t)(0x70 + (irq & 7)) : (uint16_t)(8 + irq);
        set_cw(SAVED_VECTOR, RW(0, (uint16_t)(vector * 4)));
        WW(0, (uint16_t)(vector * 4), handler);
        set_cw(SAVED_VECTOR + 2, RW(0, (uint16_t)(vector * 4 + 2)));
        WW(0, (uint16_t)(vector * 4 + 2), code_segment);
        uint8_t mask = (uint8_t)~(1 << (irq & 7));
        if (irq >= 8)
            out(0xa1, in(0xa1) & mask);
        else
            out(0x21, in(0x21) & mask);
        set_cw(IRQ_HOOKED, 1);
    }
    cpu_set_flags(flags);
}

/* 05d5: the interrupt masked and its vector put back; nothing playing. */
static void irq_unhook(void)
{
    uint16_t flags = cpu_get_flags();
    cli();
    if (cw(IRQ_HOOKED)) {
        uint8_t irq = cb(DIGI_IRQ);
        uint8_t bit = (uint8_t)(1 << (irq & 7));
        if (irq >= 8)
            out(0xa1, in(0xa1) | bit);
        else
            out(0x21, in(0x21) | bit);
        uint16_t vector = irq >= 8 ? (uint16_t)(0x70 + (irq & 7)) : (uint16_t)(8 + irq);
        WW(0, (uint16_t)(vector * 4), cw(SAVED_VECTOR));
        WW(0, (uint16_t)(vector * 4 + 2), cw(SAVED_VECTOR + 2));
        set_cb(DIGI_PLAYING, 0);
        set_cw(IRQ_HOOKED, 0);
        set_cb(MORE_BLOCKS, 0);
        set_cw(QUEUES_TAKEN, 0);
    }
    cpu_set_flags(flags);
}

/* 0502: the DMA channel programmed: masked, its mode, page, address and count, unmasked. */
static void dma_program(uint16_t address, uint8_t page, uint8_t mode, uint16_t count)
{
    uint8_t channel = cb(DIGI_DMA) & 3;
    out(cw(DMA_MASK_PORT), (uint8_t)(channel | 4));
    out(cw(DMA_MODE_PORT), (uint8_t)(mode | channel));
    out(cw(DMA_PAGE_PORT), page);
    out(cw(DMA_FLIPFLOP_PORT), page);
    out(cw(DMA_ADDRESS_PORT), (uint8_t)address);
    out(cw(DMA_ADDRESS_PORT), (uint8_t)(address >> 8));
    out(cw(DMA_COUNT_PORT), (uint8_t)count);
    out(cw(DMA_COUNT_PORT), (uint8_t)(count >> 8));
    out(cw(DMA_MASK_PORT), channel);
}

/* 0640: card 0x22's interrupt: whether it is its DMA's (1), its status read. */
static int card22_interrupt_is_dma(void)
{
    cli();
    int result = 0;
    uint16_t port = (uint16_t)(2 + cw(DIGI_PORT));
    out(port, 0xff);
    uint8_t status = in(port);
    out(port, 0xfe);
    if (!(status & 2)) {
        if (in((uint16_t)(4 + cw(DIGI_PORT))) & 1) {
            uint8_t bit = (uint8_t)(1 << (cb(DIGI_DMA) & 31));
            if (in(8) & bit)
                result = 1;
        }
    }
    return result;
}

/* The card's interrupt acknowledged (06a9...06cd in the test, 0717...0733): 0 if card 0x22's
 * was not its DMA's. */
static int digi_acknowledge(int test)
{
    uint8_t card = (uint8_t)cw(DIGI_CARD);
    switch (card) {
    case 0x12: case 0x18: case 0x20:
        in(card_port(0xe));
        return 1;
    case 0x19: case 0x21:
        out(0xb89, in(0xb89));
        return 1;
    case 0x11:
        AX = 0;
        out(card_port(0xc), 0);
        if (test)
            out(card_port(0xd), 0);
        return 1;
    case 0x22:
        return card22_interrupt_is_dma();
    }
    return 1;
}

static void end_of_interrupt(void)
{
    if (cb(DIGI_IRQ) >= 8)
        out(0xa0, 0x20);
    out(0x20, 0x20);
}

/* 076e: the playing stopped: the DMA masked, the card told, the interrupt unhooked. */
static void digi_stop(void)
{
    out(cw(DMA_MASK_PORT), (uint8_t)((cb(DIGI_DMA) & 3) + 4));
    switch (cw(DIGI_CARD)) {
    case 0x12: case 0x18: case 0x20:
        in(card_port(0xe));
        break;
    case 0x11:
        out(card_port(0xb), 0xb0);
        break;
    case 0x19: case 0x21:
        out(0xb8a, 0x39);
        out(0xf8a, 0x39);
        out(0xb8b, 0);
        out(0xb89, in(0xb89));
        break;
    case 0x22:
        cli();
        card22_reset(0);
        card22_reset(1);
        break;
    }
    irq_unhook();
    AX = 0;
    set_cb(DIGI_PLAYING, 0);
}

/* 07f2: the speaker on (1) or off (0). */
static void digi_speaker(int on)
{
    uint8_t card = (uint8_t)cw(DIGI_CARD);
    if (card == 0x12 || card == 0x18 || card == 0x20)
        dsp_try_write((uint16_t)(cw(DIGI_PORT) + 0xc), on ? 0xd1 : 0xd3);
    else if (card == 0x19 || card == 0x21)
        out(0xb8a, 0x39);
    AX = 0;
}

/* 0484: the DMA paused (the DSP's 0xd0 when it is ready, 4096 tries, the interrupts let in meanwhile). */
static void digi_pause(void)
{
    uint16_t flags = cpu_get_flags();
    uint8_t card = (uint8_t)cw(DIGI_CARD);
    switch (card) {
    case 0x12: case 0x18: case 0x20: {
        uint16_t port = card_port(0xc);
        for (uint16_t count = 0x1000;;) {
            sti();
            if (!cb(DIGI_PLAYING))
                break;
            cli();
            if (in(port) & 0x80) {
                while (in(port) & 0x80)
                    POLL();
                out(port, 0xd0);
                break;
            }
            if (--count == 0)
                break;
            POLL();
        }
        break;
    }
    case 0x19: case 0x21:
        cli();
        out(0xb8a, 0xb9);
        break;
    case 0x11:
        out(card_port(0xb), 0xb0);
        break;
    case 0x22: {
        cli();
        uint8_t value = (uint8_t)(cb(MIXER_22_C) | 2);
        set_cb(MIXER_22_C, value);
        card22_write(0, 0xc, value);
        value = (uint8_t)(cb(MIXER_22_9) & 0xfe);
        set_cb(MIXER_22_9, value);
        card22_write(0, 9, value);
        break;
    }
    }
    cpu_set_flags(flags);
}

/* 084f: the EMS page of the sound's next byte. */
static void block_page(void)
{
    uint32_t address = cw(BLOCK_ADDRESS) | (uint32_t)cw(BLOCK_ADDRESS + 2) << 16;
    set_cw(EMS_PAGE, (uint16_t)((address >> 8 & 0xffff) >> 6));
}

/* 0865: that page mapped (at the frame's first 16 KB), the mapping saved first. */
static void ems_map_block(void)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, di = DI, si = SI;
    DX = cw(EMS_HANDLE);
    AH = 0x47;
    cpu_int(0x67);
    AX = 0x4400;
    BX = cw(EMS_PAGE);
    DX = cw(EMS_HANDLE);
    cpu_int(0x67);
    SI = si, DI = di, DX = dx, CX = cx, BX = bx, AX = ax;
}

/* 0889: the mapping put back. */
static void ems_unmap_block(void)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, di = DI, si = SI;
    DX = cw(EMS_HANDLE);
    AH = 0x48;
    cpu_int(0x67);
    SI = si, DI = di, DX = dx, CX = cx, BX = bx, AX = ax;
}

/* 089e: the next block of the sound: what is left of it, or what is left of its EMS page (8 KB
 * at most); the positions moved past it. Its length - 1. */
static uint16_t block_next(uint16_t linear_low, uint16_t left_low, uint16_t left_high)
{
    block_page();
    uint16_t length;
    uint16_t sum = (uint16_t)((linear_low & 0x3fff) + left_low);
    if (left_high == 0 && !(left_low & 0xe000) && sum >= left_low && !(sum & 0xc000)) {
        set_cb(MORE_BLOCKS, 0);
        length = (uint16_t)(cw(BLOCK_LEFT) - 1);
    } else {
        set_cb(MORE_BLOCKS, 1);
        length = (uint16_t)((cw(BLOCK_LINEAR) & 0x3fff) ^ 0x3fff);
    }
    length &= 0x1fff;
    uint32_t at = (cw(BLOCK_LINEAR) | (uint32_t)cw(BLOCK_LINEAR + 2) << 16) + length + 1;
    set_cw(BLOCK_LINEAR, (uint16_t)at);
    set_cw(BLOCK_LINEAR + 2, (uint16_t)(at >> 16));
    uint32_t end = cw(EMS_END) | (uint32_t)cw(EMS_END + 2) << 16;
    if ((uint16_t)(at >> 16) > (uint16_t)(end >> 16) ||
        ((uint16_t)(at >> 16) == (uint16_t)(end >> 16) && (uint16_t)at >= (uint16_t)end)) {
        set_cw(BLOCK_LINEAR, cw(EMS_START));
        set_cw(BLOCK_LINEAR + 2, cw(EMS_START + 2));
    }
    uint32_t left = (cw(BLOCK_LEFT) | (uint32_t)cw(BLOCK_LEFT + 2) << 16) - length - 1;
    set_cw(BLOCK_LEFT, (uint16_t)left);
    set_cw(BLOCK_LEFT + 2, (uint16_t)(left >> 16));
    uint32_t address = (cw(BLOCK_ADDRESS) | (uint32_t)cw(BLOCK_ADDRESS + 2) << 16) + length + 1;
    set_cw(BLOCK_ADDRESS, (uint16_t)address);
    set_cw(BLOCK_ADDRESS + 2, (uint16_t)(address >> 16));
    if (((uint16_t)(left >> 16) | cw(BLOCK_LEFT)) == 0)
        set_cb(MORE_BLOCKS, 0);
    return length;
}

/* 09ad: a block played: dx:ax its linear address, `count` its length - 1 (halved on a 16-bit
 * channel). 1 when started (the card known), else 0. */
static uint16_t digi_play_block(uint16_t address, uint16_t page, uint16_t count)
{
    if (cb(DIGI_DMA) >= 4) {
        count = (uint16_t)(((uint16_t)(count + 1) >> 1) - 1);
        address = (uint16_t)((address >> 1) | (page & 1) << 15);
    }
    uint16_t flags = cpu_get_flags();
    cli();
    ems_map_block();
    switch (cw(DIGI_CARD)) {
    case 0x22:
        if (!cb(DIGI_PLAYING)) {
            card22_reset(0);
            set_cb(MIXER_22_C, 0x17);
            card22_write(0, 0xc, 0x17);
            for (int i = 8; i > 0; i--) {
                card22_write(0, 0xb, 0);
                if (i > 1)
                    POLL();
            }
        }
        {
            uint8_t value = (uint8_t)(cb(DIGI_RATE) | 0x66);
            set_cb(MIXER_22_9, value);
            card22_write(0, 9, value);
        }
        break;
    case 0x19: case 0x21:
        out(0xf8a, 0xb9);
        break;
    case 0x11:
        out(card_port(0xb), 0xb6);
        out(card_port(0xa), cb(DIGI_RATE));
        out(card_port(0xa), cb(DIGI_RATE + 1));
        break;
    }
    dma_program(address, (uint8_t)page, cb(DMA_MODE), count);
    uint16_t result = 0;
    uint8_t card = (uint8_t)cw(DIGI_CARD);
    int started = 1;
    switch (card) {
    case 0x12: case 0x18: case 0x20: {
        uint16_t port = card_port(0xc);
        dsp_write(port, 0x40);
        dsp_write(port, cb(DIGI_RATE));
        dsp_write(port, 0x14);
        dsp_write(port, (uint8_t)count);
        dsp_write(port, (uint8_t)(count >> 8));
        break;
    }
    case 0x11:
        out(card_port(0xc), 0);
        sti();
        out(card_port(0xe), 0);
        break;
    case 0x19: case 0x21:
        out(0xf88, 0x80);
        out(0x138b, 0x36);
        out(0x1388, cb(DIGI_RATE));
        out(0x1388, cb(DIGI_RATE + 1));
        count++;
        out(0x138b, 0x74);
        out(0x1389, (uint8_t)count);
        out(0x1389, (uint8_t)(count >> 8));
        out(0xb89, (uint8_t)(count >> 8));
        in(0xb89);
        out(0xb8b, 8);
        out(0xf8a, 0xb9);
        out(0xf8a, 0xf9);
        out(0xb8a, 0xf9);
        break;
    case 0x22: {
        uint8_t value = (uint8_t)(cb(MIXER_22_9) | 1);
        set_cb(MIXER_22_9, value);
        card22_write(0, 9, value);
        value = (uint8_t)(cb(MIXER_22_C) & 0xfd);
        set_cb(MIXER_22_C, value);
        card22_write(0, 0xc, value);
        break;
    }
    default:
        started = 0;
        break;
    }
    if (started) {
        result = 1;
        set_cb(DIGI_PLAYING, 0xff);
    } else
        result = cw(DIGI_CARD);
    ems_unmap_block();
    cpu_set_flags(flags);
    return result;
}

/* 093f: the queue's next sound started (its first block); 0 if the queue is empty. */
static uint16_t digi_play_next(void)
{
    uint16_t entry = cw(QUEUE_OUT);
    uint16_t left_low = cw((uint16_t)(entry + 4)), left_high = cw((uint16_t)(entry + 6));
    if (!(left_low | left_high)) {
        set_cb(MORE_BLOCKS, 0);
        return 0;
    }
    uint16_t offset_low = cw(entry), offset_high = cw((uint16_t)(entry + 2));
    for (int i = 0; i < 8; i += 2)
        set_cw((uint16_t)(entry + i), 0);
    entry = (uint16_t)(entry + 8);
    if (entry == QUEUE_END)
        entry = QUEUE;
    set_cw(QUEUE_OUT, entry);
    set_cw(QUEUES_TAKEN, (uint16_t)(cw(QUEUES_TAKEN) + 1));
    set_cw(BLOCK_ADDRESS, offset_low);
    set_cw(BLOCK_ADDRESS + 2, offset_high);
    uint32_t at = linear(cw(EMS_FRAME), offset_low & 0x3fff);
    set_cw(BLOCK_LINEAR, (uint16_t)at);
    set_cw(BLOCK_LINEAR + 2, (uint16_t)(at >> 16));
    set_cw(BLOCK_LEFT, left_low);
    set_cw(BLOCK_LEFT + 2, left_high);
    uint16_t count = block_next((uint16_t)at, left_low, left_high);
    irq_hook(IRQ_HANDLER);
    return digi_play_block((uint16_t)at, (uint16_t)(at >> 16), count);
}

/* 0b34: the sounds wholly within `size` bytes (the table ends with an empty one). */
static uint16_t sounds_within(uint32_t size)
{
    uint16_t count = 0;
    for (uint16_t at = SOUND_TABLE;; at = (uint16_t)(at + 8), count++) {
        if (!(cw((uint16_t)(at + 4)) | cw((uint16_t)(at + 6))))
            break;
        uint32_t end = (cw(at) | (uint32_t)cw((uint16_t)(at + 2)) << 16) +
                       (cw((uint16_t)(at + 4)) | (uint32_t)cw((uint16_t)(at + 6)) << 16);
        if (end > size)
            break;
        POLL();
    }
    return count;
}

/* 0c77: the card's rate for `rate` samples a second; 1 if 0, the card's id if unknown, else 0. */
static uint16_t digi_set_rate(uint16_t rate)
{
    if (!rate)
        return 1;
    uint16_t card = cw(DIGI_CARD), value;
    switch ((uint8_t)card) {
    case 0x12: case 0x18: case 0x20:
        value = (uint16_t)~(uint16_t)(1000000u / rate);
        break;
    case 0x19: case 0x21:
        value = (uint16_t)(0x1234dcu / rate);
        break;
    case 0x11:
        value = (uint16_t)(0x6db5f0u / rate);
        break;
    case 0x22:
        value = rate < 0x2328 ? 0x18 : rate < 0x4268 ? 0x10 : rate < 0x80e8 ? 8 : 0;
        break;
    default:
        return card;
    }
    set_cw(DIGI_RATE, value);
    return 0;
}

/* 0dea: an EMS driver: its device's name ("EMMXXXX0", the driver's copy) at int 67h's segment. */
static int ems_present(void)
{
    uint16_t segment = RW(0, 0x19e);
    for (int i = 0; i < 8; i++)
        if (RB(segment, (uint16_t)(0xa + i)) != db((uint16_t)(EMS_NAME + i)))
            return 0;
    return 1;
}

/* 0dc2: EMS found: the page frame, the free pages. */
static int ems_initialize(void)
{
    set_cw(EMS_FRAME, 0);
    if (!ems_present())
        return 0;
    AH = 0x40;
    cpu_int(0x67);
    AH = 0x41;
    cpu_int(0x67);
    set_cw(EMS_FRAME, BX);
    AH = 0x42;
    cpu_int(0x67);
    set_dw(EMS_PAGES_FREE, BX);
    return 1;
}

/* 0e04: `count` bytes of the file read into the page frame (its first page), turned to unsigned
 * for the cards 0x22 and 0x39. */
static void sounds_read(uint16_t handle, uint16_t count)
{
    uint16_t ds = DS;
    DS = cw(EMS_FRAME);
    BX = handle;
    CX = count;
    DX = 0;
    AH = 0x3f;
    cpu_int(0x21);
    DS = ds;
    if (cw(DIGI_CARD_CS) == 0x22 || cw(DIGI_CARD_CS) == 0x39) {
        uint16_t frame = cw(EMS_FRAME);
        for (uint16_t at = 0, n = count;; at++) {
            WB(frame, at, RB(frame, at) ^ 0x80);
            if (--n == 0)
                break;
            POLL();
        }
    }
}

/* 0e3c: COLDIG.BIN read into EMS (as much as there are pages for): 0, or 5 (no EMS), 8 (no
 * file), 7 (no pages). */
static uint16_t sounds_load(void)
{
    uint16_t ds = DS;
    DS = data_segment();
    uint16_t result = 0;
    if (!ems_initialize()) {
        result = 5;
        goto done;
    }
    DX = SOUNDS_DTA;
    AH = 0x1a;
    cpu_int(0x21);
    AX = 0x4e00;
    CX = 0;
    DX = SOUNDS_FILE_NAME;
    cpu_int(0x21);
    if (CF()) {
        result = 8;
        goto done;
    }
    DX = SOUNDS_FILE_NAME;
    AX = 0x3d00;
    cpu_int(0x21);
    if (CF()) {
        result = 8;
        goto done;
    }
    set_dw(SOUNDS_HANDLE, AX);
    {
        uint16_t size_low = dw(SOUNDS_FILE_SIZE), size_high = dw(SOUNDS_FILE_SIZE + 2);
        set_cw(SOUNDS_SIZE, size_low);
        set_cw(SOUNDS_SIZE + 2, size_high);
        set_cw(SOUNDS_TO_READ, size_low);
        set_cw(SOUNDS_TO_READ + 2, size_high);
        uint32_t pages = (((size_low | (uint32_t)size_high << 16) + 0x3fff) << 2) >> 16;
        uint16_t needed = (uint16_t)pages;
        if (needed > dw(EMS_PAGES_FREE)) {
            uint32_t size = (uint32_t)dw(EMS_PAGES_FREE) << 14;
            set_cw(SOUNDS_SIZE, (uint16_t)size);
            set_cw(SOUNDS_SIZE + 2, (uint16_t)(size >> 16));
            set_cw(SOUNDS_TO_READ, (uint16_t)size);
            set_cw(SOUNDS_TO_READ + 2, (uint16_t)(size >> 16));
            needed = dw(EMS_PAGES_FREE);
        }
        BX = needed;
        AH = 0x43;
        cpu_int(0x67);
        AL = 0;
        set_cw(EMS_HANDLE, DX);
        if (AX) {
            result = 7;
            goto done;
        }
    }
    DX = cw(EMS_HANDLE);
    AH = 0x47;
    cpu_int(0x67);
    set_dw(SOUNDS_PAGE, 0);
    for (;;) {
        uint16_t count = 0x4000;
        if (!((cw(SOUNDS_TO_READ) & 0xc000) | cw(SOUNDS_TO_READ + 2))) {
            count = cw(SOUNDS_TO_READ) & 0x3fff;
            if (!count)
                break;
        }
        AL = 0;
        BX = dw(SOUNDS_PAGE);
        DX = cw(EMS_HANDLE);
        AH = 0x44;
        cpu_int(0x67);
        sounds_read(dw(SOUNDS_HANDLE), count);
        uint32_t left = (cw(SOUNDS_TO_READ) | (uint32_t)cw(SOUNDS_TO_READ + 2) << 16) - count;
        set_cw(SOUNDS_TO_READ, (uint16_t)left);
        set_cw(SOUNDS_TO_READ + 2, (uint16_t)(left >> 16));
        set_dw(SOUNDS_PAGE, (uint16_t)(dw(SOUNDS_PAGE) + 1));
        POLL();
    }
    DX = cw(EMS_HANDLE);
    AH = 0x48;
    cpu_int(0x67);
    BX = dw(SOUNDS_HANDLE);
    AH = 0x3e;
    cpu_int(0x21);
done:
    DS = ds;
    return result;
}

/* 0402: the DMA tested: 5 bytes played, their interrupt waited for (0xf000 tries): 0, or 3. */
static uint16_t digi_test(void)
{
    set_cb(IRQ_SEEN, 1);
    uint16_t result = 0;
    if (cw(DIGI_CARD) != 0x22) {
        set_cb(IRQ_SEEN, 0);
        irq_hook(IRQ_TEST_HANDLER);
        uint32_t at = linear(code_segment, DSP_TEST_BLOCK);
        set_cb(DMA_MODE, 0x58);
        digi_play_block((uint16_t)at, (uint16_t)(at >> 16), 4);
        result = 3;
        for (uint16_t count = 0xf000;;) {
            if (cb(IRQ_SEEN)) {
                result = 0;
                break;
            }
            if (--count == 0)
                break;
            POLL();
        }
    }
    digi_stop();
    return result;
}

/* 0449: the DSP's version (cards 0x12, 0x18, 0x20): 1 if older than 1.03, else 0. */
static uint16_t digi_check_version(void)
{
    uint16_t card = cw(DIGI_CARD);
    if (card != 0x12 && card != 0x18 && card != 0x20)
        return 0;
    dsp_write(card_port(0xc), 0xe1);
    uint8_t major = dsp_read();
    uint8_t minor = dsp_read();
    uint16_t version = (uint16_t)(major << 8 | minor);
    set_cw(DSP_VERSION, version);
    return version < 0x103 ? 1 : 0;
}

static void digi_queue_clear(void);

/* far 0b65: the digitized part's init (port, card, interrupt, DMA channel): 0, or why not. */
static uint16_t digi_initialize(uint16_t port, uint16_t card, uint16_t irq, uint16_t dma)
{
    uint16_t ds = DS;
    DS = code_segment;
    set_cb(IRQ_SEEN, 0);
    uint16_t result = 4;
    if (card >= 0x11 && card <= 0x22) {
        set_cw(DIGI_CARD, card);
        if (card == 0x11 || card == 0x12 || card == 0x18 || card == 0x20)
            set_cw(DIGI_PORT, port);
        set_cb(DIGI_IRQ, (uint8_t)irq);
        set_cb(DIGI_DMA, (uint8_t)dma);
        set_cw(DMA_PAGE_PORT, cb((uint16_t)(DMA_PAGE_PORTS + dma)));
        set_cw(DMA_ADDRESS_PORT, cb((uint16_t)(DMA_ADDRESS_PORTS + dma)));
        set_cw(DMA_COUNT_PORT, cb((uint16_t)(DMA_COUNT_PORTS + dma)));
        if (dma < 4) {
            set_cw(DMA_MASK_PORT, 0xa);
            set_cw(DMA_MODE_PORT, 0xb);
            set_cw(DMA_FLIPFLOP_PORT, 0xc);
        } else {
            set_cw(DMA_MASK_PORT, 0xd4);
            set_cw(DMA_MODE_PORT, 0xd6);
            set_cw(DMA_FLIPFLOP_PORT, 0xd8);
        }
        result = sounds_load();
        if (!result) {
            uint32_t at = linear(cw(EMS_FRAME), 0);
            set_cw(EMS_START, (uint16_t)at);
            set_cw(EMS_START + 2, (uint16_t)(at >> 16));
            at = linear(cw(EMS_FRAME), 0x4000);
            set_cw(EMS_END, (uint16_t)at);
            set_cw(EMS_END + 2, (uint16_t)(at >> 16));
            digi_speaker(0);
            digi_set_rate(0x3a98);
            if (!(result = digi_reset()) && !(result = digi_check_version()) && !(result = digi_test())) {
                digi_set_rate(0x5622);
                set_cw(SOUND_COUNT, sounds_within(cw(SOUNDS_SIZE) | (uint32_t)cw(SOUNDS_SIZE + 2) << 16));
                set_cw(QUEUE_IN, QUEUE);
                set_cw(QUEUE_OUT, QUEUE);
                digi_speaker(1);
                result = 0;
            }
        }
    }
    set_cb(DMA_MODE, 0x48);
    DS = ds;
    return result;
}

/* far 0ce2: a digitized sound (its index in COLDIG.BIN) queued, and started if none is playing
 * (the one playing stopped first): 0, or 1 (no such sound), or the queue's next entry's length
 * (the queue full). */
static uint16_t digi_play(uint16_t sound)
{
    uint16_t entry = cw(QUEUE_IN);
    uint16_t full = (uint16_t)(cw((uint16_t)(entry + 4)) | cw((uint16_t)(entry + 6)));
    if (full)
        return full;
    if (sound >= cw(SOUND_COUNT))
        return 1;
    if (cb(DIGI_PLAYING)) {
        digi_pause();
        digi_stop();
    }
    digi_set_rate(sound >= 5 ? 0x2b11 : 0x4a6a);
    cpu.df = 0;
    uint16_t from = (uint16_t)(SOUND_TABLE + (uint16_t)(sound << 3)), to = cw(QUEUE_IN);
    for (int i = 0; i < 8; i += 2)
        set_cw((uint16_t)(to + i), cw((uint16_t)(from + i)));
    to = (uint16_t)(to + 8);
    if (to == QUEUE_END)
        to = QUEUE;
    set_cw(QUEUE_IN, to);
    if (!cb(DIGI_PLAYING))
        digi_play_next();
    return 0;
}

/* far 0d5e: the queue emptied. */
static void digi_queue_clear(void)
{
    cli();
    for (int i = 0; i < 0x80; i++)
        set_cw((uint16_t)(QUEUE + 2 * i), 0);
    sti();
    set_cw(QUEUE_IN, QUEUE);
    set_cw(QUEUE_OUT, QUEUE);
}

/* far 0d82: the digitized sounds stopped: 0, or 1 if none was playing. */
static uint16_t digi_stop_all(void)
{
    uint16_t result = 1;
    if (cb(DIGI_PLAYING)) {
        digi_pause();
        digi_stop();
        digi_queue_clear();
        result = 0;
    }
    return result;
}

/* far 0d9f: the digitized part's end: stopped, the speaker off, the EMS freed. */
static void digi_shutdown(void)
{
    digi_pause();
    digi_stop();
    digi_speaker(0);
    if (cw(EMS_HANDLE)) {
        DX = cw(EMS_HANDLE);
        AH = 0x45;
        cpu_int(0x67);
    }
}

/* ---- the card's interrupt ---- */

static void save_registers(Cpu *saved) { *saved = cpu; }
static void restore_registers(const Cpu *saved)
{
    AX = saved->a.w, BX = saved->b.w, CX = saved->c.w, DX = saved->d.w;
    SI = saved->si, DI = saved->di, BP = saved->bp, DS = saved->ds, ES = saved->es;
}

/* 067b: init's test: the interrupt seen. */
static void irq_test_handler(void)
{
    Cpu saved;
    save_registers(&saved);
    cpu.df = 0;
    int dma = digi_acknowledge(1);
    if (dma)
        set_cb(IRQ_SEEN, 1);
    end_of_interrupt();
    restore_registers(&saved);
    RET_IRET();
}

/* 06e4: a block played: the sound's next, else the queue's next sound, else the end. */
static void irq_handler(void)
{
    Cpu saved;
    save_registers(&saved);
    cpu.df = 0;
    if (digi_acknowledge(0)) {
        if (cb(MORE_BLOCKS)) {
            uint16_t at = cw(BLOCK_LINEAR), page = cw(BLOCK_LINEAR + 2);
            uint16_t count = block_next(at, cw(BLOCK_LEFT), cw(BLOCK_LEFT + 2));
            digi_play_block(at, page, count);
        } else if (!digi_play_next())
            digi_stop();
    }
    end_of_interrupt();
    restore_registers(&saved);
    RET_IRET();
}

/* ======== the music (DS = the data segment) ======== */

/* 0f8a, 0f98: the Sound Blaster Pro's mixer register set, read. */
static void mixer_write(uint8_t index, uint8_t value)
{
    uint16_t port = (uint16_t)(cw(MUSIC_PORT) + 4);
    out(port, index);
    out((uint16_t)(port + 1), value);
}
static uint8_t mixer_read(uint8_t index)
{
    uint16_t port = (uint16_t)(cw(MUSIC_PORT) + 4);
    out(port, index);
    return in((uint16_t)(port + 1));
}

/* 0fa4, 0fc8: its master and FM levels saved and set; put back. */
static void mixer_sbpro_save(void)
{
    /* (the words keep AH as it was: the original's registers, not followed here) */
    set_dw(MIXER_SAVED_3, (uint16_t)(AH << 8 | mixer_read(4)));
    set_dw(MIXER_SAVED, (uint16_t)(AH << 8 | mixer_read(0x26)));
    set_db(MIXER_SAVED_SET, 1);
    mixer_write(4, 0x99);
    mixer_write(0x26, 0xee);
}
static void mixer_sbpro_restore(void)
{
    if (db(MIXER_SAVED_SET)) {
        mixer_write(4, (uint8_t)dw(MIXER_SAVED_3));
        mixer_write(0x26, (uint8_t)dw(MIXER_SAVED));
    }
}

/* 0fe4: the Pro Audio Spectrum's mixer driver (int 2fh bc00h): its entries. */
static void mixer_pas_find(void)
{
    if (db(MIXER_FOUND))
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
    set_dw(MIXER_VERSION, BX);
    set_dw(MIXER_VERSION_2, CX);
    uint16_t es = ES, si = SI;
    CX = 0;
    AX = 0xbc03;
    cpu_int(0x2f);
    SI = BX;
    ES = DX;
    set_dw(MIXER_CALLS, CX);
    set_cw(MIXER_CALL, RW(ES, SI));
    set_cw(MIXER_CALL + 2, RW(ES, (uint16_t)(SI + 2)));
    if (CX >= 4) {
        set_cw(MIXER_CALL_2, RW(ES, (uint16_t)(SI + 0x10)));
        set_cw(MIXER_CALL_2 + 2, RW(ES, (uint16_t)(SI + 0x12)));
    }
    SI = si;
    ES = es;
    set_db(MIXER_FOUND, 1);
}

static void far_call_return_here(uint16_t segment, uint16_t offset)
{
    PUSH(code_segment);
    PUSH(0);
    cpu_call_far(segment, offset);
}

/* 1140: its level BX for the channel DX set (through its first entry). */
static void mixer_pas_set(uint16_t level, uint16_t channel)
{
    BX = level;
    CX = 0;
    DX = channel;
    if (BX)
        far_call_return_here(cw(MIXER_CALL + 2), cw(MIXER_CALL));
}

/* 104b, 1104: its levels saved and set; put back. */
static void mixer_pas_save(void)
{
    static const uint8_t channels[6] = {1, 8, 6, 0xd, 0, 0xf};
    static const uint8_t levels[6] = {0x5c, 0x5c, 0x32, 0x32, 0x32, 0x32};
    mixer_pas_find();
    if (dw(MIXER_CALLS) >= 5) {
        for (int i = 0; i < 6; i++) {
            CX = 0;
            DX = channels[i];
            far_call_return_here(cw(MIXER_CALL_2 + 2), cw(MIXER_CALL_2));
            set_dw((uint16_t)(MIXER_SAVED + 2 * i), BX);
        }
        set_db(MIXER_SAVED_SET, 1);
    }
    if (dw(MIXER_CALLS))
        for (int i = 0; i < 6; i++)
            mixer_pas_set(levels[i], channels[i]);
}
static void mixer_pas_restore(void)
{
    static const uint8_t channels[4] = {1, 8, 6, 0xd};
    if (db(MIXER_SAVED_SET))
        for (int i = 0; i < 4; i++)
            mixer_pas_set(dw((uint16_t)(MIXER_SAVED + 2 * i)), channels[i]);
}

/* 1151, 116e: card 0x22's registers read, written (through the music port + 2). */
static uint16_t mixer_22_read(uint8_t index)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(2 + cw(MUSIC_PORT));
    out(port, 0xff);
    out(port, index);
    uint8_t value = in((uint16_t)(port + 1));
    out((uint16_t)(port + 1), 0xfe);
    cpu_set_flags(flags);
    return (uint16_t)(index << 8 | value);
}
static void mixer_22_write(uint8_t index, uint8_t value)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(2 + cw(MUSIC_PORT));
    out(port, 0xff);
    out(port, index);
    out((uint16_t)(port + 1), value);
    while (in(port) & 0xc0)
        POLL();
    out(port, 0xfe);
    cpu_set_flags(flags);
}

/* 118d, 11cb: its levels saved and set; put back. */
static void mixer_22_save(void)
{
    set_dw(MIXER_SAVED, mixer_22_read(9));
    set_dw(MIXER_SAVED_2, mixer_22_read(0xa));
    set_dw(MIXER_SAVED_3, mixer_22_read(0xb));
    set_dw(MIXER_SAVED_4, mixer_22_read(0xc));
    set_db(MIXER_SAVED_SET, 1);
    mixer_22_write(9, 0xf0);
    mixer_22_write(0xa, 0xf0);
    mixer_22_write(0xb, 0xb0);
    mixer_22_write(0xc, 0xb0);
}
static void mixer_22_restore(void)
{
    if (db(MIXER_SAVED_SET)) {
        mixer_22_write(9, (uint8_t)dw(MIXER_SAVED));
        mixer_22_write(0xa, (uint8_t)dw(MIXER_SAVED_2));
        mixer_22_write(0xb, (uint8_t)dw(MIXER_SAVED_3));
        mixer_22_write(0xc, (uint8_t)dw(MIXER_SAVED_4));
    }
}

/* 11f3: the music card's mixer levels saved and set. */
static void mixer_save(void)
{
    switch (dw(MUSIC_CARD)) {
    case 0x18: case 0x20:
        mixer_sbpro_save();
        break;
    case 0x19: case 0x21:
        mixer_pas_save();
        break;
    case 0x22:
        mixer_22_save();
        break;
    }
}

/* 1226: put back (its jumps back to 11f3's ret: a poll). */
static void mixer_restore(void)
{
    switch (dw(MUSIC_CARD)) {
    case 0x18: case 0x20:
        mixer_sbpro_restore();
        break;
    case 0x19: case 0x21:
        mixer_pas_restore();
        POLL();
        break;
    case 0x22:
        mixer_22_restore();
        break;
    default:
        POLL();
        break;
    }
}

/* ---- the OPL ---- */

/* 13bc...: the status read 30 times (the chip's delay), the register, 5 reads, the value. */
static void opl_out(uint16_t port, uint8_t reg, uint8_t value)
{
    for (int i = 0x1e; i > 0; i--) {
        in(port);
        if (i > 1)
            POLL();
    }
    out(port, reg);
    for (int i = 0; i < 5; i++)
        in(port);
    out((uint16_t)(port + 1), value);
}

/* 13d2: an OPL register written (kept in OPL_SHADOW). `bank`: 8 the usual (both halves of an
 * OPL3), else an offset from the music port (0: the left half, 2: the right). AX after: the
 * bank and the register. */
static void opl_write(uint8_t bank, uint8_t reg, uint8_t value)
{
    set_db((uint16_t)(OPL_SHADOW + reg), value);
    uint16_t port = 0x388;
    if (!db(OPL3) && dw(MUSIC_CARD) >= 0x18) {
        if (bank == 8) {
            port = cw(MUSIC_PORT);
            for (int i = 0x1e; i > 0; i--) {
                in(port);
                if (i > 1)
                    POLL();
            }
            out(port, reg);
            out((uint16_t)(port + 2), reg);
            for (int i = 0; i < 5; i++)
                in((uint16_t)(port + 2));
            out((uint16_t)(port + 1), value);
            out((uint16_t)(port + 3), value);
            AX = (uint16_t)(bank << 8 | reg);
            return;
        }
        port = (uint16_t)(bank + cw(MUSIC_PORT));
    }
    opl_out(port, reg, value);
    AX = (uint16_t)(bank << 8 | reg);
}

/* 136f: an operator's attenuation to the most (its level register, AL). */
static void opl_silence_operator(uint8_t reg)
{
    DI = reg;
    opl_write(8, reg, (uint8_t)(db((uint16_t)(OPL_SHADOW + reg)) | 0x3f));
}

/* 137e: an operator's attenuation set from a volume (0x3f: loudest). */
static void opl_set_operator_volume(uint8_t reg, uint8_t volume)
{
    DI = reg;
    opl_write(8, reg, (uint8_t)((db((uint16_t)(OPL_SHADOW + reg)) & 0xc0) | (volume ^ 0x3f)));
}

/* 1448: a voice's frequency (fnum and block: the word), keyed on. */
static void opl_set_frequency_on(uint8_t voice, uint16_t frequency)
{
    opl_write(8, (uint8_t)(voice + 0xa0), (uint8_t)frequency);
    opl_write(8, (uint8_t)(voice + 0xb0), (uint8_t)((frequency >> 8) | 0x20));
}

/* 145e: the random numbers. */
static uint16_t random_next(void)
{
    uint16_t value = (uint16_t)(0x9248 + dw(RANDOM));
    value = (uint16_t)(value >> 3 | value << 13);
    set_dw(RANDOM, value);
    return value;
}

/* 12ef: a voice's sweep record (SWEEPS) cleared to `value`. */
static void sweep_reset(int voice, uint16_t value)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    set_db(record, (uint8_t)value);
    set_db((uint16_t)(record + 1), (uint8_t)value);
    set_db((uint16_t)(record + 2), (uint8_t)value);
    set_db((uint16_t)(record + 3), (uint8_t)value);
    set_db((uint16_t)(record + 0x24), (uint8_t)value);
    set_dw((uint16_t)(record + 0x1e), value);
    set_dw((uint16_t)(record + 0x20), value);
    set_dw((uint16_t)(record + 0x22), value);
}

/* 1b48: the countdown and its procedure cleared, no drums. */
static void countdown_clear(void)
{
    AX = 0;
    set_dw(COUNTDOWN, 0);
    set_dw(COUNTDOWN_START, 0);
    set_dw(MUSIC_CALLBACK, 0);
    set_db(DRUM_CHANNEL, 0xff);
}

/* 130f: all silent: the sweeps cleared, every operator's level to the least, the other
 * registers 0x60 to 0xff and 1 to 0x3f to 0 (register 1: 0x20, the waveforms), the countdown
 * cleared, the digitized sounds stopped. AX: digi_stop_all's. */
static void music_reset(void)
{
    AX = 0;
    uint16_t busy = dw(MUSIC_BUSY);
    set_dw(MUSIC_BUSY, 0xffff);
    for (int voice = 8; voice > 0; voice--) {
        sweep_reset(voice, 0);
        if (voice > 1)
            POLL();
    }
    sweep_reset(0, 0);
    for (int reg = 0x4f; reg >= 0x40; reg--) {
        opl_write(8, (uint8_t)reg, 0x3f);
        if (reg > 0x40)
            POLL();
    }
    for (int reg = 0xff; reg >= 0x60; reg--) {
        opl_write(8, (uint8_t)reg, 0);
        if (reg > 0x60)
            POLL();
    }
    for (int reg = 0x3f; reg >= 1; reg--) {
        opl_write(8, (uint8_t)reg, 0);
        if (reg > 1)
            POLL();
    }
    opl_write(8, 1, 0x20);
    countdown_clear();
    {
        uint16_t ds = DS;
        DS = code_segment;
        AX = digi_stop_all();
        DS = ds;
    }
    set_dw(MUSIC_BUSY, busy);
}

/* 1259: the AdLib found (its timer 1 run: the status's bits 0xe0 before 0, after 0xc0) and the
 * music card set up: 0, or 0x41 (not found); silent either way. */
static uint16_t music_initialize(void)
{
    if (cw(MUSIC_CARD_CS) == 0x19)
        out(0xb8a, 0x31);
    opl_out(0x388, 4, 0x60);
    opl_out(0x388, 4, 0x80);
    uint8_t before = in(0x388);
    opl_out(0x388, 2, 0xff);
    opl_out(0x388, 4, 0x21);
    uint8_t after = 0;
    for (int i = 0xc8; i > 0; i--) {
        after = in(0x388);
        if (i > 1)
            POLL();
    }
    opl_out(0x388, 4, 0x60);
    opl_out(0x388, 4, 0x80);
    uint16_t result;
    if ((after & 0xe0) != 0xc0 || (before & 0xe0) != 0) {
        result = 0x41;
    } else {
        uint16_t card = cw(MUSIC_CARD_CS);
        if (card == 0x20 || card == 0x21 || card == 0x22)
            set_db(OPL3, 0xff);
        mixer_save();
        result = 0;
    }
    music_reset();
    return result;
}

/* 146f: a voice's sweep counted down: its base moved on a step; at its end, the voice keyed off. */
static void sweep_step(int voice)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    if (!db((uint16_t)(record + 0x24)))
        return;
    set_db(SWEEPING, 1);
    set_dw((uint16_t)(record + 0x20), (uint16_t)(dw((uint16_t)(record + 0x20)) + dw((uint16_t)(record + 0x22))));
    uint8_t left = (uint8_t)(db((uint16_t)(record + 0x24)) - 1);
    set_db((uint16_t)(record + 0x24), left);
    if (!left) {
        opl_write(8, (uint8_t)(voice + 0xa0), 0);
        opl_write(8, (uint8_t)(voice + 0xb0), 0);
    }
}

/* 14fe: a sweeping voice's frequency: its base and random bits of its mask. */
static void sweep_play(int voice)
{
    uint16_t record = dw((uint16_t)(SWEEPS + 2 * voice));
    if (!db((uint16_t)(record + 0x24)))
        return;
    uint16_t frequency = (uint16_t)((random_next() & dw((uint16_t)(record + 0x1e))) + dw((uint16_t)(record + 0x20)));
    opl_set_frequency_on((uint8_t)voice, frequency);
}

/* 152b: service calls wanted (the timer then calls sweeps_play at its rate). */
static void service_want(void)
{
    if (dw(SERVICE_WANTED) != 1) {
        set_dw(SERVICE_WANTED, 1);
        set_dw(TICK_RESULT, 1);
    }
}

/* ---- the channels ---- */

/* 1622: a channel started on a track (its score). AX after: 0. */
static void channel_start(uint16_t channel, uint16_t track)
{
    uint16_t busy = dw(MUSIC_BUSY);
    set_dw(MUSIC_BUSY, 0xffff);
    AX = 0;
    for (int i = CHANNEL_SIZE; i > 0; i--) {
        set_db((uint16_t)(channel + CHANNEL_SIZE - i), 0);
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

/* 154b: a sound effect started on one of the three effects' channels: a free one, else one
 * whose track is ending (from the last). AX: 0 if started, else unchanged. */
static void effect_start(uint16_t track)
{
    CX = track;
    uint16_t channel;
    if (!db(channel_address(6)))
        channel = channel_address(6);
    else if (!db(channel_address(7)))
        channel = channel_address(7);
    else if (!db(channel_address(8)))
        channel = channel_address(8);
    else if (db((uint16_t)(channel_address(8) + CH_ENDING)) == 0xff) {
        POLL();
        channel = channel_address(8);
    } else if (db((uint16_t)(channel_address(7) + CH_ENDING)) == 0xff) {
        POLL();
        channel = channel_address(7);
    } else if (db((uint16_t)(channel_address(6) + CH_ENDING)) == 0xff) {
        POLL();
        channel = channel_address(6);
    } else
        return;
    channel_start(channel, track);
}

/* 1656: a channel faded out to silence: its volume slides down every tick, then NO_TRACK. */
static void channel_fade(uint16_t channel)
{
    set_dw((uint16_t)(channel + CH_AT), NO_TRACK);
    set_db((uint16_t)(channel + CH_SLIDE), 0xff);
    set_db((uint16_t)(channel + CH_SLIDE_PERIOD), 1);
    set_db((uint16_t)(channel + CH_SLIDE_COUNT), 1);
}

/* 1666: the music's channels faded; 168f: the effects', the digitized sounds stopped. */
static void music_fade(void)
{
    CX = NO_TRACK;
    for (int i = 0; i < MUSIC_CHANNELS; i++)
        channel_fade(channel_address(i));
}
static void effects_fade(void)
{
    CX = NO_TRACK;
    for (int i = MUSIC_CHANNELS; i < ALL_CHANNELS; i++)
        channel_fade(channel_address(i));
    uint16_t ds = DS;
    DS = code_segment;
    AX = digi_stop_all();
    DS = ds;
}

/* 16ab: paused: the sweeps held, every voice's carrier silent. AX: 0x0855. */
static void music_pause(void)
{
    set_dw(MUSIC_BUSY, 0xffff);
    for (int i = 0; i < ALL_CHANNELS; i++)
        set_db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT), db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT + 1)));
    for (int i = 0; i < ALL_CHANNELS; i++)
        set_db((uint16_t)(channel_address(i) + CH_SWEEP_LEFT), 0);
    uint16_t di = DI;
    static const uint8_t carriers[9] = {0x43, 0x44, 0x45, 0x4b, 0x4c, 0x4d, 0x53, 0x54, 0x55};
    for (int i = 0; i < 9; i++)
        opl_silence_operator(carriers[i]);
    DI = di;
}

/* 1734: resumed: the music's carriers' volumes back, the sweeps going on. */
static void music_resume(void)
{
    uint16_t di = DI;
    static const uint8_t carriers[6] = {0x43, 0x44, 0x45, 0x4b, 0x4c, 0x4d};
    for (int i = 0; i < MUSIC_CHANNELS; i++) {
        DI = channel_address(i);
        opl_set_operator_volume(carriers[i], db((uint16_t)(channel_address(i) + CH_VOLUME)));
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
    DI = di;
}

/* 1822: a channel whose track is ending: stopped at once if its volume slid down to 0x80 to
 * 0xc0, else faded out. */
static void channel_end_check(uint16_t channel)
{
    if (!db(channel) || !db((uint16_t)(channel + CH_ENDING)))
        return;
    uint8_t slide = db((uint16_t)(channel + CH_VOLUME_SLIDE));
    if (slide >= 0x80 && slide <= 0xc0) {
        CX = NO_TRACK;
        set_dw((uint16_t)(channel + CH_AT), NO_TRACK);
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

/* 17ef */
static void channels_end_check(void)
{
    for (int i = 0; i < ALL_CHANNELS; i++)
        channel_end_check(channel_address(i));
}

/* 1858: a playing channel's track marked as ending (any command may take it). */
static void channel_mark_ending(uint16_t channel)
{
    if (db(channel)) {
        set_db((uint16_t)(channel + CH_ENDING), 0xff);
        set_dw((uint16_t)(channel + CH_TRACK), 0xffff);
    }
}

/* 1864: the music's tracks ending; 188c: the effects'. AX: 0xffff. */
static void music_end(void)
{
    AX = 0xffff;
    for (int i = 0; i < MUSIC_CHANNELS; i++)
        channel_mark_ending(channel_address(i));
}
static void effects_end(void)
{
    AX = 0xffff;
    for (int i = MUSIC_CHANNELS; i < ALL_CHANNELS - 1; i++)
        channel_mark_ending(channel_address(i));
    POLL();
    channel_mark_ending(channel_address(ALL_CHANNELS - 1));
}
/* 18a0 */
static void all_end(void)
{
    music_end();
    effects_end();
}

/* 18a7, 18cd: whether any channel plays (AX: the channels' CH_LEFT or'ed). */
static uint16_t channels_playing(int count)
{
    uint8_t any = 0;
    for (int i = 0; i < count; i++)
        any |= db(channel_address(i));
    return any;
}

/* 18e7: a music channel playing the track. */
static int music_playing_track(uint16_t track)
{
    for (int i = 0; i < MUSIC_CHANNELS; i++)
        if (db(channel_address(i)) && dw((uint16_t)(channel_address(i) + CH_TRACK)) == track)
            return 1;
    return 0;
}

/* 1937: the channel playing the track, or 0. */
static uint16_t channel_playing_track(uint16_t track)
{
    for (int i = 0; i < ALL_CHANNELS; i++)
        if (db(channel_address(i)) && dw((uint16_t)(channel_address(i) + CH_TRACK)) == track)
            return channel_address(i);
    return 0;
}

/* ---- a channel's step (the current one: CURRENT_CHANNEL, its voice CHANNEL_INDEX) ---- */

static uint16_t current(void) { return dw(CURRENT_CHANNEL); }
static uint8_t cur_b(int field) { return db((uint16_t)(current() + field)); }
static void set_cur_b(int field, uint8_t v) { set_db((uint16_t)(current() + field), v); }
static uint16_t cur_w(int field) { return dw((uint16_t)(current() + field)); }
static void set_cur_w(int field, uint16_t v) { set_dw((uint16_t)(current() + field), v); }
static void advance(uint16_t n) { set_cur_w(CH_AT, (uint16_t)(cur_w(CH_AT) + n)); }
static uint8_t channel_voice(void) { return db(CHANNEL_INDEX); }
static uint8_t operator_offset(int which)
{
    int8_t index = (int8_t)db((uint16_t)(VOICE_OPERATORS + channel_voice() * 2 + which));
    return db((uint16_t)(OPERATOR_OFFSETS + index));
}

/* 1d86: a digitized sound for the score (unless the digitized part is off or the track ending). */
static void score_digitized(uint16_t sound)
{
    if (dw(DIGI_RESULT))
        return;
    if (db((uint16_t)(current() + CH_ENDING)))
        return;
    uint16_t ds = DS;
    DS = code_segment;
    AX = digi_play(sound);
    DS = ds;
}

static int clamp63(int value) { return value < 0 ? 0 : value > 0x3f ? 0x3f : value; }

/* 1db2: the voice's volume (CH_VOLUME and the slide) on its carrier, and on its modulator when
 * the instrument adds them; on an OPL3 card, balanced between its halves. */
static void channel_set_volume(void)
{
    int volume = (int16_t)(db((uint16_t)(current() + CH_VOLUME)) + (int8_t)cur_b(CH_VOLUME_SLIDE));
    uint8_t reg = (uint8_t)((int8_t)operator_offset(1) + 0x40);
    uint8_t scaling = db((uint16_t)(OPL_SHADOW + reg)) & 0xc0;
    if ((int16_t)dw(MUSIC_CARD) < 0x18) {
        opl_write(8, reg, (uint8_t)((0x3f - clamp63(volume)) | scaling));
    } else {
        int8_t balance = (int8_t)cur_b(CH_BALANCE);
        int left = clamp63(volume - db((uint16_t)(BALANCE_LEFT + balance)));
        uint8_t left_value = (uint8_t)((0x3f - left) | scaling);
        int right = clamp63(volume - db((uint16_t)(BALANCE_RIGHT - balance)));
        set_cur_b(CH_LEVEL, left_value);
        opl_write(0, reg, left_value);
        opl_write(2, reg, (uint8_t)((0x3f - right) | scaling));
    }
    uint16_t instrument = (uint16_t)(INSTRUMENTS + cur_b(CH_INSTRUMENT) * CHANNEL_SIZE);
    if (db((uint16_t)(instrument + 0xd)))
        return;
    reg = (uint8_t)((int8_t)operator_offset(0) + 0x40);
    scaling = db((uint16_t)(OPL_SHADOW + reg)) & 0xc0;
    volume -= 0x3f - db((uint16_t)(instrument + 6));
    if ((int16_t)dw(MUSIC_CARD) < 0x18) {
        opl_write(8, reg, (uint8_t)((0x3f - clamp63(volume)) | scaling));
    } else {
        int8_t balance = (int8_t)cur_b(CH_BALANCE);
        int left = clamp63(volume - db((uint16_t)(BALANCE_LEFT + balance)));
        uint8_t left_value = (uint8_t)((0x3f - left) | scaling);
        int right = clamp63(volume - db((uint16_t)(BALANCE_RIGHT - balance)));
        opl_write(0, reg, left_value);
        opl_write(2, reg, (uint8_t)((0x3f - right) | scaling));
    }
}

/* 1fde: the voice's frequency for its note (transposed, detuned): fnum and block. */
static void channel_set_frequency(void)
{
    uint8_t voice_reg = (uint8_t)(channel_voice() + 0xa0);
    uint8_t note = (uint8_t)(cur_b(CH_NOTE) + cur_b(CH_TRANSPOSE));
    uint8_t octave = (uint8_t)(note / 12);
    uint16_t fnum = (uint16_t)((int8_t)cur_b(CH_DETUNE) + dw((uint16_t)(FREQUENCIES + (note % 12) * 2)));
    opl_write(8, voice_reg, (uint8_t)fnum);
    uint8_t reg = (uint8_t)(voice_reg + 0x10);
    uint8_t value = (uint8_t)((db((uint16_t)(OPL_SHADOW + reg)) & 0x20) | (fnum >> 8) | (uint8_t)(octave << 2));
    opl_write(8, reg, value);
}

/* 205e: the voice's frequency bent (CH_BEND added to fnum and block). */
static void channel_bend(void)
{
    uint8_t low_reg = (uint8_t)(channel_voice() + 0xa0), high_reg = (uint8_t)(low_reg + 0x10);
    uint16_t frequency = (uint16_t)(((db((uint16_t)(OPL_SHADOW + high_reg)) & 0x1f) << 8) + db((uint16_t)(OPL_SHADOW + low_reg)));
    frequency = (uint16_t)(frequency + (int8_t)cur_b(CH_BEND));
    opl_write(8, low_reg, (uint8_t)frequency);
    opl_write(8, high_reg, (uint8_t)((db((uint16_t)(OPL_SHADOW + high_reg)) & 0x20) | (frequency >> 8)));
}

/* 20ba: a drum note's digitized sound. */
static uint16_t drum_sound(uint8_t note)
{
    return note < 0x25 ? 4 : note < 0x2a ? 3 : note < 0x32 ? 2 : note < 0x37 ? 1 : 0;
}

/* 2183: the voice keyed off. */
static void channel_key_off(void)
{
    uint8_t reg = (uint8_t)(channel_voice() + 0xb0);
    opl_write(8, reg, db((uint16_t)(OPL_SHADOW + reg)) & 0xdf);
}

/* 2103: a note played: on the drums' channel a digitized drum; else the volume, and the
 * frequency keyed on (or the instrument's sweep started). */
static void channel_note_on(void)
{
    if (db(DRUM_CHANNEL) == channel_voice() && !dw(DIGI_RESULT)) {
        score_digitized(drum_sound(cur_b(CH_VOLUME)));
        return;
    }
    channel_set_volume();
    uint16_t instrument = (uint16_t)(INSTRUMENTS + cur_b(CH_INSTRUMENT) * CHANNEL_SIZE);
    set_cur_b(CH_SWEEP_LEFT, db((uint16_t)(instrument + 0xe)));
    if (cur_b(CH_SWEEP_LEFT)) {
        service_want();
        return;
    }
    channel_set_frequency();
    uint8_t reg = (uint8_t)(channel_voice() + 0xb0);
    opl_write(8, reg, (uint8_t)(db((uint16_t)(OPL_SHADOW + reg)) | 0x20));
}

static uint8_t at_least_one(uint8_t value, uint8_t bit) { return value >= 1 ? bit : 0; }

/* 21a8: an operator's registers from an instrument's half (INSTRUMENT_AT, INSTRUMENT_OPERATOR). */
static void instrument_write_operator(void)
{
    opl_write(8, 0xbd, (uint8_t)(at_least_one(db(RHYTHM_DEPTH_A), 0x80) | at_least_one(db(RHYTHM_DEPTH_V), 0x40) |
                                 (db(OPL_SHADOW_BD) & 0x3f)));
    opl_write(8, 8, at_least_one(db(NOTE_SELECT), 0x40));
    uint16_t at = dw(INSTRUMENT_AT);
    uint8_t op = (uint8_t)dw(INSTRUMENT_OPERATOR);
    opl_write(8, (uint8_t)(dw(INSTRUMENT_VOICE) + 0xc0),
              (uint8_t)((db((uint16_t)(at + 0xd)) == 0 ? 1 : 0) | db((uint16_t)(at + 0xa)) << 1));
    opl_write(8, (uint8_t)(op + 0x60), (uint8_t)((db((uint16_t)(at + 1)) & 0xf) | db(at) << 4));
    opl_write(8, (uint8_t)(op + 0x80), (uint8_t)(db((uint16_t)(at + 2)) << 4 | (db((uint16_t)(at + 3)) & 0xf)));
    opl_write(8, (uint8_t)(op + 0x20),
              (uint8_t)(at_least_one(db((uint16_t)(at + 0xb)), 0x80) + at_least_one(db((uint16_t)(at + 5)), 0x10) +
                        at_least_one(db((uint16_t)(at + 4)), 0x20) + at_least_one(db((uint16_t)(at + 0xc)), 0x40) +
                        (db((uint16_t)(at + 9)) & 0xf)));
    opl_write(8, (uint8_t)(op + 0xe0), db((uint16_t)(at + 8)) & 3);
}

/* 22c5: the channel's instrument (CH_INSTRUMENT) set on its voice. */
static void channel_set_instrument(void)
{
    int16_t first = (int8_t)operator_offset(1);
    set_dw(INSTRUMENT_OPERATOR, (uint16_t)first);
    opl_write(8, (uint8_t)(first + 0x80), 0xff);
    opl_write(8, (uint8_t)(dw(INSTRUMENT_OPERATOR) + 0x40), 0x3f);
    int16_t second = (int8_t)operator_offset(0);
    set_dw(INSTRUMENT_OPERATOR, (uint16_t)second);
    opl_write(8, (uint8_t)(second + 0x80), 0xff);
    opl_write(8, (uint8_t)(dw(INSTRUMENT_OPERATOR) + 0x40), 0x3f);
    set_dw(INSTRUMENT_VOICE, channel_voice());
    uint16_t instrument = (uint16_t)(INSTRUMENTS + (uint16_t)(CHANNEL_SIZE * cur_b(CH_INSTRUMENT)));
    set_dw(INSTRUMENT_AT, instrument);
    instrument_write_operator();
    set_dw(INSTRUMENT_AT, (uint16_t)(instrument + 0x16));
    set_dw(INSTRUMENT_OPERATOR, (uint16_t)(int8_t)operator_offset(1));
    instrument_write_operator();
    opl_write(8, (uint8_t)(dw(INSTRUMENT_OPERATOR) + 0x40), (uint8_t)(db((uint16_t)(dw(INSTRUMENT_AT) + 7)) << 6 | 0x3f));
    set_dw(INSTRUMENT_AT, instrument);
    uint8_t reg = (uint8_t)((int8_t)operator_offset(0) + 0x40);
    uint16_t at = dw(INSTRUMENT_AT);
    if (!db((uint16_t)(at + 0xd)))
        opl_write(8, reg, (uint8_t)(db((uint16_t)(at + 7)) << 6 | 0x3f));
    else
        opl_write(8, reg, (uint8_t)(db((uint16_t)(at + 7)) << 6 | (0x3f - db((uint16_t)(at + 6)))));
    set_cur_b(CH_SWEEP_LEFT, db((uint16_t)(dw(INSTRUMENT_AT) + 0xe)));
    set_cur_w(CH_SWEEP_MASK, dw((uint16_t)(dw(INSTRUMENT_AT) + 0x10)));
    set_cur_w(CH_SWEEP_BASE, dw((uint16_t)(dw(INSTRUMENT_AT) + 0x12)));
    set_cur_w(CH_SWEEP_STEP, dw((uint16_t)(dw(INSTRUMENT_AT) + 0x14)));
}

/* The score's bytes: SCORE_AT moved on and the byte there. */
static uint8_t score_next(void)
{
    uint16_t at = (uint16_t)(dw(SCORE_AT) + 1);
    set_dw(SCORE_AT, at);
    return db(at);
}
/* 244a: the word after the instruction (SCORE_AT moved on two). */
static uint16_t score_word(void)
{
    uint8_t low = score_next();
    uint8_t high = score_next();
    return (uint16_t)(low | high << 8);
}
static uint8_t variable(int8_t index) { return db((uint16_t)(SCORE_VARIABLES + index)); }
static void set_variable(int8_t index, uint8_t value) { set_db((uint16_t)(SCORE_VARIABLES + index), value); }

/* The division of the score's instructions 0xdb, 0xdd (by a variable) and 0xdc, 0xde (by a
 * number): the processor's divide error by 0 (the program ends). */
static int score_divide(uint16_t dividend, uint16_t divisor, int byte, uint8_t *quotient, uint8_t *remainder)
{
    if (!divisor || (byte && dividend / divisor > 0xff)) {
        AX = dividend;
        cpu_int(0);
        return 0;
    }
    *quotient = (uint8_t)(dividend / divisor);
    *remainder = (uint8_t)(dividend % divisor);
    return 1;
}

/* A call of the score's (instruction 0xc4): the driver's procedures at 3604, 3812. */
static void score_call(uint16_t procedure)
{
    if (procedure == SCORE_CALL_SWITCH_TEMPO) {
        /* 3604: the byte at 150d switched between 0x10 and 0x18 */
        uint8_t value = db(0x150d) == 0x10 ? 0x18 : 0x10;
        set_db(0x150d, value);
    } else if (procedure == SCORE_CALL_SWAP_NOTES) {
        /* 3812: two notes (0x1f, 0x22) of a score put in a random order */
        uint8_t first = 0x1f, second = 0x22;
        if (random_next() & 4) {
            first = 0x22;
            second = 0x1f;
        }
        set_db(0x3d67, first);
        set_db(0x3d92, second);
        set_db(0x3d6b, second);
        set_db(0x3d96, first);
    } else {
        static int told;
        if (!told++)
            fprintf(stderr, "recol: the AdLib driver's score calls %04x, which has no C (ignored)\n", procedure);
    }
}

/* 2470, the score's instructions (0xbe to 0xff), one: 1 to go on to the next, 0 when a note or a
 * rest follows (at CH_AT). */
static int score_instruction(uint8_t code)
{
    uint16_t at;
    switch (code) {
    case 0xbe: /* 2575 */
        set_dw(TEMPO_COUNT, (uint16_t)(int8_t)score_next());
        set_db(SCORE_COUNT, 0);
        set_db(TEMPO_A, 0);
        advance(2);
        break;
    case 0xbf: /* 2596 */
        set_db(TEMPO_A, (uint8_t)(score_next() - 1));
        advance(2);
        set_db(SCORE_COUNT, 0);
        break;
    case 0xc0: { /* 25b5: the bar */
        uint8_t c = db(TEMPO_C), bar = db(SCORE_BAR);
        set_db(TEMPO_C, score_next());
        set_db(SCORE_BAR, score_next());
        if (db(TEMPO_C) != c || db(SCORE_BAR) != bar) {
            uint8_t count = (uint8_t)(db(SCORE_BEAT) * db(SCORE_BAR));
            set_db(TEMPO_B, count);
            set_db(SCORE_COUNT, count);
            set_db(TEMPO_A, 1);
            set_dw(TEMPO_COUNT, (uint16_t)(dw(TEMPO_COUNT) + 1));
        }
        advance(3);
        break;
    }
    case 0xc1: { /* 2613: the beat */
        set_db(SCORE_BEAT, score_next());
        uint8_t count = (uint8_t)(db(SCORE_BEAT) * db(SCORE_BAR));
        set_db(TEMPO_B, count);
        set_db(SCORE_COUNT, count);
        advance(2);
        break;
    }
    case 0xc2: /* 2638 */
        advance(4);
        break;
    case 0xc3: /* 2643: a digitized sound */
        if (!cur_b(CH_ENDING))
            score_digitized((uint16_t)(int8_t)score_next());
        advance(2);
        break;
    case 0xc4: /* 266d: a call of the driver's */
        score_call(score_word());
        advance(3);
        break;
    case 0xc5: case 0xc6: case 0xc7: case 0xc8: /* 267d...: variable against variable: gosub */
    case 0xcd: case 0xce: case 0xcf: case 0xd0: /* 28cd...: goto */ {
        int8_t a = (int8_t)score_next(), b = (int8_t)score_next();
        uint8_t va = variable(a), vb = variable(b);
        int kind = (code - 0xc5) & 3, taken;
        taken = kind == 0 ? vb < va : kind == 1 ? vb > va : kind == 2 ? vb != va : vb == va;
        if (taken) {
            if (code <= 0xc8)
                set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 5));
            set_cur_w(CH_AT, score_word());
        } else
            advance(5);
        break;
    }
    case 0xc9: case 0xca: case 0xcb: case 0xcc: /* 27a9...: number against variable: gosub */
    case 0xd1: case 0xd2: case 0xd3: case 0xd4: /* 29c5...: goto */ {
        int8_t a = (int8_t)score_next();
        uint16_t number = (uint16_t)(int8_t)score_next();
        uint16_t value = variable(a);
        int kind = (code - 0xc9) & 3, taken;
        if (code >= 0xd1)
            kind = code - 0xd1;
        taken = kind == 0 ? number < value : kind == 1 ? number > value : kind == 2 ? number != value : number == value;
        if (taken) {
            if (code <= 0xcc)
                set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 5));
            set_cur_w(CH_AT, score_word());
        } else
            advance(5);
        break;
    }
    case 0xd5: case 0xd7: case 0xd9: case 0xdf: case 0xe1: case 0xe3: { /* with a variable */
        int8_t a = (int8_t)score_next(), b = (int8_t)score_next();
        uint8_t va = variable(a), vb = variable(b), r;
        r = code == 0xd5 ? va ^ vb : code == 0xd7 ? va | vb : code == 0xd9 ? va & vb : code == 0xdf ? (uint8_t)(vb * va)
            : code == 0xe1 ? (uint8_t)(va - vb) : (uint8_t)(va + vb);
        set_variable(a, r);
        advance(3);
        break;
    }
    case 0xd6: case 0xd8: case 0xda: case 0xe0: case 0xe2: case 0xe4: { /* with a number */
        int8_t a = (int8_t)score_next();
        uint8_t n = score_next(), va = variable(a), r;
        r = code == 0xd6 ? va ^ n : code == 0xd8 ? va | n : code == 0xda ? va & n : code == 0xe0 ? (uint8_t)(n * va)
            : code == 0xe2 ? (uint8_t)(va - n) : (uint8_t)(va + n);
        set_variable(a, r);
        advance(3);
        break;
    }
    case 0xdb: case 0xdd: { /* 2ba8, 2c0c: modulo, divided by a variable */
        int8_t a = (int8_t)score_next(), b = (int8_t)score_next();
        uint8_t quotient, remainder;
        if (!score_divide(variable(a), variable(b), 1, &quotient, &remainder))
            return 1;
        set_variable(a, code == 0xdb ? remainder : quotient);
        advance(3);
        break;
    }
    case 0xdc: case 0xde: { /* 2bda, 2c3e: by a number */
        int8_t a = (int8_t)score_next();
        uint16_t n = (uint16_t)(int8_t)score_next();
        uint8_t quotient, remainder;
        if (!score_divide(variable(a), n, 0, &quotient, &remainder))
            return 1;
        set_variable(a, code == 0xdc ? remainder : quotient);
        advance(3);
        break;
    }
    case 0xe5: case 0xe6: { /* 2d6b, 2d87 */
        int8_t a = (int8_t)score_next();
        set_variable(a, (uint8_t)(variable(a) + (code == 0xe5 ? -1 : 1)));
        advance(2);
        break;
    }
    case 0xe7: { /* 2da3: a variable written into the score */
        int8_t a = (int8_t)score_next();
        at = (uint16_t)(dw(SCORE_AT) + 1);
        set_dw(SCORE_AT, at);
        uint8_t value = variable(a);
        set_db((uint16_t)(at + (int8_t)db(at) + 1), value);
        advance(3);
        break;
    }
    case 0xe8: { /* 2dd3 */
        int8_t a = (int8_t)score_next(), b = (int8_t)score_next();
        set_variable(a, variable(b));
        advance(3);
        break;
    }
    case 0xe9: { /* 2dff */
        int8_t a = (int8_t)score_next();
        set_variable(a, score_next());
        advance(3);
        break;
    }
    case 0xea: { /* 2e24: a table's entry (by a variable) written into the score */
        int8_t a = (int8_t)score_next();
        int8_t n = (int8_t)score_next();
        at = (uint16_t)(dw(SCORE_AT) + 1);
        set_dw(SCORE_AT, at);
        uint8_t value = db((uint16_t)(at + variable(a)));
        uint16_t where = (uint16_t)(at + n);
        set_db((uint16_t)(at + (int16_t)((int8_t)db(where) + n) + 1), value);
        advance((uint16_t)(n + 4));
        break;
    }
    case 0xeb: { /* 2e6c: a random number from low to high written into the score */
        int8_t low = (int8_t)score_next(), high = (int8_t)score_next();
        uint16_t range = (uint16_t)(high - low + 1);
        at = (uint16_t)(dw(SCORE_AT) + 1);
        set_dw(SCORE_AT, at);
        random_next();
        uint8_t quotient, remainder;
        if (!score_divide(dw(RANDOM) & 0x7fff, range, 0, &quotient, &remainder))
            return 1;
        uint16_t r = (uint16_t)((dw(RANDOM) & 0x7fff) % range);
        uint8_t value = (uint8_t)((uint8_t)r + (uint8_t)low);
        at = dw(SCORE_AT);
        set_db((uint16_t)(at + (int8_t)db(at) + 1), value);
        advance(4);
        break;
    }
    case 0xec: { /* 2eb6: a random entry of a table written into the score */
        int8_t n = (int8_t)score_next();
        at = (uint16_t)(dw(SCORE_AT) + 1);
        set_dw(SCORE_AT, at);
        random_next();
        uint8_t quotient, remainder;
        if (!score_divide(dw(RANDOM) & 0x7fff, (uint16_t)n, 0, &quotient, &remainder))
            return 1;
        uint16_t r = (uint16_t)((dw(RANDOM) & 0x7fff) % (uint16_t)n);
        uint8_t value = db((uint16_t)(at + r));
        uint16_t where = (uint16_t)(at + n);
        set_db((uint16_t)(at + (int16_t)((int8_t)db(where) + n) + 1), value);
        advance((uint16_t)(n + 3));
        break;
    }
    case 0xed: /* 2efb: skip */
        advance((uint16_t)((int8_t)score_next() + 3));
        break;
    case 0xee: /* 2f13 */
        set_cur_b(CH_TRANSPOSE, score_next());
        advance(2);
        break;
    case 0xef: /* 2f2f: panning */
        set_cur_b(CH_PAN_PERIOD, score_next());
        set_cur_b(CH_PAN_STEP, score_next());
        set_cur_b(CH_PAN_COUNT, 1);
        advance(3);
        break;
    case 0xf0: /* 2f64 */
        set_cur_b(CH_BALANCE, score_next());
        advance(2);
        break;
    case 0xf1: { /* 2f80: the volume's slide set (never louder while ending) */
        int8_t value = (int8_t)((int8_t)score_next() / 2 - 0x32);
        if (cur_b(CH_ENDING)) {
            if ((int8_t)cur_b(CH_VOLUME_SLIDE) > value)
                set_cur_b(CH_VOLUME_SLIDE, (uint8_t)value);
        } else
            set_cur_b(CH_VOLUME_SLIDE, (uint8_t)value);
        advance(2);
        break;
    }
    case 0xf2: /* 2fd2 */
        set_cur_b(CH_DETUNE, score_next());
        advance(2);
        break;
    case 0xf3: /* 2fee: the volume sliding (not while ending) */
        if (!cur_b(CH_ENDING)) {
            set_cur_b(CH_SLIDE_PERIOD, score_next());
            set_cur_b(CH_SLIDE, score_next());
            set_cur_b(CH_SLIDE_COUNT, 1);
        }
        advance(3);
        break;
    case 0xf4: { /* 3030: the volume (never louder while ending) */
        uint16_t value = (uint16_t)(int8_t)((int8_t)score_next() >> 1);
        if (cur_b(CH_ENDING)) {
            if (cur_b(CH_VOLUME) > value)
                set_cur_b(CH_VOLUME, (uint8_t)value);
        } else
            set_cur_b(CH_VOLUME, (uint8_t)value);
        advance(2);
        break;
    }
    case 0xf5: /* 3078 */
        set_cur_b(CH_BEND, score_next());
        advance(2);
        break;
    case 0xf6: /* 3094 */
        set_cur_b(CH_FIXED_HOLD, score_next());
        set_cur_b(CH_RELEASE, 0);
        advance(2);
        break;
    case 0xf7: /* 30b8 */
        set_cur_b(CH_RELEASE, score_next());
        set_cur_b(CH_FIXED_HOLD, 0);
        advance(2);
        break;
    case 0xf8: /* 30dc: the instrument */
        set_cur_b(CH_INSTRUMENT, score_next());
        advance(2);
        channel_set_instrument();
        break;
    case 0xf9: /* 30fb: return */
        if (cur_w(CH_RETURN)) {
            set_cur_w(CH_AT, cur_w(CH_RETURN));
            set_cur_w(CH_RETURN, 0);
        } else
            set_cur_w(CH_AT, (uint16_t)(cur_w(CH_AT) + 1));
        break;
    case 0xfa: { /* 3128: gosub */
        uint16_t to = score_word();
        set_cur_w(CH_RETURN, (uint16_t)(cur_w(CH_AT) + 3));
        set_cur_w(CH_AT, to);
        break;
    }
    case 0xfb: /* 3144: goto */
        set_cur_w(CH_AT, score_word());
        break;
    case 0xfc: { /* 3153: a new start */
        uint16_t to = score_word();
        set_cur_w(CH_START, to);
        set_cur_w(CH_AT, to);
        set_cur_w(CH_INNER_LOOP, to);
        set_cur_w(CH_OUTER_LOOP, to);
        set_cur_w(CH_TRACK, to);
        break;
    }
    case 0xfd: /* 317e: from the start again */
        set_cur_w(CH_START, cur_w(CH_TRACK));
        set_cur_w(CH_AT, cur_w(CH_TRACK));
        set_cur_w(CH_INNER_LOOP, cur_w(CH_TRACK));
        set_cur_w(CH_OUTER_LOOP, cur_w(CH_TRACK));
        set_cur_b(CH_BEND, 0);
        set_cur_b(CH_SLIDE, 0);
        set_cur_b(CH_PAN_STEP, 0);
        set_cur_b(CH_DETUNE, 0);
        set_cur_b(CH_VOLUME_SLIDE, 0);
        set_cur_b(CH_LEVEL, 0);
        set_cur_b(CH_VOLUME, 0);
        set_cur_b(CH_SLIDE_COUNT, 0);
        set_cur_b(CH_PAN_COUNT, 0);
        set_cur_w(CH_INNER_COUNT, 0);
        set_cur_w(CH_OUTER_COUNT, 0);
        set_cur_b(CH_RELEASE, 0);
        if (cur_b(CH_ENDING) != 0xff)
            set_dw(TEMPO_COUNT, 0);
        break;
    case 0xfe: /* 321e: the outer loop: repeated n times (0: ends it) */
        if (!cur_w(CH_OUTER_COUNT)) {
            at = (uint16_t)(dw(SCORE_AT) + 1);
            set_dw(SCORE_AT, at);
            if (!db(at)) {
                advance(2);
                set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
                set_cur_w(CH_OUTER_COUNT, 0);
            } else {
                set_cur_w(CH_OUTER_COUNT, (uint16_t)(int8_t)db(dw(SCORE_AT)));
                set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_OUTER_LOOP));
            }
        } else {
            set_cur_w(CH_OUTER_COUNT, (uint16_t)(cur_w(CH_OUTER_COUNT) - 1));
            if (!cur_w(CH_OUTER_COUNT)) {
                advance(2);
                set_cur_w(CH_OUTER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
            } else
                set_cur_w(CH_AT, cur_w(CH_OUTER_LOOP));
            set_cur_w(CH_INNER_LOOP, cur_w(CH_OUTER_LOOP));
        }
        break;
    case 0xff: /* 32db: the inner loop */
        if (!cur_w(CH_INNER_COUNT)) {
            at = (uint16_t)(dw(SCORE_AT) + 1);
            set_dw(SCORE_AT, at);
            if (!db(at)) {
                advance(2);
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
                set_cur_w(CH_INNER_COUNT, 0);
            } else {
                set_cur_w(CH_INNER_COUNT, (uint16_t)(int8_t)db(dw(SCORE_AT)));
                set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
            }
        } else {
            set_cur_w(CH_INNER_COUNT, (uint16_t)(cur_w(CH_INNER_COUNT) - 1));
            if (!cur_w(CH_INNER_COUNT)) {
                advance(2);
                set_cur_w(CH_INNER_LOOP, cur_w(CH_AT));
            } else
                set_cur_w(CH_AT, cur_w(CH_INNER_LOOP));
        }
        break;
    }
    return 1;
}

/* 2470: the current channel's tick: the note counted down (released when its hold ends); at its
 * end the score read on (its instructions) to the next note or rest; then the bend, the slides. */
static void channel_step(void)
{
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
            set_dw(SCORE_AT, at);
            uint8_t code = db(at);
            if (!(code & 0x80) || (int8_t)code <= (int8_t)0xbd)
                break;
            score_instruction(code);
            POLL();
        }
        /* 3367: a note (and its length), or a rest */
        uint16_t at = cur_w(CH_AT);
        set_dw(SCORE_AT, at);
        set_cur_b(CH_NOTE, db(at));
        set_dw(SCORE_AT, (uint16_t)(at + 1));
        set_cur_b(CH_LEFT, db((uint16_t)(at + 1)));
        set_dw(SCORE_AT, (uint16_t)(at + 2));
        advance(2);
        if (cur_b(CH_NOTE) && cur_b(CH_LEFT)) {
            if (cur_b(CH_FIXED_HOLD))
                set_cur_b(CH_HOLD, cur_b(CH_FIXED_HOLD));
            else
                set_cur_b(CH_HOLD, (uint8_t)(cur_b(CH_LEFT) - cur_b(CH_RELEASE)));
            channel_note_on();
        } else
            channel_key_off();
    }
    /* 33de */
    if (cur_b(CH_BEND))
        channel_bend();
    {
        int changed = 0;
        if (cur_b(CH_SLIDE_COUNT) || cur_b(CH_PAN_COUNT)) {
            set_cur_b(CH_SLIDE_COUNT, (uint8_t)(cur_b(CH_SLIDE_COUNT) - 1));
            if (!cur_b(CH_SLIDE_COUNT)) {
                set_cur_b(CH_SLIDE_COUNT, cur_b(CH_SLIDE_PERIOD));
                if (cur_b(CH_SLIDE)) {
                    set_cur_b(CH_VOLUME_SLIDE, (uint8_t)(cur_b(CH_VOLUME_SLIDE) + cur_b(CH_SLIDE)));
                    changed = 1;
                }
            }
            set_cur_b(CH_PAN_COUNT, (uint8_t)(cur_b(CH_PAN_COUNT) - 1));
            if (!cur_b(CH_PAN_COUNT)) {
                set_cur_b(CH_PAN_COUNT, cur_b(CH_PAN_PERIOD));
                if (cur_b(CH_PAN_STEP)) {
                    set_cur_b(CH_BALANCE, (uint8_t)(cur_b(CH_BALANCE) + cur_b(CH_PAN_STEP)));
                    changed = 1;
                }
            }
        }
        if (changed)
            channel_set_volume();
    }
next:
    set_db(CHANNEL_INDEX, (uint8_t)(db(CHANNEL_INDEX) + 1));
}

/* 3492: the nine channels' step. */
static void channels_step(void)
{
    set_db(CHANNEL_INDEX, 0);
    for (int i = 0; i < ALL_CHANNELS; i++) {
        set_dw(CURRENT_CHANNEL, channel_address(i));
        channel_step();
    }
}

static void callback_run(uint16_t procedure);

/* 1b20: the countdown: at its end its procedure run (once). */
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

/* 14a9: the tick: the channels stepped (unless busy), the sweeps counted down; when none sweeps
 * any more, service calls no longer wanted (TICK_RESULT -1). */
static void music_tick(void)
{
    if (dw(MUSIC_BUSY))
        return;
    uint16_t es = ES, si = SI, di = DI, bp = BP;
    random_next();
    set_cw(TICKS, (uint16_t)(cw(TICKS) + 1));
    set_dw(TICK_COUNT, (uint16_t)(dw(TICK_COUNT) + 1));
    countdown_step();
    channels_step();
    channels_end_check();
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

/* 151f: the service: the sweeping voices' frequencies. */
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
 * (STEP_DRUMS: DRUM_CHANNEL set), the last by a jump (a poll). */
enum { PRELUDE_NONE, PRELUDE_MUSIC_END, PRELUDE_ALL_END, PRELUDE_RESET, PRELUDE_VARIABLE_MUSIC_END };
enum { STEP_DRUMS = 0x100 };

/* A step: its channel (0 to 8) and track, or STEP_DRUMS with the drums' channel. */
typedef struct {
    uint16_t channel, track;
} Step;
#define S(c, t) {c, t}
#define DRUMS(n) {STEP_DRUMS, n}
typedef struct {
    uint8_t prelude, last_by_jump;
    Step steps[10];
} Music;

static const Music music_2a = {PRELUDE_MUSIC_END, 1, {S(0, 0x312), S(1, 0x332), S(2, 0x341), S(3, 0x357), DRUMS(4), S(4, 0x360), S(5, 0x56c)}};
static const Music music_20 = {PRELUDE_MUSIC_END, 0, {S(0, 0xaa2), S(1, 0xb36), S(2, 0xc42), S(3, 0xc4f), S(4, 0xc6b), S(5, 0xc87)}};
static const Music music_22 = {PRELUDE_MUSIC_END, 0, {S(0, 0x13e8), S(1, 0x1512), S(2, 0x151b), S(3, 0x1524), S(4, 0x15d3)}};
static const Music music_24 = {PRELUDE_MUSIC_END, 0, {S(0, 0x176e), S(1, 0x177a), S(2, 0x18fd), S(3, 0x196b), S(4, 0x1ac3), S(5, 0x1b95)}};
static const Music music_3d = {PRELUDE_MUSIC_END, 0, {S(0, 0x1b9c), S(1, 0x1c28), DRUMS(2), S(2, 0x1c33), S(3, 0x1d54), S(4, 0x1d4d)}};
static const Music music_29 = {PRELUDE_MUSIC_END, 1, {S(0, 0x1dee), S(1, 0x1e8d), S(2, 0x1e9a), S(3, 0x1ea9), DRUMS(4), S(4, 0x1eb8)}};
static const Music music_28 = {PRELUDE_MUSIC_END, 1, {S(0, 0x2008), S(1, 0x206d), S(2, 0x2087), DRUMS(3), S(3, 0x2090), S(4, 0x2258), S(5, 0x2261)}};
static const Music music_2c = {PRELUDE_MUSIC_END, 1, {S(0, 0x24a2), S(1, 0x2543), S(2, 0x254e), S(3, 0x25da), DRUMS(4), S(4, 0x25e5), S(5, 0x2688)}};
static const Music music_2d = {PRELUDE_MUSIC_END, 1, {S(0, 0x2784), S(1, 0x28b7), S(2, 0x28c4), DRUMS(3), S(3, 0x28d1), S(4, 0x29c7), S(5, 0x29e9)}};
static const Music music_32 = {PRELUDE_MUSIC_END, 0, {S(0, 0x2a66), S(1, 0x2b7d), S(2, 0x2c0b), S(4, 0x2c12), S(5, 0x2c61)}};
static const Music music_second = {PRELUDE_RESET, 0, {S(0, 0x2c7a), S(1, 0x2ed6), S(2, 0x313d), S(3, 0x3224), S(4, 0x337e)}};
static const Music music_first = {PRELUDE_RESET, 0, {S(0, 0x2cdb), S(1, 0x2f6d), S(2, 0x3140), S(3, 0x3227), S(4, 0x3381)}};
static const Music music_26 = {PRELUDE_ALL_END, 0, {S(0, 0x358c), S(1, 0x35f0), S(2, 0x36ca), S(3, 0x3a42), S(4, 0x3b10), S(5, 0x3ba6)}};
static const Music music_27 = {PRELUDE_MUSIC_END, 0, {S(0, 0x3e8b), S(1, 0x3e7e), S(2, 0x4185), S(3, 0x4178)}};
static const Music music_33 = {PRELUDE_MUSIC_END, 0, {S(0, 0x4292), S(1, 0x4321), S(2, 0x4326), S(3, 0x4328)}};
static const Music music_2e = {PRELUDE_VARIABLE_MUSIC_END, 1, {S(0, 0x4344), S(1, 0x4440), S(2, 0x4449), S(3, 0x4456), S(4, 0x4463), DRUMS(5), S(5, 0x446c)}};
static const Music music_2f = {PRELUDE_MUSIC_END, 1, {S(0, 0x45c8), S(1, 0x46a6), S(2, 0x46af), S(3, 0x46bc), DRUMS(4), S(4, 0x46c9)}};
static const Music music_31 = {PRELUDE_MUSIC_END, 1, {S(0, 0x4804), S(1, 0x486b), S(2, 0x4878), S(3, 0x4883), S(4, 0x488e), DRUMS(5), S(5, 0x4899)}};
static const Music music_23 = {PRELUDE_MUSIC_END, 0, {S(0, 0x4a26), S(1, 0x4acc), S(2, 0x4b2c), S(3, 0x4b35), S(4, 0x4c11), S(5, 0x4d11)}};
static const Music music_21 = {PRELUDE_MUSIC_END, 0, {S(0, 0x4da0), S(1, 0x4fdd), S(2, 0x5065), S(3, 0x5117), S(4, 0x536b)}};
static const Music music_37 = {PRELUDE_MUSIC_END, 0, {S(0, 0x5d16), S(1, 0x5e74), S(2, 0x6022), S(3, 0x60b2), S(4, 0x614d), S(5, 0x6237)}};
static const Music music_39 = {PRELUDE_MUSIC_END, 0, {S(0, 0x656c), S(1, 0x67bc), S(2, 0x6885), S(3, 0x6a09), S(4, 0x6bc3)}};
static const Music music_38 = {PRELUDE_MUSIC_END, 0, {S(0, 0x6bea), S(1, 0x6d1b), S(2, 0x6e1c), S(3, 0x705c), S(4, 0x715e), S(5, 0x723a)}};
static const Music music_35 = {PRELUDE_MUSIC_END, 0, {S(0, 0x7452), S(1, 0x7477), S(2, 0x74d9), S(3, 0x7505)}};
static const Music music_3b = {PRELUDE_MUSIC_END, 0, {S(0, 0x7566), S(1, 0x765e), S(2, 0x7771), S(4, 0x77ec), S(5, 0x77ef)}};
static const Music music_3a = {PRELUDE_MUSIC_END, 0, {S(0, 0x77f2), S(1, 0x7819), S(2, 0x783b), S(3, 0x7887), S(4, 0x78bb)}};
static const Music music_3f = {PRELUDE_MUSIC_END, 0, {S(0, 0x79d2), S(1, 0x79f3), S(2, 0x7a0f), S(3, 0x7a2b)}};
static const Music music_8025 = {PRELUDE_ALL_END, 0, {S(0, 0x7a48), S(1, 0x7a6b), S(2, 0x7a91)}};
static const Music music_8024 = {PRELUDE_ALL_END, 0, {S(0, 0x7ade), S(1, 0x7af7), S(2, 0x7b0d)}};
static const Music music_36 = {PRELUDE_MUSIC_END, 0, {S(0, 0x7b24), S(1, 0x7bcc), S(2, 0x7beb), S(3, 0x7bfe), S(4, 0x7c11), S(5, 0x7c88)}};
static const Music music_3e = {PRELUDE_MUSIC_END, 0, {S(0, 0x7cb0), S(1, 0x7cd2), S(2, 0x7cee), S(3, 0x7cfe), S(4, 0x7d14)}};
static const Music music_8022 = {PRELUDE_ALL_END, 0, {S(0, 0x7d2c), S(1, 0x7d6c), S(2, 0x7d8c), S(3, 0x7dac)}};
static const Music music_8023 = {PRELUDE_MUSIC_END, 0, {S(0, 0x7dce), S(1, 0x7dfd), S(2, 0x7e1f), S(3, 0x7e43)}};
static const Music music_8021 = {PRELUDE_ALL_END, 0, {S(0, 0x7e6a), S(1, 0x7ebb), S(2, 0x7ee9), S(3, 0x7f27)}};
static const Music music_8020 = {PRELUDE_MUSIC_END, 0, {S(0, 0x7f6c), S(1, 0x7f9b), S(2, 0x7fbf), S(3, 0x7fe1)}};
/* 356b and 35b6: eight channels, with a countdown of 0x30 ticks */
static const Music music_8026 = {PRELUDE_NONE, 0, {S(0, 0xdc5), S(1, 0xe58), S(2, 0xf72), S(3, 0x101b), S(4, 0x1099), S(5, 0x1139), S(6, 0x11ce), S(7, 0x1270)}};
static const Music music_34 = {PRELUDE_ALL_END, 0, {S(0, 0xd62), S(1, 0xe38), S(2, 0xf35), S(3, 0xfdc), S(4, 0x108f), S(5, 0x110c), S(6, 0x11a1), S(7, 0x1256)}};
#undef S
#undef DRUMS

static void music_play(const Music *music)
{
    switch (music->prelude) {
    case PRELUDE_VARIABLE_MUSIC_END:
        set_db(SCORE_VARIABLES, 0);
        music_end();
        break;
    case PRELUDE_MUSIC_END:
        music_end();
        break;
    case PRELUDE_ALL_END:
        all_end();
        break;
    case PRELUDE_RESET:
        music_reset();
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
        CX = step->track;
        channel_start(channel_address(step->channel), step->track);
    }
}

/* The procedures of MUSIC_CALLBACK (37c3, 37ea). */
static void callback_run(uint16_t procedure)
{
    if (procedure == CALLBACK_RESTART_SECOND)
        music_play(&music_second);
    else if (procedure == CALLBACK_RESTART_FIRST)
        music_play(&music_first);
    else {
        static int told;
        if (!told++)
            fprintf(stderr, "recol: the AdLib driver's countdown calls %04x, which has no C (ignored)\n", procedure);
    }
}

/* 3780 (0x25): the tracks of 0x8026's or 0x34's music go on after their countdown (with
 * another); otherwise those started. */
static void music_25(void)
{
    if (dw(COUNTDOWN) && (AX = channels_playing(MUSIC_CHANNELS)) != 0) {
        if (channel_playing_track(0xd62) || channel_playing_track(0xdc5))
            set_dw(MUSIC_CALLBACK, CALLBACK_RESTART_FIRST);
        else
            set_dw(MUSIC_CALLBACK, CALLBACK_RESTART_SECOND);
        return;
    }
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0xc0);
    set_dw(COUNTDOWN_START, 0xc0);
    music_play(&music_second);
}

/* 3552 (0x8026): unless its track 0xd62 plays (0xf72 not yet reached), the music with the
 * countdown. */
static void music_with_countdown(void)
{
    if (channel_playing_track(0xd62) && dw((uint16_t)(channel_address(2) + CH_AT)) < 0xf72)
        return;
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0x30);
    set_dw(COUNTDOWN_START, 0x30);
    music_play(&music_8026);
}

/* 35b6 (0x34) */
static void music_with_countdown_2(void)
{
    set_dw(MUSIC_CALLBACK, 0);
    set_dw(COUNTDOWN, 0x30);
    set_dw(COUNTDOWN_START, 0x30);
    music_play(&music_34);
}

/* 39b8 (0x39): unless it already plays. */
static void music_39_once(void)
{
    if (music_playing_track(0x656c)) {
        AX = 0x39bf;    /* (the original's return address, popped into AX) */
        return;
    }
    music_play(&music_39);
}

/* 3a84 (0x3c): four channels of random notes. */
static void music_random(void)
{
    music_end();
    static const uint16_t tracks[3] = {0x7998, 0x799f, 0x79a6};
    static const uint8_t bases[3] = {0xe, 0x1c, 0x2a};
    for (int i = 0; i < 3; i++) {
        uint16_t value = (uint16_t)((random_next() & 7) + bases[i]);
        set_db((uint16_t)(tracks[i] + 1), (uint8_t)value);
        CX = tracks[i];
        channel_start(channel_address(i), tracks[i]);
    }
    POLL();
    channel_start(channel_address(3), 0x79aa);
}

/* 1bf6: an effect's digitized sound, if the digitized part plays and no music has drums: 1 if
 * started (the effect's FM sound is then not played). AX: digi_play's, or the original's
 * return address when started. */
static int effect_digitized(uint16_t sound, uint16_t return_address)
{
    AX = sound;
    if (dw(DIGI_RESULT) || db(DRUM_CHANNEL) != 0xff)
        return 0;
    uint16_t ds = DS;
    DS = code_segment;
    AX = digi_play(sound);
    DS = ds;
    if (AX)
        return 0;
    AX = return_address;
    return 1;
}

/* The sound effects (0x40 to 0x5d): a digitized sound (-1: none), else FM tracks on the
 * effects' channels (none: 0); the last by a jump (a poll) unless `by_call`. The original's
 * address of each, for the return address (+6) 1bf6 leaves in AX. */
typedef struct {
    uint16_t address;
    int16_t sound;
    uint16_t tracks[3];
    uint8_t by_call;
} Effect;
static const Effect effects[0x1e] = {
    {0x1c50, 0x1f, {0x136}, 0}, {0x1c44, 0x20, {0x140}, 0}, {0x1c74, 0x1e, {0x18a}, 0}, {0x1c80, 0x1b, {0x196}, 0},
    {0x1c68, 0x12, {0x14a}, 0}, {0x1c5c, 0x11, {0x154}, 0}, {0x1c8c, -1, {0x120}, 0}, {0x1c92, -1, {0x12c}, 0},
    {0x1c14, 0x1d, {0x160}, 0}, {0x1c20, 0x22, {0x16a}, 0}, {0x1c2c, 0x1c, {0x174}, 0}, {0x1c38, 0x21, {0x17e}, 0},
    {0x1c98, 0xe, {0x1b2, 0x1d6, 0x1c4}, 1}, {0x1cb4, 0xa, {0}, 0}, {0x1cbb, 6, {0}, 0}, {0x1cc2, 0xb, {0x1d6, 0x1c4}, 0},
    {0x1cd6, 7, {0x1b2}, 0}, {0x1cf0, 5, {0x1b2, 0x1d6, 0x1c4}, 0}, {0x1d1f, 0xc, {0}, 0}, {0x1d26, 0x13, {0}, 0},
    {0x1d2d, 0xd, {0}, 0}, {0x1d34, 0x14, {0x22e}, 0}, {0x1d41, 9, {0x1f2, 0x206, 0x21a}, 0}, {0x1d5c, 0x10, {0x23e}, 0},
    {0x1d69, 0x15, {0}, 0}, {0x1d70, -1, {0x1a4}, 0}, {0x1d7e, -1, {0x1a0}, 0}, {0x1d0b, 0x16, {0x1d6, 0x1c4}, 0},
    {0x1ce3, 8, {0x1b2}, 0}, {0x1d77, -1, {0x1e8}, 0},
};

static void effect_play(const Effect *effect)
{
    if (effect->sound >= 0 && effect_digitized((uint16_t)effect->sound, (uint16_t)(effect->address + 6)))
        return;
    int count = 0;
    while (count < 3 && effect->tracks[count])
        count++;
    for (int i = 0; i < count; i++) {
        if (i == count - 1 && !effect->by_call)
            POLL();
        effect_start(effect->tracks[i]);
    }
}

/* 1a35: a command (AX after: its handler's, 0x3c0 if none). */
static void command(uint16_t code)
{
    AX = data_segment();     /* (mov ax, 0x3c0: relocated) */
    if (code >= 0x8020) {
        switch (code) {
        case 0x8020: music_play(&music_8020); break;
        case 0x8021: music_play(&music_8021); break;
        case 0x8022: music_play(&music_8022); break;
        case 0x8023: music_play(&music_8023); break;
        case 0x8024: music_play(&music_8024); break;
        case 0x8025: music_play(&music_8025); break;
        case 0x8026: music_with_countdown(); break;
        }
        return;
    }
    if ((int16_t)code >= 0x40) {
        if (code <= 0x5d)
            effect_play(&effects[code - 0x40]);
        return;
    }
    if ((int16_t)code >= 0x20) {
        if (code > 0x3f)
            return;
        set_db(DRUM_CHANNEL, 0xff);
        static const Music *const pieces[0x20] = {
            &music_20, &music_21, &music_22, &music_23, &music_24, NULL, &music_26, &music_27,
            &music_28, &music_29, &music_2a, &music_28, &music_2c, &music_2d, &music_2e, &music_2f,
            &music_2e, &music_31, &music_32, &music_33, NULL, &music_35, &music_36, &music_37,
            &music_38, NULL, &music_3a, &music_3b, NULL, &music_3d, &music_3e, &music_3f,
        };
        switch (code) {
        case 0x25: music_25(); break;
        case 0x34: music_with_countdown_2(); break;
        case 0x39: music_39_once(); break;
        case 0x3c: music_random(); break;
        default: music_play(pieces[code - 0x20]); break;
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
    case 8: AX = channels_playing(ALL_CHANNELS); break;
    }
}

/* ======== the entries ======== */

/* 19d2: init (the music card's port and id, ...; the digitized card's id, port, interrupt and
 * DMA channel at its arguments 4 to 7): 0, or 0x41 (no AdLib). */
static void entry_init(void)
{
    uint16_t ds = DS, di = DI, si = SI;
    DS = data_segment();
    uint16_t card = arg_far(1);
    set_cw(MUSIC_CARD_CS, card);
    set_dw(MUSIC_CARD, card);
    if (card == 0x11 || card == 0x12 || card == 0x18 || card == 0x20)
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
    uint16_t ds = DS;
    DS = data_segment();
    command(arg_far(0));
    DS = ds;
    RET_FAR(0);
}

/* 1ab2: DOS's time set from the clock (int 1ah): the time the game's timer kept from it. */
static uint8_t from_bcd(uint8_t value) { return (uint8_t)((value >> 4) * 10 + (value & 0xf)); }
static void time_from_clock(void)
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

/* 1ad2: shutdown: silent, the mixer put back, DOS's time set, the digitized part ended. */
static void entry_shutdown(void)
{
    uint16_t di = DI, ds = DS, bp = BP;
    DS = data_segment();
    music_reset();
    mixer_restore();
    time_from_clock();
    {
        uint16_t data = DS;
        DS = code_segment;
        digi_shutdown();
        DS = data;
    }
    AX = dw(TICK_RESULT);
    set_dw(TICK_RESULT, 0);
    BP = bp, DS = ds, DI = di;
    RET_FAR(0);
}

static void entry_tick(void)
{
    uint16_t ds = DS;
    DS = data_segment();
    music_tick();
    AX = dw(TICK_RESULT);
    set_dw(TICK_RESULT, 0);
    DS = ds;
    RET_FAR(0);
}

static void entry_service(void)
{
    uint16_t ds = DS;
    DS = data_segment();
    music_service();
    DS = ds;
    AX = 0;
    RET_FAR(0);
}

static void entry_irq_test(void)
{
    irq_test_handler();
}

static void entry_irq(void)
{
    irq_handler();
}

/* ---- the machine's side ---- */

static uint32_t checksum(const uint8_t *bytes, size_t size)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

int adlib_driver_loaded(const char *name, uint16_t segment, const uint8_t *image, size_t size)
{
    code_segment = 0;
    if (getenv("RECOL_ADLIB_CHECKSUM"))
        fprintf(stderr, "recol: %s: %08x\n", name, size >= DRIVER_CODE_SIZE ? checksum(image, DRIVER_CODE_SIZE) : 0);
    if (size < (size_t)DRIVER_CODE_SIZE + 0x8000 || checksum(image, DRIVER_CODE_SIZE) != DRIVER_CODE_CHECKSUM)
        return 0;
    code_segment = segment;
    return 1;
}

int adlib_driver_active(void) { return code_segment != 0; }

typedef struct {
    uint16_t offset;
    const char *name;
    RecompFn entry;
} DriverEntry;

static const DriverEntry driver_entries[] = {
    {ENTRY_INIT, "adlib_driver_init", entry_init},
    {ENTRY_COMMAND, "adlib_driver_command", entry_command},
    {ENTRY_SHUTDOWN, "adlib_driver_shutdown", entry_shutdown},
    {ENTRY_TICK, "adlib_driver_tick", entry_tick},
    {ENTRY_SERVICE, "adlib_driver_service", entry_service},
    {IRQ_TEST_HANDLER, "adlib_driver_irq_test", entry_irq_test},
    {IRQ_HANDLER, "adlib_driver_irq", entry_irq},
};

#ifndef RECOL_STANDALONE
static uint16_t original_segment, original_offset;
static void run_original(void) { interp_run(original_segment, original_offset); }
#endif

int adlib_driver_call(uint16_t segment, uint16_t offset)
{
    if (!code_segment || segment != code_segment)
        return 0;
    const DriverEntry *entry = NULL;
    for (size_t i = 0; i < sizeof driver_entries / sizeof driver_entries[0]; i++)
        if (driver_entries[i].offset == offset)
            entry = &driver_entries[i];
    if (!entry)
        return 0;
#ifndef RECOL_STANDALONE
    static int original = -1;
    if (original < 0)
        original = lift_running_original("adlib_driver");
    if (original)
        return 0;
    /* init and shutdown are not checked call by call: init waits for the card's interrupt, which
     * the check holds; shutdown ends the card's EMS (tests/verify_sound_driver.py compares whole
     * games instead) */
    if (entry->entry != entry_init && entry->entry != entry_shutdown && lift_verifying(entry->name)) {
        original_segment = segment;
        original_offset = offset;
        lift_verify_call(entry->name, run_original, entry->entry, 1);
        return 1;
    }
#endif
    entry->entry();
    return 1;
}
