"""The functions replaced by hand-written C (the LIFTED_ macros in src/game), which the recompiler
generates as orig_NAME.

    python tools/recomp/lifted.py OUT

writes their names to OUT, one per line, only when they changed: the Makefile runs this on every
build and recompiles VICEROY.EXE only when the list (not any edit to src/game) changes."""
import os
import re
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))
PATTERN = re.compile(r'^LIFTED_(?:FAR|NEAR|FAR_UNCHECKED|FAR_UNCHECKED_POPPING|NEAR_UNCHECKED|NEAR_UNCHECKED_POPPING|FAR_POPPING|'
                     r'NEAR_POPPING|FAR_CHECKED_WHEN|FAR_CHECKED_WHEN_POPPING|INTERRUPT)\((\w+)[,)]', re.M)


def lifted_names():
    names = set()
    gdir = os.path.join(REPO, 'src', 'game')
    if os.path.isdir(gdir):
        for fn in sorted(os.listdir(gdir)):
            if fn.endswith('.c'):
                names |= set(PATTERN.findall(open(os.path.join(gdir, fn)).read()))
    return names


if __name__ == '__main__':
    out = sys.argv[1]
    text = ''.join(name + '\n' for name in sorted(lifted_names()))
    if not os.path.exists(out) or open(out).read() != text:
        os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
        open(out, 'w').write(text)
