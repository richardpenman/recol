/* Sound files played into the audio output (platform.h: plat_stream_*): a few streams, each
 * playing one file, Ogg Vorbis (stb_vorbis, src/third_party: public domain or MIT) or WAV (PCM, 8
 * or 16 bits), at any rate and with any number of channels: mixed down to mono and resampled to
 * the output's rate (averaging the samples an output sample covers when the file's rate is
 * higher, interpolating when it is lower). An Ogg file is decoded as it plays (a long piece of
 * music is not held in memory), a WAV file is read whole.
 *
 * The streams are rendered when the output asks for samples (src/dos/sound.c's mixer, as the
 * machine's time passes), so what plays at a given moment depends on the samples rendered only:
 * with the virtual clock (RECOL_VCLOCK) the same run plays the same. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
/* (stb_vorbis leaves these defined) */
#undef L
#undef C
#undef R

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"

enum { DECODED = 1024 };

typedef struct {
    int active, loop, paused, volume;
    int fade_left, fade_total;      /* output samples of the fade still to play (0: none) */
    stb_vorbis *ogg;
    int16_t *pcm;                   /* a WAV file's samples, mixed to mono */
    size_t pcm_frames, pcm_at;
    int channels, rate;
    float decoded[DECODED];         /* mono samples decoded and not yet used */
    int decoded_n, decoded_at;
    uint32_t phase;                 /* the resampling's position between output samples */
    float a, b;                     /* (interpolating: the samples around the position) */
    int primed, ended;
} Stream;

static Stream streams[PLAT_STREAMS];

static void stream_close(Stream *s)
{
    if (s->ogg)
        stb_vorbis_close(s->ogg);
    free(s->pcm);
    memset(s, 0, sizeof *s);
}

static unsigned le16(const uint8_t *p) { return (unsigned)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

/* A WAV file's PCM samples (8 or 16 bits, any channels), mixed to mono. */
static int wav_load(Stream *s, FILE *f)
{
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 12)
        return 0;
    uint8_t *d = malloc((size_t)size);
    if (!d || fread(d, 1, (size_t)size, f) != (size_t)size || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) {
        free(d);
        return 0;
    }
    unsigned format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t *data = NULL;
    uint32_t data_size = 0;
    for (long at = 12; at + 8 <= size;) {
        uint32_t n = le32(d + at + 4);
        if (n > (uint32_t)(size - at - 8))
            n = (uint32_t)(size - at - 8);
        if (!memcmp(d + at, "fmt ", 4) && n >= 16) {
            format = le16(d + at + 8);
            channels = le16(d + at + 10);
            rate = le32(d + at + 12);
            bits = le16(d + at + 22);
        } else if (!memcmp(d + at, "data", 4)) {
            data = d + at + 8;
            data_size = n;
        }
        at += 8 + (long)n + (n & 1);
    }
    if (format != 1 || !channels || !rate || (bits != 8 && bits != 16) || !data) {
        free(d);
        return 0;
    }
    size_t frame = channels * bits / 8, frames = data_size / frame;
    s->pcm = malloc((frames ? frames : 1) * sizeof *s->pcm);
    if (!s->pcm) {
        free(d);
        return 0;
    }
    for (size_t i = 0; i < frames; i++) {
        int32_t sum = 0;
        for (unsigned c = 0; c < channels; c++) {
            const uint8_t *p = data + i * frame + c * bits / 8;
            sum += bits == 8 ? (p[0] - 128) << 8 : (int16_t)le16(p);
        }
        s->pcm[i] = (int16_t)(sum / (int32_t)channels);
    }
    s->pcm_frames = frames;
    s->channels = 1;
    s->rate = (int)rate;
    free(d);
    return 1;
}

