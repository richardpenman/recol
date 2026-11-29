/* The OPL2 (Yamaha YM3812) FM synthesizer of the AdLib, for the game's AdLib driver
 * (ASOUND.COL): 9 two-operator channels (or 6 + the 5 rhythm instruments), with the chip's
 * envelope generator, its 4 waveforms, feedback, tremolo and vibrato, and its two timers (which
 * drivers use to detect the card). A floating-point model of the chip, written from its
 * documented behaviour; it renders at the output rate into the mixer (sound.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "sound.h"

#define PI 3.14159265358979323846

enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

typedef struct {
    double phase;           /* cycles */
    double env;             /* attenuation in dB (0 loud .. 96 silent) */
    int stage;
    double out, prev;       /* last two outputs (feedback) */
} Op;

typedef struct {
    Op op[2];
    int key;
} Channel;

static uint8_t regs[256], index_reg;
static uint8_t status;
static Channel ch[9];
static double rate = 22050;
static double lfo_am_phase, lfo_vib_phase;
static uint32_t noise = 1;

static const int chan_slot[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};   /* the modulator's register offset */
static const double mult_table[16] = {0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15};
/* KSL attenuation (dB) at block 7 by the top 4 bits of the F-number */
static const double ksl_rom[16] = {0, 9, 12, 13.875, 15, 16.125, 16.875, 17.625, 18, 18.75, 19.125, 19.5,
                                   19.875, 20.25, 20.625, 21};

static int slot_reg(int c, int o) { return chan_slot[c] + 3 * o; }

static double op_freq_ratio(int c, int o) { return mult_table[regs[0x20 + slot_reg(c, o)] & 15]; }

static int fnum(int c) { return regs[0xA0 + c] | (regs[0xB0 + c] & 3) << 8; }
static int block(int c) { return (regs[0xB0 + c] >> 2) & 7; }

/* the key scale rate offset: block and the F-number's top bit (or second, by NTS) */
static int ksr_offset(int c, int o)
{
    int nts = (regs[0x08] >> 6) & 1;
    int k = block(c) * 2 + ((fnum(c) >> (9 - nts)) & 1);
    return (regs[0x20 + slot_reg(c, o)] & 0x10) ? k : k >> 2;
}

/* dB per sample of an envelope phase at register rate r (1..15); 96 dB over the chip's times */
static double env_step(int r, int c, int o, int attack)
{
    if (r == 0)
        return 0;
    int eff = 4 * r + ksr_offset(c, o);
    if (eff > 63)
        eff = 63;
    if (attack && eff >= 60)
        return 1e9;                                    /* instant */
    double ms = (attack ? 2826.24 : 39280.64) / pow(2.0, (eff - 4) / 4.0);
    return 96.0 / (ms / 1000.0 * rate);
}

static void key_on(int c)
{
    for (int o = 0; o < 2; o++) {
        ch[c].op[o].stage = ENV_ATTACK;
        ch[c].op[o].phase = 0;
    }
}

static void key_off(int c)
{
    for (int o = 0; o < 2; o++)
        if (ch[c].op[o].stage != ENV_OFF)
            ch[c].op[o].stage = ENV_RELEASE;
}

static void advance_env(int c, int o)
{
    Op *op = &ch[c].op[o];
    int s = slot_reg(c, o);
    int ar = regs[0x60 + s] >> 4, dr = regs[0x60 + s] & 15;
    int sl = regs[0x80 + s] >> 4, rr = regs[0x80 + s] & 15;
    int sustain = (regs[0x20 + s] & 0x20) != 0;
    double sl_db = sl == 15 ? 93 : sl * 3.0;
    switch (op->stage) {
    case ENV_ATTACK: {
        double st = env_step(ar, c, o, 1);
        /* the attack is exponential: faster near the top */
        op->env -= st * (1 + op->env / 12.0);
        if (op->env <= 0) {
            op->env = 0;
            op->stage = ENV_DECAY;
        }
        break;
    }
    case ENV_DECAY:
        op->env += env_step(dr, c, o, 0);
        if (op->env >= sl_db) {
            op->env = sl_db;
            op->stage = sustain ? ENV_SUSTAIN : ENV_RELEASE;
        }
        break;
    case ENV_SUSTAIN:
        break;
    case ENV_RELEASE:
        op->env += env_step(rr, c, o, 0);
        if (op->env >= 96) {
            op->env = 96;
            op->stage = ENV_OFF;
        }
        break;
    default:
        op->env = 96;
        break;
    }
}

