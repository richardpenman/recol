/* The emulated CPU's helpers: flags, the arithmetic with special flag rules, string
 * instructions, and dispatch of indirect calls and interrupts to the recompiled functions. */
#include "cpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "machine.h"

Cpu cpu;
uint32_t ret_stack[RET_STACK_MAX];
int cpu_trace;
uint32_t cpu_where;

void cpu_trace_enter(uint16_t seg, uint16_t off)
{
    fprintf(stderr, "> %04x:%04x (loop %04x:%04x) d%d ax=%04x bx=%04x cx=%04x dx=%04x si=%04x di=%04x bp=%04x sp=%04x ds=%04x es=%04x [sp]=%04x %04x %04x %04x %04x %04x\n",
            seg, off, cpu_where >> 16, cpu_where & 0xFFFF, ret_sp, AX, BX, CX, DX, SI, DI, BP, SP, DS, ES, RW(SS, SP), RW(SS, SP + 2), RW(SS, SP + 4),
            RW(SS, SP + 6), RW(SS, SP + 8), RW(SS, SP + 10));
}
int ret_sp, unwind_to = -1;

void cpu_ret_overflow(void)
{
    fprintf(stderr, "recol: calls nested too deeply\n");
    machine_fatal();
}

#ifndef RECOL_STANDALONE
/* A jump to the return address of a call in progress: unwind to it. */
static int unwind_to_return(uint16_t seg, uint16_t off)
{
    uint32_t key = (uint32_t)seg << 16 | off;
    for (int k = ret_sp - 1; k >= 0; k--)
        if (ret_stack[k] == key) {
            unwind_to = k;
            return 1;
        }
    return 0;
}
#endif
uint8_t mem[MEM_SIZE + 0x10000];

int PF(void)
{
    uint8_t v;
    if (cpu.fop == F_EXPL)
        return (cpu.fexpl >> 2) & 1;
    v = (uint8_t)cpu.fr;
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return !(v & 1);
}

static int AF(void)
{
    switch (cpu.fop) {
    case F_ADD8: case F_ADD16: case F_SUB8: case F_SUB16:
        return ((cpu.fa ^ cpu.fb ^ cpu.fr) >> 4) & 1;
    case F_INC8: case F_INC16: return (cpu.fr & 0xF) == 0;
    case F_DEC8: case F_DEC16: return (cpu.fr & 0xF) == 0xF;
    case F_EXPL: return (cpu.fexpl >> 4) & 1;
    default: return 0;
    }
}

uint16_t cpu_get_flags(void)
{
    uint16_t f = (uint16_t)(0x0002 | CF() | PF() << 2 | AF() << 4 | ZF() << 6 | SF() << 7 |
                            cpu.iflag << 9 | cpu.df << 10 | OF() << 11);
    if (cpu.fop == F_EXPL)
        f |= cpu.fexpl & 0x7100; /* NT, IOPL, TF as last set (a 386 keeps them in real mode) */
    return f;
}

void cpu_set_flags(uint16_t f)
{
    cpu.fop = F_EXPL;
    cpu.fexpl = f;
    cpu.df = (f >> 10) & 1;
    cpu.iflag = (f >> 9) & 1;
}

void cpu_set_cf(int c)
{
    uint16_t f = cpu_get_flags();
    cpu_set_flags((uint16_t)((f & ~1u) | (c ? 1 : 0)));
}

static void set_cf_of(int cf, int of)
{
    uint16_t f = cpu_get_flags();
    f = (uint16_t)((f & ~0x0801u) | (cf ? 1 : 0) | (of ? 0x800 : 0));
    cpu_set_flags(f);
}

/* ---- shifts and rotates ---- */
#define SHIFT_FLAGS(bits, r, cf, of) (cpu.fop = F_SHF##bits, cpu.fr = (r), cpu.fcf = (uint8_t)(cf), cpu.fof = (uint8_t)(of))

