"""Rewrite the C callers of functions converted to native signatures (docs/NATIVE_SIGNATURES.md):
each call through the emulated machine becomes a direct call of c_NAME.

    python tools/native_callers.py [--dry-run] [NAME ...]

For each function with a NATIVE_ definition (all of them, or the NAMEs given), the calls in
src/game

    CALLF(NAME, a, b)    CALLF0(NAME)    call_far_function(NAME, 2, a, b)
    call_near_function(NAME, 2, a, b)

become c_NAME(a, b) (a far pointer argument, pushed as offset and segment, becomes
far_pointer(segment, offset); a 32-bit one, low and high, one value). A U16() or (uint16_t)
around an argument that is a name or a call is dropped: the parameter is 16 bits.

The calls through the machine gave the result as AX, a uint16_t. c_NAME gives the function's own
type, so where that could change what the caller computes (a signed result that the caller uses
neither cast nor as a truth value, nor masks, nor stores in a 16-bit variable, nor passes on as an
argument, nor compares with a constant of 0 or more) the call is left as U16(c_NAME(...)), to
look at by hand. The other references to NAME (a call with the arguments pushed by hand, the
function's address) are listed, not changed."""
import os
import re
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import native_glue  # noqa: E402

GAME = os.path.join(REPO, 'src', 'game')
CALL = re.compile(r'\b(CALLF0|CALLF|CF0|CF|call_far_function_popping|call_near_function_popping|call_far_function|'
                  r'call_near_function)\s*\(\s*(\w+)\s*([,)])')
SURFACE_MACRO = re.compile(r'^(?:RUN_)?SURFACE_(?:ARGS|WORDS)\((.*)\)$', re.S)
# the emulated registers the c_ call sets or changes (an argument that reads one is not moved)
MACHINE_REGISTER = re.compile(r'\b(?:[ABCD][XLH]|SI|DI|SP|cpu\.\w+)\b')
# a call whose evaluation may change the machine (an argument with one is not moved)
MACHINE_CALL = re.compile(r'\b(?:c_\w+|CALLF0?|CF0?|call_\w+|cpu_\w+|PUSH|POP)\s*\(')
SIGNED = {'int16_t', 'int8_t', 'int32_t'}


def split_args(text, start):
    """The top-level arguments of the call whose '(' is at text[start - 1]; and the index after
    its ')'."""
    depth, args, current, i = 0, [], [], start
    while i < len(text):
        c = text[i]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            if depth == 0:
                args.append(''.join(current).strip())
                return [a for a in args if a != ''] if args != [''] else [], i + 1
            depth -= 1
        elif c == ',' and depth == 0:
            args.append(''.join(current).strip())
            current = []
            i += 1
            continue
        elif c == '"':
            j = i + 1
            while text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            current.append(text[i:j + 1])
            i = j + 1
            continue
        current.append(c)
        i += 1
    raise ValueError('unbalanced call')


def balanced(expr):
    depth = 0
    for c in expr:
        depth += c == '('
        depth -= c == ')'
        if depth < 0:
            return False
    return depth == 0


def simplify(arg):
    """Drop a 16-bit cast around a name, a member or a call (the parameter is 16 bits)."""
    m = re.match(r'^U16\((.*)\)$', arg, re.S)
    if m and balanced(m.group(1)):
        return m.group(1).strip()
    m = re.match(r'^\(uint16_t\)\s*(.*)$', arg, re.S)
    if m and re.match(r'^[\w.]+(\[[^\]]*\])?$|^\w+\(.*\)$', m.group(1), re.S) and balanced(m.group(1)):
        return m.group(1).strip()
    return arg


