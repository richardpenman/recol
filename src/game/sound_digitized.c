/* The digitized sounds of the game's sound drivers (*SOUND.COL), in C: a module the four drivers
 * share (ASOUND.COL's, PSOUND.COL's and RSOUND.COL's the same code; GSOUND.COL's an older
 * version, DigitizedLayout.older), linked at another place in each (its addresses here are
 * ASOUND.COL's: DigitizedLayout moves them). COLDIG.BIN's sounds, read into EMS at init, played
 * on a Sound Blaster or a card of the same family (the configuration's second card, 0x11 to
 * 0x2f) by DMA in blocks, the card's interrupt starting the next block or the next sound of a
 * queue of 32. Its code runs with DS = CS (the driver's code segment), which its callers set.
 * See src/game/sound_c_driver.h. */
#include "sound_c_driver.h"

/* ---- its variables (ASOUND.COL's offsets) ----
 * In the code segment: */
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
    QUEUE_IN = 0x197,           /* words: where the next is put, and taken (addresses) */
    QUEUE_OUT = 0x199,
    QUEUES_TAKEN = 0x19b,       /* word */
    DSP_VERSION = 0x19d,        /* word */
    SOUND_TABLE = 0x19f,        /* COLDIG.BIN's sounds: 8 bytes each (offset, length: longs) */
    EMS_PAGE = 0x83a,           /* word: the logical page mapped */
    EMS_START = 0x83c,          /* long: the page frame's first byte (linear) */
    EMS_END = 0x840,            /* long: past its first 16 KB page */
    EMS_FRAME = 0xdb6,          /* word: the EMS page frame's segment (from here on: ems_delta) */
    EMS_HANDLE = 0xdb8,         /* word */
    SOUNDS_SIZE = 0xdba,        /* long: COLDIG.BIN's bytes read */
    SOUNDS_TO_READ = 0xdbe,     /* long */
};
/* In the data segment: */
enum {
    EMS_NAME = 0x50,            /* "EMMXXXX0" */
    SOUNDS_FILE_NAME = 0x58,    /* "COLDIG.BIN" */
    SOUNDS_DTA = 0x63,          /* the file found (its size at +0x1a: 0x7d) */
    SOUNDS_FILE_SIZE = 0x7d,
    SOUNDS_HANDLE = 0x8e,       /* word */
    SOUNDS_PAGE = 0x90,         /* word: the EMS page being read into */
    EMS_PAGES_FREE = 0x92,      /* word */
};

static const DigitizedLayout *layout(void) { return &c_driver->digitized; }
/* A variable's (or the code's) offset in the loaded driver. */
static uint16_t V(uint16_t o) { return (uint16_t)(o + (o >= EMS_FRAME ? layout()->ems_delta : layout()->code_delta)); }
static uint16_t D(uint16_t o) { return (uint16_t)(o + layout()->data_delta); }
static uint8_t vb(uint16_t o) { return cb(V(o)); }
static void set_vb(uint16_t o, uint8_t v) { set_cb(V(o), v); }
static uint16_t vw(uint16_t o) { return cw(V(o)); }
static void set_vw(uint16_t o, uint16_t v) { set_cw(V(o), v); }
static uint8_t vdb(uint16_t o) { return db(D(o)); }
static uint16_t vdw(uint16_t o) { return dw(D(o)); }
static void set_vdw(uint16_t o, uint16_t v) { set_dw(D(o), v); }

int digi_playing(void) { return vb(DIGI_PLAYING) != 0; }

/* `add dl, n`: a port of the digitized card (the carry does not reach DH) */
static uint16_t card_port(uint8_t n)
{
    uint16_t base = vw(DIGI_PORT);
    return (uint16_t)((base & 0xff00) | (uint8_t)(base + n));
}

/* ======== the digitized sounds (DS = CS) ======== */

/* 02f6: card 0x22's indexed register `index` (its unit 0 or 1) set. */
static void card22_write(uint8_t unit, uint8_t index, uint8_t value)
{
    uint16_t flags = cpu_get_flags();
    cli();
    uint16_t port = (uint16_t)(unit * 2 + 4 + vw(DIGI_PORT));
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
    uint16_t port = (uint16_t)(2 + vw(DIGI_PORT));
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
    uint16_t card = vw(DIGI_CARD);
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
        in((uint16_t)(4 + vw(DIGI_PORT)));
        set_vb(MIXER_22_C, 0);
        card22_write(0, 0xc, 0);
        uint8_t value = (uint8_t)(vb(DIGI_RATE) | 0x66);
        set_vb(MIXER_22_9, value);
        card22_write(0, 9, value);
        card22_write(0, 0xa, 0xff);
        card22_write_2(0);
        card22_write_2(0x1100);
    }
    return 0;
}

