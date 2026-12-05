"""All-AI trials of the computer players' strategies (docs/AI_STRATEGIES.md).

    tools/ai_trials.py [--games N] [--strategies ASSIGNMENT | --rotate S1,S2,...] [--knobs KNOBS]
                       [--seed N | --seeds N,M,...] [--difficulty 0-4] [--end-year Y | --turns N | --full]
                       [--out DIR] [--binary PROGRAM] [--game-dir DIR] [--no-lock] [--watchdog S]
                       [--succession]

Plays N games one after the other in the standalone build (build/recol-standalone: no
Colonization needed; --game-dir plays on your Colonization's files instead), the computer playing
all four European nations, headless (RECOL_AI_TRIAL), each to the turn cap (1700 by default),
1850 (--full) or the end. Each game gets a folder OUT/out-<timestamp>-<n>/ (OUT: build/ai_trials)
with results.json, timeline.json, timeline.csv, map.json, territory.png (tools/ai_territory.py),
log.txt and, written last, `done`. One line is printed per game.

Strategies: --strategies "england=baseline,france=trader,spain=militarist,netherlands=expansionist"
(fixed; one name alone plays it for all) or --rotate baseline,trader,militarist,expansionist (game
i gives nation n the strategy (n + i) mod count, so each plays every nation over the games). Knobs:
--knobs "france.settle_rate=150,all.missionaries=2". Seeds: --seed 1 (game i: seed 1 + i).

Heavy job: each game holds the reCol build lock, then the shared heavy lock (released between
games); --no-lock when the caller holds them (the tests)."""
import argparse
import datetime
import fcntl
import json
import os
import subprocess
import sys
import time

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
NATIONS = ['england', 'france', 'spain', 'netherlands']
RECOL_LOCK = '/tmp/claude-1000/recol-build.lock'
HEAVY_LOCK = os.path.expanduser('~/.heavy.lock')

sys.path.insert(0, os.path.join(REPO, 'tools'))


class Locks:
    """The reCol lock first, then the heavy one (never the heavy one while waiting for the other)."""

    def __init__(self, enabled):
        self.enabled, self.files = enabled, []

    def __enter__(self):
        if self.enabled:
            for path in (RECOL_LOCK, HEAVY_LOCK):
                if os.path.isdir(os.path.dirname(path)):
                    f = open(path, 'a')
                    fcntl.flock(f, fcntl.LOCK_EX)
                    self.files.append(f)
        return self

    def __exit__(self, *exc):
        for f in reversed(self.files):
            fcntl.flock(f, fcntl.LOCK_UN)
            f.close()
        self.files = []


def assignment(args, game):
    if args.rotate:
        names = [s.strip() for s in args.rotate.split(',') if s.strip()]
        return ','.join('%s=%s' % (n, names[(i + game) % len(names)]) for i, n in enumerate(NATIONS))
    return args.strategies or ''


def summary_line(index, total, folder, r):
    if 'nations' not in r:
        return 'game %d/%d %s: %s %s' % (index, total, os.path.basename(folder), r.get('ended'), r.get('error', ''))
    parts = []
    for n in NATIONS:
        x = r['nations'][n]
        parts.append('%s %s %dcol %dpop score %d' % (n, x['strategy'], x['colonies'], x['colonists'], x['score']))
    return 'game %d/%d %s: %s %s turn %s, %.0f s; %s' % (
        index, total, os.path.basename(folder), r['ended'], r['end_year'], r['end_turn'], r['wall_seconds'],
        '; '.join(parts))


