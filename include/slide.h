#ifndef SLIDELAB_SLIDE_H
#define SLIDELAB_SLIDE_H
#include "instrument_profile.h"

/* s in [0,1]: 0 = fully retracted, 1 = 7th position marker. Linear in physical distance. */
double slide_clamp(double s);
double slide_physical_m(const InstrumentProfile *p, double s);      /* one-leg physical extension */
double slide_acoustic_ext_m(const InstrumentProfile *p, double s);  /* one-leg extension used by the acoustics */
double slide_marker_s(const InstrumentProfile *p, int pos_index);   /* pos_index 0..6 -> s of that position */
double slide_position_equiv(const InstrumentProfile *p, double s);  /* continuous "position number", 1.0 = first */
#endif
