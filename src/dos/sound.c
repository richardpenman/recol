/* The sound hardware the game's drivers (*SOUND.COL, run by the interpreter) talk to:
 *   - an MPU-401 in UART mode at 330h (General MIDI): the MIDI bytes go to midi_out();
 *   - a Sound Blaster 16 DSP at 220h with 8-bit DMA on channel 1 and IRQ 7 (the digitized
 *     effects of COLDIG.BIN), played through the platform's audio output;
 *   - the OPL2 FM chip at 388h (AdLib), whose register writes go to opl.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"
#include "sound.h"

#define OUT_RATE 22050

static int audio_ok, verbose;

/* ---- the mixer: a ring of samples ahead of the output, which the FM synthesizer and the
 * Sound Blaster's blocks add into; flushed to the platform as time passes ---- */
#define MIX_SIZE (OUT_RATE * 2)
#define LATENCY (OUT_RATE / 12)
static int32_t mix[MIX_SIZE];
static uint64_t mix_pos;          /* absolute index of the next sample to output */
static uint32_t mix_t0;

static FILE *wav;                 /* RECOL_WAV: the output also written to this file (tests) */
static uint32_t wav_samples;

static void wav_header(void)
{
    uint32_t data = wav_samples * 2, rate = OUT_RATE, byte_rate = OUT_RATE * 2;
    uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                     0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
    uint32_t riff = data + 36;
    for (int i = 0; i < 4; i++) {
        h[4 + i] = (uint8_t)(riff >> 8 * i);
        h[24 + i] = (uint8_t)(rate >> 8 * i);
        h[28 + i] = (uint8_t)(byte_rate >> 8 * i);
        h[40 + i] = (uint8_t)(data >> 8 * i);
    }
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
    fseek(wav, 0, SEEK_END);
}

int sound_mix_ahead_ms(void) { return LATENCY * 1000 / OUT_RATE; }

static void mix_add(int k, int32_t v) { mix[(mix_pos + (uint64_t)k) % MIX_SIZE] += v; }