uint8_t SHL8(uint8_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    uint32_t r = (uint32_t)v << c;
    SHIFT_FLAGS(8, r & 0xFF, (r >> 8) & 1, ((r >> 7) & 1) ^ ((r >> 8) & 1));
    return (uint8_t)r;
}
uint16_t SHL16(uint16_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    uint32_t r = (uint32_t)v << c;
    SHIFT_FLAGS(16, r & 0xFFFF, (r >> 16) & 1, ((r >> 15) & 1) ^ ((r >> 16) & 1));
    return (uint16_t)r;
}
uint8_t SHR8(uint8_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    uint8_t r = c > 8 ? 0 : (uint8_t)(v >> c);
    SHIFT_FLAGS(8, r, c > 8 ? 0 : (v >> (c - 1)) & 1, (v >> 7) & 1);
    return r;
}
uint16_t SHR16(uint16_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    uint16_t r = c > 16 ? 0 : (uint16_t)(v >> c);
    SHIFT_FLAGS(16, r, c > 16 ? 0 : (v >> (c - 1)) & 1, (v >> 15) & 1);
    return r;
}
uint8_t SAR8(uint8_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    int s = (int8_t)v;
    int cc = c > 8 ? 8 : c;
    uint8_t r = (uint8_t)(s >> cc);
    SHIFT_FLAGS(8, r, (s >> (cc - 1)) & 1, 0);
    return r;
}
uint16_t SAR16(uint16_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    int s = (int16_t)v;
    int cc = c > 16 ? 16 : c;
    uint16_t r = (uint16_t)(s >> cc);
    SHIFT_FLAGS(16, r, (s >> (cc - 1)) & 1, 0);
    return r;
}
uint8_t ROL8(uint8_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    c &= 7;
    uint8_t r = (uint8_t)(v << c | v >> ((8 - c) & 7));
    set_cf_of(r & 1, ((r >> 7) ^ r) & 1);
    return r;
}
uint16_t ROL16(uint16_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    c &= 15;
    uint16_t r = (uint16_t)(v << c | v >> ((16 - c) & 15));
    set_cf_of(r & 1, ((r >> 15) ^ r) & 1);
    return r;
}
uint8_t ROR8(uint8_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    c &= 7;
    uint8_t r = (uint8_t)(v >> c | v << ((8 - c) & 7));
    set_cf_of(r >> 7, ((r >> 7) ^ (r >> 6)) & 1);
    return r;
}
uint16_t ROR16(uint16_t v, uint8_t c)
{
    c &= 31;
    if (!c) return v;
    c &= 15;
    uint16_t r = (uint16_t)(v >> c | v << ((16 - c) & 15));
    set_cf_of(r >> 15, ((r >> 15) ^ (r >> 14)) & 1);
    return r;
}
uint8_t RCL8(uint8_t v, uint8_t c)
{
    c = (uint8_t)((c & 31) % 9);
    if (!c) return v;
    int cf = CF();
    for (; c; c--) {
        int out = v >> 7;
        v = (uint8_t)(v << 1 | cf);
        cf = out;
    }
    set_cf_of(cf, ((v >> 7) ^ cf) & 1);
    return v;
}
uint16_t RCL16(uint16_t v, uint8_t c)
{
    c = (uint8_t)((c & 31) % 17);
    if (!c) return v;
    int cf = CF();
    for (; c; c--) {
        int out = v >> 15;
        v = (uint16_t)(v << 1 | cf);
        cf = out;
    }
    set_cf_of(cf, ((v >> 15) ^ cf) & 1);
    return v;
}
uint8_t RCR8(uint8_t v, uint8_t c)
{
    c = (uint8_t)((c & 31) % 9);
    if (!c) return v;
    int cf = CF();
    int of = ((v >> 7) ^ cf) & 1;
    for (; c; c--) {
        int out = v & 1;
        v = (uint8_t)(v >> 1 | cf << 7);
        cf = out;
    }
    set_cf_of(cf, of);
    return v;
}
uint16_t RCR16(uint16_t v, uint8_t c)
{
    c = (uint8_t)((c & 31) % 17);
    if (!c) return v;
    int cf = CF();
    int of = ((v >> 15) ^ cf) & 1;
    for (; c; c--) {
        int out = v & 1;
        v = (uint16_t)(v >> 1 | cf << 15);
        cf = out;
    }
    set_cf_of(cf, of);
    return v;
}

/* ---- multiplication and division ---- */
void MUL8(uint8_t v)
{
    AX = (uint16_t)(AL * v);
    SHIFT_FLAGS(8, AL, AH != 0, AH != 0);
}
void MUL16(uint16_t v)
{
    uint32_t r = (uint32_t)AX * v;
    AX = (uint16_t)r;
    DX = (uint16_t)(r >> 16);
    SHIFT_FLAGS(16, AX, DX != 0, DX != 0);
}
void IMUL8(uint8_t v)
{
    int r = (int8_t)AL * (int8_t)v;
    AX = (uint16_t)r;
    int ov = r != (int8_t)r;
    SHIFT_FLAGS(8, AL, ov, ov);
}
void IMUL16(uint16_t v)
{
    int32_t r = (int32_t)(int16_t)AX * (int16_t)v;
    AX = (uint16_t)r;
    DX = (uint16_t)((uint32_t)r >> 16);
    int ov = r != (int16_t)r;
    SHIFT_FLAGS(16, AX, ov, ov);
}
uint16_t IMUL16_2(uint16_t a, uint16_t b)
{
    int32_t r = (int32_t)(int16_t)a * (int16_t)b;
    int ov = r != (int16_t)r;
    SHIFT_FLAGS(16, (uint16_t)r, ov, ov);
    return (uint16_t)r;
}

