"""Differential test of the recompiler's instruction translation against Unicorn.

Every distinct form of data-processing instruction in VICEROY.EXE (mnemonic + operand shapes)
is translated by the recompiler's Emitter into a C test function; the same instruction bytes run
in Unicorn (x86, 16-bit). Both start from the same random registers, flags and memory, and the
resulting registers, defined flags and memory must agree.

    python tools/recomp/insn_test.py GAME/VICEROY.EXE [--per N] [--limit M]
"""
import argparse, os, re, random, subprocess, sys, struct, tempfile
from collections import OrderedDict

sys.path.insert(0, os.path.dirname(__file__))
import recomp  # noqa: E402
from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_SI,
                               UC_X86_REG_DI, UC_X86_REG_BP, UC_X86_REG_SP, UC_X86_REG_DS, UC_X86_REG_ES,
                               UC_X86_REG_SS, UC_X86_REG_CS, UC_X86_REG_IP, UC_X86_REG_FLAGS)

REPO = recomp.REPO
DSEG, CSEG = 0x1000, 0x3000
LO, HI = 0x10000, 0x40000     # the memory that is randomised and compared
REGS = [UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_SI, UC_X86_REG_DI,
        UC_X86_REG_BP, UC_X86_REG_SP, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS]
SKIP = re.compile(r'^(j|call|lcall|ljmp|ret|retf|iret|int|into|loop|hlt|in|out|ins|outs|rep outs|rep ins|'
                  r'cli|sti|popf|enter|leave|nop|bound|arpl|lock|wait|f|insw|insb)')
ARITH, LOGIC, ALL = 0x8D5, 0x8C4 | 0x001 | 0x800, 0xCD5


def flag_mask(m, i):
    base = m.split()[-1]
    if base in ('add', 'adc', 'sub', 'sbb', 'cmp', 'neg', 'inc', 'dec', 'cmpsb', 'cmpsw', 'scasb', 'scasw'):
        return 0x8D5
    if base in ('and', 'or', 'xor', 'test'):
        return 0x8C5
    if base in ('shl', 'sal', 'shr', 'sar'):
        return None   # depends on the count: decided per run
    if base in ('rol', 'ror', 'rcl', 'rcr'):
        return None
    if base in ('mul', 'imul'):
        return 0x801
    if base in ('div', 'idiv', 'aam', 'aad'):
        return 0
    if base in ('daa', 'das'):
        return 0x0D5
    if base in ('aaa', 'aas'):
        return 0x011
    return 0xCD5


def shape(i):
    return i.mnemonic + ' ' + re.sub(r'0x[0-9a-f]+|\b\d+\b', 'N', i.op_str)


def collect(prog, per):
    forms = OrderedDict()
    for f in prog.funcs.values():
        for o, i in sorted(f.insns.items()):
            if i is None or SKIP.match(i.mnemonic):
                continue
            k = shape(i)
            lst = forms.setdefault(k, [])
            if len(lst) < per and all(bytes(x[1].bytes) != bytes(i.bytes) for x in lst):
                lst.append((f, i, o))
    return forms


class FakeFunc:
    def __init__(self, prog, seg):
        self.p, self.seg, self.entry = prog, seg, 0
        self.insns, self.labels, self.calls, self.tables = {}, set(), set(), {}


def c_snippet(prog, i, o):
    e = recomp.Emitter(FakeFunc(prog, CSEG))
    e.insn(o, i)
    return '\n'.join(e.out)


def xorshift_fill(seed):
    """The same pseudo-random memory as the C side: byte k = ((k * 2654435761 + seed) * 40503) >> 16."""
    import numpy as np
    k = np.arange(HI - LO, dtype=np.uint32)
    x = (k * np.uint32(2654435761) + np.uint32(seed)) * np.uint32(40503)
    return bytearray(((x >> np.uint32(16)) & np.uint32(0xFF)).astype(np.uint8).tobytes())


