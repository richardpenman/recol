/* The all-AI trials (ai_trial.h, docs/AI_STRATEGIES.md): the original's demonstration mode (the
 * computer plays every nation: QUIT_REQUESTED) made into an unattended game for trying the
 * computer players' strategies: no demonstration screens, no waits, the difficulty chosen, the
 * game played to a turn cap (RECOL_AI_END_YEAR, RECOL_AI_TURNS) or 1850, the computer players'
 * independence granted as the original grants it, and the game reported in RECOL_AI_OUT:
 * results.json (the settings, why it ended, each nation's strategy and state), timeline.json and
 * timeline.csv (every RECOL_AI_TIMELINE_EVERY turns), map.json (the map's terrain and who holds
 * each tile: tools/ai_trials.py draws territory.png from it). A watchdog ends a game that makes no
 * progress for RECOL_AI_WATCHDOG seconds, with the error in results.json. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai_strategy.h"
#include "ai_trial.h"
#include "helpers.h"
#include "platform/platform.h"

#if (defined(RECOL_STANDALONE) || defined(RECOL_INDEPENDENT)) && !defined(__EMSCRIPTEN__)
#define TRIALS_POSSIBLE 1
#else
#define TRIALS_POSSIBLE 0
#endif

#if TRIALS_POSSIBLE && !defined(_WIN32)
#define TRIAL_WATCHDOG 1
#include <pthread.h>
#include <unistd.h>
#else
#define TRIAL_WATCHDOG 0
#endif

void machine_exit(int code);
static void make_settings_json(void);

enum { NATIONS = EUROPEAN_NATION_COUNT, TIMELINE_MAX = 400, SPECIALTY_FIRST_UNSKILLED = FREE_COLONIST };

static const char *const nation_titles[NATIONS] = {"England", "France", "Spain", "Netherlands"};
static const char *const unit_names[UNIT_TYPE_COUNT] = {
    "colonist", "soldier", "pioneer", "missionary", "dragoon", "scout", "regular", "continental_cavalry",
    "cavalry", "continental_army", "treasure", "artillery", "wagon_train", "caravel", "merchantman", "galleon",
    "privateer", "frigate", "man_o_war", "brave", "armed_brave", "mounted_brave", "mounted_warrior",
};
static const char *const cargo_names[CARGO_COUNT] = {
    "food", "sugar", "tobacco", "cotton", "furs", "lumber", "ore", "silver", "horses", "rum", "cigars", "cloth",
    "coats", "trade_goods", "tools", "muskets",
};

/* ---- the settings ---- */

static int active = -1;
static int difficulty = 2, end_year = 1700, turn_cap = 0, timeline_every = 10, watchdog_seconds = 120;
static long seed = -1;
static char out_dir[512] = ".";
static char game_id[128];

static int env_int(const char *name, int fallback, int low, int high)
{
    const char *v = getenv(name);
    if (!v || !*v)
        return fallback;
    int n = atoi(v);
    return n < low ? low : n > high ? high : n;
}

int ai_trial_active(void)
{
    if (active < 0) {
        const char *v = getenv("RECOL_AI_TRIAL");
        active = TRIALS_POSSIBLE && v && atoi(v) != 0;
        if (active) {
            difficulty = env_int("RECOL_AI_DIFFICULTY", 2, 0, 4);
            end_year = env_int("RECOL_AI_END_YEAR", 1700, 1493, 1850);
            if (getenv("RECOL_AI_FULL") && atoi(getenv("RECOL_AI_FULL")))
                end_year = 1850;
            turn_cap = env_int("RECOL_AI_TURNS", 0, 0, 100000);
            timeline_every = env_int("RECOL_AI_TIMELINE_EVERY", 10, 1, 1000);
            watchdog_seconds = env_int("RECOL_AI_WATCHDOG", 120, 5, 100000);
            if (getenv("RECOL_SEED"))
                seed = atol(getenv("RECOL_SEED"));
            if (getenv("RECOL_AI_OUT") && *getenv("RECOL_AI_OUT"))
                snprintf(out_dir, sizeof out_dir, "%s", getenv("RECOL_AI_OUT"));
            if (getenv("RECOL_AI_GAME_ID") && *getenv("RECOL_AI_GAME_ID"))
                snprintf(game_id, sizeof game_id, "%s", getenv("RECOL_AI_GAME_ID"));
            else
                snprintf(game_id, sizeof game_id, "seed%ld", seed);
        }
    }
    return active;
}

int ai_trial_difficulty(void) { return difficulty; }

int ai_trial_skips_succession(void)
{
    return ai_trial_active() && !(getenv("RECOL_AI_SUCCESSION") && atoi(getenv("RECOL_AI_SUCCESSION")));
}

/* ---- the clock, the watchdog ---- */

/* The host's time in seconds (not the PC's: the trials run on the virtual clock). */
static double wall_now(void)
{
    return plat_ticks() / 1000.0;
}

static double wall_start, last_progress;
static int last_turn = -1, last_year;
static char settings_json[4096];    /* the settings and the nations' strategies, made at the start */

