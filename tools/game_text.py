"""reCol's own GAME.TXT: the messages written for reCol, kept in src/platform/game_text.c.

    game_text.py dump [OUT]              the built-in text as a GAME.TXT (to start a custom/GAME.TXT)
    game_text.py check [ORIGINAL]        checks the built-in text against a player's GAME.TXT
    game_text.py check-chunk FILE [ORIGINAL]   the same for a part written as a GAME.TXT
    game_text.py to-c FILE...            src/platform/game_text.c from parts written as GAME.TXT

ORIGINAL defaults to $RECOL_GAME/GAME.TXT, else run/game/GAME.TXT. The original is only read to
compare: its keys, directives, blank lines, control codes and lengths must match (the program
finds sections by key, reads some by line number, and keeps lines in fixed buffers), and no
line or long run of words may be the same (the new text is written afresh, docs/ASSETS.md).

The rules, line by line (the new text has the same lines as the original, the original's dead
lines "@^..." left out):
- a blank line, a directive (@width=190, @options, @@...) or a line without words (^, _, ____,
  1492) stays as it is;
- a line of text keeps its leading ^ or ^^ (alone or centred), its substitutions (%STRING0,
  %NUMBER1, %HEX0, %COUNTRY, %YEAR, %%) in the same order, its { and } (highlighting) and its
  hotkey (~ and the same letter);
- it is no longer than the original's line (choices: than 12 characters if that is more), and
  at most 78 characters (the game reads lines with fgets into 80 bytes);
- it is not the same as the original's line, unless it is only names (SAME_ALLOWED);
- no run of RUN_LIMIT words is shared with the original, unless it is a name (RUN_ALLOWED).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
C_SOURCE = os.path.join(ROOT, 'src', 'platform', 'game_text.c')
DIRECTIVES = {'OPTIONS', 'PROMPT', 'TEXT', 'SMALLFONT', 'CHECKBOX'}
TOKEN = re.compile(r'%(?:STRING[0-9]|NUMBER[0-9]|HEX[0-9]|COUNTRY|YEAR|%)', re.I)
MAX_LINE = 78
CHOICE_FLOOR = 12
RUN_LIMIT = 6

# Lines that may be the same as the original's: names and single words the game needs.
SAME_ALLOWED = {
    'yes', 'no', 'england', 'france', 'spain', 'netherlands', 'colony:', 'name:', 'viceroy',
    'governor', 'explorer', 'conquistador', 'discoverer', 'cancel', 'ok', 'english', 'french',
    'spanish', 'dutch', 'king',
}
# Runs of words that may be shared: names of people, places and things of the game.
RUN_ALLOWED = [
    'bartolome de las casas', 'juan gines de sepulveda', 'sieur de la salle',
    'fountain of youth', 'seven cities of cibola', 'sons of liberty', 'royal expeditionary force',
]


def is_section(line):
    m = re.match(r'^@([A-Za-z0-9_]+)$', line)
    return bool(m) and m.group(1).upper() not in DIRECTIVES and '=' not in line


def is_dead(line):
    """A line the program never reads as text: "@" then no letter (in an unused "@@" block)."""
    return line.startswith('@') and not re.match(r'^@@?[A-Za-z]', line)


def has_words(line):
    return bool(re.search('[A-Za-z]', TOKEN.sub('', line)))


def read_lines(path):
    """A GAME.TXT's lines as the game reads them (trimmed), comments before the first section and
    dead lines left out; "//" lines (notes in a part being written) too."""
    out, started = [], False
    for raw in open(path, encoding='latin-1').read().splitlines():
        line = raw.strip()
        if line.startswith('//'):
            continue
        if not started:
            if is_section(line):
                started = True
            else:
                continue
        if is_dead(line):
            continue
        out.append(line)
    while out and not out[-1]:
        out.pop()
    return out


def sections(lines):
    """[(key, [lines])] in order."""
    out = []
    for line in lines:
        if is_section(line):
            out.append((line[1:], []))
        elif out:
            out[-1][1].append(line)
    for _, body in out:
        while body and not body[-1]:
            body.pop()
    return out


def parts(body):
    """Each line's part as message_load reads it: 1 text, 2 choices, 0 directive/blank/after."""
    out, part = [], 1
    for line in body:
        if not line:
            part += 1
            out.append(0)
        elif line.startswith('@'):
            word = line[1:].upper()
            if word in ('OPTIONS', 'PROMPT'):
                part = 2
            elif word == 'TEXT':
                part = 1
            elif not re.match(r'^(SMALLFONT|Y|X|WIDTH|LENGTH|CHECKBOX|DEFAULT)', word):
                part = 3
            out.append(0)
        else:
            out.append(part if part < 3 else 1)
    return out


