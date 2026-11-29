#include "instrument.h"
#include "slide.h"

void instrument_init(Instrument *i, const InstrumentProfile *p)
{
    i->profile = p;
    i->s = 0.0;
    valve_state_init(&i->valves);
    i->partial = p->default_partial;
}

void instrument_set_slide(Instrument *i, double s) { i->s = slide_clamp(s); }

void instrument_set_partial(Instrument *i, int partial)
{
    if (partial < 1) partial = 1;
    if (partial > i->profile->max_partial) partial = i->profile->max_partial;
    i->partial = partial;
}

void instrument_pitch(const Instrument *i, PitchResult *out)
{
    pitch_compute(i->profile, i->s, i->valves.mask, i->partial, out);
}