static void path_in_out(char *path, size_t size, const char *name)
{
    snprintf(path, size, "%s/%s", out_dir, name);
}

#if TRIAL_WATCHDOG
static pthread_mutex_t progress_lock = PTHREAD_MUTEX_INITIALIZER;

/* (the watchdog's thread: it reads nothing of the game's memory, only what the rounds left it) */
static void *watchdog(void *unused)
{
    (void)unused;
    for (;;) {
        sleep(1);
        pthread_mutex_lock(&progress_lock);
        double since = wall_now() - last_progress, total = wall_now() - wall_start;
        int turn = last_turn, year = last_year;
        pthread_mutex_unlock(&progress_lock);
        if (since < watchdog_seconds)
            continue;
        char path[600];
        path_in_out(path, sizeof path, "results.json");
        FILE *f = fopen(path, "w");
        if (f) {
            fprintf(f, "{\n  \"game_id\": \"%s\",\n  \"seed\": %ld,\n  \"ended\": \"watchdog\",\n", game_id, seed);
            fprintf(f, "  \"error\": \"no progress for %d seconds (turn %d, year %d): aborted\",\n", watchdog_seconds,
                    turn, year);
            fprintf(f, "  \"end_turn\": %d,\n  \"end_year\": %d,\n  \"wall_seconds\": %.1f,\n", turn, year, total);
            fprintf(f, "%s\n}\n", settings_json);
            fclose(f);
        }
        fprintf(stderr, "trial: watchdog: no progress for %d seconds (turn %d, year %d): aborted\n", watchdog_seconds,
                turn, year);
        _exit(3);
    }
    return NULL;
}
#endif

static void progress(void)
{
#if TRIAL_WATCHDOG
    pthread_mutex_lock(&progress_lock);
#endif
    last_progress = wall_now();
    last_turn = (int16_t)data_word(TURN);
    last_year = (int16_t)data_word(YEAR);
#if TRIAL_WATCHDOG
    pthread_mutex_unlock(&progress_lock);
#endif
}

void ai_trial_program_start(void)
{
    wall_start = last_progress = wall_now();
    set_data_byte(QUIT_REQUESTED, 1);       /* (as the option -d: the computer plays every nation) */
    set_data_word(WAIT_TIMES_OUT, 1);
    if (ai_strategy_setup() < 0) {
        fprintf(stderr, "trial: bad strategy settings\n");
        machine_exit(2);
    }
    make_settings_json();
#if TRIAL_WATCHDOG
    pthread_t thread;
    if (pthread_create(&thread, NULL, watchdog, NULL) == 0)
        pthread_detach(thread);
#endif
}

/* ---- JSON ---- */

typedef struct {
    char *text;
    size_t length, size;
} Buffer;

static void put(Buffer *b, const char *format, ...)
{
    va_list args;
    for (;;) {
        size_t room = b->size - b->length;
        va_start(args, format);
        int n = b->text ? vsnprintf(b->text + b->length, room, format, args) : -1;
        va_end(args);
        if (b->text && n >= 0 && (size_t)n < room) {
            b->length += (size_t)n;
            return;
        }
        b->size = b->size ? b->size * 2 : 8192;
        if (n >= 0 && b->size < b->length + (size_t)n + 1)
            b->size = b->length + (size_t)n + 1024;
        b->text = realloc(b->text, b->size);
        if (!b->text) {
            fprintf(stderr, "trial: out of memory\n");
            machine_exit(1);
        }
    }
}

/* A string from the game's memory, quoted. */
static void put_game_string(Buffer *b, uint16_t offset, int most)
{
    put(b, "\"");
    for (int i = 0; i < most; i++) {
        uint8_t c = data_byte((uint16_t)(offset + i));
        if (!c)
            break;
        if (c == '"' || c == '\\')
            put(b, "\\%c", c);
        else if (c < 0x20 || c >= 0x7f)
            put(b, "?");
        else
            put(b, "%c", c);
    }
    put(b, "\"");
}

static int write_file(const char *name, const char *text, size_t length)
{
    char path[600];
    path_in_out(path, sizeof path, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "trial: cannot write %s\n", path);
        return -1;
    }
    fwrite(text, 1, length, f);
    fclose(f);
    return 0;
}

/* ---- the game's state ---- */

typedef struct {
    int colonies, colonists, experts, free_colonists, servants, criminals, converts;
    int units[UNIT_TYPE_COUNT];
    int land_units, ships, military, warships, artillery, in_europe;
    int32_t gold;
    int score, tax, rebels, fathers, tiles, missions, villages_burned;
} NationState;

/* events counted as they come */
static struct {
    int attacks_won, attacks_lost, defences_won, defences_lost;
    int won_vs_europeans, lost_vs_europeans, won_vs_natives, lost_vs_natives;
    int wars_started, taxes_refused, independence_turn, independence_year, peak_colonies, peak_colonists;
} events[NATIONS];
static uint8_t at_war[NATIONS][NATIONS];

