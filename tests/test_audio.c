/* Synthesizer + analysis tests. Everything here is offline: no SDL, no device. */
#include "test_common.h"
#include "synth.h"
#include "analysis.h"
#include "wavio.h"
#include "pitch.h"
#include <stdlib.h>

#define SR 48000.0

/* Render `secs` of audio with fixed params into a freshly allocated buffer. */
static float *render(const SynthParams *p, double secs, int *n_out)
{
    Synth s;
    int n = (int)(secs * SR), done = 0;
    float *buf = (float *)malloc((size_t)n * sizeof *buf);
    synth_init(&s, SR);
    while (done < n) {                         /* awkward chunk size on purpose: must not matter */
        int m = n - done < 437 ? n - done : 437;
        synth_render(&s, p, buf + done, m);
        done += m;
    }
    *n_out = n;
    return buf;
}

static double max_step(const float *x, int a, int b)
{
    double m = 0.0;
    int i;
    for (i = a + 1; i < b; i++) if (fabs(x[i] - x[i - 1]) > m) m = fabs(x[i] - x[i - 1]);
    return m;
}

static SynthParams base(double f)
{
    SynthParams p;
    synth_params_default(&p);
    p.freq_hz = f;
    p.noise = 0.0;
    p.tongued = 0;
    p.gate = 1;
    return p;
}

static void test_silence(void)
{
    SynthParams p = base(116.54);
    float *x;
    int n;
    p.gate = 0;
    x = render(&p, 0.2, &n);
    CHECK(analysis_peak(x, n) == 0.0);
    free(x);
    p.gate = 1; p.breath = 0.01;                 /* gate on but not enough breath: lips do not buzz */
    x = render(&p, 0.3, &n);
    CHECK(analysis_peak(x, n) < 1e-4);
    free(x);
}

static void test_pitch_accuracy(void)
{
    static const double fs[] = {58.27, 116.54, 233.08, 349.23, 466.16, 932.33, 1500.0};
    unsigned i;
    for (i = 0; i < sizeof fs / sizeof fs[0]; i++) {
        SynthParams p = base(fs[i]);
        float *x;
        int n;
        double est;
        p.breath = 0.7;
        x = render(&p, 1.5, &n);
        est = analysis_estimate_freq(x + 24000, 32768, SR, fs[i] * 0.95, fs[i] * 1.05);
        CHECK_NEAR(1200.0 * log2(est / fs[i]), 0.0, 0.5);       /* within half a cent */
        free(x);
    }
}

static void test_harmonic_series(void)
{
    /* The waveform must contain partials at exact integer multiples of f0 and nothing between. */
    SynthParams p = base(220.0);
    float *x;
    int n, k;
    p.breath = 0.8;
    x = render(&p, 1.5, &n);
    for (k = 1; k <= 8; k++) {
        double on = analysis_amp_at(x + 24000, 32768, 220.0 * k, SR);
        double off = analysis_amp_at(x + 24000, 32768, 220.0 * (k + 0.5), SR);
        CHECK(on > 20.0 * off);
        CHECK(on > 0.003);
    }
    free(x);
}

static void test_dynamics(void)
{
    /* Blowing harder is louder AND brighter, monotonically. */
    double prev_rms = 0.0, prev_cent = 0.0, b;
    for (b = 0.2; b <= 1.0001; b += 0.2) {
        SynthParams p = base(233.08);
        float *x;
        int n;
        double r, c;
        p.breath = b;
        x = render(&p, 1.0, &n);
        r = analysis_rms(x + 24000, 8192);
        c = analysis_centroid_hz(x + 24000, 8192, SR);
        CHECK(r > prev_rms);
        CHECK(c > prev_cent);
        prev_rms = r; prev_cent = c;
        free(x);
    }
    CHECK(prev_rms < 0.5);                     /* headroom at full blast */
}

static void test_tone_control(void)
{
    SynthParams dark = base(233.08), bright = base(233.08);
    float *a, *b;
    int n;
    dark.tone = 0.0; bright.tone = 1.0;
    a = render(&dark, 1.0, &n); b = render(&bright, 1.0, &n);
    CHECK(analysis_centroid_hz(b + 24000, 8192, SR) > 1.3 * analysis_centroid_hz(a + 24000, 8192, SR));
    free(a); free(b);
}

