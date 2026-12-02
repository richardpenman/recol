/* The fifth sound driver: the game's music and sound effects played from files (docs/ASSETS.md),
 * for a game without the original's drivers: when the game folder has no *SOUND.COL at all (no
 * Colonization: the standalone build on the free asset pack and FreeCol's files), or with
 * RECOL_MUSIC=files. (With Colonization's drivers there, a missing one, as the sound card "none"
 * chosen asks for, NSOUND.COL, means silence, as in the original.) With the player's Colonization the
 * original's drivers (adlib_driver.c ...) play as before and this one is never loaded.
 *
 * DOS's "load overlay" (src/dos/dos.c) loads it in place of the driver's file: a header like the
 * drivers' (sound_driver_load and sound_driver_link read it: the entries' segment and offsets,
 * the size) in the memory DOS gives the driver, and calls to its five entries come here
 * (sound_c_driver_call, as for the other drivers in C). The game's commands (sound_command,
 * music_update: src/game/sound.c, screen_effects.c) are the AdLib driver's:
 *
 *   0 reset, 1 all end (the game's "next track": the piece ends, music_update starts another),
 *   2 music fades out, 3 music ends, 4 effects fade out, 5 effects end, 6 pause, 7 resume,
 *   8 is music playing? (music_update starts the next piece when not),
 *   0x20-0x3f and 0x8020-0x8026 a piece of music, 0x40-0x5d a sound effect.
 *
 * A piece or an effect is a file, found through the layers (custom folder, game folder, FreeCol's
 * files, the pack: plat_layer_dirs), in each layer:
 *   sound/music/NN.ogg (or .wav), NN the command in upper-case hexadecimal ("24", "8020");
 *   else sound/music.txt's line for NN: "NN FILE [loop]", FILE in sound/music/ of that layer;
 * and the same with sound/effects/ and sound/effects.txt. A layer's file comes before a lower
 * layer's list, so a single NN.ogg in the custom folder replaces one piece. No file: silence
 * (the game then goes on to its next piece). The music is one stream, played once unless its
 * line says "loop"; up to five effects play at once. RECOL_TRACE_MUSIC=1 prints the commands.
 *
 * In the browser the music's files are fetched when first played (plat_file_fetch: a list's file
 * its folder's remote.txt names, tools/freecol_web.py): the piece is then "pending", playing for
 * command 8 so that the game waits for it rather than asking for another, and starts once its
 * file has arrived (checked at each command and tick: the game never waits for it); a failed fetch
 * is silence, as no file. */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/platform.h"
#include "sound_c_driver.h"

enum {
    ENTRY_INIT = 0x10,          /* the entries' offsets in the header (any not in the others) */
    ENTRY_COMMAND,
    ENTRY_SHUTDOWN,
    ENTRY_TICK,
    ENTRY_SERVICE,
    HEADER_SIZE = 0x100,        /* the driver's memory: its header only */
    MUSIC_PIECE = 0x40,         /* word in it: the count of the pieces started (0: none). The
                                   checks (RECOL_VERIFY) run a call twice from the same memory,
                                   while the stream is the host's: command 8 says a piece plays
                                   only if the stream is the one this word counts, so both runs
                                   get the same answer, and write the same count */
    MUSIC_STREAM = 0,           /* the platform's streams: the music, then the effects' */
    EFFECT_STREAMS = PLAT_STREAMS - 1,
    MUSIC_VOLUME = 176,         /* (of 256: the files are mixed with nothing else, but the music
                                   under the effects) */
    EFFECT_VOLUME = 232,
    STOP_FADE_MS = 120,         /* a piece stopped: a short fade, no click */
    FADE_MS = 2000,             /* commands 2 and 4 */
};

static int trace = -1;
static uint16_t stream_piece;   /* the MUSIC_PIECE count of the piece the music stream plays */
static struct {                 /* a piece whose file is being fetched (the browser) */
    uint16_t piece;             /* its MUSIC_PIECE count (0: none) */
    unsigned code;
    int loop, paused;
    char path[1400];
} pending;
static int next_effect;

