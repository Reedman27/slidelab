#include "pitch.h"
#include "slide.h"
#include "valve.h"
#include <math.h>

/* L = L_main + L_valves + 2 * (slide extension). The slide has two legs. */
double pitch_effective_length_m(const InstrumentProfile *p, double s, unsigned valve_mask)
{
    return p->main_length_m + valve_extra_length_m(p, valve_mask) + 2.0 * slide_acoustic_ext_m(p, s);
}

/* f_n = n c / 2L  (open-open idealisation; partial 1 is the pedal). */
double pitch_partial_freq_hz(const InstrumentProfile *p, double length_m, int partial)
{
    if (partial < 1) partial = 1;
    return partial * p->speed_of_sound_mps / (2.0 * length_m);
}

void pitch_describe(double f, PitchResult *r)
{
    static const char *names[12] = {"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
    int pc, i;
    r->freq_hz = f;
    r->midi_exact = 69.0 + 12.0 * log2(f / SL_A4_HZ);
    r->midi_note = (int)lround(r->midi_exact);
    r->cents = (r->midi_exact - r->midi_note) * 100.0;
    r->et_freq_hz = SL_A4_HZ * exp2((r->midi_note - 69) / 12.0);
    pc = ((r->midi_note % 12) + 12) % 12;
    r->octave = (int)floor(r->midi_note / 12.0) - 1;
    for (i = 0; i < 2 && names[pc][i]; i++) r->name[i] = names[pc][i];
    r->name[i] = '\0';
}

/* Slide coordinate of the in-tune position `semitones` below the open note of this valve combination.
 * The open tube with valves is Lv = L_main + L_valves; k semitones lower needs Lv * 2^(k/12), so the slide
 * must add Lv * (2^(k/12) - 1) of tube, half of it per leg. That acoustic extension is then mapped back to a
 * physical slide position through the (possibly calibrated) markers: the inverse of slide_acoustic_ext_m().
 * With no valve this lands exactly on the position markers. Returns -1.0 if the position is past the 7th. */
double pitch_valve_position_s(const InstrumentProfile *p, unsigned valve_mask, int semitones)
{
    double lv = p->main_length_m + valve_extra_length_m(p, valve_mask);
    double ext = 0.5 * lv * (exp2(semitones / 12.0) - 1.0);
    int k;
    if (semitones < 0 || p->slide_travel_m <= 0.0) return -1.0;
    if (ext > p->ideal_ext_m[SL_NUM_POSITIONS - 1] * (1.0 + 1e-12)) return -1.0;
    for (k = 0; k < SL_NUM_POSITIONS - 1; k++) {
        double a = p->ideal_ext_m[k], b = p->ideal_ext_m[k + 1];
        if (ext <= b || k == SL_NUM_POSITIONS - 2) {
            double t = b > a ? (ext - a) / (b - a) : 0.0;
            double d = p->marker_ext_m[k] + t * (p->marker_ext_m[k + 1] - p->marker_ext_m[k]);
            return slide_clamp(d / p->slide_travel_m);
        }
    }
    return -1.0;
}

void pitch_compute(const InstrumentProfile *p, double s, unsigned valve_mask, int partial, PitchResult *out)
{
    if (partial < 1) partial = 1;
    out->partial = partial;
    out->length_m = pitch_effective_length_m(p, s, valve_mask);
    pitch_describe(pitch_partial_freq_hz(p, out->length_m, partial), out);
}