def long_value(low, high):
    """The 32-bit value pushed as two words: X when they are X's (its low word and its high word
    or sign), else the two put together."""
    x = simplify(low)
    m = re.match(r'^\(uint16_t\)\s*(.*)$', x, re.S)
    if m and balanced(m.group(1)):
        x = m.group(1).strip()
    bare = x if re.match(r'^[\w.]+(\([^()]*\))?$', x) else '(%s)' % x
    if high.replace(' ', '') in [h.replace(' ', '') for h in (
            'U16((int32_t)%s >> 16)' % bare, 'U16((uint32_t)%s >> 16)' % bare,
            '(uint16_t)((uint32_t)%s >> 16)' % bare, '(uint16_t)((int32_t)%s >> 16)' % bare,
            '%s < 0 ? 0xffff : 0' % bare)]:
        return x
    if high.strip() == '0':
        return 'U16(%s)' % x
    return '((uint32_t)(uint16_t)(%s) << 16 | (uint16_t)(%s))' % (high, low)


def expand(args):
    """SURFACE_ARGS(record) / SURFACE_WORDS(record), the four words of a surface record of the data
    segment, as four pushed words (the first one standing for the whole record)."""
    out = []
    for arg in args:
        m = SURFACE_MACRO.match(arg)
        if m and balanced(m.group(1)):
            out += ['@surface_record(DS, %s)' % m.group(1).strip(), '@', '@', '@']
        else:
            out.append(arg)
    return out


def far_pointer_value(segment, offset):
    """The far pointer pushed as its segment and offset: the variable itself when they are its
    fields, data_far_pointer when they are a far pointer of the data segment."""
    m = re.match(r'^(\w+)\.segment$', segment)
    if m and offset == m.group(1) + '.offset':
        return m.group(1)
    m = re.match(r'^data_word\(\(uint16_t\)\((.*) \+ 2\)\)$|^data_word\((.*) \+ 2\)$', segment)
    if m and offset == 'data_word(%s)' % (m.group(1) or m.group(2)):
        return 'data_far_pointer(%s)' % (m.group(1) or m.group(2))
    return 'far_pointer(%s, %s)' % (segment, offset)


def surface_value(words):
    """A surface record pushed as its four words (height, width, pixels' offset and segment)."""
    given, words = words, [w.replace(' ', '') for w in words]
    m = re.match(r'^surface_word\((.*),0\)$', words[0])
    if m and words[1:] == ['surface_word(%s,%d)' % (m.group(1), k) for k in (1, 2, 3)]:
        return 'surface_record(DS, %s)' % m.group(1)
    for reader, segment in (('data_word', 'DS'), ('RW(SS,', 'SS'), ('RW(DS,', 'DS')):
        opening = reader if reader.endswith(',') else reader + '('
        if words[0].startswith(opening) and words[0].endswith(')'):
            record = words[0][len(opening):-1]
            bare = record if re.match(r'^\w+$', record) else '(%s)' % record
            if all(words[k] in ('%s(uint16_t)(%s+%d))' % (opening, bare, 2 * k), '%s%s+%d)' % (opening, record, 2 * k))
                   for k in (1, 2, 3)):
                return 'surface_record(%s, %s)' % (segment, record)
    return 'surface_words(%s)' % ', '.join(simplify(w) for w in given)


def combine(function, args, params=None):
    """The pushed words as the C arguments; None when they do not fit the signature."""
    out, i = [], 0
    for type_, _ in (function.params if params is None else params):
        words = native_glue.WORDS[type_]
        if i + words > len(args):
            return None
        if type_ == 'Surface':
            if args[i].startswith('@'):
                if args[i + 1:i + 4] != ['@', '@', '@']:
                    return None
                out.append(args[i][1:])
            elif any(a.startswith('@') for a in args[i:i + 4]):
                return None
            else:
                out.append(surface_value(args[i:i + 4]))
        elif any(a.startswith('@') for a in args[i:i + words]):
            return None
        elif type_ == 'FarPointer':
            out.append(far_pointer_value(args[i + 1], args[i]))
        elif words == 2:
            out.append(long_value(args[i], args[i + 1]))
        else:
            out.append(simplify(args[i]))
        i += words
    return out if i == len(args) else None


def callee(before):
    """The name of the call whose argument list is open at the end of `before`."""
    depth = 0
    for i in range(len(before) - 1, -1, -1):
        c = before[i]
        if c == ')':
            depth += 1
        elif c == '(':
            if depth == 0:
                m = re.search(r'(\w+)\s*$', before[:i])
                return m.group(1) if m else ''
            depth -= 1
        elif c == ';' or c == '{' or c == '}':
            return ''
    return ''


