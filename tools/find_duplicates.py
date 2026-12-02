"""Functions of src/game written more than once: the same code under several names, or the same
static helper copied into several files.

    python tools/find_duplicates.py [--text] [--all] [--min-tokens N] [DIR]

Each function definition of the .c and .h files in DIR (default src/game) is reduced to its
signature and its body's tokens, without comments or spacing, its parameters renamed by
position and its own name (a recursive call) replaced. The names the body uses are resolved as
the compiler sees them from that file (the file and the headers it includes, src/game's own):

  - a static function is replaced by its own reduction (so two bodies that call two copies of
    one helper, under different names, are the same; a forwarding helper, `return f(a, b);`
    with f's signature, is f);
  - a macro or an enumeration constant of a file other than game.h, lift.h or helpers.h by its
    definition (the sound drivers' CURRENT_CHANNEL, the same text at a different address in
    each, is not the same code);
  - a static variable by its file (each file has its own).

With --text only the text is compared (the names are not resolved; the signature is not part of
it). Bodies under --min-tokens tokens (default 8: `{ return 0; }` and the like) are left out.
It prints the groups of definitions with the same code under different names, the static
helpers defined in more than one file, and the counts; --all lists where each copy is. The exit
status is 1 when there is any such group, so it can be a check."""
import argparse
import collections
import hashlib
import os
import re
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
TOKEN = re.compile(r'''
    (?P<comment>/\*.*?\*/|//[^\n]*)
  | (?P<pre>^[ \t]*\#(?:\\\n|[^\n])*)
  | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
  | (?P<ident>[A-Za-z_]\w*)
  | (?P<number>\.?\d(?:[\w.]|[eEpP][+-])*)
  | (?P<punct>->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|\.\.\.|\S)
''', re.S | re.M | re.X)
KEYWORDS = set('if while for switch return sizeof do else case default break continue goto struct union enum '
               'static inline const volatile extern typedef register unsigned signed void int char short long '
               'float double'.split())
# The headers whose names mean the same everywhere.
COMMON = ('game.h', 'lift.h', 'helpers.h')


class Function:
    def __init__(self, name, file, line, static, lifted, params, sig, body):
        self.name, self.file, self.line = name, file, line
        self.static, self.lifted, self.params, self.sig, self.body = static, lifted, params, sig, body


