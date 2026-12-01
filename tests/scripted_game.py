"""The scripted game of tests/verify_lifted.py without its verification (a new game, England, the
defaults: to the coast, Jamestown founded, CYCLES turns with the reports every fifth, then
Europe), as RECOL_SCRIPT commands: used by tests/standalone_compare.py and tests/pack_run.py."""
import os

REPO = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))


def keys(*names, wait=1.5):
    return ['key %s\nwait %s\n' % (name, wait) for name in names]


def script_lines(cycles):
    lines = [line for line in open(os.path.join(REPO, 'harness', 'scripts', 'newgame.txt'))
             if not line.startswith('shot')]
    lines = lines[:lines.index(next(l for l in lines if l.startswith('wait 50'))) + 1]
    lines.append('shot start\n')
    lines += keys('Return', wait=1)
    for turn in range(4):
        lines += keys('Left', 'Left', 'Left', 'Left', wait=0.5) + keys('Return', 'Return', wait=1)
        lines.append('shot voyage%d\n' % turn)
    lines += keys('Left', 'Down', wait=2) + ['click 90 161\nwait 2\n'] + keys('Down', 'Return', wait=2)
    lines += keys('space', wait=3) + keys('Return', 'Return', 'Return', 'Return') + keys('b', wait=2)
    lines += keys('Return', wait=4)
    lines.append('shot colony\n')
    lines += keys('Escape', wait=2)
    for cycle in range(cycles):
        lines += keys('Return', 'p', 'Return', 'space', 'space', 'Return')
        lines.append('shot turn%02d\n' % cycle)
        if cycle % 5 == 4:
            for f in range(1, 11):
                lines += keys('F%d' % f, wait=1) + keys('Escape', wait=0.5) + keys('Return', wait=0.3)
    lines += keys('e', wait=3)
    lines.append('shot europe\n')
    lines.append('quit\n')
    return lines


if __name__ == '__main__':
    import sys
    sys.stdout.writelines(script_lines(int(sys.argv[1]) if len(sys.argv) > 1 else 3))
