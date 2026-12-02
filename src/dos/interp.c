/* A fallback 286 real-mode interpreter, for code the recompiler did not see: functions only
 * reached through pointers it could not find, code loaded at run time (the sound drivers),
 * self-modifying code. It runs on the same machine state as the recompiled code, calls the
 * recompiled functions when it reaches them, and returns to its C caller when the code it was
 * started on returns. With RECOL_LEARN set, the entry points it ran are recorded so the
 * next build compiles them. */
#ifndef RECOL_STANDALONE   /* (no interpreter in the standalone build: docs/STANDALONE.md) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "machine.h"

/* the frames the interpreter itself entered: 0 near, 1 far, 2 interrupt, 3 near after push cs */
#define MAX_DEPTH 1024

static uint16_t cs, ip;
#ifdef RECOL_HOST_TRAP
uint32_t interp_location;

void host_trap(uint32_t address, int write)
{
    static uint32_t seen[256];
    static int seen_count;
    for (int i = 0; i < seen_count; i++)
        if (seen[i] == interp_location)
            return;
    if (seen_count < 256)
        seen[seen_count++] = interp_location;
    fprintf(stderr, "host trap: %s %05x at %04x:%04x (%04x relative to the load segment)\n",
                write ? "write" : "read", (unsigned)address, (unsigned)(interp_location >> 16),
                (unsigned)(interp_location & 0xffff), (unsigned)((interp_location >> 16) - LOAD_SEG));
}
#endif
static int seg_override;      /* -1 or the segment value */
static int rep_prefix;        /* 0, REP (F3), REPNE (F2) */

static inline uint8_t fetch8(void) { return RB(cs, ip++); }
static inline uint16_t fetch16(void)
{
    uint16_t v = RW(cs, ip);
    ip += 2;
    return v;
}

/* ---- ModRM ---- */
typedef struct {
    int mod, reg, rm;
    uint16_t seg, off;   /* for memory operands */
} ModRM;

static void decode_modrm(ModRM *m)
{
    uint8_t b = fetch8();
    m->mod = b >> 6;
    m->reg = (b >> 3) & 7;
    m->rm = b & 7;
    if (m->mod == 3)
        return;
    uint16_t off = 0;
    int bp_based = 0;
    switch (m->rm) {
    case 0: off = (uint16_t)(BX + SI); break;
    case 1: off = (uint16_t)(BX + DI); break;
    case 2: off = (uint16_t)(BP + SI); bp_based = 1; break;
    case 3: off = (uint16_t)(BP + DI); bp_based = 1; break;
    case 4: off = SI; break;
    case 5: off = DI; break;
    case 6:
        if (m->mod == 0) off = fetch16();
        else { off = BP; bp_based = 1; }
        break;
    case 7: off = BX; break;
    }
    if (m->mod == 1) off = (uint16_t)(off + (int8_t)fetch8());
    else if (m->mod == 2) off = (uint16_t)(off + fetch16());
    m->off = off;
    m->seg = seg_override >= 0 ? (uint16_t)seg_override : bp_based ? SS : DS;
}

static uint8_t *reg8p(int r)
{
    static const int idx[8] = {0, 2, 4, 6, 1, 3, 5, 7};   /* al cl dl bl ah ch dh bh */
    Reg *regs[4] = {&cpu.a, &cpu.c, &cpu.d, &cpu.b};
    int k = idx[r];
    return (k & 1) ? &regs[k >> 1]->b.h : &regs[k >> 1]->b.l;
}
static uint16_t *reg16p(int r)
{
    switch (r) {
    case 0: return &cpu.a.w;
    case 1: return &cpu.c.w;
    case 2: return &cpu.d.w;
    case 3: return &cpu.b.w;
    case 4: return &cpu.sp;
    case 5: return &cpu.bp;
    case 6: return &cpu.si;
    default: return &cpu.di;
    }
}
static uint16_t *sreg(int r)
{
    static uint16_t cs_copy;
    switch (r & 3) {
    case 0: return &cpu.es;
    case 1: cs_copy = cs; return &cs_copy;
    case 2: return &cpu.ss;
    default: return &cpu.ds;
    }
}

