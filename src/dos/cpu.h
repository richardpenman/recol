/* The emulated machine state the recompiled program (tools/recomp/recomp.py) runs on: the
 * registers of an 8086/286, its flags (evaluated lazily from the last operation), and the
 * 1 MB of real-mode memory. The code itself is native C; only its data lives here. */
#ifndef RECOL_CPU_H
#define RECOL_CPU_H

#include <stddef.h>
#include <stdint.h>

typedef union {
    uint16_t w;
    struct { uint8_t l, h; } b;   /* little-endian hosts only (checked at start-up) */
} Reg;

enum {
    F_ADD8, F_ADD16, F_SUB8, F_SUB16, F_LOG8, F_LOG16, F_INC8, F_INC16, F_DEC8, F_DEC16,
    F_SHF8, F_SHF16,   /* CF and OF explicit (fcf, fof), the rest from the result */
    F_EXPL             /* all flags in fexpl */
};

typedef struct {
    Reg a, b, c, d;
    uint16_t si, di, bp, sp;
    uint16_t ds, es, ss;
    uint8_t df, iflag;
    uint8_t fop, fcf, fof;
    uint32_t fa, fb, fr;
    uint16_t fexpl;
    int irq_countdown;
} Cpu;

extern Cpu cpu;
extern uint8_t mem[];

#define MEM_SIZE 0x110000

#define AX cpu.a.w
#define BX cpu.b.w
#define CX cpu.c.w
#define DX cpu.d.w
#define AL cpu.a.b.l
#define AH cpu.a.b.h
#define BL cpu.b.b.l
#define BH cpu.b.b.h
#define CL cpu.c.b.l
#define CH cpu.c.b.h
#define DL cpu.d.b.l
#define DH cpu.d.b.h
#define SI cpu.si
#define DI cpu.di
#define BP cpu.bp
#define SP cpu.sp
#define DS cpu.ds
#define ES cpu.es
#define SS cpu.ss

#define LIN(s, o) ((((uint32_t)(uint16_t)(s)) << 4) + (uint16_t)(o))
/* A debugging aid for the resizable screen (src/game/widescreen.c): built with -DRECOL_HOST_TRAP,
 * any access to the memory behind a host surface's pointer (HOST_SEGMENT:0x10, past 1 MB, onwards)
 * is reported, with where the interpreter was. */
#ifdef RECOL_HOST_TRAP
void host_trap(uint32_t address, int write);
#define HOST_TRAP(a, w) do { if ((a) >= 0x100000u) host_trap(a, w); } while (0)
#else
#define HOST_TRAP(a, w) do { } while (0)
#endif
static inline uint8_t RB(uint16_t s, uint16_t o) { HOST_TRAP(LIN(s, o), 0); return mem[LIN(s, o)]; }
static inline uint16_t RW(uint16_t s, uint16_t o)
{
    uint32_t a = LIN(s, o);
    HOST_TRAP(a, 0);
    return (uint16_t)(mem[a] | mem[a + 1] << 8);
}
static inline void WB(uint16_t s, uint16_t o, uint8_t v) { HOST_TRAP(LIN(s, o), 1); mem[LIN(s, o)] = v; }
static inline void WW(uint16_t s, uint16_t o, uint16_t v)
{
    uint32_t a = LIN(s, o);
    HOST_TRAP(a, 1);
    mem[a] = (uint8_t)v;
    mem[a + 1] = (uint8_t)(v >> 8);
}

static inline void PUSH(uint16_t v) { SP -= 2; WW(SS, SP, v); }
static inline uint16_t POP(void) { uint16_t v = RW(SS, SP); SP += 2; return v; }

/* ---- flags ---- */
#define FLAGS(op, a_, b_, r_) (cpu.fop = (op), cpu.fa = (a_), cpu.fb = (b_), cpu.fr = (r_))
#define FLAGS_INCDEC(op, r_) (cpu.fcf = (uint8_t)CF(), cpu.fop = (op), cpu.fr = (r_))

