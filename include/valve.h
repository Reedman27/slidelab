#ifndef SLIDELAB_VALVE_H
#define SLIDELAB_VALVE_H
#include "instrument_profile.h"

/* Bit 0 = valve 1 (F), bit 1 = valve 2 (Gb). The mask is what the acoustics see;
 * travel[] is only for animation. */
typedef struct ValveState {
    unsigned mask;
    double   travel[SL_MAX_VALVES];  /* 0 = released, 1 = pressed */
} ValveState;

void     valve_state_init(ValveState *v);
void     valve_set(ValveState *v, const InstrumentProfile *p, int idx, int down);
void     valve_toggle(ValveState *v, const InstrumentProfile *p, int idx);
void     valve_animate(ValveState *v, double dt);
void     valve_snap(ValveState *v);
unsigned valve_effective_mask(const InstrumentProfile *p, unsigned mask);
double   valve_extra_length_m(const InstrumentProfile *p, unsigned mask);
const char *valve_config_label(const InstrumentProfile *p, unsigned mask);
#endif
