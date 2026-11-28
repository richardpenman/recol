"""Disassemble the recompiler's memory image: disasm.py EXE WHERE [COUNT] [BACK]

WHERE is a function's name (res_0d1d_0842, ovl23_0000_03ec, or a name from re/names.txt) or
SEG:OFF, an address in memory (the resident code is loaded at segment 0x110; the recompiler's
names res_SEG_OFF give SEG relative to it). Far calls show the called function's name (from
re/names.txt, or its address name; calls through the overlay manager's thunks show their
target), and constants that point at a string in the data segment show the string."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import capstone  # noqa: E402
from image import Image, LOAD_SEG, OVERLAY_BASE  # noqa: E402

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))


def read_names():
    names = {}
    path = os.path.join(REPO, 're', 'names.txt')
    if os.path.exists(path):
        for line in open(path):
            fields = line.split('#')[0].split()
            if fields:
                names[fields[0]] = fields[1]
    return names


def function_name(img, names, seg, off):
    seg, off = img.thunks.get(seg * 16 + off, (seg, off))
    if seg >= OVERLAY_BASE:
        for index, base in sorted(img.overlay_seg.items(), key=lambda kv: -kv[1]):
            if seg >= base:
                address = 'ovl%02d_%04x_%04x' % (index, seg - base, off)
                break
    else:
        address = 'res_%04x_%04x' % (seg - LOAD_SEG, off)
    return names.get(address, address)


def function_address(img, names, name):
    """The address (seg, off) of a function given by name."""
    name = {v: k for k, v in names.items()}.get(name, name)
    kind, seg, off = name.split('_')
    seg, off = int(seg, 16), int(off, 16)
    if kind == 'res':
        return seg + LOAD_SEG, off
    return img.overlay_seg[int(kind[3:])] + seg, off


def data_string(img, off):
    """The printable string at DGROUP:off, if there is one."""
    start = img.dgroup * 16 + off
    end = img.mem.find(0, start, start + 80)
    if end < 0:
        return None
    text = bytes(img.mem[start:end])
    if end == start:
        return '""' if img.mem[start - 1] == 0 else None
    if all(32 <= c < 127 or c in (10, 13) for c in text):
        return '"%s"' % text.decode('latin-1').replace('\n', '\\n').replace('\r', '\\r')
    return None


def main():
    img = Image(sys.argv[1])
    names = read_names()
    if ':' in sys.argv[2]:
        seg, off = (int(x, 16) for x in sys.argv[2].split(':'))
    else:
        seg, off = function_address(img, names, sys.argv[2])
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 30
    back = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
    md.detail = True
    address = seg * 16 + off - back
    for insn in md.disasm(bytes(img.mem[address:address + 16 * count]), off - back):
        note = ''
        if insn.mnemonic == 'lcall' and len(insn.operands) == 2:
            note = function_name(img, names, insn.operands[0].imm, insn.operands[1].imm)
        elif insn.mnemonic in ('push', 'mov') and insn.operands[-1].type == capstone.x86.X86_OP_IMM:
            value = insn.operands[-1].imm & 0xFFFF
            if value >= 0x40:
                note = data_string(img, value) or ''
        print('%04x:%04x  %-16s %s %s%s' % (seg, insn.address, insn.bytes.hex(), insn.mnemonic, insn.op_str,
                                             '    ; ' + note if note else ''))
        count -= 1
        if not count:
            break


if __name__ == '__main__':
    main()
