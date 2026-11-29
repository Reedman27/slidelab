#ifndef SLIDELAB_CALIBRATION_H
#define SLIDELAB_CALIBRATION_H
#include <stddef.h>
#include "instrument_profile.h"

/* User calibration: the "user-adjusted intonation" layer. Each instrument profile can carry a small
 * per-user file that overrides its trims, so real-horn measurements survive restarts without editing
 * the shipped profile JSON.
 *
 *   Position trims   where positions 2..7 physically sit on the slide (cents of position).
 *   Valve trims      length of each attachment's tubing (cents of pitch).
 *
 * No SDL here; everything is unit-tested offline. */

/* Positions are 100 cents apart, so +-45 can never make two neighbouring markers cross. */
#define CAL_MAX_POSITION_TRIM 45.0
#define CAL_MAX_VALVE_TRIM    50.0

/* File for this profile: <dir>/<slug>.cal.json. dir NULL = $SLIDELAB_CONFIG_DIR, else
 * $XDG_CONFIG_HOME/slidelab, else $HOME/.config/slidelab. Returns 0, or -1 if no directory can be found. */
int calibration_path(const InstrumentProfile *p, const char *dir, char *out, size_t cap);

/* Returns 0 = loaded and applied, 1 = no file (not an error), -1 = bad file (profile left unchanged). */
int calibration_load(InstrumentProfile *p, const char *path, char *err, size_t errcap);

/* Writes the profile's current trims (creating directories, replacing the file atomically). 0 on success. */
int calibration_save(const InstrumentProfile *p, const char *path, char *err, size_t errcap);

/* Editable parameters, in display order: positions 2..7, then each valve. */
int    cal_param_count(const InstrumentProfile *p);
void   cal_param_name(const InstrumentProfile *p, int idx, char *out, size_t cap);
double cal_param_get(const InstrumentProfile *p, int idx);                  /* cents */
int    cal_param_set(InstrumentProfile *p, int idx, double cents, char *err, size_t errcap);  /* clamps; rolls back on failure */
double cal_param_physical_cm(const InstrumentProfile *p, int idx);          /* marker distance / valve tubing length */
int    cal_param_is_position(int idx);
int    cal_all_zero(const InstrumentProfile *p);
void   cal_reset_all(InstrumentProfile *p);
#endif