static void divide_error(void)
{
    /* The program installs its own int 0 handler (the C runtime's "divide error"). */
    cpu_int(0);
}

void DIV8(uint8_t v)
{
    if (!v || AX / v > 0xFF) { divide_error(); return; }
    uint16_t a = AX;
    AL = (uint8_t)(a / v);
    AH = (uint8_t)(a % v);
}
void DIV16(uint16_t v)
{
    uint32_t a = (uint32_t)DX << 16 | AX;
    if (!v || a / v > 0xFFFF) { divide_error(); return; }
    AX = (uint16_t)(a / v);
    DX = (uint16_t)(a % v);
}
void IDIV8(uint8_t v)
{
    int a = (int16_t)AX, d = (int8_t)v;
    if (!d) { divide_error(); return; }
    int q = a / d;
    if (q > 127 || q < -128) { divide_error(); return; }
    AL = (uint8_t)q;
    AH = (uint8_t)(a % d);
}
void IDIV16(uint16_t v)
{
    int32_t a = (int32_t)((uint32_t)DX << 16 | AX), d = (int16_t)v;
    if (!d) { divide_error(); return; }
    if (a == INT32_MIN && d == -1) { divide_error(); return; }
    int32_t q = a / d;
    if (q > 32767 || q < -32768) { divide_error(); return; }
    AX = (uint16_t)q;
    DX = (uint16_t)(a % d);
}

void cpu_daa(void)
{
    uint16_t f = cpu_get_flags();
    int cf = f & 1, af = (f >> 4) & 1;
    uint8_t al = AL, old = AL;
    if ((al & 0xF) > 9 || af) { al += 6; af = 1; } else af = 0;
    if (old > 0x99 || cf) { al += 0x60; cf = 1; } else cf = 0;
    AL = al;
    cpu.fop = F_LOG8; cpu.fr = al;
    f = cpu_get_flags();
    cpu_set_flags((uint16_t)((f & ~0x11u) | cf | af << 4));
}
void cpu_das(void)
{
    uint16_t f = cpu_get_flags();
    int cf = f & 1, af = (f >> 4) & 1;
    uint8_t al = AL, old = AL;
    if ((al & 0xF) > 9 || af) { al -= 6; af = 1; } else af = 0;
    if (old > 0x99 || cf) { al -= 0x60; cf = 1; } else cf = 0;
    AL = al;
    cpu.fop = F_LOG8; cpu.fr = al;
    f = cpu_get_flags();
    cpu_set_flags((uint16_t)((f & ~0x11u) | cf | af << 4));
}
void cpu_aaa(void)
{
    uint16_t f = cpu_get_flags();
    int c = (AL & 0xF) > 9 || ((f >> 4) & 1);
    if (c) { AX += 0x106; }
    AL &= 0xF;
    cpu_set_flags((uint16_t)((f & ~0x11u) | (c ? 0x11 : 0)));
}
void cpu_aas(void)
{
    uint16_t f = cpu_get_flags();
    int c = (AL & 0xF) > 9 || ((f >> 4) & 1);
    if (c) { AX -= 6; AH -= 1; }
    AL &= 0xF;
    cpu_set_flags((uint16_t)((f & ~0x11u) | (c ? 0x11 : 0)));
}

/* ---- string instructions ---- */
#define STEP(n) (cpu.df ? -(n) : (n))
#define REPEAT(...)                                     \
    do {                                                 \
        if (mode == ONCE) { __VA_ARGS__; break; }               \
        while (CX) { __VA_ARGS__; CX--; }                       \
    } while (0)
#define REPEAT_COND(...)                                \
    do {                                                 \
        if (mode == ONCE) { __VA_ARGS__; break; }               \
        while (CX) {                                     \
            __VA_ARGS__;                                 \
            CX--;                                        \
            if (mode == REPE && !ZF()) break;            \
            if (mode == REPNE && ZF()) break;            \
        }                                                \
    } while (0)