static int is_military(int type)
{
    return type == SOLDIER || type == DRAGOON || type == ARTILLERY || type == REGULAR || type == CONTINENTAL_CAVALRY ||
           type == CAVALRY || type == CONTINENTAL_ARMY;
}

/* The game's own score (report_score) of a nation: it scores the human player's, PLAYER_NATION. */
/* The data segment is put back as it was afterwards (the colony it selected, its locals...): the
 * trial only looks, the game goes on as it would have. */
static int nation_score(int nation)
{
    static uint8_t kept[0x10000];
    uint8_t *segment = mem + ((uint32_t)DS << 4);
    memcpy(kept, segment, sizeof kept);
    set_data_word(PLAYER_NATION, (uint16_t)nation);
    int score = (int16_t)c_report_score(0);
    memcpy(segment, kept, sizeof kept);
    return score;
}

/* Who holds a tile: a European nation (0-3) within a colony's radius (the nearest colony's), the
 * natives ('n': within two tiles of a village), or nobody (-1). */
static int8_t *owners;
static int owners_width, owners_height;

static void compute_owners(void)
{
    int width = (int16_t)data_word(MAP_WIDTH), height = (int16_t)data_word(MAP_HEIGHT);
    if (width <= 0 || height <= 0 || width > 256 || height > 256)
        width = height = 0;
    free(owners);
    owners = malloc((size_t)(width * height) + 1);
    owners_width = width;
    owners_height = height;
    unsigned char *distance = malloc((size_t)(width * height) + 1);
    for (int i = 0; i < width * height; i++) {
        owners[i] = -1;
        distance[i] = 255;
    }
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
        int vx = data_byte(record), vy = data_byte((uint16_t)(record + 1));
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int x = vx + dx, y = vy + dy;
                if (x < 0 || y < 0 || x >= width || y >= height || c_map_is_water((int16_t)x, (int16_t)y))
                    continue;
                owners[y * width + x] = 'n';
            }
    }
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        int nation = data_byte((uint16_t)(record + COLONY_NATION));
        if (nation >= NATIONS)
            continue;
        int cx = data_byte(record), cy = data_byte((uint16_t)(record + 1));
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int x = cx + dx, y = cy + dy;
                if (x < 0 || y < 0 || x >= width || y >= height || c_map_is_water((int16_t)x, (int16_t)y))
                    continue;
                int d = abs(dx) + abs(dy);
                if (owners[y * width + x] >= 0 && owners[y * width + x] < NATIONS && distance[y * width + x] <= d)
                    continue;
                owners[y * width + x] = (int8_t)nation;
                distance[y * width + x] = (unsigned char)d;
            }
    }
    free(distance);
}

static void gather(NationState *state, int with_score)
{
    memset(state, 0, sizeof(NationState) * NATIONS);
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        int nation = data_byte((uint16_t)(record + COLONY_NATION));
        if (nation >= NATIONS)
            continue;
        NationState *s = &state[nation];
        s->colonies++;
        int people = (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION));
        for (int k = 0; k < people && k < 32; k++) {
            int specialty = data_byte((uint16_t)(record + COLONY_SPECIALTIES + k));
            s->colonists++;
            if (specialty == INDENTURED_SERVANT)
                s->servants++;
            else if (specialty == PETTY_CRIMINAL)
                s->criminals++;
            else if (specialty == INDIAN_CONVERT)
                s->converts++;
            else if (specialty == FREE_COLONIST || specialty >= NO_SPECIALTY)
                s->free_colonists++;
            else
                s->experts++;
        }
    }
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        int nation = unit_nation_of(unit), type = unit_type_of(unit);
        if (nation >= NATIONS || type >= UNIT_TYPE_COUNT)
            continue;
        NationState *s = &state[nation];
        s->units[type]++;
        if (is_ship_type((uint8_t)type)) {
            s->ships++;
            if (unit_type_byte((uint8_t)type, UNIT_TYPE_ATTACK))
                s->warships++;
        } else {
            s->land_units++;
            if (is_military(type))
                s->military++;
            if (unit_byte(unit, UNIT_SPECIALTY) == INDIAN_CONVERT)
                s->converts++;
        }
        if (type == ARTILLERY)
            s->artillery++;
        if ((int8_t)unit_byte(unit, UNIT_X) < 0)
            s->in_europe++;
    }
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        int8_t mission = (int8_t)data_byte((uint16_t)(VILLAGES + village * VILLAGE_SIZE + VILLAGE_MISSION));
        if (mission >= 0 && (mission & 0x0f) < NATIONS)
            state[mission & 0x0f].missions++;
    }
    compute_owners();
    for (int i = 0; i < owners_width * owners_height; i++)
        if (owners[i] >= 0 && owners[i] < NATIONS)
            state[(int)owners[i]].tiles++;
    for (int nation = 0; nation < NATIONS; nation++) {
        NationState *s = &state[nation];
        uint16_t record = nation_record((int16_t)nation);
        s->gold = data_long((uint16_t)(record + EUROPEAN_NATION_GOLD));
        s->tax = (int8_t)data_byte((uint16_t)(record + EUROPEAN_NATION_TAX_RATE));
        s->rebels = data_byte((uint16_t)(record + EUROPEAN_NATION_REBEL_PERCENT));
        s->fathers = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_COUNT));
        s->villages_burned = data_byte((uint16_t)(record + EUROPEAN_NATION_VILLAGES_BURNED));
        s->score = with_score ? nation_score(nation) : 0;
        if (s->colonies > events[nation].peak_colonies)
            events[nation].peak_colonies = s->colonies;
        if (s->colonists > events[nation].peak_colonists)
            events[nation].peak_colonists = s->colonists;
    }
}