static inline int CF(void)
{
    switch (cpu.fop) {
    case F_ADD8: case F_SUB8: return (cpu.fr >> 8) & 1;
    case F_ADD16: case F_SUB16: return (cpu.fr >> 16) & 1;
    case F_LOG8: case F_LOG16: return 0;
    case F_EXPL: return cpu.fexpl & 1;
    default: return cpu.fcf;
    }
}
static inline int is8(void) { return cpu.fop != F_EXPL && !(cpu.fop & 1); }
static inline int ZF(void)
{
    if (cpu.fop == F_EXPL) return (cpu.fexpl >> 6) & 1;
    return (cpu.fr & (is8() ? 0xFFu : 0xFFFFu)) == 0;
}
static inline int SF(void)
{
    if (cpu.fop == F_EXPL) return (cpu.fexpl >> 7) & 1;
    return (cpu.fr >> (is8() ? 7 : 15)) & 1;
}
static inline int OF(void)
{
    unsigned top = is8() ? 7 : 15;
    switch (cpu.fop) {
    case F_ADD8: case F_ADD16: return (((cpu.fa ^ cpu.fr) & (cpu.fb ^ cpu.fr)) >> top) & 1;
    case F_SUB8: case F_SUB16: return (((cpu.fa ^ cpu.fb) & (cpu.fa ^ cpu.fr)) >> top) & 1;
    case F_LOG8: case F_LOG16: return 0;
    case F_INC8: return (cpu.fr & 0xFF) == 0x80;
    case F_INC16: return (cpu.fr & 0xFFFF) == 0x8000;
    case F_DEC8: return (cpu.fr & 0xFF) == 0x7F;
    case F_DEC16: return (cpu.fr & 0xFFFF) == 0x7FFF;
    case F_EXPL: return (cpu.fexpl >> 11) & 1;
    default: return cpu.fof;
    }
}
int PF(void);
uint16_t cpu_get_flags(void);
void cpu_set_flags(uint16_t f);
void cpu_set_cf(int c);

/* ---- arithmetic with special flag rules ---- */
uint8_t SHL8(uint8_t v, uint8_t c);
uint16_t SHL16(uint16_t v, uint8_t c);
uint8_t SHR8(uint8_t v, uint8_t c);
uint16_t SHR16(uint16_t v, uint8_t c);
uint8_t SAR8(uint8_t v, uint8_t c);
uint16_t SAR16(uint16_t v, uint8_t c);
uint8_t ROL8(uint8_t v, uint8_t c);
uint16_t ROL16(uint16_t v, uint8_t c);
uint8_t ROR8(uint8_t v, uint8_t c);
uint16_t ROR16(uint16_t v, uint8_t c);
uint8_t RCL8(uint8_t v, uint8_t c);
uint16_t RCL16(uint16_t v, uint8_t c);
uint8_t RCR8(uint8_t v, uint8_t c);
uint16_t RCR16(uint16_t v, uint8_t c);
void MUL8(uint8_t v);
void MUL16(uint16_t v);
void IMUL8(uint8_t v);
void IMUL16(uint16_t v);
uint16_t IMUL16_2(uint16_t a, uint16_t b);
void DIV8(uint8_t v);
void DIV16(uint16_t v);
void IDIV8(uint8_t v);
void IDIV16(uint16_t v);
void cpu_daa(void);
void cpu_das(void);
void cpu_aaa(void);
void cpu_aas(void);

/* ---- string instructions: mode ONCE, REP, REPE, REPNE; seg = the source's segment ---- */
enum { ONCE, REP, REPE, REPNE };
void STR_MOVSB(int mode, uint16_t seg);
void STR_MOVSW(int mode, uint16_t seg);
void STR_STOSB(int mode, uint16_t seg);
void STR_STOSW(int mode, uint16_t seg);
void STR_LODSB(int mode, uint16_t seg);
void STR_LODSW(int mode, uint16_t seg);
void STR_SCASB(int mode, uint16_t seg);
void STR_SCASW(int mode, uint16_t seg);
void STR_CMPSB(int mode, uint16_t seg);
void STR_CMPSW(int mode, uint16_t seg);
void STR_OUTSB(int mode, uint16_t seg);
void STR_INSB(int mode, uint16_t seg);

/* ---- control transfer ---- */
#define RET_NEAR(n) (SP += 2 + (n))
#define RET_FAR(n) (SP += 4 + (n))
#define RET_IRET() do { SP += 4; cpu_set_flags(POP()); } while (0)

typedef void (*RecompFn)(void);
typedef struct { uint16_t seg, off; RecompFn fn; } RecompFunc;
#if defined(RECOL_INDEPENDENT) || defined(RECOL_STANDALONE)
/* The independent and standalone builds: the replacements of src/game, placed at start-up
 * (tools/lift_table.py). */
