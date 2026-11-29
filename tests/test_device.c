/* Opens the real SDL audio path (using SDL's "dummy" driver so no sound hardware is needed) and
 * checks that the callback thread runs, renders the published state, and keeps its diagnostics.
 * Exits 77 (CTest: SKIPPED) if no audio driver can be opened at all. */
#include "test_common.h"
#include "audio.h"
#include <SDL.h>
#include <stdlib.h>

int main(void)
{
    char err[256];
    Audio *a;
    AudioDiag d;
    SynthParams p;
    float scope[2048];
    int i, nonzero = 0;
    double peak = 0.0;

    if (!getenv("SDL_AUDIODRIVER")) SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    a = audio_open(48000, 512, err, sizeof err);
    if (!a) { printf("SKIP: %s\n", err); return 77; }

    audio_get_diag(a, &d);
    printf("driver=%s rate=%d buffer=%d frames (%.1f ms)\n", d.driver, d.sample_rate, d.buffer_frames, d.buffer_ms);
    CHECK(d.sample_rate >= 8000);
    CHECK(d.buffer_frames >= 32);

    synth_params_default(&p);
    p.freq_hz = 233.08; p.breath = 0.9; p.gate = 1; p.attack_ms = 10.0;
    audio_publish(a, &p);
    SDL_Delay(600);

    audio_get_diag(a, &d);
    printf("callbacks=%lu overruns=%lu load=%.2f%% peak=%.2f%%\n", d.callbacks, d.overruns, d.load_avg * 100.0, d.load_peak * 100.0);
    CHECK(d.callbacks > 5);                       /* the audio thread is alive */
    CHECK(d.load_peak < 0.5);                     /* synthesis is comfortably cheap */

    audio_copy_scope(a, scope, 2048);
    for (i = 0; i < 2048; i++) { if (scope[i] != 0.0f) nonzero++; if (fabs(scope[i]) > peak) peak = fabs(scope[i]); }
    CHECK(nonzero > 1500);                        /* sound reached the output / scope ring */
    CHECK(peak > 0.05 && peak <= 1.0);

    p.gate = 0; p.release_ms = 20.0;              /* stop and make sure it really goes quiet */
    audio_publish(a, &p);
    SDL_Delay(400);
    audio_copy_scope(a, scope, 512);
    peak = 0.0;
    for (i = 0; i < 512; i++) if (fabs(scope[i]) > peak) peak = fabs(scope[i]);
    CHECK(peak == 0.0);

    audio_close(a);
    TEST_DONE();
}