/* ---- the timeline ---- */

typedef struct {
    int turn, year, season;
    struct { int colonies, colonists, land_units, ships, military; int32_t gold; int score, rebels, fathers, tiles; } n[NATIONS];
} TimelineEntry;
static TimelineEntry timeline[TIMELINE_MAX];
static int timeline_count;

static void timeline_add(void)
{
    if (timeline_count >= TIMELINE_MAX)
        return;
    NationState state[NATIONS];
    gather(state, 1);
    TimelineEntry *e = &timeline[timeline_count++];
    e->turn = (int16_t)data_word(TURN);
    e->year = (int16_t)data_word(YEAR);
    e->season = (int16_t)data_word(SEASON);
    for (int nation = 0; nation < NATIONS; nation++) {
        e->n[nation].colonies = state[nation].colonies;
        e->n[nation].colonists = state[nation].colonists;
        e->n[nation].land_units = state[nation].land_units;
        e->n[nation].ships = state[nation].ships;
        e->n[nation].military = state[nation].military;
        e->n[nation].gold = state[nation].gold;
        e->n[nation].score = state[nation].score;
        e->n[nation].rebels = state[nation].rebels;
        e->n[nation].fathers = state[nation].fathers;
        e->n[nation].tiles = state[nation].tiles;
    }
}

static void write_timeline(void)
{
    Buffer csv = {0}, json = {0};
    put(&csv, "turn,year,season");
    for (int nation = 0; nation < NATIONS; nation++) {
        const char *n = ai_strategy_nation_name(nation);
        put(&csv, ",%s_colonies,%s_colonists,%s_land_units,%s_ships,%s_military,%s_gold,%s_score,%s_rebels,"
                  "%s_fathers,%s_tiles", n, n, n, n, n, n, n, n, n, n);
    }
    put(&csv, "\n");
    put(&json, "[\n");
    for (int i = 0; i < timeline_count; i++) {
        TimelineEntry *e = &timeline[i];
        put(&csv, "%d,%d,%d", e->turn, e->year, e->season);
        put(&json, "  {\"turn\": %d, \"year\": %d, \"season\": %d, \"nations\": {", e->turn, e->year, e->season);
        for (int nation = 0; nation < NATIONS; nation++) {
            put(&csv, ",%d,%d,%d,%d,%d,%ld,%d,%d,%d,%d", e->n[nation].colonies, e->n[nation].colonists,
                e->n[nation].land_units, e->n[nation].ships, e->n[nation].military, (long)e->n[nation].gold,
                e->n[nation].score, e->n[nation].rebels, e->n[nation].fathers, e->n[nation].tiles);
            put(&json, "%s\"%s\": {\"colonies\": %d, \"colonists\": %d, \"land_units\": %d, \"ships\": %d, "
                       "\"military\": %d, \"gold\": %ld, \"score\": %d, \"rebels\": %d, \"fathers\": %d, \"tiles\": %d}",
                nation ? ", " : "", ai_strategy_nation_name(nation), e->n[nation].colonies, e->n[nation].colonists,
                e->n[nation].land_units, e->n[nation].ships, e->n[nation].military, (long)e->n[nation].gold,
                e->n[nation].score, e->n[nation].rebels, e->n[nation].fathers, e->n[nation].tiles);
        }
        put(&csv, "\n");
        put(&json, "}}%s\n", i + 1 < timeline_count ? "," : "");
    }
    put(&json, "]\n");
    write_file("timeline.csv", csv.text, csv.length);
    write_file("timeline.json", json.text, json.length);
    free(csv.text);
    free(json.text);
}

/* ---- the map ---- */

static char terrain_code(int16_t x, int16_t y)
{
    unsigned type = c_map_terrain_type(x, y);
    if (type == TERRAIN_OCEAN)
        return '~';
    if (type == TERRAIN_SEA_LANE)
        return '=';
    if (type == TERRAIN_MOUNTAINS)
        return '^';
    if (type == TERRAIN_HILLS)
        return 'h';
    if (type == TERRAIN_ARCTIC)
        return '*';
    if (type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC)
        return (char)('A' + (type & 7));
    return (char)('a' + (type & 7));
}