extern RecompFunc recomp_table[];
extern int recomp_table_count;
#else
extern const RecompFunc recomp_table[];
extern const int recomp_table_count;
#endif
/* The .RTLink thunks (linear address -> the function they jump to), for calls through pointers. */
typedef struct { uint32_t lin; RecompFn fn; } RecompThunk;
#ifdef RECOL_STANDALONE
/* (the standalone build: resolved at start-up from src/dos/standalone_layout.h) */
extern RecompThunk recomp_thunks[];
extern int recomp_thunk_count;
#else
extern const RecompThunk recomp_thunks[];
extern const int recomp_thunk_count;
#endif

/* The return addresses of the calls in progress (seg << 16 | off), so that a jump to one of
 * them (the C runtime returning by jmp, longjmp) can unwind the C calls back to it. */
#define RET_STACK_MAX 8192
extern uint32_t ret_stack[RET_STACK_MAX];
extern int ret_sp, unwind_to;
void cpu_ret_overflow(void);
#define CALL(s, o, call)                                                       \
    do {                                                                       \
        if (ret_sp >= RET_STACK_MAX) cpu_ret_overflow();                       \
        ret_stack[ret_sp++] = (uint32_t)(s) << 16 | (o);                       \
        call;                                                                  \
        if (--ret_sp, unwind_to >= 0) {                                        \
            if (unwind_to == ret_sp) unwind_to = -1;                           \
            else return;                                                       \
        }                                                                      \
    } while (0)

/* The random seed, if fixed (RECOL_SEED), else -1: see HOOKS in tools/recomp/recomp.py. */
extern long machine_seed;

/* RECOL_TRACE_CALLS: log every function entered (development). */
extern int cpu_trace;
void cpu_trace_enter(uint16_t seg, uint16_t off);
#define TRACE_ENTER(s, o) do { if (cpu_trace) cpu_trace_enter(s, o); } while (0)

/* Call the function at seg:off (return address already pushed). */
void cpu_call_far(uint16_t seg, uint16_t off);
void cpu_call_near(uint16_t seg, uint16_t off);
/* An indirect jump leaving the current function: continue at seg:off, as a tail call. */
void cpu_tail_near(uint16_t seg, uint16_t off);
void cpu_int(uint8_t n);
/* Interpret the program's code from seg:off until it returns (src/dos/interp.c; not in the
 * standalone build). */
void interp_run(uint16_t seg, uint16_t off);
/* The function (recompiled or replacement) at seg:off, or NULL. */
RecompFn recomp_find(uint16_t seg, uint16_t off);
/* Everything through the interpreter, none of the recompiled code (RECOL_INTERPRET). */
extern int cpu_interpret_only;
void cpu_bad_code(uint16_t seg, uint16_t off);
void cpu_unsupported(uint16_t seg, uint16_t off);
void cpu_halt(void);

/* ---- I/O ports (src/dos/ports.c) ---- */
uint8_t port_in8(uint16_t port);
uint16_t port_in16(uint16_t port);
void port_out8(uint16_t port, uint8_t v);
void port_out16(uint16_t port, uint16_t v);
/* The sound hardware's ports (the OPL, the Sound Blaster, the MPU, the DMA controllers, the
 * interrupt masks): their writes captured, for the replacement verification (src/game/lift.c
 * compares the original's and the replacement's), and with RECOL_PORT_LOG=file written to the
 * file with the time (tests/verify_sound_driver.py compares whole games). */
typedef struct {
    uint32_t *writes;   /* port << 8 | value */
    size_t count, capacity;
} PortCapture;
extern PortCapture *port_capture;   /* while set, the writes are appended to it */
extern int port_log_paused;         /* while set, RECOL_PORT_LOG does not log */
int port_is_sound(uint16_t port);

/* ---- hardware interrupts: polled at loops' back edges ---- */
void cpu_irq_service(void);
extern int cpu_irq_hold;   /* no hardware interrupts while set (the replacement verification) */
extern const char *cpu_irq_hold_owner;  /* the replacement being checked */
extern long cpu_irq_hold_polls;         /* interrupt polls while held (a call waiting for the clock never returns) */
extern uint32_t cpu_where;   /* seg << 16 | off of the last loop back edge (diagnostics) */
#define IRQ_POLL() do { if (--cpu.irq_countdown <= 0) cpu_irq_service(); } while (0)
#define IRQ_POLL_AT(s, o) do { cpu_where = (uint32_t)(s) << 16 | (o); IRQ_POLL(); } while (0)

#endif