static void mix_flush(uint32_t now)
{
    uint64_t target = (uint64_t)(uint32_t)(now - mix_t0) * OUT_RATE / 1000 + LATENCY;
    if (target <= mix_pos)
        return;
    if (target - mix_pos > MIX_SIZE / 2)         /* far behind (paused): skip ahead */
        mix_pos = target - LATENCY;
    int16_t out[1024];
    while (mix_pos < target) {
        int idx = (int)(mix_pos % MIX_SIZE);
        int n = (int)(target - mix_pos);
        if (n > 1024) n = 1024;
        if (n > MIX_SIZE - idx) n = MIX_SIZE - idx;
        opl_render(mix + idx, n);
        plat_streams_render(mix + idx, n, OUT_RATE);   /* the music and effects files (files_driver.c) */
        for (int k = 0; k < n; k++) {
            int32_t v = mix[idx + k];
            out[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            mix[idx + k] = 0;
        }
        if (audio_ok)
            plat_audio_queue(out, n);
        if (wav) {
            fwrite(out, 2, (size_t)n, wav);   /* little-endian hosts */
            wav_samples += (uint32_t)n;
            if (wav_samples % OUT_RATE < (uint32_t)n)
                wav_header();
        }
        mix_pos += (uint64_t)n;
    }
}

/* ---- MPU-401 ---- */
static uint8_t mpu_queue[16];
static int mpu_n;

static void mpu_push(uint8_t v)
{
    if (mpu_n < (int)sizeof mpu_queue)
        mpu_queue[mpu_n++] = v;
}

/* ---- DMA controller (8-bit channels) ---- */
static struct {
    uint16_t base_addr, base_count, addr, count;
    uint8_t page, mode, masked;
} dma[4];
static int dma_flipflop;
static const uint8_t page_port_channel[16] = {[0x7] = 0, [0x3] = 1, [0x1] = 2, [0x2] = 3};

/* ---- Sound Blaster DSP ---- */
static struct {
    uint8_t out[16];
    int nout;
    uint8_t cmd, args[4];
    int nargs, want;
    int reset_state;
    int rate;
    int block_len;          /* bytes per block (auto-init) */
    int autoinit, playing, paused, speaker;
    uint32_t irq_due;       /* ms, 0 if none */
    int irq_pending;
    uint8_t test;
    uint8_t mixer_index;
} sb;

/* The cards' state (the MPU's queue, the DMA controller, the Sound Blaster's DSP), for the
 * replacement verification (src/game/lift.c): both runs of a call find the same (the driver reads
 * the cards into memory). */
struct SoundState {
    uint8_t mpu_queue[16];
    int mpu_n, dma_flipflop;
    struct { uint16_t base_addr, base_count, addr, count; uint8_t page, mode, masked; } dma[4];
    unsigned char sb[sizeof sb];
};
size_t sound_state_size(void) { return sizeof(struct SoundState); }
void sound_state_save(void *to)
{
    struct SoundState *state = to;
    memcpy(state->mpu_queue, mpu_queue, sizeof mpu_queue);
    state->mpu_n = mpu_n;
    state->dma_flipflop = dma_flipflop;
    memcpy(state->dma, dma, sizeof dma);
    memcpy(state->sb, &sb, sizeof sb);
}
void sound_state_load(const void *from)
{
    const struct SoundState *state = from;
    memcpy(mpu_queue, state->mpu_queue, sizeof mpu_queue);
    mpu_n = state->mpu_n;
    dma_flipflop = state->dma_flipflop;
    memcpy(dma, state->dma, sizeof dma);
    memcpy(&sb, state->sb, sizeof sb);
}

static void sb_out(uint8_t v)
{
    if (sb.nout < (int)sizeof sb.out)
        sb.out[sb.nout++] = v;
}

/* Play one block of len bytes from DMA channel 1 and schedule its IRQ. */
static void sb_start_block(int len)
{
    int ch = 1;
    uint32_t page = (uint32_t)dma[ch].page << 16;
    int total = dma[ch].base_count + 1;
    int rate = sb.rate > 0 ? sb.rate : 11025;
    if (verbose)
        fprintf(stderr, "sb: block of %d bytes at %d Hz%s\n", len, rate, sb.autoinit ? " (auto-init)" : "");
    if (audio_ok && sb.speaker && !sb.paused) {
        /* resample (nearest) the unsigned 8-bit samples into the mixer */
        int n = (int)((int64_t)len * OUT_RATE / rate);
        for (int k = 0; k < n && k < MIX_SIZE / 2; k++) {
            int src = (int)((int64_t)k * rate / OUT_RATE);
            uint16_t a = (uint16_t)(dma[ch].addr + src);
            if (dma[ch].mode & 0x10)   /* auto-init: wrap within the buffer */
                a = (uint16_t)(dma[ch].base_addr + (uint16_t)(a - dma[ch].base_addr) % total);
            mix_add(k, (mem[page + a] - 128) << 7);
        }
    }
    /* advance the DMA position */
    uint32_t pos = (uint16_t)(dma[ch].addr - dma[ch].base_addr) + (uint32_t)len;
    if (dma[ch].mode & 0x10)
        pos %= (uint32_t)total;
    dma[ch].addr = (uint16_t)(dma[ch].base_addr + pos);
    sb.playing = 1;
    uint32_t ms = (uint32_t)((int64_t)len * 1000 / rate);
    sb.irq_due = machine_ms() + (ms ? ms : 1);
}

static int dsp_args(uint8_t cmd)
{
    switch (cmd) {
    case 0x10: case 0x40: case 0xE0: case 0xE4: case 0x38: return 1;
    case 0x14: case 0x16: case 0x17: case 0x24: case 0x41: case 0x42: case 0x48: case 0x80: case 0x74: case 0x75:
    case 0x76: case 0x77: return 2;
    default:
        if (cmd >= 0xB0 && cmd <= 0xCF) return 3;
        return 0;
    }
}

static void dsp_command(void)
{
    uint8_t c = sb.cmd, *a = sb.args;
    switch (c) {
    case 0x10: break;                                   /* direct DAC */
    case 0x14: case 0x16: case 0x17: case 0x24: case 0x74: case 0x75: case 0x76: case 0x77:
        sb.autoinit = 0;
        sb_start_block((a[0] | a[1] << 8) + 1);
        break;
    case 0x1C: case 0x90:
        sb.autoinit = 1;
        sb_start_block(sb.block_len);
        break;
    case 0x91:
        sb.autoinit = 0;
        sb_start_block(sb.block_len);
        break;
    case 0x40: sb.rate = 1000000 / (256 - a[0]); break;
    case 0x41: case 0x42: sb.rate = a[0] << 8 | a[1]; break;
    case 0x48: sb.block_len = (a[0] | a[1] << 8) + 1; break;
    case 0x80:                                          /* silence: just the IRQ */
        sb.irq_due = machine_ms() + (uint32_t)(((a[0] | a[1] << 8) + 1) * 1000 / (sb.rate ? sb.rate : 11025)) + 1;
        sb.autoinit = 0;
        break;
    case 0xD0: case 0xD5: sb.paused = 1; break;
    case 0xD4: case 0xD6: sb.paused = 0; break;
    case 0xD1: sb.speaker = 1; break;
    case 0xD3: sb.speaker = 0; break;
    case 0xD8: sb_out(sb.speaker ? 0xFF : 0x00); break;
    case 0xD9: case 0xDA: sb.autoinit = 0; break;
    case 0xE0: sb_out((uint8_t)~a[0]); break;
    case 0xE1: sb_out(4); sb_out(5); break;             /* DSP 4.05: a Sound Blaster 16 */
    case 0xE3: {
        const char *s = "COPYRIGHT (C) CREATIVE TECHNOLOGY LTD, 1992.";
        while (*s) sb_out((uint8_t)*s++);
        sb_out(0);
        break;
    }
    case 0xE4: sb.test = a[0]; break;
    case 0xE8: sb_out(sb.test); break;
    case 0xF2: case 0xF3: sb.irq_due = machine_ms() + 1; sb.autoinit = 0; sb.playing = 0; break;
    default:
        if (c >= 0xC0 && c <= 0xCF) {                   /* SB16 8-bit DMA: mode, length */
            sb.autoinit = (c & 4) != 0;
            sb.block_len = (a[1] | a[2] << 8) + 1;
            sb_start_block(sb.block_len);
        } else if (c >= 0xB0 && c <= 0xBF) {
            if (verbose) fprintf(stderr, "sb: 16-bit DMA not supported\n");
        } else if (verbose) {
            fprintf(stderr, "sb: DSP command %02x\n", c);
        }
        break;
    }
}

static void dsp_write(uint8_t v)
{
    if (sb.want > sb.nargs) {
        sb.args[sb.nargs++] = v;
        if (sb.nargs == sb.want) {
            sb.want = sb.nargs = 0;
            dsp_command();
        }
        return;
    }
    sb.cmd = v;
    sb.want = dsp_args(v);
    sb.nargs = 0;
    if (!sb.want)
        dsp_command();
}

/* Called from the interrupt poll: the Sound Blaster's IRQ when a block has played. */
void sound_tick(uint32_t now)
{
    if (sb.irq_due && (int32_t)(now - sb.irq_due) >= 0) {
        sb.irq_due = 0;
        int auto_next = sb.autoinit && sb.playing;
        sb.irq_pending = 1;
        if (auto_next)
            sb_start_block(sb.block_len);
        else
            sb.playing = 0;
        cpu_int(0x0F);   /* IRQ 7 */
    }
    opl_tick(now);
    mix_flush(now);
}

static int sound_port_in_(uint16_t port, uint8_t *v);

int sound_port_in(uint16_t port, uint8_t *v)
{
    int r = sound_port_in_(port, v);
    if (r && verbose > 1 && port >= 0x220 && port < 0x240)
        fprintf(stderr, "sb: in %03x -> %02x\n", port, *v);
    return r;
}

static int sound_port_in_(uint16_t port, uint8_t *v)
{
    switch (port) {
    case 0x330: *v = mpu_n ? mpu_queue[0] : 0xFE;
        if (mpu_n) memmove(mpu_queue, mpu_queue + 1, (size_t)--mpu_n);
        return 1;
    case 0x331: *v = mpu_n ? 0x00 : 0x80; return 1;     /* bit 7: no data; bit 6 (busy) clear */
    case 0x22A:
        *v = sb.nout ? sb.out[0] : 0xFF;
        if (sb.nout) memmove(sb.out, sb.out + 1, (size_t)--sb.nout);
        return 1;
    case 0x22C: *v = 0x7F; return 1;                      /* ready for a command */
    case 0x22E: *v = sb.nout ? 0xFF : 0x7F; sb.irq_pending = 0; return 1;
    case 0x22F: *v = 0xFF; return 1;
    case 0x225:
        switch (sb.mixer_index) {
        case 0x80: *v = 0x04; break;   /* IRQ 7 */
        case 0x81: *v = 0x02; break;   /* DMA 1 */
        case 0x82: *v = sb.irq_pending ? 1 : 0; break;
        default: *v = 0; break;
        }
        return 1;
    case 0x388: case 0x228: case 0x220: *v = opl_status(); return 1;
    case 0x389: case 0x229: case 0x221: *v = 0xFF; return 1;
    case 0x00: case 0x02: case 0x04: case 0x06: {
        int ch = port / 2;
        *v = (uint8_t)(dma_flipflop ? dma[ch].addr >> 8 : dma[ch].addr);
        dma_flipflop ^= 1;
        return 1;
    }
    case 0x01: case 0x03: case 0x05: case 0x07: {
        int ch = port / 2;
        uint16_t left = dma[ch].count;
        *v = (uint8_t)(dma_flipflop ? left >> 8 : left);
        dma_flipflop ^= 1;
        return 1;
    }
    case 0x08: *v = 0; return 1;
    }
    return 0;
}

int sound_port_out(uint16_t port, uint8_t v)
{
    if (verbose > 1 && port >= 0x220 && port < 0x240)
        fprintf(stderr, "sb: out %03x <- %02x\n", port, v);
    switch (port) {
    case 0x330: midi_out(v); return 1;
    case 0x331: mpu_n = 0; mpu_push(0xFE); return 1;      /* reset / UART mode: acknowledged */
    case 0x226:
        if (v & 1) sb.reset_state = 1;
        else if (sb.reset_state) {
            sb.reset_state = 0;
            sb.nout = 0;
            sb.want = sb.nargs = 0;
            sb.playing = 0;
            sb.irq_due = 0;
            sb_out(0xAA);
        }
        return 1;
    case 0x22C: dsp_write(v); return 1;
    case 0x224: sb.mixer_index = v; return 1;
    case 0x225: return 1;
    case 0x388: case 0x228: case 0x220: opl_index(v); return 1;
    case 0x389: case 0x229: case 0x221: opl_write(v); return 1;
    case 0x00: case 0x02: case 0x04: case 0x06: {
        int ch = port / 2;
        if (dma_flipflop) dma[ch].base_addr = (uint16_t)((dma[ch].base_addr & 0xFF) | v << 8);
        else dma[ch].base_addr = (uint16_t)((dma[ch].base_addr & 0xFF00) | v);
        dma[ch].addr = dma[ch].base_addr;
        dma_flipflop ^= 1;
        return 1;
    }
    case 0x01: case 0x03: case 0x05: case 0x07: {
        int ch = port / 2;
        if (dma_flipflop) dma[ch].base_count = (uint16_t)((dma[ch].base_count & 0xFF) | v << 8);
        else dma[ch].base_count = (uint16_t)((dma[ch].base_count & 0xFF00) | v);
        dma[ch].count = dma[ch].base_count;
        dma_flipflop ^= 1;
        return 1;
    }
    case 0x0A: dma[v & 3].masked = (v >> 2) & 1; return 1;
    case 0x0B: dma[v & 3].mode = v; return 1;
    case 0x0C: dma_flipflop = 0; return 1;
    case 0x0D: return 1;
    case 0x81: case 0x82: case 0x83: case 0x87:
        dma[page_port_channel[port & 15]].page = v;
        return 1;
    }
    return 0;
}

void sound_init(void)
{
    verbose = getenv("RECOL_TRACE_SOUND") ? atoi(getenv("RECOL_TRACE_SOUND")) : 0;
    memset(&sb, 0, sizeof sb);
    sb.speaker = 1;
    sb.block_len = 2048;
    audio_ok = !getenv("RECOL_NO_AUDIO") && plat_audio_open(OUT_RATE) == 0;
    mix_t0 = machine_ms();
    mix_pos = 0;
    if (getenv("RECOL_WAV") && (wav = fopen(getenv("RECOL_WAV"), "wb")) != NULL) {
        audio_ok = 1;
        wav_header();
    }
    opl_init(OUT_RATE, audio_ok);
}