def safe_context(text, start, end):
    """Whether the uint16_t that the call gave and the function's signed result are the same to
    the expression around it."""
    before = text[:start].rstrip()
    after = text[end:].lstrip()
    # a statement (the result not used)
    if re.search(r'(?:^|[;{}:]|\belse)$', before) and after.startswith(';'):
        return True
    # a cast, a 16-bit wrapper, a truth value
    if re.search(r'(\((?:int16_t|uint16_t|int8_t|uint8_t)\)|\bU16\(|\bS16\(|!)$', before):
        return True
    # an argument of a call (16-bit parameters), a 16-bit variable, AX
    if re.search(r'[(,]$', before) and re.match(r'^[,)]', after) and \
            re.match(r'^(?:c_\w+|SET|CALLF0?|call_(?:far|near)_function(?:_popping)?|set_\w+|U16|S16)$', callee(before)):
        return True
    if re.search(r'\b(?:u?int16_t\s+\w+|AX|[A-Z]{2})\s*=$', before) and re.match(r'^[;,]', after):
        return True
    # a mask, a comparison with a constant of 0 or more, a truth value
    if re.match(r'^&\s*(?:0x[0-9a-fA-F]{1,4}\b|[A-Z_][A-Z0-9_]*\b|\d+\b|\()', after) and not re.search(r'[&|]$', before):
        return True
    m = re.match(r'^(?:==|!=)\s*(0x[0-9a-fA-F]{1,4}|\d+|[A-Z][A-Z0-9_]*)\b', after)
    if m and (not m.group(1)[0].isdigit() or int(m.group(1), 0) < 0x8000):
        return True
    if re.search(r'(?:\bif \(|\bwhile \(|&&|\|\||\?)$', before) and re.match(r'^(?:\)|&&|\|\||\?)', after):
        return True
    if re.search(r'(?:&&|\|\|)$', before) and re.match(r'^(?:\)|&&|\|\||;)', after):
        return True
    return False


ASSIGNMENT = re.compile(r'^\s*((?:\b[A-D]X\s*=\s*)+)(.*)$', re.S)


def register_values(text, start, function, report, path, line):
    """The values the statements just before the call's statement (at `start`) put in the
    function's registers: ({register: value}, the index where those statements begin), or None."""
    wanted = set(function.registers)
    values, begin = {}, start
    while set(values) != wanted:
        j = begin
        while j > 0 and text[j - 1].isspace():
            j -= 1
        if j == 0 or text[j - 1] != ';':
            break
        k = max(text.rfind(c, 0, j - 1) for c in ';{}')
        lead = re.match(r'(?:\s|/\*.*?\*/|//[^\n]*\n)*', text[k + 1:j - 1], re.S).group(0)
        m = ASSIGNMENT.match(text[k + 1 + len(lead):j - 1])
        if not m:
            break
        targets = re.findall(r'[A-D]X', m.group(1))
        value = m.group(2).strip()
        if any(t not in wanted or t in values for t in targets) or re.search(r'(?<![=!<>])=(?!=)', value) or \
                MACHINE_REGISTER.search(value) or MACHINE_CALL.search(value):
            break
        for t in targets:
            values[t] = value
        begin = k + 1 + len(lead)
    if set(values) != wanted:
        report.append('%s:%d: %s: the registers %s not set just before the call, left' %
                      (path, line, function.name, ', '.join(sorted(wanted - set(values)))))
        return None
    return values, begin


