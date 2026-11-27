"""The memory image the recompiled program runs in: VICEROY.EXE loaded as DOS would, with every
.RTLink overlay resident at a fixed segment above the video memory (B000 upwards), so that no
overlay manager is needed. The C runtime (src/dos/loader.c) builds the same image from the
user's own VICEROY.EXE; this module is the build-time twin used by the recompiler."""
import os, struct, sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from rtlink import Viceroy  # noqa: E402

PSP_SEG = 0x0100
LOAD_SEG = PSP_SEG + 0x10       # the image's first paragraph
OVERLAY_BASE = 0xB000           # overlay 1 is placed here, the others follow
MEM_SIZE = 0x110000


class Image:
    def __init__(self, exe_path):
        v = self.v = Viceroy(exe_path)
        mem = self.mem = bytearray(MEM_SIZE)
        base = LOAD_SEG * 16
        mem[base:base + len(v.image)] = v.image
        for ro, rs in v.relocs:
            a = base + rs * 16 + ro
            struct.pack_into('<H', mem, a, (struct.unpack_from('<H', mem, a)[0] + LOAD_SEG) & 0xFFFF)
        self.overlay_seg = {}
        seg = OVERLAY_BASE
        for o in v.overlays:
            self.overlay_seg[o['index']] = seg
            a0 = seg * 16
            mem[a0:a0 + o['size']] = o['code']
            for ro, rs in o['relocs']:
                a = a0 + rs * 16 + ro
                struct.pack_into('<H', mem, a, (struct.unpack_from('<H', mem, a)[0] + LOAD_SEG) & 0xFFFF)
            seg += (o['size'] + 15) // 16
        self.overlay_end = seg
        # Thunks: linear address of the thunk -> (segment, offset) of its target.
        self.thunks = {}
        for t in v.thunks:
            if t['kind'] == 'overlay':
                tgt = (self.overlay_seg[t['overlay']] + t['para'], t['target_ofs'])
                struct.pack_into('<H', mem, base + t['ofs'] + 8, tgt[0])
            else:
                tgt = (struct.unpack_from('<H', mem, base + t['ofs'] + 8)[0], t['target_ofs'])
            self.thunks[base + t['ofs']] = tgt
        self.entry = (LOAD_SEG + 0x0D1D, 0x0150)   # Microsoft C start-up (after .RTLink's own init)
        self.ss, self.sp = LOAD_SEG + v.ss, v.sp
        self.dgroup = LOAD_SEG + 0x1B5A

    def code_ranges(self):
        """(start linear, end linear) of the program's code and data, for sanity checks."""
        return [(LOAD_SEG * 16, LOAD_SEG * 16 + len(self.v.image)), (OVERLAY_BASE * 16, self.overlay_end * 16)]
