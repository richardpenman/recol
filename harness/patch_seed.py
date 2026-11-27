"""Make a copy of VICEROY.EXE deterministic for the reference runs: the game seeds rand() from the
BIOS tick count (09ef:0008 calls 0c0c:0012, reading 0040:006c); this replaces that far call with
`mov ax, SEED` and removes the relocation of the call's segment word.  Only for the harness's own
copy of the game (run/ref-game), never the player's.

    patch_seed.py GAME_DIR/VICEROY.EXE [SEED]      (SEED 0..32767, default 1; re-running changes it)
"""
import struct, sys

SITE = 0x09EF * 16 + 0x0008                          # image offset of the call
ORIGINAL = bytes.fromhex('9a12000c0c')               # call far 0c0c:0012
NEXT = bytes.fromhex('80e47f509af20d1d0d')           # and ah,7f / push ax / call far srand

def patch(path, seed):
    d = bytearray(open(path, 'rb').read())
    h = struct.unpack_from('<14H', d, 0)
    nrel, hdr, rel_ofs = h[3], h[4] * 16, h[12]
    at = hdr + SITE
    if d[at + 5:at + 14] != NEXT:
        raise SystemExit('%s: not the VICEROY.EXE this patch is for' % path)
    current = bytes(d[at:at + 5])
    if current == ORIGINAL:
        rels = [struct.unpack_from('<HH', d, rel_ofs + 4 * i) for i in range(nrel)]
        target = SITE + 3                             # the segment word of the call
        idx = [i for i, (o, s) in enumerate(rels) if s * 16 + o == target]
        if len(idx) != 1:
            raise SystemExit('relocation of the seed call not found')
        rels[idx[0]] = rels[-1]                       # drop it: last entry into its place
        rels.pop()
        for i, (o, s) in enumerate(rels):
            struct.pack_into('<HH', d, rel_ofs + 4 * i, o, s)
        struct.pack_into('<HH', d, rel_ofs + 4 * len(rels), 0, 0)
        struct.pack_into('<H', d, 6, len(rels))
    elif not (current[0] == 0xB8 and current[3:] == b'\x90\x90'):
        raise SystemExit('%s: unexpected bytes at the seed call' % path)
    d[at:at + 5] = bytes([0xB8, seed & 0xFF, seed >> 8, 0x90, 0x90])   # mov ax, seed
    open(path, 'wb').write(d)
    print('%s: rand() seeded with %d' % (path, seed))

if __name__ == '__main__':
    patch(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 1)
