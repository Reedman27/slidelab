#ifndef SLIDELAB_INSTRUMENT_PROFILE_H
#define SLIDELAB_INSTRUMENT_PROFILE_H

#include <stddef.h>
#include "slidelab.h"

typedef enum { SL_VALVES_INDEPENDENT = 0, SL_VALVES_DEPENDENT = 1 } ValveMode;

typedef struct InstrumentProfile {
    /* ---- loaded from JSON ---- */
    char   name[64];
    char   short_name[16];
    char   key_name[8];              /* "Bb", "Eb" (ASCII; UI prettifies) */
    double fundamental_hz;           /* partial 1 (pedal), 1st position, no valves */
    double speed_of_sound_mps;
    double bore_mm;                  /* informational in 0.1 */
    double bell_mm;                  /* informational in 0.1 */
    double position_trim_cents[SL_NUM_POSITIONS]; /* calibration; [0] ignored */

    int       valve_count;           /* 0..2 */
    ValveMode valve_mode;
    char      valve_name[SL_MAX_VALVES][8];
    double    valve_semitones[SL_MAX_VALVES];   /* nominal drop in pitch */
    double    valve_trim_cents[SL_MAX_VALVES];  /* calibration */
    double    combined_semitones;                /* dependent systems only */
    char      config_name[4][8];     /* indexed by valve bitmask */

    int max_partial;
    int default_partial;

    /* ---- derived by profile_derive() ---- */
    double main_length_m;                         /* acoustic length, no valves, 1st pos */
    double ideal_ext_m[SL_NUM_POSITIONS];         /* one-leg slide extension for ideal ET positions */
    double marker_ext_m[SL_NUM_POSITIONS];        /* where position k physically sits (calibrated) */
    double slide_travel_m;                        /* physical travel to 7th position (s = 1) */
    double valve_extra_m[SL_MAX_VALVES];          /* added tubing, valve pressed alone */
    double combined_extra_m;                      /* added tubing, both valves pressed */
} InstrumentProfile;

int profile_derive(InstrumentProfile *p, char *err, size_t errcap);
/* Parse calibration keys only (position_trim_cents, valveN_trim_cents); does not re-derive. */
int profile_parse_trims(const char *json, InstrumentProfile *p, char *err, size_t errcap);
int profile_load(const char *path, InstrumentProfile *out, char *err, size_t errcap);

#endif
