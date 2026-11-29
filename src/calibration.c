#include "calibration.h"
#include "configfile.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(char *err, size_t cap, const char *fmt, const char *arg)
{
    if (err && cap) snprintf(err, cap, fmt, arg ? arg : "");
    return -1;
}

static void slug(const InstrumentProfile *p, char *out, size_t cap)
{
    size_t i, o = 0;
    for (i = 0; p->short_name[i] && o + 1 < cap; i++) {
        unsigned char c = (unsigned char)p->short_name[i];
        out[o++] = isalnum(c) ? (char)tolower(c) : '_';
    }
    if (o == 0 && cap > 1) out[o++] = 'x';
    out[o] = '\0';
}

int calibration_path(const InstrumentProfile *p, const char *dir, char *out, size_t cap)
{
    char name[48], sl[32];
    slug(p, sl, sizeof sl);
    snprintf(name, sizeof name, "%s.cal.json", sl);
    return config_file_path(dir, name, out, cap);
}

static int valid_trims(const InstrumentProfile *p, char *err, size_t cap)
{
    int i;
    for (i = 1; i < SL_NUM_POSITIONS; i++)
        if (!(fabs(p->position_trim_cents[i]) <= CAL_MAX_POSITION_TRIM)) return fail(err, cap, "position trim out of range (+-45 cents)%s", NULL);
    for (i = 0; i < p->valve_count; i++)
        if (!(fabs(p->valve_trim_cents[i]) <= CAL_MAX_VALVE_TRIM)) return fail(err, cap, "valve trim out of range (+-50 cents)%s", NULL);
    return 0;
}

int calibration_load(InstrumentProfile *p, const char *path, char *err, size_t errcap)
{
    InstrumentProfile backup;
    char *buf;
    int missing = 0;

    buf = config_read_text(path, 16384, &missing);
    if (!buf) return missing ? 1 : fail(err, errcap, "cannot read calibration file (empty, too large or unreadable)%s", NULL);
    if (!strstr(buf, "_trim_cents")) { free(buf); return fail(err, errcap, "no calibration data in file%s", NULL); }
    backup = *p;
    if (profile_parse_trims(buf, p, err, errcap) != 0 || valid_trims(p, err, errcap) != 0 || profile_derive(p, err, errcap) != 0) {
        *p = backup;                      /* a bad file never leaves the profile half-modified */
        free(buf);
        return -1;
    }
    free(buf);
    return 0;
}

int calibration_save(const InstrumentProfile *p, const char *path, char *err, size_t errcap)
{
    char text[1024];
    size_t o = 0;
    int i;
    o += (size_t)snprintf(text + o, sizeof text - o, "{\n  \"profile\": \"%s\",\n  \"position_trim_cents\": [", p->short_name);
    for (i = 0; i < SL_NUM_POSITIONS; i++)
        o += (size_t)snprintf(text + o, sizeof text - o, "%s%.3f", i ? ", " : "", i == 0 ? 0.0 : p->position_trim_cents[i]);
    o += (size_t)snprintf(text + o, sizeof text - o, "]");
    for (i = 0; i < p->valve_count; i++)
        o += (size_t)snprintf(text + o, sizeof text - o, ",\n  \"valve%d_trim_cents\": %.3f", i + 1, p->valve_trim_cents[i]);
    snprintf(text + o, sizeof text - o, "\n}\n");
    return config_write_text(path, text, err, errcap);
}

int cal_param_count(const InstrumentProfile *p) { return (SL_NUM_POSITIONS - 1) + p->valve_count; }
int cal_param_is_position(int idx) { return idx >= 0 && idx < SL_NUM_POSITIONS - 1; }

void cal_param_name(const InstrumentProfile *p, int idx, char *out, size_t cap)
{
    if (cal_param_is_position(idx)) snprintf(out, cap, "Position %d", idx + 2);
    else snprintf(out, cap, "%s valve", p->valve_name[idx - (SL_NUM_POSITIONS - 1)]);
}

double cal_param_get(const InstrumentProfile *p, int idx)
{
    return cal_param_is_position(idx) ? p->position_trim_cents[idx + 1] : p->valve_trim_cents[idx - (SL_NUM_POSITIONS - 1)];
}

int cal_param_set(InstrumentProfile *p, int idx, double cents, char *err, size_t errcap)
{
    InstrumentProfile backup = *p;
    double lim = cal_param_is_position(idx) ? CAL_MAX_POSITION_TRIM : CAL_MAX_VALVE_TRIM;
    if (idx < 0 || idx >= cal_param_count(p)) return fail(err, errcap, "no such calibration parameter%s", NULL);
    if (cents > lim) cents = lim;
    if (cents < -lim) cents = -lim;
    if (cal_param_is_position(idx)) p->position_trim_cents[idx + 1] = cents;
    else p->valve_trim_cents[idx - (SL_NUM_POSITIONS - 1)] = cents;
    if (profile_derive(p, err, errcap) != 0) { *p = backup; return -1; }
    return 0;
}

double cal_param_physical_cm(const InstrumentProfile *p, int idx)
{
    return cal_param_is_position(idx) ? p->marker_ext_m[idx + 1] * 100.0 : p->valve_extra_m[idx - (SL_NUM_POSITIONS - 1)] * 100.0;
}

int cal_all_zero(const InstrumentProfile *p)
{
    int i;
    for (i = 0; i < cal_param_count(p); i++) if (cal_param_get(p, i) != 0.0) return 0;
    return 1;
}

void cal_reset_all(InstrumentProfile *p)
{
    int i;
    for (i = 1; i < SL_NUM_POSITIONS; i++) p->position_trim_cents[i] = 0.0;
    for (i = 0; i < p->valve_count; i++) p->valve_trim_cents[i] = 0.0;
    profile_derive(p, NULL, 0);
}
