#include "valve.h"
#include <math.h>
#include <string.h>

void valve_state_init(ValveState *v) { memset(v, 0, sizeof *v); }

/* What the air actually sees. The lever state (mask) is kept as the player left it; this is what the
 * acoustics and the configuration label use.
 * Dependent (stacked) double valve: the second valve sits on the F attachment's tubing, so its lever
 * does nothing unless the first valve is also down. */
unsigned valve_effective_mask(const InstrumentProfile *p, unsigned mask)
{
    mask &= (1u << p->valve_count) - 1u;
    if (p->valve_mode == SL_VALVES_DEPENDENT && p->valve_count == 2 && !(mask & 1u)) mask = 0;
    return mask;
}

void valve_set(ValveState *v, const InstrumentProfile *p, int idx, int down)
{
    if (idx < 0 || idx >= p->valve_count) return;
    if (down) v->mask |= (1u << idx);
    else      v->mask &= ~(1u << idx);
}

void valve_toggle(ValveState *v, const InstrumentProfile *p, int idx)
{
    if (idx < 0 || idx >= p->valve_count) return;
    v->mask ^= (1u << idx);
}

void valve_animate(ValveState *v, double dt)
{
    int i;
    double step = 14.0 * dt;
    for (i = 0; i < SL_MAX_VALVES; i++) {
        double target = ((v->mask >> i) & 1u) ? 1.0 : 0.0;
        double d = target - v->travel[i];
        if (fabs(d) <= step) v->travel[i] = target;
        else v->travel[i] += d > 0 ? step : -step;
    }
}

void valve_snap(ValveState *v)
{
    int i;
    for (i = 0; i < SL_MAX_VALVES; i++) v->travel[i] = ((v->mask >> i) & 1u) ? 1.0 : 0.0;
}

double valve_extra_length_m(const InstrumentProfile *p, unsigned mask)
{
    mask = valve_effective_mask(p, mask);
    if (mask == 0) return 0.0;
    if (mask == 3) return p->combined_extra_m;
    return p->valve_extra_m[mask == 1 ? 0 : 1];
}

const char *valve_config_label(const InstrumentProfile *p, unsigned mask)
{
    return p->config_name[valve_effective_mask(p, mask) & 3u];
}
