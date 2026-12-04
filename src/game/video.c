/* The opening's and the ending's videos, played with pl_mpeg (video.h). */
#include "video.h"

#ifdef RECOL_STANDALONE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinematics.h"
#include "dos/cpu.h"
#include "dos/machine.h"
#include "dos/sound.h"
#include "hd.h"
#include "platform/platform.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#define PL_MPEG_IMPLEMENTATION
#include "../third_party/pl_mpeg.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

enum {
    KEY_ALT_Q = 0x110, KEY_ALT_X = 0x12d,
    FIRST_FRAME_MS = 3000,      /* no frame by then: not a video it can play */
    SOUND_TAIL_MS = 1000,       /* at its end, its sound let finish for at most this */
};
#define AUDIO_LEAD 0.25         /* seconds of sound decoded ahead of the picture */
#define SILENCE (1.0f / 512)    /* a sound track whose samples all stay below this is silent */

struct CineVideo {
    char path[2048];
    plm_t *plm;
    int width, height, sound, rate;
    uint32_t *rgba;             /* the frame shown (0xAARRGGBB) */
    int fresh;                  /* a frame decoded since the last shown */
    unsigned long decoded, shown;
    unsigned long fed, dropped; /* its sound's samples given to the output, and those it had no room for */
};

static CineVideo *playing;

/* ---- finding it ---- */

/* Whether the game's folder has the program's classic animation (its first sprite set or picture). */
static int classic_animation(const char *name)
{
    if (!strcmp(name, "OPENING"))
        return plat_game_folder_has("MPSLOGO.SS");
    if (!strcmp(name, "CLOSING"))
        return plat_game_folder_has("CLOS-BKG.PIK");
    return 0;
}

static int find_in(int (*find)(const char *, char *, size_t), const char *name, int large, char *path, size_t size)
{
    for (int l = large ? 0 : 1; l < 2; l++)
        for (int lower = 0; lower < 2; lower++) {
            char file[64];
            snprintf(file, sizeof file, "video/%s%s.MPG", name, l == 0 ? "-L" : "");
            if (lower)
                for (char *c = file; *c; c++)
                    if (*c >= 'A' && *c <= 'Z')
                        *c = (char)(*c - 'A' + 'a');
            if (find(file, path, size))
                return 1;
        }
    return 0;
}

static int find_video(const char *name, char *path, size_t size)
{
    const char *setting = getenv("RECOL_VIDEO");
    int wanted = setting && *setting ? atoi(setting) : -1;
    if (wanted == 0)
        return 0;
    int large = hd_n >= 2;
    if (find_in(plat_find_custom_file, name, large, path, size))
        return 1;
    return (wanted == 1 || !classic_animation(name)) && find_in(plat_find_pack_file, name, large, path, size);
}

/* Whether the sound track has sound: decoded whole (MP2 decodes quickly), its loudest sample. */
static int track_has_sound(const char *path)
{
    plm_t *plm = plm_create_with_filename(path);
    if (!plm)
        return 0;
    int sound = 0;
    if (plm_has_headers(plm) && plm_get_num_audio_streams(plm) > 0) {
        plm_set_video_enabled(plm, 0);
        plm_set_audio_enabled(plm, 1);
        plm_samples_t *samples;
        while (!sound && (samples = plm_decode_audio(plm)) != NULL)
            for (unsigned i = 0; i < samples->count * 2; i++)
                if (samples->interleaved[i] > SILENCE || samples->interleaved[i] < -SILENCE) {
                    sound = 1;
                    break;
                }
    }
    plm_destroy(plm);
    return sound;
}

CineVideo *cine_video_open(const char *name)
{
    char path[2048];
    if (!find_video(name, path, sizeof path))
        return NULL;
    CineVideo *v = calloc(1, sizeof *v);
    if (!v)
        return NULL;
    snprintf(v->path, sizeof v->path, "%s", path);
    v->plm = plm_create_with_filename(path);
    if (!v->plm || !plm_has_headers(v->plm) || plm_get_num_video_streams(v->plm) < 1 || plm_get_width(v->plm) < 1 ||
        plm_get_height(v->plm) < 1) {
        fprintf(stderr, "recol: %s: not an MPEG-1 video (the animation plays instead)\n", path);
        cine_video_close(v);
        return NULL;
    }
    v->width = plm_get_width(v->plm);
    v->height = plm_get_height(v->plm);
    v->rgba = malloc((size_t)v->width * (size_t)v->height * sizeof *v->rgba);
    if (!v->rgba) {
        cine_video_close(v);
        return NULL;
    }
    for (size_t i = 0; i < (size_t)v->width * (size_t)v->height; i++)
        v->rgba[i] = 0xff000000u;   /* (black until the first frame; the alpha stays) */
    v->rate = plm_get_num_audio_streams(v->plm) > 0 ? plm_get_samplerate(v->plm) : 0;
    v->sound = v->rate > 0 && track_has_sound(path);
    return v;
}