static void tracef(const char *format, unsigned code, const char *path)
{
    if (trace < 0)
        trace = getenv("RECOL_TRACE_MUSIC") != NULL;
    if (trace) {
        fprintf(stderr, "files_driver: ");
        fprintf(stderr, format, code, path);
        fprintf(stderr, "\n");
    }
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

/* The line for `code` in a list (sound/music.txt, sound/effects.txt): its file and whether it loops. */
static int list_entry(const char *list, unsigned code, char *file, size_t size, int *loop)
{
    FILE *f = fopen(list, "r");
    if (!f)
        return 0;
    char line[512];
    int found = 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#');
        if (hash)
            *hash = 0;
        char number[16], name[256], mode[16] = "";
        int n = sscanf(line, "%15s %255s %15s", number, name, mode);
        if (n < 2)
            continue;
        char *end;
        unsigned long value = strtoul(number, &end, 16);
        if (*end || value != code)
            continue;
        snprintf(file, size, "%s", name);
        *loop = n == 3 && strcmp(mode, "loop") == 0;
        found = 1;
    }
    fclose(f);
    return found;
}

/* The commands found to have no file, music's and effects': without music of its own the game asks
 * for another piece at each "is a piece playing?" (many times a second), so each is looked for
 * once (and traced once). A file being fetched (the browser) is found, not missing. */
static uint8_t missing[2][512];

static uint8_t *missing_flag(const char *kind, unsigned code)
{
    return &missing[kind[0] == 'e'][(code & 0xff) | (code & 0x8000 ? 0x100 : 0)];
}

/* The file of a piece of music or an effect (kind "music" or "effects"), through the layers. */
static int find_sound(const char *kind, unsigned code, char *path, size_t size, int *loop)
{
    if (*missing_flag(kind, code))
        return -1;
    const char *dirs[4];
    int layers = plat_layer_dirs(dirs);
    for (int i = 0; i < layers; i++) {
        static const char *const forms[] = {"%s/sound/%s/%0*X.ogg", "%s/sound/%s/%0*X.wav", "%s/sound/%s/%0*x.ogg",
                                            "%s/sound/%s/%0*x.wav"};
        for (int j = 0; j < 4; j++) {
            snprintf(path, size, forms[j], dirs[i], kind, code > 0xff ? 4 : 2, code);
            if (file_exists(path)) {
                *loop = 0;
                return 1;
            }
        }
        char list[1200], file[256];
        snprintf(list, sizeof list, "%s/sound/%s.txt", dirs[i], kind);
        if (list_entry(list, code, file, sizeof file, loop)) {
            snprintf(path, size, "%s/sound/%s/%s", dirs[i], kind, file);
            if (plat_file_fetch(path) >= 0)     /* (there, or being fetched: the browser) */
                return 1;
        }
    }
    *missing_flag(kind, code) = 1;
    return 0;
}

static void music_play(unsigned code)
{
    char path[1400];
    int loop = 0;
    plat_stream_stop(MUSIC_STREAM, 0);
    uint16_t piece = (uint16_t)(cw(MUSIC_PIECE) + 1);
    if (!piece)
        piece = 1;
    set_cw(MUSIC_PIECE, piece);
    stream_piece = 0;
    pending.piece = 0;
    int found = find_sound("music", code, path, sizeof path, &loop);
    if (found <= 0) {
        if (found == 0)
            tracef("music %04x: no file", code, "");
        return;
    }
    if (plat_file_fetch(path) == 0) {
        pending.piece = piece;
        pending.code = code;
        pending.loop = loop;
        pending.paused = 0;
        snprintf(pending.path, sizeof pending.path, "%s", path);
        tracef("music %04x: %s being fetched", code, path);
        return;
    }
    int ok = plat_stream_play(MUSIC_STREAM, path, loop, MUSIC_VOLUME);
    if (ok)
        stream_piece = piece;
    tracef(ok ? "music %04x: %s" : "music %04x: %s cannot be read", code, path);
}

