"""The all-AI trials' smoke test (docs/AI_STRATEGIES.md): ai_trials_test.py [--binary PROGRAM]

Two short games (a 20-turn cap) of tools/ai_trials.py in the standalone build with the strategies
rotated over the nations: each game's folder must have its results (sane: the cap reached, the
four nations with the strategies given, their numbers), the timeline, the map and the territory
picture, the log and the `done` marker. Then the first game again with its seed and strategies:
the same results, timeline and map (a trial is reproducible). Then a game that stops making
progress (RECOL_AI_TEST_STALL): the watchdog must end it with the error in its results. Run in
$TMPDIR (build/tmp in the suite); takes no lock (the suite holds the reCol lock)."""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
NATIONS = ['england', 'france', 'spain', 'netherlands']
ROTATION = ['baseline', 'trader', 'militarist', 'expansionist']
FILES = ['results.json', 'timeline.json', 'timeline.csv', 'map.json', 'territory.png', 'log.txt', 'done']

failures = []


def check(condition, message):
    if not condition:
        failures.append(message)
        print('FAIL:', message)


def trials(binary, out, *arguments, env=None):
    command = [sys.executable, os.path.join(REPO, 'tools', 'ai_trials.py'), '--binary', binary, '--out', out,
               '--no-lock'] + list(arguments)
    r = subprocess.run(command, capture_output=True, text=True, env=env, timeout=1200)
    print(r.stdout, end='')
    if r.stderr:
        print(r.stderr, end='')
    return r.returncode, sorted(os.path.join(out, d) for d in os.listdir(out) if d.startswith('out-'))


def png_size(path):
    with open(path, 'rb') as f:
        head = f.read(24)
    if head[:8] != b'\x89PNG\r\n\x1a\n':
        return 0, 0
    return struct.unpack('>II', head[16:24])


def comparable(folder):
    r = json.load(open(os.path.join(folder, 'results.json')))
    for k in ('wall_seconds', 'game_id'):
        r.pop(k, None)
    return r, open(os.path.join(folder, 'timeline.json')).read(), open(os.path.join(folder, 'map.json')).read()


