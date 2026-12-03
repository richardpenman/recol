"""How far src/game is from native C signatures (docs/NATIVE_SIGNATURES.md).

    python tools/native_progress.py [--files] [--order] [--base REV] [--all]

Counts, in the hand-written C of src/game (the .c and .h files; comments and strings left out;
the generated glue src/game/native.h and native_adapters.c left out), what still uses the
original's calling convention:

  registers  the emulated registers (AX ... SS, AL ... DH, cpu.x) and the helpers that set a
             result in them (return_long, return_byte, result_word, ...);
  stack      the emulated stack: arguments (arg_far, arg_far_pointer, frame_arg, ...), the
             original's frames and locals (frame_enter, local_word, ...), PUSH, POP, RET_FAR...;
  calls      the calls through the emulated machine: CALLF, CALLF0, call_far_function[_popping],
             call_near_function[_popping], cpu_call_far / cpu_call_near, RUN_ORIGINAL, and a
             plain NAME() of a function of re/names.txt (an entry: void (void), its arguments
             pushed by hand);
  functions  the functions of the program (re/names.txt) whose C still takes its arguments from
             the emulated machine (a LIFTED_* entry written by hand), and those converted (a
             NATIVE_FAR / NATIVE_NEAR definition: the entry is generated, native_adapters.c).

It prints the totals now, the same counts at REV (default: the commit before the first
conversion, BASE below) and the percentage removed since; with --files, each file's counts (the
worst first; --all lists every file, else the 40 worst).

With --order, the files in the order to convert them (docs/NATIVE_SIGNATURES.md): by the call
graph, leaves first. A file's callees are the functions of re/names.txt its code names (calls,
pointers) that other files define; the files whose callees are all native come first, then those
with the fewest callees still to convert; among equals, the most called first (the more calls
through the machine their conversion removes)."""
import argparse
import os
import re
import subprocess
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BASE = '1016b74'          # main before the first slice of native signatures
GAME = 'src/game'
GENERATED = {'native.h', 'native_adapters.c'}

COMMENT_OR_STRING = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
REGISTERS = re.compile(r'\b(?:[ABCD][XLH]|SI|DI|BP|SP|DS|ES|SS|CS)\b|\bcpu\.\w+|\b(?:return_long|return_byte|'
                       r'return_far|return_nothing|return_carry|result_word\w*|result_none|result_long|'
                       r'result_byte|far_pointer_result)\b')
STACK = re.compile(r'\b(?:arg_far|arg_near|set_arg_far|arg_far_pointer|arg_long|arg_far_at|set_arg_far_at|'
                   r'frame_arg|frame_int|set_frame_arg|frame_enter|frame_enter_saving|frame_leave|'
                   r'local_address|local_byte|local_int|local_word|local_long|set_local_word|'
                   r'set_local_byte|local_word_add|stack_reserve|PUSH|POP|RET_FAR|RET_NEAR|RET_IRET)\b')
CALLS = re.compile(r'\b(?:CALLF0?|call_far_function(?:_popping)?|call_near_function(?:_popping)?|'
                   r'cpu_call_far|cpu_call_near|RUN_ORIGINAL)\b')
LIFTED = re.compile(r'^LIFTED_\w+\((\w+)', re.M)
NATIVE = re.compile(r'^NATIVE_(?:FAR|NEAR)\w*(?:\([\w ,]*\))?(?:\s+NATIVE_RESULT\([\w ,]*\))?[^(]*?\b(\w+)_native\s*\(', re.M)


def entry_names():
    names = set()
    for line in open(os.path.join(REPO, 're', 'names.txt')):
        fields = line.split('#')[0].split()
        if len(fields) == 2:
            names.add(fields[1])
    return names


def sources(rev):
    """{file name: text} of src/game at REV (None: the working tree)."""
    if rev is None:
        directory = os.path.join(REPO, GAME)
        return {name: open(os.path.join(directory, name), encoding='latin-1').read()
                for name in sorted(os.listdir(directory))
                if name.endswith(('.c', '.h')) and name not in GENERATED}
    listing = subprocess.run(['git', 'ls-tree', '--name-only', rev, GAME + '/'], cwd=REPO, check=True,
                             capture_output=True, text=True).stdout.split()
    out = {}
    for path in listing:
        name = os.path.basename(path)
        if name.endswith(('.c', '.h')) and name not in GENERATED:
            out[name] = subprocess.run(['git', 'show', '%s:%s' % (rev, path)], cwd=REPO, check=True,
                                       capture_output=True).stdout.decode('latin-1')
    return out


