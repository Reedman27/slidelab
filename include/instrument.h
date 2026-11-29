#ifndef SLIDELAB_INSTRUMENT_H
#define SLIDELAB_INSTRUMENT_H
#include "instrument_profile.h"
#include "valve.h"
#include "pitch.h"

typedef struct Instrument {
    const InstrumentProfile *profile;
    double     s;        /* normalized slide coordinate */
    ValveState valves;
    int        partial;
} Instrument;

void instrument_init(Instrument *i, const InstrumentProfile *p);
void instrument_set_slide(Instrument *i, double s);
void instrument_set_partial(Instrument *i, int partial);
void instrument_pitch(const Instrument *i, PitchResult *out);
#endif