void STR_MOVSB(int mode, uint16_t seg)
{
    REPEAT((WB(ES, DI, RB(seg, SI)), SI += STEP(1), DI += STEP(1)));
}
void STR_MOVSW(int mode, uint16_t seg)
{
    REPEAT((WW(ES, DI, RW(seg, SI)), SI += STEP(2), DI += STEP(2)));
}
void STR_STOSB(int mode, uint16_t seg)
{
    (void)seg;
    REPEAT((WB(ES, DI, AL), DI += STEP(1)));
}
void STR_STOSW(int mode, uint16_t seg)
{
    (void)seg;
    REPEAT((WW(ES, DI, AX), DI += STEP(2)));
}
void STR_LODSB(int mode, uint16_t seg)
{
    REPEAT((AL = RB(seg, SI), SI += STEP(1)));
}
void STR_LODSW(int mode, uint16_t seg)
{
    REPEAT((AX = RW(seg, SI), SI += STEP(2)));
}
void STR_SCASB(int mode, uint16_t seg)
{
    (void)seg;
    REPEAT_COND({
        uint8_t b = RB(ES, DI);
        FLAGS(F_SUB8, AL, b, (uint32_t)AL - b);
        DI += STEP(1);
    });
}
void STR_SCASW(int mode, uint16_t seg)
{
    (void)seg;
    REPEAT_COND({
        uint16_t b = RW(ES, DI);
        FLAGS(F_SUB16, AX, b, (uint32_t)AX - b);
        DI += STEP(2);
    });
}
void STR_CMPSB(int mode, uint16_t seg)
{
    REPEAT_COND({
        uint8_t a = RB(seg, SI), b = RB(ES, DI);
        FLAGS(F_SUB8, a, b, (uint32_t)a - b);
        SI += STEP(1);
        DI += STEP(1);
    });
}
void STR_CMPSW(int mode, uint16_t seg)
{
    REPEAT_COND({
        uint16_t a = RW(seg, SI), b = RW(ES, DI);
        FLAGS(F_SUB16, a, b, (uint32_t)a - b);
        SI += STEP(2);
        DI += STEP(2);
    });
}
void STR_OUTSB(int mode, uint16_t seg)
{
    REPEAT((port_out8(DX, RB(seg, SI)), SI += STEP(1)));
}
void STR_INSB(int mode, uint16_t seg)
{
    (void)seg;
    REPEAT((WB(ES, DI, port_in8(DX)), DI += STEP(1)));
}

/* ---- dispatch ---- */
static RecompFn find_exact(uint16_t seg, uint16_t off)
{
    int lo = 0, hi = recomp_table_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        const RecompFunc *f = &recomp_table[mid];
        if (f->seg == seg && f->off == off)
            return f->fn;
        if (f->seg < seg || (f->seg == seg && f->off < off))
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return NULL;
}

/* The native functions and the thunks by linear address (the same code is reached through
 * different segment:offset spellings), sorted for a binary search; made on first use, and again
 * if the table changes (the independent build fills it at load time). */
typedef struct { uint32_t lin; RecompFn fn; } LinearEntry;
static LinearEntry *linear_index;
static int linear_count, linear_made_for = -1;

static int by_linear(const void *a, const void *b)
{
    uint32_t x = ((const LinearEntry *)a)->lin, y = ((const LinearEntry *)b)->lin;
    return x < y ? -1 : x > y;
}

static void make_linear_index(void)
{
    free(linear_index);
    linear_index = malloc(sizeof *linear_index * (size_t)(recomp_thunk_count + recomp_table_count + 1));
    linear_count = 0;
    for (int i = 0; i < recomp_thunk_count; i++)     /* the thunks first: they win a tie */
        linear_index[linear_count++] = (LinearEntry){recomp_thunks[i].lin, recomp_thunks[i].fn};
    for (int i = 0; i < recomp_table_count; i++)
        linear_index[linear_count++] = (LinearEntry){LIN(recomp_table[i].seg, recomp_table[i].off), recomp_table[i].fn};
    /* (a stable order for equal keys: insertion sort, the table being mostly sorted already) */
    for (int i = 1; i < linear_count; i++) {
        LinearEntry e = linear_index[i];
        int j = i - 1;
        while (j >= 0 && by_linear(&linear_index[j], &e) > 0) {
            linear_index[j + 1] = linear_index[j];
            j--;
        }
        linear_index[j + 1] = e;
    }
    linear_made_for = recomp_table_count;
}

static RecompFn find_linear(uint32_t lin)
{
    if (linear_made_for != recomp_table_count)
        make_linear_index();
    int lo = 0, hi = linear_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (linear_index[mid].lin < lin)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return lo < linear_count && linear_index[lo].lin == lin ? linear_index[lo].fn : NULL;
}

