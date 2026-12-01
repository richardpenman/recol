"""Writes src/game/data_segment.c: the initial contents of VICEROY.EXE's data segment (DGROUP:
the strings, the tables and the variables' first values, from its start to the end of the
program's image), as C, so that reCol does not need VICEROY.EXE for them.

    gen_data_segment.py VICEROY.EXE [OUT.c]

The result is committed source; this script made its first draft and can make it again after
names are added to src/game's headers. Items: the strings (runs of text ending in a NUL), and
between them byte arrays (word arrays where the header's comment says words), runs of zeros, all
at their offsets. The labels are the names src/game's headers give these offsets: those used to
reach the data segment (data_word(NAME), data_pointer(NAME) ...) or whose comment quotes the
string found there."""
import glob
import os
import re
import struct
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
DGROUP_IMAGE_SEG = 0x1B5A      # DGROUP's paragraph in the image (0x1C6A loaded at 0x0110)

exe = open(sys.argv[1], 'rb').read()
out_path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, 'src', 'game', 'data_segment.c')
(last, pages, nrel, hdr_paras) = struct.unpack_from('<4H', exe, 2)
relofs = struct.unpack_from('<H', exe, 0x18)[0]
hdr = hdr_paras * 16
end = (pages - 1) * 512 + last if last else pages * 512
image = exe[hdr:end]
base = DGROUP_IMAGE_SEG * 16
data = image[base:]
SIZE = len(data)

relocations = []
for i in range(nrel):
    off, seg = struct.unpack_from('<HH', exe, relofs + 4 * i)
    a = seg * 16 + off - base
    if 0 <= a < SIZE:
        relocations.append(a)
relocations.sort()

# ---- labels from src/game's headers ----
used = set()
for path in glob.glob(os.path.join(REPO, 'src', 'game', '*.c')):
    text = open(path).read()
    for m in re.finditer(r'\b(?:set_)?data_\w+\(\s*(?:\(uint16_t\)\s*)?\(?\s*([A-Z][A-Z0-9_]+)', text):
        used.add(m.group(1))
    for m in re.finditer(r'\b(?:RW|RB|WW|WB|RD)\(DS,\s*(?:\(uint16_t\)\s*)?\(?\s*([A-Z][A-Z0-9_]+)', text):
        used.add(m.group(1))

labels = {}      # offset -> [(name, comment, header)]
for path in sorted(glob.glob(os.path.join(REPO, 'src', 'game', '*.h'))):
    header = os.path.basename(path)
    pending = ''
    for line in open(path):
        stripped = line.strip()
        if stripped.startswith('/*') and not re.search(r'\b[A-Z][A-Z0-9_]+\s*=', stripped):
            pending = stripped
            continue
        found = list(re.finditer(r'\b([A-Z][A-Z0-9_]*)\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*(?=[,}\s])', line))
        if not found:
            if not stripped.startswith('*') and not stripped.endswith('*/'):
                pending = ''
            continue
        comment = re.search(r'/\*(.*?)(\*/|$)', line)
        comment = comment.group(1).strip() if comment else pending.strip('/* ')
        pending = ''
        for m in found:
            name, value = m.group(1), int(m.group(2), 0)
            if value >= SIZE:
                continue
            quoted = re.match(r'"((?:[^"\\]|\\.)*)"', comment)
            ok = name in used
            if quoted:
                want = quoted.group(1).encode('latin-1').decode('unicode_escape').encode('latin-1')
                ok = data[value:value + len(want) + 1] == want + b'\0'
            if ok:
                labels.setdefault(value, []).append((name, comment, header))

# ---- strings ----
def text_byte(b):
    return 0x20 <= b < 0x7F or b in (9, 10, 13)


strings = {}     # start -> length (without the NUL)
i = 0
previous_end = 0
while i < SIZE:
    j = i
    while j < SIZE and text_byte(data[j]):
        j += 1
    run = data[i:j]
    starts_clean = i == 0 or data[i - 1] in (0, 0xff) or i in labels
    quoted_label = any(re.match(r'"', c) for _, c, _ in labels.get(i, []))
    typed_label = any(re.match(r'(a |an |the )?(signed |unsigned )?(word|byte|long|far pointer|near pointer|record|struct)', c)
                      for _, c, _ in labels.get(i, []))
    if j < SIZE and data[j] == 0 and j > i and starts_clean and not typed_label and not any(r in range(i - 1, j + 1) for r in relocations):
        long_enough = len(run) >= 2 and re.search(rb'[A-Za-z%]', run) and sum(b >= 0x80 for b in run) * 4 <= len(run)
        punctuation = len(run) == 1 and (previous_end == i or quoted_label) and 0x21 <= run[0] < 0x7F
        if long_enough or punctuation or quoted_label:
            strings[i] = len(run)
            previous_end = j + 1
            i = j + 1
            continue
    i += 1