def count(text, entries):
    code = COMMENT_OR_STRING.sub(' ', text)
    calls = len(CALLS.findall(code))
    # a plain call of an entry, NAME(): its arguments pushed by hand (not its definition or a
    # reference to it as a pointer)
    for name in re.findall(r'\b(\w+)\s*\(\s*\)', code):
        if name in entries:
            calls += 1
    lifted = [n for n in LIFTED.findall(text)]
    return {'registers': len(REGISTERS.findall(code)), 'stack': len(STACK.findall(code)), 'calls': calls,
            'lifted': len(lifted), 'native': len(NATIVE.findall(text))}


def totals(per_file):
    out = {}
    for counts in per_file.values():
        for key, value in counts.items():
            out[key] = out.get(key, 0) + value
    return out


def order(entries, everything):
    texts = sources(None)
    defined, native = {}, set()
    for name, text in texts.items():
        for function in LIFTED.findall(text):
            defined[function] = name
        for function in NATIVE.findall(text):
            defined[function] = name
            native.add(function)
    callers = {}
    rows = []
    for name, text in texts.items():
        code = COMMENT_OR_STRING.sub(' ', text)
        used = set(re.findall(r'\b(?:c_)?(\w+)\b', code)) & entries
        callees = {f for f in used if defined.get(f) not in (None, name)}
        for f in callees:
            callers[f] = callers.get(f, 0) + len(re.findall(r'\b%s\b' % f, code))
        own = [f for f, where in defined.items() if where == name]
        left = [f for f in own if f not in native]
        if left:
            rows.append((name, left, sorted(f for f in callees if f not in native)))
    def incoming(row):
        return sum(callers.get(f, 0) for f in row[1])
    rows.sort(key=lambda row: (len(row[2]), -incoming(row)))
    print('%-32s %9s %9s %9s  %s' % ('file (to convert, in order)', 'functions', 'callees', 'calls in',
                                     'callees not native yet'))
    for name, left, callees in rows if everything else rows[:40]:
        print('%-32s %9d %9d %9d  %s' % (name, len(left), len(callees), incoming((name, left, callees)),
                                       ', '.join(callees[:6]) + (' ...' if len(callees) > 6 else '')))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--files', action='store_true', help="each file's counts")
    parser.add_argument('--all', action='store_true', help='every file (with --files, --order)')
    parser.add_argument('--order', action='store_true', help='the files in the order to convert them')
    parser.add_argument('--base', default=BASE, help='the revision to compare with (default %s)' % BASE)
    args = parser.parse_args()
    entries = entry_names()
    now = {name: count(text, entries) for name, text in sources(None).items()}
    try:
        then = totals({name: count(text, entries) for name, text in sources(args.base).items()})
    except subprocess.CalledProcessError:
        then = None
    total = totals(now)
    functions = total['lifted'] + total['native']
    if args.order:
        order(entries, args.all)
        print()
    if args.files:
        rows = sorted(now.items(), key=lambda item: -(item[1]['registers'] + item[1]['stack'] + item[1]['calls']))
        if not args.all:
            rows = rows[:40]
        print('%-32s %9s %7s %7s %7s %7s' % ('file', 'registers', 'stack', 'calls', 'lifted', 'native'))
        for name, c in rows:
            print('%-32s %9d %7d %7d %7d %7d' % (name, c['registers'], c['stack'], c['calls'], c['lifted'], c['native']))
        print()
    print('functions: %d native of %d (%.1f%%), %d still take the emulated machine\'s arguments'
          % (total['native'], functions, 100.0 * total['native'] / max(functions, 1), total['lifted']))
    for key in ('registers', 'stack', 'calls'):
        line = '%-10s %6d left' % (key + ':', total[key])
        if then and then[key]:
            line += ' of %d at %s (%.1f%% removed)' % (then[key], args.base, 100.0 * (then[key] - total[key]) / then[key])
        print(line)
    all_now = total['registers'] + total['stack'] + total['calls']
    if then:
        all_then = then['registers'] + then['stack'] + then['calls']
        print('%-10s %6d left of %d at %s (%.1f%% removed)' % ('all:', all_now, all_then, args.base,
                                                              100.0 * (all_then - all_now) / max(all_then, 1)))
    else:
        print('%-10s %6d left' % ('all:', all_now))


if __name__ == '__main__':
    sys.exit(main())
