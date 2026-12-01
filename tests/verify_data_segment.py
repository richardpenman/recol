"""Checks reCol's own copy of the data segment's initial contents (src/game/data_segment.c)
against VICEROY.EXE's, byte for byte, as the loader leaves them (relocations applied).
Usage: verify_data_segment.py GAME_DIR (or the path of VICEROY.EXE)"""
import os
import struct
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
LOAD_SEG = 0x0110
DGROUP_IMAGE_SEG = 0x1B5A

path = sys.argv[1]
if os.path.isdir(path):
    path = os.path.join(path, 'VICEROY.EXE')
exe = open(path, 'rb').read()
last, pages, nrel, hdr_paras = struct.unpack_from('<4H', exe, 2)
relofs = struct.unpack_from('<H', exe, 0x18)[0]
end = (pages - 1) * 512 + last if last else pages * 512
image = bytearray(exe[hdr_paras * 16:end])
for i in range(nrel):
    off, seg = struct.unpack_from('<HH', exe, relofs + 4 * i)
    a = seg * 16 + off
    if a + 2 <= len(image):
        struct.pack_into('<H', image, a, (struct.unpack_from('<H', image, a)[0] + LOAD_SEG) & 0xFFFF)
want = bytes(image[DGROUP_IMAGE_SEG * 16:])
# (the loader's thunk patching touches only the code: no thunk is in the data segment)
assert b'\x9a\xab\x0d\x0d\x11\xea' not in want and b'\x9a\x91\x0d\x0d\x11\xea' not in want

driver = r'''
#include <stdio.h>
#include "game/data_segment.h"
int main(void)
{
    static uint8_t dgroup[DATA_SEGMENT_INIT_SIZE + 16];
    for (unsigned i = 0; i < sizeof dgroup; i++)
        dgroup[i] = 0xcc;
    if (data_segment_init(dgroup, 0x%04x) != 0)
        return 2;
    for (unsigned i = DATA_SEGMENT_INIT_SIZE; i < sizeof dgroup; i++)
        if (dgroup[i] != 0xcc)
            return 3;   /* wrote past its end */
    fwrite(dgroup, 1, DATA_SEGMENT_INIT_SIZE, stdout);
    return 0;
}
''' % LOAD_SEG
os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
    src = os.path.join(work, 'driver.c')
    binary = os.path.join(work, 'driver')
    open(src, 'w').write(driver)
    subprocess.run([os.environ.get('CC', 'cc'), '-O1', '-std=c11', '-Wall', '-Werror', '-I', os.path.join(REPO, 'src'),
                    '-o', binary, src, os.path.join(REPO, 'src', 'game', 'data_segment.c')], check=True)
    result = subprocess.run([binary], stdout=subprocess.PIPE)
if result.returncode:
    print('data_segment_init failed (%d)' % result.returncode)
    sys.exit(1)
got = result.stdout
if len(got) != len(want):
    print('size: built-in %d bytes, VICEROY.EXE %d' % (len(got), len(want)))
    sys.exit(1)
differ = [i for i in range(len(want)) if got[i] != want[i]]
for i in differ[:20]:
    print('DGROUP:%04x built-in %02x, VICEROY.EXE %02x' % (i, got[i], want[i]))
print('data segment: %d bytes, %d differ' % (len(want), len(differ)))
sys.exit(1 if differ else 0)