def marks(line):
    lead = re.match(r'^\^*', line).group(0)[:2]
    tokens = [t.upper() for t in TOKEN.findall(line)]
    hotkeys = [m.upper() for m in re.findall(r'~(.)', line)]
    return lead, tokens, line.count('{'), line.count('}'), hotkeys


def check_sections(new, original, only=None):
    """Problems as text lines. `only`: the keys to check (a part), else all, in order."""
    problems = []
    old = dict(original)
    order = [k for k, _ in original]
    keys = [k for k, _ in new]
    if only is None:
        if keys != order:
            missing = [k for k in order if k not in keys]
            extra = [k for k in keys if k not in old]
            problems.append('keys differ: missing %s, extra %s%s' % (
                missing[:20], extra[:20], '' if missing or extra else ' (order)'))
    else:
        for k in keys:
            if k not in old:
                problems.append('%s: no such section in the original' % k)
        want = [k for k in order if k in set(keys)]
        if keys != want:
            problems.append('sections out of order')
    for key, body in new:
        if key not in old:
            continue
        ref = old[key]
        if len(body) != len(ref):
            problems.append('%s: %d lines, the original has %d' % (key, len(body), len(ref)))
        kinds = parts(ref)
        for i, (a, b) in enumerate(zip(body, ref)):
            where = '%s line %d' % (key, i + 1)
            if not b or b.startswith('@') or not has_words(b):
                if a != b:
                    problems.append('%s: must stay %r, is %r' % (where, b, a))
                continue
            if not a:
                problems.append('%s: empty, the original has text' % where)
                continue
            if a.startswith('@'):
                problems.append('%s: a text line may not start with @' % where)
            if marks(a) != marks(b):
                problems.append('%s: marks %s, the original %s' % (where, marks(a), marks(b)))
            room = max(len(b), CHOICE_FLOOR) if kinds[i] == 2 else len(b)
            room = min(room, MAX_LINE)
            if len(a) > room:
                problems.append('%s: %d characters, at most %d' % (where, len(a), room))
            if a.lower() == b.lower() and a.lower().strip('^.!? ') not in SAME_ALLOWED:
                problems.append('%s: the same as the original: %r' % (where, a))
    return problems


def words(lines):
    out = []
    for line in lines:
        if not line or line.startswith('@') or line.startswith(';'):
            if out and isinstance(out[-1], str):
                out.append(object())    # a break no run crosses (equal to nothing)
            continue
        text = TOKEN.sub(' ', line).replace('_', ' ')
        out.extend(w.lower() for w in re.findall(r"[A-Za-z0-9]+(?:'[A-Za-z]+)?", text))
    return out


def shared_runs(new_lines, old_lines, least=4):
    """The runs of words of `new` also in `old`, `least` words or more: [(length, text)], longest
    first, each maximal run once."""
    a, b = words(new_lines), words(old_lines)
    where = {}
    for j in range(len(b) - least + 1):
        where.setdefault(tuple(b[j:j + least]), []).append(j)
    runs = {}
    for i in range(len(a) - least + 1):
        if i and tuple(a[i - 1:i - 1 + least]) in where:
            continue        # inside a run found from an earlier word
        best = 0
        for j in where.get(tuple(a[i:i + least]), ()):
            n = least
            while i + n < len(a) and j + n < len(b) and a[i + n] == b[j + n]:
                n += 1
            best = max(best, n)
        if best:
            runs[' '.join(a[i:i + best])] = best
    return sorted(((n, t) for t, n in runs.items()), key=lambda r: -r[0])


def run_allowed(text):
    return any(text in name or name in text and len(text.split()) - len(name.split()) < RUN_LIMIT
               for name in RUN_ALLOWED)


def copy_report(new_lines, old_lines):
    runs = shared_runs(new_lines, old_lines)
    flagged = [(n, t) for n, t in runs if n >= RUN_LIMIT and not run_allowed(t)]
    return runs, flagged


# ---- the C source ----

