"""Unpack the .RTLink/Plus overlays of Colonization's VICEROY.EXE into one flat MZ executable.

VICEROY.EXE (Microsoft C 6/7, 1990 runtime) is linked with Pocket Soft's .RTLink/Plus: a resident
image plus 31 overlay segments stored after it in the same file, loaded on demand into a shared
area. The structure (worked out from the binary; cf. dreammaster's rtlink_decode, "version 2"):

Overlay table (in the resident image, 32-byte entries, the table's segment is held by the loader
at cs:[0x399b] of segment 0x110d):
    +0  u16 flags            (0x0040 on some overlays)
    +4  u16 code paragraphs
    +8  u32 file offset of the overlay's header
    +14 u16 entry number     (index + 1; overlay index 1 is number 2)

Overlay header (at its file offset):
    +0 u16 total paragraphs (header + code)   +2 u16 header paragraphs
    +4 u16 (0x2bc)   +6 u16 first relocation   +8 u16 relocation count
    +16  relocations, (offset u16, segment u16) relative to the overlay's code
    code follows at header + header paragraphs * 16

Thunks (resident segments 0x181f..0x1b2x), each starting with a far call into the loader:
    9A AB 0D 0D 11   call 110D:0DAB   ; load overlay, then continue at the jmp
    EA oo oo 00 00   jmp 0000:oooo     ; segment patched by the loader
    ww ww            overlay index (low 14 bits, 1-based)
    [pp pp]          for overlays with table flag 0x40 (14-byte entries): the paragraph, within the
                     overlay, of the target's segment; the entry is overlay + pp*16 + oooo
    9A 91 0D 0D 11   call 110D:0D91   ; a thunk to resident code (keeps the return chain)
    EA oo oo ss ss   jmp ssss:oooo     ; already a real (relocated) target

The flat image places overlay k at a fixed segment above the resident program's data, BSS and
stack, adds the overlays' relocations to the MZ relocation table, and points each overlay thunk's
jmp at its overlay, so a disassembler sees the whole program at once.
"""
import json, re, struct, sys

TABLE_SIG_STRIDE = 32
THUNK_RE = re.compile(rb'\x9a[\xab\x91]\x0d\x0d\x11\xea')