int plat_stream_play(int stream, const char *path, int loop, int volume)
{
    if (stream < 0 || stream >= PLAT_STREAMS)
        return 0;
    Stream *s = &streams[stream];
    stream_close(s);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    uint8_t magic[4] = {0};
    size_t got = fread(magic, 1, 4, f);
    fseek(f, 0, SEEK_SET);
    if (got == 4 && !memcmp(magic, "OggS", 4)) {
        int error = 0;
        s->ogg = stb_vorbis_open_file(f, 1, &error, NULL);
        if (!s->ogg) {
            fclose(f);
            return 0;
        }
        stb_vorbis_info info = stb_vorbis_get_info(s->ogg);
        s->channels = info.channels;
        s->rate = (int)info.sample_rate;
        if (s->channels < 1 || s->rate < 1) {
            stream_close(s);
            return 0;
        }
    } else {
        int ok = wav_load(s, f);
        fclose(f);
        if (!ok) {
            stream_close(s);
            return 0;
        }
    }
    s->active = 1;
    s->loop = loop;
    s->volume = volume;
    return 1;
}

void plat_stream_stop(int stream, int fade_ms)
{
    if (stream < 0 || stream >= PLAT_STREAMS || !streams[stream].active)
        return;
    Stream *s = &streams[stream];
    if (fade_ms <= 0 || s->paused) {
        stream_close(s);
        return;
    }
    /* (in output samples: the rate is the output's, known when rendering; 22,050 Hz assumed
     * here, the fade's length is not critical) */
    int samples = fade_ms * 22050 / 1000;
    if (!s->fade_left || samples < s->fade_left)
        s->fade_left = s->fade_total = samples;
}

void plat_stream_pause(int stream, int paused)
{
    if (stream >= 0 && stream < PLAT_STREAMS && streams[stream].active)
        streams[stream].paused = paused;
}

int plat_stream_playing(int stream)
{
    return stream >= 0 && stream < PLAT_STREAMS && streams[stream].active;
}

/* The file's next sample (mono, -1 to 1); 0 at its end (looping: from its start again). */
static int next_sample(Stream *s, float *out)
{
    for (int tries = 0; tries < 2; tries++) {
        if (s->pcm) {
            if (s->pcm_at < s->pcm_frames) {
                *out = s->pcm[s->pcm_at++] / 32768.0f;
                return 1;
            }
            if (!s->loop || !s->pcm_frames)
                return 0;
            s->pcm_at = 0;
            continue;
        }
        if (s->decoded_at < s->decoded_n) {
            *out = s->decoded[s->decoded_at++];
            return 1;
        }
        float frames[DECODED * 2];
        int channels = s->channels > 2 ? 2 : s->channels;
        int n = stb_vorbis_get_samples_float_interleaved(s->ogg, channels, frames, DECODED * channels);
        if (n > 0) {
            for (int i = 0; i < n; i++)
                s->decoded[i] = channels == 2 ? (frames[2 * i] + frames[2 * i + 1]) * 0.5f : frames[i];
            s->decoded_n = n;
            s->decoded_at = 0;
            tries--;   /* (decoded: not a try) */
            continue;
        }
        if (!s->loop || !stb_vorbis_seek_start(s->ogg))
            return 0;
    }
    return 0;
}

/* The stream's next output sample at rate Hz (-1 to 1); s->ended once the file has ended. */
static float resample(Stream *s, uint32_t rate)
{
    if ((uint32_t)s->rate >= rate) {
        /* the file's samples this output sample covers, averaged */
        float sum = 0, v;
        int count = 0;
        s->phase += (uint32_t)s->rate;
        while (s->phase >= rate) {
            s->phase -= rate;
            if (!next_sample(s, &v)) {
                s->ended = 1;
                break;
            }
            sum += v;
            count++;
        }
        return count ? sum / (float)count : 0;
    }
    if (!s->primed) {
        s->primed = 1;
        if (!next_sample(s, &s->a) || !next_sample(s, &s->b)) {
            s->ended = 1;
            return 0;
        }
    }
    float out = s->a + (s->b - s->a) * (float)s->phase / (float)rate;
    s->phase += (uint32_t)s->rate;
    while (s->phase >= rate) {
        s->phase -= rate;
        s->a = s->b;
        if (!next_sample(s, &s->b)) {
            s->ended = 1;
            break;
        }
    }
    return out;
}

