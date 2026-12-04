#ifndef SLIDELAB_PITCH_H
#define SLIDELAB_PITCH_H
#include "instrument_profile.h"

typedef struct PitchResult {
    int    partial;
    double length_m;     /* effective acoustic length */
    double freq_hz;
    double midi_exact;   /* fractional MIDI note number (A4 = 69) */
    int    midi_note;    /* nearest equal-tempered note */
    double cents;        /* deviation from that note, -50..+50 */
    double et_freq_hz;   /* frequency of that equal-tempered note */
    char   name[4];      /* "Bb", "C", ... (ASCII) */
    int    octave;       /* scientific pitch notation, C4 = middle C */
} PitchResult;

double pitch_effective_length_m(const InstrumentProfile *p, double s, unsigned valve_mask);
double pitch_partial_freq_hz(const InstrumentProfile *p, double length_m, int partial);
void   pitch_describe(double freq_hz, PitchResult *out);
void   pitch_compute(const InstrumentProfile *p, double s, unsigned valve_mask, int partial, PitchResult *out);
/* Slide coordinate s of the in-tune position `semitones` (0, 1, 2 ...) below the open note of this valve
 * combination: the "F-side positions" when the F trigger is down. With no valve it equals slide_marker_s().
 * Returns -1.0 if that position lies past the 7th-position marker (e.g. low B on a Bb/F tenor). */
double pitch_valve_position_s(const InstrumentProfile *p, unsigned valve_mask, int semitones);
#endif
