#ifndef SLIDELAB_AUDIO_H
#define SLIDELAB_AUDIO_H
#include <stddef.h>
#include "synth.h"

/* SDL2 audio output. The callback owns a Synth, reads the newest SynthParams from a wait-free
 * mailbox, renders, and updates diagnostics + a scope ring with atomics only. It never allocates,
 * logs, reads files or takes a lock. */

typedef struct Audio Audio;

typedef struct AudioDiag {
    char          driver[32];
    int           sample_rate;
    int           buffer_frames;
    double        buffer_ms;
    unsigned long callbacks;
    unsigned long overruns;      /* callbacks that took longer than the buffer they produced */
    double        load_avg;      /* smoothed render time / buffer duration, 0..1+ */
    double        load_peak;     /* decaying peak of the same */
} AudioDiag;

/* Opens the default output device (mono float) and starts it. Returns NULL and fills err on failure;
 * the application keeps running silently in that case. */
Audio *audio_open(int sample_rate, int buffer_frames, char *err, size_t errcap);
void   audio_close(Audio *a);

void   audio_publish(Audio *a, const SynthParams *p);
void   audio_get_diag(Audio *a, AudioDiag *d);
int    audio_sample_rate(const Audio *a);

/* Copy the most recent n output samples (oldest first), n <= AUDIO_SCOPE_SIZE. For display only. */
#define AUDIO_SCOPE_SIZE 8192
void   audio_copy_scope(Audio *a, float *dst, int n);
#endif