/* 0567: the card's interrupt pointed at the driver's `handler` (once), and unmasked. */
static void irq_hook(uint16_t handler)
{
    uint16_t flags = cpu_get_flags();
    cli();
    if (!vw(IRQ_HOOKED)) {
        uint8_t irq = vb(DIGI_IRQ);
        uint16_t vector = irq >= 8 ? (uint16_t)(0x70 + (irq & 7)) : (uint16_t)(8 + irq);
        set_vw(SAVED_VECTOR, RW(0, (uint16_t)(vector * 4)));
        WW(0, (uint16_t)(vector * 4), handler);
        set_vw(SAVED_VECTOR + 2, RW(0, (uint16_t)(vector * 4 + 2)));
        WW(0, (uint16_t)(vector * 4 + 2), c_driver_segment);
        uint8_t mask = (uint8_t)~(1 << (irq & 7));
        if (irq >= 8)
            out(0xa1, in(0xa1) & mask);
        else
            out(0x21, in(0x21) & mask);
        set_vw(IRQ_HOOKED, 1);
    }
    cpu_set_flags(flags);
}

/* 05d5: the interrupt masked and its vector put back; nothing playing. */
static void irq_unhook(void)
{
    uint16_t flags = cpu_get_flags();
    cli();
    if (vw(IRQ_HOOKED)) {
        uint8_t irq = vb(DIGI_IRQ);
        uint8_t bit = (uint8_t)(1 << (irq & 7));
        if (irq >= 8)
            out(0xa1, in(0xa1) | bit);
        else
            out(0x21, in(0x21) | bit);
        uint16_t vector = irq >= 8 ? (uint16_t)(0x70 + (irq & 7)) : (uint16_t)(8 + irq);
        WW(0, (uint16_t)(vector * 4), vw(SAVED_VECTOR));
        WW(0, (uint16_t)(vector * 4 + 2), vw(SAVED_VECTOR + 2));
        set_vb(DIGI_PLAYING, 0);
        set_vw(IRQ_HOOKED, 0);
        set_vb(MORE_BLOCKS, 0);
        set_vw(QUEUES_TAKEN, 0);
    }
    cpu_set_flags(flags);
}

/* 0502: the DMA channel programmed: masked, its mode, page, address and count, unmasked. */
static void dma_program(uint16_t address, uint8_t page, uint8_t mode, uint16_t count)
{
    uint8_t channel = vb(DIGI_DMA) & 3;
    out(vw(DMA_MASK_PORT), (uint8_t)(channel | 4));
    out(vw(DMA_MODE_PORT), (uint8_t)(mode | channel));
    out(vw(DMA_PAGE_PORT), page);
    out(vw(DMA_FLIPFLOP_PORT), page);
    out(vw(DMA_ADDRESS_PORT), (uint8_t)address);
    out(vw(DMA_ADDRESS_PORT), (uint8_t)(address >> 8));
    out(vw(DMA_COUNT_PORT), (uint8_t)count);
    out(vw(DMA_COUNT_PORT), (uint8_t)(count >> 8));
    out(vw(DMA_MASK_PORT), channel);
}