static double wave(int w, double phase)
{
    double p = phase - floor(phase);
    double v = sin(2 * PI * p);
    if (!(regs[0x01] & 0x20))
        w = 0;
    switch (w & 3) {
    case 1: return v > 0 ? v : 0;
    case 2: return fabs(v);
    case 3: return (p < 0.25 || (p >= 0.5 && p < 0.75)) ? fabs(v) : 0;
    default: return v;
    }
}

/* One operator's output for this sample, with phase modulation pm (cycles). */
static double op_output(int c, int o, double pm, double am_db, double vib)
{
    Op *op = &ch[c].op[o];
    int s = slot_reg(c, o);
    advance_env(c, o);
    double base = fnum(c) * 49716.0 * pow(2.0, block(c)) / 1048576.0;
    double f = base * op_freq_ratio(c, o);
    if (regs[0x20 + s] & 0x40)
        f *= vib;
    op->phase += f / rate;
    if (op->phase > 1e6)
        op->phase -= floor(op->phase);
    int ksl = regs[0x40 + s] >> 6;
    double att = op->env + (regs[0x40 + s] & 63) * 0.75;
    if (ksl) {
        double k = ksl_rom[fnum(c) >> 6] - 6.0 * (7 - block(c));
        if (k > 0)
            att += k * (ksl == 1 ? 0.5 : ksl == 2 ? 0.25 : 1.0);   /* 1.5, 3 (as 0.75/1.5 scaled), 6 dB/oct */
    }
    if (regs[0x20 + s] & 0x80)
        att += am_db;
    if (op->stage == ENV_OFF || att >= 96)
        return 0;
    double amp = pow(10.0, -att / 20.0);
    return wave(regs[0xE0 + s], op->phase + pm) * amp;
}

static double channel_output(int c, double am_db, double vib)
{
    Op *m = &ch[c].op[0];
    int fb = (regs[0xC0 + c] >> 1) & 7;
    double fbmod = fb ? (m->out + m->prev) * 4.0 / pow(2.0, 9 - fb) : 0;
    double mo = op_output(c, 0, fbmod, am_db, vib);
    m->prev = m->out;
    m->out = mo;
    if (regs[0xC0 + c] & 1)                      /* additive */
        return mo + op_output(c, 1, 0, am_db, vib);
    return op_output(c, 1, mo * 4.0, am_db, vib);
}

void opl_render(int32_t *buf, int n)
{
    int rhythm = (regs[0xBD] & 0x20) != 0;
    double am_depth = (regs[0xBD] & 0x80) ? 4.8 : 1.0;
    double vib_depth = (regs[0xBD] & 0x40) ? 14.0 : 7.0;   /* cents */
    for (int k = 0; k < n; k++) {
        lfo_am_phase += 3.7 / rate;
        lfo_vib_phase += 6.1 / rate;
        double am_db = am_depth * (0.5 + 0.5 * sin(2 * PI * lfo_am_phase));
        double vib = pow(2.0, vib_depth * sin(2 * PI * lfo_vib_phase) / 1200.0);
        double sum = 0;
        int melodic = rhythm ? 6 : 9;
        for (int c = 0; c < melodic; c++)
            if (ch[c].op[0].stage != ENV_OFF || ch[c].op[1].stage != ENV_OFF)
                sum += channel_output(c, am_db, vib);
        if (rhythm) {
            noise = noise * 1103515245u + 12345u;
            double nz = ((noise >> 16) & 1) ? 1.0 : -1.0;
            sum += 2 * channel_output(6, am_db, vib);                     /* bass drum */
            double hh = op_output(7, 0, 0, am_db, vib);                   /* hi-hat: noise-like */
            double sd = op_output(7, 1, 0, am_db, vib);                   /* snare */
            double tt = op_output(8, 0, 0, am_db, vib);                   /* tom-tom */
            double cy = op_output(8, 1, 0, am_db, vib);                   /* cymbal */
            sum += fabs(hh) * nz + sd * 0.5 + fabs(sd) * nz * 0.5 + tt + fabs(cy) * nz;
        }
        buf[k] += (int32_t)(sum * 4000.0);
    }
}