def run_game(args, index, seed, out_root, stamp):
    folder = os.path.join(out_root, 'out-%s-%d' % (stamp, index))
    os.makedirs(folder, exist_ok=True)
    game_dir = args.game_dir or os.path.join(folder, 'game')
    os.makedirs(game_dir, exist_ok=True)
    strategies = assignment(args, index - 1)
    env = dict(os.environ)
    for k in ('RECOL_VERIFY', 'RECOL_SCRIPT', 'RECOL_SHOTS', 'RECOL_CUSTOM', 'RECOL_AI_TURNS', 'RECOL_AI_FULL'):
        env.pop(k, None)
    env.update(RECOL_AI_TRIAL='1', RECOL_SEED=str(seed), RECOL_AI_OUT=folder, RECOL_AI_GAME_ID='%s-%d' % (stamp, index),
               RECOL_AI_DIFFICULTY=str(args.difficulty), RECOL_AI_END_YEAR=str(args.end_year),
               RECOL_AI_WATCHDOG=str(args.watchdog), RECOL_AI_STRATEGY=strategies, RECOL_AI_KNOBS=args.knobs or '',
               RECOL_ASSETS=os.path.join(REPO, 'assets'), RECOL_HD='0', RECOL_FREECOL='none', RECOL_NO_AUDIO='1',
               SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy', TMPDIR=folder)
    if args.turns:
        env['RECOL_AI_TURNS'] = str(args.turns)
    if args.full:
        env['RECOL_AI_FULL'] = '1'
    env['RECOL_AI_SUCCESSION'] = '1' if args.succession else '0'
    log_path = os.path.join(folder, 'log.txt')
    start = time.time()
    with Locks(args.lock), open(log_path, 'w') as log:
        log.write('strategies: %s\nknobs: %s\nseed: %s\n' % (strategies, args.knobs or '', seed))
        log.flush()
        try:
            code = subprocess.run([args.binary, game_dir], env=env, stdout=log, stderr=subprocess.STDOUT,
                                  timeout=args.timeout).returncode
        except subprocess.TimeoutExpired:
            code = 'timeout'
    results_path = os.path.join(folder, 'results.json')
    results = None
    if os.path.exists(results_path):
        try:
            results = json.load(open(results_path))
        except ValueError:
            results = None
    if results is None or code not in (0, 3):
        tail = open(log_path, errors='replace').read().splitlines()[-15:]
        if results is None:
            results = {'game_id': env['RECOL_AI_GAME_ID'], 'seed': seed, 'ended': 'crash',
                       'error': 'the program ended with %s and wrote no results' % code,
                       'wall_seconds': round(time.time() - start, 1), 'strategies_setting': strategies,
                       'log_tail': tail}
        else:
            results.setdefault('error', 'the program ended with %s' % code)
        json.dump(results, open(results_path, 'w'), indent=2)
    if os.path.exists(os.path.join(folder, 'map.json')):
        try:
            import ai_territory
            ai_territory.draw(folder)
        except Exception as e:   # (the picture is not worth losing the game's results for)
            with open(log_path, 'a') as log:
                log.write('territory.png: %s\n' % e)
    with open(os.path.join(folder, 'done'), 'w') as f:
        f.write(json.dumps({'ended': results.get('ended'), 'exit': code, 'wall_seconds': results.get('wall_seconds')}) + '\n')
    return folder, results


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog=__doc__)
    p.add_argument('--games', type=int, default=1)
    p.add_argument('--strategies', help='nation=strategy,... or one strategy for all')
    p.add_argument('--rotate', help='strategies rotated over the nations from game to game')
    p.add_argument('--knobs', help='nation.knob=value,... (all.knob=value: every nation)')
    p.add_argument('--seed', type=int, default=1, help='the first game\'s seed (then +1 a game)')
    p.add_argument('--seeds', help='the seeds, comma-separated (one per game)')
    p.add_argument('--difficulty', type=int, default=2, choices=range(5))
    p.add_argument('--end-year', type=int, default=1700)
    p.add_argument('--turns', type=int, default=0, help='a turn cap instead of the end year')
    p.add_argument('--full', action='store_true', help='to 1850 (or the end)')
    p.add_argument('--out', default=os.path.join(REPO, 'build', 'ai_trials'))
    p.add_argument('--binary', default=os.path.join(REPO, 'build', 'recol-standalone'))
    p.add_argument('--game-dir', help='a Colonization folder to play on (default: an empty one, the free pack)')
    p.add_argument('--succession', action='store_true',
                   help='keep the war of succession the "human player\'s" nation\'s rebels bring (off in trials)')
    p.add_argument('--watchdog', type=int, default=120, help='seconds without progress before a game is aborted')
    p.add_argument('--timeout', type=int, default=7200, help='seconds a game may take at most')
    p.add_argument('--no-lock', dest='lock', action='store_false', help='take no lock (the caller holds them)')
    args = p.parse_args()
    if not os.path.exists(args.binary):
        sys.exit('%s: not built (make standalone)' % args.binary)
    seeds = [int(s) for s in args.seeds.split(',')] if args.seeds else [args.seed + i for i in range(args.games)]
    if args.seeds:
        args.games = len(seeds)
    os.makedirs(args.out, exist_ok=True)
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    failures = 0
    for i, seed in enumerate(seeds, 1):
        folder, results = run_game(args, i, seed, args.out, stamp)
        print(summary_line(i, args.games, folder, results), flush=True)
        if results.get('ended') in ('crash', 'watchdog') or results.get('error'):
            failures += 1
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