static void write_map(void)
{
    compute_owners();
    Buffer b = {0};
    put(&b, "{\n  \"width\": %d,\n  \"height\": %d,\n", owners_width, owners_height);
    put(&b, "  \"legend\": {\"terrain\": \"~ ocean, = sea lane, ^ mountains, h hills, * arctic, a-h open land "
            "(tundra, desert, plains, prairie, grassland, savannah, marsh, swamp), A-H the same forested\", "
            "\"owner\": \". nobody, 0-3 a European nation (england, france, spain, netherlands), n natives\"},\n");
    put(&b, "  \"terrain\": [\n");
    for (int y = 0; y < owners_height; y++) {
        put(&b, "    \"");
        for (int x = 0; x < owners_width; x++)
            put(&b, "%c", terrain_code((int16_t)x, (int16_t)y));
        put(&b, "\"%s\n", y + 1 < owners_height ? "," : "");
    }
    put(&b, "  ],\n  \"owner\": [\n");
    for (int y = 0; y < owners_height; y++) {
        put(&b, "    \"");
        for (int x = 0; x < owners_width; x++) {
            int o = owners[y * owners_width + x];
            put(&b, "%c", o < 0 ? '.' : o < NATIONS ? '0' + o : 'n');
        }
        put(&b, "\"%s\n", y + 1 < owners_height ? "," : "");
    }
    put(&b, "  ],\n  \"colonies\": [\n");
    int first = 1;
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        int nation = data_byte((uint16_t)(record + COLONY_NATION));
        if (nation >= NATIONS)
            continue;
        put(&b, "%s    {\"name\": ", first ? "" : ",\n");
        put_game_string(&b, (uint16_t)(record + COLONY_NAME), 24);
        put(&b, ", \"nation\": %d, \"x\": %d, \"y\": %d, \"population\": %d, \"coastal\": %s}", nation,
            data_byte(record), data_byte((uint16_t)(record + 1)), (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION)),
            (data_byte((uint16_t)(record + COLONY_FLAGS)) & COLONY_FLAG_COASTAL) ? "true" : "false");
        first = 0;
    }
    put(&b, "\n  ],\n  \"villages\": [\n");
    for (int16_t village = 0; village < (int16_t)data_word(VILLAGE_COUNT); village++) {
        uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
        int8_t mission = (int8_t)data_byte((uint16_t)(record + VILLAGE_MISSION));
        put(&b, "    {\"x\": %d, \"y\": %d, \"tribe\": %d, \"capital\": %s, \"population\": %d, \"mission\": %d}%s\n",
            data_byte(record), data_byte((uint16_t)(record + 1)), data_byte((uint16_t)(record + VILLAGE_NATION)) - 4,
            (data_byte((uint16_t)(record + VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL) ? "true" : "false",
            data_byte((uint16_t)(record + VILLAGE_POPULATION)), mission >= 0 ? (mission & 0x0f) : -1,
            village + 1 < (int16_t)data_word(VILLAGE_COUNT) ? "," : "");
    }
    put(&b, "  ]\n}\n");
    write_file("map.json", b.text, b.length);
    free(b.text);
}

/* ---- the report ---- */

static void make_settings_json(void)
{
    Buffer b = {0};
    put(&b, "  \"settings\": {\"difficulty\": %d, \"end_year\": %d, \"turn_cap\": %d, \"timeline_every\": %d, "
            "\"watchdog_seconds\": %d, \"succession\": %s, \"fixes\": \"%s\", \"strategies\": \"%s\", \"knobs\": \"%s\"},\n",
        difficulty, end_year, turn_cap, timeline_every, watchdog_seconds, ai_trial_skips_succession() ? "false" : "true",
        getenv("RECOL_FIXES") ? getenv("RECOL_FIXES") : "all",
        getenv("RECOL_AI_STRATEGY") ? getenv("RECOL_AI_STRATEGY") : "",
        getenv("RECOL_AI_KNOBS") ? getenv("RECOL_AI_KNOBS") : "");
    put(&b, "  \"strategies\": {");
    for (int nation = 0; nation < NATIONS; nation++) {
        const AiStrategy *strategy = ai_strategy_of(nation);
        put(&b, "%s\"%s\": {\"strategy\": \"%s\", \"knobs\": {", nation ? ", " : "", ai_strategy_nation_name(nation),
            strategy->name);
        for (int k = 0; k < AI_KNOB_COUNT; k++) {
            int value = ai_strategies_enabled() ? ai_knob(nation, (AiKnob)k) : ai_knob_info[k].default_value;
            if (value == AI_KNOB_KEEP)
                put(&b, "%s\"%s\": null", k ? ", " : "", ai_knob_info[k].name);
            else
                put(&b, "%s\"%s\": %d", k ? ", " : "", ai_knob_info[k].name, value);
        }
        put(&b, "}}");
    }
    put(&b, "}");
    snprintf(settings_json, sizeof settings_json, "%s", b.text);
    free(b.text);
}

static int ranks_of(const NationState *state, int nation)
{
    int rank = 1;
    for (int other = 0; other < NATIONS; other++)
        if (state[other].score > state[nation].score)
            rank++;
    return rank;
}

static void write_results(const char *reason, const char *error)
{
    NationState state[NATIONS];
    gather(state, 1);
    Buffer b = {0};
    put(&b, "{\n  \"game_id\": \"%s\",\n  \"seed\": %ld,\n", game_id, seed);
    put(&b, "  \"ended\": \"%s\",\n", reason);
    if (error)
        put(&b, "  \"error\": \"%s\",\n", error);
    put(&b, "  \"start_year\": 1492,\n  \"start_turn\": 0,\n");
    put(&b, "  \"end_year\": %d,\n  \"end_season\": \"%s\",\n  \"end_turn\": %d,\n", (int16_t)data_word(YEAR),
        data_word(SEASON) ? "autumn" : "spring", (int16_t)data_word(TURN));
    put(&b, "  \"wall_seconds\": %.1f,\n", wall_now() - wall_start);
    put(&b, "  \"difficulty\": %d,\n  \"player_nation\": \"%s\",\n", data_byte(DIFFICULTY),
        ai_strategy_nation_name((int16_t)data_word(PLAYER_NATION)));
    put(&b, "  \"map\": {\"width\": %d, \"height\": %d, \"villages_left\": %d, \"colonies\": %d, \"units\": %d},\n",
        (int16_t)data_word(MAP_WIDTH), (int16_t)data_word(MAP_HEIGHT), (int16_t)data_word(VILLAGE_COUNT),
        (int16_t)data_word(COLONY_COUNT), (int16_t)data_word(UNIT_COUNT));
    put(&b, "%s,\n", settings_json);
    put(&b, "  \"nations\": {\n");
    for (int nation = 0; nation < NATIONS; nation++) {
        NationState *s = &state[nation];
        uint16_t record = nation_record((int16_t)nation);
        const AiStrategy *strategy = ai_strategy_of(nation);
        put(&b, "    \"%s\": {\n", ai_strategy_nation_name(nation));
        put(&b, "      \"title\": \"%s\",\n      \"strategy\": \"%s\",\n", nation_titles[nation], strategy->name);
        put(&b, "      \"knobs\": {");
        for (int k = 0; k < AI_KNOB_COUNT; k++) {
            int value = ai_strategies_enabled() ? ai_knob(nation, (AiKnob)k) : ai_knob_info[k].default_value;
            if (value == AI_KNOB_KEEP)
                put(&b, "%s\"%s\": null", k ? ", " : "", ai_knob_info[k].name);
            else
                put(&b, "%s\"%s\": %d", k ? ", " : "", ai_knob_info[k].name, value);
        }
        put(&b, "},\n      \"leader_traits\": {\"aggression\": %d, \"expansion\": %d, \"militarism\": %d},\n",
            (int8_t)data_byte((uint16_t)(LEADER_TRAITS + nation * 3 + LEADER_AGGRESSION)),
            (int8_t)data_byte((uint16_t)(LEADER_TRAITS + nation * 3 + LEADER_EXPANSION)),
            (int8_t)data_byte((uint16_t)(LEADER_TRAITS + nation * 3 + LEADER_MILITARISM)));
        put(&b, "      \"score\": %d,\n      \"rank\": %d,\n", s->score, ranks_of(state, nation));
        put(&b, "      \"colonies\": %d,\n      \"peak_colonies\": %d,\n", s->colonies, events[nation].peak_colonies);
        put(&b, "      \"colonists\": %d,\n      \"peak_colonists\": %d,\n", s->colonists, events[nation].peak_colonists);
        put(&b, "      \"colonists_by_type\": {\"experts\": %d, \"free\": %d, \"servants\": %d, \"criminals\": %d, "
                "\"converts\": %d},\n", s->experts, s->free_colonists, s->servants, s->criminals,
            s->colonists - s->experts - s->free_colonists - s->servants - s->criminals);
        put(&b, "      \"units\": {");
        for (int t = 0, first = 1; t < UNIT_TYPE_COUNT; t++)
            if (s->units[t]) {
                put(&b, "%s\"%s\": %d", first ? "" : ", ", unit_names[t], s->units[t]);
                first = 0;
            }
        put(&b, "},\n");
        put(&b, "      \"land_units\": %d,\n      \"military_units\": %d,\n      \"artillery\": %d,\n", s->land_units,
            s->military, s->artillery);
        put(&b, "      \"ships\": %d,\n      \"warships\": %d,\n      \"units_in_europe\": %d,\n", s->ships, s->warships,
            s->in_europe);
        put(&b, "      \"tiles_held\": %d,\n", s->tiles);
        put(&b, "      \"gold\": %ld,\n      \"tax_rate\": %d,\n", (long)s->gold, s->tax);
        put(&b, "      \"rebel_percent\": %d,\n      \"tory_percent\": %d,\n", s->rebels, 100 - s->rebels);
        put(&b, "      \"founding_fathers\": %d,\n", s->fathers);
        put(&b, "      \"liberty_bells\": %d,\n", (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_BELLS)));
        /* Europe's market: per cargo the gold (sales after tax less purchases) and the amount (sold
         * less bought); the custom houses' sales after tax */
        int32_t custom_house = data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_INCOME)), balance = 0;
        int32_t sold = 0, revenue = 0;
        Buffer by_cargo = {0};
        put(&by_cargo, "{");
        for (int cargo = 0; cargo < CARGO_COUNT; cargo++) {
            int32_t volume = data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_VOLUME + 4 * cargo));
            int32_t gold = data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_GOLD + 4 * cargo));
            balance += gold;
            if (gold > 0)
                revenue += gold;
            if (volume > 0)
                sold += volume;
            put(&by_cargo, "%s\"%s\": %ld", cargo ? ", " : "", cargo_names[cargo], (long)volume);
        }
        put(&by_cargo, "}");
        put(&b, "      \"trade_revenue\": %ld,\n      \"trade_balance\": %ld,\n      \"goods_sold\": %ld,\n"
                "      \"custom_house_income\": %ld,\n", (long)revenue, (long)balance, (long)sold, (long)custom_house);
        put(&b, "      \"trade_volume_by_cargo\": %s,\n", by_cargo.text);
        free(by_cargo.text);
        uint16_t boycotts = data_word((uint16_t)(record + EUROPEAN_NATION_BOYCOTTS));
        put(&b, "      \"boycotts\": [");
        for (int cargo = 0, first = 1; cargo < CARGO_COUNT; cargo++)
            if (boycotts & (1u << cargo)) {
                put(&b, "%s\"%s\"", first ? "" : ", ", cargo_names[cargo]);
                first = 0;
            }
        put(&b, "],\n      \"taxes_refused\": %d,\n", events[nation].taxes_refused);
        put(&b, "      \"wars_started\": %d,\n      \"at_war_with\": [", events[nation].wars_started);
        for (int other = 0, first = 1; other < NATIONS; other++)
            if (other != nation && at_war[nation][other]) {
                put(&b, "%s\"%s\"", first ? "" : ", ", ai_strategy_nation_name(other));
                first = 0;
            }
        put(&b, "],\n");
        put(&b, "      \"battles\": {\"attacks_won\": %d, \"attacks_lost\": %d, \"defences_won\": %d, "
                "\"defences_lost\": %d, \"won_vs_europeans\": %d, \"lost_vs_europeans\": %d, \"won_vs_natives\": %d, "
                "\"lost_vs_natives\": %d},\n", events[nation].attacks_won, events[nation].attacks_lost,
            events[nation].defences_won, events[nation].defences_lost, events[nation].won_vs_europeans,
            events[nation].lost_vs_europeans, events[nation].won_vs_natives, events[nation].lost_vs_natives);
        put(&b, "      \"villages_burned\": %d,\n      \"missions\": %d,\n      \"converts\": %d,\n",
            s->villages_burned, s->missions, s->converts);
        int independent = (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR) != 0;
        put(&b, "      \"independence\": {\"granted\": %s, \"turn\": %d, \"year\": %d},\n", independent ? "true" : "false",
            independent ? events[nation].independence_turn : -1, independent ? events[nation].independence_year : -1);
        put(&b, "      \"eliminated\": %s,\n", s->colonies == 0 && s->land_units == 0 && s->ships == 0 ? "true" : "false");
        put(&b, "      \"colony_list\": [");
        for (int16_t colony = 0, first = 1; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            uint16_t c = (uint16_t)(COLONIES + colony * COLONY_SIZE);
            if (data_byte((uint16_t)(c + COLONY_NATION)) != nation)
                continue;
            put(&b, "%s{\"name\": ", first ? "" : ", ");
            put_game_string(&b, (uint16_t)(c + COLONY_NAME), 24);
            put(&b, ", \"x\": %d, \"y\": %d, \"population\": %d}", data_byte(c), data_byte((uint16_t)(c + 1)),
                (int8_t)data_byte((uint16_t)(c + COLONY_POPULATION)));
            first = 0;
        }
        put(&b, "]\n    }%s\n", nation + 1 < NATIONS ? "," : "");
    }
    put(&b, "  }\n}\n");
    write_file("results.json", b.text, b.length);
    free(b.text);
}