void opl_init(int r, int audio)
{
    (void)audio;
    rate = r;
    memset(regs, 0, sizeof regs);
    memset(ch, 0, sizeof ch);
    for (int c = 0; c < 9; c++)
        ch[c].op[0].env = ch[c].op[1].env = 96;
    status = 0;
}

void opl_index(uint8_t reg) { index_reg = reg; }

void opl_write(uint8_t v)
{
    uint8_t r = index_reg, old = regs[r];
    regs[r] = v;
    if (r == 4) {
        if (v & 0x80) {
            status = 0;                 /* reset the timer flags */
        } else {
            /* the timers expire quickly enough for the detection's short wait */
            if ((v & 1) && !(v & 0x40)) status |= 0xC0;
            if ((v & 2) && !(v & 0x20)) status |= 0xA0;
        }
    } else if (r >= 0xB0 && r <= 0xB8) {
        int c = r - 0xB0;
        if ((v & 0x20) && !(old & 0x20)) key_on(c);
        else if (!(v & 0x20) && (old & 0x20)) key_off(c);
    } else if (r == 0xBD) {
        /* rhythm instruments keyed by bits 4..0: BD SD TT CY HH */
        static const struct { int bit, c, o; } drums[5] = {{0x10, 6, -1}, {0x08, 7, 1}, {0x04, 8, 0},
                                                            {0x02, 8, 1}, {0x01, 7, 0}};
        for (int d = 0; d < 5; d++) {
            int on = (v & drums[d].bit) && (v & 0x20), was = (old & drums[d].bit) && (old & 0x20);
            if (on == was) continue;
            int c = drums[d].c;
            for (int o = 0; o < 2; o++) {
                if (drums[d].o >= 0 && o != drums[d].o) continue;
                Op *op = &ch[c].op[o];
                if (on) { op->stage = ENV_ATTACK; op->phase = 0; }
                else if (op->stage != ENV_OFF) op->stage = ENV_RELEASE;
            }
        }
    }
}

uint8_t opl_status(void) { return status; }

/* The chip's state, for the replacement verification (src/game/lift.c): both runs of a call start
 * from the same registers and timer flags (the sound driver reads the status into memory). */
struct OplState {
    uint8_t regs[256], index_reg, status;
    Channel ch[9];
    double lfo_am_phase, lfo_vib_phase;
    uint32_t noise;
};
size_t opl_state_size(void) { return sizeof(struct OplState); }
void opl_state_save(void *to)
{
    struct OplState *state = to;
    memcpy(state->regs, regs, sizeof regs);
    state->index_reg = index_reg;
    state->status = status;
    memcpy(state->ch, ch, sizeof ch);
    state->lfo_am_phase = lfo_am_phase;
    state->lfo_vib_phase = lfo_vib_phase;
    state->noise = noise;
}
void opl_state_load(const void *from)
{
    const struct OplState *state = from;
    memcpy(regs, state->regs, sizeof regs);
    index_reg = state->index_reg;
    status = state->status;
    memcpy(ch, state->ch, sizeof ch);
    lfo_am_phase = state->lfo_am_phase;
    lfo_vib_phase = state->lfo_vib_phase;
    noise = state->noise;
}

void opl_tick(uint32_t now) { (void)now; }