static uint8_t rm8(const ModRM *m) { return m->mod == 3 ? *reg8p(m->rm) : RB(m->seg, m->off); }
static uint16_t rm16(const ModRM *m) { return m->mod == 3 ? *reg16p(m->rm) : RW(m->seg, m->off); }
static void set_rm8(const ModRM *m, uint8_t v) { if (m->mod == 3) *reg8p(m->rm) = v; else WB(m->seg, m->off, v); }
static void set_rm16(const ModRM *m, uint16_t v) { if (m->mod == 3) *reg16p(m->rm) = v; else WW(m->seg, m->off, v); }

/* ---- ALU ---- */
static uint16_t alu(int op, uint16_t a, uint16_t b, int wide)
{
    uint32_t r;
    uint32_t mask = wide ? 0xFFFF : 0xFF;
    a &= mask;
    b &= mask;
    switch (op) {
    case 0: r = (uint32_t)a + b; FLAGS(wide ? F_ADD16 : F_ADD8, a, b, r); return (uint16_t)r;  /* add */
    case 1: r = a | b; FLAGS(wide ? F_LOG16 : F_LOG8, 0, 0, r); return (uint16_t)r;            /* or */
    case 2: r = (uint32_t)a + b + CF(); FLAGS(wide ? F_ADD16 : F_ADD8, a, b, r); return (uint16_t)r; /* adc */
    case 3: r = (uint32_t)a - b - CF(); FLAGS(wide ? F_SUB16 : F_SUB8, a, b, r); return (uint16_t)r; /* sbb */
    case 4: r = a & b; FLAGS(wide ? F_LOG16 : F_LOG8, 0, 0, r); return (uint16_t)r;            /* and */
    case 5: case 7: r = (uint32_t)a - b; FLAGS(wide ? F_SUB16 : F_SUB8, a, b, r); return (uint16_t)r; /* sub, cmp */
    default: r = a ^ b; FLAGS(wide ? F_LOG16 : F_LOG8, 0, 0, r); return (uint16_t)r;           /* xor */
    }
}

static uint16_t shift_op(int op, uint16_t v, uint8_t c, int wide)
{
    if (wide) {
        switch (op) {
        case 0: return ROL16(v, c);
        case 1: return ROR16(v, c);
        case 2: return RCL16(v, c);
        case 3: return RCR16(v, c);
        case 4: case 6: return SHL16(v, c);
        case 5: return SHR16(v, c);
        default: return SAR16(v, c);
        }
    }
    switch (op) {
    case 0: return ROL8((uint8_t)v, c);
    case 1: return ROR8((uint8_t)v, c);
    case 2: return RCL8((uint8_t)v, c);
    case 3: return RCR8((uint8_t)v, c);
    case 4: case 6: return SHL8((uint8_t)v, c);
    case 5: return SHR8((uint8_t)v, c);
    default: return SAR8((uint8_t)v, c);
    }
}

static int cond(int cc)
{
    int r;
    switch (cc >> 1) {
    case 0: r = OF(); break;
    case 1: r = CF(); break;
    case 2: r = ZF(); break;
    case 3: r = CF() || ZF(); break;
    case 4: r = SF(); break;
    case 5: r = PF(); break;
    case 6: r = SF() != OF(); break;
    default: r = ZF() || SF() != OF(); break;
    }
    return (cc & 1) ? !r : r;
}

/* ---- learning ---- */
static void learn(uint16_t seg, uint16_t off)
{
    static uint32_t seen[256];
    static int nseen;
    uint32_t key = (uint32_t)seg << 16 | off;
    for (int i = 0; i < nseen; i++)
        if (seen[i] == key)
            return;
    if (nseen < 256)
        seen[nseen++] = key;
    const char *path = getenv("RECOL_LEARN");
    if (path) {
        FILE *f = fopen(path, "a");
        if (f) {
            fprintf(f, "%04x:%04x\n", seg, off);
            fclose(f);
        }
    }
    if (getenv("RECOL_TRACE_INTERP"))
        fprintf(stderr, "interp: running %04x:%04x\n", seg, off);
}