static int finished;

static void finish(const char *reason, const char *error)
{
    if (finished)
        return;
    finished = 1;
    progress();
    int16_t turn = (int16_t)data_word(TURN);
    if (!timeline_count || timeline[timeline_count - 1].turn != turn)
        timeline_add();
    write_timeline();
    write_map();
    write_results(reason, error);
    fprintf(stderr, "trial: %s at turn %d (%d %s), %.1f s\n", reason, turn, (int16_t)data_word(YEAR),
            data_word(SEASON) ? "autumn" : "spring", wall_now() - wall_start);
    machine_exit(0);
}

/* ---- the game ---- */

static void update_wars(void)
{
    for (int nation = 0; nation < NATIONS; nation++)
        for (int other = 0; other < NATIONS; other++) {
            if (other == nation)
                continue;
            uint16_t relation = c_nation_relation((int16_t)nation, (int16_t)other);
            int war = (relation & (RELATION_MET | RELATION_PEACE)) == RELATION_MET;
            if (war && !at_war[nation][other])
                events[nation].wars_started++;
            at_war[nation][other] = (uint8_t)war;
        }
}

void ai_trial_game_started(void)
{
    make_settings_json();
    /* (no saved game each turn: nothing written into the game's folder) */
    set_data_byte(HEADER_FLAGS_HIGH, (uint8_t)(data_byte(HEADER_FLAGS_HIGH) & ~HEADER_AUTOSAVE));
    for (int nation = 0; nation < NATIONS; nation++) {
        events[nation].independence_turn = events[nation].independence_year = -1;
        /* (the personality knobs from the start: the first turns' colonies too) */
        ai_strategy_turn_begin(nation);
    }
    progress();
    fprintf(stderr, "trial: %s: seed %ld, difficulty %d, to %s %d, the player's nation %s\n", game_id, seed,
            difficulty, turn_cap ? "turn" : "year", turn_cap ? turn_cap : end_year,
            ai_strategy_nation_name((int16_t)data_word(PLAYER_NATION)));
    for (int nation = 0; nation < NATIONS; nation++)
        fprintf(stderr, "trial: %s plays %s\n", ai_strategy_nation_name(nation), ai_strategy_of(nation)->name);
    timeline_add();
}