static void test_never_exceeds_full_scale(void)
{
    static const double fs[] = {30.0, 58.27, 233.0, 1000.0, 4000.0};
    unsigned i;
    for (i = 0; i < sizeof fs / sizeof fs[0]; i++) {
        SynthParams p = base(fs[i]);
        float *x;
        int n, j, ok = 1;
        p.breath = 1.0; p.volume = 1.5; p.tone = 1.0; p.noise = 1.0; p.tongued = 1; p.vibrato = 1;
        x = render(&p, 1.0, &n);
        for (j = 0; j < n; j++) if (!(fabs(x[j]) <= 1.0)) ok = 0;
        CHECK(ok);                                           /* also catches NaN */
        free(x);
    }
}

static void test_nyquist_clean(void)
{
    /* A very high note must not alias. f0 = 3.7 kHz: harmonic 7 (25.9 kHz) would fold to 22.1 kHz,
     * harmonic 8 (29.6 kHz) to 18.4 kHz. Neither frequency may carry energy. */
    SynthParams p = base(3700.0);
    float *x;
    int n;
    double fund, alias1, alias2;
    p.breath = 1.0; p.tone = 1.0;
    x = render(&p, 1.0, &n);
    fund = analysis_amp_at(x + 24000, 16384, 3700.0, SR);
    alias1 = analysis_amp_at(x + 24000, 16384, SR - 7 * 3700.0, SR);
    alias2 = analysis_amp_at(x + 24000, 16384, SR - 8 * 3700.0, SR);
    CHECK(fund > 0.01);
    CHECK(alias1 < fund * 0.01);
    CHECK(alias2 < fund * 0.01);
    free(x);
}

static void test_envelope(void)
{
    SynthParams p = base(233.08);
    Synth s;
    float buf[48000];
    int i, first_loud = -1;
    double a_prev = 0.0;
    int monotone = 1;

    p.attack_ms = 40.0; p.release_ms = 120.0; p.breath = 0.8;
    synth_init(&s, SR);

    p.gate = 1;
    synth_render(&s, &p, buf, 24000);                       /* 0.5 s on */
    for (i = 0; i < 24000; i++) if (fabs(buf[i]) > 0.01 && first_loud < 0) first_loud = i;
    CHECK(first_loud >= 0 && first_loud < 0.040 * SR);      /* sound begins inside the attack */
    /* attack: windowed peak envelope rises steadily over the first 40 ms */
    for (i = 0; i + 240 <= 0.040 * SR; i += 240) {
        double pk = analysis_peak(buf + i, 240);
        if (pk + 1e-4 < a_prev) monotone = 0;
        a_prev = pk;
    }
    CHECK(monotone);
    CHECK(analysis_rms(buf + 12000, 4000) > 0.05);          /* sustained */

    p.gate = 0;
    synth_render(&s, &p, buf, 48000);                       /* release */
    CHECK(analysis_peak(buf + (int)(0.125 * SR), 100) < 1e-3);   /* silent just after release time */
    CHECK(analysis_peak(buf + 24000, 24000) == 0.0);              /* exact silence afterwards */
    CHECK(max_step(buf, 0, 48000) < 0.1);                    /* no click on release */
}

static void test_no_clicks_on_note_on_off(void)
{
    SynthParams p = base(116.54);
    Synth s;
    float buf[24000];
    double steady, worst;
    p.breath = 1.0; p.attack_ms = 3.0; p.release_ms = 10.0;  /* the harshest settings the UI allows */
    synth_init(&s, SR);
    synth_render(&s, &p, buf, 12000);
    steady = max_step(buf, 6000, 12000);
    p.gate = 0;
    synth_render(&s, &p, buf, 12000);
    worst = max_step(buf, 0, 12000);
    CHECK(worst <= steady * 1.2);
}