# ---- items ----
boundaries = {0, SIZE}
for s, n in strings.items():
    boundaries.add(s)
    boundaries.add(s + n + 1)
for off in labels:
    if not any(s < off <= s + n for s, n in strings.items()):
        boundaries.add(off)
boundaries = sorted(boundaries)
in_string = {}
for s, n in strings.items():
    for off in labels:
        if s < off <= s + n:
            in_string.setdefault(s, []).append(off)


def c_string(bs):
    out = ''
    for b in bs:
        c = chr(b)
        if c == '"' or c == '\\':
            out += '\\' + c
        elif c == '?':
            out += '\\?'             # (no trigraphs)
        elif c == '\n':
            out += '\\n'
        elif c == '\r':
            out += '\\r'
        elif c == '\t':
            out += '\\t'
        elif 0x20 <= b < 0x7F:
            out += c
        else:
            out += '\\%03o' % b
    return '"' + out + '"'


def label_comment(off):
    names = labels.get(off, [])
    if not names:
        return ''
    parts = []
    for name, comment, header in names:
        comment = re.sub(r'\s+', ' ', comment).replace('*/', '* /')
        if comment.startswith('"'):
            comment = ''
        parts.append(name + (': ' + comment if comment else '') + ('' if header == 'game.h' else ' (%s)' % header))
    return '; '.join(parts)


def wrap(text, width, indent):
    words, lines, line = text.split(' '), [], ''
    for w in words:
        if line and len(line) + 1 + len(w) > width:
            lines.append(line)
            line = w
        else:
            line = (line + ' ' + w) if line else w
    lines.append(line)
    return ('\n' + indent).join(lines)


arrays = []      # C definitions
items = []       # (offset, line, comment)
reloc_set = set(relocations)