void ai_trial_round_end(void)
{
    int16_t turn = (int16_t)data_word(TURN), year = (int16_t)data_word(YEAR);
#if TRIAL_WATCHDOG
    /* (tests/ai_trials_test.py: a game that stops making progress at this turn, for the watchdog) */
    if (turn == env_int("RECOL_AI_TEST_STALL", -1, -1, 100000))
        for (;;)
            sleep(1);
#endif
    progress();
    update_wars();
    colony_turn_independence_grants();
    int independent = 0, gone = 0;
    for (int nation = 0; nation < NATIONS; nation++) {
        uint16_t record = nation_record((int16_t)nation);
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR) {
            independent++;
            if (events[nation].independence_turn < 0) {
                events[nation].independence_turn = turn;
                events[nation].independence_year = year;
                fprintf(stderr, "trial: %s granted independence in %d\n", ai_strategy_nation_name(nation), year);
            }
        }
    }
    if (turn % timeline_every == 0)
        timeline_add();
    if (turn % 20 == 0) {
        const TimelineEntry *e = timeline_count ? &timeline[timeline_count - 1] : NULL;
        fprintf(stderr, "trial: turn %d, %d, %.0f s", turn, year, wall_now() - wall_start);
        if (e && e->turn == turn)
            for (int nation = 0; nation < NATIONS; nation++)
                fprintf(stderr, "; %s %d col %d pop %ld gold", ai_strategy_nation_name(nation), e->n[nation].colonies,
                        e->n[nation].colonists, (long)e->n[nation].gold);
        fprintf(stderr, "\n");
    }
    if (year >= 1600) {
        for (int16_t nation = 0; nation < NATIONS; nation++) {
            int any = 0;
            for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT) && !any; colony++)
                any = colony_byte(colony, COLONY_NATION) == (uint8_t)nation;
            if (!any)
                gone++;
        }
    }
    if (turn_cap && turn >= turn_cap)
        finish("turn_cap", NULL);
    if (!turn_cap && year >= end_year)
        finish(end_year >= 1850 ? "year_1850" : "end_year", NULL);
    if (independent + gone >= NATIONS && independent > 0)
        finish("all_independent", NULL);
    if (gone >= NATIONS)
        finish("no_colonies", NULL);
}