def check_game(folder, turns, strategies):
    name = os.path.basename(folder)
    for f in FILES:
        check(os.path.exists(os.path.join(folder, f)), '%s: no %s' % (name, f))
    if not os.path.exists(os.path.join(folder, 'results.json')):
        return
    r = json.load(open(os.path.join(folder, 'results.json')))
    check(r.get('ended') == 'turn_cap', '%s: ended %r, not turn_cap' % (name, r.get('ended')))
    check(r.get('end_turn') == turns, '%s: ended at turn %r' % (name, r.get('end_turn')))
    check(r.get('end_year') == 1492 + turns, '%s: ended in %r' % (name, r.get('end_year')))
    check('error' not in r, '%s: error %r' % (name, r.get('error')))
    check(r.get('map', {}).get('width') == 58 and r.get('map', {}).get('height') == 72, '%s: map %r' % (name, r.get('map')))
    nations = r.get('nations', {})
    check(sorted(nations) == sorted(NATIONS), '%s: nations %r' % (name, sorted(nations)))
    for n, strategy in zip(NATIONS, strategies):
        x = nations.get(n, {})
        check(x.get('strategy') == strategy, '%s: %s plays %r, not %s' % (name, n, x.get('strategy'), strategy))
        for k in ('colonies', 'colonists', 'gold', 'score', 'tax_rate', 'ships', 'land_units', 'tiles_held',
                  'founding_fathers', 'rebel_percent', 'battles', 'knobs', 'units', 'trade_revenue'):
            check(k in x, '%s: %s has no %s' % (name, n, k))
        check(0 <= x.get('colonies', -1) <= 48 and x.get('colonists', -1) >= x.get('colonies', 0),
              '%s: %s colonies %r colonists %r' % (name, n, x.get('colonies'), x.get('colonists')))
        check(x.get('ships', 0) >= 1 or x.get('colonies', 0) >= 1, '%s: %s has neither ships nor colonies' % (name, n))
        check(0 <= x.get('gold', -1) <= 1000000, '%s: %s gold %r' % (name, n, x.get('gold')))
    check(sum(nations.get(n, {}).get('colonies', 0) for n in NATIONS) >= 2, '%s: hardly any colonies' % name)
    knobs = nations.get(NATIONS[1], {}).get('knobs', {})
    if strategies[1] == 'trader':
        check(knobs.get('trade_focus') == 175, '%s: the trader\'s trade_focus %r' % (name, knobs.get('trade_focus')))
    timeline = json.load(open(os.path.join(folder, 'timeline.json')))
    check(len(timeline) >= 3 and timeline[0]['turn'] == 0 and timeline[-1]['turn'] == turns,
          '%s: timeline turns %r' % (name, [e['turn'] for e in timeline]))
    m = json.load(open(os.path.join(folder, 'map.json')))
    check(len(m['terrain']) == 72 and all(len(row) == 58 for row in m['terrain'] + m['owner']), '%s: map.json rows' % name)
    check(sum(row.count(c) for row in m['owner'] for c in '0123') == sum(nations[n]['tiles_held'] for n in NATIONS),
          '%s: map.json and results.json disagree on the tiles held' % name)
    width, height = png_size(os.path.join(folder, 'territory.png'))
    check(800 <= width <= 1400 and height >= 600, '%s: territory.png is %dx%d' % (name, width, height))


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--binary', default=os.path.join(REPO, 'build', 'recol-standalone'))
    args = p.parse_args()
    if not os.path.exists(args.binary):
        sys.exit('%s: not built (make standalone)' % args.binary)
    work = tempfile.mkdtemp(prefix='ai_trials_test-')
    turns = 20
    code, games = trials(args.binary, os.path.join(work, 'a'), '--games', '2', '--turns', str(turns), '--seed', '5',
                         '--rotate', ','.join(ROTATION))
    check(code == 0, 'ai_trials.py ended with %s' % code)
    check(len(games) == 2, 'games: %r' % games)
    for i, folder in enumerate(games):
        check_game(folder, turns, [ROTATION[(n + i) % 4] for n in range(4)])

    # the same game again: the same game
    if games:
        first = ','.join('%s=%s' % (NATIONS[n], ROTATION[n]) for n in range(4))
        code, again = trials(args.binary, os.path.join(work, 'b'), '--seeds', '5', '--turns', str(turns),
                             '--strategies', first)
        check(code == 0 and len(again) == 1, 'the second run: %s %r' % (code, again))
        if again and os.path.exists(os.path.join(again[0], 'results.json')):
            a, b = comparable(games[0]), comparable(again[0])
            check(a[0] == b[0], 'the same seed and strategies: other results')
            check(a[1] == b[1], 'the same seed and strategies: another timeline')
            check(a[2] == b[2], 'the same seed and strategies: another map')

    # a game that hangs: the watchdog ends it
    env = dict(os.environ, RECOL_AI_TEST_STALL='6')
    code, stalled = trials(args.binary, os.path.join(work, 'c'), '--seeds', '6', '--turns', str(turns),
                           '--watchdog', '5', env=env)
    check(code != 0 and len(stalled) == 1, 'the stalled game: %s %r' % (code, stalled))
    if stalled:
        r = json.load(open(os.path.join(stalled[0], 'results.json')))
        check(r.get('ended') == 'watchdog' and 'no progress' in r.get('error', ''), 'the stalled game: %r' % r.get('error'))
        check(r.get('end_turn') == 5, 'the stalled game stopped at turn %r' % r.get('end_turn'))
        check(os.path.exists(os.path.join(stalled[0], 'done')), 'the stalled game: no done')

    if failures:
        print('%d failures (kept in %s)' % (len(failures), work))
        return 1
    shutil.rmtree(work)
    print('ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