class File:
    """A file's top-level definitions: functions, macros, enumeration constants, variables."""

    def __init__(self, path):
        self.name = os.path.basename(path)
        self.text = open(path, encoding='latin-1').read()
        self.toks = [(m.lastgroup, m.group(m.lastgroup), m.start()) for m in TOKEN.finditer(self.text)
                     if m.lastgroup != 'comment']
        self.functions, self.macros, self.enums, self.vars, self.globals = [], {}, {}, set(), set()
        self.includes = []
        self.parse()

    def parse(self):
        toks, depth, start, i = self.toks, 0, 0, 0
        while i < len(toks):
            kind, tok, _ = toks[i]
            if kind == 'pre':
                if depth == 0:
                    m = re.match(r'\s*#\s*define\s+(\w+)(.*)', tok, re.S)
                    if m:
                        self.macros[m.group(1)] = re.sub(r'\s+', ' ', m.group(2)).strip()
                    m = re.match(r'\s*#\s*include\s+"(?:game/)?([^"/]+)"', tok)
                    if m:
                        self.includes.append(m.group(1))
                    start = i + 1
            elif depth == 0 and tok == ';':
                self.declaration(toks[start:i])
                start = i + 1
            elif tok == '{':
                if depth == 0 and i > 0 and toks[i - 1][1] == ')':
                    j, d = i, 0
                    while j < len(toks):
                        if toks[j][0] != 'pre':
                            d += {'{': 1, '}': -1}.get(toks[j][1], 0)
                            if d == 0:
                                break
                        j += 1
                    self.function(toks[start:i], toks[i:j + 1])
                    i = start = j + 1
                    continue
                depth += 1
            elif tok == '}':
                depth -= 1
            i += 1

    def declaration(self, st):
        texts = [t for _, t, _ in st]
        if not texts or texts[0] == 'typedef':
            return
        if 'enum' in texts and '{' in texts:
            a, b = texts.index('{'), len(texts) - 1 - texts[::-1].index('}')
            key = hashlib.sha1(' '.join(texts[a:b + 1]).encode()).hexdigest()[:10]
            expect, depth = True, 0
            for kind, t, _ in st[a + 1:b]:
                depth += {'(': 1, '[': 1, ')': -1, ']': -1}.get(t, 0)
                if expect and kind == 'ident':
                    self.enums[t], expect = key, False
                elif t == ',' and depth == 0:
                    expect = True
            return
        if '(' in texts and '=' not in texts[:texts.index('(')]:
            p = texts.index('(')
            if p and st[p - 1][0] == 'ident' and texts[0] not in ('struct', 'union') and 'static' not in texts:
                self.globals.add(texts[p - 1])
            return
        depth = 0
        for k, (kind, t, _) in enumerate(st):
            depth += {'(': 1, '{': 1, '[': 1, ')': -1, '}': -1, ']': -1}.get(t, 0)
            if depth == 0 and kind == 'ident' and t not in KEYWORDS and \
                    (k + 1 == len(st) or texts[k + 1] in ('=', '[', ',')):
                (self.vars if 'static' in texts else self.globals).add(t)

    def function(self, header, body):
        texts = [t for _, t, _ in header]
        line = self.text.count('\n', 0, body[0][2]) + 1
        if texts and texts[0].startswith('LIFTED_'):
            self.functions.append(Function(texts[2], self.name, line, False, True, [], texts[0], body))
            return
        if '=' in texts or '(' not in texts:
            return
        p = texts.index('(')
        names = [t for k, t, _ in header[:p] if k == 'ident']
        if not names or names[-1] in KEYWORDS:
            return
        params, types, cur, depth = [], [], [], 0
        for kind, t, pos in header[p + 1:-1] + [('punct', ',', 0)]:
            depth += {'(': 1, '[': 1, ')': -1, ']': -1}.get(t, 0)
            if t == ',' and depth == 0:
                idents = [x for k, x, _ in cur if k == 'ident']
                if cur and [x for _, x, _ in cur] != ['void']:
                    if len(idents) > 1 and idents[-1] not in KEYWORDS:
                        params.append(idents[-1])
                        types.append(' '.join(x for _, x, _ in cur if x != idents[-1]))
                    else:
                        types.append(' '.join(x for _, x, _ in cur))
                cur = []
            else:
                cur.append((kind, t, pos))
        ret = [t for t in texts[:p - 1] if t not in ('static', 'inline', 'extern')]
        self.functions.append(Function(names[-1], self.name, line, 'static' in texts, False, params,
                                       ' '.join(ret) + '(' + ','.join(types) + ')', body))


