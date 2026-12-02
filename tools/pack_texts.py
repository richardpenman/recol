"""reCol's own texts other than GAME.TXT, kept in src/platform/pack_texts.c.

    pack_texts.py dump [DIR]           the built-in texts as files (DIR default build/texts)
    pack_texts.py to-c [DIR]           src/platform/pack_texts.c from DIR's files
    pack_texts.py check [ORIGINAL_DIR] the built-in texts against a player's Colonization

NAMES.TXT, LABELS.TXT, MENU.TXT, PEDIA.TXT, COLONY.TXT, TRIBE.TXT, WOODCUT.TXT, OPENING.TXT,
CLOSING.TXT and DEBUG.TXT (the cheat menu's dialogs) are written for reCol (MIT, like the rest of its code) and built into the program,
one string per line of each file; pack_open (src/platform/custom.c) serves them when neither
the custom folder nor the player's Colonization has the file (a text/ file in FreeCol's folder
or the pack is taken first: FreeCol's TRIBE.TXT goes with its map). GAME.TXT has its own table
and tool (tools/game_text.py).

ORIGINAL_DIR defaults to $RECOL_GAME, else run/game. The originals are only read to compare
(they are copyrighted and never enter the repository). The checks, file by file:
- every file: plain ASCII, no line longer than 78 characters (the game reads lines with fgets
  into 80 bytes), the same section keys in the same order (an @END added is allowed);
- the rules' tables (NAMES.TXT, TRIBE.TXT, OPENING.TXT, CLOSING.TXT): the lines the game reads
  have the same fields, every number the same as the original's (the game's rules: saved games
  and the checks against the original rely on them), the few names the game looks for (the
  map's file, the tribes' names TRIBE.TXT is sectioned by, the orders' letters) the same, every
  other name no longer than the original's (the game keeps them in fixed room);
- LABELS.TXT, MENU.TXT, WOODCUT.TXT, DEBUG.TXT: the same number of lines in each section (they
  are read by number), none longer than the original's, a menu entry's keys (~X) and figure
  spaces (#) the same; DEBUG.TXT's directives and substitutions (%NUMBER0 ...) the same;
- MENU.TXT by itself: each entry's key as the game takes it (menu_key: the character after the
  last '~', or an F key) is one: no entry ends in '~' or in a blank (the game trims it), so "No
  Orders" keeps Space and the cheat menu its Shift-F keys;
- COLONY.TXT: names of at most 23 characters, each nation's list ended by @STOP;
- PEDIA.TXT: the categories and concepts as lines no longer than the original's (and the same
  count); each page's directives the same, its text no larger than the original's (characters,
  and the memory its lines take: 11 bytes each more), { } paired, '%' only as "%%";
- not copied: no line of words (4 or more) the same as the original's at that place, except a
  page's heading (^{NAME}); no run of RUN_LIMIT (6) words shared with the original (within a
  line, for all but PEDIA.TXT, whose prose runs on across lines), except names (RUN_ALLOWED).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
C_SOURCE = os.path.join(ROOT, 'src', 'platform', 'pack_texts.c')
FILES = ['NAMES.TXT', 'LABELS.TXT', 'MENU.TXT', 'PEDIA.TXT', 'COLONY.TXT', 'TRIBE.TXT',
         'WOODCUT.TXT', 'OPENING.TXT', 'CLOSING.TXT', 'DEBUG.TXT']
DATA_FILES = {'NAMES.TXT', 'TRIBE.TXT', 'OPENING.TXT', 'CLOSING.TXT', 'COLONY.TXT'}
MAX_LINE = 78
RUN_LIMIT = 6
COLONY_NAME = 23
# NAMES.TXT: the lines each section's reader takes (src/game/names.c), and the fields that must
# stay as the original's because the game looks them up: {section: [field index]}
NAMES_READ = {
    'SEASONS': 2, 'UNFORESTED': 8, 'FORESTED': 8, 'OTHER': 5, 'OTHER_NAMES': 5, 'RESOURCE': 14,
    'COUNTRY': 4, 'NATIONALITY': 4, 'NATIONABBREV': 4, 'HOMEPORT': 4, 'COLONYNAME': 4,
    'INDEPENDENT': 4, 'LEADERNAME': 4, 'MISSION': 4, 'DIFFICULTY': 5, 'CLASS': 8, 'BUILDING': 42,
    'SCENARIO': 2, 'JOB': 28, 'CARGO': 20, 'UNIT': 23, 'ORDERS': 13, 'ACTIONS': 10, 'VALUES': 4,
    'ATTITUDE': 5, 'ATTITUDINAL': 5, 'LEVELS': 5, 'TRIBES': 8, 'FOUNDING': 6, 'FATHERS': 25,
    'COLORS': 1,
}
NAMES_SAME = {'SCENARIO': [0], 'TRIBES': [1], 'ORDERS': [1]}
# Runs of words that may be shared with the original: names of people, places and things.
RUN_ALLOWED = [
    'bartolome de las casas', 'juan gines de sepulveda', 'sieur de la salle',
    'seven cities of cibola', 'sons of liberty', 'continental congress',
    'united states of america', 'hudson s bay company',
]
NUMBER = re.compile(r'^[-+]?[0-9]+$')
SECTION = re.compile(r'^@([A-Za-z0-9_]+)$')
DIRECTIVES = {'OPTIONS', 'PROMPT', 'TEXT', 'SMALLFONT', 'CHECKBOX'}


# ---- reading the texts ----

def read_text(path):
    with open(path, encoding='latin-1') as f:
        return f.read()


def is_section(line):
    m = SECTION.match(line)
    return bool(m) and m.group(1).upper() not in DIRECTIVES


def raw_lines(text):
    """A file's lines as the game reads them: newline cut, spaces around trimmed."""
    return [l.strip() for l in text.replace('\r\n', '\n').replace('\r', '\n').split('\n')]