RecompFn recomp_find(uint16_t seg, uint16_t off);

/* Call a known function, or keep interpreting: returns 1 if the call was made natively. */
static int call_native(uint16_t seg, uint16_t off)
{
    /* The fixed random seed (RECOL_SEED): the program seeds its random numbers from the BIOS timer
     * (09EF:0008 calls 0C0C:0012); with a fixed seed that call gives the seed instead, as the
     * recompiler's hook does (HOOKS in tools/recomp/recomp.py). */
    if (machine_seed >= 0 && seg == LOAD_SEG + 0x0C0C && off == 0x0012 && RW(SS, SP) == 0x000D &&
        RW(SS, (uint16_t)(SP + 2)) == LOAD_SEG + 0x09EF) {
        AX = (uint16_t)machine_seed;
        SP = (uint16_t)(SP + 4);
        return 1;
    }
    if (seg == script_frame_call_seg && off == script_frame_call_off && seg)
        script_frame_call();
    if (script_sound_calls)
        script_sound_call(seg, off);
    /* (the original of another program, all interpreted: the sound driver's C still runs; the
     * files' driver, with no x86 code, always runs its C) */
    if ((cpu_interpret_only || sound_files_driver_segment(seg)) && machine_foreign_call(seg, off))
        return 1;
    RecompFn fn = recomp_find(seg, off);
    if (!fn)
        return 0;
    fn();
    return 1;
}

/* A far jump to a known function from a frame entered by a far call (the overlay thunks are
 * one): the stack is as at a call of it, so it runs natively and returns, popping the
 * frame's return address, where the interpreter goes on (the frame ends there). */
#define tail_call_native(fn) do {                                   \
        uint16_t return_ip = RW(SS, SP), return_cs = RW(SS, (uint16_t)(SP + 2)); \
        (fn)();                                                     \
        cs = return_cs;                                             \
        ip = return_ip;                                             \
    } while (0)

/* A far jump to an entry of the files' sound driver (src/game/files_driver.c), which has no x86
 * code (its segment holds only a header): the originals of sound_driver_init, _command, _tick ...
 * leave by jmp far [entry] from their far frame (src/game/sound_driver.c), so when the
 * interpreter runs them (RECOL_VERIFY's original runs) the C entry runs as a tail call, returning
 * where the frame returns. 1 if it ran (cs:ip then the frame's return address). */
static int files_driver_jump(uint16_t ts, uint16_t to, uint16_t *cs_out, uint16_t *ip_out)
{
    if (!sound_files_driver_segment(ts))
        return 0;
    uint16_t return_ip = RW(SS, SP), return_cs = RW(SS, (uint16_t)(SP + 2));
    if (!machine_foreign_call(ts, to))
        return 0;
    *cs_out = return_cs;
    *ip_out = return_ip;
    return 1;
}

/* A near call's frame (its return address pushed): 3 when the caller pushed cs first (push cs;
 * call near: a far call within the segment, as to an overlay's own thunks), which may then leave
 * by a far jump to a known function as a far frame does; else 0. */
static uint8_t near_frame_kind(void) { return RW(SS, (uint16_t)(SP + 2)) == cs ? 3 : 0; }

/* Run from seg:off until the code returns from the frame it started in (the caller has pushed
 * the return address, as for a call). */
void interp_run(uint16_t seg, uint16_t off)
{
    uint8_t frames[MAX_DEPTH];
    uint16_t frame_ss[MAX_DEPTH], frame_sp[MAX_DEPTH];   /* where each frame's return address is */
    int depth = 0;
/* A frame entered by a call (its return address just pushed). */
#define ENTER_FRAME(kind) do {                                      \
        if (depth >= MAX_DEPTH) machine_fatal();                    \
        frame_ss[depth] = SS;                                       \
        frame_sp[depth] = SP;                                       \
        frames[depth++] = (kind);                                   \
    } while (0)
