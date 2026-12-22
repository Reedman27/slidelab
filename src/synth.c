#include "synth.h"
#include <math.h>
#include <string.h>

#define TWO_PI   6.283185307179586476925286766559
/* Tuned in 0.4.2 against measurements (see synth_partial_phases and the noise block in render_sub):
   output gain leaves the soft limiter transparent at full breath and normal volume (peak ~0.55);
   sustained breath noise sits ~45 dB under the tone, ~6 dB more on a tongued attack. */
#define PHASE_RULE(k) (2.39996322972865332 * (double)(k) * (double)(k))  /* golden angle * k^2 */
#define GAIN_K  0.30
#define NOISE_K 0.16
#define LN10_20  0.11512925464970228   /* ln(10)/20: dB -> natural-log amplitude */

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
static double smooth01(double e) { return e * e * (3.0 - 2.0 * e); }

/* Fixed phase offset per partial. With every partial in phase (0.4.x) the waveform has tall narrow
   peaks (crest factor 4-6), which drove the soft limiter at full breath and added grit. A quadratic
   (Schroeder-style) phase, here golden angle * k^2 (crest 3.7 -> 2.2 measured), spreads the energy over the period; the ear does not hear the phase of a
   steady harmonic tone. The fundamental keeps phase 0. Independent of pitch, so nothing jumps when
   the number of partials changes. */
void synth_partial_phases(double *c, double *s)
{
    int k;
    for (k = 0; k <= SYNTH_MAX_HARMONICS; k++) {
        double ph = k <= 1 ? 0.0 : PHASE_RULE(k);
        c[k] = cos(ph);
        s[k] = sin(ph);
    }
}

void synth_params_default(SynthParams *p)
{
    memset(p, 0, sizeof *p);
    p->freq_hz = 116.54;
    p->breath = 0.75;
    p->tone = 0.5;
    p->volume = 0.8;
    p->attack_ms = 25.0;
    p->release_ms = 90.0;
    p->vibrato_depth_cents = 22.0;
    p->vibrato_rate_hz = 5.3;
    p->noise = 0.5;
    p->tongued = 1;
}

void synth_reset(Synth *s)
{
    double sr = s->sr;
    memset(s, 0, sizeof *s);
    s->sr = sr;
    s->rng = 0x9E3779B9u;
    /* breath noise lives roughly in 400 Hz - 2.5 kHz; both edges 12 dB/octave so it does not reach up
       into the treble as hiss (0.4.x used single poles at 500 Hz / 5 kHz: audible as static) */
    s->nz_chp = 1.0 - exp(-TWO_PI * 400.0 / sr);
    s->nz_clp = 1.0 - exp(-TWO_PI * 2500.0 / sr);
    synth_partial_phases(s->ph_c, s->ph_s);
}

void synth_init(Synth *s, double sample_rate)
{
    memset(s, 0, sizeof *s);
    s->sr = sample_rate >= SYNTH_MIN_RATE ? sample_rate : 48000.0;
    synth_reset(s);
}

/* Spectral model.
 *  - Source: each harmonic steps down by `slope` dB; the step shrinks as the player blows harder
 *    (the brass rule: upper harmonics grow faster than the fundamental).
 *  - Bell: radiates low frequencies poorly (high-pass, corner ~180 Hz) and cuts off high ones
 *    (low-pass, corner rises with dynamics).
 * Normalised to unit RMS so loudness is controlled separately and independent of brightness. */
void synth_harmonic_amplitudes(double f0, double dyn, double tone, double sr, double *a, int *nh_out)
{
    int nh = (int)floor(0.45 * sr / f0), k;
    double ts, slope, fc, sum2 = 0.0, rms;

    if (nh > SYNTH_MAX_HARMONICS) nh = SYNTH_MAX_HARMONICS;
    if (nh < 1) nh = 1;
    dyn = clampd(dyn, 0.0, 1.0);
    tone = clampd(tone, 0.0, 1.0);
    ts = 0.6 + 0.8 * tone;
    slope = (0.8 + 4.5 * pow(1.0 - dyn, 1.2)) / ts;
    fc = (900.0 + 1700.0 * dyn) * ts;

    a[0] = 0.0;
    for (k = 1; k <= nh; k++) {
        double f = k * f0, x = f / 180.0, q = f / fc;
        double hp = x / sqrt(1.0 + x * x);
        double lp = 1.0 / sqrt(1.0 + q * q * q * q);
        a[k] = exp(-slope * (k - 1) * LN10_20) * hp * lp;
        sum2 += a[k] * a[k];
    }
    rms = sqrt(0.5 * sum2);
    if (rms < 1e-12) rms = 1.0;
    for (k = 1; k <= nh; k++) a[k] /= rms;
    for (k = nh + 1; k <= SYNTH_MAX_HARMONICS; k++) a[k] = 0.0;
    if (nh_out) *nh_out = nh;
}