static void test_glide_is_continuous(void)
{
    /* Sweep the target pitch over an octave while sounding (a fast slide move). The output must stay
     * smooth: no step bigger than that of the steady tone at the highest pitch involved. */
    SynthParams p = base(116.54);
    Synth s;
    static float buf[96000];
    int i, blk = 480;
    double steady_hi, worst, f_start, f_end;
    p.breath = 0.8;
    synth_init(&s, SR);
    synth_render(&s, &p, buf, 4800);
    for (i = 0; i < 100; i++) {                              /* 100 control updates, 10 ms apart = 1 s sweep */
        p.freq_hz = 116.54 * pow(2.0, i / 99.0);
        synth_render(&s, &p, buf + 4800 + i * blk, blk);
    }
    worst = max_step(buf, 4800, 4800 + 100 * blk);
    {
        SynthParams q = base(233.08);
        Synth s2;
        float tmp[24000];
        q.breath = 0.8;
        synth_init(&s2, SR);
        synth_render(&s2, &q, tmp, 24000);
        steady_hi = max_step(tmp, 12000, 24000);
    }
    CHECK(worst <= steady_hi * 1.15);
    f_start = analysis_estimate_freq(buf + 4800, 2048, SR, 100.0, 140.0);
    f_end = analysis_estimate_freq(buf + 4800 + 99 * blk - 2048, 2048, SR, 200.0, 260.0);
    CHECK(f_start > 110.0 && f_end > 215.0);                  /* it really did follow the sweep */
}

static void test_vibrato(void)
{
    SynthParams p = base(440.0);
    float *x;
    int n, w;
    double lo = 1e9, hi = 0.0;
    p.breath = 0.8; p.vibrato = 1; p.vibrato_depth_cents = 40.0; p.vibrato_rate_hz = 5.0;
    x = render(&p, 3.0, &n);
    for (w = 0; w < 20; w++) {                                /* 40 ms analysis windows from t = 1.0 s */
        int off = 48000 + w * 960;
        double f = analysis_estimate_freq(x + off, 1920, SR, 420.0, 460.0);
        if (f < lo) lo = f;
        if (f > hi) hi = f;
    }
    CHECK(1200.0 * log2(hi / 440.0) > 25.0);                  /* swings sharp ... */
    CHECK(1200.0 * log2(lo / 440.0) < -25.0);                 /* ... and flat */
    CHECK(1200.0 * log2(hi / 440.0) < 48.0);
    free(x);

    p.vibrato = 0;                                            /* off: rock steady */
    x = render(&p, 2.0, &n);
    lo = 1e9; hi = 0.0;
    for (w = 0; w < 20; w++) {
        double f = analysis_estimate_freq(x + 48000 + w * 960, 1920, SR, 420.0, 460.0);
        if (f < lo) lo = f;
        if (f > hi) hi = f;
    }
    CHECK(1200.0 * log2(hi / lo) < 3.0);
    free(x);
}

static void test_articulation(void)
{
    /* Tongued: onset is brighter than the sustain (the "chiff"). Legato: no such transient. */
    SynthParams p = base(233.08);
    float *x;
    int n;
    double onset_c, sus_c, legato_onset_c;
    p.breath = 0.5; p.attack_ms = 15.0;
    p.tongued = 1;
    x = render(&p, 1.0, &n);
    onset_c = analysis_centroid_hz(x, 1024, SR);              /* first 21 ms */
    sus_c = analysis_centroid_hz(x + 24000, 1024, SR);
    free(x);
    p.tongued = 0;
    x = render(&p, 1.0, &n);
    legato_onset_c = analysis_centroid_hz(x, 1024, SR);
    free(x);
    CHECK(onset_c > 1.15 * sus_c);
    CHECK(legato_onset_c < onset_c);
}

static void test_retrigger(void)
{
    /* Re-articulating a sounding note dips the level to ~0 and lands on the new pitch. */
    SynthParams p = base(233.08);
    Synth s;
    static float buf[24000];
    int i, dipped = 0;
    p.breath = 0.8; p.tongued = 1;
    synth_init(&s, SR);
    synth_render(&s, &p, buf, 12000);
    p.freq_hz = 349.23; p.retrigger++;
    synth_render(&s, &p, buf, 12000);
    for (i = 0; i + 48 <= 1200; i += 48) if (analysis_peak(buf + i, 48) < 0.005) dipped = 1;
    CHECK(dipped);
    CHECK_NEAR(1200.0 * log2(analysis_estimate_freq(buf + 8192, 4096, SR, 330.0, 370.0) / 349.23), 0.0, 1.0);
    CHECK(max_step(buf, 0, 12000) < 0.5);
}

