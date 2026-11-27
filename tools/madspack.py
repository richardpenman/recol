"""MADSPACK 2.0 container + FAB decompression (MicroProse MADS engine), as used by Colonization."""
import struct, sys

def fab_decompress(src: bytes, dest_size: int) -> bytes:
    if src[:3] != b'FAB':
        raise ValueError('not FAB data')
    shift = src[3]
    if not 10 <= shift <= 13:
        raise ValueError('bad FAB shift %d' % shift)
    ofs_shift = 16 - shift
    ofs_mask = (0xFF << (shift - 8)) & 0xFF
    len_mask = (1 << ofs_shift) - 1
    st = {'p': 6, 'left': 16, 'buf': struct.unpack_from('<H', src, 4)[0]}
    def bit():
        st['left'] -= 1
        if st['left'] == 0:
            st['buf'] = (struct.unpack_from('<H', src, st['p'])[0] << 1) | (st['buf'] & 1)
            st['p'] += 2
            st['left'] = 16
        b = st['buf'] & 1
        st['buf'] >>= 1
        return b
    out = bytearray()
    while True:
        if bit() == 0:
            if bit() == 0:
                n = ((bit() << 1) | bit()) + 2
                ofs = src[st['p']] - 256
                st['p'] += 1
            else:
                p = st['p']
                ofs = ((((src[p + 1] >> ofs_shift) | ofs_mask) << 8) | src[p]) - 65536
                n = src[p + 1] & len_mask
                st['p'] += 2
                if n == 0:
                    n = src[st['p']]; st['p'] += 1
                    if n == 0:
                        break
                    if n == 1:
                        continue
                    n += 1
                else:
                    n += 2
            for _ in range(n):
                out.append(out[len(out) + ofs])
        else:
            out.append(src[st['p']]); st['p'] += 1
    if len(out) != dest_size:
        raise ValueError('FAB size mismatch %d != %d' % (len(out), dest_size))
    return bytes(out)

def is_madspack(data: bytes) -> bool:
    return data[:12] == b'MADSPACK 2.0'

def read_madspack(data: bytes):
    """Return list of (type, flags, bytes) for each item."""
    if not is_madspack(data):
        raise ValueError('not MADSPACK')
    count = struct.unpack_from('<H', data, 14)[0]
    pos = 16 + 0xA0
    items = []
    for i in range(count):
        typ, flags, size, csize = struct.unpack_from('<BBII', data, 16 + i * 10)
        raw = data[pos:pos + csize]
        pos += csize
        items.append((typ, flags, fab_decompress(raw, size) if size != csize else raw))
    return items

if __name__ == '__main__':
    for fn in sys.argv[1:]:
        d = open(fn, 'rb').read()
        its = read_madspack(d)
        print(fn, ' '.join('[%d f%02x %d]' % (t, f, len(b)) for t, f, b in its))
