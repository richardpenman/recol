"""Static recompiler: VICEROY.EXE's 16-bit x86 code -> portable C.

Every function reachable from the program's entry, the targets of its .RTLink thunks and the extra
entry points in re/entry_points.txt becomes a C function operating on an emulated 8086/286 machine
state (src/dos/cpu.h): registers, flags (evaluated lazily), the 1 MB memory. Near and far calls
become C calls (the return address is still pushed on the emulated stack, so the code's view of
its stack frames is the original's); jumps become gotos; jump tables become switches; indirect
calls go through a table of the generated functions. Interrupts and port I/O go to the DOS/BIOS
layer in src/dos/.

    python tools/recomp/recomp.py GAME/VICEROY.EXE OUTDIR

writes OUTDIR/recomp_*.c, OUTDIR/recomp.h and OUTDIR/recomp_table.c.
"""
import os, re, struct, sys
import capstone
from capstone import x86

sys.path.insert(0, os.path.dirname(__file__))
from image import Image, LOAD_SEG, OVERLAY_BASE, in_rtlink  # noqa: E402
from lifted import lifted_names  # noqa: E402

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))

md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
md.detail = True

REG16 = {'ax': 'AX', 'bx': 'BX', 'cx': 'CX', 'dx': 'DX', 'si': 'SI', 'di': 'DI', 'bp': 'BP', 'sp': 'SP',
         'es': 'ES', 'ds': 'DS', 'ss': 'SS'}
REG8 = {'al': 'AL', 'ah': 'AH', 'bl': 'BL', 'bh': 'BH', 'cl': 'CL', 'ch': 'CH', 'dl': 'DL', 'dh': 'DH'}
SEGPREFIX = {0x26: 'ES', 0x2E: 'CS', 0x36: 'SS', 0x3E: 'DS'}
JCC = {'jo': 'OF()', 'jno': '!OF()', 'jb': 'CF()', 'jae': '!CF()', 'je': 'ZF()', 'jne': '!ZF()',
       'jbe': '(CF() || ZF())', 'ja': '(!CF() && !ZF())', 'js': 'SF()', 'jns': '!SF()', 'jp': 'PF()',
       'jnp': '!PF()', 'jl': '(SF() != OF())', 'jge': '(SF() == OF())', 'jle': '(ZF() || SF() != OF())',
       'jg': '(!ZF() && SF() == OF())'}


# Instructions replaced by C (address relative to the load segment -> code). The random seed:
# `call far 0C0C:0012` (the BIOS tick count) at 09EF:0008 becomes the fixed seed when one is set
# (RECOL_SEED; harness/patch_seed.py does the same to the original for the reference runs).
HOOKS = {
    (0x09EF, 0x0008): 'if (machine_seed >= 0) AX = (uint16_t)machine_seed; else { %(orig)s }',
    # program_chain's `call far 175D:06B3`, into .RTLink: it puts back the PSP terminate address
    # .RTLink saved at start-up, which never ran (docs/RTLINK.md); nothing to do.
    (0x030D, 0x0143): '/* (.RTLink 175D:06B3: nothing to do) */',
}


class Unsupported(Exception):
    pass