/* The two searches' results by segment:offset, found or not, kept for the calls to come: the
 * interpreter looks up every call it makes (most of them to code it goes on interpreting), and
 * the binary searches took a sixth of its time. Emptied when the table changes. */
enum { CALL_CACHE_SIZE = 4096 };
static struct CallCacheEntry {
    uint32_t key;               /* seg << 16 | off, + 1 (0: empty) */
    RecompFn exact, linear;
} call_cache[CALL_CACHE_SIZE];
static int call_cache_made_for = -1;

static const struct CallCacheEntry *call_lookup(uint16_t seg, uint16_t off)
{
    if (call_cache_made_for != recomp_table_count) {
        memset(call_cache, 0, sizeof call_cache);
        call_cache_made_for = recomp_table_count;
    }
    uint32_t key = ((uint32_t)seg << 16 | off) + 1;
    struct CallCacheEntry *e = &call_cache[(key * 2654435761u) >> 20];
    if (e->key != key) {
        e->key = key;
        e->exact = find_exact(seg, off);
        e->linear = e->exact ? NULL : find_linear(LIN(seg, off));
    }
    return e;
}

int cpu_interpret_only;

RecompFn recomp_find(uint16_t seg, uint16_t off)
{
    if (cpu_interpret_only)
        return NULL;
    const struct CallCacheEntry *e = call_lookup(seg, off);
    RecompFn fn = e->exact;
    if (!fn && seg != BIOS_SEG)
        fn = e->linear;
    return fn;
}

#ifdef RECOL_STANDALONE
/* The standalone build (docs/STANDALONE.md): the C function at the address, else the end of the
 * program with the address (there is no code to interpret). */
void cpu_call_far(uint16_t seg, uint16_t off)
{
    const struct CallCacheEntry *e = call_lookup(seg, off);
    RecompFn fn = e->exact;
    if (!fn && seg == BIOS_SEG) {
        /* a chained-to original interrupt vector: iret frame (flags) is on the stack */
        machine_builtin_vector(off);
        return;
    }
    if (!fn)
        fn = e->linear;
    if (!fn && machine_foreign_call(seg, off))
        return;
    if (!fn) {
        standalone_missing(seg, off);
        return;
    }
    fn();
}
#else
void cpu_call_far(uint16_t seg, uint16_t off)
{
    const struct CallCacheEntry *e = cpu_interpret_only ? NULL : call_lookup(seg, off);
    RecompFn fn = e ? e->exact : NULL, linear = e ? e->linear : NULL;
    if (!fn && seg == BIOS_SEG) {
        /* a chained-to original interrupt vector: iret frame (flags) is on the stack */
        machine_builtin_vector(off);
        return;
    }
    if (!fn && machine_foreign_call(seg, off))
        return;
    if (!fn && !cpu_interpret_only)
        fn = linear;
    if (!fn && unwind_to_return(seg, off))
        return;
    if (!fn) {
        /* code the recompiler did not see: interpret it */
        interp_run(seg, off);
        return;
    }
    fn();
}
#endif

void cpu_call_near(uint16_t seg, uint16_t off) { cpu_call_far(seg, off); }
void cpu_tail_near(uint16_t seg, uint16_t off) { cpu_call_far(seg, off); }

void cpu_int(uint8_t n)
{
    uint16_t off = RW(0, n * 4), seg = RW(0, n * 4 + 2);
    if ((seg == BIOS_SEG && off == n) || (seg == EMS_DEVICE_SEG && n == 0x67 && off == 0x67)) {
        machine_interrupt(n);
        return;
    }
    PUSH(cpu_get_flags());
    PUSH(0xFFFF);  /* the return address: unused, the C call returns */
    PUSH(n);
    cpu.iflag = 0;
    cpu_call_far(seg, off);
}

void cpu_bad_code(uint16_t seg, uint16_t off)
{
#ifdef RECOL_STANDALONE
    standalone_missing(seg, off);   /* (only the recompiled code comes here) */
#else
    /* execution went on past the code the recompiler decoded: interpret the rest of the function */
    interp_run(seg, off);
#endif
}

void cpu_unsupported(uint16_t seg, uint16_t off)
{
    fprintf(stderr, "recol: the function at %04x:%04x uses an unsupported instruction\n", seg, off);
    machine_fatal();
}

void cpu_halt(void)
{
    fprintf(stderr, "recol: hlt\n");
    machine_fatal();
}
