# Strategies for the computer players, and all-AI trials

reCol's European computer players run the original game's AI, in C (`src/game/ai_*.c`). On top of
it there is a way to try other strategies:

- **the baseline**: the original AI, unchanged;
- **knobs**: named numbers that the original AI's own decision points read (how much it wants
  new colonies, how far apart, the priorities of its units' goals, what it buys in Europe, how
  hostile it is to the natives, how much tax it accepts...);
- **strategies**: a name, a preset of knobs and optional hooks in C (`AiStrategy`,
  `src/game/ai_strategy.h`), so that whole new strategies can be written in C;
- **all-AI trials**: headless games in which the computer plays all four European nations, from a
  new game to a turn cap, 1850 or the end, each reported in a folder (results, a timeline, the map
  and a picture of who holds what), run by `tools/ai_trials.py`.

None of it is on unless asked for, and only in the standalone and independent builds. With no
setting the game is exactly the original's: every decision point asks `ai_strategy_on(nation)`
first, which is 0 for every nation then (and for a nation playing the untouched baseline), and
runs the original's code alone; the verification against the original (`RECOL_VERIFY`,
`tests/verify_*.py`) never sees a strategy. The trials and the strategies are not fixes:
docs/FIXES.md lists none of this.

## Quick start

```sh
make standalone venv                        # build/recol-standalone (no Colonization needed); .venv (Pillow)
.venv/bin/python tools/ai_trials.py --games 4 --rotate baseline,trader,militarist,expansionist --seed 1
.venv/bin/python tools/ai_trials.py --strategies "england=baseline,france=trader,spain=militarist,netherlands=expansionist" \
        --seed 7 --full                     # one game to 1850
.venv/bin/python tools/ai_trials.py --strategies baseline --knobs "france.settle_rate=1.5,spain.native_alarm=40" --games 3
.venv/bin/python tools/ai_territory.py build/ai_trials/out-...   # territory.png again from map.json (Pillow)
```

Each game goes to `build/ai_trials/out-<timestamp>-<n>/` (`--out DIR` for another folder) and one
line is printed when it ends:

```
game 1/4 out-20261205-101500-1: end_year 1700 turn 308, 140 s; england baseline 5col 49pop score 287; ...
```

A game to 1700 (308 turns) takes about two to three minutes, to 1850 (608 turns) longer, one
game at a time (each holds the reCol build lock and the shared heavy lock, released between
games; `--no-lock` when the caller holds them).

### tools/ai_trials.py

