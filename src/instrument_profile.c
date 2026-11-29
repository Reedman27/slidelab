#include "instrument_profile.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- minimal flat-JSON reader: "key": number | "string" | [numbers] ---- */

static const char *find_key(const char *buf, const char *key)
{
    char pat[96];
    size_t n;
    const char *p = buf;
    snprintf(pat, sizeof pat, "\"%s\"", key);
    n = strlen(pat);
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + n;
        while (isspace((unsigned char)*q)) q++;
        if (*q == ':') {
            q++;
            while (isspace((unsigned char)*q)) q++;
            return q;
        }
        p += n;
    }
    return NULL;
}

static int get_num(const char *buf, const char *key, double *out)
{
    const char *q = find_key(buf, key);
    char *end;
    double v;
    if (!q) return 0;
    v = strtod(q, &end);
    if (end == q) return 0;
    *out = v;
    return 1;
}

static int get_str(const char *buf, const char *key, char *out, size_t cap)
{
    const char *q = find_key(buf, key);
    size_t i = 0;
    if (!q || *q != '"') return 0;
    q++;
    while (*q && *q != '"' && i + 1 < cap) out[i++] = *q++;
    out[i] = '\0';
    return 1;
}

/* returns number of values read, -1 if key absent */
static int get_arr(const char *buf, const char *key, double *out, int n)
{
    const char *q = find_key(buf, key);
    int i;
    if (!q || *q != '[') return -1;
    q++;
    for (i = 0; i < n; i++) {
        char *end;
        double v;
        while (isspace((unsigned char)*q) || *q == ',') q++;
        v = strtod(q, &end);
        if (end == q) return i;
        out[i] = v;
        q = end;
    }
    return n;
}

static int fail(char *err, size_t cap, const char *fmt, const char *a)
{
    if (err && cap) snprintf(err, cap, fmt, a ? a : "");
    return 1;
}

int profile_derive(InstrumentProfile *p, char *err, size_t errcap)
{
    int k, v;
    double L0;

    if (!(p->fundamental_hz >= 20.0 && p->fundamental_hz <= 2000.0))
        return fail(err, errcap, "fundamental_hz out of range (20..2000)%s", NULL);
    if (!(p->speed_of_sound_mps >= 300.0 && p->speed_of_sound_mps <= 380.0))
        return fail(err, errcap, "speed_of_sound_mps out of range (300..380)%s", NULL);
    if (p->valve_count < 0 || p->valve_count > SL_MAX_VALVES)
        return fail(err, errcap, "valve_count must be 0..2%s", NULL);

    L0 = p->speed_of_sound_mps / (2.0 * p->fundamental_hz);
    p->main_length_m = L0;

    for (k = 0; k < SL_NUM_POSITIONS; k++) {
        p->ideal_ext_m[k] = 0.5 * L0 * (exp2(k / 12.0) - 1.0);
        if (k == 0)
            p->marker_ext_m[k] = 0.0;  /* 1st position is the reference; use the tuning slide */
        else
            p->marker_ext_m[k] = 0.5 * L0 * (exp2((k + p->position_trim_cents[k] / 100.0) / 12.0) - 1.0);
        if (k > 0 && p->marker_ext_m[k] <= p->marker_ext_m[k - 1])
            return fail(err, errcap, "position trims make positions non-increasing%s", NULL);
    }
    p->slide_travel_m = p->marker_ext_m[SL_NUM_POSITIONS - 1];

    for (v = 0; v < SL_MAX_VALVES; v++) {
        p->valve_extra_m[v] = 0.0;
        if (v < p->valve_count) {
            if (!(p->valve_semitones[v] > 0.0 && p->valve_semitones[v] <= 12.0))
                return fail(err, errcap, "valve semitones must be in (0,12]%s", NULL);
            p->valve_extra_m[v] = L0 * (exp2((p->valve_semitones[v] + p->valve_trim_cents[v] / 100.0) / 12.0) - 1.0);
        }
    }
    if (p->valve_count == 2) {
        if (p->valve_mode == SL_VALVES_DEPENDENT) {
            if (!(p->combined_semitones > 0.0 && p->combined_semitones <= 24.0))
                return fail(err, errcap, "dependent valves need combined_semitones%s", NULL);
            p->combined_extra_m = L0 * (exp2(p->combined_semitones / 12.0) - 1.0);
        } else {
            p->combined_extra_m = p->valve_extra_m[0] + p->valve_extra_m[1];
        }
    } else {
        p->combined_extra_m = 0.0;
    }

    if (p->max_partial < 1 || p->max_partial > SL_MAX_PARTIAL) p->max_partial = SL_MAX_PARTIAL;
    if (p->default_partial < 1 || p->default_partial > p->max_partial) p->default_partial = 1;
    return 0;
}

