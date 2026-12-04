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
A function that takes its first arguments in registers is marked with them, in order:

    NATIVE_FAR_REGISTERS(AX, DX, BX) FarPointer surface_pixel_address_native(int16_t x, int16_t y,
                                                                             uint16_t surface_at)
    NATIVE_FAR_POPPING(AX, DX, BX) uint16_t fill_rectangle_native(int16_t x, int16_t y, ...)

(_POPPING: it also removes its stack arguments itself, retf n, the entry LIFTED_FAR_POPPING; the
registers AX, BX, CX, DX (a uint8_t one: only its low byte, AL...), SI, DI; the other arguments
on the stack.)
A far pointer result left in ES:DI is marked after the kind, NATIVE_RESULT(ES, DI); a result
given on some paths only (the others return native_no_result(AX): AX as it was, and the check
compares no result), NATIVE_RESULT_SOMETIMES (the entry then says void for those calls); a function
checked only on some calls names the function giving the condition, int when(void), defined in its
file: NATIVE_FAR_CHECKED_WHEN(when) (the entry LIFTED_FAR_CHECKED_WHEN(NAME, when())); its
registers, if any, after it: NATIVE_FAR_CHECKED_WHEN(when, AX, DX, BX), and
NATIVE_FAR_CHECKED_WHEN_POPPING(when, AX, DX) for one that removes its stack arguments (the entry
LIFTED_FAR_CHECKED_WHEN_POPPING(NAME, n, when())).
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
(two words, the low first), FarPointer (offset, then segment), Surface (a surface record passed by
value: its four words, game.h); results void, int16_t, uint16_t, int8_t, uint8_t (a char: only AL
is compared), int32_t, uint32_t (DX:AX), FarPointer (DX:AX).

