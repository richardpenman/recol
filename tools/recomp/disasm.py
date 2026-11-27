"""Disassemble the recompiler's memory image: disasm.py EXE SEG:OFF [COUNT] [BACK]"""
import sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from image import Image
import capstone
img = Image(sys.argv[1])
s, o = (int(x, 16) for x in sys.argv[2].split(':'))
n = int(sys.argv[3]) if len(sys.argv) > 3 else 30
back = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
a = s * 16 + o - back
for i in md.disasm(bytes(img.mem[a:a + 16 * n]), o - back):
    print('%04x:%04x  %-16s %s %s' % (s, i.address, i.bytes.hex(), i.mnemonic, i.op_str))
    n -= 1
    if not n:
        break