/* The pending piece, once its file has arrived: played (if it is still the game's piece). */
static void pending_poll(void)
{
    if (!pending.piece)
        return;
    if (pending.piece != cw(MUSIC_PIECE)) {
        pending.piece = 0;
        return;
    }
    int state = plat_file_fetch(pending.path);
    if (state == 0)
        return;
    uint16_t piece = pending.piece;
    pending.piece = 0;
    int ok = state > 0 && plat_stream_play(MUSIC_STREAM, pending.path, pending.loop, MUSIC_VOLUME);
    if (ok) {
        stream_piece = piece;
        if (pending.paused)
            plat_stream_pause(MUSIC_STREAM, 1);
    }
    tracef(ok ? "music %04x: %s (fetched)" : "music %04x: %s cannot be fetched", pending.code, pending.path);
    /* (only in the browser, where pieces are fetched: tests/web_pack_smoke.py looks for it) */
    fprintf(stderr, ok ? "recol: playing %s (fetched)\n" : "recol: cannot play %s (fetched)\n", pending.path);
}

static void effect_play(unsigned code)
{
    char path[1400];
    int loop = 0;
    int found = find_sound("effects", code, path, sizeof path, &loop);
    if (found <= 0) {
        if (found == 0)
            tracef("effect %02x: no file", code, "");
        return;
    }
    /* a free stream, else the one started longest ago */
    int stream = -1;
    for (int i = 0; i < EFFECT_STREAMS && stream < 0; i++)
        if (!plat_stream_playing(1 + i))
            stream = 1 + i;
    if (stream < 0) {
        stream = 1 + next_effect;
        next_effect = (next_effect + 1) % EFFECT_STREAMS;
    }
    int ok = plat_stream_play(stream, path, loop, EFFECT_VOLUME);
    tracef(ok ? "effect %02x: %s" : "effect %02x: %s cannot be read", code, path);
}

static void effects_stop(int fade_ms)
{
    for (int i = 1; i <= EFFECT_STREAMS; i++)
        plat_stream_stop(i, fade_ms);
}

/* A command: AX its result (command 8's: whether the music plays). */
static void command(unsigned code)
{
    AX = 0;
    pending_poll();
    if (code >= 0x8020) {
        if (code <= 0x8026)
            music_play(code);
        return;
    }
    if (code >= 0x40) {
        if (code <= 0x5d)
            effect_play(code);
        return;
    }
    if (code >= 0x20) {
        music_play(code);
        return;
    }
    if (code != 8)
        tracef("command %x%s", code, "");
    switch (code) {
    case 0:
    case 1:
        pending.piece = 0;
        plat_stream_stop(MUSIC_STREAM, STOP_FADE_MS);
        effects_stop(STOP_FADE_MS);
        break;
    case 2:
        pending.piece = 0;
        plat_stream_stop(MUSIC_STREAM, FADE_MS);
        break;
    case 3:
        pending.piece = 0;
        plat_stream_stop(MUSIC_STREAM, STOP_FADE_MS);
        break;
    case 4: effects_stop(FADE_MS); break;
    case 5: effects_stop(STOP_FADE_MS); break;
    case 6:
        pending.paused = 1;
        plat_stream_pause(MUSIC_STREAM, 1);
        break;
    case 7:
        pending.paused = 0;
        plat_stream_pause(MUSIC_STREAM, 0);
        break;
    case 8:
        AX = (uint16_t)(cw(MUSIC_PIECE) && ((cw(MUSIC_PIECE) == stream_piece && plat_stream_playing(MUSIC_STREAM)) ||
                                            cw(MUSIC_PIECE) == pending.piece));
        break;
    }
}