void ai_trial_game_ended(void)
{
    finish("game_over", NULL);
}

void ai_trial_note_battle(int attacker, int defender, int attacker_won)
{
    if (!ai_trial_active())
        return;
    if (attacker >= 0 && attacker < NATIONS) {
        if (attacker_won)
            events[attacker].attacks_won++;
        else
            events[attacker].attacks_lost++;
        if (defender >= NATIONS) {
            if (attacker_won)
                events[attacker].won_vs_natives++;
            else
                events[attacker].lost_vs_natives++;
        } else if (attacker_won)
            events[attacker].won_vs_europeans++;
        else
            events[attacker].lost_vs_europeans++;
    }
    if (defender >= 0 && defender < NATIONS) {
        if (attacker_won)
            events[defender].defences_lost++;
        else
            events[defender].defences_won++;
        if (attacker >= NATIONS) {
            if (attacker_won)
                events[defender].lost_vs_natives++;
            else
                events[defender].won_vs_natives++;
        } else if (attacker_won)
            events[defender].lost_vs_europeans++;
        else
            events[defender].won_vs_europeans++;
    }
}

void ai_trial_note_tax_refused(int nation, int cargo)
{
    if (!ai_trial_active() || nation < 0 || nation >= NATIONS)
        return;
    events[nation].taxes_refused++;
    fprintf(stderr, "trial: %s refused a tax rise: %s boycotted\n", ai_strategy_nation_name(nation),
            cargo >= 0 && cargo < CARGO_COUNT ? cargo_names[cargo] : "?");
}