class Program:
    def __init__(self, exe):
        self.img = Image(exe)
        self.mem = bytes(self.img.mem)
        self.funcs = {}       # (seg, off) -> Function
        self.extra = []
        path = os.path.join(REPO, 're', 'entry_points.txt')
        if os.path.exists(path):
            for line in open(path):
                line = line.split('#')[0].strip()
                if line:
                    s, o = line.split()[0].split(':')   # the address as the program sees it
                    self.extra.append((int(s, 16), int(o, 16)))
        self.names, copies = read_names()
        # One function per piece of code: a function reached through several segment:offset
        # spellings is the one at its linear address (the first spelling met is its own); an entry
        # stub (code that only jumps far to a function) and a copy (re/names.txt: the same bytes
        # as a function, elsewhere) are not functions: their callers call the function, and
        # their addresses go to the table of functions by address with it (generate).
        self.by_linear = {}   # linear address -> (seg, off) of the function there
        self.stubs = {}       # (seg, off) of a stub or a copy -> (seg, off) of its function
        self.copies = {self.address_linear(address): name for address, name in copies.items()}
        self.named = {name: address for address, name in self.names.items()}

    def address_key(self, address):
        """(seg, off) of an address name (res_SEG_OFF, ovlNN_SEG_OFF)."""
        m = re.match(r'^(?:res|ovl(\d\d))_([0-9a-f]{4})_([0-9a-f]{4})$', address)
        if not m:
            sys.exit('re/names.txt: %s is not an address' % address)
        base = self.img.overlay_seg[int(m.group(1))] if m.group(1) else LOAD_SEG
        return base + int(m.group(2), 16), int(m.group(3), 16)

    def address_linear(self, address):
        seg, off = self.address_key(address)
        return seg * 16 + off

    def resolve_far(self, seg, off):
        return self.img.thunks.get(seg * 16 + off, (seg, off))

    def stub_target(self, seg, off):
        """Where an entry stub (a far jump into the program as its first instruction) at seg:off
        goes, else None."""
        i = self.decode(seg, off)
        if i is None or i.mnemonic != 'ljmp' or len(i.operands) != 2 or i.operands[0].type != x86.X86_OP_IMM:
            return None
        ts, to = i.operands[0].imm & 0xFFFF, i.operands[1].imm & 0xFFFF
        if ts < LOAD_SEG:
            return None     # (a far jump patched at run time: the sound driver's entries)
        ts, to = self.resolve_far(ts, to)
        return None if in_rtlink(ts, to) else (ts, to)

    def canonical(self, seg, off):
        """The function a call or a jump to seg:off reaches (through the thunks, the entry stubs
        and the copies): its one spelling."""
        passed = []
        for _ in range(16):
            seg, off = self.resolve_far(seg, off)
            lin = seg * 16 + off
            if lin in self.by_linear:
                break
            if lin in self.copies:
                passed.append((seg, off))
                seg, off = self.address_key(self.named[self.copies[lin]])
                continue
            target = self.stub_target(seg, off)
            if target is None:
                break
            passed.append((seg, off))
            seg, off = target
        key = self.by_linear.setdefault(seg * 16 + off, (seg, off))
        for k in passed:
            self.stubs[k] = key
        return key

    def decode(self, seg, off):
        a = seg * 16 + off
        for i in md.disasm(self.mem[a:a + 16], off):
            return i
        return None

    def name(self, seg, off):
        """The function's C name: its descriptive name from re/names.txt, else its address."""
        address = self.address_name(seg, off)
        return self.names.get(address, address)

    def address_name(self, seg, off):
        if seg >= OVERLAY_BASE:
            for k, s in sorted(self.img.overlay_seg.items(), key=lambda kv: -kv[1]):
                if seg >= s:
                    return 'ovl%02d_%04x_%04x' % (k, seg - s, off)
        return 'res_%04x_%04x' % (seg - LOAD_SEG, off)

    def run(self):
        # Not recompiled: .RTLink's own code, which never runs, and the thunks, which are only far
        # jumps (a call through one goes to its target: resolve_far, recomp_thunks).
        roots = [self.img.entry] + sorted(set(self.img.thunks.values())) + self.extra
        work = [self.canonical(*k) for k in roots if not in_rtlink(*k)]
        work.reverse()
        self.rtlink_calls = []
        while work:
            key = work.pop()
            if key in self.funcs:
                continue
            f = Function(self, *key)
            self.funcs[key] = f
            f.discover()
            for t in sorted(f.calls, reverse=True):
                if t not in self.funcs:
                    work.append(t)
        if self.rtlink_calls:
            sys.exit('recomp: calls into .RTLink (give them a hook): ' + ', '.join(
                '%s at %04x:%04x' % (self.address_name(*t), s - LOAD_SEG, o) for s, o, t in self.rtlink_calls))
        self.check_copies()

    def check_copies(self):
        """A copy (re/names.txt) must be its function's code: the same instructions at the same
        places, its calls reaching the same functions, nothing that depends on where the code is
        (jump tables, indirect jumps, CS-relative data)."""
        for lin, name in sorted(self.copies.items()):
            codes = []
            for seg, off in (self.address_key(self.named[name]), (lin // 16, lin % 16)):
                f = Function(self, seg, off)
                f.discover()
                code = []
                for o in sorted(f.insns):
                    i = self.decode(seg, o)
                    if i is None or f.tables or (i.mnemonic in ('call', 'jmp') and i.operands[0].type != x86.X86_OP_IMM) \
                            or any(op.type == x86.X86_OP_MEM and op.mem.segment and i.reg_name(op.mem.segment) == 'cs'
                                   for op in i.operands):
                        sys.exit('re/names.txt: the copy of %s at %05x depends on where it is' % (name, lin))
                    if i.mnemonic == 'call':
                        what = ('call', self.canonical(seg, i.operands[0].imm & 0xFFFF))
                    elif i.mnemonic in ('lcall', 'ljmp') and len(i.operands) == 2:
                        what = (i.mnemonic, self.canonical(i.operands[0].imm & 0xFFFF, i.operands[1].imm & 0xFFFF))
                    else:
                        what = bytes(i.bytes)
                    code.append(((o - off) & 0xFFFF, what))
                codes.append(code)
            if codes[0] != codes[1]:
                sys.exit('re/names.txt: %05x is not a copy of %s' % (lin, name))


class Function:
    def __init__(self, prog, seg, off):
        self.p, self.seg, self.entry = prog, seg, off
        self.insns = {}
        self.labels = set()
        self.calls = set()
        self.tables = {}   # offset of jmp -> list of targets

    def call(self, o, target):
        """The instruction at o calls or jumps to the function at target."""
        if in_rtlink(*target):   # .RTLink: only where a hook replaces the instruction
            if (self.seg - LOAD_SEG, o) not in HOOKS:
                self.p.rtlink_calls.append((self.seg, o, target))
            return
        self.calls.add(self.p.canonical(*target))

    def discover(self):
        stack = [self.entry]
        p = self.p
        while stack:
            o = stack.pop()
            while o not in self.insns:
                i = p.decode(self.seg, o)
                self.insns[o] = i
                if i is None:
                    break
                m = i.mnemonic
                ops = i.operands
                nxt = (o + i.size) & 0xFFFF
                if m in ('ret', 'retf', 'iret', 'hlt'):
                    break
                if m == 'call':
                    if ops[0].type == x86.X86_OP_IMM:
                        self.call(o, (self.seg, ops[0].imm & 0xFFFF))
                elif m == 'lcall':
                    if len(ops) == 2 and ops[0].type == x86.X86_OP_IMM and (ops[0].imm & 0xFFFF) >= LOAD_SEG:
                        self.call(o, p.resolve_far(ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF))
                elif m == 'ljmp':
                    if len(ops) == 2 and ops[0].type == x86.X86_OP_IMM and (ops[0].imm & 0xFFFF) >= LOAD_SEG:
                        self.call(o, p.resolve_far(ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF))
                    break
                elif m == 'jmp':
                    if ops[0].type == x86.X86_OP_IMM:
                        t = ops[0].imm & 0xFFFF
                        self.labels.add(t)
                        o = t
                        continue
                    tbl = self.jump_table(o, i)
                    if tbl:
                        self.tables[o] = tbl
                        for t in tbl:
                            self.labels.add(t)
                            stack.append(t)
                    break
                elif m.startswith('j') or m.startswith('loop'):
                    t = ops[0].imm & 0xFFFF
                    self.labels.add(t)
                    stack.append(t)
                o = nxt
        # Keep only the offsets: capstone's decoded instructions (with their details) take a few
        # KB each, and there are several hundred thousand; the emitter decodes them again
        # (insn()). Each offset keeps True, or None where nothing could be decoded.
        self.insns = {o: (True if i is not None else None) for o, i in self.insns.items()}

    def insn(self, o):
        """The instruction at offset o, decoded again (None where nothing could be)."""
        return self.p.decode(self.seg, o) if self.insns[o] else None

    def jump_table(self, o, i):
        """jmp word ptr cs:[bx + T] after `cmp reg, N; ja default`: the N + 1 targets."""
        ops = i.operands
        if not (ops[0].type == x86.X86_OP_MEM and i.reg_name(ops[0].mem.segment) == 'cs'
                and ops[0].mem.index == 0 and ops[0].mem.base != 0):
            return None
        T = ops[0].mem.disp & 0xFFFF
        count = None
        # look back (by address) a few instructions for cmp reg, N
        back = [k for k in self.insns if o - 16 <= k < o and self.insns[k] is not None]
        for k in sorted(back, reverse=True):
            j = self.insns[k]
            if j.mnemonic == 'cmp' and j.operands[1].type == x86.X86_OP_IMM and j.operands[0].type == x86.X86_OP_REG:
                count = (j.operands[1].imm & 0xFFFF) + 1
                break
        base = self.seg * 16 + T
        if count is None:
            # unbounded (the C runtime's printf): the table ends where the first target's code starts
            first = min(struct.unpack_from('<H', self.p.mem, base + 2 * k)[0] for k in range(4))
            count = (first - T) // 2 if first > T else 8
            count = max(1, min(count, 64))
        if T < self.entry:
            # a table before the function ends at its entry at the latest (crt_output's 8
            # entries, whose bound the cmp found, `cmp al, 58h` of the character class, is not)
            count = max(1, min(count, (self.entry - T) // 2))
        return [struct.unpack_from('<H', self.p.mem, base + 2 * k)[0] for k in range(count)]


# ---------------------------------------------------------------- code generation

class Emitter:
    def __init__(self, f):
        self.f = f
        self.p = f.p
        self.out = []

    def w(self, s):
        self.out.append(s)

    # operands ---------------------------------------------------------------
    def seg_override(self, i):
        for b in i.prefix:
            if b in SEGPREFIX:
                return SEGPREFIX[b]
        return None

    def segname(self, s):
        return '0x%04x' % self.f.seg if s == 'CS' else s

    def ea(self, i, op):
        """(segment expression, offset expression) of a memory operand."""
        m = op.mem
        parts = []
        base = i.reg_name(m.base) if m.base else None
        index = i.reg_name(m.index) if m.index else None
        if base:
            parts.append(REG16[base])
        if index:
            parts.append(REG16[index])
        if m.disp or not parts:
            parts.append('0x%04x' % (m.disp & 0xFFFF))
        seg = i.reg_name(m.segment).upper() if m.segment else ('SS' if base == 'bp' else 'DS')
        if seg in ('FS', 'GS') or (base and base not in REG16) or (index and index not in REG16):
            raise Unsupported('386 addressing %s %s' % (i.mnemonic, i.op_str))
        return self.segname(seg), '(uint16_t)(%s)' % ' + '.join(parts)

    def opsize(self, op):
        return op.size

    def rd(self, i, op, size=None):
        size = size or op.size
        if op.type == x86.X86_OP_REG:
            n = i.reg_name(op.reg)
            if n == 'cs':
                return '0x%04x' % self.f.seg
            return REG8.get(n) or REG16[n]
        if op.type == x86.X86_OP_IMM:
            return '0x%x' % (op.imm & (0xFF if size == 1 else 0xFFFF))
        s, o = self.ea(i, op)
        self.w('ea = %s;' % o)
        return '%s(%s, ea)' % ('RB' if size == 1 else 'RW', s)

    def wr_stmt(self, i, op, val, size=None):
        """Statement writing val to op (an rd() of the same op must have set ea already for memory)."""
        size = size or op.size
        if op.type == x86.X86_OP_REG:
            n = i.reg_name(op.reg)
            return '%s = %s;' % (REG8.get(n) or REG16[n], val)
        s, _ = self.ea(i, op)
        return '%s(%s, ea, %s);' % ('WB' if size == 1 else 'WW', s, val)

    def wr(self, i, op, val, size=None):
        if op.type == x86.X86_OP_MEM:
            s, o = self.ea(i, op)
            self.w('ea = %s;' % o)
        self.w(self.wr_stmt(i, op, val, size))

    # helpers ----------------------------------------------------------------
    def label(self, o):
        return 'L_%04x' % o

    def jump(self, from_off, to):
        if to <= from_off:
            self.w('IRQ_POLL_AT(0x%04x, 0x%04x);' % (self.f.seg, from_off))
        self.w('goto %s;' % self.label(to))

    def call_name(self, seg, off):
        return self.p.name(*self.p.canonical(seg, off))

    # the instruction ----------------------------------------------------------
    def insn(self, o, i):
        f = self.f
        hook = HOOKS.get((f.seg - LOAD_SEG, o))
        if hook and i is not None:
            del HOOKS[(f.seg - LOAD_SEG, o)]
            try:
                saved, self.out = self.out, []
                cont = self.insn(o, i)
                orig = ' '.join(self.out)
            finally:
                self.out = saved
                HOOKS[(f.seg - LOAD_SEG, o)] = hook
            self.w(hook % dict(orig=orig))
            return cont
        if i is None:
            self.w('cpu_bad_code(0x%04x, 0x%04x); return;' % (f.seg, o))
            return False
        m = i.mnemonic
        ops = i.operands
        nxt = (o + i.size) & 0xFFFF
        op0 = i.opcode[0]
        rep = 0xF3 in i.prefix and 'rep' or (0xF2 in i.prefix and 'repne') or None
        size = ops[0].size if ops else 2
        T = 'uint8_t' if size == 1 else 'uint16_t'
        B = '8' if size == 1 else '16'

        if m == 'mov':
            self.w('{ %s v = %s; %s }' % (T, self.rd(i, ops[1]), self.wr_inline(i, ops[0], 'v')))
        elif m in ('add', 'adc', 'sub', 'sbb', 'cmp'):
            src = self.rd(i, ops[1], size)
            dst = self.rd(i, ops[0])
            carry = ' + CF()' if m == 'adc' else (' - CF()' if m == 'sbb' else '')
            if m in ('add', 'adc'):
                self.w('{ %s a = %s, b = %s; uint32_t r = (uint32_t)a + b%s; FLAGS(F_ADD%s, a, b, r);' % (T, dst, src, carry, B))
            else:
                self.w('{ %s a = %s, b = %s; uint32_t r = (uint32_t)a - b%s; FLAGS(F_SUB%s, a, b, r);' % (T, dst, src, carry, B))
            if m != 'cmp':
                self.w(self.wr_stmt(i, ops[0], '(%s)r' % T))
            self.w('}')
        elif m in ('and', 'or', 'xor', 'test'):
            src = self.rd(i, ops[1], size)
            dst = self.rd(i, ops[0])
            cop = {'and': '&', 'test': '&', 'or': '|', 'xor': '^'}[m]
            self.w('{ %s r = %s %s %s; FLAGS(F_LOG%s, 0, 0, r);' % (T, dst, cop, src, B))
            if m != 'test':
                self.w(self.wr_stmt(i, ops[0], 'r'))
            self.w('}')
        elif m in ('inc', 'dec'):
            dst = self.rd(i, ops[0])
            self.w('{ %s r = %s %s 1; FLAGS_INCDEC(F_%s%s, r);' % (T, dst, '+' if m == 'inc' else '-', m.upper(), B))
            self.w(self.wr_stmt(i, ops[0], 'r') + ' }')
        elif m == 'neg':
            dst = self.rd(i, ops[0])
            self.w('{ %s b = %s; uint32_t r = 0u - b; FLAGS(F_SUB%s, 0, b, r); %s }' % (T, dst, B, self.wr_stmt(i, ops[0], '(%s)r' % T)))
        elif m == 'not':
            dst = self.rd(i, ops[0])
            self.w('{ %s r = ~%s; %s }' % (T, dst, self.wr_stmt(i, ops[0], 'r')))
        elif m in ('shl', 'sal', 'shr', 'sar', 'rol', 'ror', 'rcl', 'rcr'):
            cnt = self.rd(i, ops[1], 1) if len(ops) > 1 else '1'
            dst = self.rd(i, ops[0])
            self.w('{ %s v = %s; v = %s%s(v, %s); %s }' % (T, dst, m.upper() if m != 'sal' else 'SHL', B, cnt, self.wr_stmt(i, ops[0], 'v')))
        elif m == 'push':
            if ops[0].type == x86.X86_OP_IMM:
                self.w('PUSH(0x%x);' % (ops[0].imm & 0xFFFF))
            elif ops[0].type == x86.X86_OP_REG and i.reg_name(ops[0].reg) == 'sp':
                self.w('PUSH(SP);')  # 286: the value before the push
            else:
                self.w('PUSH(%s);' % self.rd(i, ops[0], 2))
        elif m == 'pop':
            if ops[0].type == x86.X86_OP_MEM:
                self.w('{ uint16_t v = POP(); %s }' % self.wr_inline(i, ops[0], 'v'))
            else:
                self.w('{ uint16_t v = POP(); %s = v; }' % self.regname(i, ops[0]))
        elif m == 'xchg':
            a = self.rd(i, ops[0])
            b = self.rd(i, ops[1])
            self.w('{ %s t = %s; %s %s }' % (T, a, self.wr_stmt(i, ops[0], b), self.wr_stmt(i, ops[1], 't')))
        elif m == 'lea':
            s, off = self.ea(i, ops[1])
            self.w('%s = %s;' % (self.regname(i, ops[0]), off))
        elif m in ('les', 'lds'):
            s, off = self.ea(i, ops[1])
            self.w('ea = %s; { uint16_t v = RW(%s, ea); %s = RW(%s, (uint16_t)(ea + 2)); %s = v; }' % (
                off, s, 'ES' if m == 'les' else 'DS', s, self.regname(i, ops[0])))
        elif op0 == 0x98:   # capstone calls it cwde
            self.w('AX = (uint16_t)(int16_t)(int8_t)AL;')
        elif op0 == 0x99:
            self.w('DX = (AX & 0x8000) ? 0xFFFF : 0;')
        elif m == 'enter':
            n, lvl = ops[0].imm & 0xFFFF, ops[1].imm & 0xFF
            if lvl:
                raise Unsupported('enter with nesting level')
            self.w('PUSH(BP); BP = SP; SP -= 0x%x;' % n)
        elif m == 'leave':
            self.w('SP = BP; BP = POP();')
        elif m in ('imul', 'mul') and len(ops) == 1:
            src = self.rd(i, ops[0])
            if size == 1:
                self.w('%s(%s);' % ('IMUL8' if m == 'imul' else 'MUL8', src))
            else:
                self.w('%s(%s);' % ('IMUL16' if m == 'imul' else 'MUL16', src))
        elif m == 'imul':
            if len(ops) == 3:
                a = self.rd(i, ops[1])
                b = '0x%x' % (ops[2].imm & 0xFFFF)
            else:
                b = self.rd(i, ops[1])
                a = self.regname(i, ops[0])
            self.w('%s = IMUL16_2(%s, %s);' % (self.regname(i, ops[0]), a, b))
        elif m in ('div', 'idiv'):
            src = self.rd(i, ops[0])
            self.w('%s%s(%s);' % (m.upper(), B, src))
        elif m == 'jmp':
            if ops[0].type == x86.X86_OP_IMM:
                self.jump(o, ops[0].imm & 0xFFFF)
                return False
            if o in f.tables:
                tgt = self.rd(i, ops[0])
                self.w('switch (%s) {' % tgt)
                for t in sorted(set(f.tables[o])):
                    self.w('case 0x%04x: %s' % (t, 'IRQ_POLL(); ' if t <= o else '') + 'goto %s;' % self.label(t))
                self.w('default: cpu_tail_near(0x%04x, %s); return;' % (f.seg, tgt))
                self.w('}')
                return False
            tgt = self.rd(i, ops[0])
            self.w('cpu_tail_near(0x%04x, %s); return;' % (f.seg, tgt))
            return False
        elif m in JCC:
            self.w('if (%s) {' % JCC[m])
            self.jump(o, ops[0].imm & 0xFFFF)
            self.w('}')
        elif m == 'jcxz':
            self.w('if (CX == 0) goto %s;' % self.label(ops[0].imm & 0xFFFF))
        elif m in ('loop', 'loope', 'loopne'):
            cond = {'loop': '', 'loope': ' && ZF()', 'loopne': ' && !ZF()'}[m]
            t = ops[0].imm & 0xFFFF
            self.w('if (--CX != 0%s) {' % cond)
            self.jump(o, t)
            self.w('}')
        elif m == 'call':
            if ops[0].type == x86.X86_OP_IMM:
                self.w('PUSH(0x%04x); CALL(0x%04x, 0x%04x, %s());' % (nxt, f.seg, nxt, self.call_name(f.seg, ops[0].imm & 0xFFFF)))
            else:
                tgt = self.rd(i, ops[0])
                self.w('{ uint16_t t = %s; PUSH(0x%04x); CALL(0x%04x, 0x%04x, cpu_call_near(0x%04x, t)); }' % (tgt, nxt, f.seg, nxt, f.seg))
        elif m in ('lcall', 'ljmp') and len(ops) == 2 and (ops[0].imm & 0xFFFF) < LOAD_SEG:
            # (a far call or jump patched at run time: only .RTLink's own code has them)
            raise Unsupported('%s %s at %04x:%04x' % (m, i.op_str, f.seg, o))
        elif m == 'lcall':
            if len(ops) == 2 and ops[0].type == x86.X86_OP_IMM:
                ts, to = self.p.resolve_far(ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF)
                self.w('PUSH(0x%04x); PUSH(0x%04x); CALL(0x%04x, 0x%04x, %s());' % (f.seg, nxt, f.seg, nxt, self.call_name(ts, to)))
            else:
                s, off = self.ea(i, ops[0])
                self.w('ea = %s; { uint16_t to = RW(%s, ea), ts = RW(%s, (uint16_t)(ea + 2)); PUSH(0x%04x); PUSH(0x%04x); CALL(0x%04x, 0x%04x, cpu_call_far(ts, to)); }' % (
                    off, s, s, f.seg, nxt, f.seg, nxt))
        elif m == 'ljmp':
            if len(ops) == 2 and ops[0].type == x86.X86_OP_IMM:
                ts, to = self.p.resolve_far(ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF)
                self.w('%s(); return;' % self.call_name(ts, to))
            else:
                s, off = self.ea(i, ops[0])
                self.w('ea = %s; cpu_call_far(RW(%s, (uint16_t)(ea + 2)), RW(%s, ea)); return;' % (off, s, s))
            return False
        elif m == 'ret':
            n = ops[0].imm & 0xFFFF if ops else 0
            self.w('RET_NEAR(%d); return;' % n)
            return False
        elif m == 'retf':
            n = ops[0].imm & 0xFFFF if ops else 0
            self.w('RET_FAR(%d); return;' % n)
            return False
        elif m == 'iret':
            self.w('RET_IRET(); return;')
            return False
        elif m == 'int':
            self.w('cpu_int(0x%02x);' % (ops[0].imm & 0xFF))
        elif m == 'pushf':
            self.w('PUSH(cpu_get_flags());')
        elif m == 'popf':
            self.w('cpu_set_flags(POP());')
        elif m == 'lahf':
            self.w('AH = (uint8_t)cpu_get_flags();')
        elif m == 'sahf':
            self.w('cpu_set_flags((uint16_t)((cpu_get_flags() & 0xFF00) | AH));')
        elif m == 'clc':
            self.w('cpu_set_cf(0);')
        elif m == 'stc':
            self.w('cpu_set_cf(1);')
        elif m == 'cmc':
            self.w('cpu_set_cf(!CF());')
        elif m == 'cld':
            self.w('cpu.df = 0;')
        elif m == 'std':
            self.w('cpu.df = 1;')
        elif m == 'cli':
            self.w('cpu.iflag = 0;')
        elif m == 'sti':
            self.w('cpu.iflag = 1;')
        elif m == 'nop':
            pass
        elif m == 'xlatb':
            s = self.segname(self.seg_override(i) or 'DS')
            self.w('AL = RB(%s, (uint16_t)(BX + AL));' % s)
        elif m == 'in':
            port = self.rd(i, ops[1], 2) if ops[1].type == x86.X86_OP_REG else '0x%x' % (ops[1].imm & 0xFF)
            self.w('%s = port_in%s(%s);' % (self.regname(i, ops[0]), B, port))
        elif m == 'out':
            port = self.rd(i, ops[0], 2) if ops[0].type == x86.X86_OP_REG else '0x%x' % (ops[0].imm & 0xFF)
            self.w('port_out%s(%s, %s);' % ('8' if ops[1].size == 1 else '16', port, self.regname(i, ops[1])))
        elif m in ('daa', 'das', 'aaa', 'aas'):
            self.w('cpu_%s();' % m)
        elif m.split()[-1] in ('movsb', 'movsw', 'stosb', 'stosw', 'lodsb', 'lodsw', 'scasb', 'scasw',
                               'cmpsb', 'cmpsw', 'outsb', 'insb'):
            base = m.split()[-1]
            seg = self.segname(self.seg_override(i) or 'DS')
            prefix = 'REP' if 0xF3 in i.prefix else ('REPNE' if 0xF2 in i.prefix else 'ONCE')
            if base in ('scasb', 'scasw', 'cmpsb', 'cmpsw') and prefix == 'REP':
                prefix = 'REPE'
            self.w('STR_%s(%s, %s);' % (base.upper(), prefix, seg))
        elif m == 'hlt':
            self.w('cpu_halt(); return;')
            return False
        else:
            raise Unsupported('%s %s at %04x:%04x' % (m, i.op_str, f.seg, o))
        return True

    def regname(self, i, op):
        n = i.reg_name(op.reg)
        return REG8.get(n) or REG16[n]

    def wr_inline(self, i, op, val):
        if op.type == x86.X86_OP_MEM:
            s, o = self.ea(i, op)
            return 'ea = %s; %s(%s, ea, %s);' % (o, 'WB' if op.size == 1 else 'WW', s, val)
        if op.type == x86.X86_OP_REG and i.reg_name(op.reg) == 'ss':
            return 'SS = %s;' % val
        return '%s = %s;' % (self.regname(i, op), val)

    def function(self):
        f = self.f
        self.w('void %s(void)\n{' % self.p.name(f.seg, f.entry))
        self.w('uint16_t ea; (void)ea;')
        self.w('TRACE_ENTER(0x%04x, 0x%04x);' % (f.seg, f.entry))
        order = sorted(f.insns)
        if order[0] != f.entry:
            self.w('goto %s;' % self.label(f.entry))
        labels = set(f.labels) | {f.entry}
        for n, o in enumerate(order):
            i = f.insn(o)
            if o in labels:
                self.w('%s:' % self.label(o))
            if i is not None:
                self.w('/* %04x: %s %s */' % (o, i.mnemonic, i.op_str.replace('*/', '* /')))
            cont = self.insn(o, i)
            if cont:
                nxt = (o + i.size) & 0xFFFF
                if n + 1 >= len(order) or order[n + 1] != nxt:
                    if nxt in f.insns:
                        self.jump(o, nxt)
                        labels.add(nxt)
                    else:
                        self.w('cpu_bad_code(0x%04x, 0x%04x); return;' % (f.seg, nxt))
        self.w('}')
        # labels referenced by fallthrough gotos need to exist: rerun if new labels appeared
        return labels


def read_names():
    """re/names.txt: descriptive names of the functions identified so far, as lines
    "ADDRESS_NAME NAME" (e.g. "res_0d1d_0842 crt_strlen"), the address name being the one the
    recompiler gives otherwise; and "ADDRESS_NAME NAME copy" for a copy of a named function (the
    same bytes at another address, which is not another function). Returns ({address: name},
    {address of a copy: name})."""
    names, copies = {}, {}
    path = os.path.join(REPO, 're', 'names.txt')
    if os.path.exists(path):
        for line in open(path):
            fields = line.split('#')[0].split()
            if len(fields) == 3 and fields[2] == 'copy':
                copies[fields[0]] = fields[1]
            elif fields:
                address, name = fields
                if name in names.values():
                    sys.exit('re/names.txt: %s is used twice' % name)
                if address in names:
                    sys.exit('re/names.txt: %s is named twice' % address)
                names[address] = name
    for address, name in copies.items():
        if name not in names.values():
            sys.exit('re/names.txt: %s, a copy of %s, which has no address' % (address, name))
    return names, copies


def write_if_changed(path, text):
    if not os.path.exists(path) or open(path).read() != text:
        open(path, 'w').write(text)


def generate(prog, outdir):
    os.makedirs(outdir, exist_ok=True)
    funcs = sorted(prog.funcs.values(), key=lambda f: (f.seg, f.entry))
    hdr = ['/* Generated by tools/recomp/recomp.py from VICEROY.EXE: do not edit. */',
           '#ifndef RECOMP_H', '#define RECOMP_H', '#include "dos/cpu.h"']
    lifted = lifted_names()
    for f in funcs:
        n = prog.name(f.seg, f.entry)
        hdr.append('void %s(void);' % n)
        if n in lifted:
            hdr.append('void orig_%s(void);' % n)
    hdr.append('#endif')
    write_if_changed(os.path.join(outdir, 'recomp.h'), '\n'.join(hdr) + '\n')
    # The functions by address, for the calls through pointers: each function at its address, and
    # the entry stubs and the copies (prog.stubs) at theirs, with the function they reach.
    entries = {(f.seg, f.entry): prog.name(f.seg, f.entry) for f in funcs}
    for k, target in prog.stubs.items():
        entries.setdefault(k, prog.name(*target))
    tbl = ['/* Generated: the recompiled functions by address, for indirect calls (with the entry',
           ' * stubs and the copies of functions, at their own addresses). */',
           '#include "recomp.h"', 'const RecompFunc recomp_table[] = {']
    for (seg, off), n in sorted(entries.items()):
        tbl.append('    {0x%04x, 0x%04x, %s},' % (seg, off, n))
    tbl.append('};')
    tbl.append('const int recomp_table_count = %d;' % len(entries))
    open(os.path.join(outdir, 'recomp_table.c'), 'w').write('\n'.join(tbl) + '\n')

    img = prog.img
    v = img.v
    lay = ['/* Generated by tools/recomp/recomp.py: where VICEROY.EXE goes in memory. */',
           '#ifndef RECOMP_LAYOUT_H', '#define RECOMP_LAYOUT_H', '#include <stdint.h>',
           '#define RECOMP_EXE_SIZE %du' % len(v.data),
           '#define RECOMP_LOAD_SEG 0x%04x' % LOAD_SEG,
           '#define RECOMP_ENTRY_SEG 0x%04x' % img.entry[0], '#define RECOMP_ENTRY_OFF 0x%04x' % img.entry[1],
           '#define RECOMP_SS 0x%04x' % img.ss, '#define RECOMP_SP 0x%04x' % img.sp,
           '#define RECOMP_DGROUP 0x%04x' % img.dgroup,
           '#define RECOMP_OVERLAY_COUNT %d' % len(v.overlays),
           'typedef struct { uint32_t file_ofs, size, reloc_ofs; uint16_t seg, nrelocs; } RecompOverlay;',
           'extern const RecompOverlay recomp_overlays[RECOMP_OVERLAY_COUNT];',
           'void %s(void);' % prog.name(*prog.canonical(*img.entry)),
           '#define RECOMP_ENTRY %s' % prog.name(*prog.canonical(*img.entry)),
           '#endif']
    open(os.path.join(outdir, 'recomp_layout.h'), 'w').write('\n'.join(lay) + '\n')
    ovl = ['#include "recomp_layout.h"', 'const RecompOverlay recomp_overlays[RECOMP_OVERLAY_COUNT] = {']
    for o in v.overlays:
        tot, hdrp, unk, rstart, nrel = struct.unpack_from('<5H', v.data, o['header'])
        ovl.append('    {%du, %du, %du, 0x%04x, %d},' % (o['code_file_ofs'], o['size'], o['header'] + 16 + 4 * rstart,
                                                       img.overlay_seg[o['index']], nrel))
    ovl.append('};')
    th = ['const RecompThunk recomp_thunks[] = {']
    for lin, (s, off) in sorted(img.thunks.items()):
        k = prog.canonical(s, off)
        if k in prog.funcs:
            th.append('    {0x%05x, %s},' % (lin, prog.name(*k)))
    th.append('};')
    th.append('const int recomp_thunk_count = %d;' % (len(th) - 2))
    open(os.path.join(outdir, 'recomp_layout.c'), 'w').write('\n'.join(ovl) + '\n')
    open(os.path.join(outdir, 'recomp_table.c'), 'a').write('\n'.join(th) + '\n')

    errors = []
    def unit(f):
        """The file a function goes in: the resident code by segment, the overlays by 4 KB of their
        code (smaller files: a renamed function recompiles only the files that call it)."""
        n = prog.address_name(f.seg, f.entry)
        if n.startswith('ovl'):
            overlay, seg, off = n[3:].split('_')
            return 'ovl%s_%02x' % (overlay, (int(seg, 16) * 16 + int(off, 16)) >> 12)
        return 'res_%03x' % ((f.seg - LOAD_SEG) >> 4)

    groups = {}
    for f in funcs:
        groups.setdefault(unit(f), []).append(f)
    for old in os.listdir(outdir):
        if old.startswith('recomp_') and old.endswith('.c') and old not in ('recomp_table.c', 'recomp_layout.c'):
            pass
    written = []
    for u, fl in sorted(groups.items()):
        out = []
        for f in fl:
            out.append(emit_function(prog, f, errors))
        text = '/* Generated by tools/recomp/recomp.py: do not edit. */\n#include "recomp.h"\n\n' + '\n'.join(out) + '\n'
        path = os.path.join(outdir, 'recomp_%s.c' % u)
        if not os.path.exists(path) or open(path).read() != text:
            open(path, 'w').write(text)
        written.append(path)
    for old in os.listdir(outdir):   # units that no longer exist (and the old numbered chunks)
        p = os.path.join(outdir, old)
        if re.match(r'recomp_(res|ovl|[0-9])\w*\.[co]$', old) and p.rsplit('.', 1)[0] + '.c' not in written:
            os.remove(p)
    # Names in re/names.txt that match no function (an address spelt from another segment: an
    # overlay's code is reached from several) would silently do nothing.
    found = {prog.address_name(f.seg, f.entry) for f in funcs}
    for address, name in sorted(prog.names.items()):
        if address not in found:
            print('recomp: re/names.txt: %s (%s) is not a function here' % (address, name), file=sys.stderr)
    return len(written), errors


def emit_function(prog, f, errors):
    text = emit_function_body(prog, f, errors)
    n = prog.name(f.seg, f.entry)
    if n in LIFTED:
        text = text.replace('void %s(void)' % n, 'void orig_%s(void)' % n, 1)
    return text


LIFTED = lifted_names()


def emit_function_body(prog, f, errors):
    if True:
        e = Emitter(f)
        try:
            labels = e.function()
            # fallthrough gotos may add labels: emit again with them known
            if labels - f.labels - {f.entry}:
                f.labels |= labels
                e = Emitter(f)
                e.function()
        except Unsupported as ex:
            errors.append(str(ex))
            e = Emitter(f)
            e.w('void %s(void) { cpu_unsupported(0x%04x, 0x%04x); }' % (prog.name(f.seg, f.entry), f.seg, f.entry))
        return '\n'.join(e.out) + '\n'


def main():
    exe, outdir = sys.argv[1], sys.argv[2]
    prog = Program(exe)
    prog.run()
    n, errors = generate(prog, outdir)
    print('%d functions, %d instructions, %d files' % (
        len(prog.funcs), sum(len(f.insns) for f in prog.funcs.values()), n))
    for e in errors[:50]:
        print('unsupported:', e)
    if errors:
        print(len(errors), 'functions with unsupported instructions')


if __name__ == '__main__':
    main()