/* ======== the entries (far calls; init, command: the arguments on the stack) ======== */

static void entry_init(void)
{
    AX = 0;
    RET_FAR(0);
}

static void entry_command(void)
{
    command(arg_far(0));
    RET_FAR(0);
}

static void entry_shutdown(void)
{
    pending.piece = 0;
    for (int i = 0; i < PLAT_STREAMS; i++)
        plat_stream_stop(i, 0);
    AX = 0;
    RET_FAR(0);
}

/* (the files play as the output takes their samples: only a piece being fetched to look at; no
 * service wanted) */
static void entry_tick(void)
{
    pending_poll();
    AX = 0;
    RET_FAR(0);
}

static void entry_service(void)
{
    AX = 0;
    RET_FAR(0);
}

static const SoundCEntry entries[] = {
    {ENTRY_INIT, "files_driver_init", entry_init},
    {ENTRY_COMMAND, "files_driver_command", entry_command},
    {ENTRY_SHUTDOWN, "files_driver_shutdown", entry_shutdown},
    {ENTRY_TICK, "files_driver_tick", entry_tick},
    {ENTRY_SERVICE, "files_driver_service", entry_service},
};

const SoundCDriver files_driver = {
    .name = "files_driver",
    .entries = entries,
    .irq_test_name = "files_driver_irq_test",
    .irq_name = "files_driver_irq",
};

static int is_dir(const char *path)
{
    DIR *d = opendir(path);
    if (d)
        closedir(d);
    return d != NULL;
}

/* Whether a layer has music or effects files. */
static int sound_files_present(void)
{
    const char *dirs[4];
    int layers = plat_layer_dirs(dirs);
    for (int i = 0; i < layers; i++) {
        static const char *const names[] = {"sound/music.txt", "sound/effects.txt", "sound/music", "sound/effects"};
        for (int j = 0; j < 4; j++) {
            char path[1200];
            snprintf(path, sizeof path, "%s/%s", dirs[i], names[j]);
            if (j < 2 ? file_exists(path) : is_dir(path))
                return 1;
        }
    }
    return 0;
}

int sound_files_driver_wanted(void)
{
    const char *music = getenv("RECOL_MUSIC");
    return music && strcmp(music, "files") == 0;
}

/* Whether the game's folder has Colonization's own drivers (an install): then a driver it lacks
 * (the card "none" chosen: NSOUND.COL) means no sound, as in the original. */
static int colonization_drivers_present(void)
{
    static const char *const names[] = {"ASOUND.COL", "PSOUND.COL", "RSOUND.COL", "GSOUND.COL"};
    for (int i = 0; i < 4; i++) {
        FILE *f = plat_open_game_file(names[i], "rb");
        if (f) {
            fclose(f);
            return 1;
        }
    }
    return 0;
}

int sound_files_driver_load(const char *name, uint16_t segment)
{
    if (!sound_files_driver_wanted() && (!sound_files_present() || colonization_drivers_present()))
        return 0;
    for (uint16_t i = 0; i < HEADER_SIZE; i++)
        WB(segment, i, 0);
    WW(segment, 0x28, segment);                 /* the entries' segment */
    WW(segment, 0x2a, segment);                 /* the image's start and size: sound_driver_load */
    WW(segment, 0x2c, HEADER_SIZE);             /* keeps its memory */
    for (int i = 0; i < 5; i++)
        WW(segment, (uint16_t)(0x32 + 2 * i), entries[i].offset);
    c_driver = &files_driver;
    c_driver_segment = segment;
    stream_piece = 0;
    pending.piece = 0;
    tracef("loaded at %04x in place of %s", segment, name);
    static int told;
    if (!told++)
        fprintf(stderr, "recol: no sound driver %s: the music and sound effects from files (FreeCol's: %s)\n", name,
                plat_freecol_dir()[0] ? plat_freecol_dir() : "none");
    return 1;
}
