#include "audio.h"
#include "paramq.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Audio {
    SDL_AudioDeviceID dev;
    SDL_AudioSpec     spec;
    char              driver[32];

    /* --- touched only by the audio thread after start --- */
    Synth       synth;
    SynthParams params;
    double      load_avg, load_peak;
    double      counter_to_sec;

    /* --- UI -> audio --- */
    ParamQ      pq;

    /* --- audio -> UI (atomics only) --- */
    SDL_atomic_t callbacks, overruns, load_avg_pm, load_peak_pm;
    SDL_atomic_t scope_w;
    SDL_atomic_t scope[AUDIO_SCOPE_SIZE];   /* float bit patterns */
    unsigned     scope_pos;
};

static void SDLCALL audio_callback(void *ud, Uint8 *stream, int len)
{
    Audio *a = (Audio *)ud;
    float *out = (float *)stream;
    const int ch = a->spec.channels ? a->spec.channels : 1;
    int total = len / (int)sizeof(float) / ch, done = 0;
    Uint64 t0 = SDL_GetPerformanceCounter();
    double secs, load;
    float mono[2048];

    paramq_fetch(&a->pq, &a->params);       /* one consistent snapshot for the whole callback */
    while (done < total) {                  /* render in slices so any device buffer size works */
        int n = total - done, i, c;
        if (n > 2048) n = 2048;
        synth_render(&a->synth, &a->params, mono, n);
        for (i = 0; i < n; i++) {
            Uint32 bits;
            for (c = 0; c < ch; c++) out[(done + i) * ch + c] = mono[i];
            memcpy(&bits, &mono[i], sizeof bits);
            SDL_AtomicSet(&a->scope[(a->scope_pos + (unsigned)i) & (AUDIO_SCOPE_SIZE - 1)], (int)bits);
        }
        a->scope_pos += (unsigned)n;
        SDL_AtomicSet(&a->scope_w, (int)a->scope_pos);
        done += n;
    }

    secs = (double)(SDL_GetPerformanceCounter() - t0) * a->counter_to_sec;
    load = total > 0 ? secs / ((double)total / (double)a->spec.freq) : 0.0;
    a->load_avg += (load - a->load_avg) * 0.05;
    a->load_peak = load > a->load_peak * 0.995 ? load : a->load_peak * 0.995;
    SDL_AtomicSet(&a->load_avg_pm, (int)(a->load_avg * 1000000.0));
    SDL_AtomicSet(&a->load_peak_pm, (int)(a->load_peak * 1000000.0));
    SDL_AtomicAdd(&a->callbacks, 1);
    if (load > 1.0) SDL_AtomicAdd(&a->overruns, 1);
}

Audio *audio_open(int sample_rate, int buffer_frames, char *err, size_t errcap)
{
    Audio *a;
    SDL_AudioSpec want;
    const char *drv;
    SynthParams init;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        snprintf(err, errcap, "SDL audio init failed: %s", SDL_GetError());
        return NULL;
    }
    a = (Audio *)calloc(1, sizeof *a);
    if (!a) { snprintf(err, errcap, "out of memory"); SDL_QuitSubSystem(SDL_INIT_AUDIO); return NULL; }

    SDL_memset(&want, 0, sizeof want);
    want.freq = sample_rate > 0 ? sample_rate : 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 1;
    want.samples = (Uint16)(buffer_frames > 0 ? buffer_frames : 512);
    want.callback = audio_callback;
    want.userdata = a;

    a->dev = SDL_OpenAudioDevice(NULL, 0, &want, &a->spec, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (a->dev == 0) {
        snprintf(err, errcap, "cannot open audio device: %s", SDL_GetError());
        free(a);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return NULL;
    }
    drv = SDL_GetCurrentAudioDriver();
    snprintf(a->driver, sizeof a->driver, "%s", drv ? drv : "?");
    a->counter_to_sec = 1.0 / (double)SDL_GetPerformanceFrequency();

    synth_init(&a->synth, (double)a->spec.freq);
    synth_params_default(&init);
    paramq_init(&a->pq, &init);
    a->params = init;

    SDL_PauseAudioDevice(a->dev, 0);
    return a;
}

void audio_close(Audio *a)
{
    if (!a) return;
    SDL_CloseAudioDevice(a->dev);       /* joins the audio thread */
    free(a);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void audio_publish(Audio *a, const SynthParams *p) { if (a) paramq_publish(&a->pq, p); }
int  audio_sample_rate(const Audio *a) { return a ? a->spec.freq : 0; }

void audio_get_diag(Audio *a, AudioDiag *d)
{
    memset(d, 0, sizeof *d);
    if (!a) return;
    snprintf(d->driver, sizeof d->driver, "%s", a->driver);
    d->sample_rate = a->spec.freq;
    d->buffer_frames = a->spec.samples;
    d->buffer_ms = 1000.0 * a->spec.samples / (double)a->spec.freq;
    d->callbacks = (unsigned long)SDL_AtomicGet(&a->callbacks);
    d->overruns = (unsigned long)SDL_AtomicGet(&a->overruns);
    d->load_avg = SDL_AtomicGet(&a->load_avg_pm) / 1000000.0;
    d->load_peak = SDL_AtomicGet(&a->load_peak_pm) / 1000000.0;
}

void audio_copy_scope(Audio *a, float *dst, int n)
{
    unsigned w, i;
    if (!a || n <= 0) return;
    if (n > AUDIO_SCOPE_SIZE) n = AUDIO_SCOPE_SIZE;
    w = (unsigned)SDL_AtomicGet(&a->scope_w);
    for (i = 0; i < (unsigned)n; i++) {
        Uint32 bits = (Uint32)SDL_AtomicGet(&a->scope[(w - (unsigned)n + i) & (AUDIO_SCOPE_SIZE - 1)]);
        float f;
        memcpy(&f, &bits, sizeof f);
        dst[i] = f;
    }
}
