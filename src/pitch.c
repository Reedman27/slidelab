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

void pitch_compute(const InstrumentProfile *p, double s, unsigned valve_mask, int partial, PitchResult *out)
{
    if (partial < 1) partial = 1;
    out->partial = partial;
    out->length_m = pitch_effective_length_m(p, s, valve_mask);
    pitch_describe(pitch_partial_freq_hz(p, out->length_m, partial), out);
}