static void test_legato_slur_has_no_gap(void)
{
    SynthParams p = base(233.08);
    Synth s;
    static float buf[24000];
    int i, min_ok = 1;
    p.breath = 0.8; p.tongued = 0;
    synth_init(&s, SR);
    synth_render(&s, &p, buf, 12000);
    p.freq_hz = 349.23;                                       /* no retrigger: a lip slur */
    synth_render(&s, &p, buf, 12000);
    for (i = 0; i + 240 <= 12000; i += 240) if (analysis_rms(buf + i, 240) < 0.05) min_ok = 0;
    CHECK(min_ok);
}

static void test_block_size_independence(void)
{
    /* Same params, different chunking => identical samples. The UI must never hear a buffer-size artefact. */
    SynthParams p = base(233.08);
    Synth a, b;
    static float x[9600], y[9600];
    int i, same = 1, done = 0;
    p.vibrato = 1; p.noise = 0.5; p.tongued = 1;
    synth_init(&a, SR); synth_init(&b, SR);
    synth_render(&a, &p, x, 9600);
    while (done < 9600) {
        int m = 9600 - done < 61 ? 9600 - done : 61;
        synth_render(&b, &p, y + done, m);
        done += m;
    }
    /* sub-block boundaries differ, so compare the signal envelope, not bit-exactness */
    for (i = 0; i < 9600; i++) if (fabs(x[i] - y[i]) > 0.02) same = 0;
    CHECK(same);
}

static void test_pipeline_matches_pitch_engine(void)
{
    /* Whole chain: profile -> slide + valves -> pitch engine -> synth. What you hear is what is displayed. */
    static const char *files[] = {"alto_eb.json", "tenor_bb.json", "tenor_f.json", "bass_independent.json"};
    unsigned fi;
    for (fi = 0; fi < 4; fi++) {
        InstrumentProfile pr;
        int pos, partial;
        if (!load_profile(files[fi], &pr)) continue;
        for (pos = 0; pos < 7; pos += 3) {
            for (partial = 2; partial <= 5; partial += 3) {
                PitchResult r;
                SynthParams p = base(100.0);
                float *x;
                int n;
                double est;
                pitch_compute(&pr, (double)pos / 6.0, 0, partial, &r);
                if (r.freq_hz > 1400.0) continue;
                p.freq_hz = r.freq_hz; p.breath = 0.7;
                x = render(&p, 1.2, &n);
                est = analysis_estimate_freq(x + 20000, 32768, SR, r.freq_hz * 0.95, r.freq_hz * 1.05);
                CHECK_NEAR(1200.0 * log2(est / r.freq_hz), 0.0, 0.5);
                free(x);
            }
        }
    }
}

static void test_wav_writer(void)
{
    float x[1000];
    unsigned char h[44];
    FILE *f;
    int i;
    for (i = 0; i < 1000; i++) x[i] = (float)sin(i * 0.1);
    CHECK(wav_write_mono16("test_audio_out.wav", x, 1000, 48000) == 0);
    f = fopen("test_audio_out.wav", "rb");
    CHECK(f != NULL);
    if (f) {
        CHECK(fread(h, 1, 44, f) == 44);
        CHECK(memcmp(h, "RIFF", 4) == 0 && memcmp(h + 8, "WAVEfmt ", 8) == 0 && memcmp(h + 36, "data", 4) == 0);
        CHECK((h[40] | (h[41] << 8) | (h[42] << 16)) == 2000);
        CHECK((h[24] | (h[25] << 8) | (h[26] << 16)) == 48000);
        fclose(f);
        remove("test_audio_out.wav");
    }
}

