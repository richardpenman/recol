"""Generate the glue of the functions with native C signatures (docs/NATIVE_SIGNATURES.md).

    python tools/native_glue.py [--check]

A function of the program converted to a native signature is written in src/game as

    /* The tile's terrain byte. */
    NATIVE_FAR uint8_t map_terrain_native(int16_t x, int16_t y)
    {
        ...
    }

(NATIVE_FAR, NATIVE_NEAR, NATIVE_FAR_UNCHECKED or NATIVE_NEAR_UNCHECKED, the kind of entry it
had; the name is the function's name in re/names.txt with _native; the signature on one line).
From these definitions this writes:

  src/game/native.h          each function's prototype, and c_NAME: what C callers call. It
                             pushes the arguments and a zero return address on the emulated stack
                             as the original's call did, then calls NAME_native directly, or,
                             when RECOL_VERIFY or RECOL_ORIGINAL names the function, its entry
                             NAME (so the call is checked, or the original runs, as before); the
                             result is left in AX (DX:AX) too, as the entry leaves it.
  src/game/native_adapters.c each function's entry NAME (the LIFTED_ macro of its kind), for the
                             original's calls and the calls through pointers: it reads the
                             arguments from the emulated stack, calls NAME_native and puts the
                             result where the original does.

The types: arguments int16_t, uint16_t (a word; a near pointer is a uint16_t), int32_t, uint32_t
(two words, the low first), FarPointer (offset, then segment); results void, int16_t, uint16_t,
int8_t, uint8_t (a char: only AL is compared), int32_t, uint32_t (DX:AX), FarPointer (DX:AX).

With --check nothing is written: the exit status is 1 when the files are not up to date."""
import os
import re
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
GAME = os.path.join(REPO, 'src', 'game')
HEADER = os.path.join(GAME, 'native.h')
ADAPTERS = os.path.join(GAME, 'native_adapters.c')
GENERATED = {'native.h', 'native_adapters.c'}

DEFINITION = re.compile(r'^NATIVE_(FAR|NEAR)(_UNCHECKED)?\s+([\w ]+?)\s*\b(\w+)_native\s*\(([^)]*)\)\s*(?:/\*.*\*/)?\s*$',
                        re.M)
WORDS = {'int16_t': 1, 'uint16_t': 1, 'int32_t': 2, 'uint32_t': 2, 'FarPointer': 2}
RESULTS = {'void', 'int16_t', 'uint16_t', 'int8_t', 'uint8_t', 'int32_t', 'uint32_t', 'FarPointer'}


class Function:
    def __init__(self, kind, unchecked, result, name, params, where):
        self.far = kind == 'FAR'
        self.unchecked = bool(unchecked)
        self.result, self.name, self.where = result.strip(), name, where
        self.params = []
        params = params.strip()
        if params and params != 'void':
            for param in params.split(','):
                param = param.strip()
                m = re.match(r'^(?:const\s+)?(\w+)\s+(\w+)$', param)
                if not m or m.group(1) not in WORDS:
                    sys.exit('native_glue: %s: %s_native: unsupported argument "%s"' % (where, name, param))
                self.params.append((m.group(1), m.group(2)))
        if self.result not in RESULTS:
            sys.exit('native_glue: %s: %s_native: unsupported result "%s"' % (where, name, self.result))

    def macro(self):
        return 'LIFTED_%s%s' % ('FAR' if self.far else 'NEAR', '_UNCHECKED' if self.unchecked else '')

    def signature(self, name):
        params = ', '.join('%s %s' % p for p in self.params) or 'void'
        return '%s %s(%s)' % (self.result, name, params)


def definitions():
    found = []
    for fn in sorted(os.listdir(GAME)):
        if not fn.endswith('.c') or fn in GENERATED:
            continue
        text = open(os.path.join(GAME, fn), encoding='latin-1').read()
        for line in re.findall(r'^NATIVE_\w*\b.*$', text, re.M):
            if not DEFINITION.match(line):
                sys.exit('native_glue: %s: not understood (the signature on one line): %s' % (fn, line))
        for m in DEFINITION.finditer(text):
            line = text.count('\n', 0, m.start()) + 1
            found.append(Function(m.group(1), m.group(2), m.group(3), m.group(4), m.group(5), '%s:%d' % (fn, line)))
    names = [f.name for f in found]
    twice = sorted({n for n in names if names.count(n) > 1})
    if twice:
        sys.exit('native_glue: defined more than once: %s' % ', '.join(twice))
    return sorted(found, key=lambda f: f.name)


def push(type_, name):
    """The words of an argument, pushed last word first (the original's caller pushes the
    segment, then the offset; the high word, then the low)."""
    if type_ == 'FarPointer':
        return ['PUSH(%s.segment);' % name, 'PUSH(%s.offset);' % name]
    if WORDS[type_] == 2:
        return ['PUSH((uint16_t)((uint32_t)%s >> 16));' % name, 'PUSH((uint16_t)%s);' % name]
    return ['PUSH((uint16_t)%s);' % name]


def read(function, type_, word):
    arg = 'arg_far' if function.far else 'arg_near'
    if type_ == 'FarPointer':
        return 'far_pointer(%s(%d), %s(%d))' % (arg, word + 1, arg, word)
    if WORDS[type_] == 2:
        return '(%s)((uint32_t)%s(%d) | (uint32_t)%s(%d) << 16)' % (type_, arg, word, arg, word + 1)
    return '(%s)%s(%d)' % (type_, arg, word)