def c_string(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def c_unstring(s):
    return re.sub(r'\\(.)', lambda m: {'n': '\n', 't': '\t'}.get(m.group(1), m.group(1)), s)


def read_c(path=C_SOURCE):
    """The lines of the table in game_text.c."""
    text = open(path, encoding='latin-1').read()
    body = text[text.index('game_text_lines[] = {'):]
    body = body[:body.index('\n};')]
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    return [c_unstring(m.group(1)) for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', body)]


def original_path(arg=None):
    if arg:
        return arg
    for d in (os.environ.get('RECOL_GAME'), os.path.join(ROOT, 'run', 'game')):
        if d and os.path.isdir(d):
            for f in os.listdir(d):
                if f.upper() == 'GAME.TXT':
                    return os.path.join(d, f)
    return None


def raw_parts(paths):
    """The parts' lines with their "//" notes, as written (stripped)."""
    out = []
    for p in paths:
        started = False
        for raw in open(p, encoding='latin-1').read().splitlines():
            line = raw.strip()
            if not started and not is_section(line) and not line.startswith('//'):
                continue
            started = True
            if is_dead(line):
                continue
            out.append(line)
    return out


HEADER = '''/* GAME.TXT written for reCol: every message of the game in new words (MIT, like the rest of
 * reCol's code). The game reads it as its GAME.TXT when neither the custom folder nor the player's
 * Colonization has one (pack_open, src/platform/custom.c): game_text_file() makes the file.
 *
 * One string per line of the file, in the original's order (the program reads sections one after
 * another, and some by line number). "@KEY" starts a section; its directives (@width=, @options,
 * @default=, ...) and blank lines (text, then choices, then the end) are the original's. In a
 * line: a leading "^" stands alone, "^^" is centred; {...} is highlighted; ~X marks a choice's
 * key; %STRINGn, %NUMBERn, %HEXn, %COUNTRY and %YEAR are filled in; "_" is a space. Lines of
 * text are wrapped to the box, so a paragraph may break anywhere. Each line is no longer than
 * the original's (the game keeps lines and messages in fixed buffers): tests/game_text_test.py
 * checks this and the rest against a player's GAME.TXT, and tools/game_text.py dump writes the
 * text out as a GAME.TXT to start a custom one from. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game_text.h"

static const char *const game_text_lines[] = {
'''

FOOTER = '''    NULL
};

/* The text as a file: a comment, then the lines, each ending in CR LF like the original's. */
char *game_text_file(size_t *size)
{
    static const char comment[] = "; reCol's GAME.TXT (src/platform/game_text.c)\\r\\n\\r\\n";
    size_t n = sizeof comment - 1;
    for (int i = 0; game_text_lines[i]; i++)
        n += strlen(game_text_lines[i]) + 2;
    char *file = malloc(n + 1), *at = file;
    if (!file)
        return NULL;
    memcpy(at, comment, sizeof comment - 1);
    at += sizeof comment - 1;
    for (int i = 0; game_text_lines[i]; i++) {
        size_t length = strlen(game_text_lines[i]);
        memcpy(at, game_text_lines[i], length);
        at += length;
        *at++ = '\\r';
        *at++ = '\\n';
    }
    *at = 0;
    *size = n;
    return file;
}
'''


def to_c(paths, out=C_SOURCE):
    lines = raw_parts(paths)
    while lines and not lines[-1]:
        lines.pop()
    body = []
    for line in lines:
        if line.startswith('//'):
            body.append('    /* %s */' % line[2:].strip().replace('*/', '* /'))
        elif is_section(line) and body and body[-1] != '':
            body.append('')
            body.append('    %s,' % c_string(line))
        else:
            body.append('    %s,' % c_string(line))
    with open(out, 'w', encoding='latin-1', newline='\n') as f:
        f.write(HEADER + '\n'.join(body).replace('\n\n\n', '\n\n') + '\n' + FOOTER)
    print('%s: %d lines' % (out, sum(1 for l in lines if not l.startswith('//'))))


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    command = args[0]
    if command == 'dump':
        text = ";  reCol's GAME.TXT (src/platform/game_text.c)\r\n\r\n" + ''.join(l + '\r\n' for l in read_c())
        if len(args) > 1:
            open(args[1], 'w', encoding='latin-1', newline='').write(text)
        else:
            sys.stdout.write(text)
        return 0
    if command == 'to-c':
        to_c(args[1:])
        return 0
    if command in ('check', 'check-chunk'):
        if command == 'check':
            new_lines, ref = read_c(), original_path(args[1] if len(args) > 1 else None)
            only = None
        else:
            new_lines, ref = read_lines(args[1]), original_path(args[2] if len(args) > 2 else None)
        if not ref:
            print('no original GAME.TXT to compare with')
            return 0
        old_lines = read_lines(ref)
        new = sections([l for l in new_lines if not is_dead(l)])
        old = sections(old_lines)
        only = None if command == 'check' else [k for k, _ in new]
        problems = check_sections(new, old, only)
        keep = set(only) if only is not None else {k for k, _ in old}
        old_part = [l for k, b in old if k in keep for l in b]
        new_text = [l for k, b in new for l in ['@' + k] + b]
        runs, flagged = copy_report(new_text, old_lines)
        for p in problems:
            print(p)
        print('%d sections, %d problems' % (len(new), len(problems)))
        print('longest shared runs of words: %s' % ', '.join('%d "%s"' % r for r in runs[:8]))
        for n, t in flagged:
            print('SHARED RUN (%d words): %s' % (n, t))
        new_len = sum(len(l) for _, b in new for l in b)
        old_len = sum(len(l) for l in old_part)
        print('characters: %d (the original %d)' % (new_len, old_len))
        return 1 if problems or flagged else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