static void feed_render(int32_t *buf, int n, int rate);

void plat_streams_render(int32_t *buf, int n, int rate)
{
    if (rate <= 0)
        return;
    feed_render(buf, n, rate);
    for (int i = 0; i < PLAT_STREAMS; i++) {
        Stream *s = &streams[i];
        if (!s->active || s->paused)
            continue;
        for (int k = 0; k < n && !s->ended; k++) {
            float gain = (float)s->volume / 256.0f;
            if (s->fade_total) {
                if (s->fade_left <= 0) {
                    s->ended = 1;
                    break;
                }
                gain *= (float)s->fade_left-- / (float)s->fade_total;
            }
            float v = resample(s, (uint32_t)rate) * gain * 32767.0f;
            buf[k] += (int32_t)(v > 0 ? v + 0.5f : v - 0.5f);
        }
        if (s->ended)
            stream_close(s);
    }
}

/* ---- the fed stream (plat_feed_*): a ring of the samples given, resampled to the output as the
 * files are (averaged when its rate is higher, interpolated when lower); while none waits, silence
 * (the output does not wait for it) ---- */

enum { FEED_SIZE = 1 << 16 };

static struct {
    int active, rate, volume;
    float ring[FEED_SIZE];
    uint32_t read, write;       /* (counts of samples: their difference is what waits) */
    uint32_t phase;
    float a, b;
    int primed;
} Feed;

int plat_feed_open(int rate, int volume)
{
    memset(&Feed, 0, sizeof Feed);
    if (rate < 1000 || rate > 192000)
        return 0;
    Feed.active = 1;
    Feed.rate = rate;
    Feed.volume = volume;
    return 1;
}

int plat_feed_samples(const float *mono, int n)
{
    if (!Feed.active || n <= 0)
        return 0;
    uint32_t room = FEED_SIZE - (Feed.write - Feed.read);
    if ((uint32_t)n > room)
        n = (int)room;
    for (int i = 0; i < n; i++)
        Feed.ring[Feed.write++ % FEED_SIZE] = mono[i];
    return n;
}

int plat_feed_waiting(void) { return Feed.active ? (int)(Feed.write - Feed.read) : 0; }

void plat_feed_close(void) { memset(&Feed, 0, sizeof Feed); }

static int feed_next(float *v)
{
    if (Feed.read == Feed.write)
        return 0;
    *v = Feed.ring[Feed.read++ % FEED_SIZE];
    return 1;
}

static void feed_render(int32_t *buf, int n, int rate)
{
    if (!Feed.active)
        return;
    float gain = (float)Feed.volume / 256.0f * 32767.0f;
    for (int k = 0; k < n; k++) {
        float out = 0;
        if ((uint32_t)Feed.rate >= (uint32_t)rate) {
            float sum = 0, v;
            int count = 0;
            if (Feed.read == Feed.write)
                return;     /* (nothing to play yet: silence, and the ring waits for more) */
            Feed.phase += (uint32_t)Feed.rate;
            while (Feed.phase >= (uint32_t)rate && feed_next(&v)) {
                Feed.phase -= (uint32_t)rate;
                sum += v;
                count++;
            }
            out = count ? sum / (float)count : 0;
        } else {
            if (!Feed.primed) {
                if (Feed.write - Feed.read < 2)
                    return;
                feed_next(&Feed.a);
                feed_next(&Feed.b);
                Feed.primed = 1;
                Feed.phase = 0;
            }
            out = Feed.a + (Feed.b - Feed.a) * (float)Feed.phase / (float)rate;
            Feed.phase += (uint32_t)Feed.rate;
            while (Feed.phase >= (uint32_t)rate) {
                Feed.phase -= (uint32_t)rate;
                Feed.a = Feed.b;
                if (!feed_next(&Feed.b)) {
                    Feed.primed = 0;
                    break;
                }
            }
        }
        float v = out * gain;
        buf[k] += (int32_t)(v > 0 ? v + 0.5f : v - 0.5f);
    }
}