/* 0640: card 0x22's interrupt: whether it is its DMA's (1), its status read. */
static int card22_interrupt_is_dma(void)
{
    cli();
    int result = 0;
    uint16_t port = (uint16_t)(2 + vw(DIGI_PORT));
    out(port, 0xff);
    uint8_t status = in(port);
    out(port, 0xfe);
    if (!(status & 2)) {
        if (in((uint16_t)(4 + vw(DIGI_PORT))) & 1) {
            uint8_t bit = (uint8_t)(1 << (vb(DIGI_DMA) & 31));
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
    uint8_t card = (uint8_t)vw(DIGI_CARD);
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
    if (vb(DIGI_IRQ) >= 8)
        out(0xa0, 0x20);
    out(0x20, 0x20);
}

/* 076e: the playing stopped: the DMA masked, the card told, the interrupt unhooked. */
static void digi_stop(void)
{
    out(vw(DMA_MASK_PORT), (uint8_t)((vb(DIGI_DMA) & 3) + 4));
    switch (vw(DIGI_CARD)) {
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
    set_vb(DIGI_PLAYING, 0);
}

/* 07f2: the speaker on (1) or off (0). */
static void digi_speaker(int on)
{
    uint8_t card = (uint8_t)vw(DIGI_CARD);
    if (card == 0x12 || card == 0x18 || card == 0x20)
        dsp_try_write((uint16_t)(vw(DIGI_PORT) + 0xc), on ? 0xd1 : 0xd3);
    else if (card == 0x19 || card == 0x21)
        out(0xb8a, 0x39);
    AX = 0;
}

/* 0484: the DMA paused (the DSP's 0xd0 when it is ready, 4096 tries, the interrupts let in meanwhile). */
static void digi_pause(void)
{
    uint16_t flags = cpu_get_flags();
    uint8_t card = (uint8_t)vw(DIGI_CARD);
    switch (card) {
    case 0x12: case 0x18: case 0x20: {
        uint16_t port = card_port(0xc);
        for (uint16_t count = 0x1000;;) {
            sti();
            if (!vb(DIGI_PLAYING))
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
        uint8_t value = (uint8_t)(vb(MIXER_22_C) | 2);
        set_vb(MIXER_22_C, value);
        card22_write(0, 0xc, value);
        value = (uint8_t)(vb(MIXER_22_9) & 0xfe);
        set_vb(MIXER_22_9, value);
        card22_write(0, 9, value);
        break;
    }
    }
    cpu_set_flags(flags);
}

/* 084f: the EMS page of the sound's next byte. */
static void block_page(void)
{
    uint32_t address = vw(BLOCK_ADDRESS) | (uint32_t)vw(BLOCK_ADDRESS + 2) << 16;
    set_vw(EMS_PAGE, (uint16_t)((address >> 8 & 0xffff) >> 6));
}

/* 0865: that page mapped (at the frame's first 16 KB), the mapping saved first. */
static void ems_map_block(void)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, di = DI, si = SI;
    DX = vw(EMS_HANDLE);
    AH = 0x47;
    cpu_int(0x67);
    AX = 0x4400;
    BX = vw(EMS_PAGE);
    DX = vw(EMS_HANDLE);
    cpu_int(0x67);
    SI = si, DI = di, DX = dx, CX = cx, BX = bx, AX = ax;
}

/* 0889: the mapping put back. */
static void ems_unmap_block(void)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, di = DI, si = SI;
    DX = vw(EMS_HANDLE);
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
        set_vb(MORE_BLOCKS, 0);
        length = (uint16_t)(vw(BLOCK_LEFT) - 1);
    } else {
        set_vb(MORE_BLOCKS, 1);
        length = (uint16_t)((vw(BLOCK_LINEAR) & 0x3fff) ^ 0x3fff);
    }
    length &= 0x1fff;
    uint32_t at = (vw(BLOCK_LINEAR) | (uint32_t)vw(BLOCK_LINEAR + 2) << 16) + length + 1;
    set_vw(BLOCK_LINEAR, (uint16_t)at);
    set_vw(BLOCK_LINEAR + 2, (uint16_t)(at >> 16));
    uint32_t end = vw(EMS_END) | (uint32_t)vw(EMS_END + 2) << 16;
    if ((uint16_t)(at >> 16) > (uint16_t)(end >> 16) ||
        ((uint16_t)(at >> 16) == (uint16_t)(end >> 16) && (uint16_t)at >= (uint16_t)end)) {
        set_vw(BLOCK_LINEAR, vw(EMS_START));
        set_vw(BLOCK_LINEAR + 2, vw(EMS_START + 2));
    }
    uint32_t left = (vw(BLOCK_LEFT) | (uint32_t)vw(BLOCK_LEFT + 2) << 16) - length - 1;
    set_vw(BLOCK_LEFT, (uint16_t)left);
    set_vw(BLOCK_LEFT + 2, (uint16_t)(left >> 16));
    uint32_t address = (vw(BLOCK_ADDRESS) | (uint32_t)vw(BLOCK_ADDRESS + 2) << 16) + length + 1;
    set_vw(BLOCK_ADDRESS, (uint16_t)address);
    set_vw(BLOCK_ADDRESS + 2, (uint16_t)(address >> 16));
    if (((uint16_t)(left >> 16) | vw(BLOCK_LEFT)) == 0)
        set_vb(MORE_BLOCKS, 0);
    return length;
}

/* 09ad: a block played: dx:ax its linear address, `count` its length - 1 (halved on a 16-bit
 * channel). 1 when started (the card known), else 0. */
static uint16_t digi_play_block(uint16_t address, uint16_t page, uint16_t count)
{
    if (vb(DIGI_DMA) >= 4) {
        count = (uint16_t)(((uint16_t)(count + 1) >> 1) - 1);
        address = (uint16_t)((address >> 1) | (page & 1) << 15);
    }
    uint16_t flags = cpu_get_flags();
    cli();
    ems_map_block();
    switch (vw(DIGI_CARD)) {
    case 0x22:
        if (!vb(DIGI_PLAYING)) {
            card22_reset(0);
            set_vb(MIXER_22_C, 0x17);
            card22_write(0, 0xc, 0x17);
            for (int i = 8; i > 0; i--) {
                card22_write(0, 0xb, 0);
                if (i > 1)
                    POLL();
            }
        }
        {
            uint8_t value = (uint8_t)(vb(DIGI_RATE) | 0x66);
            set_vb(MIXER_22_9, value);
            card22_write(0, 9, value);
        }
        break;
    case 0x19: case 0x21:
        out(0xf8a, 0xb9);
        break;
    case 0x11:
        out(card_port(0xb), 0xb6);
        out(card_port(0xa), vb(DIGI_RATE));
        out(card_port(0xa), vb(DIGI_RATE + 1));
        break;
    }
    dma_program(address, (uint8_t)page, vb(DMA_MODE), count);
    uint16_t result = 0;
    uint8_t card = (uint8_t)vw(DIGI_CARD);
    int started = 1;
    switch (card) {
    case 0x12: case 0x18: case 0x20: {
        uint16_t port = card_port(0xc);
        dsp_write(port, 0x40);
        dsp_write(port, vb(DIGI_RATE));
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
        out(0x1388, vb(DIGI_RATE));
        out(0x1388, vb(DIGI_RATE + 1));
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
        uint8_t value = (uint8_t)(vb(MIXER_22_9) | 1);
        set_vb(MIXER_22_9, value);
        card22_write(0, 9, value);
        value = (uint8_t)(vb(MIXER_22_C) & 0xfd);
        set_vb(MIXER_22_C, value);
        card22_write(0, 0xc, value);
        break;
    }
    default:
        started = 0;
        break;
    }
    if (started) {
        result = 1;
        set_vb(DIGI_PLAYING, 0xff);
    } else
        result = vw(DIGI_CARD);
    ems_unmap_block();
    cpu_set_flags(flags);
    return result;
}

/* 093f: the queue's next sound started (its first block); 0 if the queue is empty. */
static uint16_t digi_play_next(void)
{
    uint16_t entry = vw(QUEUE_OUT);
    uint16_t left_low = cw((uint16_t)(entry + 4)), left_high = cw((uint16_t)(entry + 6));
    if (!(left_low | left_high)) {
        set_vb(MORE_BLOCKS, 0);
        return 0;
    }
    uint16_t offset_low = cw(entry), offset_high = cw((uint16_t)(entry + 2));
    for (int i = 0; i < 8; i += 2)
        set_cw((uint16_t)(entry + i), 0);
    entry = (uint16_t)(entry + 8);
    if (entry == V(QUEUE_END))
        entry = V(QUEUE);
    set_vw(QUEUE_OUT, entry);
    set_vw(QUEUES_TAKEN, (uint16_t)(vw(QUEUES_TAKEN) + 1));
    set_vw(BLOCK_ADDRESS, offset_low);
    set_vw(BLOCK_ADDRESS + 2, offset_high);
    uint32_t at = linear(vw(EMS_FRAME), offset_low & 0x3fff);
    set_vw(BLOCK_LINEAR, (uint16_t)at);
    set_vw(BLOCK_LINEAR + 2, (uint16_t)(at >> 16));
    set_vw(BLOCK_LEFT, left_low);
    set_vw(BLOCK_LEFT + 2, left_high);
    uint16_t count = block_next((uint16_t)at, left_low, left_high);
    irq_hook(V(DIGI_IRQ_HANDLER));
    return digi_play_block((uint16_t)at, (uint16_t)(at >> 16), count);
}

/* 0b34: the sounds wholly within `size` bytes (the table ends with an empty one). */
static uint16_t sounds_within(uint32_t size)
{
    uint16_t count = 0;
    for (uint16_t at = SOUND_TABLE;; at = (uint16_t)(at + 8), count++) {
        if (!layout()->older && !(vw((uint16_t)(at + 4)) | vw((uint16_t)(at + 6))))
            break;
        uint32_t end = (vw(at) | (uint32_t)vw((uint16_t)(at + 2)) << 16) +
                       (vw((uint16_t)(at + 4)) | (uint32_t)vw((uint16_t)(at + 6)) << 16);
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
    uint16_t card = vw(DIGI_CARD), value;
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
    set_vw(DIGI_RATE, value);
    return 0;
}

/* 0dea: an EMS driver: its device's name ("EMMXXXX0", the driver's copy) at int 67h's segment. */
static int ems_present(void)
{
    uint16_t segment = RW(0, 0x19e);
    for (int i = 0; i < 8; i++)
        if (RB(segment, (uint16_t)(0xa + i)) != vdb((uint16_t)(EMS_NAME + i)))
            return 0;
    return 1;
}

/* 0dc2: EMS found: the page frame, the free pages. */
static int ems_initialize(void)
{
    set_vw(EMS_FRAME, 0);
    if (!ems_present())
        return 0;
    AH = 0x40;
    cpu_int(0x67);
    AH = 0x41;
    cpu_int(0x67);
    set_vw(EMS_FRAME, BX);
    AH = 0x42;
    cpu_int(0x67);
    set_vdw(EMS_PAGES_FREE, BX);
    return 1;
}

/* 0e04: `count` bytes of the file read into the page frame (its first page), turned to unsigned
 * for the cards 0x22 and 0x39. */
static void sounds_read(uint16_t handle, uint16_t count)
{
    uint16_t ds = DS;
    DS = vw(EMS_FRAME);
    BX = handle;
    CX = count;
    DX = 0;
    AH = 0x3f;
    cpu_int(0x21);
    DS = ds;
    if (cw(layout()->digi_card_copy) == 0x22 || cw(layout()->digi_card_copy) == 0x39) {
        uint16_t frame = vw(EMS_FRAME);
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
    DS = c_driver_data_segment();
    uint16_t result = 0;
    if (!ems_initialize()) {
        result = 5;
        goto done;
    }
    DX = D(SOUNDS_DTA);
    AH = 0x1a;
    cpu_int(0x21);
    AX = 0x4e00;
    CX = 0;
    DX = D(SOUNDS_FILE_NAME);
    cpu_int(0x21);
    if (CF()) {
        result = 8;
        goto done;
    }
    DX = D(SOUNDS_FILE_NAME);
    AX = 0x3d00;
    cpu_int(0x21);
    if (CF()) {
        result = 8;
        goto done;
    }
    set_vdw(SOUNDS_HANDLE, AX);
    {
        uint16_t size_low = vdw(SOUNDS_FILE_SIZE), size_high = vdw(SOUNDS_FILE_SIZE + 2);
        set_vw(SOUNDS_SIZE, size_low);
        set_vw(SOUNDS_SIZE + 2, size_high);
        set_vw(SOUNDS_TO_READ, size_low);
        set_vw(SOUNDS_TO_READ + 2, size_high);
        uint32_t pages = (((size_low | (uint32_t)size_high << 16) + 0x3fff) << 2) >> 16;
        uint16_t needed = (uint16_t)pages;
        if (needed > vdw(EMS_PAGES_FREE) && layout()->older) {
            needed = vdw(EMS_PAGES_FREE);
        } else if (needed > vdw(EMS_PAGES_FREE)) {
            uint32_t size = (uint32_t)vdw(EMS_PAGES_FREE) << 14;
            set_vw(SOUNDS_SIZE, (uint16_t)size);
            set_vw(SOUNDS_SIZE + 2, (uint16_t)(size >> 16));
            set_vw(SOUNDS_TO_READ, (uint16_t)size);
            set_vw(SOUNDS_TO_READ + 2, (uint16_t)(size >> 16));
            needed = vdw(EMS_PAGES_FREE);
        }
        BX = needed;
        AH = 0x43;
        cpu_int(0x67);
        AL = 0;
        set_vw(EMS_HANDLE, DX);
        if (AX) {
            result = 7;
            goto done;
        }
    }
    DX = vw(EMS_HANDLE);
    AH = 0x47;
    cpu_int(0x67);
    set_vdw(SOUNDS_PAGE, 0);
    for (;;) {
        uint16_t count = 0x4000;
        if (!((vw(SOUNDS_TO_READ) & 0xc000) | vw(SOUNDS_TO_READ + 2))) {
            count = vw(SOUNDS_TO_READ) & 0x3fff;
            if (!count)
                break;
        }
        AL = 0;
        BX = vdw(SOUNDS_PAGE);
        DX = vw(EMS_HANDLE);
        AH = 0x44;
        cpu_int(0x67);
        sounds_read(vdw(SOUNDS_HANDLE), count);
        uint32_t left = (vw(SOUNDS_TO_READ) | (uint32_t)vw(SOUNDS_TO_READ + 2) << 16) - count;
        set_vw(SOUNDS_TO_READ, (uint16_t)left);
        set_vw(SOUNDS_TO_READ + 2, (uint16_t)(left >> 16));
        set_vdw(SOUNDS_PAGE, (uint16_t)(vdw(SOUNDS_PAGE) + 1));
        POLL();
    }
    DX = vw(EMS_HANDLE);
    AH = 0x48;
    cpu_int(0x67);
    BX = vdw(SOUNDS_HANDLE);
    AH = 0x3e;
    cpu_int(0x21);
done:
    DS = ds;
    return result;
}

/* 0402: the DMA tested: 5 bytes played, their interrupt waited for (0xf000 tries): 0, or 3. */
static uint16_t digi_test(void)
{
    set_vb(IRQ_SEEN, 1);
    uint16_t result = 0;
    if (vw(DIGI_CARD) != 0x22) {
        set_vb(IRQ_SEEN, 0);
        irq_hook(V(DIGI_IRQ_TEST_HANDLER));
        uint32_t at = linear(c_driver_segment, V(DSP_TEST_BLOCK));
        set_vb(DMA_MODE, 0x58);
        digi_play_block((uint16_t)at, (uint16_t)(at >> 16), 4);
        result = 3;
        for (uint16_t count = 0xf000;;) {
            if (vb(IRQ_SEEN)) {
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
    uint16_t card = vw(DIGI_CARD);
    if (card != 0x12 && card != 0x18 && card != 0x20)
        return 0;
    dsp_write(card_port(0xc), 0xe1);
    uint8_t major = dsp_read();
    uint8_t minor = dsp_read();
    uint16_t version = (uint16_t)(major << 8 | minor);
    set_vw(DSP_VERSION, version);
    return version < 0x103 ? 1 : 0;
}


/* far 0b65: the digitized part's init (port, card, interrupt, DMA channel): 0, or why not. */
uint16_t digi_initialize(uint16_t port, uint16_t card, uint16_t irq, uint16_t dma)
{
    uint16_t ds = DS;
    DS = c_driver_segment;
    set_vb(IRQ_SEEN, 0);
    uint16_t result = 4;
    if (card >= 0x11 && card <= 0x22) {
        set_vw(DIGI_CARD, card);
        if (card == 0x11 || card == 0x12 || card == 0x18 || card == 0x20)
            set_vw(DIGI_PORT, port);
        set_vb(DIGI_IRQ, (uint8_t)irq);
        set_vb(DIGI_DMA, (uint8_t)dma);
        set_vw(DMA_PAGE_PORT, vb((uint16_t)(DMA_PAGE_PORTS + dma)));
        set_vw(DMA_ADDRESS_PORT, vb((uint16_t)(DMA_ADDRESS_PORTS + dma)));
        set_vw(DMA_COUNT_PORT, vb((uint16_t)(DMA_COUNT_PORTS + dma)));
        if (dma < 4) {
            set_vw(DMA_MASK_PORT, 0xa);
            set_vw(DMA_MODE_PORT, 0xb);
            set_vw(DMA_FLIPFLOP_PORT, 0xc);
        } else {
            set_vw(DMA_MASK_PORT, 0xd4);
            set_vw(DMA_MODE_PORT, 0xd6);
            set_vw(DMA_FLIPFLOP_PORT, 0xd8);
        }
        result = sounds_load();
        if (!result) {
            uint32_t at = linear(vw(EMS_FRAME), 0);
            set_vw(EMS_START, (uint16_t)at);
            set_vw(EMS_START + 2, (uint16_t)(at >> 16));
            at = linear(vw(EMS_FRAME), 0x4000);
            set_vw(EMS_END, (uint16_t)at);
            set_vw(EMS_END + 2, (uint16_t)(at >> 16));
            digi_speaker(0);
            digi_set_rate(0x3a98);
            if (!(result = digi_reset()) && !(result = digi_check_version()) && !(result = digi_test())) {
                digi_set_rate(0x5622);
                set_vw(SOUND_COUNT, sounds_within(vw(SOUNDS_SIZE) | (uint32_t)vw(SOUNDS_SIZE + 2) << 16));
                set_vw(QUEUE_IN, V(QUEUE));
                set_vw(QUEUE_OUT, V(QUEUE));
                digi_speaker(1);
                result = 0;
            }
        }
    }
    set_vb(DMA_MODE, 0x48);
    DS = ds;
    return result;
}

/* far 0ce2: a digitized sound (its index in COLDIG.BIN) queued, and started if none is playing
 * (the one playing stopped first): 0, or 1 (no such sound), or the queue's next entry's length
 * (the queue full). */
uint16_t digi_play(uint16_t sound)
{
    uint16_t entry = vw(QUEUE_IN);
    uint16_t full = (uint16_t)(cw((uint16_t)(entry + 4)) | cw((uint16_t)(entry + 6)));
    if (full)
        return full;
    if (sound >= vw(SOUND_COUNT))
        return 1;
    if (vb(DIGI_PLAYING)) {
        digi_pause();
        digi_stop();
    }
    digi_set_rate(sound >= 5 ? 0x2b11 : 0x4a6a);
    cpu.df = 0;
    uint16_t from = (uint16_t)(SOUND_TABLE + (uint16_t)(sound << 3)), to = vw(QUEUE_IN);
    for (int i = 0; i < 8; i += 2)
        set_cw((uint16_t)(to + i), vw((uint16_t)(from + i)));
    to = (uint16_t)(to + 8);
    if (to == V(QUEUE_END))
        to = V(QUEUE);
    set_vw(QUEUE_IN, to);
    if (!vb(DIGI_PLAYING))
        digi_play_next();
    return 0;
}

/* far 0d5e: the queue emptied. */
void digi_queue_clear(void)
{
    cli();
    for (int i = 0; i < 0x80; i++)
        set_vw((uint16_t)(QUEUE + 2 * i), 0);
    sti();
    set_vw(QUEUE_IN, V(QUEUE));
    set_vw(QUEUE_OUT, V(QUEUE));
}

/* far 0d82: the digitized sounds stopped: 0, or 1 if none was playing. */
uint16_t digi_stop_all(void)
{
    uint16_t result = 1;
    if (vb(DIGI_PLAYING)) {
        digi_pause();
        digi_stop();
        digi_queue_clear();
        result = 0;
    }
    return result;
}

/* far 0d9f: the digitized part's end: stopped, the speaker off, the EMS freed. */
void digi_shutdown(void)
{
    digi_pause();
    digi_stop();
    digi_speaker(0);
    if (vw(EMS_HANDLE)) {
        DX = vw(EMS_HANDLE);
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
void digi_irq_test_entry(void)
{
    Cpu saved;
    save_registers(&saved);
    cpu.df = 0;
    int dma = digi_acknowledge(1);
    if (dma)
        set_vb(IRQ_SEEN, 1);
    end_of_interrupt();
    restore_registers(&saved);
    RET_IRET();
}

/* 06e4: a block played: the sound's next, else the queue's next sound, else the end. */
void digi_irq_entry(void)
{
    Cpu saved;
    save_registers(&saved);
    cpu.df = 0;
    if (digi_acknowledge(0)) {
        if (vb(MORE_BLOCKS)) {
            uint16_t at = vw(BLOCK_LINEAR), page = vw(BLOCK_LINEAR + 2);
            uint16_t count = block_next(at, vw(BLOCK_LEFT), vw(BLOCK_LEFT + 2));
            digi_play_block(at, page, count);
        } else if (!digi_play_next())
            digi_stop();
    }
    end_of_interrupt();
    restore_registers(&saved);
    RET_IRET();
}
