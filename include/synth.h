#ifndef SLIDELAB_SYNTH_H
#define SLIDELAB_SYNTH_H

/* Additive brass synthesizer. No SDL, no allocation, no I/O: safe to call from an audio callback
 * and fully unit-testable offline.
 *
 *   x(t) = sum_k A_k(t) sin(2 pi k f t + phi_k)   (phase-locked to one master phase; phi_k is a fixed
 *                                                   offset per partial that keeps the peak level low)
 *
 * The caller owns a SynthParams "snapshot" and hands it to synth_render() before each buffer. */

#define SYNTH_MAX_HARMONICS 48
#define SYNTH_SUBBLOCK      64     /* control-rate block: params are re-evaluated every 64 samples */

typedef struct SynthParams {
    double   freq_hz;              /* target pitch from the pitch engine */
    double   breath;               /* 0..1 blowing pressure; below ~0.03 the lips do not buzz */
    double   tone;                 /* 0..1 harmonic balance, 0.5 = neutral */
    double   volume;               /* 0..1 master level */
    double   attack_ms;            /* note onset time */
    double   release_ms;           /* note termination time */
    double   vibrato_depth_cents;  /* peak deviation */
    double   vibrato_rate_hz;
    double   noise;                /* 0..1 breath-noise amount */
    int      gate;                 /* 1 = player is blowing */
    int      vibrato;              /* 1 = vibrato on */
    int      tongued;              /* 1 = tongued (re-articulated, with onset "chiff"), 0 = legato/slurred */
    unsigned retrigger;            /* increment to request a re-articulation of a sounding note */
} SynthParams;

typedef enum { SYN_IDLE = 0, SYN_ATTACK, SYN_SUSTAIN, SYN_RELEASE, SYN_RETRIG } SynthState;

typedef struct Synth {
    double     sr;
    int        started;
    SynthState state;
    double     env;                /* 0..1 linear ramp; shaped by smoothstep on output */
    double     phase;              /* master phase, cycles [0,1) */
    double     cur_log;            /* log2 of the smoothed (pre-vibrato) frequency */
    double     f_prev;             /* frequency at the end of the previous sub-block */
    double     note_time;          /* seconds since the current note's attack began */
    double     vib_phase, vib_amt;
    double     level, dyn;         /* smoothed loudness / spectral-dynamics control */
    unsigned   last_retrig;
    unsigned   rng;
    double     nz_h1, nz_h2, nz_l1, nz_l2;   /* breath-noise band-pass states (2-pole HP, 2-pole LP) */
    double     nz_chp, nz_clp;               /* their one-pole coefficients */
    double     ph_c[SYNTH_MAX_HARMONICS + 1], ph_s[SYNTH_MAX_HARMONICS + 1]; /* cos/sin of fixed per-partial phase */
    int        nh;
    double     amp[SYNTH_MAX_HARMONICS + 1];
} Synth;

void synth_params_default(SynthParams *p);
/* Rates below SYNTH_MIN_RATE are not supported: the synth falls back to 48000 Hz. Callers that write the rate
 * down elsewhere (WAV header, audio device) must refuse such a rate themselves, or the note plays at the wrong pitch. */
#define SYNTH_MIN_RATE 8000
void synth_init(Synth *s, double sample_rate);
void synth_reset(Synth *s);

/* Fill `out` with n mono float samples (range about -1..1). */
void synth_render(Synth *s, const SynthParams *p, float *out, int n);

/* cos/sin of the fixed phase offset of each partial, indices 0..SYNTH_MAX_HARMONICS (0 and 1 are 0 rad). */
void synth_partial_phases(double *c, double *s);

/* Harmonic amplitudes for fundamental f0 at dynamic level dyn (0..1) and tone (0..1).
 * a[1..SYNTH_MAX_HARMONICS] is filled (zero above the Nyquist-safe limit) and normalised so the
 * summed waveform has unit RMS. Exposed so tests and the UI can inspect the spectral model. */
void synth_harmonic_amplitudes(double f0, double dyn, double tone, double sample_rate,
                               double *a, int *nh_out);

#endif