class Viceroy:
    def __init__(self, path):
        d = self.data = open(path, 'rb').read()
        h = struct.unpack_from('<14H', d, 0)
        self.header = list(h)
        self.nreloc, self.hdr_paras = h[3], h[4]
        self.minalloc, self.maxalloc = h[5], h[6]
        self.ss, self.sp, self.ip, self.cs, self.reloc_ofs = h[7], h[8], h[10], h[11], h[12]
        self.image_start = self.hdr_paras * 16
        self.image_end = (h[2] - 1) * 512 + h[1] if h[1] else h[2] * 512
        self.image = d[self.image_start:self.image_end]
        self.relocs = [struct.unpack_from('<HH', d, self.reloc_ofs + 4 * i) for i in range(self.nreloc)]
        self._find_table()
        self._load_overlays()
        self._find_thunks()

    def _find_table(self):
        """Locate the overlay table: entry numbers 2, 3, 4 ... at offset 14 of 32-byte entries."""
        img = self.image
        for o in range(0, len(img) - 6 * 32, 2):
            if all(struct.unpack_from('<H', img, o + 14 + 32 * k)[0] == 2 + k for k in range(6)):
                self.table_ofs = o
                return
        raise ValueError('overlay table not found')

    def _load_overlays(self):
        d, img = self.data, self.image
        self.overlays = []
        p = self.table_ofs
        while p + 32 <= len(img) and struct.unpack_from('<H', img, p + 14)[0] == len(self.overlays) + 2:
            flags, _, paras, _, fo, _, num = struct.unpack_from('<HHHHIHH', img, p)
            tot, hdrp, unk, rstart, nrel = struct.unpack_from('<5H', d, fo)
            if tot - hdrp != paras:
                raise ValueError('overlay %d: size mismatch' % (len(self.overlays) + 1))
            code_ofs = fo + hdrp * 16
            size = paras * 16
            rels = [struct.unpack_from('<HH', d, fo + 16 + 4 * (rstart + i)) for i in range(nrel)]
            for ro, rs in rels:
                if rs * 16 + ro + 2 > size:
                    raise ValueError('overlay %d: relocation out of range' % (len(self.overlays) + 1))
            self.overlays.append(dict(index=len(self.overlays) + 1, flags=flags, header=fo, code_file_ofs=code_ofs,
                                      size=size, relocs=rels,
                                      code=d[code_ofs:code_ofs + size].ljust(size, b'\0')))
            p += 32

    def _find_thunks(self):
        img = self.image
        self.thunks = []
        for m in THUNK_RE.finditer(img):
            o = m.start()
            kind = 'overlay' if img[o + 1] == 0xAB else 'resident'
            jo, js = struct.unpack_from('<HH', img, o + 6)
            t = dict(ofs=o, seg=o >> 4, kind=kind, target_ofs=jo, target_seg=js)
            if kind == 'overlay':
                w = struct.unpack_from('<H', img, o + 10)[0]
                t['overlay'] = w & 0x3FFF
                t['flags'] = w >> 14
                if js != 0 or not 1 <= t['overlay'] <= len(self.overlays) or jo >= self.overlays[t['overlay'] - 1]['size']:
                    raise ValueError('bad overlay thunk at %#x' % o)
            self.thunks.append(t)
        # Entries are 12 bytes, or 14 with the target's paragraph within the overlay; a thunk
        # segment uses one size throughout.
        last = 12
        for n, t in enumerate(self.thunks):
            size = None
            if n + 1 < len(self.thunks) and self.thunks[n + 1]['ofs'] - t['ofs'] in (12, 14):
                size = self.thunks[n + 1]['ofs'] - t['ofs']
            elif n > 0 and t['ofs'] - self.thunks[n - 1]['ofs'] in (12, 14):
                size = t['ofs'] - self.thunks[n - 1]['ofs']
            else:
                size = last   # isolated: as the entries before it
            last = size
            t['size'] = size or 12
            if t['kind'] == 'overlay':
                t['para'] = struct.unpack_from('<H', img, t['ofs'] + 12)[0] if t['size'] == 14 else 0
                if t['para'] * 16 + t['target_ofs'] >= self.overlays[t['overlay'] - 1]['size']:
                    raise ValueError('bad overlay thunk at %#x' % t['ofs'])

    def build_flat(self):
        """Return (exe bytes, info) with every overlay at a fixed segment."""
        # Resident program: image + BSS/stack (minalloc), then overlays from the next 0x100-aligned segment.
        resident_paras = (len(self.image) + 15) // 16 + self.minalloc
        seg = (resident_paras + 0xFF) & ~0xFF
        layout = []
        for o in self.overlays:
            layout.append(seg)
            seg += (o['size'] + 15) // 16
        total_paras = seg
        body = bytearray(total_paras * 16)
        body[:len(self.image)] = self.image
        relocs = list(self.relocs)
        for o, s in zip(self.overlays, layout):
            base = s * 16
            body[base:base + o['size']] = o['code']
            o['flat_seg'] = s
            for ro, rs in o['relocs']:
                a = rs * 16 + ro
                relocs.append((a & 0xF, (base + a) >> 4))  # normalised segment:offset of the word
        for t in self.thunks:
            if t['kind'] == 'overlay':
                s = layout[t['overlay'] - 1] + t['para']
                t['flat_target'] = (s, t['target_ofs'])
                struct.pack_into('<H', body, t['ofs'] + 8, s)
                a = t['ofs'] + 8
                relocs.append((a & 0xF, a >> 4))
            else:
                t['flat_target'] = (t['target_seg'], t['target_ofs'])
        hdr_bytes = (28 + 4 + len(relocs) * 4 + 511) & ~511
        size = hdr_bytes + len(body)
        h = list(self.header)
        h[1] = size % 512
        h[2] = (size + 511) // 512
        h[3] = len(relocs)
        h[4] = hdr_bytes // 16
        h[5] = 0            # everything (BSS, stack) is already inside the image
        h[12] = 32          # relocation table offset
        h[13] = 0
        out = bytearray(hdr_bytes)
        struct.pack_into('<14H', out, 0, *h)
        for i, (ro, rs) in enumerate(relocs):
            struct.pack_into('<HH', out, 32 + 4 * i, ro, rs)
        out += body
        info = dict(
            source_entry='%04x:%04x' % (self.cs, self.ip),
            resident_image_bytes=len(self.image),
            resident_paras_with_bss=resident_paras,
            overlay_table_image_ofs=self.table_ofs,
            overlays=[dict(index=o['index'], flags=o['flags'], file_ofs=o['code_file_ofs'], size=o['size'],
                           relocs=len(o['relocs']), flat_seg='%04x' % o['flat_seg']) for o in self.overlays],
            thunks=[dict(at='%04x:%04x' % (t['seg'], t['ofs'] & 0xF), kind=t['kind'],
                         target='%04x:%04x' % t['flat_target'], **({'overlay': t['overlay']} if 'overlay' in t else {}))
                    for t in self.thunks],
        )
        return bytes(out), info


def main():
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('exe')
    ap.add_argument('-o', '--out', help='write the flat MZ executable here')
    ap.add_argument('-m', '--map', help='write the overlay/thunk map (JSON) here')
    a = ap.parse_args()
    v = Viceroy(a.exe)
    print('resident image %d bytes, entry %04x:%04x, %d relocations, overlay table at image+%#x' % (
        len(v.image), v.cs, v.ip, v.nreloc, v.table_ofs))
    print('%d overlays, %d bytes of overlay code, %d overlay relocations' % (
        len(v.overlays), sum(o['size'] for o in v.overlays), sum(len(o['relocs']) for o in v.overlays)))
    print('%d thunks (%d to overlays, %d to resident code)' % (
        len(v.thunks), sum(t['kind'] == 'overlay' for t in v.thunks), sum(t['kind'] == 'resident' for t in v.thunks)))
    if a.out or a.map:
        exe, info = v.build_flat()
        if a.out:
            open(a.out, 'wb').write(exe)
            print('wrote', a.out, len(exe), 'bytes')
        if a.map:
            json.dump(info, open(a.map, 'w'), indent=1)
            print('wrote', a.map)


if __name__ == '__main__':
    main()