static void render_sub(Synth *s, const SynthParams *p, float *out, int m)
{
    const double sr = s->sr, dt = (double)m / sr;
    const double ftarget = clampd(p->freq_hz, 20.0, 5000.0);
    const double breath = clampd(p->breath, 0.0, 1.0);
    const double tone = clampd(p->tone, 0.0, 1.0);
    const double vol = clampd(p->volume, 0.0, 1.5);
    const double att = (p->attack_ms > 1.0 ? p->attack_ms : 1.0) * 1e-3;
    const double rel = (p->release_ms > 1.0 ? p->release_ms : 1.0) * 1e-3;
    const double tlog = log2(ftarget);
    const int gate = p->gate != 0;
    double noise_amt, diff, tau, vt, step, vlog, f_end, f_start, dyn, lvl_t, al, chiff, dyn_eff, fmax, gain;
    double a_new[SYNTH_MAX_HARMONICS + 1], cur[SYNTH_MAX_HARMONICS + 1], dlt[SYNTH_MAX_HARMONICS + 1];
    int nh_new, nh, i, k;

    if (!s->started) { s->cur_log = tlog; s->last_retrig = p->retrigger; s->started = 1; }

    /* --- gate edges and re-articulation requests --- */
    if (gate && (s->state == SYN_IDLE || s->state == SYN_RELEASE)) {
        if (s->state == SYN_IDLE) { s->cur_log = tlog; s->env = 0.0; }  /* a fresh note starts at pitch */
        s->state = SYN_ATTACK;
        s->note_time = 0.0;
    } else if (!gate && (s->state == SYN_ATTACK || s->state == SYN_SUSTAIN || s->state == SYN_RETRIG)) {
        s->state = SYN_RELEASE;
    }
    if (p->retrigger != s->last_retrig) {
        s->last_retrig = p->retrigger;
        if ((s->state == SYN_ATTACK || s->state == SYN_SUSTAIN) && s->env > 0.02) s->state = SYN_RETRIG;
    }

    if (s->state == SYN_IDLE) {
        memset(out, 0, (size_t)m * sizeof *out);
        s->cur_log = tlog;
        s->f_prev = ftarget;
        s->nh = 1;
        memset(s->amp, 0, sizeof s->amp);
        return;
    }

    /* --- pitch: smoothed slide/valve motion; big jumps (partial changes) take a lip-slur glide --- */
    diff = tlog - s->cur_log;
    tau = fabs(diff) > 0.0583 ? 0.020 : 0.006;
    s->cur_log += diff * (1.0 - exp(-dt / tau));

    /* --- vibrato: delayed fade-in after the attack, fade-out on release / switch-off --- */
    vt = (p->vibrato && (s->state == SYN_ATTACK || s->state == SYN_SUSTAIN))
             ? smooth01(clampd((s->note_time - 0.18) / 0.25, 0.0, 1.0)) : 0.0;
    step = dt / 0.20;
    if (s->vib_amt < vt) s->vib_amt = s->vib_amt + step > vt ? vt : s->vib_amt + step;
    else                 s->vib_amt = s->vib_amt - step < vt ? vt : s->vib_amt - step;
    s->vib_phase += p->vibrato_rate_hz * dt;
    s->vib_phase -= floor(s->vib_phase);
    vlog = s->vib_amt * (p->vibrato_depth_cents / 1200.0) * sin(TWO_PI * s->vib_phase);
    f_end = exp2(s->cur_log + vlog);
    f_start = s->f_prev > 0.0 ? s->f_prev : f_end;

    /* --- loudness and spectral brightness --- */
    dyn = breath > 0.03 ? (breath - 0.03) / 0.97 : 0.0;
    lvl_t = dyn > 0.0 ? exp(-(1.0 - dyn) * 36.0 * LN10_20) : 0.0;     /* 0 .. -36 dB */
    al = 1.0 - exp(-dt / 0.012);
    s->level += (lvl_t - s->level) * al;
    s->dyn += (dyn - s->dyn) * al;
    chiff = (p->tongued && s->state == SYN_ATTACK) ? 0.30 * exp(-s->note_time / 0.035) : 0.0;
    dyn_eff = s->dyn + chiff > 1.0 ? 1.0 : s->dyn + chiff;

    fmax = f_start > f_end ? f_start : f_end;
    synth_harmonic_amplitudes(fmax, dyn_eff, tone, sr, a_new, &nh_new);
    nh = s->nh > nh_new ? s->nh : nh_new;
    for (k = 1; k <= nh; k++) { cur[k] = s->amp[k]; dlt[k] = (a_new[k] - s->amp[k]) / m; }

    gain = GAIN_K * vol * s->level;
    noise_amt = clampd(p->noise, 0.0, 1.0) * NOISE_K * (1.0 + (p->tongued ? 3.0 * exp(-s->note_time / 0.04) : 0.0));

    for (i = 0; i < m; i++) {
        double g, f, ang, s1, c1, c2, sm2, sm1, cm2, cm1, sum, w, nz, pulse, x;

        switch (s->state) {
        case SYN_ATTACK:
            s->env += 1.0 / (att * sr);
            if (s->env >= 1.0) { s->env = 1.0; s->state = SYN_SUSTAIN; }
            break;
        case SYN_RELEASE:
            s->env -= 1.0 / (rel * sr);
            if (s->env <= 0.0) { s->env = 0.0; s->state = SYN_IDLE; }
            break;
        case SYN_RETRIG:                       /* quick dip, then a new attack at the new pitch */
            s->env -= 1.0 / (0.006 * sr);
            if (s->env <= 0.0) { s->env = 0.0; s->state = SYN_ATTACK; s->note_time = 0.0; s->cur_log = tlog; }
            break;
        default:
            break;
        }
        g = smooth01(s->env);

        f = f_start + (f_end - f_start) * ((double)(i + 1) / (double)m);
        s->phase += f / sr;
        s->phase -= floor(s->phase);
        ang = TWO_PI * s->phase;
        s1 = sin(ang);
        c1 = cos(ang);
        c2 = 2.0 * c1;
        cur[1] += dlt[1];
        sum = cur[1] * (s1 * s->ph_c[1] + c1 * s->ph_s[1]);
        sm2 = 0.0; sm1 = s1;
        cm2 = 1.0; cm1 = c1;
        for (k = 2; k <= nh; k++) {            /* Chebyshev recurrence: sin(k a) = 2 cos(a) sin((k-1) a) - sin((k-2) a), same for cos */
            double sk = c2 * sm1 - sm2, ck = c2 * cm1 - cm2;
            cur[k] += dlt[k];
            sum += cur[k] * (sk * s->ph_c[k] + ck * s->ph_s[k]);   /* sin(k a + phi_k) */
            sm2 = sm1; sm1 = sk;
            cm2 = cm1; cm1 = ck;
        }

        /* breath noise: band-limited, and pulsed by the lip opening so it fuses with the tone instead
           of sitting on top of it as static; strongest on a tongued attack, quiet while sustaining */
        s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5;
        w = (double)(int)s->rng / 2147483648.0;
        s->nz_h1 += (w - s->nz_h1) * s->nz_chp;
        w -= s->nz_h1;
        s->nz_h2 += (w - s->nz_h2) * s->nz_chp;
        w -= s->nz_h2;
        s->nz_l1 += (w - s->nz_l1) * s->nz_clp;
        s->nz_l2 += (s->nz_l1 - s->nz_l2) * s->nz_clp;
        pulse = 0.5 * (1.0 + s1);
        nz = s->nz_l2 * (0.2 + 0.8 * pulse * pulse) * noise_amt;

        x = gain * g * (sum + nz);
        x = x / sqrt(sqrt(1.0 + x * x * x * x));       /* transparent soft limiter, saturates at +-1 */
        out[i] = (x == x) ? (float)x : 0.0f;
    }

    for (k = 1; k <= nh; k++) s->amp[k] = cur[k];
    for (k = nh + 1; k <= SYNTH_MAX_HARMONICS; k++) s->amp[k] = 0.0;
    s->nh = nh_new;
    s->f_prev = f_end;
    if (s->state == SYN_ATTACK || s->state == SYN_SUSTAIN) s->note_time += dt;
}

void synth_render(Synth *s, const SynthParams *p, float *out, int n)
{
    int done = 0;
    while (done < n) {
        int m = n - done;
        if (m > SYNTH_SUBBLOCK) m = SYNTH_SUBBLOCK;
        render_sub(s, p, out + done, m);
        done += m;
    }
}
