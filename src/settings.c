#include "settings.h"
#include "configfile.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
    return -1;
}

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

static const char *find_value(const char *buf, const char *key)
{
    char pat[48];
    const char *q;
    snprintf(pat, sizeof pat, "\"%s\"", key);
    q = strstr(buf, pat);
    if (!q) return NULL;
    q += strlen(pat);
    while (isspace((unsigned char)*q)) q++;
    if (*q != ':') return NULL;
    q++;
    while (isspace((unsigned char)*q)) q++;
    return q;
}

static int get_num(const char *buf, const char *key, double *out)
{
    const char *q = find_value(buf, key);
    char *end;
    double v;
    if (!q) return 0;
    v = strtod(q, &end);
    if (end == q || !isfinite(v)) return 0;
    *out = v;
    return 1;
}

static int get_str(const char *buf, const char *key, char *out, size_t cap)
{
    const char *q = find_value(buf, key);
    size_t n = 0;
    if (!q || *q != '"') return 0;
    for (q++; *q && *q != '"' && n + 1 < cap; q++) out[n++] = *q;
    out[n] = '\0';
    return 1;
}

int settings_path(const char *dir, char *out, size_t cap) { return config_file_path(dir, "settings.json", out, cap); }

int settings_load(SynthParams *play, char *instrument, size_t icap, const char *path, char *err, size_t errcap)
{
    int missing = 0, known = 0;
    char *buf = config_read_text(path, 8192, &missing);
    SynthParams p;
    double d;

    if (instrument && icap) instrument[0] = '\0';
    if (!buf) return missing ? 1 : fail(err, errcap, "cannot read settings file (empty, too large or unreadable)");
    p = *play;
    if (get_num(buf, "breath", &d))      { p.breath = clampd(d, 0.0, 1.0); known = 1; }
    if (get_num(buf, "tone", &d))        { p.tone = clampd(d, 0.0, 1.0); known = 1; }
    if (get_num(buf, "volume", &d))      { p.volume = clampd(d, 0.0, 1.0); known = 1; }
    if (get_num(buf, "attack_ms", &d))   { p.attack_ms = clampd(d, 3.0, 500.0); known = 1; }
    if (get_num(buf, "release_ms", &d))  { p.release_ms = clampd(d, 10.0, 1500.0); known = 1; }
    if (get_num(buf, "vibrato", &d))     { p.vibrato = d != 0.0; known = 1; }
    if (get_num(buf, "tongued", &d))     { p.tongued = d != 0.0; known = 1; }
    if (get_num(buf, "vibrato_depth_cents", &d)) { p.vibrato_depth_cents = clampd(d, 0.0, 100.0); known = 1; }
    if (get_num(buf, "vibrato_rate_hz", &d))     { p.vibrato_rate_hz = clampd(d, 2.0, 10.0); known = 1; }
    if (get_num(buf, "noise", &d))       { p.noise = clampd(d, 0.0, 1.0); known = 1; }
    if (instrument && icap && get_str(buf, "instrument", instrument, icap)) known = 1;
    free(buf);
    if (!known) return fail(err, errcap, "no settings data in file");
    *play = p;
    return 0;
}

int settings_save(const SynthParams *p, const char *instrument, const char *path, char *err, size_t errcap)
{
    char text[1024], name[64];
    size_t i, o = 0;
    for (i = 0; instrument && instrument[i] && o + 1 < sizeof name; i++)       /* keep the JSON string well-formed */
        if (instrument[i] != '"' && instrument[i] != '\\' && (unsigned char)instrument[i] >= 32) name[o++] = instrument[i];
    name[o] = '\0';
    snprintf(text, sizeof text,
             "{\n  \"instrument\": \"%s\",\n  \"breath\": %.4f,\n  \"tone\": %.4f,\n  \"volume\": %.4f,\n"
             "  \"attack_ms\": %.2f,\n  \"release_ms\": %.2f,\n  \"vibrato\": %d,\n  \"tongued\": %d,\n"
             "  \"vibrato_depth_cents\": %.2f,\n  \"vibrato_rate_hz\": %.3f,\n  \"noise\": %.4f\n}\n",
             name, p->breath, p->tone, p->volume, p->attack_ms, p->release_ms, p->vibrato != 0, p->tongued != 0,
             p->vibrato_depth_cents, p->vibrato_rate_hz, p->noise);
    return config_write_text(path, text, err, errcap);
}

int settings_differ(const SynthParams *a, const SynthParams *b)
{
    return fabs(a->breath - b->breath) > 1e-4 || fabs(a->tone - b->tone) > 1e-4 || fabs(a->volume - b->volume) > 1e-4 ||
           fabs(a->attack_ms - b->attack_ms) > 1e-2 || fabs(a->release_ms - b->release_ms) > 1e-2 ||
           (a->vibrato != 0) != (b->vibrato != 0) || (a->tongued != 0) != (b->tongued != 0) ||
           fabs(a->vibrato_depth_cents - b->vibrato_depth_cents) > 1e-2 ||
           fabs(a->vibrato_rate_hz - b->vibrato_rate_hz) > 1e-3 || fabs(a->noise - b->noise) > 1e-4;
}
