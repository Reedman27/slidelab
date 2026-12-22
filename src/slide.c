#include "slide.h"
#include <math.h>

double slide_clamp(double s)
{
    if (!(s > 0.0)) return 0.0;      /* also catches NaN, which would reach the pitch as "nan Hz" */
    if (s > 1.0) return 1.0;
    return s;
}

double slide_physical_m(const InstrumentProfile *p, double s)
{
    return slide_clamp(s) * p->slide_travel_m;
}

/* Piecewise-linear map from physical distance to ideal acoustic extension through
 * the seven calibrated marker points. With zero trims this is the identity. */
double slide_acoustic_ext_m(const InstrumentProfile *p, double s)
{
    double D = slide_physical_m(p, s);
    int k;
    for (k = 0; k < SL_NUM_POSITIONS - 1; k++) {
        if (D <= p->marker_ext_m[k + 1] || k == SL_NUM_POSITIONS - 2) {
            double span = p->marker_ext_m[k + 1] - p->marker_ext_m[k];
            double t = span > 0.0 ? (D - p->marker_ext_m[k]) / span : 0.0;
            return p->ideal_ext_m[k] + t * (p->ideal_ext_m[k + 1] - p->ideal_ext_m[k]);
        }
    }
    return 0.0;
}

double slide_marker_s(const InstrumentProfile *p, int k)
{
    if (k < 0) k = 0;
    if (k >= SL_NUM_POSITIONS) k = SL_NUM_POSITIONS - 1;
    return p->slide_travel_m > 0.0 ? p->marker_ext_m[k] / p->slide_travel_m : 0.0;
}

double slide_position_equiv(const InstrumentProfile *p, double s)
{
    double d = slide_acoustic_ext_m(p, s);
    return 1.0 + 12.0 * log2(1.0 + 2.0 * d / p->main_length_m);
}