/* Before a return: the frames whose return address is below the stack's top were left without
 * returning (code that pops its return address to return from its caller too, as the sound
 * driver's 1BF6 does: pop ax; ret), so the return is from the frame under them, or from
 * interp_run itself. */
#define DROP_LEFT_FRAMES() do {                                     \
        while (depth > 0 && frame_ss[depth - 1] == SS && frame_sp[depth - 1] < SP) \
            depth--;                                                \
    } while (0)
    uint16_t save_cs = cs, save_ip = ip;
    learn(seg, off);
    cs = seg;
    ip = off;
    for (;;) {
        uint16_t start_ip = ip;
#ifdef RECOL_HOST_TRAP
        interp_location = (uint32_t)cs << 16 | ip;
#endif
        seg_override = -1;
        rep_prefix = 0;
        uint8_t op;
    prefix:
        op = fetch8();
        switch (op) {
        case 0x26: seg_override = ES; goto prefix;
        case 0x2E: seg_override = cs; goto prefix;
        case 0x36: seg_override = SS; goto prefix;
        case 0x3E: seg_override = DS; goto prefix;
        case 0xF0: goto prefix;                     /* lock */
        case 0xF2: rep_prefix = REPNE; goto prefix;
        case 0xF3: rep_prefix = REP; goto prefix;
        default: break;
        }
        if (op < 0x40 && (op & 7) < 6) {             /* the eight ALU ops, six forms each */
            int aop = op >> 3, form = op & 7;
            ModRM m;
            switch (form) {
            case 0: decode_modrm(&m); { uint8_t r = (uint8_t)alu(aop, rm8(&m), *reg8p(m.reg), 0); if (aop != 7) set_rm8(&m, r); } break;
            case 1: decode_modrm(&m); { uint16_t r = alu(aop, rm16(&m), *reg16p(m.reg), 1); if (aop != 7) set_rm16(&m, r); } break;
            case 2: decode_modrm(&m); { uint8_t r = (uint8_t)alu(aop, *reg8p(m.reg), rm8(&m), 0); if (aop != 7) *reg8p(m.reg) = r; } break;
            case 3: decode_modrm(&m); { uint16_t r = alu(aop, *reg16p(m.reg), rm16(&m), 1); if (aop != 7) *reg16p(m.reg) = r; } break;
            case 4: { uint8_t r = (uint8_t)alu(aop, AL, fetch8(), 0); if (aop != 7) AL = r; } break;
            case 5: { uint16_t r = alu(aop, AX, fetch16(), 1); if (aop != 7) AX = r; } break;
            }
            continue;
        }
        switch (op) {
        case 0x06: PUSH(ES); break;
        case 0x07: ES = POP(); break;
        case 0x0E: PUSH(cs); break;
        case 0x16: PUSH(SS); break;
        case 0x17: SS = POP(); break;
        case 0x1E: PUSH(DS); break;
        case 0x1F: DS = POP(); break;
        case 0x27: cpu_daa(); break;
        case 0x2F: cpu_das(); break;
        case 0x37: cpu_aaa(); break;
        case 0x3F: cpu_aas(); break;
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47: {
            uint16_t *r = reg16p(op & 7);
            *r = (uint16_t)(*r + 1);
            FLAGS_INCDEC(F_INC16, *r);
            break;
        }
        case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
            uint16_t *r = reg16p(op & 7);
            *r = (uint16_t)(*r - 1);
            FLAGS_INCDEC(F_DEC16, *r);
            break;
        }
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
            PUSH(op == 0x54 ? SP : *reg16p(op & 7));
            break;
        case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F: {
            uint16_t v = POP();
            *reg16p(op & 7) = v;
            break;
        }
        case 0x60: {   /* pusha */
            uint16_t sp = SP;
            PUSH(AX); PUSH(CX); PUSH(DX); PUSH(BX); PUSH(sp); PUSH(BP); PUSH(SI); PUSH(DI);
            break;
        }
        case 0x61:
            DI = POP(); SI = POP(); BP = POP(); (void)POP(); BX = POP(); DX = POP(); CX = POP(); AX = POP();
            break;
        case 0x62: { ModRM m; decode_modrm(&m); break; }   /* bound: no check */
        case 0x68: PUSH(fetch16()); break;
        case 0x69: case 0x6B: {
            ModRM m;
            decode_modrm(&m);
            uint16_t a = rm16(&m);
            uint16_t b = op == 0x69 ? fetch16() : (uint16_t)(int8_t)fetch8();
            *reg16p(m.reg) = IMUL16_2(a, b);
            break;
        }
        case 0x6A: PUSH((uint16_t)(int8_t)fetch8()); break;
        case 0x6C: STR_INSB(rep_prefix ? REP : ONCE, DS); break;
        case 0x6E: STR_OUTSB(rep_prefix ? REP : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0x6D: case 0x6F:
            fprintf(stderr, "interp: insw/outsw at %04x:%04x\n", cs, start_ip);
            machine_fatal();
            break;
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            int8_t d = (int8_t)fetch8();
            if (cond(op & 15)) {
                ip = (uint16_t)(ip + d);
                if (d < 0) IRQ_POLL();
            }
            break;
        }
        case 0x80: case 0x81: case 0x82: case 0x83: {
            ModRM m;
            decode_modrm(&m);
            int wide = op & 1;
            if (wide) {
                uint16_t b = op == 0x81 ? fetch16() : (uint16_t)(int8_t)fetch8();
                uint16_t r = alu(m.reg, rm16(&m), b, 1);
                if (m.reg != 7) set_rm16(&m, r);
            } else {
                uint8_t r = (uint8_t)alu(m.reg, rm8(&m), fetch8(), 0);
                if (m.reg != 7) set_rm8(&m, r);
            }
            break;
        }
        case 0x84: { ModRM m; decode_modrm(&m); alu(4, rm8(&m), *reg8p(m.reg), 0); break; }
        case 0x85: { ModRM m; decode_modrm(&m); alu(4, rm16(&m), *reg16p(m.reg), 1); break; }
        case 0x86: { ModRM m; decode_modrm(&m); uint8_t t = rm8(&m); set_rm8(&m, *reg8p(m.reg)); *reg8p(m.reg) = t; break; }
        case 0x87: { ModRM m; decode_modrm(&m); uint16_t t = rm16(&m); set_rm16(&m, *reg16p(m.reg)); *reg16p(m.reg) = t; break; }
        case 0x88: { ModRM m; decode_modrm(&m); set_rm8(&m, *reg8p(m.reg)); break; }
        case 0x89: { ModRM m; decode_modrm(&m); set_rm16(&m, *reg16p(m.reg)); break; }
        case 0x8A: { ModRM m; decode_modrm(&m); *reg8p(m.reg) = rm8(&m); break; }
        case 0x8B: { ModRM m; decode_modrm(&m); *reg16p(m.reg) = rm16(&m); break; }
        case 0x8C: { ModRM m; decode_modrm(&m); set_rm16(&m, *sreg(m.reg)); break; }
        case 0x8D: { ModRM m; decode_modrm(&m); *reg16p(m.reg) = m.off; break; }
        case 0x8E: { ModRM m; decode_modrm(&m); uint16_t v = rm16(&m); if ((m.reg & 3) != 1) *sreg(m.reg) = v; break; }
        case 0x8F: { ModRM m; decode_modrm(&m); uint16_t v = POP(); set_rm16(&m, v); break; }
        case 0x90: break;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
            uint16_t t = AX;
            AX = *reg16p(op & 7);
            *reg16p(op & 7) = t;
            break;
        }
        case 0x98: AX = (uint16_t)(int16_t)(int8_t)AL; break;
        case 0x99: DX = (AX & 0x8000) ? 0xFFFF : 0; break;
        case 0x9A: {   /* call far ptr16:16 */
            uint16_t to = fetch16(), ts = fetch16();
            PUSH(cs);
            PUSH(ip);
            if (call_native(ts, to)) { /* returned; continue */ }
            else {
                ENTER_FRAME(1);
                cs = ts;
                ip = to;
            }
            break;
        }
        case 0x9B: break;   /* wait */
        case 0x9C: PUSH(cpu_get_flags()); break;
        case 0x9D: cpu_set_flags(POP()); break;
        case 0x9E: cpu_set_flags((uint16_t)((cpu_get_flags() & 0xFF00) | AH)); break;
        case 0x9F: AH = (uint8_t)cpu_get_flags(); break;
        case 0xA0: { uint16_t o = fetch16(); AL = RB(seg_override >= 0 ? (uint16_t)seg_override : DS, o); break; }
        case 0xA1: { uint16_t o = fetch16(); AX = RW(seg_override >= 0 ? (uint16_t)seg_override : DS, o); break; }
        case 0xA2: { uint16_t o = fetch16(); WB(seg_override >= 0 ? (uint16_t)seg_override : DS, o, AL); break; }
        case 0xA3: { uint16_t o = fetch16(); WW(seg_override >= 0 ? (uint16_t)seg_override : DS, o, AX); break; }
        case 0xA4: STR_MOVSB(rep_prefix ? REP : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xA5: STR_MOVSW(rep_prefix ? REP : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xA6: STR_CMPSB(rep_prefix == REP ? REPE : rep_prefix ? REPNE : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xA7: STR_CMPSW(rep_prefix == REP ? REPE : rep_prefix ? REPNE : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xA8: alu(4, AL, fetch8(), 0); break;
        case 0xA9: alu(4, AX, fetch16(), 1); break;
        case 0xAA: STR_STOSB(rep_prefix ? REP : ONCE, 0); break;
        case 0xAB: STR_STOSW(rep_prefix ? REP : ONCE, 0); break;
        case 0xAC: STR_LODSB(rep_prefix ? REP : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xAD: STR_LODSW(rep_prefix ? REP : ONCE, seg_override >= 0 ? (uint16_t)seg_override : DS); break;
        case 0xAE: STR_SCASB(rep_prefix == REP ? REPE : rep_prefix ? REPNE : ONCE, 0); break;
        case 0xAF: STR_SCASW(rep_prefix == REP ? REPE : rep_prefix ? REPNE : ONCE, 0); break;
        case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
            *reg8p(op & 7) = fetch8();
            break;
        case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
            *reg16p(op & 7) = fetch16();
            break;
        case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
            ModRM m;
            decode_modrm(&m);
            uint8_t c = (op == 0xC0 || op == 0xC1) ? fetch8() : (op == 0xD2 || op == 0xD3) ? CL : 1;
            if (op & 1) set_rm16(&m, shift_op(m.reg, rm16(&m), c, 1));
            else set_rm8(&m, (uint8_t)shift_op(m.reg, rm8(&m), c, 0));
            break;
        }
        case 0xC2: case 0xC3: {   /* ret near */
            uint16_t n = op == 0xC2 ? fetch16() : 0;
            DROP_LEFT_FRAMES();
            uint16_t to = POP();
            SP += n;
            if (depth == 0) goto done;
            depth--;
            ip = to;
            break;
        }
        case 0xC4: case 0xC5: {
            ModRM m;
            decode_modrm(&m);
            uint16_t v = RW(m.seg, m.off), s = RW(m.seg, (uint16_t)(m.off + 2));
            *reg16p(m.reg) = v;
            if (op == 0xC4) ES = s; else DS = s;
            break;
        }
        case 0xC6: { ModRM m; decode_modrm(&m); set_rm8(&m, fetch8()); break; }
        case 0xC7: { ModRM m; decode_modrm(&m); set_rm16(&m, fetch16()); break; }
        case 0xC8: {
            uint16_t n = fetch16();
            uint8_t lvl = fetch8();
            PUSH(BP);
            uint16_t fp = SP;
            for (int k = 1; k < lvl; k++) { BP -= 2; PUSH(RW(SS, BP)); }
            if (lvl) PUSH(fp);
            BP = fp;
            SP -= n;
            break;
        }
        case 0xC9: SP = BP; BP = POP(); break;
        case 0xCA: case 0xCB: {   /* ret far */
            uint16_t n = op == 0xCA ? fetch16() : 0;
            DROP_LEFT_FRAMES();
            uint16_t to = POP(), ts = POP();
            SP += n;
            if (depth == 0) goto done;
            depth--;
            cs = ts;
            ip = to;
            break;
        }
        case 0xCC: cpu_int(3); break;
        case 0xCD: cpu_int(fetch8()); break;
        case 0xCE: if (OF()) cpu_int(4); break;
        case 0xCF: {   /* iret */
            uint16_t to = POP(), ts = POP();
            cpu_set_flags(POP());
            if (depth == 0) goto done;
            depth--;
            cs = ts;
            ip = to;
            break;
        }
        case 0xD4: { uint8_t b = fetch8(); if (!b) { cpu_int(0); break; } AH = AL / b; AL = AL % b; FLAGS(F_LOG8, 0, 0, AL); break; }
        case 0xD5: { uint8_t b = fetch8(); AL = (uint8_t)(AL + AH * b); AH = 0; FLAGS(F_LOG8, 0, 0, AL); break; }
        case 0xD6: AL = CF() ? 0xFF : 0; break;
        case 0xD7: AL = RB(seg_override >= 0 ? (uint16_t)seg_override : DS, (uint16_t)(BX + AL)); break;
        case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF: {
            ModRM m;   /* no FPU: skip the instruction */
            decode_modrm(&m);
            break;
        }
        case 0xE0: case 0xE1: case 0xE2: {
            int8_t d = (int8_t)fetch8();
            CX--;
            int go = CX != 0 && (op == 0xE2 || (op == 0xE1 ? ZF() : !ZF()));
            if (go) { ip = (uint16_t)(ip + d); IRQ_POLL(); }
            break;
        }
        case 0xE3: { int8_t d = (int8_t)fetch8(); if (CX == 0) ip = (uint16_t)(ip + d); break; }
        case 0xE4: AL = port_in8(fetch8()); break;
        case 0xE5: AX = port_in16(fetch8()); break;
        case 0xE6: port_out8(fetch8(), AL); break;
        case 0xE7: port_out16(fetch8(), AX); break;
        case 0xE8: {   /* call near */
            int16_t d = (int16_t)fetch16();
            uint16_t to = (uint16_t)(ip + d);
            PUSH(ip);
            if (!call_native(cs, to)) {
                ENTER_FRAME(near_frame_kind());
                ip = to;
            }
            break;
        }
        case 0xE9: { int16_t d = (int16_t)fetch16(); ip = (uint16_t)(ip + d); if (d < 0) IRQ_POLL(); break; }
        case 0xEA: {
            uint16_t to = fetch16(), ts = fetch16();
            if ((depth == 0 || frames[depth - 1] == 1 || frames[depth - 1] == 3) && files_driver_jump(ts, to, &cs, &ip)) {
                if (depth == 0)
                    goto done;
                depth--;
                break;
            }
            RecompFn fn = recomp_find(ts, to);
            if (fn && depth == 0) { fn(); goto done; }
            if (fn && (frames[depth - 1] == 1 || frames[depth - 1] == 3)) { tail_call_native(fn); depth--; break; }
            cs = ts;
            ip = to;
            break;
        }
        case 0xEB: { int8_t d = (int8_t)fetch8(); ip = (uint16_t)(ip + d); if (d < 0) IRQ_POLL(); break; }
        case 0xEC: AL = port_in8(DX); break;
        case 0xED: AX = port_in16(DX); break;
        case 0xEE: port_out8(DX, AL); break;
        case 0xEF: port_out16(DX, AX); break;
        case 0xF4: IRQ_POLL(); break;   /* hlt: wait for an interrupt */
        case 0xF5: cpu_set_cf(!CF()); break;
        case 0xF6: case 0xF7: {
            ModRM m;
            decode_modrm(&m);
            int wide = op & 1;
            switch (m.reg) {
            case 0: case 1:
                if (wide) alu(4, rm16(&m), fetch16(), 1);
                else alu(4, rm8(&m), fetch8(), 0);
                break;
            case 2:
                if (wide) set_rm16(&m, (uint16_t)~rm16(&m));
                else set_rm8(&m, (uint8_t)~rm8(&m));
                break;
            case 3:
                if (wide) set_rm16(&m, alu(5, 0, rm16(&m), 1));
                else set_rm8(&m, (uint8_t)alu(5, 0, rm8(&m), 0));
                break;
            case 4: if (wide) MUL16(rm16(&m)); else MUL8(rm8(&m)); break;
            case 5: if (wide) IMUL16(rm16(&m)); else IMUL8(rm8(&m)); break;
            case 6: if (wide) DIV16(rm16(&m)); else DIV8(rm8(&m)); break;
            case 7: if (wide) IDIV16(rm16(&m)); else IDIV8(rm8(&m)); break;
            }
            break;
        }
        case 0xF8: cpu_set_cf(0); break;
        case 0xF9: cpu_set_cf(1); break;
        case 0xFA: cpu.iflag = 0; break;
        case 0xFB: cpu.iflag = 1; break;
        case 0xFC: cpu.df = 0; break;
        case 0xFD: cpu.df = 1; break;
        case 0xFE: case 0xFF: {
            ModRM m;
            decode_modrm(&m);
            int wide = op == 0xFF;
            switch (m.reg) {
            case 0: case 1:
                if (wide) {
                    uint16_t r = (uint16_t)(rm16(&m) + (m.reg ? -1 : 1));
                    FLAGS_INCDEC(m.reg ? F_DEC16 : F_INC16, r);
                    set_rm16(&m, r);
                } else {
                    uint8_t r = (uint8_t)(rm8(&m) + (m.reg ? -1 : 1));
                    FLAGS_INCDEC(m.reg ? F_DEC8 : F_INC8, r);
                    set_rm8(&m, r);
                }
                break;
            case 2: {   /* call near indirect */
                uint16_t to = rm16(&m);
                PUSH(ip);
                if (!call_native(cs, to)) {
                    ENTER_FRAME(near_frame_kind());
                    ip = to;
                }
                break;
            }
            case 3: {   /* call far indirect */
                uint16_t to = RW(m.seg, m.off), ts = RW(m.seg, (uint16_t)(m.off + 2));
                PUSH(cs);
                PUSH(ip);
                if (ts == BIOS_SEG) { machine_builtin_vector(to); break; }
                if (!call_native(ts, to)) {
                    ENTER_FRAME(1);
                    cs = ts;
                    ip = to;
                }
                break;
            }
            case 4: ip = rm16(&m); break;
            case 5: {
                uint16_t to = RW(m.seg, m.off), ts = RW(m.seg, (uint16_t)(m.off + 2));
                if (ts == BIOS_SEG && depth == 0) { machine_builtin_vector(to); goto done; }
                if ((depth == 0 || frames[depth - 1] == 1 || frames[depth - 1] == 3) && files_driver_jump(ts, to, &cs, &ip)) {
                    if (depth == 0)
                        goto done;
                    depth--;
                    break;
                }
                RecompFn fn = recomp_find(ts, to);
                if (fn && depth == 0) { fn(); goto done; }
                if (fn && (frames[depth - 1] == 1 || frames[depth - 1] == 3)) { tail_call_native(fn); depth--; break; }
                cs = ts;
                ip = to;
                break;
            }
            case 6: PUSH(rm16(&m)); break;
            default: goto bad;
            }
            break;
        }
        default:
        bad:
            fprintf(stderr, "interp: unknown opcode %02x at %04x:%04x\n", op, cs, start_ip);
            machine_fatal();
        }
    }
done:
    cs = save_cs;
    ip = save_ip;
    (void)frames;
}
#undef ENTER_FRAME
#undef DROP_LEFT_FRAMES
#endif