class Code:
    def __init__(self, directory, text_only):
        self.files = {}
        for fn in sorted(os.listdir(directory)):
            if fn.endswith(('.c', '.h')):
                self.files[fn] = File(os.path.join(directory, fn))
        self.text_only = text_only
        self.statics = {}
        for f in self.files.values():
            for d in f.functions:
                if not d.lifted:
                    self.statics.setdefault((f.name, d.name), d)
        self.contexts, self.ids = {}, {}

    def context(self, name):
        """The files whose names `name` sees: itself, then what it includes."""
        if name not in self.contexts:
            seen, order = set(), []

            def walk(f):
                if f not in seen and f in self.files:
                    seen.add(f)
                    for inc in self.files[f].includes:
                        walk(inc)
                    order.append(f)
            walk(name)
            self.contexts[name] = order[::-1]
        return self.contexts[name]

    def resolve(self, file, name):
        for f in self.context(file):
            F = self.files[f]
            d = self.statics.get((f, name))
            if d is not None:
                return d
            if name in F.macros:
                return None if f in COMMON else 'macro{%s=%s}' % (name, F.macros[name])
            if name in F.enums:
                return None if f in COMMON else 'enum{%s=%s}' % (name, F.enums[name])
            if name in F.vars:
                return 'var{%s:%s}' % (f, name)
            if name in F.globals:
                return None
        return None

    def forwarded(self, d):
        """The function d only calls with its arguments, if it has d's signature."""
        texts = [t for _, t, _ in d.body]
        args = []
        for i, p in enumerate(d.params):
            args += ([','] if i else []) + [p]
        for k in (2, 1):
            if texts[:k] == ['{', 'return'][:k] and texts[k + 1:] == ['('] + args + [')', ';', '}']:
                target = self.resolve(d.file, texts[k])
                if isinstance(target, Function) and target is not d and target.sig == d.sig:
                    return target
        return None

    def reduced(self, d, stack=()):
        """A hash of the function's code (as resolved from its file)."""
        if id(d) in self.ids:
            return self.ids[id(d)]
        if id(d) in stack:
            return 'recursion'
        rename = {p: 'P%d' % n for n, p in enumerate(d.params)}
        rename[d.name] = 'SELF'
        out, previous = [], None
        for kind, t, _ in d.body:
            if kind == 'ident' and previous not in ('.', '->'):
                if t in rename:
                    t = rename[t]
                elif not self.text_only:
                    r = self.resolve(d.file, t)
                    if isinstance(r, Function):
                        t = 'SELF' if r is d else 'F{%s}' % self.reduced(r, stack + (id(d),))
                    elif r:
                        t = r
            out.append(t)
            previous = t
        target = None if self.text_only else self.forwarded(d)
        if target is not None:
            h = self.reduced(target, stack + (id(d),))
        else:
            code = ' '.join(out) if self.text_only else d.sig + '|' + ' '.join(out)
            h = hashlib.sha1(code.encode()).hexdigest()
        self.ids[id(d)] = h
        return h


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('dir', nargs='?', default=os.path.join(REPO, 'src', 'game'))
    parser.add_argument('--text', action='store_true', help='compare the text only (no names resolved)')
    parser.add_argument('--all', action='store_true', help='list where each copy is')
    parser.add_argument('--min-tokens', type=int, default=8)
    args = parser.parse_args()

    code = Code(args.dir, args.text)
    defs = [d for f in code.files.values() for d in f.functions]
    by_code = collections.defaultdict(list)
    for d in defs:
        if len(d.body) >= args.min_tokens:
            by_code[code.reduced(d)].append(d)

    where = lambda ds: ', '.join('%s:%d' % (d.file, d.line) for d in ds)
    renamed, copied = [], []
    for group in by_code.values():
        names = collections.OrderedDict()
        for d in group:
            names.setdefault(d.name, []).append(d)
        if len(names) > 1:
            renamed.append(names)
        for name, copies in names.items():
            if len(copies) > 1:
                copied.append((name, copies))

    print('# The same code under different names (%d groups)' % len(renamed))
    for names in sorted(renamed, key=lambda n: sorted(n)[0]):
        print('  ' + ', '.join('%s (%s%s)' % (name, where(ds), ', LIFTED' if any(d.lifted for d in ds) else '')
                               for name, ds in sorted(names.items())))
    count = sum(len(c) for _, c in copied)
    print('# Helpers defined more than once (%d helpers, %d definitions)' % (len(copied), count))
    for name, copies in sorted(copied, key=lambda c: (-len(c[1]), c[0])):
        print('  %s x%d%s' % (name, len(copies), ': ' + where(copies) if args.all else ''))
    print('# %d definitions read; %d groups with several names (%d definitions); %d helpers in %d copies'
          % (len(defs), len(renamed), sum(len(ds) for n in renamed for ds in n.values()), len(copied), count))
    return 1 if renamed or copied else 0


if __name__ == '__main__':
    sys.exit(main())