def sections(text, name):
    """[(key, [lines])]: every line after a section's heading up to the next heading, as the
    game reads them (blank lines and comments kept, but "@;" comments left out)."""
    out = []
    for line in raw_lines(text):
        if line.startswith('@;'):
            continue
        if is_section(line):
            out.append((line[1:].upper(), []))
        elif out:
            out[-1][1].append(line)
    return out


def body(lines):
    """The lines up to the first blank one (a page, a list read until its end)."""
    out = []
    for line in lines:
        if not line:
            break
        out.append(line)
    return out


def fields(line):
    """A table line's fields, its trailing comment left out."""
    if ';' in line:
        line = line[:line.index(';')]
    return [f.strip() for f in line.split(',')]


def is_comment(line):
    return line.startswith(';')


# ---- the C source ----

def c_string(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def c_unstring(s):
    return re.sub(r'\\(.)', lambda m: {'n': '\n', 't': '\t'}.get(m.group(1), m.group(1)), s)


def table_name(name):
    return name.split('.')[0].lower() + '_lines'


def read_c(path=C_SOURCE):
    """{FILE: [lines]} from pack_texts.c."""
    text = read_text(path)
    out = {}
    for name in FILES:
        start = text.index('%s[] = {' % table_name(name))
        part = text[start:text.index('\n};', start)]
        part = re.sub(r'/\*.*?\*/', '', part, flags=re.S)
        out[name] = [c_unstring(m.group(1)) for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', part)]
    return out


def file_text(lines):
    return ''.join(line + '\r\n' for line in lines)


HEADER = '''/* reCol's own texts (MIT, like the rest of reCol's code): NAMES.TXT, LABELS.TXT, MENU.TXT,
 * PEDIA.TXT, COLONY.TXT, TRIBE.TXT, WOODCUT.TXT, OPENING.TXT, CLOSING.TXT and DEBUG.TXT written
 * afresh in the game's own formats (GAME.TXT: game_text.c). The game reads one as its file when neither the
 * custom folder nor the player's Colonization has it (pack_open, src/platform/custom.c):
 * pack_text_file() makes the file. Each table is the file, one string per line; the rules' numbers
 * in NAMES.TXT, TRIBE.TXT, OPENING.TXT and CLOSING.TXT are the game's. Made and checked by
 * tools/pack_texts.py (to-c from files, dump to files, check against a player's originals:
 * tests/pack_texts_test.py). */
#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "pack_texts.h"
'''

FOOTER = '''
static const struct {
    const char *name;
    const char *const *lines;
} pack_texts[] = {
%s
};

static const char *const *find_text(const char *name)
{
    for (size_t i = 0; i < sizeof pack_texts / sizeof pack_texts[0]; i++) {
        const char *a = pack_texts[i].name, *b = name;
        while (*a && toupper((unsigned char)*a) == toupper((unsigned char)*b))
            a++, b++;
        if (!*a && !*b)
            return pack_texts[i].lines;
    }
    return NULL;
}

int pack_text_has(const char *name)
{
    return find_text(name) != NULL;
}

/* The text as a file: its lines, each ending in CR LF like the original's. */
char *pack_text_file(const char *name, size_t *size)
{
    const char *const *lines = find_text(name);
    if (!lines)
        return NULL;
    size_t n = 0;
    for (int i = 0; lines[i]; i++)
        n += strlen(lines[i]) + 2;
    char *file = malloc(n + 1), *at = file;
    if (!file)
        return NULL;
    for (int i = 0; lines[i]; i++) {
        size_t length = strlen(lines[i]);
        memcpy(at, lines[i], length);
        at += length;
        *at++ = '\\r';
        *at++ = '\\n';
    }
    *at = 0;
    *size = n;
    return file;
}
'''


def to_c(folder, out=C_SOURCE):
    parts = [HEADER]
    for name in FILES:
        lines = raw_lines(read_text(os.path.join(folder, name)))
        while lines and not lines[-1]:
            lines.pop()
        for line in lines:
            bad = [c for c in line if not ' ' <= c <= '~']
            if bad:
                raise SystemExit('%s: not plain ASCII: %r' % (name, line))
        parts.append('\nstatic const char *const %s[] = {\n%s\n    NULL\n};\n' % (
            table_name(name), '\n'.join('    %s,' % c_string(l) for l in lines)))
    entries = '\n'.join('    {"%s", %s},' % (name, table_name(name)) for name in FILES)
    with open(out, 'w', encoding='latin-1', newline='\n') as f:
        f.write(''.join(parts) + FOOTER % entries)
    print('%s: %d files' % (out, len(FILES)))


def dump(folder):
    os.makedirs(folder, exist_ok=True)
    for name, lines in read_c().items():
        with open(os.path.join(folder, name), 'w', encoding='latin-1', newline='') as f:
            f.write(file_text(lines))
    print('%s: %d files' % (folder, len(FILES)))


# ---- the checks ----

def original_dir(arg=None):
    for d in (arg, os.environ.get('RECOL_GAME'), os.path.join(ROOT, 'run', 'game')):
        if d and os.path.isdir(d) and find_file(d, 'NAMES.TXT'):
            return d
    return None


def find_file(folder, name):
    for f in os.listdir(folder):
        if f.upper() == name:
            return os.path.join(folder, f)
    return None


def menu_key(entry):
    """A menu entry's key as the game takes it (src/game/forms.c text_hotkey): the character after
    its last '~' (a letter in capitals), or with the first '~' marking an F and the last a digit a
    function key: 'F1' ... 'F10', 'Shift-F1' (a '0' 2 after the first), 'Ctrl-F1' (and 4 after).
    None without a '~', '' when the last '~' ends the entry."""
    if '~' not in entry:
        return None
    first, last = entry.index('~'), entry.rindex('~')
    after = entry[last + 1:last + 2]
    if first != last and entry[first + 1:first + 2] == 'F' and after.isdigit():
        prefix = ''
        if entry[first + 3:first + 4] == '0':
            prefix = 'Ctrl-' if entry[first + 5:first + 6] == '0' else 'Shift-'
        number = 10 if entry[last - 1:last] == '1' and after == '0' else int(after)
        return '%sF%d' % (prefix, number)
    return after.upper()


def check_alone(name, lines):
    """Problems of a text by itself (no original needed)."""
    problems = []
    if name == 'MENU.TXT':
        for line in lines:
            if '~' in line and not is_comment(line) and (line != line.rstrip() or menu_key(line) == ''):
                problems.append('MENU.TXT: an entry whose key the game cannot read: %r' % line)
    for line in lines:
        if len(line) > MAX_LINE:
            problems.append('%s: a line of %d characters: %r' % (name, len(line), line))
        if any(not ' ' <= c <= '~' for c in line):
            problems.append('%s: not plain ASCII: %r' % (name, line))
    text = file_text(lines)
    secs = sections(text, name)
    keys = [k for k, _ in secs]
    if name == 'NAMES.TXT':
        for key, count in NAMES_READ.items():
            if key not in keys:
                problems.append('NAMES.TXT: no @%s' % key)
                continue
            read = dict(secs)[key][:count]
            if len(read) < count or any(not l or is_comment(l) for l in read):
                problems.append('NAMES.TXT @%s: fewer than %d lines of data' % (key, count))
    if name == 'COLONY.TXT':
        for key in ('ENGLISH', 'FRENCH', 'SPANISH', 'DUTCH'):
            if key not in keys or keys.index(key) + 1 >= len(keys) or keys[keys.index(key) + 1] != 'STOP':
                problems.append('COLONY.TXT: @%s not ended by @STOP' % key)
                continue
            names = [fields(l)[0] for l in dict(secs)[key] if l and not is_comment(l)]
            if not names:
                problems.append('COLONY.TXT @%s: no names' % key)
            problems += ['COLONY.TXT @%s: %r is longer than %d' % (key, n, COLONY_NAME)
                         for n in names if len(n) > COLONY_NAME]
    if name == 'PEDIA.TXT':
        for key, sec in secs:
            if key in ('PEDIA', 'MISCELLANEOUS', 'END'):
                continue
            page = body(sec)
            joined = ' '.join(page)
            if joined.count('{') != joined.count('}'):
                problems.append('PEDIA.TXT @%s: { and } not paired' % key)
            if re.search(r'%(?!%)', joined.replace('%%', '')):
                problems.append('PEDIA.TXT @%s: a lone %%' % key)
    return problems


def words(lines, per_line):
    out = []
    for line in lines:
        if not line or line.startswith('@') or is_comment(line):
            out.append(None)
            continue
        text = line.split(';')[0] if per_line else line
        text = re.sub(r'%[A-Za-z]*[0-9]*', ' ', text).replace('_', ' ').replace('~', '')
        found = [w.lower() for w in re.findall(r"[A-Za-z0-9]+(?:'[A-Za-z]+)?", text) if not NUMBER.match(w)]
        # (a line of fewer than 4 words, a name or a heading, stands alone)
        if per_line or len(found) < 4:
            out.append(None)
        out.extend(found)
        if per_line or len(found) < 4:
            out.append(None)
    return out


def shared_runs(new_lines, old_lines, per_line, least=4):
    """Runs of `least` or more words of the new text also in the original's: [(length, text)]."""
    a, b = words(new_lines, per_line), words(old_lines, per_line)
    where = {}
    for j in range(len(b) - least + 1):
        key = tuple(b[j:j + least])
        if None not in key:
            where.setdefault(key, []).append(j)
    runs = {}
    for i in range(len(a) - least + 1):
        key = tuple(a[i:i + least])
        if None in key or (i and tuple(a[i - 1:i - 1 + least]) in where):
            continue
        best = 0
        for j in where.get(key, ()):
            n = least
            while i + n < len(a) and j + n < len(b) and a[i + n] is not None and a[i + n] == b[j + n]:
                n += 1
            best = max(best, n)
        if best:
            runs[' '.join(a[i:i + best])] = best
    return sorted(((n, t) for t, n in runs.items()), key=lambda r: -r[0])


def run_allowed(text):
    return any(name in text and len(text.split()) - len(name.split()) < RUN_LIMIT or text in name
               for name in RUN_ALLOWED)


def word_count(line):
    return len(re.findall(r'[A-Za-z]{2,}', re.sub(r'%[A-Za-z]*[0-9]*', ' ', line)))


def is_heading(line):
    """A page's heading (^{NAME}) or an entry of a list of names (^- NAME)."""
    return bool(re.match(r'^\^*\{[^{}]*\}$', line)) or line.startswith('^- ')


def check_against(name, lines, original_text):
    """Problems of a text against the original's, and the longest shared runs of words."""
    problems = []
    new = sections(file_text(lines), name)
    old = sections(original_text, name)
    new_keys, old_keys = [k for k, _ in new], [k for k, _ in old]
    if new_keys != old_keys and not (new_keys[-1:] == ['END'] and new_keys[:-1] == old_keys):
        problems.append('%s: keys differ: %s' % (name, [k for k in new_keys if k not in old_keys] +
                                                 ['-' + k for k in old_keys if k not in new_keys]
                                                 or 'order'))
        return problems, []
    for (key, a), (_, b) in zip(new, old):
        where = '%s @%s' % (name, key)
        if name == 'NAMES.TXT':
            count = NAMES_READ.get(key, 0)
            for i, (x, y) in enumerate(zip(a[:count], b[:count])):
                fx, fy = fields(x), fields(y)
                if len(fx) != len(fy):
                    problems.append('%s line %d: %d fields, the original %d' % (where, i + 1, len(fx), len(fy)))
                    continue
                for k, (p, q) in enumerate(zip(fx, fy)):
                    if NUMBER.match(q) or (len(q) == 1 and not q.isalpha()) or k in NAMES_SAME.get(key, []):
                        if p != q:
                            problems.append('%s line %d field %d: %r, the original %r' % (where, i + 1, k + 1, p, q))
                    elif len(p) > len(q):
                        problems.append('%s line %d: %r is longer than the original\'s %d' % (where, i + 1, p, len(q)))
        elif name in ('TRIBE.TXT', 'OPENING.TXT', 'CLOSING.TXT'):
            da = [l for l in a if l and not is_comment(l)]
            db = [l for l in b if l and not is_comment(l)]
            if key == 'MESSAGES':
                if len(da) != len(db) or any(len(x) > len(y) for x, y in zip(da, db)):
                    problems.append('%s: not the original\'s lines and lengths' % where)
            elif [fields(l) for l in da] != [fields(l) for l in db]:
                problems.append('%s: the numbers differ from the original\'s' % where)
        elif name in ('LABELS.TXT', 'MENU.TXT', 'WOODCUT.TXT', 'DEBUG.TXT'):
            da, db = list(a), list(b)
            while da and not da[-1]:
                da.pop()
            while db and not db[-1]:
                db.pop()
            if len(da) != len(db):
                problems.append('%s: %d lines, the original %d' % (where, len(da), len(db)))
            for i, (x, y) in enumerate(zip(da, db)):
                if len(x) > len(y):
                    problems.append('%s line %d: %r is longer than the original\'s %d' % (where, i + 1, x, len(y)))
                if name == 'MENU.TXT' and (re.findall(r'~(.)', x) != re.findall(r'~(.)', y) or
                                           x.count('#') != y.count('#') or menu_key(x) != menu_key(y.rstrip())):
                    problems.append('%s line %d: keys or # not the original\'s: %r' % (where, i + 1, x))
                if name == 'DEBUG.TXT' and (re.findall(r'~.|%[A-Z]+[0-9]*|^@.*', x) !=
                                            re.findall(r'~.|%[A-Z]+[0-9]*|^@.*', y) or (x == '') != (y == '')):
                    problems.append('%s line %d: keys, directives, substitutions or blanks not the '
                                    'original\'s: %r' % (where, i + 1, x))
        elif name == 'PEDIA.TXT':
            if key in ('PEDIA', 'MISCELLANEOUS'):
                da, db = body(a), body(b)
                if len(da) != len(db) or any(len(x) > len(y) for x, y in zip(da, db)) or \
                        (key == 'MISCELLANEOUS' and da[0] != db[0]):
                    problems.append('%s: not the original\'s lines and lengths' % where)
                continue
            da, db = body(a), body(b)
            if [l for l in da if l.startswith('@')] != [l for l in db if l.startswith('@')]:
                problems.append('%s: directives differ' % where)
            size_a, size_b = sum(len(l) for l in da), sum(len(l) for l in db)
            if size_a > size_b or size_a + 11 * len(da) > size_b + 11 * len(db):
                problems.append('%s: %d characters in %d lines, the original %d in %d' % (
                    where, size_a, len(da), size_b, len(db)))
    # not copied
    for (key, a), (_, b) in zip(new, old):
        if name == 'NAMES.TXT' and key != 'ACTIONS':
            continue            # the tables: names, and the rules' numbers
        for x, y in zip(a, b):
            if is_comment(x) or is_comment(y) or is_heading(x) or word_count(y) < 4:
                continue
            norm = lambda s: ' '.join(s.split(';')[0].lower().split()) if name in DATA_FILES else ' '.join(s.lower().split())  # noqa: E731
            if norm(x) == norm(y):
                problems.append('%s @%s: a line the same as the original\'s: %r' % (name, key, x))
    per_line = name != 'PEDIA.TXT'
    old_lines = raw_lines(original_text)
    new_lines = [l for l in lines if not is_heading(l)]
    runs = shared_runs(new_lines, old_lines, per_line)
    flagged = [(n, t) for n, t in runs if n >= RUN_LIMIT and not run_allowed(t)]
    problems += ['%s: %d words shared with the original: "%s"' % (name, n, t) for n, t in flagged]
    return problems, runs


def sizes(name, lines, original_text):
    """(characters of text, the original's), comments left out."""
    count = lambda ls: sum(len(l) for l in ls if l and not is_comment(l) and not l.startswith('@'))  # noqa: E731
    return count(lines), count(raw_lines(original_text))


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    command = args[0]
    if command == 'to-c':
        to_c(args[1] if len(args) > 1 else os.path.join(ROOT, 'build', 'texts'))
        return 0
    if command == 'dump':
        dump(args[1] if len(args) > 1 else os.path.join(ROOT, 'build', 'texts'))
        return 0
    if command == 'check':
        texts = read_c()
        folder = original_dir(args[1] if len(args) > 1 else None)
        problems = []
        for name in FILES:
            problems += check_alone(name, texts[name])
            if not folder:
                continue
            path = find_file(folder, name)
            if not path:
                continue
            original = read_text(path)
            found, runs = check_against(name, texts[name], original)
            problems += found
            new_size, old_size = sizes(name, texts[name], original)
            print('%-12s %6d characters (the original %6d)  longest shared runs: %s' % (
                name, new_size, old_size, ', '.join('%d "%s"' % r for r in runs[:3]) or 'none of 4 words'))
        for p in problems:
            print(p)
        print('%d problems%s' % (len(problems), '' if folder else ' (no originals to compare with)'))
        return 1 if problems else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