def emit_bytes(start, stop, name_comment):
    chunk = data[start:stop]
    if not any(chunk):
        items.append((start, 'ZERO(0x%04x, %d)' % (start, stop - start), name_comment))
        return
    names = labels.get(start) if name_comment else None
    is_words = names and any(re.match(r'(a )?words?\b', c) for _, c, _ in names) and (stop - start) % 2 == 0 \
        and not any(r in reloc_set for r in range(start, stop) if (r - start) % 2)
    ident = (names[0][0].lower() if names else 'unnamed') + '_%04x' % start
    if is_words:
        vals = struct.unpack_from('<%dH' % ((stop - start) // 2), chunk)
        body = ', '.join('0x%04x' % v for v in vals)
        arrays.append('static const uint16_t %s[%d] = {\n    %s};' % (ident, len(vals), wrap(body, 96, '    ')))
        items.append((start, 'WORDS(0x%04x, %s)' % (start, ident), name_comment))
    else:
        body = ', '.join('0x%02x' % b for b in chunk)
        what = '' if names else '/* unnamed: 0x%04x-0x%04x */\n' % (start, stop - 1)
        arrays.append('%sstatic const uint8_t %s[%d] = {\n    %s};' % (what, ident, len(chunk), wrap(body, 96, '    ')))
        items.append((start, 'BYTES(0x%04x, %s)' % (start, ident), name_comment))


for a, b in zip(boundaries, boundaries[1:]):
    comment = label_comment(a)
    if a in strings:
        extra = ['+%d: %s' % (off - a, label_comment(off)) for off in in_string.get(a, [])]
        comment = '; '.join([c for c in [comment] + extra if c])
        items.append((a, 'STRING(0x%04x, %s)' % (a, c_string(data[a:b - 1])), comment))
        continue
    # zeros apart (runs of 16 or more); the first piece has the label
    runs = [(m.start() + a, m.end() + a) for m in re.finditer(rb'\0{16,}', data[a:b])]
    k = a
    for z0, z1 in runs + [(b, b)]:
        if z0 > k:
            emit_bytes(k, z0, comment if k == a else '')
        if z1 > z0:
            items.append((z0, 'ZERO(0x%04x, %d)' % (z0, z1 - z0), comment if z0 == a else ''))
        k = z1

string_count = sum(1 for _, line, _ in items if line.startswith('STRING'))
lines = []
lines.append('''/* The data segment's initial contents (DGROUP, segment 0x%04x; the program's image ends at
 * DGROUP:0x%04x, the rest of the segment starts as zeros): its strings (file names, the sections of
 * the text files, formats, messages), its tables and its variables' first values, at their offsets.
 * data_segment_init puts them in place of VICEROY.EXE's copy, so that the program does not need
 * VICEROY.EXE for them.
 *
 * First drafted by tools/gen_data_segment.py from VICEROY.EXE (%d strings); the names are those of
 * src/game's headers ("unnamed" regions are only offset ranges for now). The relocations are the
 * words that hold a segment of the program: the image's value, to which the load segment is added
 * (as the DOS loader does). tests/verify_data_segment.py checks it against the EXE byte for byte. */
#include <string.h>

#include "data_segment.h"

enum { KIND_STRING, KIND_BYTES, KIND_WORDS, KIND_ZERO };

typedef struct {
    uint16_t offset, size;
    uint8_t kind;
    const void *data;
} DataItem;

/* A string: its bytes and the NUL that ends it. */
#define STRING(offset, text) {offset, sizeof(text), KIND_STRING, text}
#define BYTES(offset, array) {offset, sizeof(array), KIND_BYTES, array}
/* little-endian words */
#define WORDS(offset, array) {offset, sizeof(array), KIND_WORDS, array}
#define ZERO(offset, size) {offset, size, KIND_ZERO, NULL}
''' % (DGROUP_IMAGE_SEG + 0x110, SIZE, string_count))
lines.append('\n\n'.join(arrays))
lines.append('\nstatic const DataItem items[] = {')
for off, line, comment in items:
    entry = '    %s,' % line
    if comment:
        comment = comment.replace('*/', '* /')
        if len(entry) + len(comment) + 7 <= 110:
            entry = entry + ' /* ' + comment + ' */'
        else:
            entry = '    /* ' + wrap(comment, 100, ' * ').replace('\n *', '\n     *') + ' */\n' + entry
    lines.append(entry)
lines.append('};')
lines.append('''
/* The words at these offsets hold a segment of the program's image (relative to it): far pointers
 * to its code (the C library's start-up and exit tables). */
static const uint16_t relocations[] = {
    %s};
''' % wrap(', '.join('0x%04x' % r for r in relocations), 96, '    '))
lines.append('''int data_segment_init(uint8_t *dgroup, uint16_t load_segment)
{
    uint32_t at = 0;
    memset(dgroup, 0, DATA_SEGMENT_INIT_SIZE);
    for (size_t i = 0; i < sizeof items / sizeof *items; i++) {
        const DataItem *item = &items[i];
        if (item->offset != at || item->offset + item->size > DATA_SEGMENT_INIT_SIZE)
            return -1;      /* (the items cover the image's part exactly, in order) */
        if (item->kind == KIND_WORDS) {
            const uint16_t *words = item->data;
            for (unsigned k = 0; k < item->size / 2u; k++) {
                dgroup[item->offset + 2 * k] = (uint8_t)words[k];
                dgroup[item->offset + 2 * k + 1] = (uint8_t)(words[k] >> 8);
            }
        } else if (item->kind != KIND_ZERO) {
            memcpy(dgroup + item->offset, item->data, item->size);
        }
        at = item->offset + item->size;
    }
    if (at != DATA_SEGMENT_INIT_SIZE)
        return -1;
    for (size_t i = 0; i < sizeof relocations / sizeof *relocations; i++) {
        uint8_t *p = dgroup + relocations[i];
        uint16_t v = (uint16_t)((p[0] | p[1] << 8) + load_segment);
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
    }
    return 0;
}
''')
open(out_path, 'w').write('\n'.join(lines))
print('%s: %d items, %d strings, %d labelled offsets, %d relocations, %d bytes' % (
    out_path, len(items), string_count, len(labels), len(relocations), SIZE))