def rewrite(text, functions, report, path):
    out, last = [], 0
    for m in CALL.finditer(text):
        kind, name = m.group(1), m.group(2)
        function = functions.get(name)
        if function is None or m.start() < last:
            continue
        line = text.count('\n', 0, m.start()) + 1
        popping = kind.endswith('_popping')
        if popping != function.popping:
            report.append('%s:%d: %s: %s of a function that %s its arguments, left' %
                          (path, line, name, kind, 'pops' if function.popping else 'does not pop'))
            continue
        if kind in ('CALLF0', 'CF0'):
            args, end = [], m.end() if m.group(3) == ')' else None
            if end is None:
                continue
        elif m.group(3) == ')':
            continue
        else:
            args, end = split_args(text, m.end())
            if kind.startswith('call_'):
                args = args[:1] + expand(args[1:])
                if not args or args[0] != str(len(args) - 1):
                    report.append('%s: %s: count %s for %d arguments, left' % (path, name, args[:1], len(args) - 1))
                    continue
                args = args[1:]
        if kind.startswith('call_near_function') == function.far:
            report.append('%s: %s: %s of a %s function, left' % (path, name, kind, 'far' if function.far else 'near'))
            continue
        if not kind.startswith('call_'):
            args = expand(args)
        c_args = combine(function, args, function.stack_params())
        if c_args is None:
            report.append('%s:%d: %s: %d words do not fit %s, left' % (path, line, name, len(args), function.signature(name)))
            continue
        call = 'c_%s(%s)' % (name, ', '.join(c_args))
        if function.registers:
            if any(MACHINE_REGISTER.search(x) or MACHINE_CALL.search(x) for x in c_args):
                report.append('%s:%d: %s: an argument reads or changes the machine, left' % (path, line, name))
                continue
            statement = max(text.rfind(c, 0, m.start()) for c in ';{}') + 1
            prefix = text[statement:m.start()].strip()
            # (an assignment or return, with a 16-bit cast or not, or a for loop's first clause)
            if not re.match(r'^(?:for\s*\(\s*)?(?:[\w\s*.\[\]]+=\s*)?(?:return\b\s*)?(?:\((?:u?int(?:8|16)_t)\)\s*)?$',
                            prefix):
                report.append('%s:%d: %s: the call is not a statement of its own, left' % (path, line, name))
                continue
            found = register_values(text, statement, function, report, path, line)
            if found is None:
                continue
            values, begin = found
            if begin < last:
                continue
            call = 'c_%s(%s)' % (name, ', '.join([simplify(values[r]) for r in function.registers] + c_args))
            if function.result in SIGNED and not safe_context(text, m.start(), end):
                call = 'U16(%s)' % call
                report.append('%s:%d: %s: wrapped in U16(), to look at' % (path, line, name))
            out.append(text[last:begin])
            out.append(prefix + (' ' if prefix else '') + call)
            last = end
            continue
        if function.result in SIGNED and not safe_context(text, m.start(), end):
            call = 'U16(%s)' % call
            report.append('%s:%d: %s: wrapped in U16(), to look at' % (path, line, name))
        out.append(text[last:m.start()])
        out.append(call)
        last = end
    out.append(text[last:])
    return ''.join(out)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    dry = '--dry-run' in sys.argv
    functions = {f.name: f for f in native_glue.definitions() if not args or f.name in args}
    report = []
    for fn in sorted(os.listdir(GAME)):
        if not fn.endswith(('.c', '.h')) or fn in native_glue.GENERATED:
            continue
        path = os.path.join(GAME, fn)
        text = open(path, encoding='latin-1').read()
        new = rewrite(text, functions, report, fn)
        # (repeated: a call inside another's arguments)
        while True:
            again = rewrite(new, functions, report, fn)
            if again == new:
                break
            new = again
        if new != text and not dry:
            open(path, 'w', encoding='latin-1').write(new)
        if new != text:
            print('%s: %d calls' % (fn, len(CALL.findall(text)) - len(CALL.findall(new))))
        code = native_glue_strip(new)
        for name in functions:
            for line_number, line in enumerate(code.split('\n'), 1):
                if re.search(r'\b%s\b' % name, line) and not re.search(r'\bc_%s\b|^NATIVE_|^LIFTED_' % name, line):
                    report.append('%s:%d: other reference to %s: %s' % (fn, line_number, name, line.strip()))
    for line in dict.fromkeys(report):
        print(line)


def native_glue_strip(text):
    return re.sub(r'/\*.*?\*/|//[^\n]*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)


if __name__ == '__main__':
    main()