int cine_video_has_sound(const CineVideo *video) { return video && video->sound; }

void cine_video_close(CineVideo *video)
{
    if (!video)
        return;
    if (playing == video)
        playing = NULL;
    if (video->plm)
        plm_destroy(video->plm);
    free(video->rgba);
    free(video);
}

/* ---- playing it ---- */

static void on_video(plm_t *plm, plm_frame_t *frame, void *user)
{
    CineVideo *v = user;
    if ((int)frame->width != v->width || (int)frame->height != v->height)
        return;
    plm_frame_to_bgra(frame, (uint8_t *)v->rgba, v->width * 4);    /* (bytes B, G, R: 0xAARRGGBB) */
    v->decoded++;
    v->fresh = 1;
}

static void on_audio(plm_t *plm, plm_samples_t *samples, void *user)
{
    CineVideo *v = user;
    float mono[PLM_AUDIO_SAMPLES_PER_FRAME];
    unsigned n = samples->count < PLM_AUDIO_SAMPLES_PER_FRAME ? samples->count : PLM_AUDIO_SAMPLES_PER_FRAME;
    for (unsigned i = 0; i < n; i++)
        mono[i] = (samples->interleaved[2 * i] + samples->interleaved[2 * i + 1]) * 0.5f;
    int taken = plat_feed_samples(mono, (int)n);
    v->fed += (unsigned long)taken;
    v->dropped += n - (unsigned long)taken;
}

int cine_video_present(void)
{
    if (!playing)
        return 0;
    if (playing->fresh)
        playing->shown++;
    playing->fresh = 0;
    hd_present_picture(playing->rgba, playing->width, playing->height);
    return 1;
}

/* The machine's turn: its time on, the interrupts (the keys, the sound mixed, the screen presented:
 * the video's frame), as the animations' clock polls it (cinematics.c). */
static void video_poll(void)
{
    machine_idle_poll();
    cpu_irq_service();
}

static int stop_key(int *mouse)
{
    int key = cine_input(mouse);
    if (key >= 'a' && key <= 'z')
        key -= 0x20;
    return key == '\r' || key == 0x1b || key == ' ' || key == KEY_ALT_Q || key == KEY_ALT_X ? key : 0;
}

int cine_video_play(CineVideo *v, int *mouse)
{
    *mouse = 0;
    if (!v)
        return 0;
    plm_set_video_decode_callback(v->plm, on_video, v);
    if (v->sound && plat_feed_open(v->rate, 256)) {
        plm_set_audio_enabled(v->plm, 1);
        plm_set_audio_decode_callback(v->plm, on_audio, v);
        plm_set_audio_lead_time(v->plm, AUDIO_LEAD);
    } else {
        plm_set_audio_enabled(v->plm, 0);
    }
    playing = v;
    uint32_t start = machine_ms(), last = start;
    if (plm_get_audio_enabled(v->plm)) {
        /* its sound's lead fed at once (no picture decoded yet); the output mixes ahead of the
         * clock, so a sound fed now is heard that much later: the picture held as long, in step */
        plm_decode(v->plm, 0);
        last = start + (uint32_t)sound_mix_ahead_ms();
    }
    int key = 0;
    while (!plm_has_ended(v->plm)) {
        video_poll();
        uint32_t now = machine_ms();
        if ((int32_t)(now - last) > 0) {
            plm_decode(v->plm, (double)(uint32_t)(now - last) / 1000.0);
            last = now;
        }
        if (!v->decoded && (uint32_t)(now - start) > FIRST_FRAME_MS) {
            fprintf(stderr, "recol: %s: no picture decoded\n", v->path);
            break;
        }
        if ((key = stop_key(mouse)) != 0)
            break;
    }
    /* played to its end: the sound decoded ahead let finish */
    for (uint32_t end = machine_ms(); !key && plat_feed_waiting() > 0 && (uint32_t)(machine_ms() - end) < SOUND_TAIL_MS;)
        video_poll();
    if (getenv("RECOL_TRACE_VIDEO"))
        fprintf(stderr, "recol: video %s: %dx%d at %.2f a second, %s: %lu frames decoded, %lu shown, %s after %u ms; "
                "%lu samples fed, %lu dropped, %d left\n",
                v->path, v->width, v->height, plm_get_framerate(v->plm), v->sound ? "its sound" : "silent",
                v->decoded, v->shown, key ? "stopped by a key" : "ended", (unsigned)(machine_ms() - start), v->fed,
                v->dropped, plat_feed_waiting());
    plat_feed_close();
    playing = NULL;
    return key;
}

#else   /* the builds that run the original's code: no video */

#include <stddef.h>

CineVideo *cine_video_open(const char *name) { return NULL; }
int cine_video_has_sound(const CineVideo *video) { return 0; }
int cine_video_play(CineVideo *video, int *mouse)
{
    *mouse = 0;
    return 0;
}
void cine_video_close(CineVideo *video) {}
int cine_video_present(void) { return 0; }

#endif