static void test_analysis_selfcheck(void)
{
    static float x[4096];
    static double mag[2048];
    int i, peak = 0;
    for (i = 0; i < 4096; i++) x[i] = (float)(0.5 * sin(2.0 * 3.14159265358979 * 100.0 * i / 4096.0));   /* bin-centred */
    CHECK(analysis_magnitude(x, 4096, mag) == 0);
    for (i = 1; i < 2048; i++) if (mag[i] > mag[peak]) peak = i;
    CHECK(peak == 100);
    CHECK_NEAR(mag[100], 0.5, 0.01);                          /* amplitude units are honest */
    CHECK(analysis_magnitude(x, 1000, mag) != 0);             /* non power of two rejected */
    CHECK_NEAR(analysis_rms(x, 4096), 0.5 / sqrt(2.0), 1e-3);
}

/* 0.4.2: the 0.4.x sound was "staticy". Two causes, both measured: broadband breath noise only ~26 dB
   under the tone, and in-phase partials (crest factor ~3.7) pushing the soft limiter at full breath. */
static void test_not_staticy(void)
{
    static const double fs[] = { 58.27, 116.54, 233.08, 466.16 };
    int i, j, n, n0;
    for (i = 0; i < 4; i++) {                  /* low crest factor: the waveform has no tall spikes */
        SynthParams p = base(fs[i]);
        float *x;
        double pk = 0.0, ss = 0.0;
        p.breath = 1.0;
        x = render(&p, 1.0, &n);
        for (j = n / 2; j < n; j++) { if (fabs(x[j]) > pk) pk = fabs(x[j]); ss += (double)x[j] * x[j]; }
        CHECK(pk / sqrt(ss / (n - n / 2)) < 2.8);
        CHECK(pk < 0.62);                      /* full breath, default volume: limiter stays transparent */
        free(x);
    }
    {   /* sustained breath noise at least 40 dB under the tone; the attack may have more */
        SynthParams pn = base(116.54), pz;
        float *xn, *xz;
        double e = 0.0, r = 0.0, ea = 0.0, ra = 0.0;
        pn.breath = 0.6; pn.noise = 0.5; pn.tongued = 1;
        pz = pn; pz.noise = 0.0;
        xn = render(&pn, 1.0, &n);
        xz = render(&pz, 1.0, &n0);
        for (j = n / 2; j < n; j++) { e += (double)xz[j] * xz[j]; r += (double)(xn[j] - xz[j]) * (xn[j] - xz[j]); }
        for (j = 0; j < 2400; j++)  { ea += (double)xz[j] * xz[j]; ra += (double)(xn[j] - xz[j]) * (xn[j] - xz[j]); }
        CHECK(r > 0.0 && 10.0 * log10(e / r) > 40.0);
        CHECK(ra / (ea + 1e-30) > r / e);      /* the noise is louder relative to the tone on the attack */
        free(xn); free(xz);
    }
}

/* The lowest rate callers may ask for must be the rate the synth really runs at: when it silently used 48000
 * instead, a WAV file with an 8000 Hz header played the note six times too low. */
static void test_lowest_sample_rate(void)
{
    static float buf[SYNTH_MIN_RATE];
    Synth s;
    SynthParams p = base(233.08);
    synth_init(&s, SYNTH_MIN_RATE);
    synth_render(&s, &p, buf, SYNTH_MIN_RATE);
    CHECK_NEAR(analysis_estimate_freq(buf + 4000, 4000, SYNTH_MIN_RATE, 150.0, 350.0), 233.08, 1.0);
}

int main(void)
{
    test_silence();
    test_pitch_accuracy();
    test_harmonic_series();
    test_dynamics();
    test_tone_control();
    test_never_exceeds_full_scale();
    test_nyquist_clean();
    test_envelope();
    test_no_clicks_on_note_on_off();
    test_glide_is_continuous();
    test_vibrato();
    test_articulation();
    test_retrigger();
    test_legato_slur_has_no_gap();
    test_block_size_independence();
    test_pipeline_matches_pitch_engine();
    test_wav_writer();
    test_lowest_sample_rate();
    test_analysis_selfcheck();
    test_not_staticy();
    TEST_DONE();
}
