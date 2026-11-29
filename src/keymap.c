#include "keymap.h"
#include "configfile.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <SDL_keyboard.h>

static const struct { const char *name; SDL_Keycode def; const char *what; } k_actions[ACT_COUNT] = {
    {"slide_left",       SDLK_LEFT,         "move the slide in (hold; Shift = fine)"},
    {"slide_right",      SDLK_RIGHT,        "move the slide out (hold; Shift = fine)"},
    {"slide_reset",      SDLK_r,            "slide to first position"},
    {"partial_up",       SDLK_UP,           "next higher partial"},
    {"partial_down",     SDLK_DOWN,         "next lower partial"},
    {"trigger_f",        SDLK_f,            "toggle the F trigger"},
    {"trigger_g",        SDLK_g,            "toggle the Gb trigger"},
    {"next_instrument",  SDLK_TAB,          "next instrument"},
    {"calibrate",        SDLK_c,            "calibration mode on/off"},
    {"quit",             SDLK_ESCAPE,       "quit"},
    {"sound_toggle",     SDLK_SPACE,        "latch sound on/off"},
    {"sound_hold",       SDLK_RETURN,       "sound while held"},
    {"breath_up",        SDLK_a,            "more breath"},
    {"breath_down",      SDLK_z,            "less breath"},
    {"tone_up",          SDLK_PERIOD,       "brighter tone"},
    {"tone_down",        SDLK_COMMA,        "darker tone"},
    {"volume_up",        SDLK_EQUALS,       "louder"},
    {"volume_down",      SDLK_MINUS,        "quieter"},
    {"attack_up",        SDLK_RIGHTBRACKET, "longer attack"},
    {"attack_down",      SDLK_LEFTBRACKET,  "shorter attack"},
    {"release_up",       SDLK_QUOTE,        "longer release"},
    {"release_down",     SDLK_SEMICOLON,    "shorter release"},
    {"vibrato",          SDLK_v,            "vibrato on/off"},
    {"articulation",     SDLK_t,            "tongued / legato"},
};

const char *action_name(int act) { return act >= 0 && act < ACT_COUNT ? k_actions[act].name : "?"; }

int action_from_name(const char *name)
{
    int i;
    for (i = 0; i < ACT_COUNT; i++) if (strcmp(k_actions[i].name, name) == 0) return i;
    return -1;
}

void keymap_default(Keymap *km)
{
    int i;
    for (i = 0; i < ACT_COUNT; i++) km->key[i] = k_actions[i].def;
}

int keymap_lookup(const Keymap *km, SDL_Keycode sym)
{
    int i;
    if (sym == SDLK_KP_ENTER && km->key[ACT_SOUND_HOLD] == SDLK_RETURN) sym = SDLK_RETURN;   /* keypad Enter is Enter */
    for (i = 0; i < ACT_COUNT; i++) if (km->key[i] == sym) return i;
    return -1;
}

const char *keymap_key_name(const Keymap *km, int act)
{
    /* Ring of buffers so many names can be used in one printf call. Must be at least the
       largest number of keymap_key_name() calls in a single expression (the help bar uses
       14 per line); 32 leaves headroom. 0.4.0 had 8, which garbled the help bar. */
    static char bufs[KEYMAP_NAME_RING][32];
    static int next;
    char *b = bufs[next++ % KEYMAP_NAME_RING];
    const char *n = act >= 0 && act < ACT_COUNT ? SDL_GetKeyName(km->key[act]) : "?";
    snprintf(b, 32, "%s", n && *n ? n : "?");
    return b;
}

int keymap_path(const char *dir, char *out, size_t cap) { return config_file_path(dir, "keys.conf", out, cap); }

void keymap_format(const Keymap *km, FILE *out)
{
    int i;
    fputs("# SlideLab key bindings.  One \"action = Key\" per line; lines starting with # are ignored.\n"
          "# Key names are SDL key names (Space, Return, Tab, Left, Up, A, Z, ',', '.', ...).\n"
          "# Actions you leave out keep their default. Two actions cannot share a key; 1-9 are reserved\n"
          "# for instrument selection. Delete this file to go back to the defaults.\n", out);
    for (i = 0; i < ACT_COUNT; i++) fprintf(out, "%-16s = %-8s # %s\n", k_actions[i].name, SDL_GetKeyName(km->key[i]), k_actions[i].what);
}

static int fail(char *err, size_t cap, const char *fmt, ...)
{
    if (err && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, cap, fmt, ap);
        va_end(ap);
    }
    return -1;
}

static char *trim(char *s)
{
    char *e;
    while (isspace((unsigned char)*s)) s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

int keymap_load(Keymap *km, const char *path, char *err, size_t errcap)
{
    int missing = 0, line = 0, i, j;
    char *buf = config_read_text(path, 16384, &missing), *p, *next;
    Keymap t = *km;

    if (!buf) return missing ? 1 : fail(err, errcap, "cannot read key bindings (empty, too large or unreadable)");
    for (p = buf; p; p = next) {
        char *nl = strchr(p, '\n'), *hash, *eq, *name, *keyname;
        SDL_Keycode k;
        int act;
        next = nl ? nl + 1 : NULL;
        if (nl) *nl = '\0';
        line++;
        if ((hash = strchr(p, '#')) != NULL) *hash = '\0';
        p = trim(p);
        if (!*p) continue;
        eq = strchr(p, '=');
        if (!eq) { int rc_ = fail(err, errcap, "line %d: expected \"action = Key\"", line); free(buf); return rc_; }
        *eq = '\0';
        name = trim(p);
        keyname = trim(eq + 1);
        act = action_from_name(name);
        if (act < 0) { int rc_ = fail(err, errcap, "line %d: unknown action \"%s\"", line, name); free(buf); return rc_; }
        k = SDL_GetKeyFromName(keyname);
        if (k == SDLK_UNKNOWN) { int rc_ = fail(err, errcap, "line %d: unknown key \"%s\"", line, keyname); free(buf); return rc_; }
        if (k >= SDLK_1 && k <= SDLK_9) { int rc_ = fail(err, errcap, "line %d: key \"%s\" is reserved for instrument selection", line, keyname); free(buf); return rc_; }
        t.key[act] = k;
    }
    free(buf);
    for (i = 0; i < ACT_COUNT; i++)
        for (j = i + 1; j < ACT_COUNT; j++)
            if (t.key[i] == t.key[j])
                return fail(err, errcap, "key \"%s\" is bound to both \"%s\" and \"%s\"", SDL_GetKeyName(t.key[i]), action_name(i), action_name(j));
    *km = t;
    return 0;
}

int keymap_save(const Keymap *km, const char *path, char *err, size_t errcap)
{
    FILE *f;
    char *text;
    long len;
    int rc;
    f = tmpfile();
    if (!f) { if (err && errcap) snprintf(err, errcap, "cannot create temporary file"); return -1; }
    keymap_format(km, f);
    len = ftell(f);
    rewind(f);
    text = (char *)malloc((size_t)len + 1);
    if (!text) { fclose(f); return -1; }
    if (fread(text, 1, (size_t)len, f) != (size_t)len) { free(text); fclose(f); return -1; }
    text[len] = '\0';
    fclose(f);
    rc = config_write_text(path, text, err, errcap);
    free(text);
    return rc;
}