def from_registers(result):
    """The result as the entry leaves it."""
    return {'int16_t': '(int16_t)AX', 'uint16_t': 'AX', 'int8_t': '(int8_t)AL', 'uint8_t': 'AL',
            'int32_t': '(int32_t)((uint32_t)DX << 16 | AX)', 'uint32_t': '((uint32_t)DX << 16 | AX)',
            'FarPointer': 'far_pointer(DX, AX)'}[result]


def to_registers(result, value):
    """The statement that leaves the result where the entry leaves it (the stub's echo)."""
    if result in ('int16_t', 'uint16_t'):
        return 'AX = (uint16_t)%s;' % value
    if result in ('int8_t', 'uint8_t'):
        return 'AX = (uint8_t)%s;' % value
    if result in ('int32_t', 'uint32_t'):
        return 'AX = (uint16_t)%s; DX = (uint16_t)((uint32_t)%s >> 16);' % (value, value)
    return 'AX = %s.offset; DX = %s.segment;' % (value, value)


def adapter_result(result, call):
    return {'void': '%s;\n    native_result_void();' % call,
            'int16_t': 'native_result_word((uint16_t)%s);' % call, 'uint16_t': 'native_result_word(%s);' % call,
            'int8_t': 'native_result_byte((uint8_t)%s);' % call, 'uint8_t': 'native_result_byte(%s);' % call,
            'int32_t': 'native_result_long((uint32_t)%s);' % call, 'uint32_t': 'native_result_long(%s);' % call,
            'FarPointer': 'native_result_far(%s);' % call}[result]


def header(functions):
    out = ['/* Generated by tools/native_glue.py from the NATIVE_ definitions of src/game: do not edit.',
           ' * The functions with native C signatures (docs/NATIVE_SIGNATURES.md): NAME_native, the C, and',
           ' * c_NAME, what C callers call (the call as the original made it, on the emulated stack, and',
           ' * through the entry NAME when RECOL_VERIFY or RECOL_ORIGINAL names it). */',
           '#ifndef RECOL_NATIVE_H', '#define RECOL_NATIVE_H', '', '#include "lift.h"', '']
    for f in functions:
        out.append('/* %s (%s) */' % (f.name, f.where.split(':')[0]))
        out.append('%s;' % f.signature(f.name + '_native'))
        out.append('static inline %s' % f.signature('c_' + f.name))
        out.append('{')
        out.append('    uint16_t sp = SP;')
        for type_, name in reversed(f.params):
            for line in push(type_, name):
                out.append('    ' + line)
        out.append('    NATIVE_RETURN_ADDRESS_%s();' % ('FAR' if f.far else 'NEAR'))
        out.append('    static int routed = -1;')
        routed = 'NATIVE_ROUTED%s(&routed, %s)' % ('_UNCHECKED' if f.unchecked else '', f.name)
        args = ', '.join(name for _, name in f.params)
        if f.result == 'void':
            out.append('    if (%s)' % routed)
            out.append('        %s();' % f.name)
            out.append('    else {')
            out.append('        LIFT_POLL();')
            out.append('        %s_native(%s);' % (f.name, args))
            out.append('    }')
            out.append('    SP = sp;')
        else:
            out.append('    %s result;' % f.result)
            out.append('    if (%s) {' % routed)
            out.append('        %s();' % f.name)
            out.append('        result = %s;' % from_registers(f.result))
            out.append('    } else {')
            out.append('        LIFT_POLL();')
            out.append('        result = %s_native(%s);' % (f.name, args))
            out.append('        %s' % to_registers(f.result, 'result'))
            out.append('    }')
            out.append('    SP = sp;')
            out.append('    return result;')
        out.append('}')
        out.append('')
    out.append('#endif')
    return '\n'.join(out) + '\n'


def adapters(functions):
    out = ['/* Generated by tools/native_glue.py from the NATIVE_ definitions of src/game: do not edit.',
           ' * The entries of the functions with native C signatures (docs/NATIVE_SIGNATURES.md), for the',
           ' * original\'s calls and the calls through pointers: the arguments read from the emulated stack,',
           ' * the result put where the original puts it. */',
           '#include "native.h"', '']
    for f in functions:
        word = 0
        args = []
        for type_, _ in f.params:
            args.append(read(f, type_, word))
            word += WORDS[type_]
        call = '%s_native(%s)' % (f.name, ', '.join(args))
        out.append('%s(%s) /* %s */' % (f.macro(), f.name, f.signature(f.name + '_native')))
        out.append('{')
        out.append('    ' + adapter_result(f.result, call))
        out.append('}')
        out.append('')
    return '\n'.join(out)


def main():
    functions = definitions()
    files = {HEADER: header(functions), ADAPTERS: adapters(functions)}
    if '--check' in sys.argv[1:]:
        stale = [p for p, text in files.items() if not os.path.exists(p) or open(p).read() != text]
        for p in stale:
            print('native_glue: %s is not up to date (python tools/native_glue.py)' % os.path.relpath(p, REPO))
        return 1 if stale else 0
    for path, text in files.items():
        if not os.path.exists(path) or open(path).read() != text:
            open(path, 'w').write(text)
        else:
            os.utime(path)   # (up to date: newer than the sources, for make)
    return 0


if __name__ == '__main__':
    sys.exit(main())