C_MAIN = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dos/cpu.h"
const RecompFunc recomp_table[1];
const int recomp_table_count = 0;
const RecompThunk recomp_thunks[1];
const int recomp_thunk_count = 0;
void machine_builtin_vector(uint16_t n) { (void)n; }
int machine_foreign_call(uint16_t s, uint16_t o) { (void)s; (void)o; return 0; }
void machine_fatal(void) { printf("fatal\n"); exit(1); }
void machine_interrupt(uint8_t n) { (void)n; }
void cpu_irq_service(void) { cpu.irq_countdown = 1000000; }
void machine_exit(int c) { (void)c; exit(1); }
void interp_run(uint16_t seg, uint16_t off);
uint8_t port_in8(uint16_t p) { (void)p; return 0; }
uint16_t port_in16(uint16_t p) { (void)p; return 0; }
void port_out8(uint16_t p, uint8_t v) { (void)p; (void)v; }
void port_out16(uint16_t p, uint16_t v) { (void)p; (void)v; }
static uint8_t base[%(size)d];
typedef void (*T)(void);
%(funcs)s
static const T tests[] = { %(names)s };
static const unsigned char *codes[] = { %(codes)s };
static const int code_len[] = { %(lens)s };
static const int code_ip[] = { %(ips)s };
int main(int argc, char **argv)
{
    unsigned idx, seed, r[11], fl;
    int interp = argc > 1;
    while (scanf("%%u %%u %%x %%x %%x %%x %%x %%x %%x %%x %%x %%x %%x %%x", &idx, &seed, &r[0], &r[1], &r[2], &r[3], &r[4],
                 &r[5], &r[6], &r[7], &r[8], &r[9], &r[10], &fl) == 14) {
        for (uint32_t k = 0; k < %(size)d; k++)
            base[k] = (uint8_t)(((k * 2654435761u + seed) * 40503u) >> 16);
        memcpy(mem + %(lo)d, base, %(size)d);
        memcpy(mem + %(cseg)d * 16 + code_ip[idx], codes[idx], code_len[idx]);
        AX = r[0]; BX = r[1]; CX = r[2]; DX = r[3]; SI = r[4]; DI = r[5]; BP = r[6]; SP = r[7];
        DS = r[8]; ES = r[9]; SS = r[10];
        cpu_set_flags((uint16_t)fl);
        cpu.irq_countdown = 1000000;
        if (interp) {
            /* the instruction then retf, entered as a far call; the 4 stack bytes put back after */
            uint16_t sp0 = SP;
            uint8_t saved[4];
            for (int k = 0; k < 4; k++) saved[k] = RB(SS, (uint16_t)(sp0 - 4 + k));
            mem[%(cseg)d * 16 + code_ip[idx] + code_len[idx]] = 0xCB;
            PUSH(0x1234);
            PUSH(0x5678);
            interp_run(%(cseg)d, (uint16_t)code_ip[idx]);
            for (int k = 0; k < 4; k++) WB(SS, (uint16_t)(sp0 - 4 + k), saved[k]);
            mem[%(cseg)d * 16 + code_ip[idx] + code_len[idx]] = base[%(cseg)d * 16 + code_ip[idx] + code_len[idx] - %(lo)d];
        } else {
            tests[idx]();
        }
        uint32_t h = 2166136261u;
        for (int k = %(lo)d; k < %(hi)d; k++) { h ^= mem[k]; h *= 16777619u; }
        printf("%%04x %%04x %%04x %%04x %%04x %%04x %%04x %%04x %%04x %%04x %%04x %%04x %%08x\n", AX, BX, CX, DX, SI, DI, BP,
               SP, DS, ES, SS, cpu_get_flags(), h);
    }
    return 0;
}
'''


def fnv(b):
    h = 2166136261
    for c in b:
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('--per', type=int, default=3, help='examples (different encodings) per instruction form')
    ap.add_argument('--runs', type=int, default=6, help='random states per example')
    ap.add_argument('--limit', type=int, default=0)
    a = ap.parse_args()
    prog = recomp.Program(a.exe)
    prog.run()
    forms = collect(prog, a.per)
    cases = []
    for lst in forms.values():
        for f, i, o in lst:
            try:
                c_snippet(prog, i, o)
            except Exception:
                continue   # not translatable (data decoded as code)
            cases.append((f, i, o))
    if a.limit:
        cases = cases[:a.limit]
    print('%d instruction forms, %d cases' % (len(forms), len(cases)))
    funcs, names, codes, lens, ips = [], [], [], [], []
    for n, (f, i, o) in enumerate(cases):
        body = c_snippet(prog, i, o)
        funcs.append('static void t%d(void) { uint16_t ea; (void)ea;\n%s\n}' % (n, body))
        names.append('t%d' % n)
        codes.append('(const unsigned char *)"%s"' % ''.join('\\x%02x' % b for b in i.bytes))
        lens.append(str(len(i.bytes)))
        ips.append(str(o))
    tmp = tempfile.mkdtemp(prefix='insn_test_', dir=os.path.join(REPO, 'build'))
    src = os.path.join(tmp, 't.c')
    open(src, 'w').write(C_MAIN % dict(size=HI - LO, lo=LO, hi=HI, cseg=CSEG, funcs='\n'.join(funcs),
                                       names=', '.join(names), codes=', '.join(codes), lens=', '.join(lens),
                                       ips=', '.join(ips)))
    exe = os.path.join(tmp, 't')
    subprocess.check_call(['cc', '-O1', '-w', '-I', os.path.join(REPO, 'src'), '-o', exe, src,
                           os.path.join(REPO, 'src', 'dos', 'cpu.c'), os.path.join(REPO, 'src', 'dos', 'interp.c')])
    rnd = random.Random(1)
    lines, expect = [], []
    memcache = {}
    for n, (f, i, o) in enumerate(cases):
        for run in range(a.runs):
            seed = rnd.randrange(1, 1 << 31)
            r = [rnd.randrange(0x10000) for _ in range(8)] + [DSEG, DSEG, DSEG]
            if 'rep' in i.mnemonic or i.mnemonic.split()[-1] in ('loop',):
                r[2] = rnd.randrange(0, 24)
            if i.mnemonic.split()[-1] in ('shl', 'shr', 'sar', 'sal', 'rol', 'ror', 'rcl', 'rcr') and run < 3:
                r[2] = (r[2] & 0xFF00) | rnd.choice([0, 1, 2, 7, 8, 15, 16, 17])
            fl = 0x0002 | (rnd.randrange(0x10000) & 0x08D5) | (0x400 if rnd.random() < 0.2 else 0)
            if seed not in memcache:
                memcache.clear()
                memcache[seed] = xorshift_fill(seed)
            m = bytearray(memcache[seed])
            uc = Uc(UC_ARCH_X86, UC_MODE_16)
            uc.mem_map(0, 0x110000)
            uc.mem_write(LO, bytes(m))
            uc.mem_write(CSEG * 16 + o, bytes(i.bytes))
            for reg, v in zip(REGS, r):
                uc.reg_write(reg, v)
            uc.reg_write(UC_X86_REG_CS, CSEG)
            uc.reg_write(UC_X86_REG_IP, o)
            uc.reg_write(UC_X86_REG_FLAGS, fl)
            try:
                uc.emu_start(CSEG * 16 + o, CSEG * 16 + ((o + i.size) & 0xFFFF), count=1 if 'rep' not in i.mnemonic else 100000)
            except UcError:
                continue
            if uc.reg_read(UC_X86_REG_IP) != ((o + i.size) & 0xFFFF):
                continue
            out = [uc.reg_read(reg) & 0xFFFF for reg in REGS] + [uc.reg_read(UC_X86_REG_FLAGS) & 0xFFFF]
            h = fnv(uc.mem_read(LO, HI - LO))
            lines.append('%d %d %s %x' % (n, seed, ' '.join('%x' % v for v in r), fl))
            expect.append((n, r, fl, out, h))
    for mode in ('compiled', 'interpreted'):
        check(mode, exe, cases, lines, expect)


def check(mode, exe, cases, lines, expect):
    if mode == 'interpreted':
        # not entered as a far call: instructions that use or change the stack pointer
        keep = [k for k, e in enumerate(expect) if not re.search(r'\b(sp|ss)\b|push|pop|enter|leave',
                                                                  cases[e[0]][1].mnemonic + ' ' + cases[e[0]][1].op_str)]
        lines = [lines[k] for k in keep]
        expect = [expect[k] for k in keep]
    args = [exe] + (['interp'] if mode == 'interpreted' else [])
    res = subprocess.run(args, input='\n'.join(lines) + '\n', capture_output=True, text=True).stdout.split('\n')
    bad = {}
    for (n, r, fl, out, h), line in zip(expect, res):
        f, i, o = cases[n]
        got = line.split()
        if len(got) != 13:
            bad.setdefault(n, []).append('no result: %s' % line)
            continue
        gv = [int(x, 16) for x in got[:12]]
        gh = int(got[12], 16)
        m = i.mnemonic.split()[-1]
        mask = flag_mask(i.mnemonic, i)
        if mask is None:
            cnt = (r[2] & 0xFF) & 31 if 'cl' in i.op_str else (i.operands[1].imm & 31 if len(i.operands) > 1 else 1)
            width = i.operands[0].size * 8
            if cnt == 0:
                mask = 0xCD5
            elif m in ('rol', 'ror', 'rcl', 'rcr'):
                mask = 0x001 | (0x800 if cnt == 1 else 0)
            else:
                mask = (0x0C4 | (0x001 if cnt <= width else 0)) | (0x800 if cnt == 1 else 0)
        diffs = []
        for k, name in enumerate(['ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp', 'sp', 'ds', 'es', 'ss']):
            if gv[k] != out[k]:
                diffs.append('%s %04x != %04x' % (name, gv[k], out[k]))
        if (gv[11] ^ out[11]) & mask:
            diffs.append('flags %04x != %04x (mask %03x)' % (gv[11], out[11], mask))
        if gh != h:
            diffs.append('memory differs')
        if diffs:
            bad.setdefault(n, []).append('in: ' + ' '.join('%04x' % v for v in r) + ' fl %04x: ' % fl + '; '.join(diffs))
    for n, msgs in bad.items():
        f, i, o = cases[n]
        print('FAIL %s %s  (%s at %04x:%04x)' % (i.mnemonic, i.op_str, bytes(i.bytes).hex(), f.seg, o))
        for msg in msgs[:2]:
            print('    ' + msg)
    print('%s: %d of %d cases differ (%d runs)' % (mode, len(bad), len(cases), len(expect)))


if __name__ == '__main__':
    main()