/* Reads only the calibration keys from a JSON text into p (no derive). Missing keys are left alone. */
int profile_parse_trims(const char *json, InstrumentProfile *p, char *err, size_t errcap)
{
    double arr[SL_NUM_POSITIONS];
    char key[32];
    int n, i;

    n = get_arr(json, "position_trim_cents", arr, SL_NUM_POSITIONS);
    if (n >= 0 && n != SL_NUM_POSITIONS) return fail(err, errcap, "position_trim_cents needs exactly 7 values%s", NULL);
    if (n == SL_NUM_POSITIONS) for (i = 0; i < SL_NUM_POSITIONS; i++) p->position_trim_cents[i] = arr[i];
    for (i = 0; i < p->valve_count; i++) {
        snprintf(key, sizeof key, "valve%d_trim_cents", i + 1);
        get_num(json, key, &p->valve_trim_cents[i]);
    }
    return 0;
}

int profile_load(const char *path, InstrumentProfile *p, char *err, size_t errcap)
{
    FILE *f;
    char *buf;
    long len;
    double d;
    char tmp[16];
    double arr[SL_NUM_POSITIONS];
    int n, i;
    char key[32];

    f = fopen(path, "rb");
    if (!f) return fail(err, errcap, "cannot open %s", path);
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0 || len > 65536) { fclose(f); return fail(err, errcap, "bad file size: %s", path); }
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) { fclose(f); return fail(err, errcap, "out of memory%s", NULL); }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf); fclose(f);
        return fail(err, errcap, "read error: %s", path);
    }
    buf[len] = '\0';
    fclose(f);

    memset(p, 0, sizeof *p);
    p->speed_of_sound_mps = 343.2;
    p->default_partial = 4;
    p->max_partial = SL_MAX_PARTIAL;

    if (!get_str(buf, "name", p->name, sizeof p->name)) { free(buf); return fail(err, errcap, "missing \"name\"%s", NULL); }
    if (!get_str(buf, "short_name", p->short_name, sizeof p->short_name)) snprintf(p->short_name, sizeof p->short_name, "%.15s", p->name);
    if (!get_str(buf, "key", p->key_name, sizeof p->key_name)) snprintf(p->key_name, sizeof p->key_name, "?");
    if (!get_num(buf, "fundamental_hz", &p->fundamental_hz)) { free(buf); return fail(err, errcap, "missing \"fundamental_hz\"%s", NULL); }
    get_num(buf, "speed_of_sound_mps", &p->speed_of_sound_mps);
    get_num(buf, "bore_mm", &p->bore_mm);
    get_num(buf, "bell_mm", &p->bell_mm);
    if (get_num(buf, "max_partial", &d)) p->max_partial = (int)d;
    if (get_num(buf, "default_partial", &d)) p->default_partial = (int)d;

    n = get_arr(buf, "position_trim_cents", arr, SL_NUM_POSITIONS);
    if (n >= 0 && n != SL_NUM_POSITIONS) { free(buf); return fail(err, errcap, "position_trim_cents needs exactly 7 values%s", NULL); }
    if (n == SL_NUM_POSITIONS) for (i = 0; i < SL_NUM_POSITIONS; i++) p->position_trim_cents[i] = arr[i];

    if (get_num(buf, "valve_count", &d)) p->valve_count = (int)d;
    if (get_str(buf, "valve_mode", tmp, sizeof tmp)) {
        if (strcmp(tmp, "dependent") == 0) p->valve_mode = SL_VALVES_DEPENDENT;
        else if (strcmp(tmp, "independent") == 0) p->valve_mode = SL_VALVES_INDEPENDENT;
        else { free(buf); return fail(err, errcap, "valve_mode must be independent|dependent%s", NULL); }
    }
    for (i = 0; i < SL_MAX_VALVES; i++) {
        snprintf(key, sizeof key, "valve%d_name", i + 1);
        if (!get_str(buf, key, p->valve_name[i], sizeof p->valve_name[i])) snprintf(p->valve_name[i], sizeof p->valve_name[i], "V%d", i + 1);
        snprintf(key, sizeof key, "valve%d_semitones", i + 1);
        get_num(buf, key, &p->valve_semitones[i]);
        snprintf(key, sizeof key, "valve%d_trim_cents", i + 1);
        get_num(buf, key, &p->valve_trim_cents[i]);
    }
    get_num(buf, "combined_semitones", &p->combined_semitones);
    for (i = 0; i < 4; i++) {
        snprintf(key, sizeof key, "config%d", i);
        if (!get_str(buf, key, p->config_name[i], sizeof p->config_name[i]))
            snprintf(p->config_name[i], sizeof p->config_name[i], "%s", i == 0 ? p->key_name : "?");
    }
    free(buf);

    return profile_derive(p, err, errcap);
}