With --check nothing is written: the exit status is 1 when the files are not up to date."""
import os
import re
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
GAME = os.path.join(REPO, 'src', 'game')
HEADER = os.path.join(GAME, 'native.h')
ADAPTERS = os.path.join(GAME, 'native_adapters.c')
GENERATED = {'native.h', 'native_adapters.c'}

DEFINITION = re.compile(r'^NATIVE_(FAR|NEAR)(_UNCHECKED)?(?:_(REGISTERS|POPPING|CHECKED_WHEN_POPPING|CHECKED_WHEN)\(([\w ,]*)\))?'
                        r'(?:\s+NATIVE_RESULT\((\w+), (\w+)\))?(\s+NATIVE_RESULT_SOMETIMES)?\s+([\w ]+?)\s*\b(\w+)_native'
                        r'\s*\(([^)]*)\)\s*(?:/\*.*\*/)?\s*$', re.M)
WORDS = {'int16_t': 1, 'uint16_t': 1, 'int32_t': 2, 'uint32_t': 2, 'FarPointer': 2, 'Surface': 4}
REGISTERS = {'AX': 'AL', 'BX': 'BL', 'CX': 'CL', 'DX': 'DL', 'SI': None, 'DI': None}
RESULTS = {'void', 'int16_t', 'uint16_t', 'int8_t', 'uint8_t', 'int32_t', 'uint32_t', 'FarPointer'}


class Function:
    def __init__(self, kind, unchecked, registers_kind, registers, result_segment, result_offset, sometimes, result, name,
                 params, where):
        self.far = kind == 'FAR'
        self.unchecked = bool(unchecked)
        self.popping = registers_kind in ('POPPING', 'CHECKED_WHEN_POPPING')
        registers = [r.strip() for r in (registers or '').split(',') if r.strip()]
        # NATIVE_FAR_CHECKED_WHEN(when[, registers]): checked only on the calls where the function
        # `when` (int when(void), defined in the function's file) says so (LIFTED_FAR_CHECKED_WHEN,
        # _POPPING with NATIVE_FAR_CHECKED_WHEN_POPPING)
        self.checked_when = None
        if registers_kind in ('CHECKED_WHEN', 'CHECKED_WHEN_POPPING'):
            if not registers or not re.match(r'^\w+$', registers[0]) or registers[0] in REGISTERS or not self.far or \
                    self.unchecked:
                sys.exit('native_glue: %s: %s_native: NATIVE_FAR_CHECKED_WHEN(function[, registers]) only' % (where, name))
            self.checked_when = registers.pop(0)
        self.registers = registers
        # NATIVE_RESULT(ES, DI): a FarPointer result in those registers, not in DX:AX
        self.result_registers = (result_segment, result_offset) if result_segment else None
        self.result, self.name, self.where = result.strip(), name, where
        # NATIVE_RESULT_SOMETIMES: no result on the paths that return native_no_result(AX)
        self.sometimes = bool(sometimes)
        if self.sometimes and (self.result not in ('int16_t', 'uint16_t') or result_segment):
            sys.exit('native_glue: %s: %s_native: NATIVE_RESULT_SOMETIMES with a 16-bit result only' % (where, name))
        self.params = []
        params = params.strip()
        if params and params != 'void':
            for param in params.split(','):
                param = param.strip()
                m = re.match(r'^(?:const\s+)?(\w+)\s+(\w+)$', param)
                if not m or (m.group(1) not in WORDS and m.group(1) != 'uint8_t'):
                    sys.exit('native_glue: %s: %s_native: unsupported argument "%s"' % (where, name, param))
                self.params.append((m.group(1), m.group(2)))
        if self.result_registers and (self.result != 'FarPointer' or self.result_registers != ('ES', 'DI')):
            sys.exit('native_glue: %s: %s_native: NATIVE_RESULT(ES, DI) FarPointer only' % (where, name))
        if self.result not in RESULTS:
            sys.exit('native_glue: %s: %s_native: unsupported result "%s"' % (where, name, self.result))
        if registers_kind == 'REGISTERS' and not self.registers:
            sys.exit('native_glue: %s: %s_native: NATIVE_..._REGISTERS() names no register' % (where, name))
        if len(self.registers) > len(self.params):
            sys.exit('native_glue: %s: %s_native: more registers than arguments' % (where, name))
        for register, (type_, param) in zip(self.registers, self.params):
            if register not in REGISTERS or type_ not in ('int16_t', 'uint16_t', 'uint8_t') or \
                    (type_ == 'uint8_t' and REGISTERS[register] is None):
                sys.exit('native_glue: %s: %s_native: "%s %s" in %s not supported' % (where, name, type_, param, register))
        for type_, param in self.params[len(self.registers):]:
            if type_ not in WORDS:
                sys.exit('native_glue: %s: %s_native: unsupported stack argument "%s %s"' % (where, name, type_, param))

    def register_params(self):
        return list(zip(self.registers, self.params))

    def stack_params(self):
        return self.params[len(self.registers):]

    def stack_words(self):
        return sum(WORDS[type_] for type_, _ in self.stack_params())

    def macro(self):
        return 'LIFTED_%s%s%s%s' % ('FAR' if self.far else 'NEAR', '_UNCHECKED' if self.unchecked else '',
                                    '_CHECKED_WHEN' if self.checked_when else '', '_POPPING' if self.popping else '')

    def signature(self, name, registers=False):
        params = ['%s %s' % p for p in self.params]
        if registers:
            params = ['%s (%s)' % (p, r) for p, r in zip(params, self.registers)] + params[len(self.registers):]
        return '%s %s(%s)' % (self.result, name, ', '.join(params) or 'void')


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
            found.append(Function(*m.groups(), where='%s:%d' % (fn, line)))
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
    if type_ == 'Surface':
        return ['PUSH(%s.segment);' % name, 'PUSH(%s.offset);' % name, 'PUSH((uint16_t)%s.width);' % name, 'PUSH((uint16_t)%s.height);' % name]
    if WORDS[type_] == 2:
        return ['PUSH((uint16_t)((uint32_t)%s >> 16));' % name, 'PUSH((uint16_t)%s);' % name]
    return ['PUSH((uint16_t)%s);' % name]


def read(function, type_, word):
    arg = 'arg_far' if function.far else 'arg_near'
    if type_ == 'Surface':
        return 'surface_record(SS, (uint16_t)(SP + %d))' % ((4 if function.far else 2) + 2 * word)
    if type_ == 'FarPointer':
        return 'far_pointer(%s(%d), %s(%d))' % (arg, word + 1, arg, word)
    if WORDS[type_] == 2:
        return '(%s)((uint32_t)%s(%d) | (uint32_t)%s(%d) << 16)' % (type_, arg, word, arg, word + 1)
    return '(%s)%s(%d)' % (type_, arg, word)


def from_registers(result, result_registers=None):
    """The result as the entry leaves it."""
    if result_registers:
        return 'far_pointer(%s, %s)' % result_registers
    return {'int16_t': '(int16_t)AX', 'uint16_t': 'AX', 'int8_t': '(int8_t)AL', 'uint8_t': 'AL',
            'int32_t': '(int32_t)((uint32_t)DX << 16 | AX)', 'uint32_t': '((uint32_t)DX << 16 | AX)',
            'FarPointer': 'far_pointer(DX, AX)'}[result]


def to_registers(result, value, result_registers=None):
    """The statement that leaves the result where the entry leaves it (the stub's echo)."""
    if result_registers:
        return '%s = %s.segment; %s = %s.offset;' % (result_registers[0], value, result_registers[1], value)
    if result in ('int16_t', 'uint16_t'):
        return 'AX = (uint16_t)%s;' % value
    if result in ('int8_t', 'uint8_t'):
        return 'AX = (uint8_t)%s;' % value
    if result in ('int32_t', 'uint32_t'):
        return 'AX = (uint16_t)%s; DX = (uint16_t)((uint32_t)%s >> 16);' % (value, value)
    return 'AX = %s.offset; DX = %s.segment;' % (value, value)


def adapter_result(result, call, result_registers=None):
    if result_registers:
        return 'native_result_far_in(&%s, &%s, %s);' % (result_registers[0], result_registers[1], call)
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
           '#ifndef RECOL_NATIVE_H', '#define RECOL_NATIVE_H', '', '#include "game.h"', '#include "lift.h"', '']
    for f in functions:
        out.append('/* %s (%s) */' % (f.name, f.where.split(':')[0]))
        if f.checked_when:
            out.append('int %s(void);' % f.checked_when)
        out.append('%s;' % f.signature(f.name + '_native'))
        out.append('static inline %s' % f.signature('c_' + f.name))
        out.append('{')
        out.append('    uint16_t sp = SP;')
        for type_, name in reversed(f.stack_params()):
            for line in push(type_, name):
                out.append('    ' + line)
        out.append('    NATIVE_RETURN_ADDRESS_%s();' % ('FAR' if f.far else 'NEAR'))
        for register, (type_, name) in f.register_params():
            if type_ == 'uint8_t':
                out.append('    %s = %s;   /* (the low byte only, as the original\'s callers set it) */'
                           % (REGISTERS[register], name))
            else:
                out.append('    %s = (uint16_t)%s;' % (register, name))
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
            out.append('        result = %s;' % from_registers(f.result, f.result_registers))
            out.append('    } else {')
            out.append('        LIFT_POLL();')
            out.append('        result = %s_native(%s);' % (f.name, args))
            if f.sometimes:
                out.append('        native_result_omitted = 0;')
            out.append('        %s' % to_registers(f.result, 'result', f.result_registers))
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
        for register, (type_, _) in f.register_params():
            args.append('(%s)%s' % (type_, REGISTERS[register] if type_ == 'uint8_t' else register))
        for type_, _ in f.stack_params():
            args.append(read(f, type_, word))
            word += WORDS[type_]
        call = '%s_native(%s)' % (f.name, ', '.join(args))
        popped = ', %d' % (2 * f.stack_words()) if f.popping else ''
        when = ', %s()' % f.checked_when if f.checked_when else ''
        result_in = ' in %s:%s' % f.result_registers if f.result_registers else ''
        out.append('%s(%s%s%s) /* %s%s */' % (f.macro(), f.name, popped, when, f.signature(f.name + '_native', True),
                                              result_in))
        out.append('{')
        if f.sometimes:
            out.append('    %s result = %s;' % (f.result, call))
            out.append('    if (native_result_omitted) {   /* (no result on this path) */')
            out.append('        native_result_omitted = 0;')
            out.append('        native_result_void();')
            out.append('    } else')
            out.append('        ' + adapter_result(f.result, 'result'))
        else:
            out.append('    ' + adapter_result(f.result, call, f.result_registers))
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