| Option | Meaning |
| --- | --- |
| `--games N` | games to play (1) |
| `--strategies A` | `england=baseline,france=trader,...` (nations left out play the baseline), or one strategy's name for all |
| `--rotate S1,S2,...` | game *i* gives nation *n* the strategy *(n + i) mod count*: over the games each strategy plays each nation, on other maps |
| `--knobs K` | knob overrides on top of the strategies: `france.settle_rate=150,all.missionaries=2` (a percentage may be a factor: `1.5`) |
| `--seed N`, `--seeds N,M,...` | the first game's seed (then one more per game), or the seeds |
| `--difficulty 0-4` | Discoverer to Viceroy (2, Conquistador, as the original's demonstration) |
| `--end-year Y`, `--turns N`, `--full` | the cap: the year (1700), a number of turns, or 1850 |
| `--binary P` | the program (`build/recol-standalone`; `build/recol-independent` with `--game-dir`) |
| `--game-dir D` | play on your Colonization's files (default: an empty folder, the free asset pack) |
| `--watchdog S` | seconds without a turn's progress before a game is aborted (120) |
| `--succession` | keep the war of succession (below; `RECOL_AI_SUCCESSION=1`) |
| `--timeout S` | seconds a game may take at most (7200) |

The game's folder gets nothing written into it (the trials save no game).

### The program's settings

`tools/ai_trials.py` sets these; the program can also be run by hand
(`RECOL_AI_TRIAL=1 RECOL_SEED=7 RECOL_AI_OUT=dir build/recol-standalone emptydir`):

| Variable | Meaning |
| --- | --- |
| `RECOL_AI_TRIAL=1` | a trial: the computer plays every nation, nothing waits, nothing is shown (`SDL_VIDEODRIVER=offscreen` needs no display), the virtual clock (`RECOL_VCLOCK`) and no opening |
| `RECOL_SEED=N` | the game's random seed: the same seed and settings give the same game |
| `RECOL_AI_OUT=DIR` | where the report goes (the current folder) |
| `RECOL_AI_DIFFICULTY`, `RECOL_AI_END_YEAR`, `RECOL_AI_TURNS`, `RECOL_AI_FULL=1` | as the options above |
| `RECOL_AI_TIMELINE_EVERY=N` | the timeline's step in turns (10) |
| `RECOL_AI_WATCHDOG=S` | the watchdog (120) |
| `RECOL_AI_GAME_ID=ID` | the game's name in the report (`seed<N>`) |
| `RECOL_AI_SUCCESSION=1` | keep the war of succession (below) |
| `RECOL_AI_STRATEGY=A`, `RECOL_AI_KNOBS=K` | the strategies and the knobs, as above. They also work outside the trials, in a game you play: the computer players then play them |

`RECOL_FIXES` (docs/FIXES.md) applies as usual: on by default, which the trials want (with
`RECOL_FIXES=none` the original's `random` bug makes the computer players' dice nearly constant).

## How a trial runs

The original has a demonstration mode (`viceroy -d`, `QUIT_REQUESTED`) in which the computer
plays every nation and the game runs by itself; a trial is that mode
(`src/game/ai_trial.c`, `ai_trial_program_start`) made into an experiment:

- a new game in a random New World at the chosen difficulty (`new_game_choose_settings`; the
  player's nation, which the game still has, at random as in the demonstration), all four nations
  the computer's (`opening_menu`), never the demonstration's saved game;
- no demonstration screens (`demonstration_show`), no end after 1725 or 13 minutes; the computer
  players' turns are not shown (`turn_shown`), message boxes end at once as when they time out
  (`message_run`: the answer is the box's default), and nothing waits for a key, a click or the
  clock (`wait_for_key_or_click`, the computer players' tick between moves);
- after each round (`game_loop`, the year advanced) `ai_trial_round_end`: the computer players'
  independence granted as the original grants it (`other_independence_check`: rebels reaching
  80% less 10 a level of the nation's people), the timeline, the wars started (from the
  relations), and the end: the cap, 1850, every nation independent or without colonies;
- the game still has a human player's nation (`PLAYER_NATION`, at random), which the computer
  plays like the others, but a few of the original's rules look at it: the war of succession (when
  its rebels reach half, the weakest other computer player leaves the New World, its colonies to
  the strongest) is left out of the trials, since it only prepares the human player's
  independence and would eliminate a nation for nothing it did (`--succession` keeps it); the
  others stay (the computer players never want war while that nation is ranked last, compare
  their warships with its ...);
- the human player's end of the game (`game_check_end_conditions`: retirement in 1800, the war of
  independence) is not run: there is no human player. A computer player does not declare
  independence and fight the Crown in the original (only the human player does); its independence
  is the grant above;
- a watchdog thread: when no round has ended for `RECOL_AI_WATCHDOG` seconds, it writes
  results.json with `"ended": "watchdog"` and the error, and ends the program (exit code 3).
  `tools/ai_trials.py` also kills a game after `--timeout`, and writes a results.json with
  `"ended": "crash"` and the log's end if the program wrote none.

## The strategies

| Name | What |
| --- | --- |
| `baseline` | the original AI, untouched |
| `expansionist` | settles fast and wide: `expansion=1`, `settle_rate=175`, `colony_spacing=4`, `settle_priority=175`, fewer soldiers bought (`military_purchases=70`), more ships (`ship_purchases=120`), `missionaries=2` |
| `trader` | trade first: `trade_focus=175` (goods fetched sooner, docks and custom houses early), `ship_purchases=175`, `naval_priority=130`, `aggression=-1`, fewer arms and attacks (`military_purchases=60`, `attack_priority=60`, `native_aggression=50`), `missionaries=2`, refuses taxes above 45% (`tax_tolerance=45`); its hook wants no new war (`AI_DECIDE_WANTS_WAR`: only against a nation already at war with it) |
| `militarist` | arms and conquest: `aggression=1`, `militarism=1`, `attack_priority=175`, `capture_priority=175`, `defend_priority=125`, `military_purchases=200`, `colony_defenders=150`, `build_defenses=1`, `native_alarm=50`, `native_aggression=150`, no missionaries; its hook wants war with a European nation whose army (attack strength) it outnumbers more than twice, from turn 60 |

## The knobs

The default of each leaves the original's decision as it is. Percentages scale what the original
computes there.

| Knob | Default | Range | Where it acts |
| --- | --- | --- | --- |
| `aggression` | NAMES.TXT's | -1..2 | the leader's trait (`LEADER_TRAITS`), which the original reads for wars with Europeans (`nation_wants_war_with`) and the muskets its colonies want (`ai_colony_plan`) |
| `expansion` | NAMES.TXT's | -1..2 | the trait for the colonies wanted and their size before more (`ai_nation_expansion_score`) |
| `militarism` | NAMES.TXT's | -1..2 | the trait for the soldiers per colony (`ai_colony_plan`) |
| `settle_rate` | 100 | 0-400 % | the wish for new colonies (`ai_nation_expansion_score`): pioneers made in Europe, colonists sent to found colonies, how soon they found one |
| `colony_spacing` | 5 | 2-12 tiles | the distance from the nation's colonies a colonist prefers for a new one (`ai_unit_colony_founding_modifier`: distance / spacing) |
| `settle_priority` | 100 | 0-400 % | the priority of the goals "found a colony here" (`ai_goal_add`, kind `AI_GOAL_KIND_SETTLE`): how far colonists go for them |
| `attack_priority` | 100 | 0-400 % | goals to attack foreign colonies and hostile villages (`AI_GOAL_KIND_ATTACK`) |
| `capture_priority` | 100 | 0-400 % | goals to take foreign colonies (`AI_GOAL_KIND_CAPTURE`) |
| `defend_priority` | 100 | 0-400 % | its colonies short of defenders (`AI_GOAL_KIND_DEFEND`) |
| `naval_priority` | 100 | 0-400 % | ships' goals: goods to fetch at its colonies, raiders, blockades (`AI_GOAL_KIND_SHIP`) |
| `native_alarm` | 75 | 0-101 | the tribe's alarm from which its villages are attack goals and its braves enemies (`ai_nation_plan`'s villages, `ai_enemy_nation`) |
| `native_aggression` | 100 | 0-400 % | the priority of attacking hostile villages (on top of `attack_priority`) |
| `missionaries` | 1 | 0-8 | the missionaries it makes of colonists in Europe, at most (`ai_nation_buy_in_europe`) |
| `military_purchases` | 100 | 0-400 % | in Europe: below 100 it arms fewer of the colonists the original would and sometimes skips recruiting soldiers to fill the ships; above, it arms colonists the original would not (`(value-100)/400` a colonist) |
| `ship_purchases` | 100 | 0-400 % | below 100 it buys fewer of the ships the original would (galleons, merchantmen, privateers, frigates; never its only ship or the frigate against raiders); above, an extra merchantman or galleon sometimes |
| `trade_focus` | 100 | 0-400 % | the worth of a colony's goods for its ships (`ai_nation_plan`: the candidates to fetch); from 150 its colonies build docks and a custom house before the rest |
| `colony_defenders` | 100 | 0-400 % | the soldiers each colony wants (`ai_colony_plan`) |
| `build_defenses` | 0 | 0/1 | 1: the stockade (from 3 colonists), fort (4) and fortress (8) before the rest |
| `tax_tolerance` | 100 | 0-100 | the highest tax it accepts. A rise above it is refused as a human player's tea party: the rate stays and the goods it sells most are boycotted (its ships throw them away in Europe and buy none) |

The knobs' random choices use the strategies' own random numbers (seeded from `RECOL_SEED`), so
the game's own draws stay as the original makes them.

## The report

Each game's folder (`RECOL_AI_OUT`) has:

- `results.json`: the game and each nation at the end (below);
- `timeline.json` (an array) and `timeline.csv` (a row per entry): turn 0, then every
  `RECOL_AI_TIMELINE_EVERY` turns and the last: `turn`, `year`, `season` (0 spring, 1 autumn) and
  per nation `colonies`, `colonists`, `land_units`, `ships`, `military`, `gold`, `score`, `rebels`,
  `fathers`, `tiles`;
- `map.json`: the map at the end: `width`, `height`, `terrain` and `owner` (a string per row, the
  codes in its `legend`: terrain `~` ocean, `=` sea lane, `^` mountains, `h` hills, `*` arctic,
  `a`-`h` open land, `A`-`H` forested; owner `.` nobody, `0`-`3` a European nation, `n` natives),
  `colonies` (name, nation, x, y, population, coastal), `villages` (x, y, tribe, capital,
  population, mission: the nation of its mission or -1);
- `territory.png`: drawn from map.json by `tools/ai_territory.py` (no art of the game's: flat
  terrain tints, each nation's land in its colour, England red, France blue, Spain yellow, the
  Netherlands orange, colonies as dots sized by population, the natives' land and villages in a
  neutral tone, a legend with each nation's strategy and numbers), about 1100 x 1000 pixels;
- `log.txt`: the program's output (`trial:` lines: the start, every 20 turns, independence, refused
  taxes, the end);
- `done`: written last, when everything else is there (`{"ended", "exit", "wall_seconds"}`).

A nation holds the land tiles within one tile of its colonies (the colony's radius; the nearest
colony's when two meet); the natives the land within two tiles of a village, unless a colony
holds it.

### results.json

| Field | Meaning |
| --- | --- |
| `game_id`, `seed` | the game's name and random seed |
| `ended` | why it ended: `end_year` (the cap's year), `year_1850`, `turn_cap`, `all_independent`, `no_colonies`, `game_over` (the game's own end), `watchdog` (no progress: `error` says where), `crash` (written by tools/ai_trials.py: no results from the program; `error`, `log_tail`) |
| `error` | only when something went wrong |
| `start_year`, `start_turn` | 1492, 0 |
| `end_year`, `end_season`, `end_turn` | where it ended |
| `wall_seconds` | the game's time on the host |
| `difficulty`, `player_nation` | the level (0-4); the nation the game would give a human player (it changes a few rules of the original's: `nation_wants_war_with` never wants war while that nation is ranked last...) |
| `map` | `width`, `height`, `villages_left`, `colonies`, `units` (all nations') |
| `settings` | `difficulty`, `end_year`, `turn_cap`, `timeline_every`, `watchdog_seconds`, `succession` (the war of succession kept), `fixes`, `strategies` and `knobs` (the settings' text) |
| `strategies` | per nation its `strategy` and every knob's value (`null`: NAMES.TXT's trait) |
| `nations` | per nation (`england`, `france`, `spain`, `netherlands`): |
| &nbsp; `title`, `strategy`, `knobs` | its name, strategy and knobs |
| &nbsp; `leader_traits` | `aggression`, `expansion`, `militarism` as the game had them at the end |
| &nbsp; `score`, `rank` | the game's own score (the score screen's, `report_score`) and its place among the four |
| &nbsp; `colonies`, `peak_colonies` | colonies at the end, and the most it had at a timeline step |
| &nbsp; `colonists`, `peak_colonists`, `colonists_by_type` | the colonists working in its colonies; by `experts`, `free`, `servants`, `criminals`, `converts` |
| &nbsp; `units` | its units by type (`colonist`, `soldier`, `pioneer`, `missionary`, `dragoon`, `scout`, `artillery`, `wagon_train`, `treasure`, `caravel`, `merchantman`, `galleon`, `privateer`, `frigate`, `man_o_war`, ...), only the types it has |
| &nbsp; `land_units`, `military_units`, `artillery`, `ships`, `warships`, `units_in_europe` | totals: units on land (not ships), soldiers/dragoons/artillery (and the war's kinds), ships, ships with an attack, units in Europe or at sea to and from it |
| &nbsp; `tiles_held` | the land tiles it holds (above) |
| &nbsp; `gold`, `tax_rate` | its treasury and tax (%) |
| &nbsp; `rebel_percent`, `tory_percent` | its colonists' sentiment (the game's rebel percentage) and 100 less it |
| &nbsp; `founding_fathers`, `liberty_bells` | the fathers in its congress; the bells toward the next |
| &nbsp; `trade_revenue`, `trade_balance`, `goods_sold` | Europe's market: the gold of its sales after tax (per cargo, where positive), the net gold of sales less purchases, the goods sold (net, where positive) |
| &nbsp; `custom_house_income` | the custom houses' sales after tax |
| &nbsp; `trade_volume_by_cargo` | per cargo, the amount sold less bought |
| &nbsp; `boycotts`, `taxes_refused` | the goods boycotted; the tax rises refused (`tax_tolerance`) |
| &nbsp; `wars_started`, `at_war_with` | the wars it found itself in with other Europeans (relations from met-in-peace or unmet to met-without-treaty, counted at the rounds' ends); the nations it is at war with at the end |
| &nbsp; `battles` | `attacks_won`, `attacks_lost`, `defences_won`, `defences_lost`, `won_vs_europeans`, `lost_vs_europeans`, `won_vs_natives`, `lost_vs_natives` (every real attack, its units' as attacker or defender) |
| &nbsp; `villages_burned`, `missions`, `converts` | villages it destroyed (the game's count), villages with its mission, converts among its colonists and units |
| &nbsp; `independence` | `granted` (the original's grant to a computer player), `turn`, `year` (-1 when not) |
| &nbsp; `eliminated` | no colony, unit or ship left |
| &nbsp; `colony_list` | its colonies: `name`, `x`, `y`, `population` |

## Writing a strategy in C

A strategy is an `AiStrategy` (`src/game/ai_strategy.h`) in the table `ai_strategies[]` of
`src/game/ai_strategies.c`:

```c
static const AiKnobSetting cautious_knobs[] = {
    {AI_KNOB_COLONY_DEFENDERS, 200},
    {AI_KNOB_BUILD_DEFENSES, 1},
    {AI_KNOB_COUNT, 0},                 /* the end */
};

/* The last word on the original's decisions: `value` is what it (with the knobs) decided. */
static int cautious_decide(int nation, AiDecision decision, int value, int a, int b)
{
    switch (decision) {
    case AI_DECIDE_WANTS_WAR:           /* a: the other European nation */
        return 0;                       /* never starts a war */
    case AI_DECIDE_EXPANSION:           /* how much it wants new colonies */
        return (int16_t)data_word(TURN) < 100 ? value * 2 : value;
    case AI_DECIDE_ACCEPT_TAX:          /* a: the new rate */
        return a <= 50;
    default:
        return value;
    }
}

static void cautious_turn_begin(int nation)
{
    /* anything before the original AI's turn: the game's data is the data segment's
     * (helpers.h: data_byte, data_word, nation_record, unit_byte ...; game.h's offsets) */
}

static const AiStrategy cautious = {
    .name = "cautious",
    .description = "Defends, never attacks first.",
    .knobs = cautious_knobs,
    .turn_begin = cautious_turn_begin,  /* (optional, as .turn_end) */
    .decide = cautious_decide,          /* (optional) */
};

const AiStrategy *const ai_strategies[] = {&baseline, &expansionist, &trader, &militarist, &cautious};
```

Then `RECOL_AI_STRATEGY=england=cautious` (or `tools/ai_trials.py --strategies england=cautious`).

The hooks:

- `turn_begin(nation)`, `turn_end(nation)`: before and after the original AI's turn for the
  nation (`ai_nation_turn`; its colonies' own turns have run before). A strategy can change the
  game's data there (its units' orders, its colonies' production...): the original's turn then
  starts from it.
- `decide(nation, decision, value, a, b)`: called at each decision point with the original's
  decision (after the knobs) as `value`; what it returns is used. The decisions
  (`AiDecision`): `AI_DECIDE_EXPANSION` (how much it wants colonies), `AI_DECIDE_FOUNDING`
  (`a` the unit: the modifier against founding where it stands, 0 to found now),
  `AI_DECIDE_GOAL_PRIORITY` (a goal for its units: `a` the kind, `b` its x << 8 | y),
  `AI_DECIDE_ARM_COLONIST`, `AI_DECIDE_BUY_SHIP` (`a` the purchase), `AI_DECIDE_RECRUIT_SOLDIERS`,
  `AI_DECIDE_COLONY_BUILD` (`a` the colony: what it builds, `COLONY_PRODUCING`'s code),
  `AI_DECIDE_COLONY_DEFENDERS`, `AI_DECIDE_WANTS_WAR` (`a` the other nation; never before turn 40
  or against the king's no-war flag), `AI_DECIDE_ACCEPT_TAX` (`a` the new rate),
  `AI_DECIDE_ENEMY_TRIBE` (`a` the tribe, `b` its alarm).

A new decision point is a call of `ai_strategy_decide` (or `ai_knob`) at the place in
`src/game/ai_*.c`, behind `if (ai_strategy_on(nation))` so that the original's path stays as it
is; a new knob, an entry of `AiKnob` and `ai_knob_info`. `ai_strategy_random(nation, n)` gives
random numbers that leave the game's own alone.

## Checking it

`tests/ai_trials_test.py` (in the suite, `m_ai_trials.log`): two 20-turn games with the strategies
rotated (every file there and sane), the first again with its seed and strategies (the same
results, timeline and map: a trial is reproducible), and a game made to stop at turn 6
(`RECOL_AI_TEST_STALL`), which the watchdog must end with the error in its results.
