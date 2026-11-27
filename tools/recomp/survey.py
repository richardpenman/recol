import sys, collections, capstone
sys.path.insert(0, 'tools/recomp')
from image import Image
img = Image(sys.argv[1])
mem = bytes(img.mem)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16); md.detail = True
from capstone import x86
seen = {}
work = [img.entry] + list(img.thunks.values())
funcs = set(work)
mn = collections.Counter(); ints = collections.Counter(); indir = []
pref = collections.Counter()
def dec(seg, off):
    a = seg*16+off
    for i in md.disasm(mem[a:a+16], off): return i
    return None
while work:
    seg, off = work.pop()
    stack = [off]
    while stack:
        o = stack.pop()
        while True:
            if (seg, o) in seen: break
            i = dec(seg, o)
            if not i:
                print('bad decode', hex(seg), hex(o)); break
            seen[(seg, o)] = i
            m = i.mnemonic; mn[m] += 1
            if i.bytes[0] in (0x66, 0x67): pref[i.bytes[0]] += 1
            nxt = (o + i.size) & 0xFFFF
            ops = i.operands
            if m == 'int': ints[i.op_str] += 1
            if m in ('ret','retf','iret','hlt'): break
            if m == 'call':
                if ops[0].type == x86.X86_OP_IMM:
                    t = (seg, ops[0].imm & 0xFFFF)
                    if t not in funcs: funcs.add(t); work.append(t)
                else: indir.append((seg, o, i.op_str))
                o = nxt; continue
            if m == 'lcall':
                if len(ops) == 2:
                    t = (ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF)
                    t = img.thunks.get(t[0]*16+t[1], t)
                    if t not in funcs: funcs.add(t); work.append(t)
                else: indir.append((seg, o, i.op_str))
                o = nxt; continue
            if m == 'ljmp':
                if len(ops) == 2:
                    t = (ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF)
                    if t not in funcs: funcs.add(t); work.append(t)
                else: indir.append((seg, o, 'ljmp '+i.op_str))
                break
            if m == 'jmp':
                if ops[0].type == x86.X86_OP_IMM: o = ops[0].imm & 0xFFFF; continue
                indir.append((seg, o, 'jmp '+i.op_str)); break
            if m.startswith('j') or m.startswith('loop'):
                stack.append(ops[0].imm & 0xFFFF); o = nxt; continue
            o = nxt
print(len(funcs), 'functions', len(seen), 'instructions')
print(sorted(mn.items(), key=lambda x: -x[1]))
print(ints); print(pref)
print(len(indir)); print(collections.Counter(x[2].split('[')[0] for x in indir))
for x in indir[:40]: print('%04x:%04x %s' % x)
# where odd instructions are
odd = {'fsubr','fdivr','int1','salc','insb','into','setp','daa','aaa','das','outsb','rep outsb','nop'}
for (s,o),i in sorted(seen.items()):
    if i.mnemonic in odd: print('odd %04x:%04x %s %s' % (s,o,i.mnemonic,i.op_str))
for f in sorted(funcs):
    if f not in seen: print('func not decoded %04x:%04x' % f)
